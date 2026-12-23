#pragma once

#define IMGUI_DEFINE_MATH_OPERATORS

#include "imgui.h"
#include "imgui_internal.h"
#include "theme.h"
#include <vector>
#include <string>
#include <optional>
#include <unordered_map>
#include <functional>

namespace ImGui
{

enum ImGuiNodesConnectorStateFlag_
{
    ImGuiNodesConnectorStateFlag_Default	= 0,
    ImGuiNodesConnectorStateFlag_Visible	= 1 << 0,
    ImGuiNodesConnectorStateFlag_Hovered	= 1 << 1,
    ImGuiNodesConnectorStateFlag_ConsideredAsDropTarget	= 1 << 2,
    ImGuiNodesConnectorStateFlag_Dragging	= 1 << 3,
    ImGuiNodesConnectorStateFlag_Selected	= 1 << 4,
    ImGuiNodesConnectorStateFlag_Inactive   = 1 << 5
};

enum ImGuiNodesNodeStateFlag_
{
    ImGuiNodesNodeStateFlag_Default              = 0,
    ImGuiNodesNodeStateFlag_Visible              = 1 << 0,
    ImGuiNodesNodeStateFlag_Hovered              = 1 << 1,
    ImGuiNodesNodeStateFlag_MarkedForSelection   = 1 << 2,  // Temporary state during box selection
    ImGuiNodesNodeStateFlag_Selected             = 1 << 3,
    ImGuiNodesNodeStateFlag_Collapsed            = 1 << 4,
    ImGuiNodesNodeStateFlag_Disabled             = 1 << 5,
    ImGuiNodesNodeStateFlag_Warning              = 1 << 6,
    ImGuiNodesNodeStateFlag_Error                = 1 << 7,
    ImGuiNodesNodeStateFlag_Inactive             = 1 << 8
};

enum ImGuiNodesState_
{
    ImGuiNodesState_Default	= 0,
    ImGuiNodesState_HoveringNode,
    ImGuiNodesState_HoveringInput,
    ImGuiNodesState_HoveringOutput,
    ImGuiNodesState_HoveringAddButton,
    ImGuiNodesState_HoveringActiveButton,
    ImGuiNodesState_HoveringTrashButton,
    ImGuiNodesState_HoveringOutputActiveButton,
    ImGuiNodesState_Dragging,
    ImGuiNodesState_DraggingInput,
    ImGuiNodesState_DraggingOutput,
    ImGuiNodesState_DraggingParentConnection,
    ImGuiNodesState_UsingPanel,
    ImGuiNodesState_Selecting
};

typedef std::string ImGuiNodesUid;
typedef unsigned int ImGuiNodesConnectorState;
typedef unsigned int ImGuiNodesNodeState;

typedef unsigned int ImGuiNodesState;

// connector text name heights factors
// The sizes themselves are in theme.h, for a text height of 14 pixels
constexpr float ImGuiNodesHSeparation = 1.7f; // extra horizontal separation inbetween IOs

struct ImGuiNodesNode;
struct ImGuiNodesInput;
struct ImGuiNodesOutput;
struct ImGuiNodes;

struct ImGuiNodesCallbacks
{
    std::function<void(const ImGuiNodesUid&)> on_output_hover;
    std::function<void(const ImGuiNodesUid&)> on_input_hover;
    std::function<void(const std::vector<ImGuiNodesUid>&)> on_selection_changed;
    std::function<void(const ImGuiNodesUid&, const ImGuiNodesUid&)> on_connection_created;
    std::function<void(const ImGuiNodesUid&)> on_connection_removed;
    std::function<void(ImGuiNodes*, ImVec2)> render_popup_menu;
    std::function<void(const ImGuiNodesUid&, std::optional<ImVec2>)> on_add_button_click;
    std::function<void(const ImGuiNodesUid&)> on_node_active_toggle;
    std::function<void(const std::vector<ImGuiNodesUid>&)> on_node_delete;
    std::function<void(const ImGuiNodesUid&)> on_signal_active_toggle;
    std::function<void(const ImGuiNodesUid&, std::optional<ImVec2>)> on_input_dropped;
    std::function<void(ImVec2)> on_empty_space_click;
    std::function<void(const ImGuiNodesUid&, ImVec2)> on_output_dropped; // on empty canvas

    // The panel under the sockets. Positions are in pixels at 100 % zoom from the top left corner of the node.
    std::function<bool(const ImGuiNodesUid&, ImVec2 pos, float width)> panel_hit;
    std::function<void(const ImGuiNodesUid&, ImVec2 pos, float width, bool is_double)> on_panel_press;
    std::function<void(const ImGuiNodesUid&, ImVec2 pos, float width)> on_panel_drag;
    std::function<void(const ImGuiNodesUid&, ImVec2 pos, float width)> on_panel_release;
    std::function<void(const ImGuiNodesUid&, ImDrawList*, ImRect node, float scale, ImVec2 mouse, bool hovered, bool dimmed)> draw_panel;
};

struct ImGuiNodesIdentifier
{
    std::string name_;
    ImGuiNodesUid id_;

    ImGuiNodesIdentifier(const std::string& name, ImGuiNodesUid id) : name_(name), id_(id) { }
    ImGuiNodesIdentifier(const std::string& name) : ImGuiNodesIdentifier(name, std::to_string(id_counter_++)) { }
    ImGuiNodesIdentifier(const char* name) : ImGuiNodesIdentifier(std::string(name)) { }
private:
    static unsigned int id_counter_;
};

// How a node looks. The colours themselves come from theme.h.
struct ImGuiNodesStyle
{
    std::string title;
    std::string details; // shown when hovering the icon
    NodeCategory category = NodeCategory::Effect;
    int stripe = 0;             // which parent device
    float panel_height = 0.0f;  // at 100 % zoom
    ImVec2 reach;               // what is drawn to the right of the node, at 100 % zoom
};

struct ImGuiNodesInput
{
    ImGuiNodesUid uid_;

    ImVec2 pos_;
    ImRect area_input_;
    ImRect area_name_;
    ImGuiNodesConnectorState state_;
    std::string name_;
    ImGuiNodesNode* source_node_;
    ImGuiNodesOutput* source_output_;
    std::optional<ImColor> connection_color_;

    ImGuiNodesInput(const ImGuiNodesIdentifier& name);
    void TranslateInput(ImVec2 delta);
    void Render(ImDrawList* draw_list, ImVec2 offset, float scale, ImGuiNodesState state) const;
};

struct ImGuiNodesOutput
{
    ImGuiNodesUid uid_;
    SignalKind kind_ = SignalKind::Unknown;

    ImVec2 pos_;
    ImRect area_output_;
    ImRect area_name_;
    ImRect area_active_button_;
    ImGuiNodesConnectorState state_;
    std::string name_;
    unsigned int connections_count_;

    ImGuiNodesOutput(const ImGuiNodesIdentifier& name);
    void TranslateOutput(ImVec2 delta);
    void Render(ImDrawList* draw_list, ImVec2 offset, float scale, ImGuiNodesState state) const;
};

struct ImGuiNodesNode
{
    ImGuiNodesUid uid_;
    ImGuiNodesNode* parent_node_;

    // Embedded node support: when is_embedded_ is true, this node is rendered
    // inside its parent_node_'s body, below the parent's inputs/outputs.
    bool is_embedded_ = false;
    std::vector<ImGuiNodesNode*> embedded_children_;
    float embedded_area_height_ = 0.0f;

    ImRect area_node_;
    ImRect area_name_;
    ImRect area_add_button_;
    ImRect area_active_button_;
    ImRect area_trash_button_;
    float title_height_;
    float body_height_;
    ImGuiNodesNodeState state_;
    std::string name_;
    ImColor color_;
    ImGuiNodesStyle style_;
    bool is_bypassed_ = false;
    std::string warning_message_;
    std::string error_message_;
    std::vector<ImGuiNodesInput> inputs_;
    std::vector<ImGuiNodesOutput> outputs_;

    ImGuiNodesNode(const ImGuiNodesIdentifier& name, ImColor color);
    void TranslateNode(ImVec2 delta, bool selected_only = false, bool cascade_embedded = true);
    void BuildNodeGeometry(ImVec2 inputs_size, ImVec2 outputs_size, float min_width = 0.0f);
    void Render(ImDrawList* draw_list, ImVec2 offset, float scale, ImGuiNodesState state) const;

    // Returns the top-level ancestor that is not itself embedded
    ImGuiNodesNode* GetEmbeddingRoot();
    // Recursively collect all embedded descendants
    void CollectEmbeddedDescendants(std::vector<ImGuiNodesNode*>& out);
};

struct ImGuiNodes
{
public:
    ImGuiNodes();
    ~ImGuiNodes();

    ImGuiNodesCallbacks callbacks;

    void Update();
    void AddNode(const ImGuiNodesIdentifier& name, ImColor color,
                 const std::vector<ImGuiNodesIdentifier>& inputs,
                 const std::vector<ImGuiNodesIdentifier>& outputs,
                 ImGuiNodesUid parent_uid = "");
    void AddNode(const ImGuiNodesIdentifier& name, ImColor color, ImVec2 pos,
                 const std::vector<ImGuiNodesIdentifier>& inputs,
                 const std::vector<ImGuiNodesIdentifier>& outputs,
                 ImGuiNodesUid parent_uid = "");
    void BeginBatchAdd();
    void EndBatchAdd();
    void AddConnection(const ImGuiNodesUid& output_uid, const ImGuiNodesUid& input_uid, std::optional<ImColor> color = std::nullopt);
    void SetConnectionColor(const ImGuiNodesUid& input_uid, std::optional<ImColor> color);
    void RemoveConnection(const ImGuiNodesUid& input_uid);
    void SetWarning(const ImGuiNodesUid& uid, const std::string& message);
    void SetError(const ImGuiNodesUid& uid, const std::string& message);
    void SetOk(const ImGuiNodesUid& uid);
    void SetActive(const ImGuiNodesUid& uid, bool active);
    // Rebuilds the node around its centre. Call before embedding other nodes in it.
    void SetStyle(const ImGuiNodesUid& uid, const ImGuiNodesStyle& style);
    void SetBypassed(const ImGuiNodesUid& uid, bool bypassed);
    void SetOutputKind(const ImGuiNodesUid& output_uid, SignalKind kind);
    void FitView();
    // Where messages go: above the map, away from the blocks
    ImVec2 MessageCorner() const { return ImVec2(minimap_rect_.Max.x, minimap_rect_.Min.y - 12.0f); }
    float Scale() const { return scale_; }
    ImVec2 ScreenToCanvas(ImVec2 position) const { return (position - nodes_imgui_window_pos_ - scroll_) / scale_; }
    // Puts the node so that this input sits at the position, as soon as the node exists
    void PlaceByInput(const ImGuiNodesUid& node_uid, const ImGuiNodesUid& input_uid, ImVec2 position);
    // The top left corner, in the units of the sizes in theme.h
    std::optional<ImVec2> NodePosition(const ImGuiNodesUid& uid) const;
    void PlaceNode(const ImGuiNodesUid& uid, ImVec2 position);
    // Keeps a loose wire on screen while a menu asks what to connect it to. An empty uid removes it.
    void ShowLooseWire(const ImGuiNodesUid& output_uid, ImVec2 position);
    void SetSelectedNodes(const std::vector<ImGuiNodesUid>& selected_ids);
    void MoveSelectedNodesIntoView();
    void ClearNodeConnections(const ImGuiNodesUid& node_uid);
    bool HasNode(const ImGuiNodesUid& uid) const;
    void EmbedNode(const ImGuiNodesUid& child_uid, const ImGuiNodesUid& parent_uid);
    void UnembedNode(const ImGuiNodesUid& child_uid);
    void Clear();
    void RebuildGeometry();
    static void RebuildSingleNodeGeometry(ImGuiNodesNode* node, float min_width = 0.0f);

    void SaveSettings(ImGuiTextBuffer* buf);
    void LoadSettings(const char* line);

private:
    ImVec2 nodes_imgui_window_pos_;
    ImVec2 nodes_imgui_window_size_;

    ImVec2 mouse_;
    ImGuiNodesState state_;
    ImVec2 scroll_;
    float scale_;
    bool fit_view_ = false;
    struct Placement { ImGuiNodesUid node, input; ImVec2 position; };
    std::vector<Placement> placements_;
    ImGuiNodesUid loose_wire_output_;
    bool is_unplugging_ = false; // the wire being dragged was pulled off an input
    ImVec2 loose_wire_end_;
    int still_frames_ = 0;
    ImVec2 last_canvas_size_;
    bool show_legend_ = false;

    ImRect active_dragging_selection_area_;
    ImVec4 active_dragging_connection_;
    ImRect minimap_rect_;
    float minimap_preview_scale_ = 1.0f;
    ImGuiNodesNode* active_node_ = NULL;
    ImVec2 embed_drag_offset_;  // mouse offset from node center when drag started on embedded node
    ImGuiNodesInput* active_input_ = NULL;
    ImGuiNodesOutput* active_output_ = NULL;

    struct
    {
        ImGuiNodesUid active_node_uid_;
        ImGuiNodesUid active_input_uid_;
        ImGuiNodesUid active_output_uid_;

        bool needs_rebuild_ = false;
    } rebuild_cache_;

    struct OutputWithOwner
    {
        ImGuiNodesOutput* output;
        ImGuiNodesNode* node;
    };

    ImVector<ImGuiNodesNode*> nodes_;
    std::unordered_map<ImGuiNodesUid, ImGuiNodesNode*> nodes_by_uid_;
    std::unordered_map<ImGuiNodesUid, ImGuiNodesInput*> inputs_by_uid_;
    std::unordered_map<ImGuiNodesUid, OutputWithOwner> outputs_by_uid_;

    // cache for node positions and colors between deletions
    struct NodeCacheEntry
    {
        ImVec2 pos;
        ImColor color;
        bool is_selected;
        ImGuiNodesUid embedded_parent_uid;  // non-empty if user-embedded into a parent
    };
    std::unordered_map<ImGuiNodesUid, NodeCacheEntry> node_cache_;
    bool batch_add_mode_ = false;

    void ProcessInteractions();
    void ProcessNodes();
    void DeleteNodes(const std::vector<ImGuiNodesNode*>& nodes_to_delete);
    void UpdateCanvasGeometry(ImDrawList* draw_list);
    ImGuiNodesNode* UpdateNodesFromCanvas();
    void RenderConnection(ImVec2 p1, ImVec2 p4, ImColor color, float thickness = 1.5f);
    void RenderWire(ImVec2 input, ImVec2 output, ImU32 color, float alpha);
    void RenderMinimap(ImDrawList* draw_list);
    void RenderLegend();
    void PlaceTreesInSignalOrder(const std::vector<ImGuiNodesNode*>& roots);
    ImVec2 PanelPosition(const ImGuiNodesNode* node) const;
    inline bool SortSelectedNodesOrder();
    void ClearAllConnectorSelections();
    ImVec2 UpdateEdgeScrolling();
    void RebuildEmbeddedGeometry(ImGuiNodesNode* parent);
};

}
