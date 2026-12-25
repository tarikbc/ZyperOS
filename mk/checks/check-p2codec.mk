CHECKS += check-p2codec
#| player 2's frame codec (`src/p2d/codec.c`): 100 frames round trip to the pixel, the first a KEY
#| with its palette and a still one under 200 bytes, a new color sends the palette, more than 256
#| colors refused and the next a KEY, a full palette history started over, a size change a KEY, a
#| KEY every 120 frames and bad messages refused; and the frames with moves, for a system whose
#| picture scrolls or holds more colors (`p2c_moves`): 200 frames of two layers that scroll, then
#| of thousands of colors, then the first again, each back to the pixel, a KEY or a frame with
#| moves and never both, WIDE from the first frame of more than 256 colors and the palette again
#| at a key frame's turn, a scrolled frame a third of a whole one or less, a still one under 300
#| bytes, a new color with its palette in a frame with moves, a frame 512 wide or 448 high at half
#| (each pair's mean, every second row) and one of 320 by 224 whole, one encoder and one decoder
#| through frames of other shapes (fewer pixels but wider, or with more blocks), what the codec
#| deflates itself back through zlib's inflate (noise no longer than its pixels and a few bytes,
#| one color and the same frame again under 100 bytes, runs of 1 to 600 pixels, counts that would
#| make a code 23 bits deep, 320 frames of boxes, noise and scrolls at sizes with cut blocks), an NES's encoder never writing
#| the new flags, and flags that do not go together refused; writes the fixtures `check-play` and
#| `check-p2picture` read and prints the encode times
