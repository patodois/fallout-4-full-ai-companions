# Fallout 4 Full AI Companions

**Talk to your companions in Fallout 4 with your own words, and hear them answer.**

Type or say anything. They answer in character, remember what you told them, notice what happens on the road, look around when you ask, and do things for you. No dialogue wheel, no fixed lines.

Codsworth and Curie are ready to play, Curie both as a robot and as a synth. Dogmeat is in too: he does not talk, but he knows your tone and simple orders, and answers the way a dog does. More will follow.

> **Still in development.** There is no download to install yet, and it only works on Fallout 4 version 1.10.163.

## What you can do

- **Just talk.** "What do you make of this place?" "Remember my brother?" "Wait here, I will be right back." Write in any language you like and they answer in it.
- **Ask for things.** Follow, wait, attack, pick something up, open a door, trade, get into power armor, move to a settlement. They decide in character, so they may say no.
- **Open what is locked, if they know how.** By the game's own rules: Cait picks locks, Nick Valentine hacks terminals, a robot does what its parts allow, and the others tell you it is beyond them. [You can change who can do what](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md#locks-and-terminals) in a text file.
- **Lend a hand.** They can hand you something they carry, use a Stimpak or other aid on you, throw a grenade at the enemy you name, and cook at a cooking station.
- **Ask what they see.** They look at you, ahead, at the sky or behind you, and tell you about it.
- **Be remembered.** Each playthrough has its own memory. Load an older save and they only know what they knew then.
- **Travel with someone who notices.** Fights, places, the weather, your wounds, a stolen teddy bear. Now and then they speak up on their own, and when you do something they like or dislike, they tell you why.
- **Hear them.** An optional voice runs on your PC, with gestures and expressions to go with the words. No voice recordings come with it.

Everything has a switch in the Mod Configuration Menu. Turn a companion off there and you get the original one back.

## What you need

- Fallout 4 version 1.10.163, on Windows
- [F4SE](https://f4se.silverlock.org/) and Mod Configuration Menu
- An AI model to do the thinking. Choose one:
  - **Online, with a key:** DeepSeek, OpenRouter, OpenAI or Claude, with a key from your own account there. Light on your PC, and you pay them for what you use.
  - **Online, with your ChatGPT plan:** you sign in on OpenAI's page, and lines count towards the usage of your plan.
  - **On your PC:** Ollama or LM Studio. No key and no bill, but it shares your graphics card or processor with the game.

The voice and the microphone are optional. The mod comes in two versions, with voice and without: download only one. See [Voice and microphone](#voice-and-microphone).

## First steps

1. Install the mod like any other. There is nothing else to install for text conversations.
2. In the game, open the Mod Configuration Menu, choose **AI Companion**, then **AI Model**.
3. Choose the service. If it is online, press **AI Key**. The mod's window opens where you paste your key, or sign in with your ChatGPT plan, all on the same page.
4. Go up to Codsworth or Curie, look at them and choose **Talk (AI)**. For the one travelling with you, press **K** instead, or tap **A** twice on a controller.

You can change the key and the button in the same menu.

## Voice and microphone

Without them, companions answer in subtitles and you type.

### The voice

A line starts to play while the rest of it is still being made, so the wait is shorter. If your PC is slow at it, the start waits just long enough to avoid gaps. To always hear whole sentences instead, turn off **Start Speaking Sooner** in the menu.

**There are two downloads, and you need only one of them.** Both are the whole mod:
- **With voice** (about 1.5 GB): the engine and the model below are already in place. There is nothing else to install.
- **Without voice** (a few MB): companions answer in subtitles. To hear them later, install the other one over it.

**The companion's own voice comes from your game.** The first time you load a save, the mod copies the few recordings it needs out of your own Fallout 4, a matter of seconds, and keeps them in the `voices` folder on your PC. There is nothing to prepare. It only happens once, and **Take Voices From My Game** in the menu turns it off. If you put recordings of your own there, they are left alone: see [Voice](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md#voice).

**By hand:** you can also add the voice to the version without it, in two downloads. In the menu, **Open Folder** opens `Documents\My Games\Fallout4\FullAICompanions`. Inside it, make a folder called `engine`. Unzip all of the engine into it, then put the model there too and rename it to `voice.gguf`.

This is the approved model, the one the mod was tuned and tested with. It was only tested in English:

| | |
|---|---|
| Model | [Audio8 TTS Realistic 0.6B](https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF), made by [Edge0](https://huggingface.co/Edge0/Audio8-TTS-Realistic-0.6b) |
| File | [`audio8-tts-realistic-0.6b-q8_0.gguf`](https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF/blob/main/audio8-tts-realistic-0.6b-q8_0.gguf), 1.4 GB |
| License | Apache 2.0 |
| SHA-256 | `e8a2402b50341b12316f94e78afd8b69d38010c5d3ba3878d64ca8f9ea90a930` |
| Engine | [audio.cpp 0.9.9](https://github.com/0xShug0/audio.cpp/releases/tag/v0.9.9), the Windows `vulkan` zip |

### The microphone

It uses the same engine as the voice. The version with voice already has it; for the other one, add only the engine by hand, as above. The model that understands speech is a separate download.

In `Documents\My Games\Fallout4\FullAICompanions`, make a folder `engine\speech` and put in it one or more of these, from [this page](https://huggingface.co/audio-cpp/audio.cpp-gguf/tree/main):
- `cohere-transcribe-2.0-nano-q8_0.gguf` (0.5 GB): the most accurate, ten languages.
- `parakeet-tdt-0.6b-v3-q8_0.gguf` (0.9 GB): eight languages, Russian among them.

Then turn on **Speak with the Microphone** in the menu. From there, the talk button opens the text box already listening, and the microphone drawn in it shows what is going on: dim is closed, moving bars are your voice, running dots mean it is writing. Start typing and it closes. To press another button before speaking, turn off **Talk Button Also Opens the Microphone**.

There are two ways to talk without any button. Both are off until you turn them on, and both keep the microphone open while you play:
- **Answer When Called by Name:** say a line with the companion's name in it, such as "Codsworth, what do you make of this?". Everything else is thrown away on your PC. If you say only the name, the text box opens and listens.
- **Listen to Everything:** everything you say near a companion who travels with you is heard. **Answers Without Being Called** says how often a line with no name in it goes to the AI model, 50% to begin with; the rest is only remembered, at no cost.

A dim microphone stays on screen while it is open. It closes in menus, in the game's own conversations and when you leave the game's window, and it ignores what it hears while the companion speaks. Use headphones: other voices from your speakers can be taken for yours.

Names such as Mirelurk or MacCready are often misheard, so the mod corrects them from a list, `speech-names.txt`, in `F4SE\Plugins\FullAICompanions`. You can add names from your other mods to it.

### Changing the models

**The microphone's:** choose it in the menu, under **Speech Recognition**. **Best Available** takes the most accurate one you have.

**A different voice, or a speech model that is not in the menu:** write it in `settings.ini`, in that same folder, and start the game again:

    [Voice]
    model=C:\path\to\another-voice.gguf
    family=longcat_audiodit2

    [Microphone]
    model=C:\path\to\another-model.gguf
    family=granite5asr

`family` is the kind of model: the name of its file in the engine's `model_specs` folder, without `.json`. The voice has to be one that can copy a recording. The microphone's window says when the model did not start. Take the lines out to go back.

## Questions

**Does it cost money?**
The mod is free, and the voice generator runs on your machine at no cost. The LLM can be your own local model, a ChatGPT subscription, your own API key or a Fiandra account. With a key, you pay that service for what you use: the menu limits how many lines you send per minute and per session, and can keep a record of what each one used.

**What leaves my PC?**
With an online model: your words, what is going on around you in the game, and the companion's notes about you. What is going on includes the people and usable things nearby, where they are, what people wear, the weapon they hold, and what you are looking at. What people or containers carry is never sent, except what your companion has to give, use or cook with. A small picture goes too when the companion looks at something. You can turn that off with *Can Look*. With a model on your PC, nothing leaves it.

**Is the microphone always listening?**
Not unless you choose it. The microphone is off until you turn it on in the menu. It opens only when you press the talk button, and it closes when you go quiet, start typing or close the box. Two more options, off by default, keep it open while you play: **Answer When Called by Name** and **Listen to Everything**. In every case the sound is turned into text on your PC and is never saved or sent; only the text meant for a companion goes to the AI model.

**Where is my key kept?**
In the Windows Credential Manager. A ChatGPT connection is kept in one file, encrypted for your Windows user. Neither is ever in the mod, in a save or in a log.

**Can I read or change what they remember?**
Yes. It is plain text, in `Documents\My Games\Fallout4\FullAICompanions\memory`. Correct it, delete it, or turn memory off in the menu.

**They know something they should not. Is that a bug?**
Probably. They should know only what they could have seen, heard or been told. A few things no one could know, such as critical hits or your level, are options that come turned off.

**Can I add another companion?**
Yes, and without programming: a companion is a folder with two text files. See [how to add a companion](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md).

---

## For developers

The rest of this page is only for people who want to build or change the mod.

- **How it is made.** This repository holds everything about Fallout 4: the F4SE plugin, the menu and the characters. The conversations, the voice and the memory live in a second project, the [AI Companion Framework](https://github.com/patodois/ai-companion-framework), a program that runs beside the game so that it never holds the game up. The finished mod includes it.
- **Building:** [docs/BUILDING.md](docs/BUILDING.md).
- **Coding agents:** start with [AGENTS.md](AGENTS.md).
- **Cost record:** `Documents\My Games\Fallout4\F4SE\AICompanionFramework-calls.csv` gets one line per request: when, what kind (`talk`, `remark`, `picture`, `memory`), tokens, and the price when it is known. No words and no key.
- **When something fails:** `FullAICompanions.log` and `AICompanionFramework-program.log`, in the same folder. They do not hold your conversations.

## License and credits

Copyright (C) 2026 patodois. Free software under the [GNU General Public License, version 3](LICENSE), with an [additional permission](EXCEPTIONS.md) to work together with the game, F4SE and other mods. It comes with no warranty. What it is built with: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

Fallout 4 belongs to Bethesda Softworks. This is an unofficial fan project. The words and voices of the companions are generated by AI.
