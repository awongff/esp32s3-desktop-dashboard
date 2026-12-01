#include "rain_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <PNGdec.h>
#include <math.h>

static PNG* s_png = nullptr;
static uint16_t* s_rainTarget = nullptr;
static bool s_rainOverlay = false;
static int s_rainYCrop = 0;

static int pngDrawCb(PNGDRAW* pDraw) {
    if (!s_rainTarget) return 0;
    int dy = pDraw->y - s_rainYCrop;
    if (dy < 0 || dy >= RAIN_H) return 1;

    uint16_t line[256];
    s_png->getLineAsRGB565(pDraw, line, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
    uint16_t* dst = &s_rainTarget[dy * RAIN_W];
    int w = min(pDraw->iWidth, RAIN_W);

    if (!s_rainOverlay) {
        for (int x = 0; x < w; x++) {
            uint16_t p = line[x];
            uint16_t r = ((p >> 11) & 0x1F) >> 2;
            uint16_t g = ((p >> 5)  & 0x3F) >> 2;
            uint16_t b = (p & 0x1F) >> 2;
            dst[x] = (r << 11) | (g << 5) | b;
        }
    } else {
        for (int x = 0; x < w; x++) {
            if (line[x] != 0x0000) {
                dst[x] = line[x];
            }
        }
    }
    return 1;
}

void RainClient::begin() {
    if (!s_png) s_png = (PNG*)ps_malloc(sizeof(PNG));
    _baseMap = (uint16_t*)ps_malloc(RAIN_W * RAIN_H * sizeof(uint16_t));
    _pngBuf  = (uint8_t*)ps_malloc(100 * 1024);
    if (!s_png) {
        s_png = (PNG*)ps_malloc(sizeof(PNG));
        if (s_png) memset(s_png, 0, sizeof(PNG));
    }
}

bool RainClient::downloadPng(WiFiClientSecure& client, HTTPClient& http, const String& url, size_t& outLen) {
    outLen = 0;
    if (!_pngBuf) return false;

    http.setReuse(true);
    http.setTimeout(8000);
    if (!http.begin(client, url)) return false;
    http.addHeader("User-Agent", "SpotifyDeskESP32/1.0 (https://github.com/espressif)");

    int code = http.GET();
    if (code != 200) {
        Serial.printf("[RAIN] HTTP %d for %s\n", code, url.c_str());
        http.end();
        return false;
    }

    int total = http.getSize();
    WiFiClient* stream = http.getStreamPtr();
    size_t got = 0;
    uint32_t t0 = millis();
    while (got < 100 * 1024 && (millis() - t0 < 5000)) {
        size_t avail = stream->available();
        if (avail) {
            got += stream->readBytes(_pngBuf + got, min(avail, (size_t)(100 * 1024) - got));
            if (total > 0 && got >= (size_t)total) break;
        } else {
            if (!http.connected()) break;
            delay(4);
        }
    }
    http.end();
    outLen = got;
    return (got > 100);
}

bool RainClient::decodeTile(const uint8_t* pngData, size_t len, uint16_t* targetBuf, bool overlay) {
    s_rainTarget = targetBuf;
    s_rainOverlay = overlay;
    s_rainYCrop = _yCrop;

    if (!s_png) return false;
        int rc = s_png->openRAM((uint8_t*)pngData, (int)len, pngDrawCb);
        if (rc != PNG_SUCCESS) {
            Serial.printf("[RAIN] PNG decode err %d\n", rc);
            s_rainTarget = nullptr;
            return false;
    }
    s_png->decode(NULL, 0);
    s_png->close();
    s_rainTarget = nullptr;
    return true;
}

bool RainClient::update(float lat, float lon, uint8_t zoom, RainData& out) {
    if (!_baseMap || !_pngBuf || (lat == 0.0f && lon == 0.0f)) return false;

    const int z = 7;
    const float n = 128.0f;
    float xf = ((lon + 180.0f) / 360.0f) * n;
    int tileX = (int)floorf(xf);
    int pxX = (int)((xf - tileX) * 256.0f);

    float latRad = lat * 0.0174532925f;
    float yf = (1.0f - logf(tanf(latRad) + 1.0f / cosf(latRad)) / 3.14159265f) / 2.0f * n;
    int tileY = (int)floorf(yf);
    int pxY = (int)((yf - tileY) * 256.0f);

    _yCrop = constrain(pxY - (RAIN_H / 2), 0, 256 - RAIN_H);
    out.homeX = constrain(pxX, 4, RAIN_W - 5);
    out.homeY = constrain(pxY - _yCrop, 4, RAIN_H - 5);

    if (tileX != _cachedTileX || tileY != _cachedTileY || z != _cachedZoom) {
        WiFiClientSecure mapClient;
        mapClient.setInsecure();
        HTTPClient mapHttp;
        size_t len = 0;
        String mapUrl = "https://tile.openstreetmap.org/" + String(z) + "/" + String(tileX) + "/" + String(tileY) + ".png";
        if (downloadPng(mapClient, mapHttp, mapUrl, len) && decodeTile(_pngBuf, len, _baseMap, false)) {
            _cachedTileX = tileX;
            _cachedTileY = tileY;
            _cachedZoom  = z;
        } else {
            Serial.println("[RAIN] Base map failed, drawing fallback grid");
            memset(_baseMap, 0, RAIN_W * RAIN_H * sizeof(uint16_t));
            for (int y = 0; y < RAIN_H; y++) {
                for (int x = 0; x < RAIN_W; x++) {
                    if (x % 32 == 0 || y % 32 == 0) _baseMap[y * RAIN_W + x] = 0x18E3;
                }
            }
        }
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, "https://api.rainviewer.com/public/weather-maps.json")) return false;
    int code = http.GET();
    if (code != 200) {
        Serial.printf("[RAIN] RainViewer API HTTP %d\n", code);
        http.end();
        return false;
    }
    String payload = http.getString();
    http.end();

    JsonDocument filter;
    filter["host"] = true;
    filter["radar"]["past"][0]["path"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::Filter(filter))) return false;

    String host = doc["host"] | "https://tilecache.rainviewer.com";
    JsonArray past = doc["radar"]["past"].as<JsonArray>();
    int total = (int)past.size();
    if (total < RAIN_FRAMES) return false;

    WiFiClientSecure tileClient;
    tileClient.setInsecure();
    HTTPClient tileHttp;

    for (int f = 0; f < RAIN_FRAMES; f++) {
        if (!out.frames[f]) continue;
        memcpy(out.frames[f], _baseMap, RAIN_W * RAIN_H * sizeof(uint16_t));

        String path = past[total - RAIN_FRAMES + f]["path"] | "";
        if (!path.isEmpty()) {
            String tileUrl = host + path + "/256/" + String(z) + "/" + String(tileX) + "/" + String(tileY) + "/2/1_1.png";
            size_t len = 0;
            if (downloadPng(tileClient, tileHttp, tileUrl, len)) {
                bool ok = decodeTile(_pngBuf, len, out.frames[f], true);
                Serial.printf("[RAIN] Frame %d: %u bytes, decode=%d\n", f, (unsigned)len, ok);
            }
        }
    }

    out.valid = true;
    return true;
}