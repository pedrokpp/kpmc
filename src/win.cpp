#include "win.h"

#include "log.h"

#include <string.h>

static int kpmc_is_minecraft_window_class(const char *class_name) {
    if (!class_name || class_name[0] == '\0') {
        return 0;
    }

    if (strncmp(class_name, "GLFW", 4) == 0) {
        return 1;
    }

    if (strstr(class_name, "LWJGL") != NULL) {
        return 1;
    }

    if (strstr(class_name, "Minecraft") != NULL) {
        return 1;
    }

    return 0;
}

static BOOL CALLBACK kpmc_enum_windows_proc(HWND hwnd, LPARAM lparam) {
    KpmcWindow *found = (KpmcWindow *)lparam;
    DWORD window_pid = 0;
    char class_name[KPMC_MAX_CLASS_NAME];
    char title[KPMC_MAX_TITLE];

    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }

    GetWindowThreadProcessId(hwnd, &window_pid);
    if (window_pid != GetCurrentProcessId()) {
        return TRUE;
    }

    class_name[0] = '\0';
    title[0] = '\0';
    GetClassNameA(hwnd, class_name, (int)sizeof(class_name));
    GetWindowTextA(hwnd, title, (int)sizeof(title));

    kpmc_log("window hwnd=0x%p pid=%lu class=\"%s\" title=\"%s\"",
             (void *)hwnd,
             (unsigned long)window_pid,
             class_name,
             title);

    if (!kpmc_is_minecraft_window_class(class_name)) {
        return TRUE;
    }

    found->handle = hwnd;
    found->process_id = window_pid;
    strncpy(found->class_name, class_name, sizeof(found->class_name) - 1);
    found->class_name[sizeof(found->class_name) - 1] = '\0';
    strncpy(found->title, title, sizeof(found->title) - 1);
    found->title[sizeof(found->title) - 1] = '\0';

    return FALSE;
}

int kpmc_find_minecraft_window(KpmcWindow *window) {
    if (!window) {
        return 0;
    }

    ZeroMemory(window, sizeof(*window));
    EnumWindows(kpmc_enum_windows_proc, (LPARAM)window);
    return window->handle != NULL;
}
