# Design values

ZyperOS is for playing games and enjoying your media: movies, video clips and songs. It should feel as finished as the best consoles you can buy.

Five values decide every screen, every word and every sound: speed, ease of use, simplicity, familiarity, and attention to the smallest details. They are what we aim at. Where ZyperOS is not there yet, that is a bug or an idea for [the Board](https://zyperos.com/board), never a reason to lower the aim.

Each picture marked **Do** is a part of a screen that ZyperOS draws. Each picture marked **Don't** is that same part, broken on purpose for this page. A dashed line goes around a fault that is in one place. These broken versions were made for this page and are no screens of ZyperOS.

## Speed

**Every press gets its answer in the next frame.** The cursor moves, a button sounds, a panel starts to open. Work that takes longer starts at once, says what it does, and never holds the buttons. A feature that makes the rest of the system slower is not finished.

![Do: a menu before and after Down is pressed. The cursor was on Search Games and is now on Play Time.](../../design/illustrations/values/press-do.png "The cursor is on the next row.")
![Don't: the same menu before and after Down is pressed. The cursor is still on Search Games.](../../design/illustrations/values/press-dont.png "Nothing changed after the press.")

- **What is wrong:** the press has no answer.
- **Why it matters:** the player presses again, and then both presses count. A system that answers late feels broken, even when it does the right thing.

## Ease of use

**A person who picks up the handheld for the first time can play without a guide.** The best choice is already made. Each screen says what to do next, in words that a player uses. What can be done on the handheld does not ask for a computer.

### An empty screen says what to do

![Do: a card with no games. The title is Add your games, and two panels give three short steps each, for a USB cable and for Wi-Fi.](../../design/illustrations/values/start-do.png "What to do, in three steps, and the button that does it.")
![Don't: the same screen says Error: no ROMs found, with the path of a folder and a code. The rest is empty.](../../design/illustrations/values/start-dont.png "A fault, a path and a code.")

- **What is wrong:** the screen says what the program found, not what the player can do.
- **Why it matters:** this is the first minute with ZyperOS. Nothing is broken, but the player thinks so.

### A question says what happens

![Do: the question Delete Game says that the saves, the states, the cover and the video go too, and that this cannot be undone. The cursor is on Cancel.](../../design/illustrations/values/question-do.png "What is lost, and the cursor on the safe answer.")
![Don't: the same question says only Are you sure?, and the cursor is on Yes.](../../design/illustrations/values/question-dont.png "No facts, and the cursor on the answer that deletes.")

- **What is wrong:** the question does not say what is lost, and one quick press loses it.
- **Why it matters:** a save can be forty hours of a game.

### A toast says why, or what to do next

A toast is the small message that comes in over a screen and goes away on its own. For each one, ask: does the player need to know why, or do something next?

- **Yes:** a title and a description. The title says what happened, or names the thing. The description says why, or what to do: "Plug in a USB controller", and under it "Player 2 plays on it."
- **No:** a title alone. That is work that goes on now ("Deleting..."), or an event that asks nothing of the player ("Added to Favorites").

A toast with the cross (it did not work) or the triangle (do something first) always has a description. The title has no full stop. A description is whole sentences, each with its full stop, and a value such as "Slot 1" has none.

A toast has three lines at most in English, its title among them, and four in any other language. It says first what to do; the page it is about says the rest. A longer text, a question, and what must be read before the player goes on are pages. Section 11.8 of [DESIGN.md](../../design/DESIGN.md) has the rules for messages.

## Simplicity

**Each screen does one thing.** Before you add a setting, ask if the system can decide it. Before you add a screen, ask if one that is there can do the job. Simplicity is lost a little at a time, by additions that each looked fine, so every one has to earn its place.

![Do: the Display tab of the menu in a game has four rows: Display, Shader, Screen Colors and On-Screen Stats.](../../design/illustrations/values/settings-do.png "Four rows, each one a thing that a player sees.")
![Don't: the same tab has nine small rows, among them Sync Source, Frame Delay, Buffer Count and Thread Affinity.](../../design/illustrations/values/settings-dont.png "Nine rows, and most of them are questions for the developer.")

- **What is wrong:** the screen hands the player decisions that the system must make.
- **Why it matters:** the one row that the player came for is lost among eight others, and a wrong value makes the game run worse.

A choice that players do want is welcome. Give it a good default, a plain name, and a place where it is not in the way.

## Familiarity

**A player learns a thing one time.** The same button does the same thing everywhere, one thing has one name, and a new screen works like the ones that are there. An update keeps what the player set up.

### One button, one meaning

![Do: the foot of the Wi-Fi panel and the foot of a shelf of games. On both, X is Details.](../../design/illustrations/values/button-do.png "X is Details on both screens.")
![Don't: on the Wi-Fi panel X is Forget. On the shelf of games X is Details.](../../design/illustrations/values/button-dont.png "X removes a network here, and opens Details there.")

- **What is wrong:** one button has two meanings.
- **Why it matters:** the player presses X to read about the network, and the handheld forgets its password. Forget is a row in Details.

[DESIGN.md](../../design/DESIGN.md) has the table of what each button does, in section 11.4, with the few exceptions and the reason for each. `make check-buttonrule` holds the launcher to it.

### One thing, one name

![Do: the row Downloads in the menu, and the page that it opens, with the title Downloads.](../../design/illustrations/values/name-do.png "The row and the page have one name.")
![Don't: the row Downloads in the menu, and the page that it opens, with the title Scraper Queue.](../../design/illustrations/values/name-dont.png "The row says Downloads, and the page says Scraper Queue.")

- **What is wrong:** the page does not have the name of the row that opened it.
- **Why it matters:** the player thinks that it is the wrong page and goes back.

## Attention to the smallest details

**One pixel, one frame, one word, one sound.** Few people report that a row is a few units too far to the right. They only feel that the system is less finished. If something looks slightly wrong to you, it is wrong: find out why, and repair it.

### Alignment

![Do: six rows of the Display tab. All names start on one line at the left, and each value stands level with its name.](../../design/illustrations/values/line-do.png "One edge on the left, and each value level with its name.")
![Don't: the name Home Screen starts a little too far to the right, and the value A to Z stands lower than its name.](../../design/illustrations/values/line-dont.png "One name 12 units to the right, one value 9 units too low.")

- **What is wrong:** one name is off the left edge, and one value is off its baseline.
- **Why it matters:** the eye follows edges. One row out of line makes the whole list look careless.

### Spacing

![Do: six rows of the Help tab with the same space between all of them.](../../design/illustrations/values/space-do.png "The same step from row to row.")
![Don't: What's New is too close to Show Tutorial, and Suggest an Idea is too close to Report a Bug.](../../design/illustrations/values/space-dont.png "A different step after each row.")

- **What is wrong:** the rows are not the same distance apart.
- **Why it matters:** space says what belongs together. Here it makes two groups that mean nothing. Take each distance from the layout tokens, and never type one.

### Whole words

![Do: a list on the Downloads page. Names and Details and 150 to download are whole.](../../design/illustrations/values/words-do.png "Every word is whole.")
![Don't: the same list, with Names and D and 150 to dow, each cut with three dots.](../../design/illustrations/values/words-dont.png "Two texts are cut to fit.")

- **What is wrong:** the system cuts its own words.
- **Why it matters:** a cut word loses its meaning, and other languages have longer words than English. Find a shorter way to say it, or give it more lines. `make check-i18n-shots` looks at the screens in every language.

### Sharp pixel art

![Do: Zyper's head, enlarged. Every cell is a sharp square of one color.](../../design/illustrations/values/sprite-do.png "Each cell is on whole pixels.")
![Don't: the same head, blurred. The cells run into each other and the outline is soft.](../../design/illustrations/values/sprite-dont.png "The picture was resized, and its cells are blurred.")

- **What is wrong:** a finished picture was made smaller and larger again, so its cells are not on whole pixels.
- **Why it matters:** a pixel artist chose each cell. Draw the sprite again from its source at the size you need: [One picture at each size](design.md#one-picture-at-each-size).

### Capitals

![Do: the rows Search Games, Play Time, Random Game and Downloads, each word with a capital first.](../../design/illustrations/values/capital-do.png "Every row in Title Case.")
![Don't: the rows Play time, random game and DOWNLOADS, each with its own rule for capitals.](../../design/illustrations/values/capital-dont.png "Three rows, three rules.")

- **What is wrong:** each row has its own rule for capitals.
- **Why it matters:** it looks like three people made one menu and did not talk. Rows and headings are in Title Case in English, and a message is a sentence. Section 12 of [DESIGN.md](../../design/DESIGN.md) has the rules for words.

## When two values pull apart

Choose what gets the player into the game, or the song, sooner.

## Before you send a change

Look at your screen on a handheld, or at its size on your computer, and ask:

- **Speed:** does every press show or sound something at once?
- **Ease of use:** does a person who never saw this screen know what to do?
- **Simplicity:** what can you take away?
- **Familiarity:** does each button, and each word, mean here what it means everywhere else?
- **Details:** are the edges, the gaps, the words and the capitals right, in the light and the dark theme, and in the longest language?

Then go through section 13 of [DESIGN.md](../../design/DESIGN.md), the list a new screen is checked against.

## Where the rules are

This page says what we care about. These say how it is done:

- [The design system](design.md): where each color, size, font, picture and sound comes from, and what checks it.
- [DESIGN.md](../../design/DESIGN.md): the drawing principles, and every part a screen is built from.
- [Design rules](../../sdk/docs/design.md): the same for an app.

`make design-values` draws the pictures on this page again from the launcher.
