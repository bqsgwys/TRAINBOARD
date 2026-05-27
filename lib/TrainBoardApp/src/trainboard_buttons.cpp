#include "trainboard_context.h"

namespace TrainBoardAppInternal {

ButtonKey readButtonRaw()
{
    const int value = analogRead(TrainBoard::Buttons::ANALOG_BUTTON);
    const uint32_t now = millis();
    if (now - lastButtonAdcLogAt >= 1000) {
        lastButtonAdcLogAt = now;
        Serial.printf("[BTN] adc=%d\r\n", value);
    }

    if (value < 250) {
        return ButtonKey::None;
    }
    if (value < 750) {
        return ButtonKey::Prev;
    }
    if (value < 1250) {
        return ButtonKey::Pause;
    }
    if (value < 1850) {
        return ButtonKey::Next;
    }
    if (value < 2700) {
        return ButtonKey::Mode;
    }
    return ButtonKey::None;
}

ButtonEvent updateButton(ButtonKey& keyOut)
{
    const uint32_t now = millis();
    const ButtonKey raw = readButtonRaw();

    if (raw != buttonState.lastRaw) {
        buttonState.lastRaw = raw;
        buttonState.rawChangedAt = now;
    }

    if (now - buttonState.rawChangedAt < kButtonDebounceMs) {
        return ButtonEvent::None;
    }

    if (raw != buttonState.stable) {
        const ButtonKey old = buttonState.stable;
        buttonState.stable = raw;

        if (raw != ButtonKey::None) {
            buttonState.pressedAt = now;
            buttonState.longSent = false;
        } else if (old != ButtonKey::None && !buttonState.longSent) {
            keyOut = old;
            return ButtonEvent::Short;
        }
    }

    if (buttonState.stable != ButtonKey::None &&
        !buttonState.longSent &&
        now - buttonState.pressedAt >= kLongPressMs) {
        buttonState.longSent = true;
        keyOut = buttonState.stable;
        return ButtonEvent::Long;
    }

    return ButtonEvent::None;
}

}  // namespace TrainBoardAppInternal
