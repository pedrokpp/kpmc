#include "automapper.h"

#include "jvm.h"
#include "log.h"

#include <stdio.h>
#include <string.h>

typedef struct KpmcCandidate {
    int score;
    char signature[KPMC_MAX_SIG];
    char reasons[KPMC_MAX_REASON];
} KpmcCandidate;

typedef struct KpmcTimerCandidate {
    int score;
    char owner_sig[KPMC_MAX_SIG];
    char field_name[128];
    char field_sig[KPMC_MAX_SIG];
    char tick_delta_field_name[128];
    char tick_time_field_name[128];
    char speed_field_name[128];
    char tps_field_name[128];
    char reasons[KPMC_MAX_REASON];
} KpmcTimerCandidate;

static KpmcAutomapperResult g_automapper_result = {};

const KpmcAutomapperResult *kpmc_automapper_get_result(void) {
    return &g_automapper_result;
}

static void kpmc_append_reason(char *out, size_t out_size, const char *reason) {
    size_t used;

    if (!out || out_size == 0 || !reason || reason[0] == '\0') {
        return;
    }

    used = strlen(out);
    if (used >= out_size - 1) {
        return;
    }

    snprintf(out + used, out_size - used, "%s%s", used > 0 ? ", " : "", reason);
}

static int kpmc_sig_starts_with(const char *sig, const char *prefix) {
    return sig && prefix && strncmp(sig, prefix, strlen(prefix)) == 0;
}

static int kpmc_is_noise_class(const char *sig) {
    static const char *prefixes[] = {
        "Ljava/",
        "Ljavax/",
        "Ljdk/",
        "Lsun/",
        "Lcom/sun/",
        "Lcom/ibm/",
        "Lorg/lwjgl/",
        "Lorg/apache/",
        "Lio/netty/",
        "Lcom/google/",
        "Lkotlin/",
        "Lorg/slf4j/",
        NULL
    };
    int i;

    for (i = 0; prefixes[i]; i++) {
        if (kpmc_sig_starts_with(sig, prefixes[i])) {
            return 1;
        }
    }

    return 0;
}

static int kpmc_is_literal_minecraft_client(const char *sig) {
    return sig && (strcmp(sig, "Lnet/minecraft/client/Minecraft;") == 0 || strcmp(sig, "Lave;") == 0);
}

static int kpmc_is_literal_screen(const char *sig) {
    return sig && strcmp(sig, "Lnet/minecraft/client/gui/screens/Screen;") == 0;
}

static int kpmc_sig_contains_any(const char *sig, const char **needles) {
    int i;

    if (!sig) {
        return 0;
    }

    for (i = 0; needles[i]; i++) {
        if (strstr(sig, needles[i])) {
            return 1;
        }
    }

    return 0;
}

static void kpmc_copy_sig(char *out, size_t out_size, const char *sig) {
    if (!out || out_size == 0) {
        return;
    }

    snprintf(out, out_size, "%s", sig ? sig : "");
}

static void kpmc_copy_name(char *out, size_t out_size, const char *name) {
    if (!out || out_size == 0) {
        return;
    }

    snprintf(out, out_size, "%s", name ? name : "");
}

static void kpmc_consider_candidate(KpmcCandidate *top, int top_count, const KpmcCandidate *candidate) {
    int i;
    int j;

    if (!top || !candidate || candidate->score <= 0) {
        return;
    }

    for (i = 0; i < top_count; i++) {
        if (candidate->score > top[i].score) {
            for (j = top_count - 1; j > i; j--) {
                top[j] = top[j - 1];
            }
            top[i] = *candidate;
            return;
        }
    }
}

static jclass kpmc_find_class_by_signature(jvmtiEnv *jvmti, jclass *classes, jint class_count, const char *target_sig) {
    jint i;

    if (!target_sig) {
        return nullptr;
    }

    for (i = 0; i < class_count; i++) {
        char *signature = NULL;
        char *generic = NULL;
        jvmtiError err = jvmti->GetClassSignature(classes[i], &signature, &generic);
        int matches = err == JVMTI_ERROR_NONE && signature && strcmp(signature, target_sig) == 0;

        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);

        if (matches) {
            return classes[i];
        }
    }

    return nullptr;
}

static int kpmc_score_modern_timer_type(jvmtiEnv *jvmti,
                                        jclass *classes,
                                        jint class_count,
                                        const char *timer_sig,
                                        char *tick_delta_field_name,
                                        size_t tick_delta_field_name_size,
                                        char *tick_time_field_name,
                                        size_t tick_time_field_name_size,
                                        char *speed_field_name,
                                        size_t speed_field_name_size,
                                        char *tps_field_name,
                                        size_t tps_field_name_size,
                                        char *reasons,
                                        size_t reasons_size) {
    jclass timer_class;
    jfieldID *fields = NULL;
    jint field_count = 0;
    jvmtiError err;
    int score = 0;
    int float_fields = 0;
    char first_float[128] = "";
    char second_float[128] = "";
    jint i;

    if (!timer_sig || timer_sig[0] != 'L') {
        return 0;
    }

    if (strcmp(timer_sig, "Lnet/minecraft/client/Timer;") == 0) {
        score += 500;
        kpmc_append_reason(reasons, reasons_size, "named client Timer type");
    }
    if (strcmp(timer_sig, "Lavl;") == 0) {
        score += 650;
        kpmc_append_reason(reasons, reasons_size, "legacy 1.8.9 obfuscated Timer type");
    }
    if (strcmp(timer_sig, "Lnet/minecraft/client/render/RenderTickCounter;") == 0) {
        score += 500;
        kpmc_append_reason(reasons, reasons_size, "named RenderTickCounter type");
    }
    if (strstr(timer_sig, "RenderTickCounter") || strstr(timer_sig, "DeltaTracker")) {
        score += 220;
        kpmc_append_reason(reasons, reasons_size, "modern timer-like type name");
    }
    if (strstr(timer_sig, "class_317")) {
        score += 220;
        kpmc_append_reason(reasons, reasons_size, "intermediary timer class_317");
    }

    timer_class = kpmc_find_class_by_signature(jvmti, classes, class_count, timer_sig);
    if (!timer_class) {
        return score;
    }

    err = jvmti->GetClassFields(timer_class, &field_count, &fields);
    if (err != JVMTI_ERROR_NONE) {
        return score;
    }

    for (i = 0; i < field_count; i++) {
        char *name = NULL;
        char *signature = NULL;
        char *generic = NULL;

        err = jvmti->GetFieldName(timer_class, fields[i], &name, &signature, &generic);
        if (err == JVMTI_ERROR_NONE && signature && strcmp(signature, "F") == 0) {
            float_fields++;

            if (first_float[0] == '\0') {
                kpmc_copy_name(first_float, sizeof(first_float), name);
            } else if (second_float[0] == '\0') {
                kpmc_copy_name(second_float, sizeof(second_float), name);
            }

            if (name && (strcmp(name, "tickDelta") == 0 ||
                         strcmp(name, "lastFrameDuration") == 0 ||
                         strcmp(name, "partialTick") == 0 ||
                         strcmp(name, "field_1969") == 0)) {
                score += 160;
                kpmc_copy_name(tick_delta_field_name, tick_delta_field_name_size, name);
                kpmc_append_reason(reasons, reasons_size, "named tick delta float");
            }
            if (name && (strcmp(name, "tickTime") == 0 ||
                         strcmp(name, "msPerTick") == 0 ||
                         strcmp(name, "targetMillisPerTick") == 0 ||
                         strcmp(name, "field_1968") == 0)) {
                score += 120;
                kpmc_copy_name(tick_time_field_name, tick_time_field_name_size, name);
                kpmc_append_reason(reasons, reasons_size, "named tick time float");
            }
            if (name && (strcmp(name, "timerSpeed") == 0 ||
                         strcmp(name, "timeScale") == 0 ||
                         strcmp(name, "a") == 0)) {
                score += strcmp(timer_sig, "Lavl;") == 0 && strcmp(name, "a") == 0 ? 220 : 120;
                kpmc_copy_name(speed_field_name, speed_field_name_size, name);
                kpmc_append_reason(reasons, reasons_size, "timer speed float");
            }
            if (name && (strcmp(name, "ticksPerSecond") == 0 ||
                         strcmp(name, "tps") == 0 ||
                         strcmp(name, "d") == 0)) {
                score += strcmp(timer_sig, "Lavl;") == 0 && strcmp(name, "d") == 0 ? 220 : 100;
                kpmc_copy_name(tps_field_name, tps_field_name_size, name);
                kpmc_append_reason(reasons, reasons_size, "timer tps float");
            }
        }

        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);
    }

    if (float_fields >= 2) {
        score += 100;
        kpmc_append_reason(reasons, reasons_size, "timer type has multiple float fields");
    }

    if (tick_delta_field_name[0] == '\0' && first_float[0] != '\0') {
        kpmc_copy_name(tick_delta_field_name, tick_delta_field_name_size, first_float);
    }
    if (tick_time_field_name[0] == '\0' && second_float[0] != '\0') {
        kpmc_copy_name(tick_time_field_name, tick_time_field_name_size, second_float);
    }
    if (speed_field_name[0] == '\0' && first_float[0] != '\0') {
        kpmc_copy_name(speed_field_name, speed_field_name_size, first_float);
    }
    if (tps_field_name[0] == '\0' && second_float[0] != '\0') {
        kpmc_copy_name(tps_field_name, tps_field_name_size, second_float);
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return score;
}

static void kpmc_find_timer_candidate(jvmtiEnv *jvmti,
                                      jclass *classes,
                                      jint class_count,
                                      const KpmcCandidate *top_client,
                                      KpmcTimerCandidate *best) {
    jint i;

    ZeroMemory(best, sizeof(*best));

    for (i = 0; i < class_count; i++) {
        char *owner_sig = NULL;
        char *owner_generic = NULL;
        jfieldID *fields = NULL;
        jint field_count = 0;
        jvmtiError err;
        jint j;

        err = jvmti->GetClassSignature(classes[i], &owner_sig, &owner_generic);
        if (err != JVMTI_ERROR_NONE || !owner_sig || kpmc_is_noise_class(owner_sig)) {
            kpmc_jvmti_deallocate(jvmti, owner_sig);
            kpmc_jvmti_deallocate(jvmti, owner_generic);
            continue;
        }

        err = jvmti->GetClassFields(classes[i], &field_count, &fields);
        if (err != JVMTI_ERROR_NONE) {
            kpmc_jvmti_deallocate(jvmti, owner_sig);
            kpmc_jvmti_deallocate(jvmti, owner_generic);
            continue;
        }

        for (j = 0; j < field_count; j++) {
            char *field_name = NULL;
            char *field_sig = NULL;
            char *field_generic = NULL;
            char tick_delta_name[128] = "";
            char tick_time_name[128] = "";
            char speed_name[128] = "";
            char tps_name[128] = "";
            char reasons[KPMC_MAX_REASON] = "";
            int score;

            err = jvmti->GetFieldName(classes[i], fields[j], &field_name, &field_sig, &field_generic);
            if (err != JVMTI_ERROR_NONE || !field_sig || field_sig[0] != 'L') {
                kpmc_jvmti_deallocate(jvmti, field_name);
                kpmc_jvmti_deallocate(jvmti, field_sig);
                kpmc_jvmti_deallocate(jvmti, field_generic);
                continue;
            }

            score = kpmc_score_modern_timer_type(jvmti,
                                                 classes,
                                                 class_count,
                                                 field_sig,
                                                 tick_delta_name,
                                                 sizeof(tick_delta_name),
                                                 tick_time_name,
                                                 sizeof(tick_time_name),
                                                 speed_name,
                                                 sizeof(speed_name),
                                                 tps_name,
                                                 sizeof(tps_name),
                                                 reasons,
                                                 sizeof(reasons));

            if (score > 0) {
                if (top_client && strcmp(owner_sig, top_client->signature) == 0) {
                    score += 260;
                    kpmc_append_reason(reasons, sizeof(reasons), "owned by top MinecraftClient candidate");
                }
                if (strstr(owner_sig, "/minecraft/client/Minecraft") || strcmp(owner_sig, "Lave;") == 0) {
                    score += 120;
                    kpmc_append_reason(reasons, sizeof(reasons), "owner is minecraft client-like");
                }
                if (field_name && (strcmp(field_name, "timer") == 0 ||
                                   strcmp(field_name, "renderTickCounter") == 0 ||
                                   strcmp(field_name, "deltaTracker") == 0 ||
                                   strcmp(field_name, "field_71428_T") == 0 ||
                                   strcmp(field_name, "Y") == 0 ||
                                   strcmp(field_name, "field_1728") == 0 ||
                                   strcmp(field_name, "field_52750") == 0)) {
                    score += 180;
                    kpmc_append_reason(reasons, sizeof(reasons), "known timer field name");
                }
                if (strcmp(owner_sig, "Lave;") == 0 && field_name && strcmp(field_name, "Y") == 0 && strcmp(field_sig, "Lavl;") == 0) {
                    score += 500;
                    kpmc_append_reason(reasons, sizeof(reasons), "exact legacy 1.8.9 Minecraft.timer mapping");
                }

                if (score > best->score) {
                    best->score = score;
                    kpmc_copy_sig(best->owner_sig, sizeof(best->owner_sig), owner_sig);
                    kpmc_copy_name(best->field_name, sizeof(best->field_name), field_name);
                    kpmc_copy_sig(best->field_sig, sizeof(best->field_sig), field_sig);
                    kpmc_copy_name(best->tick_delta_field_name, sizeof(best->tick_delta_field_name), tick_delta_name);
                    kpmc_copy_name(best->tick_time_field_name, sizeof(best->tick_time_field_name), tick_time_name);
                    kpmc_copy_name(best->speed_field_name, sizeof(best->speed_field_name), speed_name);
                    kpmc_copy_name(best->tps_field_name, sizeof(best->tps_field_name), tps_name);
                    kpmc_copy_name(best->reasons, sizeof(best->reasons), reasons);
                }
            }

            kpmc_jvmti_deallocate(jvmti, field_name);
            kpmc_jvmti_deallocate(jvmti, field_sig);
            kpmc_jvmti_deallocate(jvmti, field_generic);
        }

        kpmc_jvmti_deallocate(jvmti, fields);
        kpmc_jvmti_deallocate(jvmti, owner_sig);
        kpmc_jvmti_deallocate(jvmti, owner_generic);
    }
}

static void kpmc_store_timer_candidate(const KpmcTimerCandidate *candidate) {
    if (!candidate || candidate->score <= 0) {
        return;
    }

    g_automapper_result.has_timer = true;
    g_automapper_result.timer_score = candidate->score;
    kpmc_copy_sig(g_automapper_result.timer_owner_sig,
                  sizeof(g_automapper_result.timer_owner_sig),
                  candidate->owner_sig);
    kpmc_copy_name(g_automapper_result.timer_field_name,
                   sizeof(g_automapper_result.timer_field_name),
                   candidate->field_name);
    kpmc_copy_sig(g_automapper_result.timer_field_sig,
                  sizeof(g_automapper_result.timer_field_sig),
                  candidate->field_sig);
    kpmc_copy_name(g_automapper_result.timer_tick_delta_field_name,
                   sizeof(g_automapper_result.timer_tick_delta_field_name),
                   candidate->tick_delta_field_name);
    kpmc_copy_name(g_automapper_result.timer_tick_time_field_name,
                   sizeof(g_automapper_result.timer_tick_time_field_name),
                   candidate->tick_time_field_name);
    kpmc_copy_name(g_automapper_result.timer_speed_field_name,
                   sizeof(g_automapper_result.timer_speed_field_name),
                   candidate->speed_field_name);
    kpmc_copy_name(g_automapper_result.timer_tps_field_name,
                   sizeof(g_automapper_result.timer_tps_field_name),
                   candidate->tps_field_name);
}

static int kpmc_is_fast_timer_owner(const char *sig) {
    return sig &&
           (strcmp(sig, "Lnet/minecraft/client/Minecraft;") == 0 ||
            strcmp(sig, "Lave;") == 0 ||
            strstr(sig, "/minecraft/client/Minecraft"));
}

static int kpmc_is_fast_timer_field_name(const char *name) {
    return name &&
           (strcmp(name, "timer") == 0 ||
            strcmp(name, "field_71428_T") == 0 ||
            strcmp(name, "Y") == 0);
}

static int kpmc_find_timer_candidate_fast(jvmtiEnv *jvmti,
                                          jclass *classes,
                                          jint class_count,
                                          KpmcTimerCandidate *best) {
    jint i;

    ZeroMemory(best, sizeof(*best));

    for (i = 0; i < class_count; i++) {
        char *owner_sig = NULL;
        char *owner_generic = NULL;
        jfieldID *fields = NULL;
        jint field_count = 0;
        jvmtiError err;
        jint j;

        err = jvmti->GetClassSignature(classes[i], &owner_sig, &owner_generic);
        if (err != JVMTI_ERROR_NONE || !kpmc_is_fast_timer_owner(owner_sig)) {
            kpmc_jvmti_deallocate(jvmti, owner_sig);
            kpmc_jvmti_deallocate(jvmti, owner_generic);
            continue;
        }

        err = jvmti->GetClassFields(classes[i], &field_count, &fields);
        if (err != JVMTI_ERROR_NONE) {
            kpmc_jvmti_deallocate(jvmti, owner_sig);
            kpmc_jvmti_deallocate(jvmti, owner_generic);
            continue;
        }

        for (j = 0; j < field_count; j++) {
            char *field_name = NULL;
            char *field_sig = NULL;
            char *field_generic = NULL;
            char tick_delta_name[128] = "";
            char tick_time_name[128] = "";
            char speed_name[128] = "";
            char tps_name[128] = "";
            char reasons[KPMC_MAX_REASON] = "";
            int score = 0;

            err = jvmti->GetFieldName(classes[i], fields[j], &field_name, &field_sig, &field_generic);
            if (err != JVMTI_ERROR_NONE || !field_sig || field_sig[0] != 'L' || !kpmc_is_fast_timer_field_name(field_name)) {
                kpmc_jvmti_deallocate(jvmti, field_name);
                kpmc_jvmti_deallocate(jvmti, field_sig);
                kpmc_jvmti_deallocate(jvmti, field_generic);
                continue;
            }

            score = kpmc_score_modern_timer_type(jvmti,
                                                 classes,
                                                 class_count,
                                                 field_sig,
                                                 tick_delta_name,
                                                 sizeof(tick_delta_name),
                                                 tick_time_name,
                                                 sizeof(tick_time_name),
                                                 speed_name,
                                                 sizeof(speed_name),
                                                 tps_name,
                                                 sizeof(tps_name),
                                                 reasons,
                                                 sizeof(reasons));

            if (score > 0) {
                score += 500;
                kpmc_append_reason(reasons, sizeof(reasons), "fast owner/field match");
                if (strcmp(owner_sig, "Lave;") == 0 && strcmp(field_name, "Y") == 0 && strcmp(field_sig, "Lavl;") == 0) {
                    score += 500;
                    kpmc_append_reason(reasons, sizeof(reasons), "exact legacy 1.8.9 Minecraft.timer mapping");
                }

                if (score > best->score) {
                    best->score = score;
                    kpmc_copy_sig(best->owner_sig, sizeof(best->owner_sig), owner_sig);
                    kpmc_copy_name(best->field_name, sizeof(best->field_name), field_name);
                    kpmc_copy_sig(best->field_sig, sizeof(best->field_sig), field_sig);
                    kpmc_copy_name(best->tick_delta_field_name, sizeof(best->tick_delta_field_name), tick_delta_name);
                    kpmc_copy_name(best->tick_time_field_name, sizeof(best->tick_time_field_name), tick_time_name);
                    kpmc_copy_name(best->speed_field_name, sizeof(best->speed_field_name), speed_name);
                    kpmc_copy_name(best->tps_field_name, sizeof(best->tps_field_name), tps_name);
                    kpmc_copy_name(best->reasons, sizeof(best->reasons), reasons);
                }
            }

            kpmc_jvmti_deallocate(jvmti, field_name);
            kpmc_jvmti_deallocate(jvmti, field_sig);
            kpmc_jvmti_deallocate(jvmti, field_generic);
        }

        kpmc_jvmti_deallocate(jvmti, fields);
        kpmc_jvmti_deallocate(jvmti, owner_sig);
        kpmc_jvmti_deallocate(jvmti, owner_generic);
    }

    return best->score > 0;
}

static void kpmc_write_fast_timer_map(const KpmcTimerCandidate *timer_candidate, jint class_count) {
    char map_path[MAX_PATH];
    FILE *out;

    if (!kpmc_temp_file_path(map_path, sizeof(map_path), "kpmc-map.txt")) {
        kpmc_log("could not resolve map file path");
        return;
    }

    out = fopen(map_path, "w");
    if (!out) {
        kpmc_log("could not open map file: %s", map_path);
        return;
    }

    fprintf(out, "kpmc runtime automapper report\n");
    fprintf(out, "mode=fast\n");
    fprintf(out, "pid=%lu\n", (unsigned long)GetCurrentProcessId());
    fprintf(out, "classes=%d\n\n", (int)class_count);
    fprintf(out, "[Timer candidate]\n");

    if (timer_candidate && timer_candidate->score > 0) {
        fprintf(out, "score=%d owner=%s field=%s sig=%s tick_delta_field=%s tick_time_field=%s speed_field=%s tps_field=%s\n   reasons=%s\n",
                timer_candidate->score,
                timer_candidate->owner_sig,
                timer_candidate->field_name,
                timer_candidate->field_sig,
                timer_candidate->tick_delta_field_name,
                timer_candidate->tick_time_field_name,
                timer_candidate->speed_field_name,
                timer_candidate->tps_field_name,
                timer_candidate->reasons);
    } else {
        fprintf(out, "unresolved\n");
    }

    fclose(out);
    kpmc_log("wrote fast runtime automapper report to %s", map_path);
}

static int kpmc_class_has_static_self_field(jvmtiEnv *jvmti, jclass klass, const char *class_sig) {
    jint field_count = 0;
    jfieldID *fields = NULL;
    jvmtiError err;
    int found = 0;
    jint i;

    err = jvmti->GetClassFields(klass, &field_count, &fields);
    if (err != JVMTI_ERROR_NONE) {
        return 0;
    }

    for (i = 0; i < field_count && !found; i++) {
        char *name = NULL;
        char *signature = NULL;
        char *generic = NULL;
        jint modifiers = 0;

        err = jvmti->GetFieldName(klass, fields[i], &name, &signature, &generic);
        if (err == JVMTI_ERROR_NONE) {
            if (jvmti->GetFieldModifiers(klass, fields[i], &modifiers) != JVMTI_ERROR_NONE) {
                modifiers = 0;
            }
            found = ((modifiers & KPMC_ACC_STATIC) != 0 && signature && class_sig && strcmp(signature, class_sig) == 0);
        }

        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return found;
}

static void kpmc_score_class(jvmtiEnv *jvmti,
                             jclass klass,
                             const char *class_sig,
                             jint class_modifiers,
                             KpmcCandidate *client,
                             KpmcCandidate *screen) {
    static const char *client_name_needles[] = {"MinecraftClient", "Minecraft;", "class_310", "Lave;", NULL};
    static const char *screen_name_needles[] = {"Screen", "class_437", NULL};
    static const char *client_field_needles[] = {
        "ClientPlayerEntity", "ClientWorld", "Screen;", "class_746", "class_638", "class_437", NULL
    };
    static const char *screen_field_needles[] = {"Text;", "List;", "Button", "class_2561", "class_339", NULL};
    static const char *screen_method_needles[] = {"DrawContext", "MatrixStack", "class_332", "class_4587", NULL};
    jint field_count = 0;
    jint method_count = 0;
    jfieldID *fields = NULL;
    jmethodID *methods = NULL;
    jvmtiError err;
    int object_fields = 0;
    int client_relevant_fields = 0;
    int screen_relevant_fields = 0;
    int render_like_methods = 0;
    int no_arg_object_methods = 0;
    int has_get_instance_like = 0;
    int has_render_like_name = 0;
    jint i;

    ZeroMemory(client, sizeof(*client));
    ZeroMemory(screen, sizeof(*screen));
    kpmc_copy_sig(client->signature, sizeof(client->signature), class_sig);
    kpmc_copy_sig(screen->signature, sizeof(screen->signature), class_sig);

    if (!class_sig || class_sig[0] == '\0' || kpmc_is_noise_class(class_sig)) {
        client->score -= 80;
        screen->score -= 80;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "noise package");
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "noise package");
        return;
    }

    if (strstr(class_sig, "/minecraft/")) {
        client->score += 15;
        screen->score += 15;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "minecraft package");
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "minecraft package");
    }

    if (kpmc_is_literal_minecraft_client(class_sig)) {
        client->score += 500;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), strcmp(class_sig, "Lave;") == 0 ? "legacy 1.8.9 Minecraft class" : "literal Minecraft client class");
    }

    if (kpmc_is_literal_screen(class_sig)) {
        screen->score += 500;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "literal Screen class");
    }

    if (kpmc_sig_contains_any(class_sig, client_name_needles)) {
        client->score += 120;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "known client name");
    }

    if (kpmc_sig_contains_any(class_sig, screen_name_needles)) {
        screen->score += 120;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "known screen name");
    }

    if ((class_modifiers & KPMC_ACC_ABSTRACT) != 0) {
        screen->score += 8;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "abstract class");
    }

    if ((class_modifiers & KPMC_ACC_INTERFACE) != 0) {
        client->score -= 40;
        screen->score -= 30;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "interface penalty");
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "interface penalty");
    }

    if (kpmc_class_has_static_self_field(jvmti, klass, class_sig)) {
        client->score += 45;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "static self field");
    }

    err = jvmti->GetClassFields(klass, &field_count, &fields);
    if (err == JVMTI_ERROR_NONE) {
        for (i = 0; i < field_count; i++) {
            char *name = NULL;
            char *signature = NULL;
            char *generic = NULL;

            err = jvmti->GetFieldName(klass, fields[i], &name, &signature, &generic);
            if (err == JVMTI_ERROR_NONE && signature) {
                if (signature[0] == 'L' || signature[0] == '[') {
                    object_fields++;
                }
                if (kpmc_sig_contains_any(signature, client_field_needles)) {
                    client_relevant_fields++;
                }
                if (kpmc_sig_contains_any(signature, screen_field_needles)) {
                    screen_relevant_fields++;
                }
            }

            kpmc_jvmti_deallocate(jvmti, name);
            kpmc_jvmti_deallocate(jvmti, signature);
            kpmc_jvmti_deallocate(jvmti, generic);
        }
        kpmc_jvmti_deallocate(jvmti, fields);
    }

    err = jvmti->GetClassMethods(klass, &method_count, &methods);
    if (err == JVMTI_ERROR_NONE) {
        for (i = 0; i < method_count; i++) {
            char *name = NULL;
            char *signature = NULL;
            char *generic = NULL;

            err = jvmti->GetMethodName(methods[i], &name, &signature, &generic);
            if (err == JVMTI_ERROR_NONE && signature) {
                if (strcmp(signature, "()Ljava/lang/String;") == 0 || strncmp(signature, "()L", 3) == 0) {
                    no_arg_object_methods++;
                }
                if (kpmc_sig_contains_any(signature, screen_method_needles)) {
                    render_like_methods++;
                }
                if (name && (strcmp(name, "getInstance") == 0 || strcmp(name, "method_1551") == 0)) {
                    has_get_instance_like = 1;
                }
                if (name && (strcmp(name, "render") == 0 || strcmp(name, "method_25394") == 0)) {
                    has_render_like_name = 1;
                }
            }

            kpmc_jvmti_deallocate(jvmti, name);
            kpmc_jvmti_deallocate(jvmti, signature);
            kpmc_jvmti_deallocate(jvmti, generic);
        }
        kpmc_jvmti_deallocate(jvmti, methods);
    }

    if (field_count > 20) {
        client->score += 10;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "many fields");
    }
    if (method_count > 50) {
        client->score += 10;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "many methods");
    }
    if (object_fields > 15) {
        client->score += 10;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "many object fields");
    }
    if (client_relevant_fields > 0) {
        client->score += client_relevant_fields * 18;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "client-shaped field descriptors");
    }
    if (has_get_instance_like) {
        client->score += 40;
        kpmc_append_reason(client->reasons, sizeof(client->reasons), "getInstance-like method");
    }
    if (screen_relevant_fields > 0) {
        screen->score += screen_relevant_fields * 12;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "screen-shaped field descriptors");
    }
    if (render_like_methods > 0) {
        screen->score += render_like_methods * 14;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "render-shaped method descriptors");
    }
    if (no_arg_object_methods > 8) {
        screen->score += 8;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "many object getters");
    }
    if (has_render_like_name) {
        screen->score += 25;
        kpmc_append_reason(screen->reasons, sizeof(screen->reasons), "render-like method name");
    }
}

static void kpmc_write_runtime_map(jvmtiEnv *jvmti, jclass *classes, jint class_count) {
    KpmcCandidate top_clients[KPMC_TOP_CANDIDATES];
    KpmcCandidate top_screens[KPMC_TOP_CANDIDATES];
    KpmcTimerCandidate timer_candidate;
    char map_path[MAX_PATH];
    FILE *out;
    jint i;

    ZeroMemory(top_clients, sizeof(top_clients));
    ZeroMemory(top_screens, sizeof(top_screens));

    for (i = 0; i < class_count; i++) {
        char *signature = NULL;
        char *generic = NULL;
        jint modifiers = 0;
        KpmcCandidate client;
        KpmcCandidate screen;
        jvmtiError err;

        err = jvmti->GetClassSignature(classes[i], &signature, &generic);
        if (err != JVMTI_ERROR_NONE || !signature) {
            kpmc_jvmti_deallocate(jvmti, signature);
            kpmc_jvmti_deallocate(jvmti, generic);
            continue;
        }

        if (jvmti->GetClassModifiers(classes[i], &modifiers) != JVMTI_ERROR_NONE) {
            modifiers = 0;
        }

        kpmc_score_class(jvmti, classes[i], signature, modifiers, &client, &screen);
        kpmc_consider_candidate(top_clients, KPMC_TOP_CANDIDATES, &client);
        kpmc_consider_candidate(top_screens, KPMC_TOP_CANDIDATES, &screen);

        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);
    }

    ZeroMemory(&g_automapper_result, sizeof(g_automapper_result));
    if (top_clients[0].score > 0) {
        g_automapper_result.has_minecraft_client = true;
        g_automapper_result.minecraft_client_score = top_clients[0].score;
        snprintf(g_automapper_result.minecraft_client_sig,
                 sizeof(g_automapper_result.minecraft_client_sig),
                 "%s",
                 top_clients[0].signature);
    }
    if (top_screens[0].score > 0) {
        g_automapper_result.has_screen = true;
        g_automapper_result.screen_score = top_screens[0].score;
        snprintf(g_automapper_result.screen_sig, sizeof(g_automapper_result.screen_sig), "%s", top_screens[0].signature);
    }

    kpmc_find_timer_candidate(jvmti, classes, class_count, &top_clients[0], &timer_candidate);
    if (timer_candidate.score > 0) {
        kpmc_store_timer_candidate(&timer_candidate);
    }

    if (!kpmc_temp_file_path(map_path, sizeof(map_path), "kpmc-map.txt")) {
        kpmc_log("could not resolve map file path");
        return;
    }

    out = fopen(map_path, "w");
    if (!out) {
        kpmc_log("could not open map file: %s", map_path);
        return;
    }

    fprintf(out, "kpmc runtime automapper report\n");
    fprintf(out, "pid=%lu\n", (unsigned long)GetCurrentProcessId());
    fprintf(out, "classes=%d\n\n", (int)class_count);

    fprintf(out, "[MinecraftClient candidates]\n");
    for (i = 0; i < KPMC_TOP_CANDIDATES; i++) {
        if (top_clients[i].score <= 0) {
            continue;
        }
        fprintf(out, "%d. score=%d sig=%s\n   reasons=%s\n",
                (int)i + 1,
                top_clients[i].score,
                top_clients[i].signature,
                top_clients[i].reasons);
    }

    fprintf(out, "\n[Screen candidates]\n");
    for (i = 0; i < KPMC_TOP_CANDIDATES; i++) {
        if (top_screens[i].score <= 0) {
            continue;
        }
        fprintf(out, "%d. score=%d sig=%s\n   reasons=%s\n",
                (int)i + 1,
                top_screens[i].score,
                top_screens[i].signature,
                top_screens[i].reasons);
    }

    fprintf(out, "\n[Timer candidate]\n");
    if (timer_candidate.score > 0) {
        fprintf(out, "score=%d owner=%s field=%s sig=%s tick_delta_field=%s tick_time_field=%s speed_field=%s tps_field=%s\n   reasons=%s\n",
                timer_candidate.score,
                timer_candidate.owner_sig,
                timer_candidate.field_name,
                timer_candidate.field_sig,
                timer_candidate.tick_delta_field_name,
                timer_candidate.tick_time_field_name,
                timer_candidate.speed_field_name,
                timer_candidate.tps_field_name,
                timer_candidate.reasons);
    } else {
        fprintf(out, "unresolved\n");
    }

    fclose(out);
    kpmc_log("wrote runtime automapper report to %s", map_path);
}

void kpmc_run_runtime_automapper(JavaVM *vm) {
    jvmtiEnv *jvmti;
    jclass *classes = NULL;
    jint class_count = 0;
    KpmcTimerCandidate fast_timer_candidate;
    jvmtiError err;

    kpmc_log("runtime automapper starting");

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti) {
        kpmc_log("runtime automapper failed: JVMTI unavailable");
        return;
    }

    err = jvmti->GetLoadedClasses(&class_count, &classes);
    if (err != JVMTI_ERROR_NONE) {
        kpmc_log("GetLoadedClasses failed err=%d", err);
        return;
    }

    if (kpmc_find_timer_candidate_fast(jvmti, classes, class_count, &fast_timer_candidate)) {
        kpmc_store_timer_candidate(&fast_timer_candidate);
        kpmc_log("runtime automapper fast timer mapped owner=%s field=%s sig=%s speed_field=%s tps_field=%s score=%d",
                 fast_timer_candidate.owner_sig,
                 fast_timer_candidate.field_name,
                 fast_timer_candidate.field_sig,
                 fast_timer_candidate.speed_field_name,
                 fast_timer_candidate.tps_field_name,
                 fast_timer_candidate.score);
    } else {
        kpmc_log("runtime automapper fast timer unresolved");
    }

    kpmc_write_fast_timer_map(&fast_timer_candidate, class_count);
    kpmc_jvmti_deallocate(jvmti, classes);
    kpmc_log("runtime automapper fast processed %d loaded classes", (int)class_count);
}
