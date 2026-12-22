#pragma once
#include "imgui.h"

// Draws the messages from ImGui::InsertNotification as cards that grow upwards from the given bottom right corner.
// Pressing a card runs its button function, if it has one.
void RenderMessages(ImVec2 bottom_right);
