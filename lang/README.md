# Translations

`<language>.txt` holds our own texts (menus, messages, notes) in one language, those of all six games together: one place
to correct a text. English and German are in the code; the texts of the games themselves come from your disc and aren't here.

An entry is the English text and its translation:

    [settings_menu.cpp]
    en: Quit the game
    fr: Quitter le jeu

- `[...]` says where the texts below are shown. Lines with `#` are comments.
- An empty translation, or none, shows the English text.
- `%s`, `%u`, `{}` stand for a name or a number. Keep all of them, in the same order.
- `\n` is a new line.
- `de:` between the two lines tells two meanings of one English word apart by the German one ("Off": `Aus` or `Runter`).
- A text of several lines may stand there line by line.
- Keep it about as long as the English: rows and buttons don't grow.

**Try a correction at once:** put your changed `french.txt` beside the game's exe (or the launcher's) and start it. Then send us
the file or the line, in an issue or on Discord.

**Check:** `python lang/check.py` (also one of the unit tests) fails for a text without an entry; `--missing french` prints
those. A language that isn't finished has the line `# incomplete` at its top and may lack some.
**The games' own texts** (their settings pages) stand in `games.list`, written by `python lang/check.py --collect` with the
`src` folders of all six games. After a new or changed text in a game: collect, then translate. A game's test
`language_files` fails until its texts are in there.
The words the games themselves use: `glossary.md`.
