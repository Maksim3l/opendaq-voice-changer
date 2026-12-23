openDAQ voice changer
=====================

Change your voice while you speak, by wiring [openDAQ](https://opendaq.com)
function blocks together. Every block shows what goes in and, below it, what
comes out, coloured by how much it changed.

![The voice changer with a microphone, three effects and a speaker wired together](docs/voice-changer.png)

This is a fork of the [openDAQ Graph GUI](https://github.com/adolenc/opendaq-graph-gui)
by Andrej Dolenc with a new look. The blocks come from the
[openDAQ voice module](https://github.com/Maksim3l/opendaq-voice-module).

## Voices

Click one in the bar at the top:

 - **1950s radio host**
 - **Autotune**
 - **Monster**
 - **Oh my gawd girl**
 - **Robot**
 - **Stadium announcer**

Autotune and Robot work at once. The others speak with a real human voice and
need the AI model, see below.

**Save voice** keeps the blocks you see as a new voice. **New AI voice** records
12 seconds and makes a voice of it. Only use your own voice, or the voice of
someone who agrees. What you make stays in the `voices` folder on your computer
and is ignored by git.

## Start

Get the zip from the [releases](https://github.com/Maksim3l/opendaq-voice-changer/releases),
unpack it and:

 1. Run `Download AI voices.cmd` once. It downloads 2.3 GB.
 2. Run `opendaq-gui.exe`.
 3. Put your headphones on and untick **Mute** on the Speaker Output block.

It needs 64 bit Windows and about 3 GB of free memory for the AI voices. If it
does not start, install the latest
[Visual C++ Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist).

## Use

 - Drag a block from the **Blocks** list on the right, it has a search
 - The **Modules** tab next to it shows which modules are loaded and what they add. **Add module** loads another one, or drop its `.module.dll` on the window
 - The **Renderer** block shows its plot next to the block. Its own window opens with `OpenWindow` in Properties
 - Right-click an empty place to add a block, or drag from an output
 - Drag from an output to an input to connect them. A new wire replaces the old one
 - The power button on a block lets the sound pass unchanged
 - Click the small plot to see more time

## Build

Needs CMake 3.24 and Visual Studio 2022 or later. openDAQ and everything else is
fetched and built with it, so the first build takes a while.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --build build --target human_model   # the AI model, 2.3 GB
./build/bin/opendaq-gui
```

To work on the voice module at the same time, add
`-DFETCHCONTENT_SOURCE_DIR_VOICE_FB_MODULE=<your copy of it>`.

`tools/package.ps1` makes the zip of a release.

## Acknowledgements

 - [openDAQ](https://opendaq.com)
 - [SDL2](https://www.libsdl.org/) for window management and input handling
 - [Dear ImGui](https://github.com/ocornut/imgui) for the overall GUI
 - ImGui node editor was adapted from [this gist](https://gist.github.com/ChemistAion/0cd64b71711d81661344af040c142c1c)
 - [ImPlot](https://github.com/epezent/implot) for plotting data
 - [openDAQ Graph GUI](https://github.com/adolenc/opendaq-graph-gui) by Andrej Dolenc
 - [Hi-Fi TTS dataset](https://www.openslr.org/109) (CC BY 4.0) for the recordings,
   see `voices/CREDITS.txt`
 - The AI models are credited in the
   [voice module](https://github.com/Maksim3l/opendaq-voice-module#credits)
 - [ImSearch](https://github.com/GuusKemperman/imsearch) for searchable combo boxes

## License

Copyright (c) 2025 Andrej Dolenc
Copyright (c) 2026 Maksim Loknar

Licensed under the MIT License.
