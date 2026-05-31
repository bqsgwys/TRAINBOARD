#include "log.h"
#include "../audio/audio.h"
#include "../common/task_config.h"

#include <time.h>

namespace TrainBoardAppInternal {

DualSerialLog Serial;
LoggerModule loggerModule;

void DualSerialLog::begin(unsigned long baud)
{
    if (!mutex_) {
        mutex_ = xSemaphoreCreateMutex();
    }
    ::Serial.begin(baud);
#if ARDUINO_USB_CDC_ON_BOOT
    ::Serial0.begin(baud);
#endif
}

size_t DualSerialLog::write(uint8_t data)
{
    lock();
    if (lineStart_ && data != '\r' && data != '\n') {
        writeTimestampPrefix();
    }

    const size_t written = writeRaw(data);
    if (data == '\n') {
        lineStart_ = true;
    }
    unlock();
    return written;
}

size_t DualSerialLog::writeRaw(uint8_t data)
{
    const size_t usbWritten = ::Serial.write(data);
#if ARDUINO_USB_CDC_ON_BOOT
    const size_t uartWritten = ::Serial0.write(data);
    return usbWritten > uartWritten ? usbWritten : uartWritten;
#else
    return usbWritten;
#endif
}

size_t DualSerialLog::write(const uint8_t* buffer, size_t size)
{
    lock();
    size_t written = 0;
    for (size_t i = 0; i < size; ++i) {
        const uint8_t data = buffer[i];
        if (lineStart_ && data != '\r' && data != '\n') {
            writeTimestampPrefix();
        }
        written += writeRaw(data);
        if (data == '\n') {
            lineStart_ = true;
        }
    }
    unlock();
    return written;
}

void DualSerialLog::lock()
{
    if (mutex_) {
        xSemaphoreTake(mutex_, portMAX_DELAY);
    }
}

void DualSerialLog::unlock()
{
    if (mutex_) {
        xSemaphoreGive(mutex_);
    }
}

void DualSerialLog::writeTimestampPrefix()
{
    char prefix[40];
    const time_t now = time(nullptr);
    if (now > 1700000000) {
        tm timeInfo = {};
        gmtime_r(&now, &timeInfo);
        snprintf(prefix,
                 sizeof(prefix),
                 "[%04d-%02d-%02d %02d:%02d:%02dZ] ",
                 timeInfo.tm_year + 1900,
                 timeInfo.tm_mon + 1,
                 timeInfo.tm_mday,
                 timeInfo.tm_hour,
                 timeInfo.tm_min,
                 timeInfo.tm_sec);
    } else {
        snprintf(prefix, sizeof(prefix), "[%010lu ms] ", static_cast<unsigned long>(millis()));
    }

    lineStart_ = false;
    for (size_t i = 0; prefix[i] != '\0'; ++i) {
        writeRaw(static_cast<uint8_t>(prefix[i]));
    }
}

void DualSerialLog::flush()
{
    ::Serial.flush();
#if ARDUINO_USB_CDC_ON_BOOT
    ::Serial0.flush();
#endif
}

DualSerialLog::operator bool() const
{
    return static_cast<bool>(::Serial);
}

bool LoggerModule::Setup(ModuleContext&) { return true; }

bool LoggerModule::Start()
{
    running_ = true;
    const BaseType_t created = xTaskCreate(taskEntry, "log", kStackLog, this, kPriorityLog, &taskHandle_);
    if (created != pdPASS) {
        taskHandle_ = nullptr;
        Serial.println("[LOG] task create failed");
    }
    return true;
}

void LoggerModule::Stop()
{
    running_ = false;
    if (taskHandle_) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
}

bool LoggerModule::Control(const ModuleControl&) { return false; }
bool LoggerModule::Set(ModuleParam, int32_t) { return false; }
bool LoggerModule::Get(ModuleParam, int32_t&) const { return false; }

void LoggerModule::taskEntry(void* context)
{
    auto* self = static_cast<LoggerModule*>(context);
    while (self->running_) {
        self->run();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    vTaskDelete(nullptr);
}

void LoggerModule::run()
{
    audioPlayer.runStats();
}

}  // namespace TrainBoardAppInternal
