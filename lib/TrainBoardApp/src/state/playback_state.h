#pragma once

#include <Arduino.h>

namespace TrainBoardAppInternal {

enum class StoredPlayMode : uint8_t {
    Video = 0,
    Image = 1,
    MusicAlarm = 2,
};

struct PlaybackRecord {
    bool valid = false;
    StoredPlayMode mode = StoredPlayMode::Video;
    uint32_t videoIndex = 0;
    uint32_t videoFrame = 0;
    uint32_t imageIndex = 0;
    uint32_t audioByteOffset = 0;
    bool slideshowEnabled = false;
};

class PlaybackState {
public:
    static bool begin();
    static PlaybackRecord load();
    static bool save(const PlaybackRecord& record);
    static void requestSave(const PlaybackRecord& record, bool immediate);
};

}  // namespace TrainBoardAppInternal
