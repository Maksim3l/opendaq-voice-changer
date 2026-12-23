#pragma once
#include <opendaq/opendaq.h>
#include <functional>
#include <string>
#include <vector>

// Which modules are loaded and what each of them adds, with a button for adding one
class ModulesWindow
{
public:
    void Render(const daq::InstancePtr& instance);
    static bool IsModule(const std::string& path);
    // Loads the module now and keeps a copy of it, so it is there the next time too
    void Add(const daq::InstancePtr& instance, const std::string& path);

    std::function<void()> on_added;

private:
    struct Item { std::string id, name, detail; };
    struct Module
    {
        std::string name, version;
        std::vector<Item> blocks, devices, streamings, servers;
    };

    void List(const daq::InstancePtr& instance);

    std::vector<Module> modules_;
    bool is_listed_ = false;
    std::string added_; // the one to scroll to
};
