#ifndef KPMC_AUTOMAPPER_H
#define KPMC_AUTOMAPPER_H

#include "common.h"

typedef struct KpmcAutomapperResult {
    bool has_minecraft_client;
    char minecraft_client_sig[KPMC_MAX_SIG];
    int minecraft_client_score;

    bool has_screen;
    char screen_sig[KPMC_MAX_SIG];
    int screen_score;

    bool has_timer;
    char timer_owner_sig[KPMC_MAX_SIG];
    char timer_field_name[128];
    char timer_field_sig[KPMC_MAX_SIG];
    char timer_tick_delta_field_name[128];
    char timer_tick_time_field_name[128];
    char timer_speed_field_name[128];
    char timer_tps_field_name[128];
    int timer_score;
} KpmcAutomapperResult;

void kpmc_run_runtime_automapper(JavaVM *vm);
const KpmcAutomapperResult *kpmc_automapper_get_result(void);

#endif
