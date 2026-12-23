#pragma once
#include "node_panel.h"
#include "nodes.h"
#include <opendaq/opendaq.h>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

// The blocks to add, drawn as they look before anything is connected. Drag one onto the canvas.
class BlockList
{
public:
    void Render(const daq::InstancePtr& instance, float canvas_scale);
    // Call right after the canvas is drawn, inside its window. Adds the block that was dropped on it.
    void AcceptDrop(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes, ImRect canvas);
    // Shows this list while nothing is selected and Properties otherwise, as long as both are in the same place
    void FollowSelection(bool has_selection);
    // Lists the types again, such as after a module was added
    void Refresh() { is_listed_ = false; }

private:
    struct Entry
    {
        std::string type_id, name;
        NodeCategory category = NodeCategory::Effect;
        bool is_usable = true;
        std::unique_ptr<ImGui::ImGuiNodesNode> node;
    };

    void SwitchTab();
    void List(const daq::InstancePtr& instance);
    void Sort();
    // Makes the block outside of the graph, reads how it looks and drops it again
    void Build(const daq::InstancePtr& instance, Entry& entry);
    void Draw(const Entry& entry, ImDrawList* draw_list, ImVec2 position, float scale);

    std::vector<Entry> entries_;
    size_t built_ = 0;
    bool is_listed_ = false;
    float font_size_ = 0.0f;
    NodePanels panels_;
    char search_[128] = {};
    std::string dragged_;
    ImVec2 grab_; // from the corner of the dragged block, at 100 % zoom
    bool has_selection_ = false;
    bool switch_tab_ = true; // at the start as well
};
