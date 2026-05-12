#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <mutex>
#include <string>
#include <vector>

static std::mutex g_log_mutex;
static std::vector<std::string> g_log_lines;
static bool g_console_mirror = false;
static bool g_log_file_initialized = false;

int kpmc_temp_file_path(char *out, size_t out_size, const char *file_name) {
    char temp_path[MAX_PATH];
    size_t file_name_len;
    DWORD len;

    if (!out || out_size == 0 || !file_name) {
        return 0;
    }

    len = GetTempPathA((DWORD)sizeof(temp_path), temp_path);
    file_name_len = strlen(file_name) + 1;
    if (len == 0 || len >= sizeof(temp_path) || len + file_name_len > out_size) {
        return 0;
    }

    memcpy(out, temp_path, len);
    memcpy(out + len, file_name, file_name_len);
    return 1;
}

void kpmc_log(const char *fmt, ...) {
    char log_path[MAX_PATH];
    char line[2048];
    FILE *file;
    va_list args;

    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    line[sizeof(line) - 1] = '\0';

    if (!kpmc_temp_file_path(log_path, sizeof(log_path), "kpmc.log")) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_log_mutex);

        g_log_lines.emplace_back(line);

        if (!g_log_file_initialized) {
            file = fopen(log_path, "w");
            if (file) {
                fclose(file);
            }
            g_log_file_initialized = true;
        }

        file = fopen(log_path, "a");
        if (file) {
            fputs(line, file);
            fputc('\n', file);
            fclose(file);
        }

        if (g_console_mirror) {
            fputs(line, stdout);
            fputc('\n', stdout);
            fflush(stdout);
        }
    }
}

void kpmc_log_set_console_mirror(bool enabled) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    g_console_mirror = enabled;
}

void kpmc_log_replay_to_console(void) {
    std::lock_guard<std::mutex> lock(g_log_mutex);

    for (const std::string &line : g_log_lines) {
        fputs(line.c_str(), stdout);
        fputc('\n', stdout);
    }
    fflush(stdout);
}
