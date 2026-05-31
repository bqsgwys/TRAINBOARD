#include "log.h"

namespace TrainBoardAppInternal {

DualSerialLog Serial;

void DualSerialLog::begin(unsigned long baud)
{
    ::Serial.begin(baud);
#if ARDUINO_USB_CDC_ON_BOOT
    ::Serial0.begin(baud);
#endif
}

size_t DualSerialLog::write(uint8_t data)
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
    const size_t usbWritten = ::Serial.write(buffer, size);
#if ARDUINO_USB_CDC_ON_BOOT
    const size_t uartWritten = ::Serial0.write(buffer, size);
    return usbWritten > uartWritten ? usbWritten : uartWritten;
#else
    return usbWritten;
#endif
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

}  // namespace TrainBoardAppInternal
