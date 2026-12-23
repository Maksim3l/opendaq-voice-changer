#pragma once
#include <opendaq/opendaq.h>
#include <string>
#include <vector>

// Which modules are loaded and what each of them adds
class ModulesWindow
{
public:
    void Render(const daq::InstancePtr& instance);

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
};
