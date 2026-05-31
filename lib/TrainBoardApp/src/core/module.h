#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

struct ModuleContext {
    bool sdReady = false;
};

enum class ModuleCommand {
    None,
    Next,
    Previous,
    TogglePause,
    ToggleMode,
    ToggleOutput,
    ToggleSlideshow,
    Beep,
    SyncTime,
};

struct ModuleControl {
    ModuleCommand command = ModuleCommand::None;
    uint32_t value = 0;
};

enum class ModuleParam {
    Volume,
    Brightness,
    Paused,
    Mode,
    Slideshow,
    OutputEnabled,
};

class Module {
public:
    virtual ~Module() = default;
    virtual const char* name() const = 0;
    virtual bool Setup(ModuleContext& context) = 0;
    virtual bool Start() = 0;
    virtual void Stop() = 0;
    virtual bool Control(const ModuleControl& control) = 0;
    virtual bool Set(ModuleParam param, int32_t value) = 0;
    virtual bool Get(ModuleParam param, int32_t& value) const = 0;
};

class Core {
public:
    bool Register(Module& module);
    bool Setup();
    bool Start();
    void Stop();
    bool Control(const char* moduleName, const ModuleControl& control);
    bool Set(const char* moduleName, ModuleParam param, int32_t value);
    bool Get(const char* moduleName, ModuleParam param, int32_t& value) const;
    ModuleContext& context() { return context_; }

private:
    static constexpr size_t kMaxModules = 8;
    Module* modules_[kMaxModules] = {};
    size_t moduleCount_ = 0;
    ModuleContext context_;
};

extern Core core;

}  // namespace TrainBoardAppInternal
