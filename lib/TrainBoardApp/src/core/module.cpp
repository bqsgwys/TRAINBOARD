#include "../log/log.h"
#include "module.h"

#include <string.h>

namespace TrainBoardAppInternal {

Core core;

bool Core::Register(Module& module)
{
    if (moduleCount_ >= kMaxModules) {
        Serial.printf("[CORE] module full: %s\r\n", module.name());
        return false;
    }
    modules_[moduleCount_++] = &module;
    return true;
}

bool Core::Setup()
{
    for (size_t i = 0; i < moduleCount_; ++i) {
        if (!modules_[i]->Setup(context_)) {
            Serial.printf("[CORE] setup failed: %s\r\n", modules_[i]->name());
            return false;
        }
    }
    return true;
}

bool Core::Start()
{
    for (size_t i = 0; i < moduleCount_; ++i) {
        if (!modules_[i]->Start()) {
            Serial.printf("[CORE] start failed: %s\r\n", modules_[i]->name());
            return false;
        }
    }
    return true;
}

void Core::Stop()
{
    for (size_t i = moduleCount_; i > 0; --i) {
        modules_[i - 1]->Stop();
    }
}

bool Core::Control(const char* moduleName, const ModuleControl& control)
{
    for (size_t i = 0; i < moduleCount_; ++i) {
        if (strcmp(modules_[i]->name(), moduleName) == 0) {
            return modules_[i]->Control(control);
        }
    }
    return false;
}

bool Core::Set(const char* moduleName, ModuleParam param, int32_t value)
{
    for (size_t i = 0; i < moduleCount_; ++i) {
        if (strcmp(modules_[i]->name(), moduleName) == 0) {
            return modules_[i]->Set(param, value);
        }
    }
    return false;
}

bool Core::Get(const char* moduleName, ModuleParam param, int32_t& value) const
{
    for (size_t i = 0; i < moduleCount_; ++i) {
        if (strcmp(modules_[i]->name(), moduleName) == 0) {
            return modules_[i]->Get(param, value);
        }
    }
    return false;
}

}  // namespace TrainBoardAppInternal
