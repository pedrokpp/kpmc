#ifndef KPMC_RENDER_HOOK_H
#define KPMC_RENDER_HOOK_H

#include "common.h"

bool kpmc_render_hook_install(HWND hwnd);
void kpmc_render_hook_request_uninstall(void);
bool kpmc_render_hook_is_uninstalled(void);

#endif
