#include "WebServer.h"
#include <LittleFS.h>
#if defined(ESP8266)
#include <ESP8266mDNS.h>
#include <Updater.h>
#else
#include <ESPmDNS.h>
#include <Update.h>
#endif
#include "secrets.h"
#include <time.h>
#include "RelayController.h"
#include "FileManager.h"

namespace
{
String getUpdateErrorString()
{
#if defined(ESP8266)
    return Update.getErrorString();
#else
    return Update.errorString();
#endif
}

size_t getMaximumUpdateSize()
{
#if defined(ESP8266)
    const size_t freeSketchSpace = ESP.getFreeSketchSpace();
    return freeSketchSpace > 0x1000 ? (freeSketchSpace - 0x1000) & 0xFFFFF000 : 0;
#else
    return UPDATE_SIZE_UNKNOWN;
#endif
}
}

WebServer::WebServer(RelayController &relayController, Battery *batteries, FileManager &fileManager)
    : server_(80),
      relayController_(relayController),
      batteries_(batteries),
      fileManager_(fileManager)
{
}

String WebServer::getVoltagesJson() const
{
    String json = "[";

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (i > 0)
        {
            json += ",";
        }

        json += batteries_[i].hasValidReading() ? String(batteries_[i].voltage(), 3) : "null";
    }

    json += "]";
    return json;
}

String WebServer::getBatteryConfigJson() const
{
    String json = "[";

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (i > 0)
        {
            json += ",";
        }

        String name = batteries_[i].name();
        name.replace("\\", "\\\\");
        name.replace("\"", "\\\"");
        json += "\"" + name + "\"";
    }

    json += "]";
    return json;
}

String WebServer::getApplicationJson() const
{
    String json = "{";
    json += "\"voltages\":" + getVoltagesJson() + ",";
    json += "\"batteryConfig\":" + getBatteryConfigJson() + ",";
    json += "\"chargingBatteryIndex\":" + String(relayController_.chargingBatteryIndex()) + ",";
    json += "\"lastSwitchTimestamp\":" + String(relayController_.lastSwitchTimestamp()) + ",";
    json += "\"chargerEnabled\":" + String(relayController_.chargerEnabled() ? "true" : "false") + ",";
    json += "\"chargerCooldownRemainingMs\":" + String(relayController_.chargerCooldownRemainingMs()) + ",";
    json += "\"relayReady\":" + String(relayController_.isReady() ? "true" : "false");
    json += "}";
    return json;
}

void WebServer::begin()
{
    if (!LittleFS.begin())
    {
        Serial.println("An Error has occurred while mounting LittleFS");
        return;
    }

    const IPAddress localIp(WIFI_LOCAL_IP);
    const IPAddress gateway(WIFI_GATEWAY);
    const IPAddress subnet(WIFI_SUBNET);

    if (!WiFi.config(localIp, gateway, subnet))
    {
        Serial.println("STA Failed to configure");
    }

#if defined(ESP8266)
    WiFi.hostname(WIFI_HOSTNAME);
#else
    WiFi.setHostname(WIFI_HOSTNAME);
#endif

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED)
    {
        delay(1000);
        Serial.println("Connecting to WiFi..");
    }

    if (!MDNS.begin(WIFI_HOSTNAME))
    {
        Serial.println("Error setting up mDNS responder!");
    }
    else
    {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("mDNS ready: http://%s.local\n", WIFI_HOSTNAME);
    }

    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    Serial.println(WiFi.localIP());

    server_.on("/data", HTTP_GET, [this](AsyncWebServerRequest *request)
               { request->send(200, "application/json", getApplicationJson()); });

    server_.on("/batteryName", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
                   const AsyncWebParameter *indexParam = request->getParam("index");
                   const AsyncWebParameter *nameParam = request->getParam("name");
                   if (indexParam == nullptr || nameParam == nullptr)
                   {
                       request->send(400, "text/plain", "Battery index and name are required.");
                       return;
                   }
                   const int batteryIndex = indexParam->value().toInt();
                   String name = nameParam->value();
                   name.trim();
                   name.replace("\"", "'");
                   name.replace("\\", "/");
                   name.replace("\n", " ");
                   name.replace("\r", " ");
                   if (batteryIndex < 1 || batteryIndex > kBatteryCount || name.isEmpty() || name.length() > 32)
                   {
                       request->send(400, "text/plain", "Battery index or name is invalid.");
                       return;
                   }
                   if (!fileManager_.saveBatteryNickname(batteryIndex - 1, name))
                   {
                       request->send(500, "text/plain", "Could not save battery name.");
                       return;
                   }
                   batteries_[batteryIndex - 1].setName(name);
                   request->send(200, "text/plain", "Battery name saved."); });

    server_.on("/chargeBattery", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
                   const AsyncWebParameter *param = request->getParam("index");
                   if (param == nullptr)
                   {
                       request->send(400, "text/plain", "Missing battery index.");
                       return;
                   }
                   const int batteryIndex = param->value().toInt();
                   if (batteryIndex < 1 || batteryIndex > kBatteryCount || !relayController_.selectChargingBatteryIndex(batteryIndex))
                   {
                       request->send(400, "text/plain", "Invalid battery index or relay selection failed.");
                       return;
                   }
                   request->send(200, "text/plain", "Selected charging battery: " + String(batteryIndex)); });

    server_.on("/charger", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
                   const AsyncWebParameter *stateParam = request->getParam("state");
                   const String state = stateParam == nullptr ? String() : stateParam->value();
                   if (state != "on" && state != "off")
                   {
                       request->send(400, "text/plain", "State must be on or off.");
                       return;
                   }
                   const bool enabled = state == "on";
                   if (enabled && relayController_.isChargerCoolingDown())
                   {
                       const uint32_t remainingSeconds = (relayController_.chargerCooldownRemainingMs() + 999UL) / 1000UL;
                       request->send(409, "text/plain", "Charger is cooling down (" + String(remainingSeconds) + " s remaining).");
                       return;
                   }
                   if (!relayController_.setChargerEnabled(enabled))
                   {
                       request->send(409, "text/plain", "Select a battery and confirm MCP23017 availability before enabling the charger.");
                       return;
                   }
                   request->send(200, "text/plain", enabled ? "Charger supply enabled." : "Charger supply disabled."); });

    server_.on("/chargeBattery", HTTP_GET, [this](AsyncWebServerRequest *request)
               { request->send(200, "text/plain", String(relayController_.chargingBatteryIndex())); });

    server_.on("/batteryVoltages", HTTP_GET, [this](AsyncWebServerRequest *request)
               { request->send(200, "application/json", getVoltagesJson()); });

    server_.on("/batteryVoltage", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
                   const AsyncWebParameter *param = request->getParam("index");
                   if (param == nullptr)
                   {
                       request->send(400, "text/plain", "Missing battery index.");
                       return;
                   }
                   const int batteryIndex = param->value().toInt();
                   if (batteryIndex < 1 || batteryIndex > kBatteryCount)
                   {
                       request->send(404, "text/plain", "Battery index out of range.");
                       return;
                   }
                   const Battery &battery = batteries_[batteryIndex - 1];
                   request->send(200, "text/plain", battery.hasValidReading() ? String(battery.voltage(), 3) : "null"); });

    server_.on("/formatSD", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
                   if (!fileManager_.formatCard())
                   {
                       request->send(500, "text/plain", "SD card format failed.");
                       return;
                   }
                   request->send(200, "text/plain", "SD card formatted and remounted successfully."); });

    server_.on("/update", HTTP_POST,
               [this](AsyncWebServerRequest *request)
               {
                   if (firmwareUploadRequest_ != request)
                   {
                       request->send(400, "text/plain", "No firmware image was received.");
                       return;
                   }

                   if (!firmwareUploadSucceeded_)
                   {
                       const int status = firmwareUploadError_ == "Invalid firmware filename" ? 400 : 500;
                       request->send(status, "text/plain", firmwareUploadError_.isEmpty() ? "Firmware update failed." : firmwareUploadError_);
                       firmwareUploadRequest_ = nullptr;
                       firmwareUploadStarted_ = false;
                       firmwareUploadError_ = "";
                       return;
                   }

                   request->send(200, "text/plain", "Firmware uploaded successfully. Device is restarting.");
                   delay(500);
                   ESP.restart();
               },
               [this](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len, bool final)
               {
                   if (firmwareUploadRequest_ != nullptr && firmwareUploadRequest_ != request)
                   {
                       return;
                   }

                   if (index == 0)
                   {
                       firmwareUploadRequest_ = request;
                       firmwareUploadStarted_ = false;
                       firmwareUploadSucceeded_ = false;
                       firmwareUploadError_ = "";

                       String normalizedFilename = filename;
                       normalizedFilename.toLowerCase();
                       if (!normalizedFilename.endsWith(".bin"))
                       {
                           firmwareUploadError_ = "Invalid firmware filename";
                           return;
                       }

#if defined(ESP8266)
                       Update.runAsync(true);
#endif
                       const size_t maximumUpdateSize = getMaximumUpdateSize();
                       if (maximumUpdateSize == 0 || !Update.begin(maximumUpdateSize))
                       {
                           firmwareUploadError_ = String("Unable to start firmware update: ") + getUpdateErrorString();
                           return;
                       }

                       firmwareUploadStarted_ = true;
                   }

                   if (firmwareUploadError_.length() > 0 || !firmwareUploadStarted_)
                   {
                       return;
                   }

                   if (len > 0 && Update.write(data, len) != len)
                   {
                       firmwareUploadError_ = String("Firmware write failed: ") + getUpdateErrorString();
                       firmwareUploadStarted_ = false;
                       return;
                   }

                   if (final)
                   {
                       firmwareUploadSucceeded_ = Update.end(true);
                       firmwareUploadStarted_ = false;
                       if (!firmwareUploadSucceeded_)
                       {
                           firmwareUploadError_ = String("Firmware validation failed: ") + getUpdateErrorString();
                       }
                   }
               });

    // React app, built from web/ into LittleFS as .gz files. Asset names contain a
    // content hash, so browsers can cache them forever. index.html must not be cached:
    // its ETag can be just the file size, which may not change between builds.
    // Registered last so that the API routes above take priority.
    server_.serveStatic("/assets/", LittleFS, "/assets/").setCacheControl("public, max-age=31536000, immutable");
    server_.serveStatic("/", LittleFS, "/").setDefaultFile("index.html").setCacheControl("no-store");

    server_.begin();
}

void WebServer::update()
{
#if defined(ESP8266)
    MDNS.update();
#endif
}
