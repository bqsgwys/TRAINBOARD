#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

class DualSerialLog : public Print {
public:
    void begin(unsigned long baud);
    size_t write(uint8_t data) override;
    size_t write(const uint8_t* buffer, size_t size) override;
    void flush();
    operator bool() const;
};

extern DualSerialLog Serial;

}  // namespace TrainBoardAppInternal
