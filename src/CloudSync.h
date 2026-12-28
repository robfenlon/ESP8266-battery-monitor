#pragma once

#include <Arduino.h>
#include "FileManager.h"

class RelayController;

class CloudSync
{
public:
    CloudSync(FileManager &fileManager, RelayController &relayController);
    void begin();
    void update();

private:
    static constexpr uint8_t kBatchSize = 24;
    static constexpr uint32_t kUploadIntervalMs = 15UL * 60UL * 1000UL;
    static constexpr uint32_t kStatusHeartbeatMs = kUploadIntervalMs;
    static constexpr uint32_t kCheckpointEveryBatches = 8;

    FileManager &fileManager_;
    RelayController &relayController_;
    uint32_t cursorTimestamp_;
    uint8_t cursorBatteryIndex_;
    uint32_t lastAttemptMs_;
    uint32_t lastStatusUploadMs_;
    uint8_t lastReportedSelectedBatteryIndex_;
    uint32_t successfulBatchesSinceCheckpoint_;
    bool cursorNeedsCheckpoint_;

    bool isConfigured() const;
    bool uploadBatch(uint32_t observedAt);
    bool saveCursor();
};
