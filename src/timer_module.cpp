#include "timer_module.h"

#include "automapper.h"
#include "jvm.h"
#include "log.h"

#include "imgui.h"

#include <cmath>
#include <cstring>
#include <string>

KpmcTimerModule::KpmcTimerModule()
    : KpmcModule("Timer", KpmcModuleCategory::Utility),
      speed_(1.0f),
      last_applied_speed_(1.0f),
      waiting_for_map_logged_(false) {
}

void KpmcTimerModule::on_enable() {
    apply_timer_speed(speed_);
}

void KpmcTimerModule::on_disable() {
    apply_timer_speed(1.0f);
}

void KpmcTimerModule::on_tick() {
    if (std::fabs(speed_ - last_applied_speed_) > 0.001f) {
        apply_timer_speed(speed_);
    }
}

void KpmcTimerModule::on_imgui() {
    bool changed = ImGui::SliderFloat("##timer-speed", &speed_, 0.5f, 2.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextColored(ImVec4(0.58f, 0.54f, 0.68f, 1.00f), "Speed");

    if (changed && enabled()) {
        apply_timer_speed(speed_);
    }
}

void KpmcTimerModule::append_debug_info(std::string &out) const {
    const KpmcAutomapperResult *map = kpmc_automapper_get_result();

    KpmcModule::append_debug_info(out);
    out += "speed=" + std::to_string(speed_) + "\n";
    out += "last_applied_speed=" + std::to_string(last_applied_speed_) + "\n";
    out += "waiting_for_map_logged=" + std::string(waiting_for_map_logged_ ? "true" : "false") + "\n";
    if (map && map->has_timer) {
        out += "timer.owner=" + std::string(map->timer_owner_sig) + "\n";
        out += "timer.field=" + std::string(map->timer_field_name) + "\n";
        out += "timer.sig=" + std::string(map->timer_field_sig) + "\n";
        out += "timer.speed_field=" + std::string(map->timer_speed_field_name) + "\n";
        out += "timer.tps_field=" + std::string(map->timer_tps_field_name) + "\n";
        out += "timer.score=" + std::to_string(map->timer_score) + "\n";
    } else {
        out += "timer=<unresolved>\n";
    }
}

void KpmcTimerModule::apply_timer_speed(float speed) {
    const KpmcAutomapperResult *map = kpmc_automapper_get_result();
    JavaVM *vm = kpmc_get_java_vm();
    JNIEnv *env = nullptr;
    jclass minecraft_class = nullptr;
    jobject minecraft = nullptr;
    jfieldID timer_field = nullptr;
    jobject timer = nullptr;
    jclass timer_class = nullptr;
    jfieldID speed_field = nullptr;
    jfieldID tps_field = nullptr;
    int did_attach = 0;
    bool applied = false;

    if (!vm) {
        kpmc_log("timer apply failed speed=%.3f reason=no cached JavaVM", speed);
        return;
    }

    if (!map || !map->has_timer) {
        if (!waiting_for_map_logged_) {
            kpmc_log("timer apply deferred speed=%.3f reason=automapper result not ready", speed);
            waiting_for_map_logged_ = true;
        }
        return;
    }

    env = kpmc_attach_current_thread(vm, &did_attach);
    if (!env) {
        kpmc_log("timer apply failed speed=%.3f reason=attach failed", speed);
        return;
    }

    minecraft_class = kpmc_find_loaded_class_by_signature(env, vm, map->timer_owner_sig);
    if (!minecraft_class) {
        kpmc_log("timer apply failed speed=%.3f reason=minecraft class not found sig=%s", speed, map->timer_owner_sig);
        goto cleanup;
    }

    minecraft = resolve_minecraft_instance(env, vm, minecraft_class, map->timer_owner_sig);
    if (!minecraft) {
        kpmc_log("timer apply failed speed=%.3f reason=minecraft instance not found owner=%s", speed, map->timer_owner_sig);
        goto cleanup;
    }

    timer_field = env->GetFieldID(minecraft_class, map->timer_field_name, map->timer_field_sig);
    if (!timer_field || env->ExceptionCheck()) {
        env->ExceptionClear();
        kpmc_log("timer apply failed speed=%.3f reason=timer field not found field=%s sig=%s",
                 speed,
                 map->timer_field_name,
                 map->timer_field_sig);
        goto cleanup;
    }

    timer = env->GetObjectField(minecraft, timer_field);
    if (!timer || env->ExceptionCheck()) {
        env->ExceptionClear();
        kpmc_log("timer apply failed speed=%.3f reason=timer object is null", speed);
        goto cleanup;
    }

    timer_class = env->GetObjectClass(timer);
    if (!timer_class || env->ExceptionCheck()) {
        env->ExceptionClear();
        kpmc_log("timer apply failed speed=%.3f reason=timer class lookup failed", speed);
        goto cleanup;
    }

    if (map->timer_speed_field_name[0] != '\0') {
        speed_field = env->GetFieldID(timer_class, map->timer_speed_field_name, "F");
        if (!speed_field || env->ExceptionCheck()) {
            env->ExceptionClear();
            kpmc_log("timer apply failed speed=%.3f reason=speed field not found field=%s",
                     speed,
                     map->timer_speed_field_name);
            goto cleanup;
        }

        env->SetFloatField(timer, speed_field, (jfloat)speed);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            kpmc_log("timer apply failed speed=%.3f reason=SetFloatField speed failed", speed);
            goto cleanup;
        }
        applied = true;
    }

    if (map->timer_tps_field_name[0] != '\0') {
        tps_field = env->GetFieldID(timer_class, map->timer_tps_field_name, "F");
        if (!tps_field || env->ExceptionCheck()) {
            env->ExceptionClear();
            kpmc_log("timer apply failed speed=%.3f reason=tps field not found field=%s",
                     speed,
                     map->timer_tps_field_name);
            goto cleanup;
        }

        env->SetFloatField(timer, tps_field, (jfloat)(20.0f * speed));
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            kpmc_log("timer apply failed speed=%.3f reason=SetFloatField tps failed", speed);
            goto cleanup;
        }
        applied = true;
    }

    if (applied) {
        last_applied_speed_ = speed;
        waiting_for_map_logged_ = false;
        kpmc_log("timer applied speed=%.3f owner=%s field=%s sig=%s speed_field=%s tps_field=%s score=%d",
                 speed,
                 map->timer_owner_sig,
                 map->timer_field_name,
                 map->timer_field_sig,
                 map->timer_speed_field_name,
                 map->timer_tps_field_name,
                 map->timer_score);
    } else {
        kpmc_log("timer apply failed speed=%.3f reason=no writable timer control field", speed);
    }

cleanup:
    if (timer_class) {
        env->DeleteLocalRef(timer_class);
    }
    if (timer) {
        env->DeleteLocalRef(timer);
    }
    if (minecraft) {
        env->DeleteLocalRef(minecraft);
    }
    if (minecraft_class) {
        env->DeleteLocalRef(minecraft_class);
    }
    if (did_attach) {
        vm->DetachCurrentThread();
    }
}

jobject KpmcTimerModule::resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig) {
    static const char *method_names[] = {"getMinecraft", "getInstance", "method_1551", nullptr};
    jvmtiEnv *jvmti;
    jfieldID *fields = nullptr;
    jint field_count = 0;
    jvmtiError err;
    char method_sig[KPMC_MAX_SIG + 4];
    jint i;

    if (!env || !vm || !minecraft_class || !minecraft_sig || minecraft_sig[0] == '\0') {
        return nullptr;
    }

    snprintf(method_sig, sizeof(method_sig), "()%s", minecraft_sig);

    for (i = 0; method_names[i]; i++) {
        jmethodID method = env->GetStaticMethodID(minecraft_class, method_names[i], method_sig);
        jobject instance;

        if (!method || env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }

        instance = env->CallStaticObjectMethod(minecraft_class, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        if (instance) {
            return instance;
        }
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti) {
        return nullptr;
    }

    err = jvmti->GetClassFields(minecraft_class, &field_count, &fields);
    if (err != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *signature = nullptr;
        char *generic = nullptr;
        jint modifiers = 0;
        jobject instance = nullptr;

        err = jvmti->GetFieldName(minecraft_class, fields[i], &name, &signature, &generic);
        if (err == JVMTI_ERROR_NONE &&
            signature &&
            std::strcmp(signature, minecraft_sig) == 0 &&
            jvmti->GetFieldModifiers(minecraft_class, fields[i], &modifiers) == JVMTI_ERROR_NONE &&
            (modifiers & KPMC_ACC_STATIC) != 0) {
            instance = env->GetStaticObjectField(minecraft_class, fields[i]);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                instance = nullptr;
            }
        }

        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, signature);
        kpmc_jvmti_deallocate(jvmti, generic);

        if (instance) {
            kpmc_jvmti_deallocate(jvmti, fields);
            return instance;
        }
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return nullptr;
}
