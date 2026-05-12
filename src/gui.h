#ifndef KPMC_GUI_H
#define KPMC_GUI_H

#include "common.h"

bool kpmc_gui_init(HWND hwnd);
void kpmc_gui_shutdown(void);
void kpmc_gui_tick_hotkeys(void);
void kpmc_gui_build_frame(void);
bool kpmc_gui_is_initialized(void);
bool kpmc_gui_should_render(void);
void kpmc_gui_set_visible(bool visible);
void kpmc_gui_request_unload(void);
bool kpmc_gui_unload_requested(void);

#endif
