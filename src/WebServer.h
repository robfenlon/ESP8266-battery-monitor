#ifndef BATTERY_MONITOR_WEB_SERVER_H
#define BATTERY_MONITOR_WEB_SERVER_H

#include <ESPAsyncWebServer.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#else
#include <WiFi.h>
#endif

#include "Battery.h"
#include "FileManager.h"
#include "RelayController.h"

class WebServer
{
public:
    WebServer(RelayController &relayController, Battery *batteries, FileManager &fileManager);

    // Starts connecting to WiFi, without waiting for it.
    void begin();
    void update();

private:
    AsyncWebServer server_;
    RelayController &relayController_;
    Battery *batteries_;
    FileManager &fileManager_;
    AsyncWebServerRequest *firmwareUploadRequest_ = nullptr;
    bool firmwareUploadStarted_ = false;
    bool firmwareUploadSucceeded_ = false;
    String firmwareUploadError_;

    bool networkStarted_ = false;
    uint32_t lastNtpAttemptMs_ = 0;
    bool clockSyncReported_ = false;

    static constexpr uint32_t kRestartDelayMs = 1000;
    bool restartPending_ = false;
    uint32_t restartRequestedMs_ = 0;

    void startNetworkServices();
    void requestTimeSync();
    void updateTimeSync();
    bool isUpdatingFirmware() const;
    void cancelFirmwareUpload();

    String getBatteryConfigJson() const;
    String getVoltagesJson() const;
    String getRotationOrderJson() const;
    String getApplicationJson() const;
};

#endif
