#pragma once
#include <Arduino.h>
#include <WebServer.h>
#include "config_manager.h"
#include "spotify_client.h"

class WebPortal {
public:
    void begin(AppConfig* cfg, ConfigManager* cfgMgr, SpotifyClient* spotify,
               volatile bool* configDirtyFlag);
    void handleClient();

private:
    WebServer _server{80};
    AppConfig* _cfg = nullptr;
    ConfigManager* _cfgMgr = nullptr;
    SpotifyClient* _spotify = nullptr;
    volatile bool* _dirty = nullptr;

    void handleRoot();
    void handleSave();
    void handleExchange();
};