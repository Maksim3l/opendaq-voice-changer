#include "modules_window.h"
#include "node_panel.h"
#include "imgui_internal.h"
#include <algorithm>

static std::string Text(const daq::StringPtr& text)
{
    return text.assigned() ? text.toStdString() : "";
}

// A module may leave out any of its lists, and says so with an exception.
template <typename Read, typename Detail>
static auto ReadTypes(Read&& read, Detail&& detail)
{
    struct Entry { std::string id, name, detail; };
    std::vector<Entry> entries;
    try
    {
        if (const auto types = read(); types.assigned())
            for (const auto& [id, type] : types)
            {
                const std::string name = Text(type.getName());
                entries.push_back({id.toStdString(), name.empty() ? id.toStdString() : name, detail(type)});
            }
    }
    catch (const std::exception&) {}
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return entries;
}

void ModulesWindow::List(const daq::InstancePtr& instance)
{
    is_listed_ = true;
    const auto fill = [](std::vector<Item>& items, const auto& entries)
    {
        for (const auto& entry : entries)
            items.push_back({entry.id, entry.name, entry.detail});
    };
    const auto no_detail = [](const auto&) { return std::string(); };
    const auto prefix = [](const auto& type) { const std::string text = Text(type.getConnectionStringPrefix()); return text.empty() ? text : text + "://"; };
    for (const daq::ModulePtr& module : instance.getModuleManager().getModules())
    {
        Module entry;
        try
        {
            const auto info = module.getModuleInfo();
            entry.name = Text(info.getName());
            if (const auto version = info.getVersionInfo(); version.assigned())
                entry.version = std::to_string(version.getMajor()) + "." + std::to_string(version.getMinor()) + "." + std::to_string(version.getPatch());
        }
        catch (const std::exception&) {}
        if (entry.name.empty())
            entry.name = "Module without a name";
        fill(entry.blocks, ReadTypes([&] { return module.getAvailableFunctionBlockTypes(); }, no_detail));
        fill(entry.devices, ReadTypes([&] { return module.getAvailableDeviceTypes(); }, prefix));
        fill(entry.streamings, ReadTypes([&] { return module.getAvailableStreamingTypes(); }, prefix));
        fill(entry.servers, ReadTypes([&] { return module.getAvailableServerTypes(); }, no_detail));
        modules_.push_back(std::move(entry));
    }
    std::sort(modules_.begin(), modules_.end(), [](const Module& a, const Module& b) { return a.name < b.name; });
}

static void TextAtRight(const std::string& text, float right)
{
    const float x = right - ImGui::CalcTextSize(text.c_str()).x;
    ImGui::SameLine();
    if (x > ImGui::GetCursorPosX()) // left out when there is no room
        ImGui::SetCursorPosX(x);
    else
        return ImGui::NewLine();
    ImGui::TextDisabled("%s", text.c_str());
}

void ModulesWindow::Render(const daq::InstancePtr& instance)
{
    if (const ImGuiWindow* properties = ImGui::FindWindowByName("Properties"); properties && properties->DockId)
        ImGui::SetNextWindowDockID(properties->DockId, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300.0f, 600.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Modules"))
    {
        if (!is_listed_)
            List(instance);
        const float right = ImGui::GetContentRegionMax().x - ImGui::GetStyle().FramePadding.x;
        const auto group = [&](const char* title, const std::vector<Item>& items, bool are_blocks, NodeCategory category)
        {
            if (items.empty())
                return;
            ImGui::TextDisabled("%s", title);
            for (const Item& item : items)
            {
                CategoryIconItem(are_blocks ? GuessCategory(item.id) : category);
                ImGui::TextUnformatted(item.name.c_str());
                if (!item.detail.empty())
                    TextAtRight(item.detail, right);
            }
        };
        const auto list = [&](const char* title, const std::vector<Item>& items)
        {
            if (items.empty())
                return;
            ImGui::TextDisabled("%s", title);
            for (const Item& item : items)
            {
                ImGui::TextUnformatted(item.name.c_str());
                if (!item.detail.empty())
                    TextAtRight(item.detail, right);
            }
        };
        for (size_t i = 0; i < modules_.size(); ++i)
        {
            const Module& module = modules_[i];
            ImGui::PushID((int)i);
            const bool is_open = ImGui::CollapsingHeader(module.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
            if (!module.version.empty())
                TextAtRight(module.version, right);
            if (is_open)
            {
                ImGui::Indent(ImGui::GetStyle().FramePadding.x);
                group("Blocks", module.blocks, true, NodeCategory::Effect);
                group("Devices", module.devices, false, NodeCategory::Device);
                list("Streaming", module.streamings);
                list("Servers", module.servers);
                if (module.blocks.empty() && module.devices.empty() && module.streamings.empty() && module.servers.empty())
                    ImGui::TextDisabled("Adds nothing");
                ImGui::Unindent(ImGui::GetStyle().FramePadding.x);
                ImGui::Spacing();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
}
