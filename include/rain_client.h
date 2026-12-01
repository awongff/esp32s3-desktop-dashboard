#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#define RAIN_W 256
#define RAIN_H 196
#define RAIN_FRAMES 4

struct RainData {
    bool valid = false;
    uint16_t* frames[RAIN_FRAMES] = {nullptr, nullptr, nullptr, nullptr};
    String frameLabels[RAIN_FRAMES] = {"30 mins ago", "20 mins ago", "10 mins ago", "NOW"};
    int homeX = 128;
    int homeY = 98;
};

class RainClient {
public:
    void begin();
    bool update(float lat, float lon, uint8_t zoom, RainData& out);

private:
    uint16_t* _baseMap = nullptr;
    uint8_t* _pngBuf = nullptr;
    int _cachedTileX = -1;
    int _cachedTileY = -1;
    int _yCrop = 30;
    int _cachedZoom = -1;

    bool downloadPng(WiFiClientSecure& client, HTTPClient& http, const String& url, size_t& outLen);
    bool decodeTile(const uint8_t* pngData, size_t len, uint16_t* targetBuf, bool overlay);
};