#pragma once
#include "signal.h"
#include "theme.h"
#include "imgui_internal.h"
#include <opendaq/opendaq.h>
#include <string>
#include <unordered_map>
#include <vector>

bool IsRenderer(const daq::ComponentPtr& component);

// The plot of openDAQ's Renderer block, attached to the right side of its node.
// It follows the properties of the block and is read from the signals on its inputs.
class RendererPlots
{
public:
    void Clear();
    // Room beside the node, at 100 % zoom, in which there may be something to draw
    static ImVec2 Reach() { return ImVec2(1560.0f, 880.0f); }
    void Add(const std::string& uid, const daq::ComponentPtr& component);
    // Follows the wires. Call after a rebuild or when a wire has changed.
    void ConnectSignals();
    void OnDescriptorChanged(const std::string& signal_id);
    // Reads new samples and the properties. Call once per frame.
    void Update();
    void Draw(const std::string& uid, ImDrawList* draw_list, ImRect node, float scale, bool dimmed);

private:
    struct Trace
    {
        std::string id, name;
        OpenDAQSignal live, frozen;
    };

    struct Plot
    {
        daq::ComponentPtr component;
        std::vector<Trace> traces;
        ImVec2 size = ImVec2(480.0f, 360.0f);
        float duration = 1.0f;
        float thickness = 1.0f;
        bool freeze = false, one_plot = false, show_last = false;
        bool custom_range = false, custom_vector_range = false;
        double low = 0.0, high = 0.0, vector_low = 0.0, vector_high = 0.0;
    };

    static void ReadProperties(Plot& plot);
    static void DrawPlot(const Plot& plot, size_t first, size_t count, ImVec2 size, float scale);

    std::unordered_map<std::string, Plot> plots_;
    std::unordered_map<std::string, Plot> old_plots_; // until ConnectSignals, so a rebuild keeps the traces
    double last_values_ = -1.0;
};
