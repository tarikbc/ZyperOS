#!/bin/sh
# The check's card images, made once with the real tools and kept (only
# their first bytes, which cs_probe reads, gzipped), with what the tools
# themselves say of each in expected.txt. Run in plastron-builder (arm64)
# with plastron-work mounted read only, as root (mkfs on files, no mounts):
#   docker run --rm -u 0 -v plastron-work:/work:ro -v <this folder>:/t \
#     plastron-builder sh /t/make-fixtures.sh
# mkfs.fat and fatlabel: the R36S release build's host dosfstools 4.2;
# mkfs.exfat, tune.exfat: its target exfatprogs (aarch64, run with the
# target's own loader); mke2fs, dumpe2fs: plastron-builder's e2fsprogs.
set -eu
O=/work/release-output-r36s
T=$O/target
export LC_ALL=C.UTF-8
X="$T/lib/ld-linux-aarch64.so.1 --library-path $T/lib:$T/usr/lib"
F=/t/fixtures
W=$(mktemp -d)
mkdir -p $F
: > $F/expected.txt
keep() { # name bytes: the image's first bytes, gzipped
	head -c "$2" "$W/$1.img" | gzip -9n > "$F/$1.img.gz"
}
# exFAT, 64 MB, a label with letters past ASCII
truncate -s 64M $W/exfat.img
$X $T/usr/sbin/mkfs.exfat -L 'Jogos ÇÃ' $W/exfat.img > /dev/null
echo "exfat fs=exfat kind=exFAT label=Jogos ÇÃ serial=$($X $T/usr/sbin/tune.exfat -i $W/exfat.img | sed -n 's/.*: 0x\([0-9a-fA-F]*\).*/\1/p' | tr a-f A-F | sed 's/^\(....\)\(....\)$/\1-\2/')" >> $F/expected.txt
keep exfat 4194304
# FAT32, 64 MB (512-byte clusters, so past FAT16's count), a label
truncate -s 64M $W/fat32.img
$O/host/sbin/mkfs.fat -F 32 -s 1 -n GAMES $W/fat32.img > /dev/null
echo "fat32 fs=vfat kind=FAT32 label=GAMES serial=$($O/host/sbin/fatlabel -i $W/fat32.img | tr a-f A-F | sed 's/^\(....\)\(....\)$/\1-\2/')" >> $F/expected.txt
keep fat32 4194304
# FAT16, 16 MB, no label
truncate -s 16M $W/fat16.img
$O/host/sbin/mkfs.fat -F 16 $W/fat16.img > /dev/null
echo "fat16 fs=vfat kind=FAT16 label= serial=$($O/host/sbin/fatlabel -i $W/fat16.img | tr a-f A-F | sed 's/^\(....\)\(....\)$/\1-\2/')" >> $F/expected.txt
keep fat16 1048576
# ext4 and ext2, 16 MB
for k in ext4 ext2; do
	truncate -s 16M $W/$k.img
	mke2fs -q -t $k -L "${k}games" $W/$k.img
	echo "$k fs=ext4 kind=$k label=${k}games serial=$(dumpe2fs -h $W/$k.img 2>/dev/null | sed -n 's/^Filesystem UUID: *//p')" >> $F/expected.txt
	keep $k 65536
done
cat $F/expected.txt
ls -l $F
