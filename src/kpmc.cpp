#include "automapper.h"
#include "gui.h"
#include "jvm.h"
#include "log.h"
#include "modules.h"
#include "render_hook.h"
#include "win.h"

static HMODULE g_module;

static DWORD WINAPI kpmc_main_thread(LPVOID parameter) {
    KpmcWindow window;
    JavaVM *vm;
    JNIEnv *env;
    int did_attach = 0;

    (void)parameter;

    kpmc_log("kpmc loaded pid=%lu", (unsigned long)GetCurrentProcessId());
    MessageBeep(MB_ICONINFORMATION);

    if (kpmc_find_minecraft_window(&window)) {
        kpmc_log("minecraft window detected hwnd=0x%p class=\"%s\" title=\"%s\"",
                 (void *)window.handle,
                 window.class_name,
                 window.title);
        kpmc_gui_init(window.handle);
        kpmc_modules_init();
        kpmc_render_hook_install(window.handle);
    } else {
        kpmc_log("minecraft window was not detected by class");
        kpmc_gui_init(nullptr);
        kpmc_modules_init();
    }

    vm = kpmc_find_created_jvm();
    if (!vm) {
        goto unload;
    }
    kpmc_set_java_vm(vm);

    env = kpmc_attach_current_thread(vm, &did_attach);
    if (!env) {
        goto unload;
    }

    kpmc_jni_probe(env);
    kpmc_run_runtime_automapper(vm);

    if (did_attach) {
        vm->DetachCurrentThread();
    }

    kpmc_log("kpmc resident; waiting for unload request");
    while (!kpmc_gui_unload_requested()) {
        kpmc_gui_tick_hotkeys();
        Sleep(25);
    }

    kpmc_gui_set_visible(false);
    kpmc_log("unload: requesting render hook uninstall");
    kpmc_render_hook_request_uninstall();
    for (int i = 0; i < 200 && !kpmc_render_hook_is_uninstalled(); i++) {
        Sleep(10);
    }
    if (!kpmc_render_hook_is_uninstalled()) {
        kpmc_log("unload aborted: render hook did not uninstall");
        return 0;
    }
    kpmc_log("unload: render hook uninstalled");

unload:
    kpmc_log("unload: shutting down modules");
    kpmc_modules_shutdown();
    kpmc_log("unload: shutting down gui");
    kpmc_gui_shutdown();
    kpmc_log("kpmc unloading module=0x%p", (void *)g_module);
    FreeLibraryAndExitThread(g_module, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    HANDLE thread;

    (void)reserved;

    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);

        thread = CreateThread(NULL, 0, kpmc_main_thread, NULL, 0, NULL);
        if (thread) {
            CloseHandle(thread);
        }
    }

    return TRUE;
}
