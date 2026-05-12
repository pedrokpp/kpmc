#include "modules.h"

#include "console_module.h"
#include "fly_module.h"
#include "module.h"
#include "reach_module.h"
#include "timer_module.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

static std::vector<std::unique_ptr<KpmcModule>> g_modules;

static void kpmc_modules_register(std::unique_ptr<KpmcModule> module) {
    g_modules.push_back(std::move(module));
}

void kpmc_modules_init(void) {
    if (!g_modules.empty()) {
        return;
    }

    kpmc_modules_register(std::make_unique<KpmcReachModule>());
    kpmc_modules_register(std::make_unique<KpmcFlyModule>());
    kpmc_modules_register(std::make_unique<KpmcTimerModule>());
    kpmc_modules_register(std::make_unique<KpmcConsoleModule>());
}

void kpmc_modules_shutdown(void) {
    for (auto &module : g_modules) {
        module->set_enabled(false);
    }

    g_modules.clear();
}

void kpmc_modules_tick(void) {
    for (auto &module : g_modules) {
        if (module->enabled()) {
            module->on_tick();
        }
    }
}

static void kpmc_module_copy_debug_info(const KpmcModule &module) {
    std::string info;

    info += "kpmc module debug info\n";
    module.append_debug_info(info);

    ImGui::SetClipboardText(info.c_str());
}

static ImU32 kpmc_color(float r, float g, float b, float a) {
    return ImGui::GetColorU32(ImVec4(r, g, b, a));
}

static void kpmc_add_centered_text(ImDrawList *draw, ImVec2 min, ImVec2 max, ImU32 color, const char *text) {
    ImVec2 text_size = ImGui::CalcTextSize(text);
    ImVec2 pos(min.x + (max.x - min.x - text_size.x) * 0.5f,
               min.y + (max.y - min.y - text_size.y) * 0.5f);

    draw->AddText(pos, color, text);
}

static float kpmc_animate_scalar(ImGuiID id, bool target_on, float speed) {
    static std::unordered_map<ImGuiID, float> values;
    float &value = values[id];
    float target = target_on ? 1.0f : 0.0f;
    float step = std::max(0.01f, ImGui::GetIO().DeltaTime * speed);

    value += (target - value) * std::min(step, 1.0f);
    if (std::fabs(value - target) < 0.002f) {
        value = target;
    }

    return value;
}

static const char *kpmc_category_icon(KpmcModuleCategory category) {
    switch (category) {
        case KpmcModuleCategory::Combat:
            return u8"\uf05b";
        case KpmcModuleCategory::Movement:
            return u8"\uf124";
        case KpmcModuleCategory::Render:
            return u8"\uf06e";
        case KpmcModuleCategory::World:
            return u8"\uf0ac";
        case KpmcModuleCategory::Utility:
            return u8"\uf0ad";
        case KpmcModuleCategory::Debug:
            return u8"\uf188";
    }

    return u8"\uf013";
}

static const char *kpmc_module_icon(const KpmcModule &module) {
    if (strcmp(module.name(), "Reach") == 0) {
        return u8"\uf05b";
    }
    if (strcmp(module.name(), "Timer") == 0) {
        return u8"\uf017";
    }
    if (strcmp(module.name(), "Console") == 0) {
        return u8"\uf120";
    }

    return kpmc_category_icon(module.category());
}

static bool kpmc_category_button(KpmcModuleCategory category, bool selected, int module_count, int enabled_count) {
    const float height = 44.0f;
    ImGuiID id = ImGui::GetID(kpmc_module_category_name(category));
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 size(std::max(1.0f, ImGui::GetContentRegionAvail().x - 12.0f), height);
    float active = kpmc_animate_scalar(id, selected, 11.0f);
    bool pressed = ImGui::InvisibleButton(kpmc_module_category_name(category), size);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList *draw = ImGui::GetWindowDrawList();

    if (hovered || selected) {
        float hover = kpmc_animate_scalar(id + 17, hovered || selected, 13.0f);
        draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                            kpmc_color(0.19f, 0.10f, 0.33f, 0.32f + 0.38f * hover), 13.0f);
    }

    if (selected) {
        draw->AddRectFilled(ImVec2(pos.x, pos.y + 9.0f), ImVec2(pos.x + 3.0f, pos.y + size.y - 9.0f),
                            kpmc_color(0.73f, 0.48f, 1.00f, 0.95f), 2.0f);
    }

    ImU32 icon_color = kpmc_color(0.74f, 0.56f, 1.00f, 0.68f + 0.32f * active);
    ImU32 text_color = kpmc_color(0.91f, 0.88f, 0.98f, 0.74f + 0.26f * active);
    const char *category_name = kpmc_module_category_name(category);
    ImVec2 text_size = ImGui::CalcTextSize(category_name);
    const float text_y = pos.y + (size.y - text_size.y) * 0.5f + 2.0f;

    ImVec2 icon_min(pos.x + 12.0f, pos.y + 8.0f);
    ImVec2 icon_max(pos.x + 34.0f, pos.y + size.y - 8.0f);
    kpmc_add_centered_text(draw, icon_min, icon_max, icon_color, kpmc_category_icon(category));
    draw->AddText(ImVec2(pos.x + 44.0f, text_y), text_color, category_name);

    char count_text[16];
    snprintf(count_text, sizeof(count_text), enabled_count > 0 ? "%d/%d" : "%d", enabled_count > 0 ? enabled_count : module_count, module_count);
    ImVec2 count_size = ImGui::CalcTextSize(count_text);
    draw->AddText(ImVec2(pos.x + size.x - count_size.x - 12.0f, pos.y + (size.y - count_size.y) * 0.5f + 2.0f),
                  kpmc_color(0.70f, 0.62f, 0.86f, 0.72f), count_text);

    return pressed;
}

static bool kpmc_animated_toggle(const char *label, bool *value) {
    ImGuiID id = ImGui::GetID(label);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 size(48.0f, 26.0f);
    bool pressed = ImGui::InvisibleButton(label, size);

    if (pressed) {
        *value = !*value;
    }

    float t = kpmc_animate_scalar(id, *value, 15.0f);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImU32 track_off = kpmc_color(0.16f, 0.13f, 0.22f, 1.0f);
    ImU32 track_on = kpmc_color(0.55f, 0.30f, 0.92f, 1.0f);
    ImU32 border = kpmc_color(0.74f, 0.54f, 1.0f, hovered ? 0.50f : 0.22f);

    ImVec4 track(0.16f + (0.55f - 0.16f) * t,
                 0.13f + (0.30f - 0.13f) * t,
                 0.22f + (0.92f - 0.22f) * t,
                 1.0f);
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::GetColorU32(track), 13.0f);
    draw->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border, 13.0f, 0, 1.0f);
    (void)track_off;
    (void)track_on;

    float knob_x = pos.x + 13.0f + (size.x - 26.0f) * t;
    draw->AddCircleFilled(ImVec2(knob_x, pos.y + 13.0f), 9.5f, kpmc_color(0.97f, 0.94f, 1.0f, 1.0f), 28);
    draw->AddCircle(ImVec2(knob_x, pos.y + 13.0f), 9.5f, kpmc_color(0.17f, 0.08f, 0.28f, 0.18f), 28, 1.0f);

    return pressed;
}

static bool kpmc_copy_icon_button(const char *id, float alpha) {
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    bool pressed = ImGui::InvisibleButton(id, ImVec2(34.0f, 30.0f));
    bool hovered = ImGui::IsItemHovered();
    ImVec2 pos = ImGui::GetItemRectMin();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImU32 bg = kpmc_color(0.22f, 0.13f, 0.38f, hovered ? 0.95f : 0.70f);
    ImU32 fg = kpmc_color(0.92f, 0.86f, 1.00f, 0.96f);
    ImVec2 center(pos.x + 17.0f, pos.y + 15.0f);

    draw->AddRectFilled(pos, ImVec2(pos.x + 34.0f, pos.y + 30.0f), bg, 10.0f);
    draw->AddRect(ImVec2(center.x - 7.0f, center.y - 7.0f), ImVec2(center.x + 4.0f, center.y + 4.0f), fg, 2.5f, 0, 1.3f);
    draw->AddRect(ImVec2(center.x - 4.0f, center.y - 4.0f), ImVec2(center.x + 7.0f, center.y + 7.0f), fg, 2.5f, 0, 1.3f);

    if (hovered) {
        ImGui::SetTooltip("Copy debug information");
    }

    ImGui::PopStyleVar();
    return pressed;
}

static void kpmc_render_module_card(KpmcModule &module) {
    float width = ImGui::GetContentRegionAvail().x - 14.0f;
    width = std::max(220.0f, width);
    float height = 136.0f;
    ImGuiID id = ImGui::GetID(&module);

    ImGui::BeginChild("module-card", ImVec2(width, height), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImVec2 start = ImGui::GetWindowPos();
    bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    float hover = kpmc_animate_scalar(id + 23, hovered, 12.0f);

    draw->AddRectFilled(start, ImVec2(start.x + width, start.y + height),
                        kpmc_color(0.075f, 0.060f, 0.110f, 0.84f + 0.08f * hover), 16.0f);
    draw->AddRect(start, ImVec2(start.x + width, start.y + height),
                  kpmc_color(0.58f, 0.36f, 0.95f, 0.16f + 0.20f * hover), 16.0f, 0, 1.0f);
    if (module.enabled()) {
        draw->AddRectFilled(ImVec2(start.x, start.y + 18.0f), ImVec2(start.x + 3.0f, start.y + height - 18.0f),
                            kpmc_color(0.68f, 0.43f, 1.00f, 0.92f), 2.0f);
    }

    ImVec2 icon_min(start.x + 18.0f, start.y + 16.0f);
    ImVec2 icon_max(start.x + 46.0f, start.y + 44.0f);
    draw->AddRectFilled(icon_min,
                        icon_max,
                        kpmc_color(0.20f, 0.12f, 0.34f, 0.86f), 8.0f);
    kpmc_add_centered_text(draw,
                           icon_min,
                           icon_max,
                           kpmc_color(0.79f, 0.61f, 1.00f, 0.96f),
                           kpmc_module_icon(module));

    ImGui::SetCursorPos(ImVec2(62.0f, 15.0f));
    ImGui::TextUnformatted(module.name());
    ImGui::SetCursorPos(ImVec2(62.0f, 37.0f));
    ImGui::TextColored(module.enabled() ? ImVec4(0.68f, 0.95f, 0.76f, 1.00f) : ImVec4(0.57f, 0.52f, 0.66f, 1.00f),
                       module.enabled() ? "enabled" : "disabled");

    bool enabled = module.enabled();
    ImGui::SetCursorPos(ImVec2(std::max(96.0f, width - 68.0f), 17.0f));
    if (kpmc_animated_toggle("##module-toggle", &enabled)) {
        module.set_enabled(enabled);
    }

    if (hover > 0.02f) {
        ImGui::SetCursorPos(ImVec2(std::max(96.0f, width - 112.0f), 15.0f));
        if (kpmc_copy_icon_button("##copy-debug", hover)) {
            kpmc_module_copy_debug_info(module);
        }
    }

    ImGui::SetCursorPos(ImVec2(24.0f, 72.0f));
    float control_width = std::max(180.0f, width - 48.0f);
    ImGui::PushItemWidth(control_width);
    ImGui::PushTextWrapPos(ImGui::GetCursorScreenPos().x + control_width);
    module.on_imgui();
    ImGui::PopTextWrapPos();
    ImGui::PopItemWidth();

    ImGui::EndChild();
    ImGui::Dummy(ImVec2(width, 10.0f));
}

void kpmc_modules_render_imgui(void) {
    static KpmcModuleCategory selected_category = KpmcModuleCategory::Utility;
    const KpmcModuleCategory categories[] = {
        KpmcModuleCategory::Combat,
        KpmcModuleCategory::Movement,
        KpmcModuleCategory::Render,
        KpmcModuleCategory::World,
        KpmcModuleCategory::Utility,
        KpmcModuleCategory::Debug
    };

    ImVec2 available = ImGui::GetContentRegionAvail();
    float sidebar_width = std::min(172.0f, std::max(132.0f, available.x * 0.30f));
    float panel_height = std::max(160.0f, available.y - 8.0f);

    ImGui::BeginChild("categories", ImVec2(sidebar_width, panel_height), false, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetCursorPos(ImVec2(12.0f, 12.0f));
    for (KpmcModuleCategory category : categories) {
        int module_count = 0;
        int enabled_count = 0;
        for (auto &module : g_modules) {
            if (module->category() == category) {
                module_count++;
                if (module->enabled()) {
                    enabled_count++;
                }
            }
        }

        if (kpmc_category_button(category, selected_category == category, module_count, enabled_count)) {
            selected_category = category;
        }
        ImGui::Dummy(ImVec2(1.0f, 4.0f));
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("modules", ImVec2(0.0f, panel_height), false);
    ImGui::SetCursorPos(ImVec2(10.0f, 12.0f));

    int rendered = 0;
    for (auto &module : g_modules) {
        if (module->category() != selected_category) {
            continue;
        }

        ImGui::PushID(module.get());
        kpmc_render_module_card(*module);
        ImGui::PopID();
        rendered++;
    }

    if (rendered == 0) {
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 size = ImGui::GetContentRegionAvail();
        ImDrawList *draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + 120.0f), kpmc_color(0.075f, 0.060f, 0.110f, 0.70f), 16.0f);
        draw->AddText(ImVec2(pos.x + 20.0f, pos.y + 24.0f), kpmc_color(0.91f, 0.88f, 0.98f, 0.78f), "No modules in this category");
        draw->AddText(ImVec2(pos.x + 20.0f, pos.y + 50.0f), kpmc_color(0.58f, 0.54f, 0.68f, 0.78f), "Use the sidebar to switch categories.");
        ImGui::Dummy(ImVec2(size.x, 120.0f));
    }
    ImGui::EndChild();
}
