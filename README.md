# Fallout 4 Full AI Companions

![Full AI Companions](docs/cover.jpg)

**Talk to your companions in Fallout 4 with your own words, and hear them answer.**

Type or say anything. They answer in character, remember what you told them, notice what happens on the road, look around when you ask, and do things for you. No dialogue wheel, no fixed lines.

> **Still in development.** It can be played, but it is not finished: expect bugs, keep a save from before you install it, and tell us what went wrong in [Issues](https://github.com/patodois/fallout-4-full-ai-companions/issues).

## Download

You need only one. Both are the whole mod:

| | Size | What you get |
|---|---|---|
| [**With voice**](https://github.com/patodois/fallout-4-full-ai-companions/releases/latest/download/FullAICompanions-WithVoice.zip) | 1.9 GB | Companions speak. Nothing else to install |
| [**Without voice**](https://github.com/patodois/fallout-4-full-ai-companions/releases/latest/download/FullAICompanions-NoVoice.zip) | 1 MB | Companions answer in subtitles. You can install the other one over it later |

[What is new, and older versions](https://github.com/patodois/fallout-4-full-ai-companions/releases)

## Who you can talk to

| | |
|---|---|
| **From the game** | Cait, Codsworth, Curie, Danse, Deacon, Hancock, MacCready, Nick Valentine, Piper, Preston Garvey, Strong and X6-88 |
| **From the add-ons** | Ada, Old Longfellow and Porter Gage, if you have Automatron, Far Harbor and Nuka-World |
| **Dogmeat** | He does not talk, but he knows your tone and simple orders, and answers the way a dog does |
| **From other mods** | [You can add one yourself](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md), without programming |

Codsworth, Curie and Dogmeat are the ones played the most so far. The others are new: if one of them does not sound like themselves, tell us in [Issues](https://github.com/patodois/fallout-4-full-ai-companions/issues).

## What you can do

| | |
|---|---|
| **Just talk** | "What do you make of this place?" "Remember my brother?" Write in any language and they answer in it |
| **Ask for things** | Follow, wait, attack, pick something up, open a door, trade, get into power armor. They decide in character, so they may say no |
| **Set out together** | Ask someone to come along and, if they agree, the game pauses and asks you to confirm. A plain "come here" does not do it, and the story still decides who can join you |
| **Open what is locked** | By the game's own rules: Cait picks locks, Nick Valentine hacks terminals. [You can change who can do what](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md#locks-and-terminals) |
| **Get a hand** | They hand you things, use a Stimpak on you, throw a grenade at the enemy you name, and cook |
| **Ask what they see** | They look at you, ahead, at the sky or behind you, and tell you about it |
| **Be remembered** | Each playthrough has its own memory. Load an older save and they only know what they knew then |
| **Be noticed** | Fights, places, the weather, your wounds. They speak up on their own, and tell you why they like or dislike what you do. They know when a fight started and ended, and whisper when you are hidden with enemies close |
| **Hear them** | An optional voice runs on your PC, with gestures, expressions and lips that follow the words |
| **Be heard** | With a second speech model, they notice how you say it: a whisper, a laugh, a shout, a sigh |
| **A normal conversation** | Short replies, a second try when you leave a question unanswered, and a word of their own after you talk to somebody else |

Everything has a switch in the Mod Configuration Menu. Turn a companion off there and you get the original one back.

## What you need

| | |
|---|---|
| **Fallout 4** | Version 1.10.163, on Windows |
| **Mods** | [F4SE](https://f4se.silverlock.org/) and Mod Configuration Menu |
| **An AI model** | One of those below |

| AI model | What it takes |
|---|---|
| **Online, with a key** | DeepSeek, OpenRouter, OpenAI or Claude. You pay them for what you use |
| **Online, with a plan** | The ChatGPT plan you already have, without a key |
| **On your PC** | Ollama or LM Studio. No bill, but it shares your graphics card or processor with the game |

## How quick it is

Times we measured, with the game open:

| What | On | Time |
|---|---|---|
| **Understanding the player**, a sentence of 2.9 seconds | Core i5-13400F | **0.2 seconds** |
| **First word of the answer** | DeepSeek, online | **0.6 to 0.8 seconds** |
| **Voice**, 4.8 seconds of speech | Radeon RX 6700 XT | **4.2 seconds** |

The voice starts to play while the rest of the line is still being made, so nobody waits for the whole of it.

> **The game may stutter, or freeze for a moment, while a voice is being made.** How much depends on your PC. In the menu, **Smoother Game** lets the game go first on the graphics card, and it is the default.

## Installing

1. Install the zip with your mod manager, like any other mod.
2. In the game, open the Mod Configuration Menu, choose **AI Companion**, then **AI Model**.
3. Choose the service. If it is online, press **AI Key**: the mod's window opens where you paste your key or sign in.
4. Go up to a companion, look at them and choose **Talk (AI)**. For the one travelling with you, press **K** instead, or tap **A** twice on a controller.

The mod's window, where you choose how to connect and test the microphone:

| AI service | Microphone |
|---|---|
| ![The AI service tab](docs/window-service.png) | ![The microphone tab](docs/window-microphone.png) |

## Voice and microphone

| | |
|---|---|
| **Where the voice comes from** | From your own game. The mod copies the few recordings it needs the first time you load a save |
| **Voice model** | [Audio8 TTS Realistic 0.6B](https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF). It was only tested in English |
| **Speaking instead of typing** | Turn on **Speak with the Microphone** in the menu. The model that understands speech is a separate download |
| **Changing the models** | The microphone's, in the menu. The voice's, in a text file |

The details of each one are in [Voice and microphone](docs/VOICE-AND-MICROPHONE.md).

Do you make mods and only want new lines in the voice of a character? [Quality Voice Generator](https://github.com/patodois/fallout-4-quality-voice-generator) is a separate tool for that, with the same voice model.

## Questions

| | |
|---|---|
| **Does it cost money?** | The mod is free, and the voice generator runs on your machine at no cost. The LLM can be your own local model, a ChatGPT subscription or your own API key. With a key, you pay that service for what you use, and the menu has limits |
| **What leaves my PC?** | With an online model: your words, what is going on around you in the game, the companion's notes, and a small picture when they look at something. With a model on your PC, nothing. [More](#what-is-sent) |
| **Is the microphone always listening?** | Not unless you choose it. The sound is turned into text on your PC and is never saved or sent |
| **Where is my key kept?** | In the Windows Credential Manager. Never in the mod, in a save or in a log |
| **Can I read or change what they remember?** | Yes. It is plain text, in `Documents\My Games\Fallout4\FullAICompanions\memory` |
| **Can they join me without the question?** | Yes: turn on **Join Without Asking**, under **What They Can Do**. To keep them from joining at all, turn off **May Ask to Travel with You** |
| **How much of the context is in use?** | It is under **Context Size**, in **AI Model**, for the companion you last talked to |
| **They know something they should not** | Probably a bug. They should know only what they could have seen, heard or been told |
| **Can I add another companion?** | Yes, without programming: it is a folder with two text files. [See how](package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md) |

---

## What is sent

What is going on around you includes the people and usable things nearby, where they are, what people wear, the weapon they hold, and what you are looking at. What people or containers carry is never sent, except what your companion has to give, use or cook with. Pictures can be turned off with *Can Look*. A ChatGPT connection is kept in one file, encrypted for your Windows user.

## For developers

This repository holds everything about Fallout 4: the F4SE plugin, the menu and the characters. The conversations, the voice and the memory live in the [AI Companion Framework](https://github.com/patodois/ai-companion-framework), a program that runs beside the game so that it never holds the game up. The finished mod includes it.

| | |
|---|---|
| **Building** | [docs/BUILDING.md](docs/BUILDING.md) |
| **Coding agents** | [AGENTS.md](AGENTS.md) |
| **Cost record** | `AICompanionFramework-calls.csv`, in `Documents\My Games\Fallout4\F4SE`: when, what kind, tokens and price of each request. No words and no key |
| **When something fails** | `FullAICompanions.log` and `AICompanionFramework-program.log`, in the same folder. They do not hold your conversations |

## License and credits

Copyright (C) 2026 patodois. Free software under the [GNU General Public License, version 3](LICENSE), with an [additional permission](EXCEPTIONS.md) to work together with the game, F4SE and other mods. It comes with no warranty. What it is built with: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

Fallout 4 belongs to Bethesda Softworks. This is an unofficial fan project. The words and voices of the companions are generated by AI.
