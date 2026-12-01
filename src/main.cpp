#include <Arduino.h>
#include <WiFi.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "pins.h"
#include "config_manager.h"
#include "touch_gt911.h"
#include "haptic.h"
#include "spotify_client.h"
#include "weather_client.h"
#include "market_client.h"
#include "lyrics_client.h"
#include "web_portal.h"
#include "ui_manager.h"
#include "flight_client.h"
#include "rain_client.h"


Arduino_DataBus* bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCK, LCD_D0, LCD_D1, LCD_D2, LCD_D3);
Arduino_GFX* gfx = new Arduino_NV3041A(bus, GFX_NOT_DEFINED, 0, true);

static lv_disp_draw_buf_t disp_buf;
static lv_color_t* lvBuf1 = nullptr;
static lv_disp_drv_t disp_drv;
static lv_indev_drv_t indev_drv;

TouchGT911 touch;
HapticEngine haptic;
ConfigManager cfgMgr;
AppConfig cfg;
SpotifyClient spotify;
WeatherClient weatherClient;
MarketClient marketClient;
LyricsClient lyricsClient;
WebPortal webPortal;
UiManager ui;

SemaphoreHandle_t stateMutex;
SpotifyState sharedSpotify;
WeatherData sharedWeather;
MarketData sharedMarket;
LyricsData sharedLyrics;
FlightClient flightClient;
FlightData sharedFlights;
volatile bool sharedArtUpdated = false;
volatile bool configDirty = false;
volatile bool apMode = false;
String sharedIp = "0.0.0.0";
uint16_t* artPsramBuf = nullptr;
volatile UiCommand netCmd = UiCommand::NONE;
volatile int netTargetVol = -1;

RainClient rainClient;
RainData sharedRain;
uint16_t* rainDisplayBuf = nullptr;
volatile bool sharedRainUpdated = false;

static void my_disp_flush(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t*)&color_p->full, w, h);
    lv_disp_flush_ready(drv);
}

static void my_touch_read(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    uint16_t x, y;
    if (touch.read(x, y)) {
        data->state = LV_INDEV_STATE_PR;
        data->point.x = x;
        data->point.y = y;
        ui.notifyUserTouch();
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}

void netTask(void* param) {
    if (cfg.isWifiConfigured()) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }

    if (WiFi.status() != WL_CONNECTED) {
        apMode = true;
        WiFi.mode(WIFI_AP);
        WiFi.softAP("SpotifyDesk-Setup", "spotifydesk123");
        sharedIp = WiFi.softAPIP().toString();
        Serial.printf("[NET] AP Mode! IP=%s\n", sharedIp.c_str());
    } else {
        apMode = false;
        sharedIp = WiFi.localIP().toString();
        Serial.printf("[NET] WiFi Connected! IP=%s\n", sharedIp.c_str());
        configTime(10 * 3600, 0, "pool.ntp.org", "time.nist.gov");
    }

    webPortal.begin(&cfg, &cfgMgr, &spotify, &configDirty);

    uint32_t lastSpotifyPoll = 0;
    uint32_t lastWeatherPoll = 0;
    uint32_t lastMarketPoll = 0;
    uint32_t lastFlightPoll = 0;
    uint32_t lastRainPoll = 0;
    uint32_t volDebounceAt = 0;
    FlightData localFlights;
    String lastLyricTrackId;
    SpotifyState localSp;
    WeatherData localWeather;
    MarketData localMarket;
    int pendingVol = -1;

    for (;;) {
        webPortal.handleClient();

        if (!apMode && WiFi.status() == WL_CONNECTED) {
UiCommand cmd = netCmd;
            if (cmd != UiCommand::NONE) {
                netCmd = UiCommand::NONE;
                bool ok = false;
                if (cmd == UiCommand::VOL_SET) {
                    if (netTargetVol >= 0) {
                        pendingVol = netTargetVol;
                        netTargetVol = -1;
                        volDebounceAt = millis() + 300; // Wait 300ms for more taps
                    }
                } else {
                    if (cmd == UiCommand::PLAY_PAUSE) ok = spotify.togglePlayPause(localSp.isPlaying);
                    else if (cmd == UiCommand::NEXT) ok = spotify.nextTrack();
                    else if (cmd == UiCommand::PREV) ok = spotify.prevTrack();
                    else if (cmd == UiCommand::TOGGLE_SHUFFLE) ok = spotify.setShuffle(!localSp.shuffleState);

                    if (ok) {
                        vTaskDelay(pdMS_TO_TICKS(200));
                        lastSpotifyPoll = 0;
                    }
                }
            }

            // Send final debounced volume once user stops tapping for 300ms
            if (pendingVol >= 0 && millis() >= volDebounceAt) {
                int target = pendingVol;
                pendingVol = -1;
                bool vOk = spotify.setVolume(target);
                xSemaphoreTake(stateMutex, portMAX_DELAY);
                if (vOk) sharedSpotify.volumePct = target;
                else     sharedSpotify.supportsVolume = false;
                xSemaphoreGive(stateMutex);
            }
            
            uint32_t weatherInterval = localWeather.valid ? 900000UL : 10000UL;
            if (lastWeatherPoll == 0 || configDirty || (millis() - lastWeatherPoll > weatherInterval)) {
                bool wOk = weatherClient.update(cfg.weatherCity, cfg.timezonePosix, localWeather);
                Serial.printf("[NET] Weather (%s): %s\n", cfg.weatherCity.c_str(), wOk ? "OK" : "FAIL");
                if (wOk) {
                    xSemaphoreTake(stateMutex, portMAX_DELAY);
                    sharedWeather = localWeather;
                    xSemaphoreGive(stateMutex);
                }
                lastWeatherPoll = millis();
                configDirty = false;
            }

            uint32_t marketInterval = localMarket.valid ? 300000UL : 30000UL;
            if (lastMarketPoll == 0 || (millis() - lastMarketPoll > marketInterval)) {
                bool mOk = marketClient.update(localMarket);
                Serial.printf("[NET] Market: %s\n", mOk ? "OK" : "FAIL");
                if (mOk) {
                    xSemaphoreTake(stateMutex, portMAX_DELAY);
                    sharedMarket = localMarket;
                    xSemaphoreGive(stateMutex);
                }
                lastMarketPoll = millis();
            }

            if (ui.activeApp() == ActiveApp::FLIGHTS) {
                if (lastFlightPoll == 0 || ui.popRadarRefresh() || (millis() - lastFlightPoll > 1200UL)) {
                    if (flightClient.update(weatherClient.lat(), weatherClient.lon(), ui.radarRadiusNm(), localFlights)) {
                        xSemaphoreTake(stateMutex, portMAX_DELAY);
                        sharedFlights = localFlights;
                        xSemaphoreGive(stateMutex);
                    }
                    lastFlightPoll = millis();
                }
            }


            uint32_t spInterval = (ui.activeApp() == ActiveApp::SPOTIFY || localSp.isPlaying) ? 5000UL : 10000UL;
            if (cfg.isSpotifyConfigured() && (lastSpotifyPoll == 0 || millis() - lastSpotifyPoll > spInterval)) {
                bool artChanged = false;
                bool sOk = spotify.fetchPlayback(cfg.spotifyClientId, cfg.spotifyClientSecret,
                                                cfg.spotifyRefreshToken, localSp, artChanged);
                Serial.printf("[NET] Spotify: %s (hasTrack=%d, playing=%d)\n", sOk ? "OK" : "FAIL", localSp.hasTrack, localSp.isPlaying);
                if (sOk) {
                    xSemaphoreTake(stateMutex, portMAX_DELAY);
                    sharedSpotify = localSp;
                    if (artChanged) sharedArtUpdated = true;
                    xSemaphoreGive(stateMutex);

                    if (localSp.hasTrack && localSp.trackId != lastLyricTrackId) {
                        lastLyricTrackId = localSp.trackId;
                        LyricsData newLyrics;
                        lyricsClient.fetch(localSp.trackId, localSp.artist, localSp.title, newLyrics);
                        xSemaphoreTake(stateMutex, portMAX_DELAY);
                        sharedLyrics = newLyrics;
                        xSemaphoreGive(stateMutex);
                    }
                } else {
                    xSemaphoreTake(stateMutex, portMAX_DELAY);
                    sharedSpotify.rateLimitSec = spotify.rateLimitRemainingSec();
                    xSemaphoreGive(stateMutex);
                }
                lastSpotifyPoll = millis();
            }

        if (ui.activeApp() == ActiveApp::RAIN) {
                if (lastRainPoll == 0 || ui.popRainRefresh() || (millis() - lastRainPoll > 300000UL)) {
                    if (rainClient.update(weatherClient.lat(), weatherClient.lon(), ui.rainZoom(), sharedRain)) {
                        sharedRainUpdated = true;
                    }
                    lastRainPoll = millis();
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void setup() {
    Serial.begin(115200);
    stateMutex = xSemaphoreCreateMutex();

    cfgMgr.load(cfg);
    haptic.begin(HAPTIC_PIN);
    haptic.trigger(HapticPattern::SOFT);

    if (!gfx->begin()) {
        Serial.println("Display init failed!");
    }
    gfx->fillScreen(BLACK);

    touch.begin(TOUCH_SDA, TOUCH_SCL, TOUCH_RST, TOUCH_INT, TOUCH_ADDR);

    artPsramBuf = (uint16_t*)ps_malloc(ART_SIZE * ART_SIZE * sizeof(uint16_t));
    memset(artPsramBuf, 0, ART_SIZE * ART_SIZE * sizeof(uint16_t));
    spotify.begin(artPsramBuf);

    lv_init();
    lvBuf1 = (lv_color_t*)heap_caps_malloc(LCD_WIDTH * 34 * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    lv_disp_draw_buf_init(&disp_buf, lvBuf1, nullptr, LCD_WIDTH * 34);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_WIDTH;
    disp_drv.ver_res = LCD_HEIGHT;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &disp_buf;
    lv_disp_drv_register(&disp_drv);

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = my_touch_read;
    lv_indev_drv_register(&indev_drv);
    
    rainClient.begin();
    rainDisplayBuf = (uint16_t*)ps_malloc(RAIN_W * RAIN_H * sizeof(uint16_t));
    if (rainDisplayBuf) memset(rainDisplayBuf, 0, RAIN_W * RAIN_H * sizeof(uint16_t));
    for (int i = 0; i < RAIN_FRAMES; i++) {
        sharedRain.frames[i] = (uint16_t*)ps_malloc(RAIN_W * RAIN_H * sizeof(uint16_t));
        if (sharedRain.frames[i]) memset(sharedRain.frames[i], 0, RAIN_W * RAIN_H * sizeof(uint16_t));
    }

    ui.begin(artPsramBuf, rainDisplayBuf, &haptic);

    xTaskCreatePinnedToCore(netTask, "netTask", 24576, nullptr, 1, nullptr, 0);

}

void loop() {
    lv_timer_handler();

    UiCommand cmd = ui.popCommand();
    if (cmd != UiCommand::NONE) {
        if (cmd == UiCommand::VOL_SET) netTargetVol = ui.popTargetVolume();
        netCmd = cmd;
    }

    static uint32_t lastUiSync = 0;
    if (millis() - lastUiSync >= 100) {
        lastUiSync = millis();
        SpotifyState spCopy;
        WeatherData wCopy;
        MarketData mCopy;
        LyricsData lCopy;
        FlightData fCopy;
        bool artNew = false;
        bool rainNew = false;

        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            spCopy  = sharedSpotify;
            wCopy   = sharedWeather;
            mCopy   = sharedMarket;
            lCopy   = sharedLyrics;
            fCopy   = sharedFlights;
            artNew  = sharedArtUpdated;
            sharedArtUpdated = false;
            rainNew = sharedRainUpdated;
            sharedRainUpdated = false;
            xSemaphoreGive(stateMutex);
        }

        ui.update(cfg, spCopy, artNew, wCopy, mCopy, lCopy, fCopy,
                  sharedRain, rainNew, WiFi.RSSI(), apMode, sharedIp);
    }

    delay(5);
}