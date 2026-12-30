# Adding a companion

A companion is one folder of text. Every companion of the game and its add-ons already has one, and any other mod can ship more:

    Data/F4SE/Plugins/FullAICompanions/companions/<id>/companion.ini
    Data/F4SE/Plugins/FullAICompanions/companions/<id>/profile.txt
    Data/F4SE/Plugins/FullAICompanions/companions/<id>/voice.txt      (optional)

`<id>` uses only a-z, 0-9, `-` and `_`. It keeps this companion's conversation and voice apart from the others.

## companion.ini

    [Companion]
    name=Codsworth
    plugin=Fallout4.esm
    reference=01CA7D
    addressMale=sir
    addressFemale=mum

- `name`, `plugin` and `reference` are required.
- `reference` is the form ID of the placed character (the reference, not the base NPC), in hexadecimal, without the load order digits. For a light plugin, use the last three digits.
- `keepLines` is optional: form IDs of game lines that announce something real, such as "your water is ready". They are never replaced.
- `gift` is optional: the plugin and the form ID of the leveled list with what this companion gives the player, as `Fallout4.esm|06600B`. It works for companions whose `companionactorscript` has `ShouldGivePlayerItems` on. The game's own timer says when the next one is ready (12 to 24 game hours), and the model picks the moment. The lists of the game:

| Companion | Gives | gift |
|---|---|---|
| Codsworth | Purified Water | `Fallout4.esm\|06600B` |
| Curie | Stimpak | `Fallout4.esm\|16FBCB` |
| Piper | sweets and Nuka-Cola | `Fallout4.esm\|093B2C` |
| Hancock | chems | `Fallout4.esm\|183D09` |
| MacCready | ammo of any kind | `Fallout4.esm\|06738B` |
| Strong | raw meat | `Fallout4.esm\|02B743` |
| X6-88 | fusion cells | `Fallout4.esm\|188B1F` |
| Ada | crafting components | `DLCRobot.esm\|01044F` |

The others in the base game have none. Write the line without the backslash.
- `alsoCalled` is optional: other names the player may use, for the option that answers to a name, such as `Nick, Valentine`. The whole `name` always counts.
- `addressMale` and `addressFemale` are what the companion calls the player. Leave them out to let the profile decide.
- `locks` and `terminals` are optional: what this companion can open. See [Locks and terminals](#locks-and-terminals).
- `knowsSecrets=yes` is for someone from the Institute, such as X6-88. Every other companion is told that the Institute is a mystery to them, until the player or their memory says more, and for one of its own that would be wrong.
- `speech=no` is for an animal. No voice and no subtitles: the model answers only with gestures and orders. It gets short rules of its own and only what an animal would notice, and no memory summaries are written. Dogmeat is the example.
- Each companion can be turned off by itself: the setting is `bWho_<id>`, on when it is not there. To put a switch in the menu, add an entry with that id to `MCM/Config/FullAICompanions/config.json`, as Codsworth has.

## profile.txt

Plain text sent to the AI model as the character's instructions: who they are, how they speak, what they believe, what they know and do not know. Around 300 words works well. Write it in your own words; do not paste game scripts. Adult characters only.

The mod already tells the model to stay in character, to speak briefly and aloud, and what is going on around the character. Do not repeat that.

## Voice

No voice comes with a companion, and none should be put in a mod. The recordings come from the player's own copy of the game and stay on the player's PC.

### From the game: voice.txt

Put a `voice.txt` beside `companion.ini` with the numbers of the game's lines that suit each occasion. The first time the player loads a game, the mod takes those lines out of the game, sound and words, in the language that is installed:

    voices = NPCFCurie, RobotCurie

    calm = 1A9707_1, 1A96F8_1, 1A9708_1
    worried = 10F0D8_1, 10F0F4_2, 10F104_1

- A line is its form ID in the plugin and which sentence of it. It is the name of the game's voice file: `Sound\Voice\Fallout4.esm\NPCFCurie\001A9707_1.fuz`.
- The voice follows the first line of an occasion most closely. The other two are optional. What worked best with Codsworth: three lines with the same mood, the one of the occasion.
- `voices` is the game's voice type, the folder of that file. The first is the usual one. Any other is for a body with a voice of its own, and goes in a folder with its name.
- `plugin = Name.esp` when the lines are in another plugin than the companion's. `tone` is what goes into `tone.txt`, below.
- Lines a mod replaced come as the mod has them. A line that is missing, shorter than 0.8 seconds or longer than 15 is skipped, and the log says which.

The folder it makes has a note, `from-your-game.txt`. While the note is there, the folder is made again when `voice.txt` changes. The player who wants to change something deletes the note, and the mod never touches that folder again. It never touches a folder with recordings and no note either.

### By hand

    Documents/My Games/Fallout4/FullAICompanions/voices/<id>/calm.wav   (16-bit PCM, mono)
    Documents/My Games/Fallout4/FullAICompanions/voices/<id>/calm.txt   (the same words, as text)

- `calm` is the one used when nothing else fits. Add one pair for each other occasion you want: `worried`, `cheerful`, `stern`, `urgent`... The file name is the occasion, in a-z, 0-9, `-` and `_`.
- The model reads the list of occasions and picks one for each reply. The voice copies the character and the tone of that recording, so choose clean lines, 5 to 15 seconds, one speaker, no music, at their original sample rate (44.1 kHz is best). Never join lines in one file.
- Up to two more recordings per occasion, `calm.2.wav` and `calm.3.wav` with their own `.txt`, bring the voice closer to the character or give it more expression. The voice follows `calm.wav` most closely. More than three in all is ignored.
- A companion whose voice changes with the body, such as Curie before and after she becomes a synth, can have a folder for that body, named after the game's voice type in small letters: `voices/<id>/robotcurie/calm.wav`. While the game gives them that voice, the folder is used instead. The log names the voice type (`voice in the game`).
- `tone.txt` is optional: 31 numbers, in dB, that correct the timbre from 100 to 9000 Hz on a mel scale.

Without recordings the companion speaks in subtitles.

## What the companion knows and does

Nothing to configure. With every line the mod sends the model where they are, the time and weather, health, weapons, the player's current goals, affinity, a numbered list of who and what is nearby with positions, and where both of them were in the last few seconds. Enemies the companion has no line of sight to are left out. The model may answer with tags, which are never spoken:

- `<do:X>`: follow, wait, stay close, stay near, stay far, attack N, stop fighting, take N, open N, unlock N and hack N (see [Locks and terminals](#locks-and-terminals)), trade, give, join, leave, leave settlement, catch up, and for human companions wear N (power armor) and get out. Carried out with the game's own functions, only for companions that use the game's follower system. It never attacks someone who is not hostile and never steals.
- `<feel:X>`: nice, mean, generous, selfish, peaceful, violent. Sent to the game's own affinity system.
- `<voice:X>`: the occasion of the voice.
- `<see:X>`: player, ahead, self, up, down, left, right, behind. The game draws one small picture from the companion's eyes at that moment, and the model answers from it. Needs a model that accepts images.
- `<look:X>`: turns eyes and head to the player, or to number X of the nearby list, for a moment. Works in combat without changing the aim.
- `<emote:X>` and `<face:X>`: a gesture, or a facial expression.

- `<come:X>`: only `player`. Walks up to the player and stays until the talk ends. Without it they answer from where they are.

The last four kinds go inside a sentence and happen when the voice reaches that word.

## Locks and terminals

A companion who is asked to open something locked does it by the game's own rules, or says it is beyond them. Two lines in `companion.ini` decide what they can do:

    locks=game
    terminals=game

| Value | Meaning |
|---|---|
| `game`, or no line | What the game allows this character |
| `no` | Never, even if the game would allow it |
| `novice`, `advanced`, `expert`, `master` | Up to that level, even if the game gives this character no such skill |

With `game`:

- **Picking locks:** whoever has the game's keyword `Followers_Command_LockPick_Allowed`. In the base game, Cait.
- **Hacking terminals:** whoever has `Followers_Command_HackTerminal_Allowed`. In the base game, Nick Valentine.
- **Robots built with Automatron:** the lockpicking or hacking part on the torso decides. The workbench does not offer those parts to Codsworth.
- Everyone else, Codsworth, Curie and Dogmeat included, can do neither. A mod that gives a character the keyword is followed too.

The game has no skill level per companion. The lock decides the odds of each try, and there are up to four tries per order:

| Lock | Each try |
|---|---|
| Novice | 77% |
| Advanced | 54% |
| Expert | 32% |
| Master | 9% |

Every failed pick of a human companion costs one bobby pin, and without any they cannot try. Something that needs its key, or opens from a terminal, cannot be picked. A key the companion carries always works. What belongs to somebody else is left alone.

The model sees the state in the nearby list, as in `Safe (container, locked: Expert)`, and is told in one line what this companion can do. The orders `unlock {N}` and `hack {N}` are offered only to who can. The player can turn all of this off with "Can Open Locks and Hack".

## Gestures

Nothing to configure for the game's own bodies. `gestures/game.txt` has one set for each kind of body, chosen by the character's race, and the model is told only the names that this body has. Expressions exist only for human faces. To support a new race, or add gestures to one, ship another `.txt` in the same folder; the format is explained at the top of `game.txt`. Gestures do not play during combat, in scenes or while the character uses furniture.

The player can turn orders, affinity and gestures off in the menu.

## Remarks on their own

Nothing to configure for companions that use the game's own system. When the game makes one comment on a place, on something the player did or on nothing at all, the mod silences the recorded line and asks the model for a new one. The game still decides when.

- `occasions.txt` turns the game's reason into a sentence for the model: a topic keyword, or, for idle talk, the conditions that made the game pick that line (kind of place `SAS_`, creatures `SAE_`, a quest, weather, hour, how they feel about the player). The game's own name for the reason goes only to the log.
- The model gets only that fact. What to say, how much, and whether to act (`<do:X>`, `<feel:X>`) is up to it.
- Each reason about what the player does has a wait of its own in the game, shared by everyone, and each companion also waits 5 minutes between two of these remarks. At the usual speed of game time: about 4 minutes for most of them (looting, locks, terminals, swimming, injuries, power armor, workbenches), about 2 and a half hours of play for stealing, chems, dropping something useful, firing for no reason and improving weapons or armor, and 6 hours for an addiction. A mod that changes `CA_CoolDownDays_Short`, `_Medium` or `_Long` changes this.
- **What the player picks up is not sent to the model.** Four reasons still bring a remark now and then, without naming the item: junk (`LootJunk`), something from before the war (`LootPrewarItem`), something rare (`LootEpicItem`) and a searched body (`LootCorpse`). They are never kept as notes.
- A reason that is not listed keeps the game's line, so add the keywords of your companion there or ship them to be added.
- The model never sees the game's line. The recording that was about to play goes only to the voice engine, on the player's PC, as a guide for the intonation.
- Lines that start a scene, combat shouts and answers to orders are never replaced. If the voice or the model is not ready, the game's own line plays.
- Staring at a companion also gets a remark. That moment is the mod's own.

## Languages

A companion speaks any language. Write `profile.txt` in English; the mod names the language on every line. With "Same as You" it is the one the player writes in, told by its alphabet and its everyday words. A line without a clue keeps the language of the talk. It covers every language in the menu; the player can also fix one there.

## What a companion knows about the player

Nothing, at first. Each companion writes a short summary of who the player is, only from what they saw and heard, and updates it as the talks go on. In `profile.txt`, never state who the player is or what they did.

## What belongs in profile.txt

Only what no other mod can change: origin, voice, manners, beliefs. Leave out clothes, weapons, body parts, who is alive and what happened in the story. The mod reads what it can from the game and puts it in the [Situation] note.

## What the companion remembers

Nothing to configure. Each playthrough and companion has one text file on the player's PC:

    Documents/My Games/Fallout4/FullAICompanions/memory/<playthrough>/<id>.txt

- Every exchange is added to the end. The save only holds the number of the last one, so loading an older save takes the companion back to what they knew then.
- When 40 exchanges pile up, the oldest 16 become short facts and moments, written by the player's AI model. A note is kept only if it comes with words copied from the conversation that prove it.
- The player can read and correct the file, delete it, or turn memory off in the menu.

## Checking it

Start the game to the main menu and open `Documents/My Games/Fallout4/F4SE/FullAICompanions.log`. Each folder is listed as loaded, or as ignored with the reason. In game, stand near the character and press the talk key: the talk key reaches whoever is travelling with the player. For anyone else, look at them and choose Talk (AI).
