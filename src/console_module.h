#ifndef KPMC_CONSOLE_MODULE_H
#define KPMC_CONSOLE_MODULE_H

#include "module.h"

class KpmcConsoleModule final : public KpmcModule {
public:
    KpmcConsoleModule();

    void on_imgui() override;
    void append_debug_info(std::string &out) const override;

protected:
    void on_enable() override;
    void on_disable() override;

private:
    bool allocated_;
};

#endif
