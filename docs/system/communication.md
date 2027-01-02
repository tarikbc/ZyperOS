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
| Is it anything else, short, that the player should know? | A **toast** |

There is one toast for all short news: the answer to a press, a card taken out, the handheld that gets hot, an update that is ready. So a player learns one place to look.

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

## A toast says it, and goes

A toast comes in at the top of the screen, with an icon of what it is about. It stands long enough to be read, and goes on its own. It needs no press and stops nothing.

Does the player need to know why, or do something next?

- **Yes:** a title and a description. The title says what happened, or names the thing. The description says why, or what to do: "Plug in a USB controller", and under it "Player 2 plays on it."
- **No:** a title alone. That is work that goes on now ("Deleting..."), or an event that asks nothing of the player ("Added to Favorites").

Its sign says how it went, so the color never says it alone:

- **A check:** it is done.
- **A cross:** it was tried and did not work. It always has a description.
- **A triangle:** the player has to do something first. It always has a description.
- **No sign:** other news.

![A toast with a camera and a check: Saved to Pictures.](../../design/illustrations/communication/toast-done.png "It is done, and there is nothing to do next.")
![A toast with a trash can and a cross: Nothing was deleted. Check the card and try again.](../../design/illustrations/communication/toast-failed.png "It did not work, and the description says what to do.")

![A toast with a card and a triangle: Not enough room on the card. Delete something, then try again.](../../design/illustrations/communication/toast-first.png "The player has to make room first.")
![A toast with a trash can and no sign: Deleting...](../../design/illustrations/communication/toast-plain.png "Work that goes on now.")

The title has no full stop. A description is whole sentences, each with its full stop, and a value such as "Slot 1" has none.

**It is short.** In English a toast has three lines at most, and its title is one of them. Another language may need a fourth. Over a game or a port it is three in every language, because the game goes on under it. Do not cut a text that is longer: write it shorter, or give it a page.

**Its icon is of the thing**, a card, a battery, a song, and never only of the mood. A new kind of news gets an icon of its own.

**Work that holds the screen is said before it begins.** "Deleting..." stands for as long as the work takes, and how it ended takes its place. A game that is still loading after half a second shows its loading picture.

## Where Zyper speaks

![Zyper on the home: I had to restart! The last start did not finish. Under it, X is Report a Bug.](../../design/illustrations/communication/zyper-waits.png "He waits for a press, because there is something to do.")

Zyper is the friend who shows a new player around, so he speaks in the tutorial, and when the first games are on the card. He also speaks after a restart that nobody asked for. That one is no toast: it waits for a press, and X opens Report a Bug.

All other short news comes as a toast.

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

[DESIGN.md](../../design/DESIGN.md) has each form in full: the question in 11.3, the keyboard in 11.5, the level bar in 11.6, the toast in 11.7 and its words in 11.8, the message after a restart in 11.70, and the words of every screen in section 12. An app's question and keyboard are in 11.106. What all of it aims at is on [Design values](design-values.md).
