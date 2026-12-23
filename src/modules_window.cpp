#include "modules_window.h"
#include "file_dialog.h"
#include "node_panel.h"
#include "utils.h"
#include "ImGuiNotify.hpp"
#include "IconsFontAwesome6.h"
#include "imgui_internal.h"
#include <algorithm>
#include <filesystem>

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
    modules_.clear();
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

#ifdef _WIN32
static const std::string ModuleEnding = ".module.dll";
#elif defined(__APPLE__)
static const std::string ModuleEnding = ".module.dylib";
#else
static const std::string ModuleEnding = ".module.so";
#endif

bool ModulesWindow::IsModule(const std::string& path)
{
    return path.size() > ModuleEnding.size() && path.compare(path.size() - ModuleEnding.size(), ModuleEnding.size(), ModuleEnding) == 0;
}

void ModulesWindow::Add(const daq::InstancePtr& instance, const std::string& path)
{
    namespace fs = std::filesystem;
    const fs::path source = fs::u8path(path);
    const std::string file = source.filename().u8string();
    std::error_code error;
    try
    {
        // At the start everything in this folder and the ones in it is loaded
        const fs::path home = fs::current_path();
        for (fs::recursive_directory_iterator it(home, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
            if (it->path().filename() == source.filename())
            {
                ImGui::InsertNotification({ImGuiToastType::Info, DEFAULT_NOTIFICATION_DURATION_MS, "%s is already here", file.c_str()});
                return;
            }

        const fs::path copy = home / "modules" / source.filename();
        fs::create_directories(copy.parent_path());
        fs::copy_file(source, copy);
        try
        {
            const daq::ModulePtr module = instance.getModuleManager().loadModule(copy.string());
            added_ = Text(module.getModuleInfo().getName());
        }
        catch (const std::exception&)
        {
            fs::remove(copy, error); // or it would fail again at every start
            throw;
        }
    }
    catch (const std::exception& e)
    {
        std::string reason = e.what();
        if (reason.find("was already loaded") != std::string::npos)
        {
            ImGui::InsertNotification({ImGuiToastType::Info, DEFAULT_NOTIFICATION_DURATION_MS, "The module in %s is already loaded", file.c_str()});
            return;
        }
        // openDAQ repeats the whole path, what went wrong comes after the last one
        if (const size_t end = reason.rfind(ModuleEnding + "\" "); end != std::string::npos)
            reason = "It " + reason.substr(end + ModuleEnding.size() + 2);
        ImGui::InsertNotification({ImGuiToastType::Error, DEFAULT_NOTIFICATION_DURATION_MS, "%s was not added. It has to be built with the same openDAQ as this app.\n%s", file.c_str(), reason.c_str()});
        return;
    }
    List(instance);
    ImGui::InsertNotification({ImGuiToastType::Success, DEFAULT_NOTIFICATION_DURATION_MS, "Added %s", added_.c_str()});
    if (on_added)
        on_added();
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
        if (HasPathDialog() && ImGui::Button(ICON_FA_PLUS "  Add module", ImVec2(-FLT_MIN, 0.0f)))
            AskForPath(PathKind::Module, "", [this, instance](const std::string& path) { Add(instance, path); });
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
            if (!added_.empty() && added_ == module.name)
            {
                ImGui::SetScrollHereY(0.0f);
                added_.clear();
            }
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
