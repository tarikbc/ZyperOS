# Write what people say

A translation is right when a player reads it once, understands it, and does not notice that it is one. This page is for everyone who translates ZyperOS, and for everyone who writes a new English text.

[Translate ZyperOS](translate.md) says where the words are and how to change them. This page says how they should sound.

## Say the meaning, not the words

Before a Game Boy match, a line says what happens to the player's save. In a test version it was this:

- **In English:** Your own saves. What you trade stays.
- **In Portuguese:** Seus saves. O que você trocar fica.

Each Portuguese word is correct, and still a player cannot tell what it means. What stays, and where? It says the English words, and a player needs the meaning. Now it is this:

- **In English:** You play with your own save. Progress and trades are saved.
- **In Portuguese:** Você joga com seu próprio save. O progresso e as trocas ficam salvos.

So do not begin with the words. Read the English, look away from it, and ask: **what would I say to a friend who holds this handheld?** Write that.

## Five ways to hear a translation

These lines were all in ZyperOS or in a test version of it. The words were right, and the line was not.

**It follows the English phrase.** "In turns" is *um de cada vez* to a Brazilian player, one at a time.

- **Before:** Um portátil, dois jogadores, em turnos.
- **Now:** Um portátil, dois jogando um de cada vez.

**It speaks as an office does.** The German line said that the host "has declined the release of the game". The host just does not want to share it.

- **Before:** Der Gastgeber hat die Freigabe des Spiels abgelehnt.
- **Now:** Der Gastgeber will das Spiel nicht teilen.

**It speaks as a program does.** A browser "executes" a second DS for a developer. For an Italian player, it *is* the second DS.

- **Before:** Il browser esegue un secondo DS.
- **Now:** Il browser fa da secondo DS.

**It points at something that is not there.** "PS1 and N64 games lose them." In Spanish, too, nobody knows what "them" is. The new line names the two buttons.

- **Before:** Juegos de PS1 y N64 los pierden.
- **Now:** PS1 y N64 se quedan sin L2 y R2.

**It does not know its place.** "Slideshow in a picture" is what START does while a picture is open: the slideshow starts from that one. The French line said only that there is a slideshow "on an image".

- **Before:** Diaporama sur une image
- **Now:** Diaporama à partir d'ici

## Clear English comes first

An unclear English line becomes ten unclear translations. "Your own saves. What you trade stays." was short, and it was the real fault: the translations only repeated it.

Before you add an English text, check that it says:

- **who does it.** "You play with your own save", not "Your own saves".
- **what happens.** "Progress and trades are saved", not "What you trade stays".
- **what each word points at.** No "it", "them" or "this" without the thing beside it.

Then read it as someone who learned English at school. No wordplay, and no phrase that only works in English. If a translator has to ask what it means, change the English, not only the answer.

## Know what you translate

The same English word can need two translations, so look at three things first:

- **The note.** It is above the string's lines in `res/strings/`, and says where the text shows and what a `%s` holds. A string with no note, or with one that does not help, needs a better note: write it when you know the answer.
- **The place.** A button says what it does, a row names a thing, and a message is a sentence. See it on its screen with `tools/desk --lang` and your language.
- **The room.** A button has less of it than a message. Where the natural line does not fit, look for another natural line, and do not cut words out until it fits. If there is none, the place gets a short form of its own.

## One name for one thing

A player who reads two names looks for two things. In one version, the Vietnamese pages had two words for a clip.

The names are in [res/strings/GLOSSARY.md](../../res/strings/GLOSSARY.md), for each language: the one word for each thing, what is never translated, and how the language speaks to the player. Look there before you choose a word. If the word there is not the one that players use, change it there first, and then everywhere.

## Check how it sounds

1. **Read it aloud**, as the player, without the English beside it. If you would not say it, write it again.
2. **Give it to somebody who plays** and has not seen the English. Ask what will happen. Do not ask if the line is good.
3. **Run the checks.** `make check-strings` finds a text that is missing, and `make check-i18n-shots` one that is cut or too wide for its place. They cannot hear how it sounds.

If nobody who speaks the language has read your lines, say so in the pull request.

## You play, and a line sounds wrong

Tell us. You need no GitHub and no code: [post it on the Board](https://zyperos.com/board/new?kind=bug) and say

- which language, and which screen,
- the line as the screen shows it, or a photo of it,
- what you would say.

The last one helps most. "This sounds strange" is a good report too.
