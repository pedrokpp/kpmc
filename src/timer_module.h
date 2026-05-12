#ifndef KPMC_TIMER_MODULE_H
#define KPMC_TIMER_MODULE_H

#include "common.h"
#include "module.h"

class KpmcTimerModule final : public KpmcModule {
public:
    KpmcTimerModule();

    void on_tick() override;
    void on_imgui() override;
    void append_debug_info(std::string &out) const override;

protected:
    void on_enable() override;
    void on_disable() override;

private:
    void apply_timer_speed(float speed);
    jobject resolve_minecraft_instance(JNIEnv *env, JavaVM *vm, jclass minecraft_class, const char *minecraft_sig);

    float speed_;
    float last_applied_speed_;
    bool waiting_for_map_logged_;
};

#endif
