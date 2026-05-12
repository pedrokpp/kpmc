#include "console_module.h"

#include "common.h"
#include "log.h"

#include "imgui.h"

#include <cstdio>
#include <string>

KpmcConsoleModule::KpmcConsoleModule()
    : KpmcModule("Console", KpmcModuleCategory::Debug), allocated_(false) {
}

void KpmcConsoleModule::on_enable() {
    FILE *stream = nullptr;

    if (!GetConsoleWindow()) {
        allocated_ = AllocConsole() != FALSE;
    }

    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    SetConsoleTitleA("kpmc");

    kpmc_log_replay_to_console();
    kpmc_log_set_console_mirror(true);
    kpmc_log("console module enabled");
}

void KpmcConsoleModule::on_disable() {
    FILE *stream = nullptr;

    kpmc_log("console module disabled");
    kpmc_log_set_console_mirror(false);

    fflush(stdout);
    fflush(stderr);
    freopen_s(&stream, "NUL", "w", stdout);
    freopen_s(&stream, "NUL", "w", stderr);
    SetStdHandle(STD_OUTPUT_HANDLE, INVALID_HANDLE_VALUE);
    SetStdHandle(STD_ERROR_HANDLE, INVALID_HANDLE_VALUE);

    if (allocated_) {
        FreeConsole();
        allocated_ = false;
    }
}

void KpmcConsoleModule::on_imgui() {
    ImGui::TextUnformatted("Allocates a Win32 console and mirrors kpmc logs.");
    ImGui::TextUnformatted("Existing logs are replayed when enabled.");
}

void KpmcConsoleModule::append_debug_info(std::string &out) const {
    KpmcModule::append_debug_info(out);
    out += "allocated=";
    out += allocated_ ? "true" : "false";
    out += "\n";
    out += "console_window=0x";
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%p", (void *)GetConsoleWindow());
    out += buffer;
    out += "\n";
}
