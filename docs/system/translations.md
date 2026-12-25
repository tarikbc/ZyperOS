# Translations

ZyperOS is in ten languages, and its words get to a screen in a different way in each part of it. This page says where the words of each part are, what makes them from their source, and which check holds each. [Translate ZyperOS](../contributing/translate.md) has the translator's side: how to fix a translation and how to add a string.

## The ten languages

English, 简体中文, Español, Português (Brasil), Français, Deutsch, 日本語, Italiano, Tiếng Việt and 한국어, in that order wherever they are listed. Their codes are `en`, `zh-Hans`, `es`, `pt-BR`, `fr`, `de`, `ja`, `it`, `vi` and `ko`.

English is the source of every translation.

Each part keeps its own list of them:

| Part | Its list |
|---|---|
| The launcher, and the pages the handheld serves | `LANGS` in `tools/i18n.py` |
| The website and these docs | `site/i18n/languages.json` |
| The Board | `LANGS` in `portal/src/i18n.js` |
| ZyperOS Installer for Android | The `values` folders in `android/app/src/main/res/` |

## The launcher

Every word a player reads is a block in `res/strings/`, with one line for each language.

```sh title="Terminal"
make strings
```

It runs `tools/i18n.py`, which writes the IDs to `src/i18n_ids.h` and the words of the handheld's web pages to `res/web/i18n/`. Each build also writes the words as tables into `src/i18n_tables.c`, which is never committed. So the words are compiled into the launcher, and it loads no language file when it runs.

- **`T(S_MENU_LANGUAGE)`** is the string in the language that is on. A string from `T()` lasts as long as the program: keep it, never free it.
- **A count** has two forms, one and many. `TN()` picks between them. Chinese, Japanese, Vietnamese and Korean have one form.
- **`%d` and `%s`** are not checked by the compiler in a translated string. `make check-strings` holds every language to English's.

### Which language is on

The language is the setting `language` of the handheld's database, and English until someone picks another. The first step of the tutorial asks for it, and **Language** in **MENU** changes it later. A change shows at once: the launcher takes the other table, opens the fonts that language needs, and starts Diatom again.

The launcher writes the language to two more places on the card:

- **A file named `language`** under `.userdata/`. When the database cannot be read and is made again, the language comes back from this file.
- **`zylang` in `theme.txt`** on the boot partition, for the pictures that show before the launcher runs.

### A language that does not exist

`tools/desk --lang xx` shows a language made from English: every string about 40% longer, with accents, in brackets. A text that does not fit there will not fit in a real language. A build for your computer also prints a line when a string is cut or drawn off the screen, and `make check-i18n-shots` fails on one, in every language and on every handheld's screen.

## Fonts follow the text

The launcher has four sets of fonts: Lexend, which also writes Vietnamese, and one set each for Chinese, Japanese and Korean. A set is opened the first time its language or its text is drawn.

A line can have characters that the font it was asked in lacks: a game named in Japanese, in an English menu. The launcher then draws the line in the first of its sets that has them all. `make check-cjkface` holds that.

`make check-strings` fails when a string has a character that its language's fonts lack. For Chinese and Japanese, whose fonts are cuts with only the characters ZyperOS writes, `make cjk-font` then makes the cut again. [design/DESIGN.md](../../design/DESIGN.md) has the fonts in its section on type.

## Before the launcher runs

The first pictures of a start are drawn by plastron's splash, which has no font. Its words are pictures that a tool made before, one for each language:

| Words | From the strings | Made by |
|---|---|---|
| The line of a first start, and of an update | `boot.setup` and `boot.update` | `design/tools/genfirststart.py` |
| A slow start, its steps, and the check of the card | `boot.slow` and the strings beside it | `design/tools/genbootslow.py` |
| Files of the maker that a TrimUI card lacks | The `boot.closed` strings | `design/tools/genclosed.py` |

The splash knows the language from `zylang`: the boot loader reads it from `theme.txt` and gives it to the kernel's command line. A new card has none, and starts in English.

A change to one of these strings needs its tool run again and the pictures committed. `make check-genbootslow` holds the slow start's. For the two others, run `make check-genfirststart` and `make check-genclosed` yourself: they need Pillow.

## Diatom has no words

Diatom has no font and draws no words. For a notice over a game, the launcher draws the words into a picture, and Diatom shows the picture. [How a game starts](game-start.md) has the socket between the two.

Diatom does get the language, as `--language`, for the cores alone: a core with a menu or options of its own can show them in it.

## The pages the handheld serves

The File Transfer page and the page of NES Player 2 take their words from `res/web/i18n/`, one file for each language, which `make strings` writes from the strings whose IDs begin with `web.` and `play.`. The handheld serves the file of the language that is on, so a page is in the handheld's language and not the browser's.

## The website, these docs and the Board

- **The website and these docs** have tables of English text to translation, in `site/i18n/`. A text with no translation shows in English. `make check-blog` holds the site's and `make check-docs` these docs'. [Translate these pages](../contributing/translate.md#translate-these-pages) has the docs' tables.
- **The Board** has one file for each language in `portal/src/i18n/`, with the English text as the key. Its test fails on a key that a language lacks, on a key that no code uses, and on a value in braces that a translation lost. `make check-board` runs it, and needs Node 22. What people post stays as they wrote it.

## The installers

ZyperOS Installer for Android is translated, in the `values` folders of `android/app/src/main/res/`. Its strings are its own, with the glossary's terms. ZyperOS Installer for a computer is in English only.

## For your change

- **A new string, or a changed one:** [Translate ZyperOS](../contributing/translate.md) says how. It comes with all ten languages, and `make check-strings` holds it.
- **A string that the splash draws** (its ID begins with `boot.`): run its tool again and commit the pictures.
- **A new word on the Board:** add it to the nine files of `portal/src/i18n/`, as [portal/src/i18n/README.md](../../portal/src/i18n/README.md) says.
- **A text that must fit a narrow place:** look at it with `tools/desk --lang xx` before you ask for a review.
- **A new language** is not one column. Each list above gets it, every string gets its line, `res/strings/GLOSSARY.md` gets its terms, a script that Lexend does not write needs its own fonts, and the splash needs its pictures. Post it on the Board first.
