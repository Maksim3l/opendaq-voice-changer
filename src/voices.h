#pragma once
#include "nodes.h"
#include <opendaq/opendaq.h>
#include <filesystem>
#include <string>
#include <vector>

// A voice is every block between the sources and the outputs, with its settings, kept in a text file.
// Loading one leaves the microphone, the headphones and their settings alone.
class VoiceBar
{
public:
    // Call inside the Nodes window, above the canvas.
    void Render(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes);

    // Both throw with a readable message when they fail.
    static void Save(const daq::InstancePtr& instance, const ImGui::ImGuiNodes& nodes, const std::filesystem::path& file);
    static void Load(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes, const std::filesystem::path& file);

    static std::filesystem::path Folder();

private:
    void ListFiles();

    std::vector<std::filesystem::path> files_;
    double listed_at_ = -10.0;
    std::string current_;
    int fit_in_ = 0; // frames until the new blocks are on the canvas
    char name_[64] = {};
};
