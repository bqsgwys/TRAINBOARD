#include "app.h"
#include "audio/audio.h"
#include "buttons/buttons.h"
#include "display/display.h"
#include "log/log.h"
#include "media/media.h"
#include "storage/storage.h"

void trainboardSetup()
{
    TrainBoardAppInternal::Serial.begin(115200);
    const uint32_t start = millis();
    while (!TrainBoardAppInternal::Serial && millis() - start < 2000) {
        delay(10);
    }

    TrainBoardAppInternal::Serial.println();
    TrainBoardAppInternal::Serial.println("TRAINBOARD media player");

    TrainBoardAppInternal::buttonsSetup();
    const bool sdReady = TrainBoardAppInternal::storageSetup();
    TrainBoardAppInternal::displaySetup();
    TrainBoardAppInternal::mediaSetup(sdReady);
    TrainBoardAppInternal::audioSetup(sdReady);
    TrainBoardAppInternal::buttonsStartTask();
    TrainBoardAppInternal::mediaStartTask();

    TrainBoardAppInternal::Serial.printf("[RUN] display=%ux%u fps=%u audio=%s\r\n",
                                         TrainBoardAppInternal::kMatrixWidth,
                                         TrainBoardAppInternal::kMatrixHeight,
                                         1000 / TrainBoardAppInternal::kFrameMs,
                                         TrainBoardAppInternal::kAudioEnabled ?
                                             (TrainBoardAppInternal::audioReady ? "OK" : "OFF") :
                                             "DISABLED");
    if (TrainBoardAppInternal::audioReady) {
        TrainBoardAppInternal::Serial.printf("[AUDIO] buffer=%u/%u bytes output=%s\r\n",
                                             static_cast<unsigned>(TrainBoardAppInternal::ringUsedBytes()),
                                             static_cast<unsigned>(TrainBoardAppInternal::kAudioRingBytes),
                                             TrainBoardAppInternal::audioOutputEnabled ? "ON" : "OFF");
    }
}

void trainboardLoop()
{
    vTaskDelete(nullptr);
}
