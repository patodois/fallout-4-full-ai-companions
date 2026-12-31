# Voice and microphone

Both are optional. Without them, companions answer in subtitles and you type.

## The voice

A line starts to play while the rest of it is still being made, so the wait is shorter. If your PC is slow at it, the start waits just long enough to avoid gaps. To always hear whole sentences instead, turn off **Start Speaking Sooner** in the menu.

The game may stutter, or freeze for a moment, while a voice is being made. How much depends on your PC.

Lips follow the voice while it is being made. **Lip Sync** turns it off. Robots have no mouth to move.

There are two downloads of the mod, with voice and without, and you need only one. With the first, there is nothing else to install.

**The companion's own voice comes from your game.** The first time you load a save, the mod copies the few recordings it needs out of your own Fallout 4, a matter of seconds, and keeps them in the `voices` folder on your PC. There is nothing to prepare. It only happens once, and **Take Voices From My Game** in the menu turns it off. If you put recordings of your own there, they are left alone: see [Voice](../package/F4SE/Plugins/FullAICompanions/HOW-TO-ADD-A-COMPANION.md#voice).

### Adding the voice by hand

You can also add it to the version without voice:

1. In the menu, **Open Folder** opens `Documents\My Games\Fallout4\FullAICompanions`. Make a folder called `engine` in it.
2. Download the engine and unzip all of it into `engine`.
3. Download the model, put it in `engine` too, and rename it to `voice.gguf`.

This is the approved model, the one the mod was tuned and tested with. It was only tested in English:

| | |
|---|---|
| Model | [Audio8 TTS Realistic 0.6B](https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF), made by [Edge0](https://huggingface.co/Edge0/Audio8-TTS-Realistic-0.6b) |
| File | [`audio8-tts-realistic-0.6b-bf16.gguf`](https://huggingface.co/audio-cpp/Audio8-TTS-Realistic-0.6b-GGUF/blob/main/audio8-tts-realistic-0.6b-bf16.gguf), 1.9 GB |
| License | Apache 2.0 |
| SHA-256 | `77b1025faec0ef371d2c332f25bf1df5fae9f5c51f3b342f99cdf197e71a1394` |
| Engine | [audio.cpp 0.9.9](https://github.com/0xShug0/audio.cpp/releases/tag/v0.9.9), the Windows `vulkan` zip |

## The microphone

It uses the same engine as the voice. The version with voice already has it; for the other one, add only the engine by hand, as above. The model that understands speech is a separate download.

In `Documents\My Games\Fallout4\FullAICompanions`, make a folder `engine\speech` and put in it one or both of these:

| File | Size | |
|---|---|---|
| [`fluid-speech-pro-q8_0.gguf`](https://huggingface.co/Etherll/Fluid-Speech-Pro-GGUF) | 0.9 GB | The one to start with: about twice as fast on the processor |
| [`cohere-transcribe-2.0-nano-q8_0.gguf`](https://huggingface.co/audio-cpp/audio.cpp-gguf/tree/main) | 0.5 GB | Smaller, and a little better with names. Also Chinese, Japanese and Korean |

### Hearing your tone

A second model tells the companion **how** you said it: a whisper, a laugh, a shout, a sigh, a mood. The words still come from the first one. It is optional, and there is no ready-made file yet: you convert it once.

| | |
|---|---|
| Model | [Kitten ASR Small Enhanced](https://huggingface.co/KittenML/kitten-asr-small-enhanced) |
| License | Apache 2.0 |
| File you end up with | `kitten-asr-small-q8_0.gguf`, 1.0 GB, in `engine\speech` |
| Graphics card | 1.3 GB of its memory, 0.3 to 0.5 seconds per line on a Radeon RX 6700 XT |
| Processor | 1.8 GB of memory, about 3 seconds per line on a Core i5-13400F |
| In the menu | **Hear Your Tone**: Off, Graphics Card or Processor. Without the file, nothing changes |

How to convert it: [MODELS.md of the framework](https://github.com/patodois/ai-companion-framework/blob/main/docs/MODELS.md#the-tone-of-the-voice).

### Using it

Turn on **Speak with the Microphone** in the menu. From there, the talk button opens the text box already listening, and the microphone drawn in it shows what is going on:

| The microphone shows | Meaning |
|---|---|
| **Dim** | It is closed |
| **Moving bars** | It hears your voice |
| **Running dots** | It is writing what you said |

Start typing and it closes. To press another button before speaking, turn off **Talk Button Also Opens the Microphone**.

### Talking without any button

There are two ways. Both are off until you turn them on, and both keep the microphone open while you play:

| | |
|---|---|
| **Answer When Called by Name** | Say a line with the companion's name in it, such as "Codsworth, what do you make of this?". Everything else is thrown away on your PC. If you say only the name, the text box opens and listens |
| **Listen to Everything** | Everything you say near a companion who travels with you is heard. **Answers Without Being Called** says how often a line with no name in it goes to the AI model, 50% to begin with; the rest is only remembered, at no cost |

The microphone symbol sits beside the compass. Called by name, it shows up only when a name was understood, until the answer comes; with **Listen to Everything** it stays on screen, dim. The microphone closes in menus, in the game's own conversations and when you leave the game's window, and it ignores what it hears while the companion speaks. Use headphones: other voices from your speakers can be taken for yours.

Names such as Codsworth or MacCready are often misheard. The mod compares how each strange word sounds with the names of the game, and the companion you are talking to comes first. The names are in `speech-names.txt`, in `F4SE\Plugins\FullAICompanions`. You can add names from your other mods to it.

## Changing the models

**The microphone's:** choose it in the menu, under **Speech Recognition**. **Best Available** takes Fluid Speech Pro if you have it, then Cohere Transcribe.

**A different voice, or a speech model that is not in the menu:** write it in `settings.ini`, in that same folder, and start the game again:

    [Voice]
    model=C:\path\to\another-voice.gguf
    family=longcat_audiodit2

    [Microphone]
    model=C:\path\to\another-model.gguf
    family=granite5asr

`family` is the kind of model: the name of its file in the engine's `model_specs` folder, without `.json`. The voice has to be one that can copy a recording. The microphone's window says when the model did not start. Take the lines out to go back.
