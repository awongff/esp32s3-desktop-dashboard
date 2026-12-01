#include "config_manager.h"
#include <Preferences.h>

static const char* NVS_NS = "spotidesk";

void ConfigManager::load(AppConfig& cfg) {
    Preferences prefs;
    prefs.begin(NVS_NS, true);
    cfg.wifiSsid            = prefs.getString("w_ssid", "");
    cfg.wifiPass            = prefs.getString("w_pass", "");
    cfg.spotifyClientId     = prefs.getString("sp_id", "");
    cfg.spotifyClientSecret = prefs.getString("sp_sec", "");
    cfg.spotifyRefreshToken = prefs.getString("sp_ref", "");
    cfg.weatherCity         = prefs.getString("city", "Brisbane");
    cfg.timezonePosix       = prefs.getString("tz", "AUTO");
    cfg.use24hClock         = prefs.getBool("t24h", false);
    cfg.nightModeEnabled    = prefs.getBool("n_en", true);
    cfg.dayBrightness       = prefs.getUChar("b_day", 90);
    cfg.nightBrightness     = prefs.getUChar("b_ngt", 15);
    prefs.end();
}

void ConfigManager::save(const AppConfig& cfg) {
    Preferences prefs;
    prefs.begin(NVS_NS, false);
    prefs.putString("w_ssid", cfg.wifiSsid);
    prefs.putString("w_pass", cfg.wifiPass);
    prefs.putString("sp_id",  cfg.spotifyClientId);
    prefs.putString("sp_sec", cfg.spotifyClientSecret);
    prefs.putString("sp_ref", cfg.spotifyRefreshToken);
    prefs.putString("city",   cfg.weatherCity);
    prefs.putString("tz",     cfg.timezonePosix);
    prefs.putBool("t24h",     cfg.use24hClock);
    prefs.putBool("n_en",     cfg.nightModeEnabled);
    prefs.putUChar("b_day",   cfg.dayBrightness);
    prefs.putUChar("b_ngt",   cfg.nightBrightness);
    prefs.end();
}

void ConfigManager::clear() {
    Preferences prefs;
    prefs.begin(NVS_NS, false);
    prefs.clear();
    prefs.end();
}