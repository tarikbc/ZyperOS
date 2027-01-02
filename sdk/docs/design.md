# Design rules

A player must not see where ZyperOS ends and your app starts. The library draws the system's own parts for you, from the same numbers that the launcher is drawn from: its typeface and sizes, its colors, each button as the handheld prints it, the legend, the question, the keyboard. This page says how to use them, so that your app is at home on every handheld, in both themes and in every language. Every picture here is a frame that one of the SDK's examples drew.

## Five principles

These serve the [design values](../../docs/system/design-values.md) of ZyperOS, and your app is a part of it. That page shows each value with pictures of what to do and what not to do.

1. **Every press is answered in the next frame.** Nothing waits in silence.
2. **One meaning for each color.** The accent is the focus. Red-orange is a warning. A color is never used to decorate.
3. **Motion says where something came from and where it went.** It is short, and nobody waits for it.
4. **Say it plainly.** Short words, and the button's own name.
5. **Nothing is cut off.** A word that is cut loses its meaning.

## Lay out in units

An app draws in pixels and lays out in units. The canvas is 768 units high on every handheld, and as wide as the screen's shape makes it: 1024 on a 4:3 screen, 1365 on a 16:9 screen, 768 on a square screen. A size in units is the same part of every screen.

| Token | What it is |
|---|---|
| `ZY_INSET` | Text and marks from every edge of the screen: the safe room. |
| `ZY_MARGIN` | Content from the screen's sides. |
| `ZY_SECTION` | Between the parts of a screen. |
| `ZY_RELATED` | Between things that go together. |
| `ZY_FOOT_GAP` | Content stays at least this far over the legend. |
| `ZY_LIST_ROW` | A row of a list. |

All of them are constants in `zyper/tokens.h`, with the space scale (`ZY_SPACE_1` to `ZY_SPACE_7`) and the corners (`ZY_RADIUS_PANEL`, `ZY_RADIUS_CARD`, `ZY_RADIUS_ROW`, `ZY_RADIUS_KEY`, `ZY_RADIUS_CHIP`). Write the name and never the number. [Design tokens](tokens.md) has each number.

[The design system](../../docs/system/design.md) says where every color, size, font and picture of ZyperOS comes from. Read it before you draw a screen of your own.

Never count on a width. `ZY_PANEL_W`, the menu panel's 800 units, is wider than a square screen's 768. Ask `zy_screen_of`, and try the app as a 4:3, a 16:9 and a square handheld: [Test without a handheld](test.md).

## Color by role

The player chooses the theme, its background and an accent. `zy_theme_of` gives the theme that is on, as colors by role. Draw by role and never by a color that you typed, and the app follows the player.

![Hello Buttons in the light theme: dark text and soft grey keys on a warm ground](../examples/hello-buttons/shots/1.png "The light theme")

![Hello Buttons in the dark theme: the same screen with light text on a ground that is almost black](shots/test-dark.png "The dark theme, from the same code")

| Role | Use it for |
|---|---|
| `ground` | To clear the screen. |
| `surface` | A panel. |
| `raised` | A key, a chip, a button's slab. |
| `edge` | The line around a surface. |
| `track` | The empty part of a bar. |
| `text`, `text_soft`, `text_dim` | The three steps of text: what is read first, the rows, and what a row only adds. |
| `accent`, `on_accent` | The focus, as a fill, and the text on it. |
| `accent_ink` | The accent as a mark on the ground: the filled part of a bar. |
| `warning` | An error, low battery, an answer that cannot be undone. |
| `favorite` | The heart. |
| `light` | Brightness. |
| `ink`, `scrim` | The black that the system puts under a panel, and that black as solid as the system makes it. |

The theme also says `dark`, true when the dark theme is on.

The accent means one thing: where the cursor is. Do not use it to decorate. On the accent's fill, text is `on_accent` and never `text`: the accent is the player's own choice of ten, and `on_accent` reads on each.

![Hello Buttons with a blue accent: the A key and the right arm of the d-pad are lit in blue while they are held](shots/design-accent.png "A player with a blue accent. The lit key is the accent, and the app chose no color")

What lifts a card or a panel off the ground is `zy_lift`: a soft shadow in the light theme, and light added in the dark theme, where a shadow does not show. The theme chooses, never the app.

## Type

The system's typeface is Lexend, and the library writes it in the system's own sizes, by role. The title and the game title are SemiBold, and the other roles are Regular.

| Role | For |
|---|---|
| `ZY_TEXT_TITLE` | A screen's title, the name under the cursor. |
| `ZY_TEXT_LABEL` | A panel's heading. |
| `ZY_TEXT_MENU` | Rows: what is read. |
| `ZY_TEXT_META` | Captions and second lines. |
| `ZY_TEXT_GAME_TITLE` | SemiBold at meta's size: a name that must stand out among lines in meta. |
| `ZY_TEXT_SUPPORT` | Counts, small facts. |
| `ZY_TEXT_CHROME` | A key's word in the legend, a header. |

- **Nothing on a handheld's screen is written smaller than chrome.** What a player reads, the rows and the lines under them, is in menu and meta.
- **No text is cut to fit.** A narrow place gets a shorter way to say the thing, or the text on more lines: `zy_text_box` and `zy_text_lines` wrap it. A name, which is data, can be cut with its sign or slide under the cursor: `zy_text_fit` does both as the system does.
- **Chinese, Japanese, Korean and Cyrillic** are drawn in the system's faces for them, with no work of yours. An app's pack has its own copy of the library, so an app built with the SDK from before ZyperOS 1.1.3 must be built again to show Cyrillic. The Chinese, Japanese and Korean faces are cut for menus, not for a book: they have the common characters of each language, and a character that no face has is left out with no sign. For long text in these languages, or for a script that the system has no face for, bring a face in your pack. The library sets a line one character after the other and shapes nothing, so a script that joins or reorders its letters, such as Arabic, Hebrew or the Indic ones, cannot be set.
- **For a page of a book, or a face of your own**, `zy_font_open` opens a TrueType or OpenType file of your pack at the size that you say.

## Buttons as printed

Handhelds print their buttons differently: SELECT is a word on one, SE on another and a square on a third. `zy_glyph` draws a button as this handheld prints it, and `zy_button_label` gives its name for a sentence. Never draw a button yourself, and never write "Press START" as fixed words. [The buttons rule](buttons.md) says what each button does.

![Hello Buttons with A and the right arm of the d-pad held: both are lit in the accent](shots/design-held.png "The Pixel 2 prints SE and ST. A and RIGHT are held, so they are lit")

![Hello Buttons as the TrimUI Smart Pro: SELECT and START are a square and a triangle](shots/test-16x9.png "The Smart Pro prints a square and a triangle. The same call drew both")

## The legend

Every screen says what its buttons do, at its foot: each button's glyph and one word. `zy_legend` draws it where the system puts it.

- **One word, with a capital first**: Open, Back, Details. Not a sentence.
- **Only what does something on this screen**, 8 hints at the most. The library leaves out a hint for a button that the handheld does not have.
- **It is one row on most screens, and two rows where the hints do not fit one.** So ask `zy_legend_measure` for its top, and keep the content `ZY_FOOT_GAP` over it. Never count on one row.
- **The word beside X is the system's own.** Take it from `zy_details_word`: it is "Details" in the player's language, and your `i18n` files have no line for it.

```c title="main.c"
const zy_hint hint[] = { { ZY_A, zy_tr(app, "open") }, { ZY_X, zy_details_word(app) } };

zy_legend(app, hint, 2);
```

## Lists

A list moves as the system's lists move. `zy_scroll_press` and `zy_scroll_hold` are the cursor and the window for rows that you draw yourself. Give `zy_scroll_press` every event, and call `zy_scroll_hold` one time a frame. Up and Down go a row at a time, L1 and R1 a window at a time. A press goes round at the ends. A direction that is held goes faster the longer it is held, and stops at the end.

- **A row is `ZY_LIST_ROW` high**, with its words in menu.
- **The row under the cursor is the `accent` fill**, with corners of `ZY_RADIUS_ROW` and its words in `on_accent`. A key drawn on it is `zy_glyph_on_accent`.
- **A long name under the cursor slides** (`ZY_FIT_SLIDE`). Every other long name is cut with its sign (`ZY_FIT_ELLIPSIS`). While a line slides, `zy_sliding` is true after `zy_present`: draw the next frame.
- **The cursor has a sound**: `ZY_SOUND_MOVE` for a step, and `ZY_SOUND_EDGE` where it cannot go. [Art and sound](art-and-sound.md) has each sound.
- **An empty list says what to do**: "Put books in the Books folder." It is never an empty screen.

![A list of teas: the row under the cursor is the accent's fill, and a long name slides in it](shots/design-list.png "The row under the cursor slides its long name. The other long name is cut")

![An item's page: its name as the title, its facts as lines, and a legend with B and X](shots/design-item-page.png "A opens the item's page, and B goes back")

The [List and Details example](examples.md#list-and-details) shows the list, the item page and the menu in one file.

## The Details menu

**X** opens Details on every screen that has something under the cursor: a short menu for that item, which the system draws with `zy_details`. The item's name is its heading. The app's own rows come first, each with a value at its end where it has one. Then come Favorite, with On or Off, and Delete, last and in the warning's color. One note can stand under the rows. Nothing is deleted or marked by a button of its own: [The buttons rule](buttons.md).

![The Details menu in the light theme: the item's name, the app's own row with its value under the cursor, Favorite, and Delete in the warning's color](shots/design-details.png "Details, light")

![The same Details menu in the dark theme](shots/design-details-dark.png "Details, dark")

Draw the frame, then call `zy_details` in the place of that frame's `zy_present`. The same is true for the question and for the keyboard.

## The bottom sheet

What the thing on the screen is set to stands in a sheet at the screen's foot, so the player sees the thing change. `zy_sheet_draw` draws it as the system draws it over a song or a picture: a title, up to three lines, and rows with their values, six in sight. Where there are more rows, a small triangle and a bar at the panel's side say so.

The sheet needs [API level 2](what-an-app-is.md#api-levels). On level 1, use Details.

It is a drawing and no loop. Draw your page, then call `zy_sheet_draw`, in each frame. Up and Down move the cursor, Left, Right and A turn the row's value, and B closes the sheet: your app reads these buttons itself. Keep the number that the call returns and give it back as `top` in the next frame. If you draw a value yourself with `zy_sheet_row_box`, read `zy_time` once a frame and put it in the sheet as `now`, so the value stays on its row while the sheet rises.

## Questions and notices

Before something that stays or cannot be undone, ask as the system asks. An app draws no question of its own: `zy_ask` draws the system's question over the app's frame. `zy_details` only says that the Delete row was taken. Your app asks before it deletes.

![The question Reset Count in the light theme: its heading, the question in two lines, Cancel under the cursor with B's glyph, and Reset in the warning's color](shots/design-question.png "The question, light")

![The same question in the dark theme](shots/design-question-dark.png "The question, dark")

- **The heading is the action**, in Title Case, never a question: "Reset Count".
- **The words are whole sentences** that say what happens: "Set the count of presses back to 0? This cannot be undone."
- **The safe answer is at the left**, under the cursor from the start, and on **B**. A player who presses **A** or **B** and does not read changes nothing.
- **B never starts work.** In most questions the safe answer changes nothing ("Cancel"), so **B** gives it. Where both answers do something ("Keep Both" or "Replace"), set `back` in the question: **B** then gives neither answer, the panel leaves, and `zy_ask` answers `ZY_ANSWER_BACK`. Do nothing that the question was about, and stay where it was asked.
- **The other answer says what it does**: "Reset", "Delete". Set `loses` where it loses what no press brings back, and its word is in the warning's color.
- **A notice** is the same panel with one answer, for what has happened: "That file is gone." What can still be stopped is a question.
- **A question can be cut short** by a pause, by a quit, or by the second card going out. That is no answer (`ZY_ANSWER_CUT`): do nothing that the question was about.

## The keyboard

Text is typed on the system's keyboard, `zy_type`: the same keys and the same sounds as everywhere in ZyperOS. On a square screen it is drawn whole in a smaller unit, and nothing in it is squeezed. It types the letters, digits and signs of ASCII, in every language.

![The system's keyboard on a 4:3 screen: the heading Your Name, the field with Zyper typed, the rows of keys](shots/design-keyboard.png "On a 4:3 screen")

![The same keyboard on a square screen, whole and a little smaller](shots/design-keyboard-square.png "On a square screen")

- **The heading says what is typed**, in Title Case: "Rename", "Your Name".
- **For the name of a file or a folder, set `ZY_TYPE_NAME`.** The signs that no card takes in a name are then not typed.
- **To refuse a text, give a `check`.** The keyboard stays open with one short line under the keys that says why, in the player's language: "That name is taken." What was typed stays, so the player changes a letter and tries again.
- **SELECT leaves the keyboard with nothing taken**, and so does **B** on an empty field. MENU does that on the system's own keyboard, and MENU never comes to an app.

## The status bar and a pop-up line

`zy_statusbar` draws the clock and the battery where the system's own screens have them, as the player set them. It uses the row from 49 to 79 units under the top, `ZY_MARGIN` in from each side. Keep that row clear between them, or put a title there, and draw it on the theme's ground.

For a few words that come and go by themselves, "Copied" or "3 files moved", `zy_popup` shows the system's pop-up line. It has one line or two, and words that need a third line lose it with no sign. The line is the screen's width less 208 units, so a square screen holds the least: write the text for that one, and read it there in your longest language. It stands for `ZY_MS_HOLD_SHORT` with one line and `ZY_MS_HOLD_LONG` with two, and then it fades out. What the player must know before the app goes on is a notice.

![Hello Buttons with the pop-up line in a pill under the status bar](shots/design-popup.png "The pop-up line, under the status bar")

## Motion

ZyperOS is fast, and its motion is short: it says where something went, and then it is over. The system's times, and the curve that each motion moves on, are constants.

| Token | For |
|---|---|
| `ZY_MS_PRESS` | A button glyph that presses in, a key. |
| `ZY_MS_QUICK` | The focus fill between rows, a check. |
| `ZY_MS_MOVE` | A card's step, a panel that opens. |
| `ZY_MS_EXIT` | A panel that closes. |
| `ZY_MS_FADE_OUT` | A notice that goes away. |

- **Every press is answered in the next frame.** A move moves, a press presses, and a press that can do nothing here still gets its sound. A new press turns a motion from where the thing is now, and nothing waits behind it.
- **Move on the system's curves** with `zy_ease`, and time with `zy_time`, so that a scripted run draws the same frames.
- **A still screen draws nothing.** An app that draws only when something changes keeps the handheld cool and its battery long. `zy_poll` never waits, and `zy_present` is the wait of a frame. So a round that draws nothing must wait by itself, `SDL_Delay(10)` or so, or the loop runs a core at full speed.
- **No frame waits for a file.** A picture is started and comes as an event (`zy_image_start`), and a long copy runs on a thread of your own.

## Words

- **Headings and rows in Title Case.** Lines and messages in sentence case, with a full stop at the end.
- **One name for one thing**, on every screen of the app.
- **Button names as printed** (A, START, MENU). A pair with a slash and no spaces: "L1/R1".
- **Counts as "3 / 12".**
- **No exclamation marks.**
- **An error says what happened and what to do**, with no apology: "The card is full. Make room on it, then try again."
- **Your words go in `i18n/<language>.txt`**, one line for each: `key = text`. `zy_tr` reads the line in the player's language, then the line of `i18n/en.txt`, then the key itself. ZyperOS has eleven languages: `en`, `es`, `pt-BR`, `fr`, `de`, `it`, `vi`, `zh-Hans`, `ja`, `ko` and `ru`. A language with no file of its own reads its first part's: `pt-BR` reads `i18n/pt.txt`. The keyboard's words and the system's own words are translated already.

A whole file, from the example `hello-buttons`:

```text title="i18n/pt-BR.txt"
# Hello Buttons em português do Brasil.
presses = Toques
count = Contar
reset = Zerar
reset.heading = Zerar contagem
reset.words = Voltar a contagem de toques para 0? Isso não pode ser desfeito.
cancel = Cancelar
```

## Before you send it

1. Run it as a 4:3, a 16:9 and a square handheld. Nothing is cut, nothing is on top of another thing, and the legend has room.
2. Run it with `ZY_THEME=dark` and with another accent, such as `ZY_ACCENT=blue`. No color is typed.
3. Run it in a language with long words (`ZY_LANG=de`). No text is cut.
4. Hold a direction in every list. It goes faster and stops at the end.
5. Open the system's menu over it (a script's `pause` and `resume`) and leave it. It comes back where it was.
6. Read every legend. X says Details, and nothing is deleted or marked by a button of its own.
