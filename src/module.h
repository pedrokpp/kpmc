#ifndef KPMC_MODULE_H
#define KPMC_MODULE_H

#include <string>

enum class KpmcModuleCategory {
    Combat,
    Movement,
    Render,
    World,
    Utility,
    Debug
};

const char *kpmc_module_category_name(KpmcModuleCategory category);

class KpmcModule {
public:
    KpmcModule(const char *name, KpmcModuleCategory category);
    virtual ~KpmcModule() = default;

    const char *name() const;
    KpmcModuleCategory category() const;
    bool enabled() const;
    void set_enabled(bool enabled);

    virtual void on_tick();
    virtual void on_imgui();
    virtual void append_debug_info(std::string &out) const;

protected:
    virtual void on_enable();
    virtual void on_disable();

private:
    const char *name_;
    KpmcModuleCategory category_;
    bool enabled_;
};

#endif
