#include "theme.h"
#include "messages.h"
#include "imgui_internal.h"
#include "ImGuiNotify.hpp"
#include <cstring>

static constexpr int MostCards = 4;

void RenderMessages(ImVec2 bottom_right)
{
    auto& messages = ImGui::notifications;
    for (size_t i = 0; i < messages.size();)
    {
        bool is_repeated = false;
        for (size_t j = i + 1; j < messages.size() && !is_repeated; ++j)
            is_repeated = strcmp(messages[i].getContent(), messages[j].getContent()) == 0 && strcmp(messages[i].getTitle(), messages[j].getTitle()) == 0;
        if (is_repeated || messages[i].getPhase() == ImGuiToastPhase::Expired)
            messages.erase(messages.begin() + i);
        else
            ++i;
    }

    // Not on top of an open menu
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        return;

    const Theme& theme = CurrentTheme();
    const float u = ImGui::GetFontSize() / 14.0f;
    const float width = 270.0f * u;
    int closed = -1;
    std::function<void()> pressed;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 9.0f) * u);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * u);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));

    // The newest is at the bottom, older ones above it
    for (int i = (int)messages.size() - 1, shown = 0; i >= 0 && shown < MostCards; --i, ++shown)
    {
        ImGuiToast& message = messages[i];
        const auto type = message.getType();
        const ImU32 color = type == ImGuiToastType::Error ? theme.error : type == ImGuiToastType::Warning ? theme.warning : theme.signal[0];
        const auto action = message.getOnButtonPress();

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImClamp(message.getFadePercent() / NOTIFY_OPACITY, 0.0f, 1.0f));
        ImGui::SetNextWindowPos(bottom_right, ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
        ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
        char name[32];
        snprintf(name, sizeof(name), "##message%d", shown);
        ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());

        const float close_size = ImGui::GetTextLineHeight();
        const float close_x = width - 10.0f * u - close_size;
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(message.getIcon() ? message.getIcon() : "");
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 7.0f * u);
        const char* title = *message.getTitle() ? message.getTitle() : message.getDefaultTitle();
        ImGui::TextUnformatted(title ? title : "");
        if (shown == MostCards - 1 && i > 0)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%d more", i);
        }
        ImGui::SameLine(close_x);
        ImGui::PushID("close");
        const bool is_close = ImGui::InvisibleButton("##x", ImVec2(close_size, close_size));
        const bool over_close = ImGui::IsItemHovered();
        ImGui::GetWindowDrawList()->AddText(ImGui::GetItemRectMin(), over_close ? theme.text : theme.text_dim, ICON_FA_XMARK);
        ImGui::PopID();
        ImGui::PushTextWrapPos(width - 12.0f * u);
        ImGui::PushStyleColor(ImGuiCol_Text, theme.text_dim);
        ImGui::TextUnformatted(message.getContent());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();

        const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddRectFilled(pos, pos + ImVec2(4.0f * u, size.y), ImGui::GetColorU32(color), 6.0f * u, ImDrawFlags_RoundCornersLeft);
        if (is_close)
            closed = i;
        else if (action && !over_close && ImGui::IsWindowHovered())
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::GetWindowDrawList()->AddRectFilled(pos, pos + size, theme.row_hover, 6.0f * u);
            // On release, so the canvas behind the card does not get the rest of the click
            if (ImGui::IsMouseReleased(0) && ImRect(pos, pos + size).Contains(ImGui::GetIO().MouseClickedPos[0]))
            {
                closed = i;
                pressed = action;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
        bottom_right.y -= size.y + 8.0f * u;
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);

    if (closed >= 0)
        messages.erase(messages.begin() + closed);
    if (pressed)
        pressed();
}
