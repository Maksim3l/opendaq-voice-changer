#pragma once
#include <functional>
#include <string>

// What a text property asks for, by its name: FilePath, VoiceFile, OutputFolder
enum class PathKind { None, OpenFile, SaveFile, Folder, Module };
PathKind GetPathKind(const std::string& property_name, bool is_output);

// The system's window for choosing it. AskForPath returns at once, and does nothing while that window is already open.
// DeliverPath, called every frame, runs the callback once something is chosen.
bool HasPathDialog();
void AskForPath(PathKind kind, const std::string& current, std::function<void(const std::string&)> on_chosen);
void DeliverPath();
