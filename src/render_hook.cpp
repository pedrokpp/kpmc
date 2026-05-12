#include "render_hook.h"

#include "gui.h"
#include "log.h"
#include "modules.h"

#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_win32.h"

#include <atomic>
#include <cstring>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

typedef BOOL(WINAPI *WglSwapBuffersFn)(HDC hdc);

static HWND g_hook_hwnd = nullptr;
static WNDPROC g_original_wndproc = nullptr;
static WglSwapBuffersFn g_original_swap_buffers = nullptr;
static void *g_swap_buffers_target = nullptr;
static unsigned char g_original_bytes[16];
static bool g_hook_installed = false;
static bool g_backend_initialized = false;
static std::atomic_bool g_uninstall_requested{false};
static std::atomic_bool g_uninstalled{true};

static LRESULT CALLBACK kpmc_wndproc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (kpmc_gui_should_render() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return TRUE;
    }

    return CallWindowProcA(g_original_wndproc, hwnd, msg, wparam, lparam);
}

static bool kpmc_patch_jump(void *target, void *replacement, unsigned char *original_bytes, size_t original_size) {
    DWORD old_protect;
    unsigned char patch[12] = {
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,
        0xFF, 0xE0
    };

    if (!target || !replacement || !original_bytes || original_size < sizeof(patch)) {
        return false;
    }

    memcpy(original_bytes, target, sizeof(patch));
    memcpy(&patch[2], &replacement, sizeof(replacement));

    if (!VirtualProtect(target, sizeof(patch), PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }

    memcpy(target, patch, sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(patch));
    VirtualProtect(target, sizeof(patch), old_protect, &old_protect);
    return true;
}

static void kpmc_restore_jump(void *target, const unsigned char *original_bytes, size_t original_size) {
    DWORD old_protect;

    if (!target || !original_bytes || original_size < 12) {
        return;
    }

    if (!VirtualProtect(target, 12, PAGE_EXECUTE_READWRITE, &old_protect)) {
        return;
    }

    memcpy(target, original_bytes, 12);
    FlushInstructionCache(GetCurrentProcess(), target, 12);
    VirtualProtect(target, 12, old_protect, &old_protect);
}

static BOOL WINAPI kpmc_wgl_swap_buffers_detour(HDC hdc) {
    if (g_uninstall_requested.load()) {
        kpmc_restore_jump(g_swap_buffers_target, g_original_bytes, sizeof(g_original_bytes));

        if (g_backend_initialized) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplWin32_Shutdown();
            g_backend_initialized = false;
            kpmc_log("imgui backend shutdown on render thread");
        }

        if (g_hook_hwnd && g_original_wndproc) {
            SetWindowLongPtrA(g_hook_hwnd, GWLP_WNDPROC, (LONG_PTR)g_original_wndproc);
            g_original_wndproc = nullptr;
        }

        g_hook_installed = false;
        g_uninstalled.store(true);

        return g_original_swap_buffers(hdc);
    }

    if (!g_backend_initialized && g_hook_hwnd && wglGetCurrentContext()) {
        ImGui_ImplWin32_Init(g_hook_hwnd);
        ImGui_ImplOpenGL3_Init();
        g_backend_initialized = true;
        kpmc_log("imgui win32/opengl3 backend initialized");
    }

    if (g_backend_initialized) {
        kpmc_gui_tick_hotkeys();
        kpmc_modules_tick();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        kpmc_gui_build_frame();
        ImGui::Render();

        if (kpmc_gui_should_render()) {
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        }
    }

    kpmc_restore_jump(g_swap_buffers_target, g_original_bytes, sizeof(g_original_bytes));
    BOOL result = g_original_swap_buffers(hdc);
    kpmc_patch_jump(g_swap_buffers_target, (void *)kpmc_wgl_swap_buffers_detour, g_original_bytes, sizeof(g_original_bytes));
    return result;
}

bool kpmc_render_hook_install(HWND hwnd) {
    HMODULE opengl32;
    void *swap_buffers;

    if (g_hook_installed) {
        return true;
    }

    if (!hwnd) {
        kpmc_log("render hook skipped: hwnd is null");
        return false;
    }

    opengl32 = GetModuleHandleA("opengl32.dll");
    if (!opengl32) {
        opengl32 = LoadLibraryA("opengl32.dll");
    }
    if (!opengl32) {
        kpmc_log("render hook failed: opengl32.dll unavailable");
        return false;
    }

    swap_buffers = (void *)GetProcAddress(opengl32, "wglSwapBuffers");
    if (!swap_buffers) {
        kpmc_log("render hook failed: wglSwapBuffers unavailable");
        return false;
    }

    g_hook_hwnd = hwnd;
    g_swap_buffers_target = swap_buffers;
    g_original_swap_buffers = (WglSwapBuffersFn)swap_buffers;
    g_uninstall_requested.store(false);
    g_uninstalled.store(false);

    g_original_wndproc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)kpmc_wndproc);
    if (!g_original_wndproc) {
        kpmc_log("render hook failed: SetWindowLongPtrA failed");
        return false;
    }

    if (!kpmc_patch_jump(g_swap_buffers_target, (void *)kpmc_wgl_swap_buffers_detour, g_original_bytes, sizeof(g_original_bytes))) {
        SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)g_original_wndproc);
        g_original_wndproc = nullptr;
        kpmc_log("render hook failed: patch failed");
        return false;
    }

    g_hook_installed = true;
    kpmc_log("render hook installed hwnd=0x%p wglSwapBuffers=0x%p", (void *)hwnd, swap_buffers);
    return true;
}

void kpmc_render_hook_request_uninstall(void) {
    if (!g_hook_installed) {
        g_uninstalled.store(true);
        return;
    }

    g_uninstall_requested.store(true);
    kpmc_log("render hook uninstall requested");
}

bool kpmc_render_hook_is_uninstalled(void) {
    return g_uninstalled.load();
}
