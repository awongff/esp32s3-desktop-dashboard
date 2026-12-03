#include "ui_manager.h"
#include "pins.h"
#include <time.h>


// Warm Midnight Ink Palette (non-sterile, tactile desk instrument)
#define COL_BG          lv_color_hex(0x0E1017)
#define COL_SURFACE     lv_color_hex(0x171B26)
#define COL_CARD_SOFT   lv_color_hex(0x1C2130)
#define COL_MODAL       lv_color_hex(0x090B10)
#define COL_DIVIDER     lv_color_hex(0x2A3042)
#define COL_BAR_TRACK   lv_color_hex(0x464B5C)
#define COL_SPOTIFY     lv_color_hex(0x1DB954)
#define COL_MINT        lv_color_hex(0x1ED760)
#define COL_AMBER       lv_color_hex(0xFFB347)
#define COL_RED         lv_color_hex(0xFF5555)
#define COL_SKY         lv_color_hex(0x64D2FF)
#define COL_RADAR       lv_color_hex(0x38BDF8)
#define COL_TEXT_PRI    lv_color_hex(0xF8F7F4)
#define COL_TEXT_SEC    lv_color_hex(0xA3AAB8)
#define COL_TEXT_DIM    lv_color_hex(0x636B7A)

// timer to revert back to home screen
#define IDLE_RETURN_MS 600000UL

static String fmtMs(uint32_t ms) {
    uint32_t s = ms / 1000;
    char buf[16];
    snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    return String(buf);
}

// for rendering accented characters
static String cleanText(String s) {
    const char* from[] = {
        "\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x93", "\xE2\x80\x94",
        "\xC3\xA0", "\xC3\xA1", "\xC3\xA2", "\xC3\xA3", "\xC3\xA4", "\xC3\xA5",
        "\xC3\xA8", "\xC3\xA9", "\xC3\xAA", "\xC3\xAB",
        "\xC3\xAC", "\xC3\xAD", "\xC3\xAE", "\xC3\xAF",
        "\xC3\xB1", "\xC3\xB2", "\xC3\xB3", "\xC3\xB4", "\xC3\xB5", "\xC3\xB6",
        "\xC3\xB9", "\xC3\xBA", "\xC3\xBB", "\xC3\xBC", "\xC3\xA7",
        "\xC3\x80", "\xC3\x81", "\xC3\x89", "\xC3\x91", "\xC3\x93", "\xC3\x9A", "\xC3\x9C"
    };
    const char* to[] = {
        "'", "'", "\"", "\"", "-", "-",
        "a", "a", "a", "a", "a", "a",
        "e", "e", "e", "e",
        "i", "i", "i", "i",
        "n", "o", "o", "o", "o", "o",
        "u", "u", "u", "u", "c",
        "A", "A", "E", "N", "O", "U", "U"
    };
    for (size_t i = 0; i < sizeof(from) / sizeof(from[0]); i++) {
        s.replace(from[i], to[i]);
    }
    return s;
}

String UiManager::formatForecastDate(const String& ymd) {
    if (ymd.length() < 10) return ymd;
    struct tm t = {0};
    t.tm_year = ymd.substring(0, 4).toInt() - 1900;
    t.tm_mon  = ymd.substring(5, 7).toInt() - 1;
    t.tm_mday = ymd.substring(8, 10).toInt();
    t.tm_hour = 12;
    mktime(&t);
    char buf[20];
    strftime(buf, sizeof(buf), "%a, %d %b", &t);
    return String(buf);
}

void UiManager::begin(uint16_t* artPsramBuf, uint16_t* rainDisplayBuf, HapticEngine* haptic) {
    _haptic = haptic;
    _rainDisplayBuf = rainDisplayBuf;

    ledcSetup(0, 5000, 8);
    ledcAttachPin(LCD_BL, 0);
    ledcWrite(0, 230);

    _artDsc.header.always_zero = 0;
    _artDsc.header.w = ART_SIZE;
    _artDsc.header.h = ART_SIZE;
    _artDsc.data_size = ART_SIZE * ART_SIZE * 2;
    _artDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    _artDsc.data = (const uint8_t*)artPsramBuf;

    _rainDsc.header.always_zero = 0;
    _rainDsc.header.w = RAIN_W;
    _rainDsc.header.h = RAIN_H;
    _rainDsc.data_size = RAIN_W * RAIN_H * 2;
    _rainDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    _rainDsc.data = (const uint8_t*)rainDisplayBuf;
    _rainNextDsc = _rainDsc;

    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    buildHeader(scr);
    buildClockView(scr);
    buildSpotifyView(scr);
    buildFlightsView(scr);
    buildRainView(scr);
    buildDock(scr);
    buildForecastModal(scr);

    _idleTimerLbl = lv_label_create(scr);
    lv_label_set_text(_idleTimerLbl, "");
    lv_obj_set_style_text_font(_idleTimerLbl, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(_idleTimerLbl, COL_TEXT_DIM, 0);
    lv_obj_align(_idleTimerLbl, LV_ALIGN_BOTTOM_RIGHT, -8, -36);
    lv_obj_add_flag(_idleTimerLbl, LV_OBJ_FLAG_HIDDEN);

    _ipBanner = lv_label_create(scr);
    lv_obj_set_style_bg_color(_ipBanner, COL_SPOTIFY, 0);
    lv_obj_set_style_bg_opa(_ipBanner, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(_ipBanner, lv_color_hex(0x000000), 0);
    lv_obj_set_style_pad_hor(_ipBanner, 10, 0);
    lv_obj_set_style_pad_ver(_ipBanner, 3, 0);
    lv_obj_set_style_radius(_ipBanner, 10, 0);
    lv_obj_set_style_text_font(_ipBanner, &lv_font_montserrat_12, 0);
    lv_obj_align(_ipBanner, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(_ipBanner, LV_OBJ_FLAG_HIDDEN);

    _volBackdrop = lv_obj_create(scr);
    lv_obj_set_size(_volBackdrop, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_pos(_volBackdrop, 0, 0);
    lv_obj_set_style_bg_color(_volBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(_volBackdrop, LV_OPA_50, 0);
    lv_obj_set_style_border_width(_volBackdrop, 0, 0);
    lv_obj_set_style_radius(_volBackdrop, 0, 0);
    lv_obj_clear_flag(_volBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(_volBackdrop, onVolClose, LV_EVENT_CLICKED, this);

    _volModal = lv_obj_create(_volBackdrop);
    lv_obj_set_size(_volModal, 260, 112);
    lv_obj_center(_volModal);
    lv_obj_set_style_bg_color(_volModal, COL_MODAL, 0);
    lv_obj_set_style_bg_opa(_volModal, LV_OPA_80, 0);
    lv_obj_set_style_border_color(_volModal, COL_SPOTIFY, 0);
    lv_obj_set_style_border_width(_volModal, 1, 0);
    lv_obj_set_style_radius(_volModal, 16, 0);
    lv_obj_clear_flag(_volModal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* vTitle = lv_label_create(_volModal);
    lv_label_set_text(vTitle, "Volume");
    lv_obj_set_style_text_font(vTitle, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(vTitle, COL_TEXT_SEC, 0);
    lv_obj_align(vTitle, LV_ALIGN_TOP_MID, 0, -4);

    auto mkVBtn = [&](int x, const char* txt, int delta, lv_event_cb_t cb) {
        lv_obj_t* b = lv_btn_create(_volModal);
        lv_obj_set_size(b, 42, 38);
        lv_obj_set_pos(b, x, 20);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(b, COL_CARD_SOFT, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_user_data(b, (void*)(intptr_t)delta);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_center(l);
    };
    _volMuteBtn = lv_btn_create(_volModal);
    lv_obj_set_size(_volMuteBtn, 42, 38);
    lv_obj_set_pos(_volMuteBtn, 6, 20);
    lv_obj_set_style_radius(_volMuteBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(_volMuteBtn, COL_CARD_SOFT, 0);
    lv_obj_set_style_shadow_width(_volMuteBtn, 0, 0);
    lv_obj_add_event_cb(_volMuteBtn, onVolMute, LV_EVENT_CLICKED, this);
    _volMuteLbl = lv_label_create(_volMuteBtn);
    lv_label_set_text(_volMuteLbl, LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_text_font(_volMuteLbl, &lv_font_montserrat_14, 0);
    lv_obj_center(_volMuteLbl);
    mkVBtn(56, "-", -5, onVolStep);
    mkVBtn(182, "+", 5, onVolStep);

    _volValLbl = lv_label_create(_volModal);
    lv_label_set_text(_volValLbl, "50%");
    lv_obj_set_style_text_font(_volValLbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(_volValLbl, COL_SPOTIFY, 0);
    lv_obj_set_pos(_volValLbl, 114, 27);

    _volHintLbl = lv_label_create(_volModal);
    lv_label_set_text(_volHintLbl, "Tap outside to close");
    lv_obj_set_style_text_font(_volHintLbl, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(_volHintLbl, COL_TEXT_DIM, 0);
    lv_obj_align(_volHintLbl, LV_ALIGN_BOTTOM_MID, 0, 4);
    lv_obj_add_flag(_volBackdrop, LV_OBJ_FLAG_HIDDEN);

    setActiveApp(ActiveApp::CLOCK);
}

void UiManager::buildHeader(lv_obj_t* parent) {
    lv_obj_t* hdr = lv_obj_create(parent);
    lv_obj_set_size(hdr, LCD_WIDTH, 30);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_style_bg_color(hdr, COL_SURFACE, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(hdr, onHeaderTap, LV_EVENT_CLICKED, this);

    lv_obj_t* line = lv_obj_create(hdr);
    lv_obj_set_size(line, LCD_WIDTH, 1);
    lv_obj_set_pos(line, 0, 29);
    lv_obj_set_style_bg_color(line, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(line, 0, 0);

    lv_obj_t* clockBox = lv_obj_create(hdr);
    lv_obj_set_size(clockBox, 88, 24);
    lv_obj_set_pos(clockBox, 8, 3);
    lv_obj_set_style_bg_opa(clockBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(clockBox, 0, 0);
    lv_obj_set_style_pad_all(clockBox, 0, 0);
    lv_obj_set_style_clip_corner(clockBox, true, 0);
    lv_obj_clear_flag(clockBox, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    _timeLabel = lv_label_create(clockBox);
    lv_label_set_text(_timeLabel, "--:--");
    lv_obj_set_style_text_font(_timeLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(_timeLabel, COL_TEXT_PRI, 0);
    lv_obj_set_pos(_timeLabel, 0, 3);

    _dateLabel = lv_label_create(clockBox);
    lv_label_set_text(_dateLabel, "---, -- ---");
    lv_obj_set_style_text_font(_dateLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_dateLabel, COL_TEXT_SEC, 0);
    lv_obj_set_pos(_dateLabel, 0, 26);

    _goldLabel = lv_label_create(hdr);
    lv_label_set_recolor(_goldLabel, true);
    lv_label_set_text(_goldLabel, "#A3AAB8 AU --#");
    lv_obj_set_style_text_font(_goldLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_pos(_goldLabel, 100, 7);

    lv_obj_t* sep = lv_obj_create(hdr);
    lv_obj_set_size(sep, 1, 14);
    lv_obj_set_pos(sep, 206, 8);
    lv_obj_set_style_bg_color(sep, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(sep, 0, 0);

    lv_obj_t* stockBox = lv_obj_create(hdr);
    lv_obj_set_size(stockBox, 134, 24);
    lv_obj_set_pos(stockBox, 214, 3);
    lv_obj_set_style_bg_opa(stockBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(stockBox, 0, 0);
    lv_obj_set_style_pad_all(stockBox, 0, 0);
    lv_obj_set_style_clip_corner(stockBox, true, 0);
    lv_obj_clear_flag(stockBox, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    _ndqLabel = lv_label_create(stockBox);
    lv_label_set_recolor(_ndqLabel, true);
    lv_label_set_text(_ndqLabel, "#A3AAB8 NDQ --#");
    lv_obj_set_style_text_font(_ndqLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_pos(_ndqLabel, 0, 4);

    _asxLabel = lv_label_create(stockBox);
    lv_label_set_recolor(_asxLabel, true);
    lv_label_set_text(_asxLabel, "#A3AAB8 ASX --#");
    lv_obj_set_style_text_font(_asxLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_pos(_asxLabel, 0, 26);

    _weatherLabel = lv_label_create(hdr);
    lv_label_set_text(_weatherLabel, "--°C");
    lv_obj_set_style_text_font(_weatherLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_weatherLabel, COL_TEXT_SEC, 0);
    lv_obj_align(_weatherLabel, LV_ALIGN_RIGHT_MID, -34, 0);

    for (int i = 0; i < 4; i++) {
        _wifiBars[i] = lv_obj_create(hdr);
        int h = 4 + i * 3;
        lv_obj_set_size(_wifiBars[i], 3, h);
        lv_obj_set_pos(_wifiBars[i], LCD_WIDTH - 25 + i * 5, 21 - h);
        lv_obj_set_style_radius(_wifiBars[i], 1, 0);
        lv_obj_set_style_border_width(_wifiBars[i], 0, 0);
        lv_obj_set_style_bg_color(_wifiBars[i], COL_TEXT_DIM, 0);
    }
}

void UiManager::buildClockView(lv_obj_t* parent) {
    _clockView = lv_obj_create(parent);
    lv_obj_set_size(_clockView, LCD_WIDTH, 208);
    lv_obj_set_pos(_clockView, 0, 30);
    lv_obj_set_style_bg_opa(_clockView, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_clockView, 0, 0);
    lv_obj_set_style_pad_all(_clockView, 0, 0);
    lv_obj_clear_flag(_clockView, LV_OBJ_FLAG_SCROLLABLE);

    _bigTimeLabel = lv_label_create(_clockView);
    lv_label_set_text(_bigTimeLabel, "--:--");
    lv_obj_set_style_text_font(_bigTimeLabel, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(_bigTimeLabel, COL_TEXT_PRI, 0);
    lv_obj_set_pos(_bigTimeLabel, 18, 22);

    _bigAmPmLabel = lv_label_create(_clockView);
    lv_label_set_text(_bigAmPmLabel, "");
    lv_obj_set_style_text_font(_bigAmPmLabel, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(_bigAmPmLabel, COL_AMBER, 0);
    lv_obj_set_pos(_bigAmPmLabel, 180, 44);

    _bigDateLabel = lv_label_create(_clockView);
    lv_label_set_text(_bigDateLabel, "Syncing time...");
    lv_obj_set_style_text_font(_bigDateLabel, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(_bigDateLabel, COL_TEXT_SEC, 0);
    lv_obj_set_pos(_bigDateLabel, 20, 86);

    _sunTimesLabel = lv_label_create(_clockView);
    lv_label_set_text(_sunTimesLabel, "Sunrise --:--  •  Sunset --:--");
    lv_obj_set_style_text_font(_sunTimesLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(_sunTimesLabel, COL_AMBER, 0);
    lv_obj_set_style_text_line_space(_sunTimesLabel, 4, 0);
    lv_obj_set_pos(_sunTimesLabel, 20, 132);

    lv_obj_t* vDiv = lv_obj_create(_clockView);
    lv_obj_set_size(vDiv, 1, 166);
    lv_obj_set_pos(vDiv, 268, 20);
    lv_obj_set_style_bg_color(vDiv, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(vDiv, 0, 0);

    lv_obj_t* wZone = lv_obj_create(_clockView);
    lv_obj_set_size(wZone, 202, 192);
    lv_obj_set_pos(wZone, 274, 8);
    lv_obj_set_style_bg_opa(wZone, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wZone, 0, 0);
    lv_obj_set_style_pad_all(wZone, 0, 0);
    lv_obj_clear_flag(wZone, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(wZone, onWeatherTap, LV_EVENT_CLICKED, this);

    _bigCityLabel = lv_label_create(wZone);
    lv_label_set_text(_bigCityLabel, "Weather");
    lv_obj_set_style_text_font(_bigCityLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_bigCityLabel, COL_SKY, 0);
    lv_obj_set_pos(_bigCityLabel, 10, 6);

    _bigTempLabel = lv_label_create(wZone);
    lv_label_set_text(_bigTempLabel, "--°");
    lv_obj_set_style_text_font(_bigTempLabel, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(_bigTempLabel, COL_TEXT_PRI, 0);
    lv_obj_set_pos(_bigTempLabel, 10, 28);

    _wIconBox = lv_obj_create(wZone);
    lv_obj_set_size(_wIconBox, 48, 42);
    lv_obj_set_pos(_wIconBox, 128, 34);
    lv_obj_set_style_bg_opa(_wIconBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_wIconBox, 0, 0);
    lv_obj_set_style_pad_all(_wIconBox, 0, 0);
    lv_obj_clear_flag(_wIconBox, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    _wSun = lv_obj_create(_wIconBox);
    lv_obj_set_size(_wSun, 22, 22);
    lv_obj_set_pos(_wSun, 18, 2);
    lv_obj_set_style_radius(_wSun, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(_wSun, COL_AMBER, 0);
    lv_obj_set_style_border_width(_wSun, 0, 0);

    _wCloud1 = lv_obj_create(_wIconBox);
    lv_obj_set_size(_wCloud1, 24, 20);
    lv_obj_set_pos(_wCloud1, 10, 8);
    lv_obj_set_style_radius(_wCloud1, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(_wCloud1, lv_color_hex(0xD8DEE9), 0);
    lv_obj_set_style_border_width(_wCloud1, 0, 0);

    _wCloud2 = lv_obj_create(_wIconBox);
    lv_obj_set_size(_wCloud2, 36, 16);
    lv_obj_set_pos(_wCloud2, 4, 15);
    lv_obj_set_style_radius(_wCloud2, 8, 0);
    lv_obj_set_style_bg_color(_wCloud2, lv_color_hex(0xD8DEE9), 0);
    lv_obj_set_style_border_width(_wCloud2, 0, 0);

    _wDrop1 = lv_obj_create(_wIconBox);
    lv_obj_set_size(_wDrop1, 4, 8);
    lv_obj_set_pos(_wDrop1, 14, 33);
    lv_obj_set_style_radius(_wDrop1, 2, 0);
    lv_obj_set_style_bg_color(_wDrop1, COL_SKY, 0);
    lv_obj_set_style_border_width(_wDrop1, 0, 0);

    _wDrop2 = lv_obj_create(_wIconBox);
    lv_obj_set_size(_wDrop2, 4, 8);
    lv_obj_set_pos(_wDrop2, 26, 33);
    lv_obj_set_style_radius(_wDrop2, 2, 0);
    lv_obj_set_style_bg_color(_wDrop2, COL_SKY, 0);
    lv_obj_set_style_border_width(_wDrop2, 0, 0);

    _bigCondLabel = lv_label_create(wZone);
    lv_label_set_text(_bigCondLabel, "Waiting...");
    lv_obj_set_style_text_font(_bigCondLabel, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(_bigCondLabel, COL_TEXT_SEC, 0);
    lv_obj_set_pos(_bigCondLabel, 10, 88);

    _bigHiLoLabel = lv_label_create(wZone);
    lv_label_set_text(_bigHiLoLabel, "H: --°   L: --°");
    lv_obj_set_style_text_font(_bigHiLoLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_bigHiLoLabel, COL_TEXT_PRI, 0);
    lv_obj_set_pos(_bigHiLoLabel, 10, 118);

    _bigExtraLabel = lv_label_create(wZone);
    lv_label_set_text(_bigExtraLabel, "Feels --°  |  Hum --%");
    lv_obj_set_style_text_font(_bigExtraLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(_bigExtraLabel, COL_TEXT_SEC, 0);
    lv_obj_set_pos(_bigExtraLabel, 10, 146);

    lv_obj_t* fcHint = lv_label_create(wZone);
    lv_label_set_text(fcHint, "5-Day Forecast  " LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(fcHint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(fcHint, COL_SKY, 0);
    lv_obj_set_pos(fcHint, 10, 170);
}

void UiManager::buildSpotifyView(lv_obj_t* parent) {
    _spotifyView = lv_obj_create(parent);
    lv_obj_set_size(_spotifyView, LCD_WIDTH, 208);
    lv_obj_set_pos(_spotifyView, 0, 30);
    lv_obj_set_style_bg_opa(_spotifyView, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_spotifyView, 0, 0);
    lv_obj_set_style_pad_all(_spotifyView, 0, 0);
    lv_obj_clear_flag(_spotifyView, LV_OBJ_FLAG_SCROLLABLE);

    // Bigger 180x180 Album Art
    lv_obj_t* artWrap = lv_obj_create(_spotifyView);
    lv_obj_set_size(artWrap, 180, 180);
    lv_obj_set_pos(artWrap, 12, 14);
    lv_obj_set_style_radius(artWrap, 14, 0);
    lv_obj_set_style_clip_corner(artWrap, true, 0);
    lv_obj_set_style_bg_color(artWrap, COL_SURFACE, 0);
    lv_obj_set_style_border_color(artWrap, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(artWrap, 1, 0);
    lv_obj_set_style_pad_all(artWrap, 0, 0);
    lv_obj_clear_flag(artWrap, LV_OBJ_FLAG_SCROLLABLE);

    _artImg = lv_img_create(artWrap);
    lv_obj_center(_artImg);
    lv_img_set_src(_artImg, &_artDsc);
    lv_img_set_zoom(_artImg, 288); // 160 * (288/256) = 180px

    const int rx = 204;
    const int rw = 264;

    for (int i = 0; i < 4; i++) {
        _eqBars[i] = lv_obj_create(_spotifyView);
        lv_obj_set_size(_eqBars[i], 3, 6 + (i % 2) * 5);
        lv_obj_set_pos(_eqBars[i], rx + i * 5, 19 - (6 + (i % 2) * 5));
        lv_obj_set_style_bg_color(_eqBars[i], COL_SPOTIFY, 0);
        lv_obj_set_style_border_width(_eqBars[i], 0, 0);
        lv_obj_set_style_radius(_eqBars[i], 1, 0);
    }

    _deviceLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_deviceLabel, "Spotify Connect");
    lv_label_set_long_mode(_deviceLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_width(_deviceLabel, rw - 66);
    lv_obj_set_pos(_deviceLabel, rx + 26, 8);
    lv_obj_set_style_text_font(_deviceLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_deviceLabel, COL_SPOTIFY, 0);

    _volBtn = lv_btn_create(_spotifyView);
    lv_obj_set_size(_volBtn, 64, 22);
    lv_obj_set_pos(_volBtn, 404, 4);
    lv_obj_set_style_bg_color(_volBtn, COL_CARD_SOFT, 0);
    lv_obj_set_style_radius(_volBtn, 11, 0);
    lv_obj_set_style_shadow_width(_volBtn, 0, 0);
    lv_obj_add_event_cb(_volBtn, onVolOpen, LV_EVENT_CLICKED, this);
    _volBtnLbl = lv_label_create(_volBtn);
    lv_label_set_text(_volBtnLbl, LV_SYMBOL_VOLUME_MAX " --");
    lv_obj_set_style_text_font(_volBtnLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_volBtnLbl, COL_TEXT_PRI, 0);
    lv_obj_center(_volBtnLbl);

    _titleLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_titleLabel, "Not Playing");
    lv_label_set_long_mode(_titleLabel, LV_LABEL_LONG_SCROLL);
    lv_obj_set_style_anim_speed(_titleLabel, 24, 0);
    lv_obj_set_width(_titleLabel, rw);
    lv_obj_set_pos(_titleLabel, rx, 26);
    lv_obj_set_style_text_font(_titleLabel, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(_titleLabel, COL_TEXT_PRI, 0);

    _artistLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_artistLabel, "Nothing playing right now");
    lv_label_set_long_mode(_artistLabel, LV_LABEL_LONG_SCROLL);
    lv_obj_set_style_anim_speed(_artistLabel, 24, 0);
    lv_obj_set_width(_artistLabel, rw);
    lv_obj_set_pos(_artistLabel, rx, 54);
    lv_obj_set_style_text_font(_artistLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(_artistLabel, COL_TEXT_SEC, 0);

    _lyricLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_lyricLabel, "");
    lv_label_set_long_mode(_lyricLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_size(_lyricLabel, rw, 34);
    lv_obj_set_pos(_lyricLabel, rx, 75);
    lv_obj_set_style_text_font(_lyricLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(_lyricLabel, COL_MINT, 0);

    _progressBar = lv_bar_create(_spotifyView);
    lv_obj_set_size(_progressBar, rw, 7);
    lv_obj_set_pos(_progressBar, rx, 114);
    lv_bar_set_range(_progressBar, 0, 1000);
    lv_bar_set_value(_progressBar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(_progressBar, COL_BAR_TRACK, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_progressBar, COL_SPOTIFY, LV_PART_INDICATOR);
    lv_obj_set_style_radius(_progressBar, 4, LV_PART_MAIN);
    lv_obj_set_style_radius(_progressBar, 4, LV_PART_INDICATOR);

    _elapsedLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_elapsedLabel, "0:00");
    lv_obj_set_pos(_elapsedLabel, rx, 125);
    lv_obj_set_style_text_font(_elapsedLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_elapsedLabel, COL_TEXT_SEC, 0);

    _totalLabel = lv_label_create(_spotifyView);
    lv_label_set_text(_totalLabel, "0:00");
    lv_obj_set_pos(_totalLabel, rx + rw - 34, 125);
    lv_obj_set_style_text_font(_totalLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_totalLabel, COL_TEXT_SEC, 0);

    auto makeBtn = [&](int x, int y, int sz, lv_color_t bg, const char* sym, lv_color_t fg, UiCommand cmd) {
        lv_obj_t* b = lv_btn_create(_spotifyView);
        lv_obj_set_size(b, sz, sz);
        lv_obj_set_pos(b, x, y);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(b, bg, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_user_data(b, (void*)(intptr_t)cmd);
        lv_obj_add_event_cb(b, onBtnEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, sym);
        lv_obj_set_style_text_color(l, fg, 0);
        lv_obj_set_style_text_font(l, sz > 48 ? &lv_font_montserrat_22 : &lv_font_montserrat_16, 0);
        lv_obj_center(l);
        return std::pair<lv_obj_t*, lv_obj_t*>(b, l);
    };

    auto shuf = makeBtn(rx + 6, 152, 42, COL_SURFACE, LV_SYMBOL_SHUFFLE, COL_TEXT_SEC, UiCommand::TOGGLE_SHUFFLE);
    _btnShuffle = shuf.first;
    _lblShuffle = shuf.second;

    _smartBadge = lv_label_create(_spotifyView);
    lv_label_set_text(_smartBadge, LV_SYMBOL_PLUS);
    lv_obj_set_style_text_font(_smartBadge, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_smartBadge, COL_MINT, 0);
    lv_obj_set_style_bg_color(_smartBadge, COL_BG, 0);
    lv_obj_set_style_bg_opa(_smartBadge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(_smartBadge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(_smartBadge, 1, 0);
    lv_obj_set_pos(_smartBadge, rx + 38, 146);
    lv_obj_add_flag(_smartBadge, LV_OBJ_FLAG_HIDDEN);

    makeBtn(rx + 64, 150, 46, COL_SURFACE, LV_SYMBOL_PREV, COL_TEXT_PRI, UiCommand::PREV);

    auto play = makeBtn(rx + 124, 144, 58, COL_SPOTIFY, LV_SYMBOL_PLAY, lv_color_hex(0x000000), UiCommand::PLAY_PAUSE);
    _btnPlay = play.first;
    _lblPlay = play.second;

    makeBtn(rx + 196, 150, 46, COL_SURFACE, LV_SYMBOL_NEXT, COL_TEXT_PRI, UiCommand::NEXT);
}

void UiManager::buildFlightsView(lv_obj_t* parent) {
    _flightsView = lv_obj_create(parent);
    lv_obj_set_size(_flightsView, LCD_WIDTH, 208);
    lv_obj_set_pos(_flightsView, 0, 30);
    lv_obj_set_style_bg_opa(_flightsView, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_flightsView, 0, 0);
    lv_obj_set_style_pad_all(_flightsView, 0, 0);
    lv_obj_clear_flag(_flightsView, LV_OBJ_FLAG_SCROLLABLE);

    // Left: Larger 196x196 Circular Radar Scope (Classic Green)
    lv_obj_t* scope = lv_obj_create(_flightsView);
    _flScope = scope;
    lv_obj_add_event_cb(scope, onRadarTap, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(scope, onRadarDraw, LV_EVENT_DRAW_MAIN, this);
    lv_obj_set_size(scope, 196, 196);
    lv_obj_set_pos(scope, 8, 6);
    lv_obj_set_style_radius(scope, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(scope, lv_color_hex(0x07120B), 0);
    lv_obj_set_style_border_color(scope, lv_color_hex(0x22C55E), 0);
    lv_obj_set_style_border_width(scope, 1, 0);
    lv_obj_set_style_pad_all(scope, 0, 0);
    lv_obj_add_event_cb(scope, onRadarTap, LV_EVENT_CLICKED, this);
    lv_obj_clear_flag(scope, LV_OBJ_FLAG_SCROLLABLE);
    

    for (int r : {134, 72}) {
        lv_obj_t* ring = lv_obj_create(scope);
        lv_obj_set_size(ring, r, r);
        lv_obj_center(ring);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(0x16532D), 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    }

    static lv_point_t hAxis[] = {{6, 98}, {190, 98}};
    static lv_point_t vAxis[] = {{98, 6}, {98, 190}};
    lv_obj_t* chH = lv_line_create(scope);
    lv_line_set_points(chH, hAxis, 2);
    lv_obj_set_style_line_color(chH, lv_color_hex(0x16532D), 0);
    lv_obj_set_style_line_width(chH, 1, 0);
    lv_obj_t* chV = lv_line_create(scope);
    lv_line_set_points(chV, vAxis, 2);
    lv_obj_set_style_line_color(chV, lv_color_hex(0x16532D), 0);
    lv_obj_set_style_line_width(chV, 1, 0);

    // Phosphor Sonar Sweep + 3 Ghosting Trail Lines
    lv_opa_t trailOpa[3] = {LV_OPA_20, LV_OPA_10, LV_OPA_10};
    for (int t = 0; t < 3; t++) {
        _flSweepTrail[t] = lv_line_create(scope);
        _flTrailPts[t][0] = {98, 98};
        _flTrailPts[t][1] = {98, 6};
        lv_line_set_points(_flSweepTrail[t], _flTrailPts[t], 2);
        lv_obj_set_style_line_color(_flSweepTrail[t], lv_color_hex(t == 2 ? 0x166534 : 0x22C55E), 0);
        lv_obj_set_style_line_opa(_flSweepTrail[t], trailOpa[t], 0);
        lv_obj_set_style_line_width(_flSweepTrail[t], 2, 0);
    }

    _flSweepLine = lv_line_create(scope);
    lv_line_set_points(_flSweepLine, _flSweepPts, 2);
    lv_obj_set_style_line_color(_flSweepLine, lv_color_hex(0x22C55E), 0);
    lv_obj_set_style_line_opa(_flSweepLine, LV_OPA_30, 0);
    lv_obj_set_style_line_width(_flSweepLine, 1, 0);

    auto mkDir = [&](const char* txt, lv_align_t al, int ox, int oy) {
        lv_obj_t* l = lv_label_create(scope);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(l, COL_TEXT_PRI, 0);
        lv_obj_align(l, al, ox, oy);
    };
    mkDir("N", LV_ALIGN_TOP_MID,    0,  2);
    mkDir("S", LV_ALIGN_BOTTOM_MID, 0, -2);
    mkDir("W", LV_ALIGN_LEFT_MID,   3,  0);
    mkDir("E", LV_ALIGN_RIGHT_MID, -3,  0);

    _flRadAxisLbl = lv_label_create(scope);
    lv_label_set_text(_flRadAxisLbl, "18km");
    lv_obj_set_style_text_font(_flRadAxisLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flRadAxisLbl, COL_SPOTIFY, 0);
    lv_obj_set_pos(_flRadAxisLbl, 138, 100);

    lv_obj_t* homeDot = lv_obj_create(scope);
    lv_obj_set_size(homeDot, 6, 6);
    lv_obj_center(homeDot);
    lv_obj_set_style_radius(homeDot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(homeDot, COL_SPOTIFY, 0);
    lv_obj_set_style_border_width(homeDot, 0, 0);
    lv_obj_clear_flag(homeDot, LV_OBJ_FLAG_CLICKABLE);
    

    // Aircraft heading vectors + blips
    for (int i = 0; i < 10; i++) {
        _flNoseLines[i] = lv_line_create(scope);
        lv_obj_set_style_line_width(_flNoseLines[i], 2, 0);
        lv_obj_set_style_line_color(_flNoseLines[i], lv_color_hex(0xC026D3), 0); // Darker magenta pointer
        lv_obj_add_flag(_flNoseLines[i], LV_OBJ_FLAG_HIDDEN);

        _flIcons[i] = lv_line_create(scope);
        lv_obj_set_style_line_width(_flIcons[i], 1, 0);
        lv_obj_set_style_line_rounded(_flIcons[i], false, 0);
        lv_obj_add_flag(_flIcons[i], LV_OBJ_FLAG_HIDDEN);

        if (i < 5) {
            _flBlipLbls[i] = lv_label_create(scope);
            lv_label_set_recolor(_flBlipLbls[i], true);
            lv_obj_set_style_text_font(_flBlipLbls[i], &lv_font_montserrat_10, 0);
            lv_obj_set_style_text_line_space(_flBlipLbls[i], -2, 0);
            lv_obj_add_flag(_flBlipLbls[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    // Right: Header + Scrollable 10-Plane List
    _flCountLabel = lv_label_create(_flightsView);
    lv_label_set_text(_flCountLabel, "RADAR 18km  •  Scanning...");
    lv_obj_set_pos(_flCountLabel, 214, 6);
    lv_obj_set_style_text_font(_flCountLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flCountLabel, COL_RADAR, 0);

    // Radius Toggle Button (46km / 92km)
    lv_obj_t* radBtn = lv_btn_create(_flightsView);
    lv_obj_set_size(radBtn, 46, 18);
    lv_obj_set_pos(radBtn, 4, 2);
    lv_obj_set_style_bg_color(radBtn, COL_CARD_SOFT, 0);
    lv_obj_set_style_border_color(radBtn, COL_RADAR, 0);
    lv_obj_set_style_border_width(radBtn, 1, 0);
    lv_obj_set_style_radius(radBtn, 10, 0);
    lv_obj_set_style_shadow_width(radBtn, 0, 0);
    lv_obj_add_event_cb(radBtn, onRadiusToggle, LV_EVENT_CLICKED, this);

    _flRadiusBtnLbl = lv_label_create(radBtn);
    lv_label_set_text(_flRadiusBtnLbl, "18km");
    lv_obj_set_style_text_font(_flRadiusBtnLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flRadiusBtnLbl, COL_RADAR, 0);
    lv_obj_center(_flRadiusBtnLbl);

    lv_obj_t* listBox = lv_obj_create(_flightsView);
    lv_obj_set_size(listBox, 258, 178);
    lv_obj_set_pos(listBox, 212, 24);
    lv_obj_set_style_bg_opa(listBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(listBox, 0, 0);
    lv_obj_set_style_pad_all(listBox, 0, 0);
    lv_obj_set_scroll_dir(listBox, LV_DIR_VER);

    for (int i = 0; i < 10; i++) {
        _flRowBtn[i] = lv_btn_create(listBox);
        lv_obj_set_size(_flRowBtn[i], 250, 36);
        lv_obj_set_pos(_flRowBtn[i], 0, i * 40);
        lv_obj_set_style_bg_color(_flRowBtn[i], COL_CARD_SOFT, 0);
        lv_obj_set_style_radius(_flRowBtn[i], 9, 0);
        lv_obj_set_style_shadow_width(_flRowBtn[i], 0, 0);
        lv_obj_set_user_data(_flRowBtn[i], (void*)(intptr_t)i);
        lv_obj_add_event_cb(_flRowBtn[i], onFlightRowTap, LV_EVENT_CLICKED, this);

        _flRowLeft[i] = lv_label_create(_flRowBtn[i]);
        lv_label_set_text(_flRowLeft[i], "--");
        lv_obj_set_style_text_font(_flRowLeft[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_flRowLeft[i], COL_TEXT_PRI, 0);
        lv_obj_align(_flRowLeft[i], LV_ALIGN_LEFT_MID, -4, 0);

        _flRowRight[i] = lv_label_create(_flRowBtn[i]);
        lv_label_set_text(_flRowRight[i], "");
        lv_obj_set_style_text_font(_flRowRight[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_flRowRight[i], COL_TEXT_SEC, 0);
        lv_obj_align(_flRowRight[i], LV_ALIGN_RIGHT_MID, 4, 0);

        lv_obj_add_flag(_flRowBtn[i], LV_OBJ_FLAG_HIDDEN);
    }

    // Aircraft Detail Modal
    _flDetailModal = lv_obj_create(_flightsView);
    lv_obj_set_size(_flDetailModal, 198, 196);
    lv_obj_set_pos(_flDetailModal, 8, 6);
    lv_obj_set_style_bg_color(_flDetailModal, COL_MODAL, 0);
    lv_obj_set_style_border_color(_flDetailModal, COL_RADAR, 0);
    lv_obj_set_style_border_width(_flDetailModal, 1, 0);
    lv_obj_set_style_radius(_flDetailModal, 14, 0);
    lv_obj_set_style_pad_all(_flDetailModal, 10, 0);
    lv_obj_clear_flag(_flDetailModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(_flDetailModal, onCloseFlightDetail, LV_EVENT_CLICKED, this);

    _flDetCallsign = lv_label_create(_flDetailModal);
    lv_label_set_text(_flDetCallsign, "--");
    lv_obj_set_style_text_font(_flDetCallsign, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_flDetCallsign, COL_RADAR, 0);
    lv_obj_set_pos(_flDetCallsign, 0, 0);

    _flDetSub = lv_label_create(_flDetailModal);
    lv_label_set_text(_flDetSub, "--");
    lv_label_set_long_mode(_flDetSub, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(_flDetSub, 176);
    lv_obj_set_style_text_font(_flDetSub, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flDetSub, COL_AMBER, 0);
    lv_obj_set_pos(_flDetSub, 0, 22);

    _flDetOwner = lv_label_create(_flDetailModal);
    lv_label_set_text(_flDetOwner, "--");
    lv_label_set_long_mode(_flDetOwner, LV_LABEL_LONG_SCROLL);
    lv_obj_set_style_anim_speed(_flDetOwner, 22, 0);
    lv_obj_set_width(_flDetOwner, 176);
    lv_obj_set_style_text_font(_flDetOwner, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flDetOwner, COL_TEXT_SEC, 0);
    lv_obj_set_pos(_flDetOwner, 0, 62);

    _flDetStats = lv_label_create(_flDetailModal);
    lv_label_set_text(_flDetStats, "--");
    lv_obj_set_style_text_font(_flDetStats, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_flDetStats, COL_TEXT_PRI, 0);
    lv_obj_set_pos(_flDetStats, 0, 86);

    lv_obj_t* closeHint = lv_label_create(_flDetailModal);
    lv_label_set_text(closeHint, LV_SYMBOL_CLOSE " Tap for Radar");
    lv_obj_set_style_text_font(closeHint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(closeHint, COL_TEXT_DIM, 0);
    lv_obj_align(closeHint, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_add_flag(_flDetailModal, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::buildRainView(lv_obj_t* parent) {
    _rainView = lv_obj_create(parent);
    lv_obj_set_size(_rainView, LCD_WIDTH, 208);
    lv_obj_set_pos(_rainView, 0, 30);
    lv_obj_set_style_bg_opa(_rainView, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_rainView, 0, 0);
    lv_obj_set_style_pad_all(_rainView, 0, 0);
    lv_obj_clear_flag(_rainView, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* mapWrap = lv_obj_create(_rainView);
    lv_obj_set_size(mapWrap, 288, 196);
    lv_obj_set_pos(mapWrap, 8, 6);
    lv_obj_set_style_radius(mapWrap, 12, 0);
    lv_obj_set_style_clip_corner(mapWrap, true, 0);
    lv_obj_set_style_bg_color(mapWrap, COL_SURFACE, 0);
    lv_obj_set_style_border_color(mapWrap, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(mapWrap, 1, 0);
    lv_obj_set_style_pad_all(mapWrap, 0, 0);
    lv_obj_clear_flag(mapWrap, LV_OBJ_FLAG_SCROLLABLE);

    _rainImg = lv_img_create(mapWrap);
    lv_obj_center(_rainImg);
    lv_img_set_src(_rainImg, &_rainDsc);
    lv_img_set_zoom(_rainImg, 288);

    _rainImgNext = lv_img_create(mapWrap);
    lv_obj_center(_rainImgNext);
    lv_img_set_src(_rainImgNext, &_rainNextDsc);
    lv_img_set_zoom(_rainImgNext, 288);
    lv_obj_set_style_img_opa(_rainImgNext, 0, 0);

    _rainHomeDot = lv_obj_create(mapWrap);
    lv_obj_set_size(_rainHomeDot, 8, 8);
    lv_obj_set_style_radius(_rainHomeDot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(_rainHomeDot, COL_SPOTIFY, 0);
    lv_obj_set_style_border_color(_rainHomeDot, COL_TEXT_PRI, 0);
    lv_obj_set_style_border_width(_rainHomeDot, 1, 0);
    lv_obj_add_flag(_rainHomeDot, LV_OBJ_FLAG_HIDDEN);

    _rainSpinner = lv_spinner_create(mapWrap, 1000, 60);
    lv_obj_set_size(_rainSpinner, 38, 38);
    lv_obj_center(_rainSpinner);
    lv_obj_set_style_arc_color(_rainSpinner, COL_DIVIDER, LV_PART_MAIN);
    lv_obj_set_style_arc_color(_rainSpinner, COL_SKY, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(_rainSpinner, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(_rainSpinner, 4, LV_PART_INDICATOR);

    lv_obj_t* title = lv_label_create(_rainView);
    lv_label_set_text(title, "RAIN RADAR");
    lv_obj_set_pos(title, 304, 12);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(title, COL_SKY, 0);

    lv_obj_t* rngBtn = lv_btn_create(_rainView);
    lv_obj_set_size(rngBtn, 110, 24);
    lv_obj_set_pos(rngBtn, 304, 36);
    lv_obj_set_style_bg_color(rngBtn, COL_CARD_SOFT, 0);
    lv_obj_set_style_border_color(rngBtn, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(rngBtn, 1, 0);
    lv_obj_set_style_radius(rngBtn, 12, 0);
    lv_obj_set_style_shadow_width(rngBtn, 0, 0);
    lv_obj_add_event_cb(rngBtn, onRainRange, LV_EVENT_CLICKED, this);

    _rainRangeLbl = lv_label_create(rngBtn);
    lv_label_set_text(_rainRangeLbl, "280km Range");
    lv_obj_set_style_text_font(_rainRangeLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_rainRangeLbl, COL_TEXT_PRI, 0);
    lv_obj_center(_rainRangeLbl);

    _rainFrameLbl = lv_label_create(_rainView);
    lv_label_set_text(_rainFrameLbl, "Loading...");
    lv_obj_set_pos(_rainFrameLbl, 304, 68);
    lv_obj_set_style_text_font(_rainFrameLbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(_rainFrameLbl, COL_AMBER, 0);

    _rainUpdatedLbl = lv_label_create(_rainView);
    lv_label_set_text(_rainUpdatedLbl, "Updated: --");
    lv_obj_set_pos(_rainUpdatedLbl, 304, 184);
    lv_obj_set_style_text_font(_rainUpdatedLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_rainUpdatedLbl, COL_TEXT_DIM, 0);

    lv_obj_t* leg = lv_label_create(_rainView);
    lv_label_set_recolor(leg, true);
    lv_label_set_text(leg, "#64D2FF Light# | #1DB954 Mod# | #FF3B30 Heavy#");
    lv_label_set_long_mode(leg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(leg, 166);
    lv_obj_set_pos(leg, 304, 100);
    lv_obj_set_style_text_font(leg, &lv_font_montserrat_12, 0);

    _rainStatsLbl = lv_label_create(_rainView);
    lv_label_set_text(_rainStatsLbl, "--°C  •  --%");
    lv_label_set_long_mode(_rainStatsLbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(_rainStatsLbl, 166);
    lv_obj_set_pos(_rainStatsLbl, 304, 140);
    lv_obj_set_style_text_font(_rainStatsLbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_rainStatsLbl, COL_TEXT_PRI, 0);

    lv_obj_t* refBtn = lv_btn_create(_rainView);
    lv_obj_set_size(refBtn, 26, 26);
    lv_obj_set_pos(refBtn, 442, 8);
    lv_obj_set_style_bg_color(refBtn, COL_CARD_SOFT, 0);
    lv_obj_set_style_border_color(refBtn, COL_SKY, 0);
    lv_obj_set_style_border_width(refBtn, 1, 0);
    lv_obj_set_style_radius(refBtn, 13, 0);
    lv_obj_set_style_shadow_width(refBtn, 0, 0);
    lv_obj_add_event_cb(refBtn, onRainRefresh, LV_EVENT_CLICKED, this);
    lv_obj_t* rl = lv_label_create(refBtn);
    lv_label_set_text(rl, LV_SYMBOL_REFRESH);
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(rl, COL_SKY, 0);
    lv_obj_center(rl);
}

void UiManager::buildDock(lv_obj_t* parent) {
    lv_obj_t* dock = lv_obj_create(parent);
    lv_obj_set_size(dock, LCD_WIDTH, 34);
    lv_obj_set_pos(dock, 0, 238);
    lv_obj_set_style_bg_color(dock, COL_SURFACE, 0);
    lv_obj_set_style_border_width(dock, 0, 0);
    lv_obj_set_style_radius(dock, 0, 0);
    lv_obj_set_style_pad_all(dock, 0, 0);
    lv_obj_clear_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* topLine = lv_obj_create(dock);
    lv_obj_set_size(topLine, LCD_WIDTH, 1);
    lv_obj_set_pos(topLine, 0, 0);
    lv_obj_set_style_bg_color(topLine, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(topLine, 0, 0);

    auto makeTab = [&](int x, int w, const char* txt, lv_event_cb_t cb, lv_obj_t*& btn, lv_obj_t*& lbl) {
        btn = lv_btn_create(dock);
        lv_obj_set_size(btn, w, 24);
        lv_obj_set_pos(btn, x, 5);
        lv_obj_set_style_radius(btn, 12, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, this);
        lbl = lv_label_create(btn);
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_center(lbl);
    };

    makeTab(6,   68, LV_SYMBOL_HOME  " Clock",   onTabClock,   _tabClock,   _tabClockLbl);
    makeTab(78,  74, LV_SYMBOL_AUDIO " Spotify", onTabSpotify, _tabSpotify, _tabSpotifyLbl);
    makeTab(156, 72, LV_SYMBOL_GPS   " Flights", onTabFlights, _tabFlights, _tabFlightsLbl);
    makeTab(232, 62, LV_SYMBOL_TINT  " Rain",    onTabRain,    _tabRain,    _tabRainLbl);

    _dockNpLabel = lv_label_create(dock);
    lv_label_set_text(_dockNpLabel, "");
    lv_label_set_long_mode(_dockNpLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_anim_speed(_dockNpLabel, 22, 0);
    lv_obj_set_width(_dockNpLabel, 170);
    lv_obj_set_pos(_dockNpLabel, 302, 9);
    lv_obj_set_style_text_font(_dockNpLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_dockNpLabel, COL_TEXT_SEC, 0);
}

void UiManager::buildForecastModal(lv_obj_t* parent) {
    _forecastModal = lv_obj_create(parent);
    lv_obj_set_size(_forecastModal, 444, 212);
    lv_obj_center(_forecastModal);
    lv_obj_set_style_bg_color(_forecastModal, COL_MODAL, 0);
    lv_obj_set_style_border_color(_forecastModal, COL_DIVIDER, 0);
    lv_obj_set_style_border_width(_forecastModal, 1, 0);
    lv_obj_set_style_radius(_forecastModal, 16, 0);
    lv_obj_set_style_pad_all(_forecastModal, 10, 0);
    lv_obj_clear_flag(_forecastModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(_forecastModal, onCloseForecast, LV_EVENT_CLICKED, this);

    lv_obj_t* fTitle = lv_label_create(_forecastModal);
    lv_label_set_text(fTitle, "5-Day Forecast");
    lv_obj_set_style_text_font(fTitle, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(fTitle, COL_SKY, 0);
    lv_obj_set_pos(fTitle, 4, 0);

    lv_obj_t* fHint = lv_label_create(_forecastModal);
    lv_label_set_text(fHint, "Tap to close");
    lv_obj_set_style_text_font(fHint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(fHint, COL_TEXT_DIM, 0);
    lv_obj_align(fHint, LV_ALIGN_TOP_RIGHT, -4, 2);

    for (int i = 0; i < 5; i++) {
        int y = 26 + i * 31;
        if (i > 0) {
            lv_obj_t* sep = lv_obj_create(_forecastModal);
            lv_obj_set_size(sep, 416, 1);
            lv_obj_set_pos(sep, 4, y - 3);
            lv_obj_set_style_bg_color(sep, COL_DIVIDER, 0);
            lv_obj_set_style_border_width(sep, 0, 0);
        }

        _fDayLbl[i] = lv_label_create(_forecastModal);
        lv_label_set_text(_fDayLbl[i], "--");
        lv_obj_set_pos(_fDayLbl[i], 4, y + 3);
        lv_obj_set_style_text_font(_fDayLbl[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_fDayLbl[i], COL_TEXT_PRI, 0);

        _fSun[i] = lv_obj_create(_forecastModal);
        lv_obj_set_size(_fSun[i], 11, 11);
        lv_obj_set_pos(_fSun[i], 115, y + 2);
        lv_obj_set_style_radius(_fSun[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(_fSun[i], COL_AMBER, 0);
        lv_obj_set_style_border_width(_fSun[i], 0, 0);

        _fCloud[i] = lv_obj_create(_forecastModal);
        lv_obj_set_size(_fCloud[i], 18, 11);
        lv_obj_set_pos(_fCloud[i], 108, y + 6);
        lv_obj_set_style_radius(_fCloud[i], 5, 0);
        lv_obj_set_style_bg_color(_fCloud[i], lv_color_hex(0xD8DEE9), 0);
        lv_obj_set_style_border_width(_fCloud[i], 0, 0);

        _fDrop[i] = lv_obj_create(_forecastModal);
        lv_obj_set_size(_fDrop[i], 4, 5);
        lv_obj_set_pos(_fDrop[i], 115, y + 18);
        lv_obj_set_style_radius(_fDrop[i], 2, 0);
        lv_obj_set_style_bg_color(_fDrop[i], COL_SKY, 0);
        lv_obj_set_style_border_width(_fDrop[i], 0, 0);

        _fCondLbl[i] = lv_label_create(_forecastModal);
        lv_label_set_text(_fCondLbl[i], "--");
        lv_obj_set_pos(_fCondLbl[i], 136, y + 3);
        lv_obj_set_style_text_font(_fCondLbl[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_fCondLbl[i], COL_TEXT_SEC, 0);

        _fRainLbl[i] = lv_label_create(_forecastModal);
        lv_label_set_text(_fRainLbl[i], "");
        lv_obj_set_pos(_fRainLbl[i], 246, y + 4);
        lv_obj_set_style_text_font(_fRainLbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_fRainLbl[i], COL_SKY, 0);

        _fTempLbl[i] = lv_label_create(_forecastModal);
        lv_label_set_text(_fTempLbl[i], "-- / --");
        lv_obj_set_pos(_fTempLbl[i], 330, y + 3);
        lv_obj_set_style_text_font(_fTempLbl[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_fTempLbl[i], COL_TEXT_PRI, 0);
    }

    _forecastSunLabel = lv_label_create(_forecastModal);
    lv_label_set_text(_forecastSunLabel, "");
    lv_obj_set_style_text_font(_forecastSunLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_forecastSunLabel, COL_AMBER, 0);
    lv_obj_set_pos(_forecastSunLabel, 4, 178);

    lv_obj_add_flag(_forecastModal, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::setActiveApp(ActiveApp app) {
    _activeApp = app;
    lv_obj_add_flag(_clockView,   app == ActiveApp::CLOCK   ? 0 : LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_spotifyView, app == ActiveApp::SPOTIFY ? 0 : LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_flightsView, app == ActiveApp::FLIGHTS ? 0 : LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_rainView, app == ActiveApp::RAIN ? 0 : LV_OBJ_FLAG_HIDDEN);
    if (app != ActiveApp::CLOCK   && _forecastModal) lv_obj_add_flag(_forecastModal, LV_OBJ_FLAG_HIDDEN);
    if (app != ActiveApp::FLIGHTS && _flDetailModal) lv_obj_add_flag(_flDetailModal, LV_OBJ_FLAG_HIDDEN);
    if (app != ActiveApp::SPOTIFY && _volBackdrop)   lv_obj_add_flag(_volBackdrop, LV_OBJ_FLAG_HIDDEN);
    if (app == ActiveApp::CLOCK)   lv_obj_clear_flag(_clockView, LV_OBJ_FLAG_HIDDEN);
    if (app == ActiveApp::SPOTIFY) lv_obj_clear_flag(_spotifyView, LV_OBJ_FLAG_HIDDEN);
    if (app == ActiveApp::SPOTIFY) lv_obj_add_flag(_dockNpLabel, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(_dockNpLabel, LV_OBJ_FLAG_HIDDEN);
    if (app == ActiveApp::FLIGHTS) lv_obj_clear_flag(_flightsView, LV_OBJ_FLAG_HIDDEN);
    if (app == ActiveApp::RAIN) lv_obj_clear_flag(_rainView, LV_OBJ_FLAG_HIDDEN);
    

    lv_obj_set_style_bg_color(_tabClock,   app == ActiveApp::CLOCK   ? COL_CARD_SOFT : COL_BG, 0);
    lv_obj_set_style_text_color(_tabClockLbl, app == ActiveApp::CLOCK ? COL_TEXT_PRI : COL_TEXT_SEC, 0);

    lv_obj_set_style_bg_color(_tabSpotify, app == ActiveApp::SPOTIFY ? COL_SPOTIFY : COL_BG, 0);
    lv_obj_set_style_text_color(_tabSpotifyLbl, app == ActiveApp::SPOTIFY ? lv_color_hex(0x000000) : COL_TEXT_SEC, 0);

    lv_obj_set_style_bg_color(_tabFlights, app == ActiveApp::FLIGHTS ? COL_RADAR : COL_BG, 0);
    lv_obj_set_style_text_color(_tabFlightsLbl, app == ActiveApp::FLIGHTS ? lv_color_hex(0x000000) : COL_TEXT_SEC, 0);

    lv_obj_set_style_bg_color(_tabRain, app == ActiveApp::RAIN ? COL_SKY : COL_BG, 0);
    lv_obj_set_style_text_color(_tabRainLbl, app == ActiveApp::RAIN ? lv_color_hex(0x000000) : COL_TEXT_SEC, 0);
    
    lv_obj_invalidate(lv_scr_act());
}

void UiManager::slideHeaderLabels(bool toAlt) {
    auto animY = [](lv_obj_t* obj, int startY, int endY) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, obj);
        lv_anim_set_values(&a, startY, endY);
        lv_anim_set_time(&a, 380);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&a, [](void* var, int32_t v) {
            lv_obj_set_y((lv_obj_t*)var, v);
        });
        lv_anim_start(&a);
    };

    if (toAlt) {
        animY(_timeLabel, 3, -24);
        animY(_dateLabel, 26, 5);
        animY(_ndqLabel, 4, -24);
        animY(_asxLabel, 26, 4);
    } else {
        animY(_dateLabel, 5, -24);
        animY(_timeLabel, 26, 3);
        animY(_asxLabel, 4, -24);
        animY(_ndqLabel, 26, 4);
    }
}

void UiManager::updateEqualiser(bool playing) {
    if (millis() - _lastEqMs < 110) return;
    _lastEqMs = millis();

    for (int i = 0; i < 4; i++) {
        int h = playing ? random(4, 17) : 4;
        lv_obj_set_height(_eqBars[i], h);
        lv_obj_set_y(_eqBars[i], 19 - h);
        lv_obj_set_style_bg_color(_eqBars[i], playing ? COL_SPOTIFY : COL_TEXT_DIM, 0);
    }
}

void UiManager::updateBacklight(const AppConfig& cfg, const WeatherData& weather) {
    uint8_t targetPct = cfg.dayBrightness;
    bool isNight = false;

    if (cfg.nightModeEnabled) {
        struct tm ti;
        if (getLocalTime(&ti, 0)) {
            int nowMin = ti.tm_hour * 60 + ti.tm_min;
            if (nowMin >= weather.sunsetMin || nowMin < weather.sunriseMin) {
                isNight = true;
            }
        }
    }

    if (millis() > _wakeBoostUntilMs) {
        targetPct = isNight ? cfg.nightBrightness : max(20, (int)(cfg.dayBrightness * 0.40f));
    }

    _currentPwm += (targetPct - _currentPwm) * 0.08f;
    float norm = _currentPwm / 100.0f;
    uint8_t duty = (uint8_t)constrain((int)roundf(norm * norm * 255.0f), 4, 255);
    ledcWrite(0, duty);
}

void UiManager::update(const AppConfig& cfg, const SpotifyState& sp, bool artUpdated,
                       const WeatherData& weather, const MarketData& market,
                       const LyricsData& lyrics, const FlightData& flights,
                       const RainData& rain, bool rainUpdated,
                       int rssi, bool apMode, const String& ipAddr) {
    // 1. Clock & Date
    struct tm ti;
    if (getLocalTime(&ti, 0)) {
        char tbuf[16], bigT[16], ampm[6] = "", dbuf[24], bigD[32];
        if (cfg.use24hClock) {
            snprintf(tbuf, sizeof(tbuf), "%02d:%02d", ti.tm_hour, ti.tm_min);
            snprintf(bigT, sizeof(bigT), "%02d:%02d", ti.tm_hour, ti.tm_min);
        } else {
            int h12 = ti.tm_hour % 12;
            if (h12 == 0) h12 = 12;
            const char* ap = ti.tm_hour >= 12 ? "PM" : "AM";
            snprintf(tbuf, sizeof(tbuf), "%d:%02d %s", h12, ti.tm_min, ap);
            snprintf(bigT, sizeof(bigT), "%d:%02d", h12, ti.tm_min);
            snprintf(ampm, sizeof(ampm), "%s", ap);
        }
        strftime(dbuf, sizeof(dbuf), "%a, %d %b", &ti);
        strftime(bigD, sizeof(bigD), "%A, %d %b", &ti);

        lv_label_set_text(_timeLabel, tbuf);
        lv_label_set_text(_dateLabel, dbuf);
        lv_label_set_text(_bigTimeLabel, bigT);
        lv_label_set_text(_bigAmPmLabel, ampm);
        lv_label_set_text(_bigDateLabel, bigD);
    }

    if (millis() - _lastSlideMs > 5000) {
        _lastSlideMs = millis();
        _showAltHeader = !_showAltHeader;
        slideHeaderLabels(_showAltHeader);
    }

    // 2. Market Ticker
    if (market.valid) {
        char gBuf[64], nBuf[64], aBuf[64];
        snprintf(gBuf, sizeof(gBuf), "%sAU %.0f %s%+.1f%%#",
                 market.goldUp ? "#1DB954 " : "#FF5555 ", market.goldPrice,
                 market.goldUp ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, market.goldPct);
        snprintf(nBuf, sizeof(nBuf), "%sNDQ %.0f %s%+.1f%%#",
                 market.nasdaqUp ? "#1DB954 " : "#FF5555 ", market.nasdaqPrice,
                 market.nasdaqUp ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, market.nasdaqPct);
        snprintf(aBuf, sizeof(aBuf), "%sASX %.0f %s%+.1f%%#",
                 market.asxUp ? "#1DB954 " : "#FF5555 ", market.asxPrice,
                 market.asxUp ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, market.asxPct);

        lv_label_set_text(_goldLabel, gBuf);
        lv_label_set_text(_ndqLabel, nBuf);
        lv_label_set_text(_asxLabel, aBuf);
    }

    // 3. Weather & Sun
    if (weather.valid) {
        updateWeatherIcon(weather.conditionText, weather.isDay);
        char wbuf[32], tBig[16], hilo[32], extra[48], sunBuf[48];
        snprintf(wbuf, sizeof(wbuf), "%s %.0f°C", weather.conditionText.c_str(), weather.tempC);
        lv_label_set_text(_weatherLabel, wbuf);

        snprintf(tBig, sizeof(tBig), "%.0f°", weather.tempC);
        snprintf(hilo, sizeof(hilo), "H: %.0f°   L: %.0f°", weather.tempMaxC, weather.tempMinC);
        snprintf(extra, sizeof(extra), "Feels %.0f°  |  Hum %d%%", weather.feelsLikeC, weather.humidity);
        auto fmtSun = [&](int mins, char* out, size_t sz) {
            int h = mins / 60, m = mins % 60;
            if (cfg.use24hClock) snprintf(out, sz, "%02d:%02d", h, m);
            else {
                int h12 = h % 12; if (h12 == 0) h12 = 12;
                snprintf(out, sz, "%d:%02d %s", h12, m, h >= 12 ? "PM" : "AM");
            }
        };
        char srStr[12], ssStr[12];
        fmtSun(weather.sunriseMin, srStr, sizeof(srStr));
        fmtSun(weather.sunsetMin,  ssStr, sizeof(ssStr));
        snprintf(sunBuf, sizeof(sunBuf), "Sunrise %s\nSunset %s", srStr, ssStr);

        lv_label_set_text(_bigCityLabel, weather.cityResolved.c_str());
        lv_label_set_text(_bigTempLabel, tBig);
        lv_label_set_text(_bigCondLabel, weather.conditionText.c_str());
        lv_label_set_text(_bigHiLoLabel, hilo);
        lv_label_set_text(_bigExtraLabel, extra);
        lv_label_set_text(_sunTimesLabel, sunBuf);

        for (int i = 0; i < 5; i++) {
            String dLabel = (i == 0) ? "Today" : (i == 1) ? "Tomorrow" : formatForecastDate(weather.forecast[i].date);
            lv_label_set_text(_fDayLbl[i], dLabel.c_str());
            lv_label_set_text(_fCondLbl[i], weather.forecast[i].condition.c_str());

            String fc = weather.forecast[i].condition;
            if (fc == "Clear" || fc == "Cloudy") lv_obj_clear_flag(_fSun[i], LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(_fSun[i], LV_OBJ_FLAG_HIDDEN);
            if (fc != "Clear") lv_obj_clear_flag(_fCloud[i], LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(_fCloud[i], LV_OBJ_FLAG_HIDDEN);
            if (fc == "Rain" || fc == "Showers" || fc == "Storm") lv_obj_clear_flag(_fDrop[i], LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(_fDrop[i], LV_OBJ_FLAG_HIDDEN);

            char rBuf[16], tBuf[24];
            snprintf(rBuf, sizeof(rBuf), "Rain %d%%", weather.forecast[i].rainChance);
            snprintf(tBuf, sizeof(tBuf), "%.0f° / %.0f°", weather.forecast[i].tempMinC, weather.forecast[i].tempMaxC);
            lv_label_set_text(_fRainLbl[i], rBuf);
            lv_label_set_text(_fTempLbl[i], tBuf);
        }
        char sbuf[80];
        snprintf(sbuf, sizeof(sbuf), "Wind: %.0f km/h   •   Sunrise: %02d:%02d   •   Sunset: %02d:%02d",
                 weather.windKmh,
                 weather.sunriseMin / 60, weather.sunriseMin % 60,
                 weather.sunsetMin / 60, weather.sunsetMin % 60);
        lv_label_set_text(_forecastSunLabel, sbuf);

        char rsBuf[48];
        snprintf(rsBuf, sizeof(rsBuf), "%.0f°C  •  %s  •  Rain %d%%",
                 weather.tempC, weather.conditionText.c_str(), weather.forecast[0].rainChance);
        lv_label_set_text(_rainStatsLbl, rsBuf);
    }

    // 4. Flights Radar View
    if (_activeApp == ActiveApp::FLIGHTS) {
        _sweepAngle = fmodf(_sweepAngle + 14.0f, 360.0f);
        float sRad = (_sweepAngle - 90.0f) * 0.01745329f;
        _flSweepPts[1].x = 98 + (lv_coord_t)(cosf(sRad) * 92.0f);
        _flSweepPts[1].y = 98 + (lv_coord_t)(sinf(sRad) * 92.0f);
        lv_line_set_points(_flSweepLine, _flSweepPts, 2);

        for (int t = 0; t < 3; t++) {
            float tRad = (_sweepAngle - (t + 1) * 9.0f - 90.0f) * 0.01745329f;
            _flTrailPts[t][1].x = 98 + (lv_coord_t)(cosf(tRad) * 92.0f);
            _flTrailPts[t][1].y = 98 + (lv_coord_t)(sinf(tRad) * 92.0f);
            lv_line_set_points(_flSweepTrail[t], _flTrailPts[t], 2);
        }
    }

    float maxKm = _radarRadiusNm * 1.852f;
    if (flights.valid) {
        _cachedFlights = flights;
        char cBuf[48];
        snprintf(cBuf, sizeof(cBuf), "RADAR  •  %d aircraft", flights.totalInRange);
        lv_label_set_text(_flCountLabel, cBuf);

        int lblX[5], lblY[5];
        int lblCount = 0;

        for (int i = 0; i < 10; i++) {
            if (i < (int)flights.aircraft.size()) {
                const auto& ac = flights.aircraft[i];
                float r = min(86.0f, (ac.distKm / maxKm) * 86.0f);
                float rad = (ac.bearingDeg - 90.0f) * 0.01745329f;
                int cx = 98 + (int)(cosf(rad) * r);
                int cy = 98 + (int)(sinf(rad) * r);
                _flBlipX[i] = cx;
                _flBlipY[i] = cy;

                lv_color_t fillCol   = (i == _flightIndex) ? COL_AMBER
                                     : (ac.isHeli ? COL_SPOTIFY : lv_color_hex(0xFF3B30));
                lv_color_t borderCol = (i == _flightIndex) ? lv_color_hex(0x8A4F00)
                                     : (ac.isHeli ? lv_color_hex(0x0B5726) : lv_color_hex(0x7F0000));

                float hRad = (ac.heading - 90.0f) * 0.01745329f;
                float cosH = cosf(hRad), sinH = sinf(hRad);
                float px = -sinH, py = cosH;

                _flPolyVisible[i] = true;
                _flPolyIsHeli[i]  = ac.isHeli;

                if (ac.isHeli) {
                    _flIconPts[i][0] = {(lv_coord_t)(cx - cosH * 5), (lv_coord_t)(cy - sinH * 5)};
                    _flIconPts[i][1] = {(lv_coord_t)(cx + cosH * 5), (lv_coord_t)(cy + sinH * 5)};
                    _flIconPts[i][2] = {(lv_coord_t)cx, (lv_coord_t)cy};
                    _flIconPts[i][3] = {(lv_coord_t)(cx + px * 5), (lv_coord_t)(cy + py * 5)};
                    _flIconPts[i][4] = {(lv_coord_t)(cx - px * 5), (lv_coord_t)(cy - py * 5)};
                    lv_line_set_points(_flIcons[i], _flIconPts[i], 5);
                    lv_obj_set_style_line_color(_flIcons[i], fillCol, 0);
                } else {
                    // Exact matching 3-point triangle for both 50% fill and 1px dark border
                    lv_point_t nose  = {(lv_coord_t)(cx + cosH * 7), (lv_coord_t)(cy + sinH * 7)};
                    lv_point_t leftW = {(lv_coord_t)(cx - cosH * 5 + px * 5), (lv_coord_t)(cy - sinH * 5 + py * 5)};
                    lv_point_t rightW= {(lv_coord_t)(cx - cosH * 5 - px * 5), (lv_coord_t)(cy - sinH * 5 - py * 5)};

                    _flPolyPts[i][0] = nose;
                    _flPolyPts[i][1] = leftW;
                    _flPolyPts[i][2] = rightW;

                    _flIconPts[i][0] = leftW;
                    _flIconPts[i][1] = nose;
                    _flIconPts[i][2] = rightW;
                    _flIconPts[i][3] = leftW;
                    lv_line_set_points(_flIcons[i], _flIconPts[i], 4);
                    lv_obj_set_style_line_color(_flIcons[i], borderCol, 0);
                }
                lv_obj_clear_flag(_flIcons[i], LV_OBJ_FLAG_HIDDEN);

                // Magenta nose pointer
                _flNosePts[i][0] = {(lv_coord_t)(cx + cosH * 7),  (lv_coord_t)(cy + sinH * 7)};
                _flNosePts[i][1] = {(lv_coord_t)(cx + cosH * 15), (lv_coord_t)(cy + sinH * 15)};
                lv_line_set_points(_flNoseLines[i], _flNosePts[i], 2);
                lv_obj_clear_flag(_flNoseLines[i], LV_OBJ_FLAG_HIDDEN);

                if (i < 5) {
                    int lx = (cx > 125) ? max(6, cx - 52) : (cx + 10);
                    int ly = max(6, min(160, cy - 10));
                    bool overlaps = false;
                    for (int k = 0; k < lblCount; k++) {
                        if (abs(lx - lblX[k]) < 50 && abs(ly - lblY[k]) < 30) {
                            overlaps = true;
                            break;
                        }
                    }
                    if (!overlaps || i == _flightIndex) {
                        char bTxt[96];
                        snprintf(bTxt, sizeof(bTxt), "#FFFFFF %s#\n#64D2FF %s#\n#FFB347 %dkm/h#",
                                 ac.callsign.c_str(), ac.altMetric.c_str(), ac.speedKmh);
                        lv_label_set_text(_flBlipLbls[i], bTxt);
                        lv_obj_set_pos(_flBlipLbls[i], lx, ly);
                        lv_obj_clear_flag(_flBlipLbls[i], LV_OBJ_FLAG_HIDDEN);
                        if (lblCount < 5) { lblX[lblCount] = lx; lblY[lblCount] = ly; lblCount++; }
                    } else {
                        lv_obj_add_flag(_flBlipLbls[i], LV_OBJ_FLAG_HIDDEN);
                    }
                }

                String left = (ac.isHeli ? "H " : "") + ac.callsign;
                char right[32];
                snprintf(right, sizeof(right), "%.1fkm | %s", ac.distKm, ac.altMetric.c_str());
                lv_label_set_text(_flRowLeft[i], left.c_str());
                lv_label_set_text(_flRowRight[i], right);
                lv_obj_set_style_border_color(_flRowBtn[i], COL_AMBER, 0);
                lv_obj_set_style_border_width(_flRowBtn[i], (i == _flightIndex) ? 1 : 0, 0);
                lv_obj_clear_flag(_flRowBtn[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                _flPolyVisible[i] = false;
                lv_obj_add_flag(_flIcons[i], LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(_flNoseLines[i], LV_OBJ_FLAG_HIDDEN);
                if (i < 5) lv_obj_add_flag(_flBlipLbls[i], LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(_flRowBtn[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    // 5. Rain Radar View
    if (rainUpdated && rain.valid) {
        _cachedRain = rain;
        lv_obj_add_flag(_rainSpinner, LV_OBJ_FLAG_HIDDEN);
    }
    if (_activeApp == ActiveApp::RAIN && _cachedRain.valid && _rainDisplayBuf) {
        uint16_t z = (_rainZoom == 8) ? 432 : (_rainZoom == 9) ? 576 : 288;
        int hx = (_cachedRain.homeX * 9) / 8;
        int hy = 98 + ((_cachedRain.homeY - 98) * 9) / 8;
        int zx = 144 + ((hx - 144) * (int)z) / 288;
        int zy = 98  + ((hy - 98)  * (int)z) / 288;
        lv_obj_set_pos(_rainHomeDot, constrain(zx, 4, 280) - 4, constrain(zy, 4, 188) - 4);
        lv_obj_clear_flag(_rainHomeDot, LV_OBJ_FLAG_HIDDEN);

    if (millis() - _lastRainAnimMs > 950) {
            _lastRainAnimMs = millis();
            int prevIdx = _rainAnimIdx;
            _rainAnimIdx = (_rainAnimIdx + 1) % RAIN_FRAMES;

            if (_cachedRain.frames[prevIdx] && _cachedRain.frames[_rainAnimIdx]) {
                _rainDsc.data     = (const uint8_t*)_cachedRain.frames[prevIdx];
                _rainNextDsc.data = (const uint8_t*)_cachedRain.frames[_rainAnimIdx];
                lv_img_set_src(_rainImg, &_rainDsc);
                lv_img_set_src(_rainImgNext, &_rainNextDsc);
                lv_obj_invalidate(_rainImg);
                lv_obj_invalidate(_rainImgNext);
                lv_label_set_text(_rainFrameLbl, _cachedRain.frameLabels[_rainAnimIdx].c_str());

                lv_anim_t a;
                lv_anim_init(&a);
                lv_anim_set_var(&a, _rainImgNext);
                lv_anim_set_values(&a, 0, 255);
                lv_anim_set_time(&a, 400);
                lv_anim_set_exec_cb(&a, [](void* var, int32_t v) {
                    lv_obj_set_style_img_opa((lv_obj_t*)var, (lv_opa_t)v, 0);
                });
                lv_anim_start(&a);
            }
        }

    struct tm ti;
        if (getLocalTime(&ti, 0)) {
            char uBuf[28];
            if (cfg.use24hClock) {
                snprintf(uBuf, sizeof(uBuf), "Updated %02d:%02d", ti.tm_hour, ti.tm_min);
            } else {
                int h12 = ti.tm_hour % 12; if (h12 == 0) h12 = 12;
                snprintf(uBuf, sizeof(uBuf), "Updated %d:%02d %s", h12, ti.tm_min, ti.tm_hour >= 12 ? "PM" : "AM");
            }
            lv_label_set_text(_rainUpdatedLbl, uBuf);
        }
    }

    //  6. wifi signal strenght bars   
    int bars = (rssi > -62) ? 4 : (rssi > -74) ? 3 : (rssi > -85) ? 2 : (rssi > -96) ? 1 : 0;
    if (apMode || rssi == 0) bars = 0;
    for (int i = 0; i < 4; i++) {
        lv_obj_set_style_bg_color(_wifiBars[i], (i < bars) ? COL_MINT : COL_TEXT_DIM, 0);
    }

    // 7. Setup / AP Banner
    String bannerMsg = apMode ? ("Wi-Fi AP: SpotifyDesk-Setup -> " + ipAddr)
                            : ("Setup: http://" + ipAddr);
    lv_label_set_text(_ipBanner, bannerMsg.c_str());
    if (apMode || !cfg.isSpotifyConfigured()) {
        lv_obj_clear_flag(_ipBanner, LV_OBJ_FLAG_HIDDEN);
    }

    // 8. Auto-Switch & Dock Now-Playing
    bool musicActive = sp.hasTrack && sp.isPlaying;
    if (musicActive) {
        _musicStoppedAtMs = 0;
        lv_obj_set_style_text_color(_dockNpLabel, COL_MINT, 0);
        if (millis() < _manualClockUntilMs) {
            if (_activeApp == ActiveApp::SPOTIFY) setActiveApp(ActiveApp::CLOCK);
            uint32_t rem = (_manualClockUntilMs - millis() + 999) / 1000;
            String np = String(LV_SYMBOL_AUDIO) + " " + sp.title + " (" + String(rem) + "s)";
            lv_label_set_text(_dockNpLabel, np.c_str());
        } else {
            String np = String(LV_SYMBOL_AUDIO) + " " + sp.title;
            lv_label_set_text(_dockNpLabel, np.c_str());
            if (_activeApp == ActiveApp::CLOCK && !_userPinnedApp) setActiveApp(ActiveApp::SPOTIFY);
        }
    } else {
        lv_obj_set_style_text_color(_dockNpLabel, COL_TEXT_PRI, 0);
        String np = sp.hasTrack ? (String(LV_SYMBOL_PAUSE) + " " + sp.title) : "";
        lv_label_set_text(_dockNpLabel, np.c_str());

    if (_activeApp == ActiveApp::SPOTIFY) {
            if (_musicStoppedAtMs == 0) _musicStoppedAtMs = millis();
            uint32_t timeoutMs = _userPinnedApp ? IDLE_RETURN_MS : 120000UL;
            if (millis() - _musicStoppedAtMs > timeoutMs) {
                _userPinnedApp = false;
                setActiveApp(ActiveApp::CLOCK);
            }
        } else {
            _musicStoppedAtMs = 0;
        }
    }

    // 8.1 Auto-return from Flights / Rain / Home after 10 mins of no touch with countdown label
    uint32_t remSec = 0;
    if (_activeApp == ActiveApp::SPOTIFY && !musicActive && _musicStoppedAtMs > 0) {
        uint32_t limit = _userPinnedApp ? IDLE_RETURN_MS : 120000UL;
        if (millis() - _musicStoppedAtMs < limit) remSec = (limit - (millis() - _musicStoppedAtMs) + 999) / 1000;
    } else if ((_activeApp == ActiveApp::FLIGHTS || _activeApp == ActiveApp::RAIN) && _lastTouchMs > 0) {
        if (millis() - _lastTouchMs < IDLE_RETURN_MS) remSec = (IDLE_RETURN_MS - (millis() - _lastTouchMs) + 999) / 1000;
    }

    if ((_activeApp == ActiveApp::FLIGHTS || _activeApp == ActiveApp::RAIN) &&
        _lastTouchMs > 0 && (millis() - _lastTouchMs >= IDLE_RETURN_MS )) {
        _userPinnedApp = false;
        setActiveApp(ActiveApp::CLOCK);
    }

    if (remSec > 0) {
        char rBuf[16];
        snprintf(rBuf, sizeof(rBuf), "%lu:%02lu", (unsigned long)(remSec / 60), (unsigned long)(remSec % 60));
        lv_label_set_text(_idleTimerLbl, rBuf);
        lv_obj_clear_flag(_idleTimerLbl, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(_idleTimerLbl, LV_OBJ_FLAG_HIDDEN);
    }
    
    
    // 9. Spotify Track Info & Synced Lyrics
    // rate limit counter text for Spotify API if exceeded
    if (sp.rateLimitSec > 0) {
            if (sp.rateLimitSec != _cdLastRaw) {
                _cdLastRaw = sp.rateLimitSec;
                _cdBaseMs  = millis();
            }
            uint32_t elapsed = (millis() - _cdBaseMs) / 1000;
            uint32_t rem = (sp.rateLimitSec > elapsed) ? (sp.rateLimitSec - elapsed) : 0;

            _lastTrackId = "__COOLDOWN__";
            lv_label_set_text(_titleLabel, "Spotify Cooldown");
            lv_obj_set_style_text_color(_titleLabel, COL_RED, 0);
            char cdBuf[40];
            snprintf(cdBuf, sizeof(cdBuf), "Rate limited - retry in %lum %02lus",
                    (unsigned long)(rem / 60), (unsigned long)(rem % 60));
            lv_label_set_text(_artistLabel, cdBuf);
        } else {
            _cdLastRaw = 0;
            lv_obj_set_style_text_color(_titleLabel, COL_TEXT_PRI, 0);
        }
    // end rate limit handling

    if (sp.hasTrack) {
        if (sp.trackId != _lastTrackId) {
            _lastTrackId = sp.trackId;
            _lastLyric = "";
            // add white space to track and artist name
            String tClean = cleanText(sp.title);
            if (lv_txt_get_width(tClean.c_str(), tClean.length(), &lv_font_montserrat_22, 0, LV_TEXT_FLAG_NONE) > 264) {
                tClean += "   ";
            }
            lv_label_set_text(_titleLabel, tClean.c_str());

            String aClean = cleanText(sp.artist);
            if (lv_txt_get_width(aClean.c_str(), aClean.length(), &lv_font_montserrat_14, 0, LV_TEXT_FLAG_NONE) > 264) {
                aClean += "   ";
            }
            lv_label_set_text(_artistLabel, aClean.c_str());

            lv_label_set_text(_lyricLabel, "");
            lv_label_set_text(_totalLabel, fmtMs(sp.durationMs).c_str());
        }
        lv_label_set_text(_deviceLabel, sp.deviceName.c_str());
        _supportsVolume = sp.supportsVolume;
        
        // volume and modal label
        if (sp.volumePct >= 0 && millis() > _volIgnoreSyncUntilMs) {
            _cachedVol = sp.volumePct;
            bool muted = (_cachedVol == 0);
            lv_obj_set_style_bg_color(_volMuteBtn, muted ? COL_RED : COL_CARD_SOFT, 0);
            lv_obj_set_style_bg_color(_volBtn, muted ? COL_RED : COL_CARD_SOFT, 0);
            lv_label_set_text(_volMuteLbl, muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);

            char vBuf[16];
            snprintf(vBuf, sizeof(vBuf), "%s %d%%", muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX, sp.volumePct);
            lv_label_set_text(_volBtnLbl, vBuf);
            snprintf(vBuf, sizeof(vBuf), "%d%%", sp.volumePct);
            lv_label_set_text(_volValLbl, vBuf);
        }
        
        // auto close volume modal
        if (_volCloseAtMs > 0 && millis() > _volCloseAtMs) {
            _volCloseAtMs = 0;
            lv_obj_add_flag(_volBackdrop, LV_OBJ_FLAG_HIDDEN);
        }

        if (artUpdated) {
            lv_img_set_src(_artImg, &_artDsc);
            lv_obj_invalidate(_artImg);
        }

        uint32_t estProg = sp.progressMs;
        if (sp.isPlaying && sp.fetchedAtMs > 0) {
            estProg += (millis() - sp.fetchedAtMs);
            if (estProg > sp.durationMs) estProg = sp.durationMs;
        }
        lv_label_set_text(_elapsedLabel, fmtMs(estProg).c_str());
        if (sp.durationMs > 0) {
            lv_bar_set_value(_progressBar, (int32_t)((estProg * 1000ULL) / sp.durationMs), LV_ANIM_OFF);
        }

        String curLyric = (lyrics.trackId == sp.trackId) ? LyricsClient::getLineAt(lyrics, estProg) : "";
        if (curLyric != _lastLyric) {
            _lastLyric = curLyric;
            lv_label_set_text(_lyricLabel, cleanText(curLyric).c_str());
        }
    }

    if (sp.isPlaying != _lastPlaying) {
        _lastPlaying = sp.isPlaying;
        lv_label_set_text(_lblPlay, sp.isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }

    if (sp.shuffleState != _lastShuffle || sp.smartShuffle != _lastSmartShuffle) {
        _lastShuffle = sp.shuffleState;
        _lastSmartShuffle = sp.smartShuffle;
        lv_obj_set_style_text_color(_lblShuffle,
            sp.shuffleState ? (sp.smartShuffle ? COL_MINT : COL_SPOTIFY) : COL_TEXT_SEC, 0);
        lv_obj_set_style_border_color(_btnShuffle, COL_MINT, 0);
        lv_obj_set_style_border_width(_btnShuffle, sp.smartShuffle ? 2 : 0, 0);
        if (sp.smartShuffle) lv_obj_clear_flag(_smartBadge, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(_smartBadge, LV_OBJ_FLAG_HIDDEN);
    }

    updateEqualiser(sp.isPlaying);
    updateBacklight(cfg, weather);
}

UiCommand UiManager::popCommand() {
    UiCommand c = _pendingCmd;
    _pendingCmd = UiCommand::NONE;
    return c;
}

void UiManager::notifyUserTouch() {
    _lastTouchMs = millis();
    _wakeBoostUntilMs = millis() + 15000;
    if (_activeApp == ActiveApp::CLOCK && _manualClockUntilMs > 0) {
        _manualClockUntilMs = millis() + 10000;
    }
}

void UiManager::onBtnEvent(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    lv_obj_t* target = lv_event_get_target(e);
    UiCommand cmd = (UiCommand)(intptr_t)lv_obj_get_user_data(target);

    self->_pendingCmd = cmd;
    self->notifyUserTouch();
    if (self->_haptic) {
        HapticPattern p = HapticPattern::CLICK;  // default for every other button
        if (cmd == UiCommand::TOGGLE_SHUFFLE)    p = HapticPattern::TOGGLE;
        else if (cmd == UiCommand::NEXT)         p = HapticPattern::PULSE;
        self->_haptic->trigger(p);
    }
}

void UiManager::onHeaderTap(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);

    if (lv_obj_has_flag(self->_ipBanner, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(self->_ipBanner, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(self->_ipBanner, LV_OBJ_FLAG_HIDDEN);
    }
}

void UiManager::onTabClock(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::PULSE);
    self->_userPinnedApp = false;
    self->_manualClockUntilMs = millis() + 10000;
    self->setActiveApp(ActiveApp::CLOCK);
}

void UiManager::onTabSpotify(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    self->_manualClockUntilMs = 0;
    self->_musicStoppedAtMs = 0;
    self->_userPinnedApp = true;
    self->setActiveApp(ActiveApp::SPOTIFY);
}

void UiManager::onTabFlights(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::PULSE);
    self->_manualClockUntilMs = 0;
    self->_userPinnedApp = true;
    self->setActiveApp(ActiveApp::FLIGHTS);
}

void UiManager::onRadiusToggle(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::TOGGLE);

    const char* txt = "18km";
    if (self->_radarRadiusNm == 10)       { self->_radarRadiusNm = 25;  txt = "46km"; }
    else if (self->_radarRadiusNm == 25)  { self->_radarRadiusNm = 50;  txt = "92km"; }
    else if (self->_radarRadiusNm == 50)  { self->_radarRadiusNm = 100; txt = "185km"; }
    else                                  { self->_radarRadiusNm = 10;  txt = "18km"; }

    lv_label_set_text(self->_flRadiusBtnLbl, txt);
    lv_label_set_text(self->_flRadAxisLbl, txt);
    self->_radarRefresh = true;
}

void UiManager::onFlightRowTap(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    int idx = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::CLICK);

    if (idx >= 0 && idx < (int)self->_cachedFlights.aircraft.size()) {
        self->_flightIndex = idx;
        const auto& ac = self->_cachedFlights.aircraft[idx];
        String title = ac.callsign + (ac.isHeli ? "  [HELI]" : "  [PLANE]");
        lv_label_set_text(self->_flDetCallsign, title.c_str());

        String sub = (ac.desc.isEmpty() ? ac.type : ac.desc) + "  •  Reg: " + ac.reg;
        lv_label_set_text(self->_flDetSub, sub.c_str());

        String owner = ac.owner.isEmpty() ? "Operator: Unknown" : ("Operator: " + ac.owner);
        lv_label_set_text(self->_flDetOwner, owner.c_str());

        char st[140];
        snprintf(st, sizeof(st), "Dist: %.1f km %s  •  Sqk: %s\nAlt: %s (%s)\nSpd: %d km/h  •  Hdg: %03d°",
                ac.distKm, ac.bearing.c_str(), ac.squawk.c_str(),
                ac.altMetric.c_str(), ac.altImperial.c_str(), ac.speedKmh, ac.heading);
        lv_label_set_text(self->_flDetStats, st);
        lv_obj_clear_flag(self->_flDetailModal, LV_OBJ_FLAG_HIDDEN);
    }
}

void UiManager::onRadarTap(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (!self->_flScope || self->_cachedFlights.aircraft.empty()) return;

    lv_indev_t* indev = lv_indev_get_next(NULL);
    if (!indev) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    lv_area_t area;
    lv_obj_get_coords(self->_flScope, &area);
    int rx = pt.x - area.x1;
    int ry = pt.y - area.y1;

    int bestIdx = -1;
    int bestDistSq = 26 * 26;
    for (int i = 0; i < (int)self->_cachedFlights.aircraft.size() && i < 10; i++) {
        int dx = rx - self->_flBlipX[i];
        int dy = ry - self->_flBlipY[i];
        int d2 = dx * dx + dy * dy;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestIdx = i;
        }
    }

if (bestIdx >= 0) {
        if (self->_haptic) self->_haptic->trigger(HapticPattern::CLICK);
        self->_flightIndex = bestIdx;
        for (int i = 0; i < 10; i++) {
            if (self->_flRowBtn[i]) {
                lv_obj_set_style_border_color(self->_flRowBtn[i], COL_AMBER, 0);
                lv_obj_set_style_border_width(self->_flRowBtn[i], (i == bestIdx) ? 1 : 0, 0);
            }
            if (self->_flIcons[i] && i < (int)self->_cachedFlights.aircraft.size()) {
                bool isH = self->_cachedFlights.aircraft[i].isHeli;
                lv_obj_set_style_line_color(self->_flIcons[i], (i == bestIdx) ? COL_AMBER : (isH ? COL_SPOTIFY : lv_color_hex(0xFF3B30)), 0);
                lv_obj_invalidate(self->_flScope);
            }
        }
        if (self->_flRowBtn[bestIdx]) {
            lv_obj_scroll_to_view(self->_flRowBtn[bestIdx], LV_ANIM_ON);
        }
    }
}

void UiManager::onRadarDraw(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    lv_draw_ctx_t* draw_ctx = lv_event_get_draw_ctx(e);
    if (!draw_ctx || !self->_flScope) return;

    lv_area_t area;
    lv_obj_get_coords(self->_flScope, &area);

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = LV_OPA_50;

    for (int i = 0; i < 10; i++) {
        if (!self->_flPolyVisible[i] || self->_flPolyIsHeli[i]) continue;
        dsc.bg_color = (i == self->_flightIndex) ? COL_AMBER : lv_color_hex(0xFF3B30);
        lv_point_t pts[3];
        for (int k = 0; k < 3; k++) {
            pts[k].x = area.x1 + 1 + self->_flPolyPts[i][k].x;
            pts[k].y = area.y1 + 1 + self->_flPolyPts[i][k].y;
        }
        lv_draw_polygon(draw_ctx, &dsc, pts, 3);
    }
}

void UiManager::onCloseFlightDetail(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    lv_obj_add_flag(self->_flDetailModal, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::onWeatherTap(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    lv_obj_clear_flag(self->_forecastModal, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::onCloseForecast(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    lv_obj_add_flag(self->_forecastModal, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::updateWeatherIcon(const String& cond, bool isDay) {
    bool showSun   = (cond == "Clear" || cond == "Cloudy");
    bool showCloud = (cond != "Clear");
    bool showRain  = (cond == "Rain" || cond == "Showers" || cond == "Storm");

    if (showSun) {
        lv_obj_set_style_bg_color(_wSun, isDay ? COL_AMBER : lv_color_hex(0xE2E8F0), 0);
        lv_obj_clear_flag(_wSun, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(_wSun, LV_OBJ_FLAG_HIDDEN);
    }

    if (showCloud) {
        lv_color_t cCol = (cond == "Storm") ? lv_color_hex(0x7B8499) : lv_color_hex(0xD8DEE9);
        lv_obj_set_style_bg_color(_wCloud1, cCol, 0);
        lv_obj_set_style_bg_color(_wCloud2, cCol, 0);
        lv_obj_clear_flag(_wCloud1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_wCloud2, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(_wCloud1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(_wCloud2, LV_OBJ_FLAG_HIDDEN);
    }

    if (showRain) {
        lv_color_t dCol = (cond == "Storm") ? COL_AMBER : COL_SKY;
        lv_obj_set_style_bg_color(_wDrop1, dCol, 0);
        lv_obj_set_style_bg_color(_wDrop2, dCol, 0);
        lv_obj_clear_flag(_wDrop1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_wDrop2, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(_wDrop1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(_wDrop2, LV_OBJ_FLAG_HIDDEN);
    }
}

void UiManager::onTabRain(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    self->_manualClockUntilMs = 0;
    self->_userPinnedApp = true;
    self->setActiveApp(ActiveApp::RAIN);
}

void UiManager::onRainRefresh(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::CLICK);
    lv_label_set_text(self->_rainFrameLbl, "Refreshing...");
    self->_rainRefresh = true;
    lv_obj_clear_flag(self->_rainSpinner, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::onRainRange(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::TOGGLE);

    uint16_t z = 288;
    if (self->_rainZoom == 7) {
        self->_rainZoom = 8;
        lv_label_set_text(self->_rainRangeLbl, "185km Range");
        z = 432;
    } else if (self->_rainZoom == 8) {
        self->_rainZoom = 9;
        lv_label_set_text(self->_rainRangeLbl, "140km Range");
        z = 576;
    } else {
        self->_rainZoom = 7;
        lv_label_set_text(self->_rainRangeLbl, "280km Range");
        z = 288;
    }
    lv_img_set_zoom(self->_rainImg, z);
    lv_img_set_zoom(self->_rainImgNext, z);
}

void UiManager::onVolOpen(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    self->_volCloseAtMs = millis() + 6000;

    if (self->_supportsVolume) {
        lv_label_set_text(self->_volHintLbl, "Tap outside to close");
        lv_obj_set_style_text_color(self->_volHintLbl, COL_TEXT_DIM, 0);
    } else {
        lv_label_set_text(self->_volHintLbl, "Controlled on device only");
        lv_obj_set_style_text_color(self->_volHintLbl, COL_AMBER, 0);
    }

    lv_obj_clear_flag(self->_volBackdrop, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::onVolClose(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    if (lv_event_get_target(e) != self->_volBackdrop) return;
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::SOFT);
    self->_volCloseAtMs = 0;
    lv_obj_add_flag(self->_volBackdrop, LV_OBJ_FLAG_HIDDEN);
}

void UiManager::onVolStep(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::CLICK);
    self->_volCloseAtMs = millis() + 8000;
    self->_volIgnoreSyncUntilMs = millis() + 2500;

    self->_cachedVol = constrain(self->_cachedVol + delta, 0, 100);
    if (self->_cachedVol > 0) self->_preMuteVol = self->_cachedVol;

    char vBuf[16];
    snprintf(vBuf, sizeof(vBuf), "%d%%", self->_cachedVol);
    lv_label_set_text(self->_volValLbl, vBuf);
    bool muted = (self->_cachedVol == 0);
    lv_obj_set_style_bg_color(self->_volMuteBtn, muted ? lv_color_hex(0xFF3B30) : COL_CARD_SOFT, 0);
    lv_label_set_text(self->_volMuteLbl, muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_bg_color(self->_volBtn, muted ? lv_color_hex(0xFF3B30) : COL_CARD_SOFT, 0);
    snprintf(vBuf, sizeof(vBuf), "%s %d%%", muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX, self->_cachedVol);
    lv_label_set_text(self->_volBtnLbl, vBuf);

    self->_pendingVol = self->_cachedVol;
    self->_pendingCmd = UiCommand::VOL_SET;
}

void UiManager::onVolMute(lv_event_t* e) {
    UiManager* self = (UiManager*)lv_event_get_user_data(e);
    self->notifyUserTouch();
    if (self->_haptic) self->_haptic->trigger(HapticPattern::TOGGLE);
    self->_volCloseAtMs = millis() + 8000;
    self->_volIgnoreSyncUntilMs = millis() + 2500;

    if (self->_cachedVol > 0) {
        self->_preMuteVol = self->_cachedVol;
        self->_cachedVol = 0;
    } else {
        self->_cachedVol = (self->_preMuteVol > 0) ? self->_preMuteVol : 50;
    }

    char vBuf[16];
    snprintf(vBuf, sizeof(vBuf), "%d%%", self->_cachedVol);
    lv_label_set_text(self->_volValLbl, vBuf);
    bool muted = (self->_cachedVol == 0);
    lv_obj_set_style_bg_color(self->_volMuteBtn, muted ? lv_color_hex(0xFF3B30) : COL_CARD_SOFT, 0);
    lv_label_set_text(self->_volMuteLbl, muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_bg_color(self->_volBtn, muted ? lv_color_hex(0xFF3B30) : COL_CARD_SOFT, 0);
    snprintf(vBuf, sizeof(vBuf), "%s %d%%", muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX, self->_cachedVol);
    lv_label_set_text(self->_volBtnLbl, vBuf);

    self->_pendingVol = self->_cachedVol;
    self->_pendingCmd = UiCommand::VOL_SET;
}