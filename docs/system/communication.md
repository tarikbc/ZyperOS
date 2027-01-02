# How ZyperOS talks to the player

Every message interrupts a game, a song or a thought. This page says which form each one takes, and how its words are written.

The best message is the one that is not needed: the cursor moved, the heart is by the name, the song plays. Before you write one, look if the screen can show it.

## Which form

Ask these in this order, and stop at the first yes.

| Ask | Then it is |
|---|---|
| Can the player see it before the press? | A **value in the row**: "Needs Wi-Fi" |
| Must the player choose, or type something? | A **question**, or the **keyboard** |
| Must the player read it before going on, or is it longer than a toast? | A **page** |
| Does it go on for a while, with a count or steps to follow? | A **page** with its progress. Where it can, the work goes on when the player leaves |
| Is it a level that a key changes? | The **level bar** |
| Is it the system's own news, which no press caused? | **Zyper's bubble** on the home, a **toast** over a game |
| Is it an answer to a press, or to something plugged in or taken out? | A **toast** |

Two messages never share a place. One waits for the other, or gives way to it.

## Before the press: the row says it

![The Connections tab of the menu. Wi-Fi is Off, and Wi-Fi File Transfer and Share Games are dim, with the value Needs Wi-Fi.](../../design/illustrations/communication/row.png "The row says what is missing before it is pressed.")
![The Downloads page while it works: Downloading, 41%, with a count for covers, videos, names, achievements and cheats.](../../design/illustrations/communication/page.png "Long work has a page. It goes on when you leave.")

A row that cannot work now is dim, and its value says what it needs. Nobody has to press it to find out. Use the same two or three words for the same lack everywhere.

## A question waits for an answer

![The question Delete Game: its saves and states, cover and video go too, and this cannot be undone. The cursor is on Cancel, and Delete is red.](../../design/illustrations/communication/question.png "The heading is the action. The cursor is on the safe answer.")
![The keyboard, with the title Wi-Fi password over the field.](../../design/illustrations/communication/keyboard.png "The title says what to type.")

- **Ask only when the answer changes what happens.** Ask before something is lost that no press brings back. Where a press can undo it, do it and say so in a toast.
- **The heading is the action**, "Delete Game", and never "Are you sure?". The text under it names the thing and says what is lost.
- **Each answer says what it does**, "Delete" and not "Yes", and the safe one is on the left with the cursor on it. B gives the safe answer.
- **The keyboard** has a title that says what to type.

An app asks with the same question and the same keyboard, so a player learns them one time.

## A toast answers, and goes

A toast comes in at the top of the screen, stands long enough to be read, and goes on its own. It needs no press and stops nothing.

Does the player need to know why, or do something next?

- **Yes:** a title and a description. The title says what happened, or names the thing. The description says why, or what to do: "Plug in a USB controller", and under it "Player 2 plays on it."
- **No:** a title alone. That is work that goes on now ("Deleting..."), or an event that asks nothing of the player ("Added to Favorites").

Its sign says how it went, so the color never says it alone:

- **A check:** it is done.
- **A cross:** it was tried and did not work. It always has a description.
- **A triangle:** the player has to do something first. It always has a description.
- **No sign:** other news.

The title has no full stop. A description is whole sentences, each with its full stop, and a value such as "Slot 1" has none. A toast has six lines at most, and three over a game, where the game goes on under it. The launcher's own words are never cut: a longer text is a page.

**Work that holds the screen is said before it begins.** "Deleting..." stands for as long as the work takes, and how it ended takes its place. A game that is still loading after half a second shows its loading picture.

## Zyper brings the system's own news

![Zyper on the home, with a thermometer in his bubble: I'm getting hot! Slowing down to cool off.](../../design/illustrations/communication/zyper-news.png "News that asks nothing goes on its own.")
![Zyper on the home: I had to restart! The last start did not finish. Under it, X is Report a Bug.](../../design/illustrations/communication/zyper-waits.png "News with something to do waits for a press.")

Zyper speaks when the handheld has something to say and nobody pressed anything: it gets hot, it had to restart, an update is ready, the downloads are done. He speaks on the home and the shelves, never over a menu. He waits until the player is back there. If the handheld has cooled down by then, he does not say that it was hot.

Two small things are a toast with Zyper on it, and not his bubble: the name of a new song, and the library while it is read again. The player can go on as if they were not there.

He can say "I", and only his bubble can have an exclamation mark. That makes him a friend who tells you something. Keep him for real news: a dog who talks all the time is not heard.

## Over a game

A game does not stop for a message. An alert about the handheld comes first, then an achievement, then a count that moves. Each has its time, and the next one waits for it.

## How the words are written

- **Say what happened, then what to do.** "The cover was not changed. Check the card and try again."
- **Say it in the player's words.** No code, path or name of a program, but for a code that the player can send us.
- **No blame and no apology.** Not "Invalid name" and not "Sorry", but what works: "Try another."
- **One name for one thing**, the one that the menu has.
- **Count on no sound.** UI Sounds can be off, so what a sound says is on the screen too.
- **Leave room for the longest language.** No text is cut to fit.

## Where the rules are

[DESIGN.md](../../design/DESIGN.md) has each form in full: the question in 11.3, the keyboard in 11.5, the level bar in 11.6, the toast in 11.7 and its words in 11.8, Zyper's bubble in 11.23 and 11.70, and the words of every screen in section 12. An app's question and keyboard are in 11.106. What all of it aims at is on [Design values](design-values.md).
