#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include "config_manager.h"
#include "spotify_client.h"
#include "weather_client.h"
#include "market_client.h"
#include "lyrics_client.h"
#include "flight_client.h"
#include "rain_client.h"
#include "haptic.h"

enum class UiCommand {
    NONE,
    PLAY_PAUSE,
    NEXT,
    PREV,
    TOGGLE_SHUFFLE,
    VOL_SET
};

enum class ActiveApp {
    CLOCK,
    SPOTIFY,
    FLIGHTS,
    RAIN
};

class UiManager {
public:
    void begin(uint16_t* artPsramBuf, uint16_t* rainDisplayBuf, HapticEngine* haptic);
    void update(const AppConfig& cfg, const SpotifyState& sp, bool artUpdated,
                const WeatherData& weather, const MarketData& market,
                const LyricsData& lyrics, const FlightData& flights,
                const RainData& rain, bool rainUpdated,
                int rssi, bool apMode, const String& ipAddr);
    UiCommand popCommand();
    int popTargetVolume() { int v = _pendingVol; _pendingVol = -1; return v; }
    ActiveApp activeApp() const { return _activeApp; }
    uint8_t radarRadiusNm() const { return _radarRadiusNm; }
    bool popRadarRefresh() { bool r = _radarRefresh; _radarRefresh = false; return r; }
    uint8_t rainZoom() const { return _rainZoom; }
    bool popRainRefresh() { bool r = _rainRefresh; _rainRefresh = false; return r; }
    void notifyUserTouch();

private:
    HapticEngine* _haptic = nullptr;
    UiCommand _pendingCmd = UiCommand::NONE;
    ActiveApp _activeApp = ActiveApp::CLOCK;

    // Header
    lv_obj_t* _timeLabel = nullptr;
    lv_obj_t* _dateLabel = nullptr;
    lv_obj_t* _goldLabel = nullptr;
    lv_obj_t* _ndqLabel = nullptr;
    lv_obj_t* _asxLabel = nullptr;
    lv_obj_t* _weatherLabel = nullptr;
    lv_obj_t* _wifiBars[4] = {nullptr};
    lv_obj_t* _ipBanner = nullptr;
    bool _showAltHeader = false;
    uint32_t _lastSlideMs = 0;

    // App Views & Dock
    lv_obj_t* _clockView = nullptr;
    lv_obj_t* _spotifyView = nullptr;
    lv_obj_t* _flightsView = nullptr;
    lv_obj_t* _rainView = nullptr;
    lv_obj_t* _tabClock = nullptr;
    lv_obj_t* _tabSpotify = nullptr;
    lv_obj_t* _tabFlights = nullptr;
    lv_obj_t* _tabRain = nullptr;
    lv_obj_t* _tabClockLbl = nullptr;
    lv_obj_t* _tabSpotifyLbl = nullptr;
    lv_obj_t* _tabFlightsLbl = nullptr;
    lv_obj_t* _tabRainLbl = nullptr;
    lv_obj_t* _dockNpLabel = nullptr;
    lv_obj_t* _idleTimerLbl = nullptr;
    bool _userPinnedApp = false;
    uint32_t _manualClockUntilMs = 0;
    uint32_t _musicStoppedAtMs = 0;
    uint32_t _lastTouchMs = 0;

    // Clock & Weather View
    lv_obj_t* _bigTimeLabel = nullptr;
    lv_obj_t* _bigAmPmLabel = nullptr;
    lv_obj_t* _bigDateLabel = nullptr;
    lv_obj_t* _sunTimesLabel = nullptr;
    lv_obj_t* _bigCityLabel = nullptr;
    lv_obj_t* _bigTempLabel = nullptr;
    lv_obj_t* _bigCondLabel = nullptr;
    lv_obj_t* _bigHiLoLabel = nullptr;
    lv_obj_t* _bigExtraLabel = nullptr;
    lv_obj_t* _wIconBox = nullptr;
    lv_obj_t* _wSun = nullptr;
    lv_obj_t* _wCloud1 = nullptr;
    lv_obj_t* _wCloud2 = nullptr;
    lv_obj_t* _wDrop1 = nullptr;
    lv_obj_t* _wDrop2 = nullptr;

    // 5-Day Forecast Modal
    lv_obj_t* _forecastModal = nullptr;
    lv_obj_t* _fDayLbl[5] = {nullptr};
    lv_obj_t* _fSun[5] = {nullptr};
    lv_obj_t* _fCloud[5] = {nullptr};
    lv_obj_t* _fDrop[5] = {nullptr};
    lv_obj_t* _fCondLbl[5] = {nullptr};
    lv_obj_t* _fRainLbl[5] = {nullptr};
    lv_obj_t* _fTempLbl[5] = {nullptr};
    lv_obj_t* _forecastSunLabel = nullptr;

    // Spotify View + Volume Modal
    lv_obj_t* _artImg = nullptr;
    lv_img_dsc_t _artDsc;
    lv_obj_t* _eqBars[4] = {nullptr};
    lv_obj_t* _deviceLabel = nullptr;
    lv_obj_t* _titleLabel = nullptr;
    lv_obj_t* _artistLabel = nullptr;
    lv_obj_t* _lyricLabel = nullptr;
    lv_obj_t* _progressBar = nullptr;
    lv_obj_t* _elapsedLabel = nullptr;
    lv_obj_t* _totalLabel = nullptr;
    lv_obj_t* _btnShuffle = nullptr;
    lv_obj_t* _lblShuffle = nullptr;
    lv_obj_t* _smartBadge = nullptr;
    lv_obj_t* _btnPlay = nullptr;
    lv_obj_t* _lblPlay = nullptr;
    lv_obj_t* _volBtn = nullptr;
    lv_obj_t* _volBtnLbl = nullptr;
    lv_obj_t* _volBackdrop = nullptr;
    lv_obj_t* _volModal = nullptr;
    lv_obj_t* _volValLbl = nullptr;
    lv_obj_t* _volMuteBtn = nullptr;
    lv_obj_t* _volMuteLbl = nullptr;
    lv_obj_t* _volHintLbl = nullptr;
    bool _supportsVolume = true;
    int _cachedVol = 50;
    int _preMuteVol = 50;
    int _pendingVol = -1;
    uint32_t _volCloseAtMs = 0;
    uint32_t _volIgnoreSyncUntilMs = 0;
    

    // Flights View
    lv_obj_t* _flScope = nullptr;
    lv_obj_t* _flCountLabel = nullptr;
    lv_obj_t* _flRadiusBtnLbl = nullptr;
    lv_obj_t* _flRadAxisLbl = nullptr;
    uint8_t _radarRadiusNm = 25;
    volatile bool _radarRefresh = false;
    lv_obj_t* _flSweepLine = nullptr;
    lv_point_t _flSweepPts[2] = {{98, 98}, {98, 6}};
    lv_obj_t* _flSweepTrail[3] = {nullptr};
    lv_point_t _flTrailPts[3][2];
    float _sweepAngle = 0.0f;
    lv_obj_t* _flIcons[10] = {nullptr};
    lv_point_t _flIconPts[10][5];
    lv_point_t _flPolyPts[10][3];
    bool _flPolyVisible[10] = {false};
    bool _flPolyIsHeli[10] = {false};
    lv_obj_t* _flNoseLines[10] = {nullptr};
    lv_point_t _flNosePts[10][2];
    lv_obj_t* _flBlipLbls[5] = {nullptr};
    int _flBlipX[10] = {0};
    int _flBlipY[10] = {0};
    lv_obj_t* _flRowBtn[10] = {nullptr};
    lv_obj_t* _flRowLeft[10] = {nullptr};
    lv_obj_t* _flRowRight[10] = {nullptr};
    lv_obj_t* _flDetailModal = nullptr;
    lv_obj_t* _flDetCallsign = nullptr;
    lv_obj_t* _flDetSub = nullptr;
    lv_obj_t* _flDetOwner = nullptr;
    lv_obj_t* _flDetStats = nullptr;
    int _flightIndex = 0;
    FlightData _cachedFlights;

    // Rain View
    lv_obj_t* _rainImg = nullptr;
    lv_img_dsc_t _rainDsc;
    lv_obj_t* _rainImgNext = nullptr;
    lv_img_dsc_t _rainNextDsc;
    uint16_t* _rainDisplayBuf = nullptr;
    lv_obj_t* _rainHomeDot = nullptr;
    lv_obj_t* _rainSpinner = nullptr;
    lv_obj_t* _rainFrameLbl = nullptr;
    lv_obj_t* _rainRangeLbl = nullptr;
    lv_obj_t* _rainStatsLbl = nullptr;
    lv_obj_t* _rainUpdatedLbl = nullptr;
    RainData _cachedRain;
    int _rainAnimIdx = 0;
    uint32_t _lastRainAnimMs = 0;
    uint8_t _rainZoom = 7;
    volatile bool _rainRefresh = false;

    // Caches
    String _lastTrackId;
    String _lastLyric;
    bool _lastPlaying = false;
    bool _lastShuffle = false;
    bool _lastSmartShuffle = false;
    uint32_t _lastEqMs = 0;
    uint32_t _cdLastRaw = 0;
    uint32_t _cdBaseMs = 0;

    // Backlight
    float _currentPwm = 90.0f;
    uint32_t _wakeBoostUntilMs = 0;

    void buildHeader(lv_obj_t* parent);
    void buildClockView(lv_obj_t* parent);
    void buildSpotifyView(lv_obj_t* parent);
    void buildFlightsView(lv_obj_t* parent);
    void buildRainView(lv_obj_t* parent);
    void buildDock(lv_obj_t* parent);
    void buildForecastModal(lv_obj_t* parent);
    void slideHeaderLabels(bool toAlt);
    void setActiveApp(ActiveApp app);
    void updateEqualiser(bool playing);
    void updateWeatherIcon(const String& cond, bool isDay);
    void updateBacklight(const AppConfig& cfg, const WeatherData& weather);
    String formatForecastDate(const String& ymd);

    static void onBtnEvent(lv_event_t* e);
    static void onHeaderTap(lv_event_t* e);
    static void onTabClock(lv_event_t* e);
    static void onTabSpotify(lv_event_t* e);
    static void onTabFlights(lv_event_t* e);
    static void onTabRain(lv_event_t* e);
    static void onRadiusToggle(lv_event_t* e);
    static void onRainRange(lv_event_t* e);
    static void onRainRefresh(lv_event_t* e);
    static void onRadarTap(lv_event_t* e);
    static void onRadarDraw(lv_event_t* e);
    static void onFlightRowTap(lv_event_t* e);
    static void onCloseFlightDetail(lv_event_t* e);
    static void onWeatherTap(lv_event_t* e);
    static void onCloseForecast(lv_event_t* e);
    static void onVolOpen(lv_event_t* e);
    static void onVolClose(lv_event_t* e);
    static void onVolStep(lv_event_t* e);
    static void onVolMute(lv_event_t* e);
};