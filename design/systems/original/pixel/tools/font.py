"""Capital letters and digits on 3 x 5 cells, for the makers' small words."""
G = {
 '.': ".|.|.|.|X", '/': "..X|..X|.X.|X..|X..", '*': "...|X.X|.X.|X.X|...", '#': "X.X|XXX|X.X|XXX|X.X", ':': ".|X|.|X|.",
 'A': ".X.|X.X|XXX|X.X|X.X", 'B': "XX.|X.X|XX.|X.X|XX.", 'C': ".XX|X..|X..|X..|.XX", 'D': "XX.|X.X|X.X|X.X|XX.", 'E': "XXX|X..|XX.|X..|XXX",
 'F': "XXX|X..|XX.|X..|X..", 'G': ".XX|X..|X.X|X.X|.XX", 'H': "X.X|X.X|XXX|X.X|X.X", 'I': "X|X|X|X|X", 'J': "..X|..X|..X|X.X|.X.",
 'K': "X.X|X.X|XX.|X.X|X.X", 'L': "X..|X..|X..|X..|XXX", 'M': "X...X|XX.XX|X.X.X|X...X|X...X", 'N': "X..X|XX.X|X.XX|X..X|X..X", 'O': ".X.|X.X|X.X|X.X|.X.",
 'P': "XX.|X.X|XX.|X..|X..", 'Q': ".X.|X.X|X.X|XX.|.XX", 'R': "XX.|X.X|XX.|X.X|X.X", 'S': ".XX|X..|.X.|..X|XX.", 'T': "XXX|.X.|.X.|.X.|.X.",
 'U': "X.X|X.X|X.X|X.X|XXX", 'V': "X.X|X.X|X.X|X.X|.X.", 'W': "X...X|X...X|X.X.X|XX.XX|X...X", 'X': "X.X|X.X|.X.|X.X|X.X", 'Y': "X.X|X.X|.X.|.X.|.X.",
 'Z': "XXX|..X|.X.|X..|XXX", '0': "XXX|X.X|X.X|X.X|XXX", '1': ".X.|XX.|.X.|.X.|XXX", '2': "XX.|..X|.X.|X..|XXX", '3': "XX.|..X|.X.|..X|XX.",
 '4': "X.X|X.X|XXX|..X|..X", '5': "XXX|X..|XX.|..X|XX.", '6': ".XX|X..|XXX|X.X|XXX", '7': "XXX|..X|.X.|.X.|.X.", '8': "XXX|X.X|XXX|X.X|XXX",
 '9': "XXX|X.X|XXX|..X|XX.", ' ': "..|..|..|..|..", '-': "...|...|XXX|...|...",
}
G4 = {
 'A': ".XX.|X..X|XXXX|X..X|X..X", 'B': "XXX.|X..X|XXX.|X..X|XXX.", 'C': ".XXX|X...|X...|X...|.XXX", 'D': "XXX.|X..X|X..X|X..X|XXX.", 'E': "XXXX|X...|XXX.|X...|XXXX",
 'F': "XXXX|X...|XXX.|X...|X...", 'G': ".XXX|X...|X.XX|X..X|.XXX", 'H': "X..X|X..X|XXXX|X..X|X..X", 'I': "XXX|.X.|.X.|.X.|XXX", 'J': "..XX|...X|...X|X..X|.XX.",
 'K': "X..X|X.X.|XX..|X.X.|X..X", 'L': "X...|X...|X...|X...|XXXX", 'M': "X...X|XX.XX|X.X.X|X...X|X...X", 'N': "X..X|XX.X|X.XX|X..X|X..X", 'O': ".XX.|X..X|X..X|X..X|.XX.",
 'P': "XXX.|X..X|XXX.|X...|X...", 'Q': ".XX.|X..X|X..X|X.X.|.X.X", 'R': "XXX.|X..X|XXX.|X.X.|X..X", 'S': ".XXX|X...|.XX.|...X|XXX.", 'T': "XXXXX|..X..|..X..|..X..|..X..",
 'U': "X..X|X..X|X..X|X..X|.XX.", 'V': "X...X|X...X|.X.X.|.X.X.|..X..", 'W': "X...X|X...X|X.X.X|XX.XX|X...X", 'X': "X..X|X..X|.XX.|X..X|X..X", 'Y': "X...X|.X.X.|..X..|..X..|..X..",
 'Z': "XXXX|...X|.XX.|X...|XXXX", '0': ".XX.|X..X|X..X|X..X|.XX.", '1': ".X.|XX.|.X.|.X.|XXX", '2': "XXX.|...X|.XX.|X...|XXXX", '3': "XXX.|...X|.XX.|...X|XXX.",
 '4': "X..X|X..X|XXXX|...X|...X", '5': "XXXX|X...|XXX.|...X|XXX.", '6': ".XX.|X...|XXX.|X..X|.XX.", '7': "XXXX|...X|..X.|.X..|.X..", '8': ".XX.|X..X|.XX.|X..X|.XX.",
 '9': ".XX.|X..X|.XXX|...X|.XX.", ' ': "..|..|..|..|..", '-': "...|...|XXX|...|...", '.': ".|.|.|.|X", '/': "..X|..X|.X.|X..|X..",
}
G5 = {
 'A': ".XXX.|X...X|X...X|XXXXX|X...X|X...X|X...X", 'B': "XXXX.|X...X|X...X|XXXX.|X...X|X...X|XXXX.", 'C': ".XXX.|X...X|X....|X....|X....|X...X|.XXX.", 'D': "XXXX.|X...X|X...X|X...X|X...X|X...X|XXXX.",
 'E': "XXXXX|X....|X....|XXXX.|X....|X....|XXXXX", 'F': "XXXXX|X....|X....|XXXX.|X....|X....|X....", 'G': ".XXX.|X...X|X....|X.XXX|X...X|X...X|.XXX.", 'H': "X...X|X...X|X...X|XXXXX|X...X|X...X|X...X",
 'I': "XXX|.X.|.X.|.X.|.X.|.X.|XXX", 'J': "..XXX|...X.|...X.|...X.|...X.|X..X.|.XX..", 'K': "X...X|X..X.|X.X..|XX...|X.X..|X..X.|X...X", 'L': "X....|X....|X....|X....|X....|X....|XXXXX",
 'M': "X...X|XX.XX|X.X.X|X.X.X|X...X|X...X|X...X", 'N': "X...X|XX..X|X.X.X|X..XX|X...X|X...X|X...X", 'O': ".XXX.|X...X|X...X|X...X|X...X|X...X|.XXX.", 'P': "XXXX.|X...X|X...X|XXXX.|X....|X....|X....",
 'Q': ".XXX.|X...X|X...X|X...X|X.X.X|X..X.|.XX.X", 'R': "XXXX.|X...X|X...X|XXXX.|X.X..|X..X.|X...X", 'S': ".XXXX|X....|X....|.XXX.|....X|....X|XXXX.", 'T': "XXXXX|..X..|..X..|..X..|..X..|..X..|..X..",
 'U': "X...X|X...X|X...X|X...X|X...X|X...X|.XXX.", 'V': "X...X|X...X|X...X|X...X|.X.X.|.X.X.|..X..", 'W': "X...X|X...X|X...X|X.X.X|X.X.X|XX.XX|X...X", 'X': "X...X|X...X|.X.X.|..X..|.X.X.|X...X|X...X",
 'Y': "X...X|X...X|.X.X.|..X..|..X..|..X..|..X..", 'Z': "XXXXX|....X|...X.|..X..|.X...|X....|XXXXX", '0': ".XXX.|X...X|X..XX|X.X.X|XX..X|X...X|.XXX.", '1': "..X..|.XX..|..X..|..X..|..X..|..X..|.XXX.",
 '2': ".XXX.|X...X|....X|..XX.|.X...|X....|XXXXX", '3': "XXXX.|....X|....X|.XXX.|....X|....X|XXXX.", '4': "...X.|..XX.|.X.X.|X..X.|XXXXX|...X.|...X.", '5': "XXXXX|X....|XXXX.|....X|....X|X...X|.XXX.",
 '6': ".XXX.|X....|X....|XXXX.|X...X|X...X|.XXX.", '7': "XXXXX|....X|...X.|..X..|..X..|..X..|..X..", '8': ".XXX.|X...X|X...X|.XXX.|X...X|X...X|.XXX.", '9': ".XXX.|X...X|X...X|.XXXX|....X|....X|.XXX.",
 ' ': "...|...|...|...|...|...|...", '-': "....|....|....|XXXX|....|....|....", '.': ".|.|.|.|.|.|X",
}
FONTS = {3: G, 4: G4, 5: G5}
def cells(text, size=3, gap=1):
    """-> [(x, y)] of the word, its top left at 0, 0; and its width. size: 3 (3x5), 4 (4x5) or 5 (5x7)."""
    out = []; x = 0; F = FONTS[size]
    for ch in text:
        rows = F.get(ch, G.get(ch, F[' '])).split('|')
        out += [(x + i, j) for j, r in enumerate(rows) for i, c in enumerate(r) if c == 'X']
        x += len(rows[0]) + gap
    return out, x - gap
def write(grid, text, x, y, letter, slant=0.0):
    """Put the word on the grid; slant moves each row right by that many cells a row up (a word on a top face)."""
    c, w = cells(text)
    for i, j in c: grid[y + j][x + i + int(round((4 - j) * slant))] = letter
    return w
