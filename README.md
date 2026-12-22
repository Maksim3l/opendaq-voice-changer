openDAQ Graph GUI
=================

A graph-based user interface for [openDAQ](https://opendaq.com).

![Image](https://github.com/user-attachments/assets/a600e20e-7e2f-4e01-92f5-5312948fa25a)

## Features

 - Great for overviews of complex dataflows
 - Responsive user interface with immediate feedback
 - Edit properties of multiple components at once
 - Automatic signal plotting for selected components
 - Quick signal previews on hover
 - Simple connecting and disconnecting of signals
 - Trivial adding of nested function blocks or devices
 - Color-coded components based on their parent device
 - Errors and warnings discoverable at glance

## Getting Started

### Prebuilt Binaries

Nightly prebuilt binaries are available for 64 bit Windows, and Linux on the
[releases page](https://github.com/adolenc/opendaq-graph-gui/releases), on other
platforms you will need to build the project from source. The prebuilt binaries
come with reference function blocks and devices from openDAQ.

### Building From Source

OpenGL dev library is required to build this project.
Other dependencies are fetched and built automatically using CMake.

E.g. to build on Linux, clone the repository and run the following commands
from the project directory:

```sh
mkdir build
cd build
cmake ..
make
./bin/opendaq-gui
```

### AI Voice

The AI Voice block speaks with the voice of a short recording. Its model is a
separate download of about 570 MB:

```sh
cmake --build . --target voice_model   # small and quick, 570 MB
cmake --build . --target human_model   # real human voices, 2.3 GB
./bin/opendaq-gui -c ai
```

Choose a clean recording of 10 to 20 seconds as "Voice file". Only use your own
voice, or one whose owner agrees. The output follows about 0.6 s behind.

## Acknowledgements

 - [openDAQ](https://opendaq.com)
 - [SDL2](https://www.libsdl.org/) for window management and input handling
 - [Dear ImGui](https://github.com/ocornut/imgui) for the overall GUI
 - ImGui node editor was adapted from [this gist](https://gist.github.com/ChemistAion/0cd64b71711d81661344af040c142c1c)
 - [ImPlot](https://github.com/epezent/implot) for plotting data
 - [MeanVC2](https://github.com/ASLP-lab/MeanVC2) (Apache-2.0), exported as
   [MeanVC2-ONNX](https://huggingface.co/kiarina/MeanVC2-ONNX), for the AI Voice
   block. Its speaker encoder is CC BY-SA 3.0 and is not part of this repository
 - [ONNX Runtime](https://onnxruntime.ai) for running that model
 - [ImSearch](https://github.com/GuusKemperman/imsearch) for searchable combo boxes

## License

Copyright (c) 2025 Andrej Dolenc

Licensed under the MIT License.
