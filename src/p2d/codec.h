/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame codec: a 256x240 XRGB8888 frame in, a small message out, for the
 * guest's browser (it inflates with DecompressionStream('deflate-raw')).
 *
 * Message, little-endian:
 *   byte 0      'F'
 *   byte 1      flags: bit 0 KEY (no delta), bit 1 PAL (a palette follows)
 *   bytes 2-3   width, u16
 *   bytes 4-5   height, u16
 *   bytes 6-9   frame number, u32
 *   [PAL]       u16 count (1..256), then count x 3 bytes R, G, B
 *   rest        raw deflate (zlib level 1, windowBits -15) of width x height
 *               palette indices, XORed with the previous frame's unless KEY
 *
 * That is an NES's frame, and it is never written another way. A system
 * whose picture scrolls in layers and can hold more than 256 colors (a Super
 * Nintendo's color math and gradients) gets the frames with moves, asked for
 * with p2c_moves. Two more flags:
 *
 *   bit 2 WIDE   a pixel is two bytes, 5-6-5, low byte first, and there is
 *                no palette: a frame of more than 256 colors. WIDE from the
 *                first such frame; back to the palette at a KEY frame's turn,
 *                when the frame fits one again.
 *   bit 3 MOVES  never with KEY. The deflated bytes start with a table: u8
 *                n, the moves (1 to 4, the first is no move); n - 1 times
 *                i8 dx, i8 dy; then a byte for each 16 x 16 block (left to
 *                right, top to bottom, the last ones cut by the edges):
 *                which move. Each pixel after it is XORed with the last
 *                frame's pixel at (x + dx, y + dy) of its block's move, or
 *                with 0 where that is off the picture.
 *
 * A frame with moves, and its key frames, are deflated by the codec itself
 * and not by zlib: a run of one byte as a match one byte back, any other
 * byte as itself, in codes made from the frame's own counts, or as they are
 * when that is no shorter. Raw deflate all the same, to any inflate. A frame
 * that is the last one again is found a row at a time as it comes in, and
 * costs next to nothing.
 *
 * In that way a frame 480 or more wide goes at half its width (each pair's
 * mean, as a tube blends them) and one 400 or more high at every second row
 * (an interlaced one's field), so a phone gets the 256 by 224 picture it can
 * show. WIDE is right for the cores here, which draw in 15 or 16 bits.
 */
#ifndef P2D_CODEC_H
#define P2D_CODEC_H

#include <stddef.h>
#include <stdint.h>

#define P2C_KEY 1
#define P2C_PAL 2
#define P2C_WIDE 4
#define P2C_MOVES 8
#define P2C_HEAD 10

typedef struct p2c_enc p2c_enc;

p2c_enc *p2c_new(void);
void p2c_free(p2c_enc *e);

/* Frames with moves from now on (above): before the first frame. */
void p2c_moves(p2c_enc *e);

/* The next frame is KEY with PAL. */
void p2c_reset(p2c_enc *e);

/* The message's length, or -1 when the frame has more than 256 colors (never
 * with moves) or cap is too small. After a -1 the encoder resets itself, so the next message
 * decodes on a decoder that saw only the messages that succeeded. */
long p2c_encode(p2c_enc *e, const uint8_t *xrgb, unsigned w, unsigned h,
                uint32_t frame, uint8_t *out, size_t cap);

typedef struct p2c_dec p2c_dec;

p2c_dec *p2c_dec_new(void);
void p2c_dec_free(p2c_dec *d);

/* The frame number, or -1 for a bad message. xrgb_out holds w x h x 4 bytes. */
long p2c_decode(p2c_dec *d, const uint8_t *msg, size_t n,
                uint8_t *xrgb_out, unsigned *w, unsigned *h);

#endif
