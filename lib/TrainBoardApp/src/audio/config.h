#pragma once

#include <Arduino.h>
#include <driver/i2s.h>

#ifndef TRAINBOARD_AUDIO_ENABLED
#define TRAINBOARD_AUDIO_ENABLED 1
#endif

namespace TrainBoardAppInternal {

constexpr char kWavPath[] = "/example.wav";
constexpr char kMp3Path[] = "/example.mp3";
constexpr char kMusicDir[] = "/music";
constexpr bool kAudioEnabled = TRAINBOARD_AUDIO_ENABLED != 0;
constexpr bool kUseMp3Audio = true;
constexpr i2s_port_t kAudioPort = I2S_NUM_1;
constexpr size_t kAudioReadBytes = 2048;
constexpr size_t kSdReadBytes = 64 * 1024;
constexpr size_t kMp3InputBytes = 32 * 1024;
constexpr size_t kAudioRingBytes = 1024 * 1024;
constexpr uint32_t kBeepMs = 160;

}  // namespace TrainBoardAppInternal
