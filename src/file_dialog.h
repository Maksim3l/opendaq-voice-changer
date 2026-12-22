#pragma once
#include <string>

// What a text property asks for, by its name: FilePath, VoiceFile, OutputFolder
enum class PathKind { None, OpenFile, SaveFile, Folder };
PathKind GetPathKind(const std::string& property_name, bool is_output);

// The system's window for choosing it. Returns an empty path when nothing is chosen.
bool HasPathDialog();
std::string AskForPath(PathKind kind, const std::string& current);
