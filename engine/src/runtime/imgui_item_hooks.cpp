// Thor fork: Dear ImGui's item hooks (IMGUI_ENABLE_TEST_ENGINE), forwarded to
// whoever sets the pointers below. Only bottom_pages.cpp does, and only for
// its own private context (TestEngineHookItems is false everywhere else), so
// the main UI never calls these. Compiled into gbarecomp_imgui so that every
// program linking ImGui resolves them, the runtime or not.
#include "imgui.h"
#include "imgui_internal.h"

void (*gsr_imgui_item_add)(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) = nullptr;
void (*gsr_imgui_item_info)(ImGuiContext*, ImGuiID, const char*, ImGuiItemStatusFlags) = nullptr;

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb,
                                 const ImGuiLastItemData* item_data) {
    if (gsr_imgui_item_add) gsr_imgui_item_add(ctx, id, bb, item_data);
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label,
                                  ImGuiItemStatusFlags flags) {
    if (gsr_imgui_item_info) gsr_imgui_item_info(ctx, id, label, flags);
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
