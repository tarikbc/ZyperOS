#!/bin/sh
# The ffmpeg the installer carries (installer/src-tauri/src/shrink.rs), built
# from source with x264: only what it needs to make box-art snaps, films and
# episodes smaller, built for size (--enable-small: x264, built apart, keeps
# its speed), so about a quarter of a full ffmpeg. Its libraries are
# built in, so it runs with nothing installed. installer/src-tauri/build.rs puts it inside
# the installer's own program, which unpacks it once to its cache: the
# Windows installer is one portable .exe that updates itself in place, so a
# file beside it would not stay with it.
#
#     installer/tools/ffmpeg.sh [target]
#
# target is a Rust target triple (default: this computer's), and the result
# is installer/src-tauri/ffmpeg/<target>/ffmpeg (ffmpeg.exe on Windows, built
# in MSYS2's MINGW64 shell). Sources are downloaded once to
# installer/src-tauri/ffmpeg/src and checked against the SHA-256s below.
#
# Reads: the containers and codecs snaps and films come in (MP4/MOV, MKV and
# WebM, AVI, MPEG-TS and PS, FLV, Ogg, ASF; H.264, HEVC, MPEG-1/2/4, VP8/9,
# Theora; AAC, MP3, MP2, AC-3, E-AC-3, DTS, Opus, Vorbis, FLAC, ALAC, PCM).
# Writes: MP4 with H.264 (x264) and AAC, as ZyperOS plays.
set -e
FFMPEG_V=9.1
FFMPEG_SHA=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
X264_REV=b35605ace3ddf7c1a5d67a2eb553f034aef41d55
X264_SHA=6eeb82934e69fd51e043bd8c5b0d152839638d1ce7aa4eea65a3fedcf83ff224

HERE=$(cd "$(dirname "$0")/.." && pwd)/src-tauri/ffmpeg
HOST=$(rustc -vV | sed -n 's/^host: //p')
TARGET=${1:-$HOST}
OUT=$HERE/$TARGET
SRC=$HERE/src
WORK=$HERE/build/$TARGET
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

sha() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
fetch() { # url file sha
	if [ ! -f "$SRC/$2" ]; then
		curl -sSfL -o "$SRC/$2.part" "$1"
		mv "$SRC/$2.part" "$SRC/$2"
	fi
	got=$(sha "$SRC/$2")
	[ "$got" = "$3" ] || { echo "$2: SHA-256 $got, not $3" >&2; exit 1; }
}
mkdir -p "$SRC" "$OUT"
fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_V.tar.xz" "ffmpeg-$FFMPEG_V.tar.xz" $FFMPEG_SHA
fetch "https://code.videolan.org/videolan/x264/-/archive/$X264_REV/x264-$X264_REV.tar.bz2" "x264-$X264_REV.tar.bz2" $X264_SHA

rm -rf "$WORK"; mkdir -p "$WORK"
tar -xJf "$SRC/ffmpeg-$FFMPEG_V.tar.xz" -C "$WORK"
tar -xjf "$SRC/x264-$X264_REV.tar.bz2" -C "$WORK"
PREFIX=$WORK/prefix

# Building for the other Mac (Intel on Apple silicon, or back): clang's -arch.
# Apple's clang by name, as the configure scripts take gcc for a cross-build,
# which may be Homebrew's GNU one, deaf to -arch
CROSS_X264= ; CROSS_FF= ; CFLAGS_ARCH= ; X264_AS=
case $TARGET in
*-apple-darwin)
	export CC=clang
	CROSS_FF="--cc=clang"
	ARCH=${TARGET%%-*}; [ "$ARCH" = aarch64 ] && ARCH=arm64
	CFLAGS_ARCH="-arch $ARCH -mmacosx-version-min=11.0"
	# x264's Arm code is assembled by clang, which needs them too (nasm, its
	# Intel code's, takes neither)
	[ "$ARCH" = arm64 ] && X264_AS="--extra-asflags=$CFLAGS_ARCH"
	if [ "$TARGET" != "$HOST" ]; then
		CROSS_X264="--host=${TARGET%%-*}-apple-darwin"
		CROSS_FF="$CROSS_FF --enable-cross-compile --arch=${TARGET%%-*} --target-os=darwin"
	fi ;;
esac
# Windows: MinGW's own runtime built in too, so ffmpeg.exe needs no DLL beside
# it. Built in MSYS2's MINGW64 shell, or from Linux with mingw-w64
# (tools/release.sh)
EXE= ; LDSTATIC= ; STRIP=strip
case $TARGET in
*-windows-*)
	EXE=.exe; LDSTATIC=-static
	case $HOST in
	*-windows-*) ;;
	*)
		CROSS_X264="--host=x86_64-w64-mingw32 --cross-prefix=x86_64-w64-mingw32-"
		CROSS_FF="--enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --arch=x86_64 --target-os=mingw32"
		STRIP=x86_64-w64-mingw32-strip ;;
	esac ;;
esac

cd "$WORK/x264-$X264_REV"
CFLAGS="$CFLAGS_ARCH" LDFLAGS="$CFLAGS_ARCH" ./configure --prefix="$PREFIX" $CROSS_X264 ${X264_AS:+"$X264_AS"} \
	--enable-static --disable-cli --enable-pic --bit-depth=8 --chroma-format=420 \
	--disable-opencl --disable-avs --disable-swscale --disable-lavf --disable-ffms --disable-gpac --disable-lsmash
make -j"$JOBS" >/dev/null
make install >/dev/null

cd "$WORK/ffmpeg-$FFMPEG_V"
PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" ./configure --prefix="$PREFIX" $CROSS_FF \
	--extra-cflags="$CFLAGS_ARCH -I$PREFIX/include" --extra-ldflags="$CFLAGS_ARCH $LDSTATIC -L$PREFIX/lib" \
	--pkg-config-flags=--static --enable-static --disable-shared \
	--enable-gpl --enable-libx264 --enable-small \
	--disable-autodetect --disable-everything --disable-network --disable-doc --disable-debug \
	--disable-ffplay --disable-ffprobe --disable-avdevice \
	--enable-protocol=file,pipe \
	--enable-demuxer=mov,matroska,avi,mpegts,mpegps,flv,ogg,asf,mp3,aac,wav,h264,hevc,m4v,mpegvideo \
	--enable-muxer=mp4 \
	--enable-decoder=h264,hevc,mpeg4,msmpeg4v1,msmpeg4v2,msmpeg4v3,h263,mpeg1video,mpeg2video,vp8,vp9,theora,mjpeg,flv \
	--enable-decoder=aac,aac_latm,mp3,mp3float,mp2,mp2float,ac3,eac3,dca,opus,vorbis,flac,alac,wmav1,wmav2 \
	--enable-decoder=pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_f32le,pcm_u8,pcm_dvd,pcm_bluray,adpcm_ms,adpcm_ima_wav \
	--enable-parser=h264,hevc,mpeg4video,mpegvideo,vp8,vp9,aac,aac_latm,mpegaudio,ac3,dca,opus,vorbis,flac \
	--enable-encoder=libx264,aac \
	--enable-filter=scale,fps,setsar,format,aformat,aresample,null,anull,buffer,buffersink,abuffer,abuffersink \
	--enable-bsf=vp9_superframe_split,h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc
make -j"$JOBS" >/dev/null
cp "ffmpeg$EXE" "$OUT/ffmpeg$EXE"
$STRIP "$OUT/ffmpeg$EXE"
# Apple silicon runs no program without a signature: an ad-hoc one, as the
# linker gives it, made again after strip
case $TARGET in *-apple-darwin) codesign --force --sign - "$OUT/ffmpeg$EXE" ;; esac
if [ "$TARGET" = "$HOST" ]; then "$OUT/ffmpeg$EXE" -hide_banner -version | head -1; fi
ls -l "$OUT/ffmpeg$EXE"
