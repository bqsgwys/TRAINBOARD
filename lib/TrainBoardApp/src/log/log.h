#pragma once

#include <Arduino.h>
#include "../core/module.h"

namespace TrainBoardAppInternal {

class DualSerialLog : public Print {
public:
    void begin(unsigned long baud);
    size_t write(uint8_t data) override;
    size_t write(const uint8_t* buffer, size_t size) override;
    void flush();
    operator bool() const;

private:
    size_t writeRaw(uint8_t data);
    void writeTimestampPrefix();
    void lock();
    void unlock();

    SemaphoreHandle_t mutex_ = nullptr;
    bool lineStart_ = true;
};

extern DualSerialLog Serial;

class LoggerModule : public Module {
public:
    const char* name() const override { return "Logger"; }
    bool Setup(ModuleContext& context) override;
    bool Start() override;
    void Stop() override;
    bool Control(const ModuleControl& control) override;
    bool Set(ModuleParam param, int32_t value) override;
    bool Get(ModuleParam param, int32_t& value) const override;

private:
    static void taskEntry(void* context);
    void run();

    TaskHandle_t taskHandle_ = nullptr;
    volatile bool running_ = false;
};

extern LoggerModule loggerModule;

}  // namespace TrainBoardAppInternal
