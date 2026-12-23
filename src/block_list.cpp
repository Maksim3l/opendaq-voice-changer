#include "block_list.h"
#include "ImGuiNotify.hpp"
#include "utils.h"
#include <opendaq/module_manager_utils_ptr.h>
#include <algorithm>
#include <cctype>

static const char* DragType = "BLOCK_TYPE";

static std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

void BlockList::List(const daq::InstancePtr& instance)
{
    is_listed_ = true;
    try
    {
        for (const auto& [id, type] : instance.getAvailableFunctionBlockTypes())
        {
            Entry entry;
            entry.type_id = id.toStdString();
            if (std::any_of(entries_.begin(), entries_.end(), [&](const Entry& known) { return known.type_id == entry.type_id; }))
                continue;
            entry.name = type.getName().assigned() && type.getName().getLength() > 0 ? type.getName().toStdString() : entry.type_id;
            entry.category = GuessCategory(entry.type_id);
            entries_.push_back(std::move(entry));
        }
    }
    catch (const std::exception& e)
    {
        ImGui::InsertNotification({ImGuiToastType::Error, DEFAULT_NOTIFICATION_DURATION_MS, "Failed to get available function blocks: %s", e.what()});
    }
    Sort();
}

void BlockList::Sort()
{
    std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) { return a.category != b.category ? a.category < b.category : a.name < b.name; });
}

void BlockList::Build(const daq::InstancePtr& instance, Entry& entry)
{
    std::vector<ImGui::ImGuiNodesIdentifier> inputs, outputs;
    std::vector<SignalKind> kinds;
    ImGui::ImGuiNodesStyle style;
    style.title = entry.name;
    try
    {
        // Without a parent it is in no graph, and the audio blocks leave the microphone and the speakers alone.
        const daq::ModuleManagerUtilsPtr modules = instance.getContext().getModuleManager().asPtr<daq::IModuleManagerUtils>();
        const daq::FunctionBlockPtr block = modules.createFunctionBlock(entry.type_id, nullptr, nullptr, entry.type_id);
        for (const daq::InputPortPtr& port : block.getInputPorts())
            inputs.push_back({port.getName().toStdString(), port.getGlobalId().toStdString()});
        for (const daq::SignalPtr& signal : block.getSignals())
        {
            outputs.push_back({signal.getName().toStdString(), signal.getGlobalId().toStdString()});
            kinds.push_back(GetSignalKind(signal.getDescriptor()));
        }
        entry.category = GetNodeCategory(block);
        RememberCategory(entry.type_id, entry.category);
        style.panel_height = panels_.AddPreview(entry.type_id, block);
        block.remove();
    }
    catch (const std::exception&)
    {
        entry.is_usable = false; // such as the video player, which needs a main loop
    }

    style.category = entry.category;
    entry.node = std::make_unique<ImGui::ImGuiNodesNode>(ImGui::ImGuiNodesIdentifier(entry.name, entry.type_id), ImColor());
    entry.node->state_ = ImGui::ImGuiNodesNodeStateFlag_Visible;
    entry.node->style_ = style;
    for (const auto& input : inputs)
        entry.node->inputs_.push_back(ImGui::ImGuiNodesInput(input));
    for (size_t i = 0; i < outputs.size(); ++i)
    {
        entry.node->outputs_.push_back(ImGui::ImGuiNodesOutput(outputs[i]));
        entry.node->outputs_.back().kind_ = kinds[i];
    }
    ImGui::ImGuiNodes::RebuildSingleNodeGeometry(entry.node.get());
}

void BlockList::Draw(const Entry& entry, ImDrawList* draw_list, ImVec2 position, float scale)
{
    entry.node->Render(draw_list, position, scale, ImGui::ImGuiNodesState_Default);
    panels_.Draw(entry.type_id, draw_list, ImRect(position, position + entry.node->area_node_.GetSize() * scale), scale * ImGui::GetFontSize() / 14.0f, ImVec2(), false, false);
}

void BlockList::Render(const daq::InstancePtr& instance, float canvas_scale)
{
    SwitchTab();
    // A layout saved before this list existed has no place for it
    if (const ImGuiWindow* properties = ImGui::FindWindowByName("Properties"); properties && properties->DockId)
        ImGui::SetNextWindowDockID(properties->DockId, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300.0f, 600.0f), ImGuiCond_FirstUseEver);
    const bool is_visible = ImGui::Begin("Blocks");
    const float font_size = ImGui::GetFontSize();
    if (is_visible)
    {
        if (!is_listed_)
            List(instance);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS "  Search blocks", search_, sizeof(search_), ImGuiInputTextFlags_EscapeClearsAll);
    }
    if (is_visible && ImGui::BeginChild("List"))
    {
        // One for each frame, so the window does not stand still
        if (built_ < entries_.size())
        {
            const auto next = std::find_if(entries_.begin(), entries_.end(), [](const Entry& entry) { return !entry.node; });
            Build(instance, *next);
            if (++built_ == entries_.size())
                Sort();
        }
        if (font_size != font_size_)
        {
            font_size_ = font_size;
            for (const Entry& entry : entries_)
                if (entry.node)
                    ImGui::ImGuiNodes::RebuildSingleNodeGeometry(entry.node.get());
        }

        const float u = font_size / 14.0f, gap = 22.0f * u, edge = 9.0f * u; // the sockets stick out
        const float room = ImGui::GetContentRegionAvail().x - 2.0f * edge;
        const int columns = std::max(1, (int)((room + gap) / (170.0f * u + gap)));
        const float width = (room - gap * (columns - 1)) / columns;
        const std::string wanted = Lower(search_);
        const ImVec2 start = ImGui::GetCursorScreenPos();
        std::vector<float> bottoms(columns, 4.0f * u);
        bool is_any = false;
        NodeCategory heading{};
        ImDrawList* draw_list = ImGui::GetWindowDrawList();

        for (const Entry& entry : entries_)
        {
            if (!entry.node || !entry.is_usable || (Lower(entry.name).find(wanted) == std::string::npos && Lower(entry.type_id).find(wanted) == std::string::npos))
                continue;
            if (!is_any || heading != entry.category)
            {
                const float y = *std::max_element(bottoms.begin(), bottoms.end()) + (is_any ? 6.0f * u : 0.0f);
                draw_list->AddText(start + ImVec2(0.0f, y), ImGui::GetColorU32(ImGuiCol_TextDisabled), CategoryName(entry.category));
                std::fill(bottoms.begin(), bottoms.end(), y + font_size + 8.0f * u);
                heading = entry.category;
                is_any = true;
            }
            const int column = (int)(std::min_element(bottoms.begin(), bottoms.end()) - bottoms.begin());
            const ImVec2 full = entry.node->area_node_.GetSize();
            const float scale = std::min(1.0f, width / full.x);
            const ImVec2 at = start + ImVec2(edge + column * (width + gap), bottoms[column]);
            const ImVec2 size = full * scale;
            bottoms[column] += size.y + gap;

            ImGui::SetCursorScreenPos(at);
            ImGui::PushID(entry.type_id.c_str());
            ImGui::InvisibleButton("Block", size);
            const bool is_dragging = ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip);
            if (is_dragging)
            {
                if (dragged_.empty())
                    grab_ = (ImGui::GetIO().MouseClickedPos[0] - at) / scale;
                dragged_ = entry.type_id;
                ImGui::SetDragDropPayload(DragType, entry.type_id.c_str(), entry.type_id.size() + 1);
                Draw(entry, ImGui::GetForegroundDrawList(), ImGui::GetMousePos() - grab_ * canvas_scale, canvas_scale);
                ImGui::EndDragDropSource();
            }
            else if (dragged_ == entry.type_id)
                dragged_.clear();
            if (ImGui::IsItemVisible())
            {
                Draw(entry, draw_list, at, scale);
                if (ImGui::IsItemHovered() || is_dragging)
                {
                    const float s = scale * u;
                    draw_list->AddRect(at - ImVec2(2.0f, 2.0f) * s, at + size + ImVec2(2.0f, 2.0f) * s, CurrentTheme().text_dim, (NodeSize::Rounding + 2.0f) * s, 0, 1.5f * s);
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
            }
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(start);
        if (!is_any && built_ == entries_.size())
            ImGui::TextDisabled("No block with this name");
        else
            ImGui::Dummy(ImVec2(1.0f, *std::max_element(bottoms.begin(), bottoms.end())));
    }
    if (is_visible)
        ImGui::EndChild();
    ImGui::End();
}

void BlockList::AcceptDrop(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes, ImRect canvas)
{
    if (!ImGui::BeginDragDropTargetCustom(canvas, ImGui::GetID("Canvas")))
        return;
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(DragType, ImGuiDragDropFlags_AcceptNoDrawDefaultRect))
    {
        try
        {
            const daq::FunctionBlockPtr block = instance.addFunctionBlock((const char*)payload->Data);
            nodes.PlaceByInput(block.getGlobalId().toStdString(), "", nodes.ScreenToCanvas(ImGui::GetMousePos()) - grab_);
        }
        catch (const std::exception& e)
        {
            ImGui::InsertNotification({ImGuiToastType::Error, DEFAULT_NOTIFICATION_DURATION_MS, "Failed to add function block: %s", e.what()});
        }
        dragged_.clear();
    }
    ImGui::EndDragDropTarget();
}

void BlockList::FollowSelection(bool has_selection)
{
    if (has_selection != has_selection_)
        switch_tab_ = true;
    has_selection_ = has_selection;
}

void BlockList::SwitchTab()
{
    const ImGuiWindow* blocks = ImGui::FindWindowByName("Blocks");
    const ImGuiWindow* properties = ImGui::FindWindowByName("Properties");
    if (!switch_tab_ || !blocks || !properties || !blocks->DockNode || !properties->DockNode)
        return; // not placed yet
    if (blocks->DockNode == properties->DockNode)
    {
        ImGuiTabBar* tabs = blocks->DockNode->TabBar;
        if (!tabs || !ImGui::TabBarFindTabByID(tabs, blocks->TabId) || !ImGui::TabBarFindTabByID(tabs, properties->TabId))
            return;
        tabs->NextSelectedTabId = has_selection_ ? properties->TabId : blocks->TabId;
    }
    switch_tab_ = false;
}
