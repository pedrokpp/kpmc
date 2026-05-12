#ifndef KPMC_REACH_MODULE_H
#define KPMC_REACH_MODULE_H

#include "common.h"
#include "module.h"

class KpmcReachModule final : public KpmcModule {
public:
    KpmcReachModule();

    void on_tick() override;
    void on_imgui() override;
    void append_debug_info(std::string &out) const override;

protected:
    void on_enable() override;
    void on_disable() override;

private:
    jobject resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig);
    bool update_target(JNIEnv *env, JavaVM *vm);
    bool attack_target(JNIEnv *env, const void *profile, jobject minecraft, jobject player, jobject target);
    jmethodID find_method_by_signature(JNIEnv *env, JavaVM *vm, jclass klass, const char *signature, int ordinal);
    bool fail(const char *reason);
    void mark_status(const char *status);
    double vec3_double_field(JNIEnv *env, jobject vec, const char *name);
    double vec3_distance(JNIEnv *env, jobject a, jobject b);

    float reach_;
    bool failure_logged_;
    bool symbols_logged_;
    char last_status_[160];
    char last_minecraft_sig_[KPMC_MAX_SIG];
    char last_world_sig_[KPMC_MAX_SIG];
    char last_player_sig_[KPMC_MAX_SIG];
    char last_entity_sig_[KPMC_MAX_SIG];
    int last_entity_count_;
    int last_candidate_count_;
    float last_target_distance_;
    bool last_had_target_;
    bool last_attack_attempted_;
    bool last_attack_success_;
    DWORD last_attack_tick_;
    char last_attack_status_[160];
};

#endif
