#ifndef KPMC_FLY_MODULE_H
#define KPMC_FLY_MODULE_H

#include "common.h"
#include "module.h"

class KpmcFlyModule final : public KpmcModule {
public:
    KpmcFlyModule();

    void on_tick() override;
    void on_imgui() override;
    void append_debug_info(std::string &out) const override;

protected:
    void on_enable() override;
    void on_disable() override;

private:
    enum class KpmcFlyMode {
        Vanilla = 0,
        Velocity = 1
    };

    struct CapabilityRefs {
        jobject capabilities;
        jclass capabilities_class;
        jfieldID is_flying;
        jfieldID allow_flying;
        jfieldID fly_speed;
    };

    struct VelocityRefs {
        jfieldID motion_x;
        jfieldID motion_y;
        jfieldID motion_z;
        jfieldID rotation_yaw;
        jfieldID fall_distance;
        jfieldID on_ground;
    };

    jobject resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig);
    jobject resolve_player(JNIEnv *env, JavaVM *vm, jclass minecraft_class, jobject minecraft);
    bool resolve_capabilities(JNIEnv *env, JavaVM *vm, jobject player, CapabilityRefs *refs);
    bool resolve_velocity(JNIEnv *env, JavaVM *vm, jobject player, VelocityRefs *refs);
    jfieldID find_field_by_signature(JNIEnv *env, JavaVM *vm, jclass klass, const char *signature, int ordinal);
    jfieldID find_named_field(JNIEnv *env, jclass klass, const char *signature, const char *const *names);
    bool capability_shape(JNIEnv *env, JavaVM *vm, jobject object);
    bool apply_fly(bool active);
    bool apply_vanilla_fly(JNIEnv *env, JavaVM *vm, jobject player, bool active);
    bool apply_velocity_fly(JNIEnv *env, JavaVM *vm, jobject player, bool active);
    void mark_status(const char *status);
    const char *mode_name() const;

    KpmcFlyMode mode_;
    float speed_;
    bool original_cached_;
    bool original_is_flying_;
    bool original_allow_flying_;
    float original_fly_speed_;
    bool last_applied_;
    char last_status_[160];
    char last_minecraft_sig_[KPMC_MAX_SIG];
    char last_player_sig_[KPMC_MAX_SIG];
    char last_capabilities_sig_[KPMC_MAX_SIG];
    char last_fields_[256];
};

#endif
