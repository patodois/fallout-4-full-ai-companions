# For coding agents

Read this before changing anything. It is written so that you can start without reading the whole repository.

- What the project is: `README.md`
- How to build it: `docs/BUILDING.md`
- How a character is made: `package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md`

## Two projects

This one is everything about Fallout 4. The [AI Companion Framework](https://github.com/patodois/ai-companion-framework) is the program beside the game: the model, the voice, speech recognition and memory. It knows nothing of this game. They speak over the link described in its `docs/PROTOCOL.md`.

If the framework needs to know something about the game, send it from `src/game.h`. Never write it there.

The project is called Fallout 4 Full AI Companions. Files, folders and settings use the short name `FullAICompanions`. Keep it: players would lose their settings and memories.

## Where things are

| Path | What it holds |
|---|---|
| `src/main.cpp` | The link, the talks, the settings |
| `src/game.h` | What the framework is told about this game: name, actions, feelings, common words of each language |
| `src/world.h` | The situation around the companion, and the actions |
| `src/happenings.h`, `facts.h` | What happened, and who could notice it |
| `src/remarks.h` | The game's own remarks, and when one becomes ours |
| `src/after.h` | What comes after the words: a question left in silence, a talk of the player's with somebody else that has just ended, and the course of a fight for the `[Combat started]` and `[Combat ended]` marks. No game in it, tested in `test.cpp` |
| `src/hands.h`, `arc.h` | What they do with their hands: give, hand over the game's own gift, use on the player, throw a grenade, cook. One task at a time, over a few seconds. A gesture of offering always goes through here, so it never plays with an empty hand |
| `src/taste.h`, `opinion.h` | What each companion thinks of what you just did, read from the game's own scripts |
| `src/photo.h` | The picture from the companion's eyes |
| `src/body.h`, `gestures.h`, `approach.h` | Gestures, expressions, stopping, turning and walking to the player. While they are held, `Routine` in `main.cpp` tells the game not to run their routine; the hold wears off by itself in 1.5 s and is never saved |
| `src/trail.h` | Where both have just been |
| `src/radio.h`, `music.h` | What is playing on the radio |
| `src/talk_box.h`, `edit.h` | The text box |
| `src/question.h` | A question on screen that pauses the game, in the game's own message box |
| `src/controller.h`, `option.h` | The controller shortcut, and "Talk (AI)" on screen |
| `src/companion.h` | Reading a character's folder |
| `src/xwm.h` | The game's recordings into WAV |
| `src/lips.h`, `mouth.h` | The mouth that follows a voice still being made. `mouth.h` turns sound into the game's 43 mouth shapes with a small network, `mouth.bin`, and has the tests; `lips.h` hands them to the game's own face code. The file holds only learned numbers, no recording. The game's mouth leads the sound by 0.1 s |
| `src/plugin_text.h` | The words of lines whose quest is not running: the game does not keep those in memory, so they are read from the plugin and its table of texts |
| `src/recipe.h`, `recordings.h` | The voice from the player's own game: `voice.txt`, the player's folder, and asking the game for one line's words and sound |
| `src/util.h` | Small pieces that do not need the game |
| `package/` | What is installed: menu, characters, gestures |
| `test.cpp` | Tests without the game |
| `build.py` | Joins the plugin, `package/` and a built framework into one mod folder |

Everything is in English: names, comments, log lines, setting names, file names and guides.

## Rules

1. **The game thread is sacred.** No network, disk or model work in the game's main thread. Work that repeats is a few reads, not a scan. The camera for pictures exists only for the frame of the picture.
2. **Every feature has an option in the menu**: the entry in `config.json`, its default in `settings.ini`, and the code that reads it. All three, or it does not work. Keep existing ids, or players lose their settings.
3. **A character is a folder**, not code: `package/F4SE/Plugins/FullAICompanions/companions/<id>/`, plus one switch in the menu, `bWho_<id>`. A character that is off is the game's own character: ask `Actor()`, never the game directly, so that it stays that way.
4. **Profiles** are in English, in your own words, about 300 of them, adult characters only. Never paste lines from the game. Keep out whatever the game or another mod can change: clothes, weapons, parts, who is alive, what happened in the story, who the player is.
5. **Never commit** keys, recordings, voice samples, anything taken from the game's files, or paths of your own PC. Nothing the player says goes into a log.
6. **Text for the model:** state facts and let it decide. Do not force length, questions or mood, do not give sample lines, and do not claim what the game or another mod may change. What `game.h` sends stays identical between lines, so the provider can cache it.
7. **Tags come from the model, so treat them as untrusted.** Only listed actions exist, and the game's own checks still apply.
8. **A companion knows only what they could have noticed.** Anything else belongs to the unrealistic groups, which are off by default.
9. **Addresses** are for 1.10.163. Check the bytes before patching, and turn the feature off if they differ: another mod may have been there first.

## Common changes

- **A new companion:** two text files and one switch. Follow `HOW-TO-ADD-A-COMPANION.md`.
- **A new option:** the three places of rule 2. The help text says what it does in plain words, not how it works.
- **A new event to notice:** a line in the table of `src/facts.h`, or a listener and a case in `Say`, in `src/happenings.h`. `facts.h` merges events per companion and names the menu option of each group.
- **A new action:** its name and meaning in `src/game.h`, what it does in `src/world.h` (or `src/hands.h` when it takes a few seconds), always through the game's own functions, with a line for how it ended. A character, place or item given to a script goes through `As("Actor", ...)`, with exactly the type that function declares: with any other the game refuses the call and says so only in `Papyrus.0.log`. So check in the game that the thing happened, not only that the call went out.
- **Who can open locks or hack terminals:** `locks=` and `terminals=` in each `companion.ini`; the values are in `HOW-TO-ADD-A-COMPANION.md`. The words the model reads are in `src/lock.h`, with tests in `test.cpp`. How the game does it is `Pick` in `src/world.h`: the game's order event for who the game allows, its own scene for the others.
- **The voice while it is still being made:** `src/stream.h` decides when there is enough to start and has the tests; `src/sound.h` writes what arrives into the sound the game is playing. Where the game does not allow it, whole sentences are used until it closes.
- **Names the microphone should get right:** `speech-names.txt`, one per line. Misheard names are found by their sound, in `program/names.h` of the framework: never add lists of mistakes for one name. `everyday-words.txt` holds the words of the game's own dialogue, without its names; a word that is not there is more likely to be a misheard name.
- **Which lines a voice is made from:** `voice.txt` in the companion's folder. Only numbers, never the sound or the words. Changing it makes every player's folder be made again, unless they put their own recordings there.
- **Gestures for another race:** a `.txt` in `gestures/`. The format is at the top of `game.txt`.

## Before you say it works

1. `test.bat` ends in `TESTS OK`, and `build.bat` ends without errors.
2. `python build.py <empty folder>` makes the mod.
3. What only shows in the game (animation, the picture, the symbol on screen, frame times) has to be seen in the game. If you could not, say so.

Say what you ran and what you could not. One subject per commit, with the message in English.
