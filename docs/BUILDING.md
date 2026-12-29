# Building

You need Windows, Python 3, Visual Studio 2022 Build Tools with C++, CMake, Ninja, [vcpkg](https://github.com/microsoft/vcpkg), [CommonLibF4](https://github.com/Ryan-rsm-McKenzie/CommonLibF4) at commit `67173f8`, and the [AI Companion Framework](https://github.com/patodois/ai-companion-framework), both beside this folder:

    git clone https://github.com/patodois/ai-companion-framework ../ai-companion-framework
    git clone https://github.com/Ryan-rsm-McKenzie/CommonLibF4 ../CommonLibF4
    git -C ../CommonLibF4 checkout 67173f8
    git -C ../CommonLibF4 apply <this repository>/patches/commonlibf4.patch

The patch is one line: without it a reference count in CommonLibF4 is not atomic.

Then, in a *x64 Native Tools Command Prompt for VS 2022*, with `VCPKG_ROOT` set:

    ..\ai-companion-framework\build.bat account    the program beside the game, with the account option of the menu
    build.bat                              the plugin
    test.bat                               the tests that need neither the game nor a model
    python build.py <output folder>        the mod, ready to install, without the voice

A release is two files, and a player installs only one of them: the mod without the voice, and the same mod with it. The second takes the unzipped [audio.cpp 0.9.9](https://github.com/0xShug0/audio.cpp/releases/tag/v0.9.9) and the approved model (see the README):

    python build.py "Full AI Companions (no voice).zip"
    python build.py "Full AI Companions (with voice).zip" <engine folder> <model.gguf>

If the framework is somewhere else, set `FRAMEWORK_DIR` to its folder.

`test.bat` also reads song names from the game's files when `Fallout4Path` points to the game folder.
