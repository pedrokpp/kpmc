#ifndef KPMC_LOG_H
#define KPMC_LOG_H

#include "common.h"

int kpmc_temp_file_path(char *out, size_t out_size, const char *file_name);
void kpmc_log(const char *fmt, ...);
void kpmc_log_set_console_mirror(bool enabled);
void kpmc_log_replay_to_console(void);

#endif
