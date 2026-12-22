#pragma once
#include <string>

// The system's window for choosing a sound file. Returns an empty path when nothing is chosen.
bool HasFileDialog();
std::string AskForSoundFile();
