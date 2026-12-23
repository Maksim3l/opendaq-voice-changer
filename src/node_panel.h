#pragma once
#include "file_dialog.h"
#include "nodes.h"
#include "signal_tap.h"
#include "theme.h"
#include <opendaq/opendaq.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

SignalKind GetSignalKind(const daq::DataDescriptorPtr& descriptor);
NodeCategory GetNodeCategory(const daq::ComponentPtr& component);
// A type does not say what ports its blocks have. Until one has been added this goes by how the type is named.
NodeCategory GuessCategory(const std::string& type_id);
void RememberCategory(const std::string& type_id, NodeCategory category);
// A small coloured icon at the cursor, as on the header of the nodes. The next item follows on the same line.
void CategoryIconItem(NodeCategory category);
// The name of the block type, with a number when there are several, unless the user renamed the component
std::string GetNodeTitle(const daq::ComponentPtr& component);

// What sits on the nodes under the sockets: scope, common properties and level meter.
// Everything comes from what the component declares, there is no list of known blocks.
class NodePanels
{
public:
    void Clear();
    // Returns the height the panel needs at 100 % zoom
    float Add(const std::string& uid, const daq::ComponentPtr& component);
    // The same for a block that is not kept: shows its values as they are now
    float AddPreview(const std::string& uid, const daq::ComponentPtr& component);
    // Connects the scopes to the signals the components have now
    void ConnectSignals();
    void OnDescriptorChanged(const std::string& signal_id);
    // Reads new samples and property values. Call once per frame.
    void Update();

    bool IsBypassed(const std::string& uid) const;

    // Positions are in pixels at 100 % zoom from the top left corner of the node
    bool Hit(const std::string& uid, ImVec2 pos, float width) const;
    void Press(const std::string& uid, ImVec2 pos, float width, bool is_double);
    void Drag(const std::string& uid, ImVec2 pos, float width);
    void Release(const std::string& uid, ImVec2 pos, float width);
    void Draw(const std::string& uid, ImDrawList* draw_list, ImRect node, float scale, ImVec2 mouse, bool hovered, bool dimmed);
    // Dropdowns and value fields. Call inside the Nodes window.
    void RenderPopups();

    std::function<void(const std::string&)> on_error;

private:
    struct Row
    {
        enum class Type { Slider, Switch, Choice, Value } type;
        std::string property;
        std::string label;
        std::string unit;
        daq::CoreType core_type;
        bool read_only = false;
        double low = 0.0, high = 1.0;
        double value = 0.0;
        double initial = 0.0;
        std::string text;
        PathKind path_kind = PathKind::None;
        std::vector<std::pair<int64_t, std::string>> choices;
    };

    struct Panel
    {
        daq::ComponentPtr component;
        std::vector<Row> rows;
        int hidden_rows = 0;
        bool is_block = false;
        float top = 0.0f; // where the panel starts, under the sockets
        bool has_bypass = false;
        bool bypassed = false;
        double recording_since = -1.0;
        bool has_scope = false;
        bool has_input = false;
        bool has_both = false; // input above output
        bool has_level = false;
        std::string in_id, out_id;
        std::shared_ptr<SignalTap> in, out;

        float window_ms = 50.0f;
        std::vector<float> in_samples, out_samples;
        float shown_ms = 0.0f;
        double delay = 0.0; // seconds the output is behind the input, for blocks that say so
        std::vector<unsigned char> changes; // for a delayed output: 0 small, 1 medium, 2 strong, for each piece of the window
        float gain = 0.0f;
        double last_scope = 0.0;
    };

    struct Target
    {
        enum class Kind { None, Bypass, Scope, Row } kind = Kind::None;
        int row = -1;
    };

    Target Find(const Panel& panel, ImVec2 pos, float width) const;
    static float ScopeHeight(const Panel& panel) { return panel.has_both ? NodeSize::TwoScopes : NodeSize::Scope; }
    float RowsTop(const Panel& panel) const { return panel.top + (panel.has_scope ? ScopeHeight(panel) + NodeSize::ScopeGap : 0.0f); }
    void ReadValues(Panel& panel);
    void CaptureScope(Panel& panel);
    void Write(Panel& panel, Row& row, double value);
    void ToggleRecording(Panel& panel);
    void WriteObject(Panel& panel, Row& row, const daq::BaseObjectPtr& value);
    void DrawScope(Panel& panel, ImDrawList* draw_list, ImRect rect, float scale, float alpha, bool hovered);
    std::shared_ptr<SignalTap> TapFor(const daq::SignalPtr& signal, std::string& id);

    std::unordered_map<std::string, Panel> panels_;
    std::unordered_map<std::string, Panel> old_panels_; // until ConnectSignals, so a rebuild keeps the traces
    std::unordered_map<std::string, std::weak_ptr<SignalTap>> taps_;
    double last_values_ = -1.0;

    Target pressed_;
    std::string popup_uid_;
    int popup_row_ = -1;
    bool open_popup_ = false;
    char popup_text_[512] = {};
};
