#include "fly_module.h"

#include "jvm.h"
#include "log.h"

#include "imgui.h"

#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>

KpmcFlyModule::KpmcFlyModule()
    : KpmcModule("Fly", KpmcModuleCategory::Movement),
      mode_(KpmcFlyMode::Vanilla),
      speed_(1.0f),
      original_cached_(false),
      original_is_flying_(false),
      original_allow_flying_(false),
      original_fly_speed_(0.05f),
      last_applied_(false),
      last_status_("idle"),
      last_minecraft_sig_(""),
      last_player_sig_(""),
      last_capabilities_sig_(""),
      last_fields_("") {
}

void KpmcFlyModule::on_enable() {
    mark_status("enabled");
    kpmc_log("fly enabled mode=%s speed=%.2f", mode_name(), speed_);
    apply_fly(true);
}

void KpmcFlyModule::on_disable() {
    apply_fly(false);
    mark_status("disabled");
    kpmc_log("fly disabled");
}

void KpmcFlyModule::on_tick() {
    apply_fly(true);
}

void KpmcFlyModule::on_imgui() {
    const char *modes[] = {"Vanilla", "Velocity"};
    int selected_mode = (int)mode_;
    float width = ImGui::GetContentRegionAvail().x;
    float mode_width = std::max(92.0f, width * 0.38f);

    ImGui::PushItemWidth(mode_width);
    if (ImGui::Combo("##fly-mode", &selected_mode, modes, IM_ARRAYSIZE(modes))) {
        KpmcFlyMode next_mode = (KpmcFlyMode)selected_mode;
        if (next_mode != mode_) {
            if (enabled()) {
                apply_fly(false);
            }
            mode_ = next_mode;
            original_cached_ = false;
            if (enabled()) {
                apply_fly(true);
            }
        }
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::PushItemWidth(std::max(96.0f, width - mode_width - 10.0f));
    ImGui::SliderFloat("##fly-speed", &speed_, 0.5f, 6.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopItemWidth();
    ImGui::TextColored(ImVec4(0.58f, 0.54f, 0.68f, 1.00f), "%s | Speed | %s", mode_name(), last_status_);
}

void KpmcFlyModule::append_debug_info(std::string &out) const {
    KpmcModule::append_debug_info(out);
    out += "mode=" + std::string(mode_name()) + "\n";
    out += "speed=" + std::to_string(speed_) + "\n";
    out += "status=" + std::string(last_status_) + "\n";
    out += "last_applied=" + std::string(last_applied_ ? "true" : "false") + "\n";
    out += "original_cached=" + std::string(original_cached_ ? "true" : "false") + "\n";
    out += "original_is_flying=" + std::string(original_is_flying_ ? "true" : "false") + "\n";
    out += "original_allow_flying=" + std::string(original_allow_flying_ ? "true" : "false") + "\n";
    out += "original_fly_speed=" + std::to_string(original_fly_speed_) + "\n";
    out += "minecraft=" + std::string(last_minecraft_sig_[0] ? last_minecraft_sig_ : "unresolved") + "\n";
    out += "player=" + std::string(last_player_sig_[0] ? last_player_sig_ : "unresolved") + "\n";
    out += "capabilities=" + std::string(last_capabilities_sig_[0] ? last_capabilities_sig_ : "unresolved") + "\n";
    out += "fields=" + std::string(last_fields_[0] ? last_fields_ : "unresolved") + "\n";
}

bool KpmcFlyModule::apply_fly(bool active) {
    static const char *minecraft_sigs[] = {
        "Lnet/minecraft/client/Minecraft;",
        "Lave;",
        "Lazd;",
        nullptr
    };
    JavaVM *vm = kpmc_get_java_vm();
    JNIEnv *env = nullptr;
    int did_attach = 0;
    jclass minecraft_class = nullptr;
    jobject minecraft = nullptr;
    jobject player = nullptr;
    bool ok = false;

    if (!vm) {
        mark_status("no cached JavaVM");
        return false;
    }

    env = kpmc_attach_current_thread(vm, &did_attach);
    if (!env) {
        mark_status("attach failed");
        return false;
    }

    for (int i = 0; minecraft_sigs[i]; i++) {
        minecraft_class = kpmc_find_loaded_class_by_signature(env, vm, minecraft_sigs[i]);
        if (minecraft_class) {
            snprintf(last_minecraft_sig_, sizeof(last_minecraft_sig_), "%s", minecraft_sigs[i]);
            minecraft = resolve_minecraft_instance(env, vm, minecraft_class, minecraft_sigs[i]);
            break;
        }
    }

    if (!minecraft_class || !minecraft) {
        mark_status("minecraft unresolved");
        goto cleanup;
    }

    player = resolve_player(env, vm, minecraft_class, minecraft);
    if (!player) {
        mark_status("not in world");
        goto cleanup;
    }

    switch (mode_) {
        case KpmcFlyMode::Vanilla:
            ok = apply_vanilla_fly(env, vm, player, active);
            break;
        case KpmcFlyMode::Velocity:
            ok = apply_velocity_fly(env, vm, player, active);
            break;
    }

    if (ok) {
        last_applied_ = active;
    }

cleanup:
    if (player) env->DeleteLocalRef(player);
    if (minecraft) env->DeleteLocalRef(minecraft);
    if (minecraft_class) env->DeleteLocalRef(minecraft_class);
    if (did_attach) vm->DetachCurrentThread();
    return ok;
}

bool KpmcFlyModule::apply_vanilla_fly(JNIEnv *env, JavaVM *vm, jobject player, bool active) {
    CapabilityRefs refs{};
    bool ok = false;

    if (!resolve_capabilities(env, vm, player, &refs)) {
        mark_status("capabilities unresolved");
        return false;
    }

    if (!original_cached_) {
        original_is_flying_ = refs.is_flying ? env->GetBooleanField(refs.capabilities, refs.is_flying) == JNI_TRUE : false;
        original_allow_flying_ = refs.allow_flying ? env->GetBooleanField(refs.capabilities, refs.allow_flying) == JNI_TRUE : false;
        original_fly_speed_ = refs.fly_speed ? env->GetFloatField(refs.capabilities, refs.fly_speed) : 0.05f;
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            original_is_flying_ = false;
            original_allow_flying_ = false;
            original_fly_speed_ = 0.05f;
        }
        original_cached_ = true;
    }

    if (active) {
        if (refs.allow_flying) {
            env->SetBooleanField(refs.capabilities, refs.allow_flying, JNI_TRUE);
        }
        if (refs.is_flying) {
            env->SetBooleanField(refs.capabilities, refs.is_flying, JNI_TRUE);
        }
        if (refs.fly_speed) {
            env->SetFloatField(refs.capabilities, refs.fly_speed, (jfloat)(0.05f * speed_));
        }
        mark_status("vanilla flying applied");
    } else {
        if (refs.allow_flying) {
            env->SetBooleanField(refs.capabilities, refs.allow_flying, original_allow_flying_ ? JNI_TRUE : JNI_FALSE);
        }
        if (refs.is_flying) {
            env->SetBooleanField(refs.capabilities, refs.is_flying, original_is_flying_ ? JNI_TRUE : JNI_FALSE);
        }
        if (refs.fly_speed) {
            env->SetFloatField(refs.capabilities, refs.fly_speed, (jfloat)original_fly_speed_);
        }
        original_cached_ = false;
        mark_status("vanilla flying restored");
    }

    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        mark_status("capability write failed");
        goto cleanup;
    }

    ok = true;

cleanup:
    if (refs.capabilities_class) env->DeleteLocalRef(refs.capabilities_class);
    if (refs.capabilities) env->DeleteLocalRef(refs.capabilities);
    return ok;
}

bool KpmcFlyModule::apply_velocity_fly(JNIEnv *env, JavaVM *vm, jobject player, bool active) {
    VelocityRefs refs{};
    float yaw;
    float radians;
    double forward = 0.0;
    double strafe = 0.0;
    double vertical = 0.0;
    double length;
    double base_speed = 0.55 * (double)speed_;
    double motion_x = 0.0;
    double motion_z = 0.0;

    if (!active) {
        original_cached_ = false;
        mark_status("velocity inactive");
        return true;
    }

    if (!resolve_velocity(env, vm, player, &refs)) {
        mark_status("velocity fields unresolved");
        return false;
    }

    if ((GetAsyncKeyState('W') & 0x8000) != 0) forward += 1.0;
    if ((GetAsyncKeyState('S') & 0x8000) != 0) forward -= 1.0;
    if ((GetAsyncKeyState('A') & 0x8000) != 0) strafe += 1.0;
    if ((GetAsyncKeyState('D') & 0x8000) != 0) strafe -= 1.0;
    if ((GetAsyncKeyState(VK_SPACE) & 0x8000) != 0) vertical += 1.0;
    if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) vertical -= 1.0;

    length = std::sqrt(forward * forward + strafe * strafe);
    if (length > 0.001) {
        forward /= length;
        strafe /= length;
    }

    yaw = env->GetFloatField(player, refs.rotation_yaw);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        mark_status("rotationYaw read failed");
        return false;
    }

    radians = yaw * 0.01745329251994329577f;
    motion_x = forward * -std::sin(radians) * base_speed + strafe * std::cos(radians) * base_speed;
    motion_z = forward * std::cos(radians) * base_speed + strafe * std::sin(radians) * base_speed;

    env->SetDoubleField(player, refs.motion_x, (jdouble)motion_x);
    env->SetDoubleField(player, refs.motion_y, (jdouble)(vertical != 0.0 ? vertical * base_speed : -0.02));
    env->SetDoubleField(player, refs.motion_z, (jdouble)motion_z);
    if (refs.fall_distance) {
        env->SetFloatField(player, refs.fall_distance, 0.0f);
    }
    if (refs.on_ground) {
        env->SetBooleanField(player, refs.on_ground, JNI_TRUE);
    }

    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        mark_status("velocity write failed");
        return false;
    }

    snprintf(last_fields_, sizeof(last_fields_), "motionX/motionY/motionZ/rotationYaw resolved fall_distance=%s on_ground=%s",
             refs.fall_distance ? "true" : "false",
             refs.on_ground ? "true" : "false");
    snprintf(last_capabilities_sig_, sizeof(last_capabilities_sig_), "%s", "Velocity");
    mark_status("velocity flying applied");
    return true;
}

jobject KpmcFlyModule::resolve_player(JNIEnv *env, JavaVM *vm, jclass minecraft_class, jobject minecraft) {
    struct Candidate {
        const char *name;
        const char *sig;
    };
    static const Candidate candidates[] = {
        {"thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;"},
        {"thePlayer", "Lnet/minecraft/client/entity/EntityClientPlayerMP;"},
        {"h", "Lbew;"},
        {"h", "Lbjk;"},
        {nullptr, nullptr}
    };
    jvmtiEnv *jvmti = nullptr;
    jfieldID *fields = nullptr;
    jint field_count = 0;

    for (int i = 0; candidates[i].name; i++) {
        jfieldID field = env->GetFieldID(minecraft_class, candidates[i].name, candidates[i].sig);
        jobject object;

        if (!field || env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        object = env->GetObjectField(minecraft, field);
        if (!env->ExceptionCheck() && object) {
            snprintf(last_player_sig_, sizeof(last_player_sig_), "%s.%s %s", last_minecraft_sig_, candidates[i].name, candidates[i].sig);
            return object;
        }
        env->ExceptionClear();
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti || jvmti->GetClassFields(minecraft_class, &field_count, &fields) != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (jint i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *sig = nullptr;
        char *generic = nullptr;
        jobject object = nullptr;

        jint modifiers = 0;

        if (jvmti->GetFieldName(minecraft_class, fields[i], &name, &sig, &generic) == JVMTI_ERROR_NONE &&
            sig &&
            sig[0] == 'L' &&
            jvmti->GetFieldModifiers(minecraft_class, fields[i], &modifiers) == JVMTI_ERROR_NONE &&
            (modifiers & KPMC_ACC_STATIC) == 0) {
            object = env->GetObjectField(minecraft, fields[i]);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                object = nullptr;
            }
            if (object) {
                VelocityRefs velocity_refs{};
                bool player_like = resolve_capabilities(env, vm, object, nullptr) ||
                                   resolve_velocity(env, vm, object, &velocity_refs);
                if (!player_like) {
                    env->DeleteLocalRef(object);
                    kpmc_jvmti_deallocate(jvmti, name);
                    kpmc_jvmti_deallocate(jvmti, sig);
                    kpmc_jvmti_deallocate(jvmti, generic);
                    continue;
                }

                snprintf(last_player_sig_, sizeof(last_player_sig_), "%s.%s %s", last_minecraft_sig_, name ? name : "?", sig);
                kpmc_jvmti_deallocate(jvmti, name);
                kpmc_jvmti_deallocate(jvmti, sig);
                kpmc_jvmti_deallocate(jvmti, generic);
                kpmc_jvmti_deallocate(jvmti, fields);
                return object;
            }
        }

        if (object) env->DeleteLocalRef(object);
        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, sig);
        kpmc_jvmti_deallocate(jvmti, generic);
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return nullptr;
}

bool KpmcFlyModule::resolve_capabilities(JNIEnv *env, JavaVM *vm, jobject player, CapabilityRefs *refs) {
    static const char *cap_names[] = {"capabilities", "field_71075_bZ", "bA", nullptr};
    static const char *cap_sigs[] = {"Lnet/minecraft/entity/player/PlayerCapabilities;", "Lwl;", nullptr};
    jclass player_class = nullptr;
    jobject capabilities = nullptr;
    jclass capabilities_class = nullptr;

    if (!env || !vm || !player) {
        return false;
    }

    player_class = env->GetObjectClass(player);
    if (!player_class) {
        return false;
    }

    for (int n = 0; cap_names[n] && !capabilities; n++) {
        for (int s = 0; cap_sigs[s] && !capabilities; s++) {
            jfieldID field = env->GetFieldID(player_class, cap_names[n], cap_sigs[s]);
            if (!field || env->ExceptionCheck()) {
                env->ExceptionClear();
                continue;
            }
            capabilities = env->GetObjectField(player, field);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                capabilities = nullptr;
            }
        }
    }

    if (!capabilities) {
        jfieldID dynamic_field = find_field_by_signature(env, vm, player_class, "Lnet/minecraft/entity/player/PlayerCapabilities;", 0);
        if (!dynamic_field) {
            dynamic_field = find_field_by_signature(env, vm, player_class, "Lwl;", 0);
        }
        if (dynamic_field) {
            capabilities = env->GetObjectField(player, dynamic_field);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                capabilities = nullptr;
            }
        }
    }

    if (!capabilities) {
        env->DeleteLocalRef(player_class);
        return false;
    }

    capabilities_class = env->GetObjectClass(capabilities);
    if (!capabilities_class || !capability_shape(env, vm, capabilities)) {
        if (capabilities_class) env->DeleteLocalRef(capabilities_class);
        env->DeleteLocalRef(capabilities);
        env->DeleteLocalRef(player_class);
        return false;
    }

    jfieldID is_flying = env->GetFieldID(capabilities_class, "isFlying", "Z");
    if (!is_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        is_flying = env->GetFieldID(capabilities_class, "field_75100_b", "Z");
    }
    if (!is_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        is_flying = env->GetFieldID(capabilities_class, "b", "Z");
    }
    if (!is_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        is_flying = find_field_by_signature(env, vm, capabilities_class, "Z", 1);
    }

    jfieldID allow_flying = env->GetFieldID(capabilities_class, "allowFlying", "Z");
    if (!allow_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        allow_flying = env->GetFieldID(capabilities_class, "field_75101_c", "Z");
    }
    if (!allow_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        allow_flying = env->GetFieldID(capabilities_class, "c", "Z");
    }
    if (!allow_flying || env->ExceptionCheck()) {
        env->ExceptionClear();
        allow_flying = find_field_by_signature(env, vm, capabilities_class, "Z", 2);
    }

    jfieldID fly_speed = env->GetFieldID(capabilities_class, "flySpeed", "F");
    if (!fly_speed || env->ExceptionCheck()) {
        env->ExceptionClear();
        fly_speed = env->GetFieldID(capabilities_class, "field_75096_f", "F");
    }
    if (!fly_speed || env->ExceptionCheck()) {
        env->ExceptionClear();
        fly_speed = env->GetFieldID(capabilities_class, "f", "F");
    }
    if (!fly_speed || env->ExceptionCheck()) {
        env->ExceptionClear();
        fly_speed = find_field_by_signature(env, vm, capabilities_class, "F", 0);
    }

    env->ExceptionClear();
    if (!is_flying || !allow_flying) {
        env->DeleteLocalRef(capabilities_class);
        env->DeleteLocalRef(capabilities);
        env->DeleteLocalRef(player_class);
        return false;
    }

    if (refs) {
        refs->capabilities = capabilities;
        refs->capabilities_class = capabilities_class;
        refs->is_flying = is_flying;
        refs->allow_flying = allow_flying;
        refs->fly_speed = fly_speed;
        snprintf(last_fields_, sizeof(last_fields_), "isFlying/allowFlying/flySpeed resolved fly_speed=%s", fly_speed ? "true" : "false");
        snprintf(last_capabilities_sig_, sizeof(last_capabilities_sig_), "%s", "PlayerCapabilities");
    } else {
        env->DeleteLocalRef(capabilities_class);
        env->DeleteLocalRef(capabilities);
    }

    env->DeleteLocalRef(player_class);
    return true;
}

bool KpmcFlyModule::resolve_velocity(JNIEnv *env, JavaVM *vm, jobject player, VelocityRefs *refs) {
    static const char *const motion_x_names[] = {"motionX", "field_70159_w", "v", nullptr};
    static const char *const motion_y_names[] = {"motionY", "field_70181_x", "w", nullptr};
    static const char *const motion_z_names[] = {"motionZ", "field_70179_y", "x", nullptr};
    static const char *const rotation_yaw_names[] = {"rotationYaw", "field_70177_z", "y", nullptr};
    static const char *const fall_distance_names[] = {"fallDistance", "field_70143_R", "O", nullptr};
    static const char *const on_ground_names[] = {"onGround", "field_70122_E", "C", nullptr};
    jclass player_class = nullptr;

    if (!env || !vm || !player || !refs) {
        return false;
    }

    player_class = env->GetObjectClass(player);
    if (!player_class) {
        return false;
    }

    refs->motion_x = find_named_field(env, player_class, "D", motion_x_names);
    refs->motion_y = find_named_field(env, player_class, "D", motion_y_names);
    refs->motion_z = find_named_field(env, player_class, "D", motion_z_names);
    refs->rotation_yaw = find_named_field(env, player_class, "F", rotation_yaw_names);
    refs->fall_distance = find_named_field(env, player_class, "F", fall_distance_names);
    refs->on_ground = find_named_field(env, player_class, "Z", on_ground_names);
    env->ExceptionClear();

    if (!refs->motion_x || !refs->motion_y || !refs->motion_z || !refs->rotation_yaw) {
        env->DeleteLocalRef(player_class);
        return false;
    }

    env->DeleteLocalRef(player_class);
    return true;
}

bool KpmcFlyModule::capability_shape(JNIEnv *env, JavaVM *vm, jobject object) {
    jvmtiEnv *jvmti = nullptr;
    jclass klass = nullptr;
    jfieldID *fields = nullptr;
    jint field_count = 0;
    int booleans = 0;
    int floats = 0;

    klass = env->GetObjectClass(object);
    jvmti = kpmc_get_jvmti(vm);
    if (!klass || !jvmti || jvmti->GetClassFields(klass, &field_count, &fields) != JVMTI_ERROR_NONE) {
        if (klass) env->DeleteLocalRef(klass);
        return false;
    }

    for (jint i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *sig = nullptr;
        char *generic = nullptr;
        if (jvmti->GetFieldName(klass, fields[i], &name, &sig, &generic) == JVMTI_ERROR_NONE && sig) {
            if (std::strcmp(sig, "Z") == 0) booleans++;
            if (std::strcmp(sig, "F") == 0) floats++;
        }
        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, sig);
        kpmc_jvmti_deallocate(jvmti, generic);
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    env->DeleteLocalRef(klass);
    return booleans >= 3 && floats >= 1;
}

jfieldID KpmcFlyModule::find_field_by_signature(JNIEnv *env, JavaVM *vm, jclass klass, const char *signature, int ordinal) {
    jvmtiEnv *jvmti = nullptr;
    jfieldID *fields = nullptr;
    jint field_count = 0;
    jfieldID result = nullptr;
    int seen = 0;

    if (!env || !vm || !klass || !signature) {
        return nullptr;
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti || jvmti->GetClassFields(klass, &field_count, &fields) != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (jint i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *sig = nullptr;
        char *generic = nullptr;
        if (jvmti->GetFieldName(klass, fields[i], &name, &sig, &generic) == JVMTI_ERROR_NONE &&
            sig &&
            std::strcmp(sig, signature) == 0) {
            if (seen == ordinal) {
                result = fields[i];
            }
            seen++;
        }
        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, sig);
        kpmc_jvmti_deallocate(jvmti, generic);
        if (result) {
            break;
        }
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return result;
}

jfieldID KpmcFlyModule::find_named_field(JNIEnv *env, jclass klass, const char *signature, const char *const *names) {
    if (!env || !klass || !signature || !names) {
        return nullptr;
    }

    for (int i = 0; names[i]; i++) {
        jfieldID field = env->GetFieldID(klass, names[i], signature);
        if (!field || env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        return field;
    }

    return nullptr;
}

jobject KpmcFlyModule::resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig) {
    static const char *method_names[] = {"getMinecraft", "getInstance", "method_1551", nullptr};
    jvmtiEnv *jvmti;
    jfieldID *fields = nullptr;
    jint field_count = 0;
    char method_sig[KPMC_MAX_SIG + 4];

    snprintf(method_sig, sizeof(method_sig), "()%s", minecraft_sig);
    for (int i = 0; method_names[i]; i++) {
        jmethodID method = env->GetStaticMethodID(minecraft_class, method_names[i], method_sig);
        jobject instance;
        if (!method || env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        instance = env->CallStaticObjectMethod(minecraft_class, method);
        if (!env->ExceptionCheck() && instance) {
            return instance;
        }
        env->ExceptionClear();
    }

    jvmti = kpmc_get_jvmti(vm);
    if (!jvmti || jvmti->GetClassFields(minecraft_class, &field_count, &fields) != JVMTI_ERROR_NONE) {
        return nullptr;
    }

    for (jint i = 0; i < field_count; i++) {
        char *name = nullptr;
        char *sig = nullptr;
        char *generic = nullptr;
        jint modifiers = 0;
        jobject instance = nullptr;
        if (jvmti->GetFieldName(minecraft_class, fields[i], &name, &sig, &generic) == JVMTI_ERROR_NONE &&
            sig &&
            std::strcmp(sig, minecraft_sig) == 0 &&
            jvmti->GetFieldModifiers(minecraft_class, fields[i], &modifiers) == JVMTI_ERROR_NONE &&
            (modifiers & KPMC_ACC_STATIC) != 0) {
            instance = env->GetStaticObjectField(minecraft_class, fields[i]);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                instance = nullptr;
            }
        }
        kpmc_jvmti_deallocate(jvmti, name);
        kpmc_jvmti_deallocate(jvmti, sig);
        kpmc_jvmti_deallocate(jvmti, generic);
        if (instance) {
            kpmc_jvmti_deallocate(jvmti, fields);
            return instance;
        }
    }

    kpmc_jvmti_deallocate(jvmti, fields);
    return nullptr;
}

void KpmcFlyModule::mark_status(const char *status) {
    snprintf(last_status_, sizeof(last_status_), "%s", status ? status : "");
}

const char *KpmcFlyModule::mode_name() const {
    switch (mode_) {
        case KpmcFlyMode::Vanilla:
            return "Vanilla";
        case KpmcFlyMode::Velocity:
            return "Velocity";
    }

    return "Unknown";
}
