#pragma once
#include <Arduino.h>

struct AppConfig {
    String wifiSsid;
    String wifiPass;

    String spotifyClientId;
    String spotifyClientSecret;
    String spotifyRefreshToken;

    String weatherCity;
    String timezonePosix; // "AUTO" uses Open-Meteo offset, or e.g. "AEST-10AEDT,M10.1.0,M4.1.0/3"
    bool use24hClock = false;

    bool nightModeEnabled = true;
    uint8_t dayBrightness = 90;   // 10..100 %
    uint8_t nightBrightness = 15; // 5..100 %
    

    bool isWifiConfigured() const { return wifiSsid.length() > 0; }
    bool isSpotifyConfigured() const {
        return spotifyClientId.length() > 0 &&
               spotifyClientSecret.length() > 0 &&
               spotifyRefreshToken.length() > 0;
    }
};

class ConfigManager {
public:
    void load(AppConfig& cfg);
    void save(const AppConfig& cfg);
    void clear();
};