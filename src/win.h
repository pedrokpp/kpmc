#ifndef KPMC_WIN_H
#define KPMC_WIN_H

#include "common.h"

typedef struct KpmcWindow {
    HWND handle;
    DWORD process_id;
    char class_name[KPMC_MAX_CLASS_NAME];
    char title[KPMC_MAX_TITLE];
} KpmcWindow;

int kpmc_find_minecraft_window(KpmcWindow *window);

#endif
