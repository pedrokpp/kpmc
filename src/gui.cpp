#include "gui.h"

#include "log.h"
#include "modules.h"

#include "embedded_font.h"
#include "imgui.h"

#include <atomic>
#include <algorithm>
#include <cfloat>

static bool g_gui_initialized = false;
static HWND g_gui_hwnd = nullptr;
static std::atomic_bool g_gui_visible{true};
static std::atomic_bool g_unload_requested{false};
static bool g_toggle_key_was_down = false;

static void kpmc_gui_load_fonts(void) {
    ImGuiIO &io = ImGui::GetIO();

    static const ImWchar glyph_ranges[] = {
        0x0020, 0x00FF,
        0xE000, 0xF8FF,
        0
    };

    ImFontConfig config;
    config.OversampleH = 3;
    config.OversampleV = 2;
    config.PixelSnapH = false;

    ImFont *font = io.Fonts->AddFontFromMemoryCompressedTTF(kpmc_noto_mono_nerd_font_compressed_data,
                                                            kpmc_noto_mono_nerd_font_compressed_size,
                                                            15.0f,
                                                            &config,
                                                            glyph_ranges);
    if (font) {
        io.FontDefault = font;
        kpmc_log("loaded embedded ui font: NotoMono Nerd Font Mono");
        return;
    }

    io.Fonts->AddFontDefault();
    kpmc_log("using default imgui font");
}

static void kpmc_gui_apply_theme(void) {
    ImGuiStyle &style = ImGui::GetStyle();
    ImVec4 *colors = style.Colors;

    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.FramePadding = ImVec2(12.0f, 7.0f);
    style.CellPadding = ImVec2(10.0f, 8.0f);
    style.ItemSpacing = ImVec2(10.0f, 10.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.TouchExtraPadding = ImVec2(0.0f, 0.0f);
    style.IndentSpacing = 18.0f;
    style.ScrollbarSize = 10.0f;
    style.GrabMinSize = 14.0f;

    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;

    style.WindowRounding = 18.0f;
    style.ChildRounding = 16.0f;
    style.FrameRounding = 12.0f;
    style.PopupRounding = 12.0f;
    style.ScrollbarRounding = 12.0f;
    style.GrabRounding = 12.0f;
    style.TabRounding = 10.0f;

    colors[ImGuiCol_Text] = ImVec4(0.93f, 0.91f, 0.98f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.47f, 0.43f, 0.58f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.045f, 0.037f, 0.070f, 0.96f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.070f, 0.058f, 0.105f, 0.92f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.075f, 0.060f, 0.115f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.39f, 0.23f, 0.72f, 0.22f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.120f, 0.100f, 0.170f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.180f, 0.125f, 0.275f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.290f, 0.155f, 0.515f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.055f, 0.045f, 0.085f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.085f, 0.060f, 0.135f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.045f, 0.037f, 0.070f, 0.90f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.075f, 0.060f, 0.115f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.050f, 0.042f, 0.075f, 0.80f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.330f, 0.215f, 0.560f, 0.75f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.470f, 0.285f, 0.800f, 0.95f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.590f, 0.365f, 0.960f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.92f, 0.83f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.670f, 0.420f, 1.000f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.850f, 0.630f, 1.000f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.220f, 0.135f, 0.390f, 0.92f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.360f, 0.205f, 0.650f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.510f, 0.300f, 0.870f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.230f, 0.140f, 0.420f, 0.78f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.360f, 0.205f, 0.650f, 0.92f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.510f, 0.300f, 0.870f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.400f, 0.250f, 0.720f, 0.25f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.620f, 0.410f, 0.960f, 0.45f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.760f, 0.560f, 1.000f, 0.70f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.420f, 0.260f, 0.750f, 0.28f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.580f, 0.360f, 0.930f, 0.55f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.760f, 0.560f, 1.000f, 0.80f);
    colors[ImGuiCol_Tab] = ImVec4(0.120f, 0.090f, 0.190f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.390f, 0.230f, 0.700f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(0.270f, 0.160f, 0.500f, 1.00f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.560f, 0.340f, 0.960f, 0.38f);
    colors[ImGuiCol_NavHighlight] = ImVec4(0.700f, 0.460f, 1.000f, 0.85f);
}

bool kpmc_gui_init(HWND hwnd) {
    if (g_gui_initialized) {
        return true;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    kpmc_gui_load_fonts();
    ImGui::StyleColorsDark();
    kpmc_gui_apply_theme();

    g_gui_hwnd = hwnd;
    g_gui_visible.store(true);
    g_unload_requested.store(false);
    g_toggle_key_was_down = false;
    g_gui_initialized = true;
    kpmc_log("imgui context initialized hwnd=0x%p version=%s", (void *)g_gui_hwnd, ImGui::GetVersion());
    return true;
}

void kpmc_gui_shutdown(void) {
    if (!g_gui_initialized) {
        return;
    }

    ImGui::DestroyContext();
    g_gui_hwnd = nullptr;
    g_gui_initialized = false;
    kpmc_log("imgui context destroyed");
}

bool kpmc_gui_is_initialized(void) {
    return g_gui_initialized;
}

bool kpmc_gui_should_render(void) {
    return g_gui_initialized && g_gui_visible.load();
}

void kpmc_gui_set_visible(bool visible) {
    g_gui_visible.store(visible);
    kpmc_log("gui visibility set visible=%d", visible ? 1 : 0);
}

void kpmc_gui_request_unload(void) {
    kpmc_gui_set_visible(false);
    g_unload_requested.store(true);
    kpmc_log("unload requested");
}

bool kpmc_gui_unload_requested(void) {
    return g_unload_requested.load();
}

void kpmc_gui_tick_hotkeys(void) {
    bool toggle_key_down = ((GetAsyncKeyState(VK_OEM_5) & 0x8000) != 0) ||
                           ((GetAsyncKeyState(VK_OEM_102) & 0x8000) != 0);

    if (toggle_key_down && !g_toggle_key_was_down) {
        bool visible = !g_gui_visible.load();
        g_gui_visible.store(visible);
        kpmc_log("gui visibility toggled visible=%d", visible ? 1 : 0);
    }

    g_toggle_key_was_down = toggle_key_down;
}

void kpmc_gui_build_frame(void) {
    if (!kpmc_gui_should_render()) {
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(620.0f, 430.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f, 320.0f), ImVec2(FLT_MAX, FLT_MAX));
    ImGui::Begin("kpmc", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    float rounding = ImGui::GetStyle().WindowRounding;

    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                        ImGui::GetColorU32(ImVec4(0.045f, 0.037f, 0.070f, 0.98f)), rounding);
    draw->AddRectFilled(ImVec2(pos.x, pos.y),
                        ImVec2(pos.x + size.x, pos.y + 148.0f),
                        ImGui::GetColorU32(ImVec4(0.20f, 0.10f, 0.36f, 0.34f)),
                        rounding,
                        ImDrawFlags_RoundCornersTop);
    draw->AddRectFilledMultiColor(ImVec2(pos.x, pos.y + 58.0f), ImVec2(pos.x + size.x, pos.y + size.y),
                                  ImGui::GetColorU32(ImVec4(0.12f, 0.07f, 0.22f, 0.18f)),
                                  ImGui::GetColorU32(ImVec4(0.06f, 0.09f, 0.17f, 0.16f)),
                                  ImGui::GetColorU32(ImVec4(0.045f, 0.037f, 0.070f, 0.00f)),
                                  ImGui::GetColorU32(ImVec4(0.045f, 0.037f, 0.070f, 0.00f)));
    draw->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                  ImGui::GetColorU32(ImVec4(0.62f, 0.38f, 1.00f, 0.24f)), rounding, 0, 1.0f);

    ImGui::SetCursorPos(ImVec2(24.0f, 22.0f));
    ImGui::BeginGroup();
    ImGui::TextUnformatted("kpmc");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.62f, 0.48f, 0.90f, 1.00f), "internal");
    ImGui::TextColored(ImVec4(0.58f, 0.54f, 0.68f, 1.00f), "runtime automapper active  |  \\ toggles menu");
    ImGui::EndGroup();

    ImGui::SetCursorPos(ImVec2(std::max(24.0f, size.x - 116.0f), 22.0f));
    if (ImGui::Button("Unload", ImVec2(88.0f, 34.0f))) {
        kpmc_gui_request_unload();
    }

    ImGui::SetCursorPos(ImVec2(18.0f, 78.0f));
    kpmc_modules_render_imgui();
    ImGui::End();
}
