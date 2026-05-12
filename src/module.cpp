#include "module.h"

#include "log.h"

const char *kpmc_module_category_name(KpmcModuleCategory category) {
    switch (category) {
        case KpmcModuleCategory::Combat:
            return "Combat";
        case KpmcModuleCategory::Movement:
            return "Movement";
        case KpmcModuleCategory::Render:
            return "Render";
        case KpmcModuleCategory::World:
            return "World";
        case KpmcModuleCategory::Utility:
            return "Utility";
        case KpmcModuleCategory::Debug:
            return "Debug";
    }

    return "Unknown";
}

KpmcModule::KpmcModule(const char *name, KpmcModuleCategory category)
    : name_(name), category_(category), enabled_(false) {
}

const char *KpmcModule::name() const {
    return name_;
}

KpmcModuleCategory KpmcModule::category() const {
    return category_;
}

bool KpmcModule::enabled() const {
    return enabled_;
}

void KpmcModule::set_enabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }

    enabled_ = enabled;
    if (enabled_) {
        kpmc_log("module enabled: %s", name_);
        on_enable();
    } else {
        on_disable();
        kpmc_log("module disabled: %s", name_);
    }
}

void KpmcModule::on_tick() {
}

void KpmcModule::on_imgui() {
}

void KpmcModule::append_debug_info(std::string &out) const {
    out += "[";
    out += kpmc_module_category_name(category_);
    out += "/";
    out += name_;
    out += "]\n";
    out += "enabled=";
    out += enabled_ ? "true" : "false";
    out += "\n";
}

void KpmcModule::on_enable() {
}

void KpmcModule::on_disable() {
}
