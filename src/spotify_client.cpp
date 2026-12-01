#include "spotify_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <TJpg_Decoder.h>
#include <mbedtls/base64.h>

static uint16_t* s_decodeTarget = nullptr;
static bool tjpgCallback(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
    if (!s_decodeTarget) return false;
    for (int16_t j = 0; j < h; j++) {
        int16_t dy = y + j;
        if (dy < 0 || dy >= ART_SIZE) continue;
        for (int16_t i = 0; i < w; i++) {
            int16_t dx = x + i;
            if (dx < 0 || dx >= ART_SIZE) continue;
            s_decodeTarget[dy * ART_SIZE + dx] = bitmap[j * w + i];
        }
    }
    return true;
}

static String base64Encode(const String& in) {
    size_t outLen = 0;
    size_t bufLen = ((in.length() + 2) / 3) * 4 + 4;
    unsigned char* out = (unsigned char*)malloc(bufLen);
    if (!out) return "";
    mbedtls_base64_encode(out, bufLen, &outLen, (const unsigned char*)in.c_str(), in.length());
    out[outLen] = '\0';
    String res((char*)out);
    free(out);
    return res;
}

void SpotifyClient::begin(uint16_t* artPsramBuf) {
    _artBuf = artPsramBuf;
    _jpgBuf = (uint8_t*)ps_malloc(180  * 1024);
    TJpgDec.setJpgScale(4); // 640x640 -> 160x160
    TJpgDec.setSwapBytes(false);
    TJpgDec.setCallback(tjpgCallback);
}

bool SpotifyClient::refreshAccessToken(const String& clientId, const String& clientSecret, const String& refreshToken) {
    if (clientId.isEmpty() || clientSecret.isEmpty() || refreshToken.isEmpty()) return false;

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, "https://accounts.spotify.com/api/token")) return false;

    String auth = base64Encode(clientId + ":" + clientSecret);
    http.addHeader("Authorization", "Basic " + auth);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String body = "grant_type=refresh_token&refresh_token=" + refreshToken;
    int code = http.POST(body);
    if (code != 200) {
        Serial.printf("[SP] Token refresh HTTP %d\n", code);
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, payload) || !doc["access_token"].is<String>()) return false;

    _accessToken = doc["access_token"].as<String>();
    uint32_t expiresIn = doc["expires_in"] | 3600;
    _tokenExpiryMs = millis() + (expiresIn - 120) * 1000UL;
    return true;
}

bool SpotifyClient::exchangeAuthCode(const String& clientId, const String& clientSecret, const String& code,
                                     const String& redirectUri, String& outRefreshToken) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, "https://accounts.spotify.com/api/token")) return false;

    String auth = base64Encode(clientId + ":" + clientSecret);
    http.addHeader("Authorization", "Basic " + auth);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String body = "grant_type=authorization_code&code=" + code + "&redirect_uri=" + redirectUri;
    int httpCode = http.POST(body);
    if (httpCode != 200) {
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, payload) || !doc["refresh_token"].is<String>()) return false;

    outRefreshToken = doc["refresh_token"].as<String>();
    _accessToken = doc["access_token"].as<String>();
    uint32_t expiresIn = doc["expires_in"] | 3600;
    _tokenExpiryMs = millis() + (expiresIn - 120) * 1000UL;
    return true;
}

bool SpotifyClient::ensureToken(const String& id, const String& sec, const String& ref) {
    if (_accessToken.isEmpty() || millis() > _tokenExpiryMs) {
        return refreshAccessToken(id, sec, ref);
    }
    return true;
}

bool SpotifyClient::fetchPlayback(const String& clientId, const String& clientSecret, const String& refreshToken,
                                  SpotifyState& state, bool& artChanged) {
    artChanged = false;
    if (millis() < _rateLimitUntilMs) {
        state.rateLimitSec = rateLimitRemainingSec();
        return false;
    }
    if (!ensureToken(clientId, clientSecret, refreshToken)) {
        state.connected = false;
        return false;
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, "https://api.spotify.com/v1/me/player")) return false;
    http.addHeader("Authorization", "Bearer " + _accessToken);

    const char* hdrs[] = {"Retry-After"}; http.collectHeaders(hdrs, 1);
    int code = http.GET();
    if (code == 401) {
        http.end();
        _accessToken = "";
        return false;
    }
    if (code == 204) {
        http.end();
        state.connected = true;
        state.hasTrack = false;
        state.isPlaying = false;
        state.rateLimitSec = 0;
        return true;
    }
    if (code == 429) {
        int retrySec = http.header("Retry-After").toInt();
        if (retrySec <= 0) retrySec = 15;
        Serial.printf("[SP] Rate limited (429), backing off %ds\n", retrySec);
        _rateLimitUntilMs = millis() + (uint32_t)retrySec * 1000UL;
        state.rateLimitSec = rateLimitRemainingSec();
        http.end();
        return false;
    }
    if (code != 200) {
        Serial.printf("[SP] Player HTTP %d\n", code);
        http.end();
        state.rateLimitSec = 0;
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument filter;
    filter["is_playing"] = true;
    filter["progress_ms"] = true;
    filter["shuffle_state"] = true;
    filter["smart_shuffle"] = true;
    filter["device"]["name"] = true;
    filter["item"]["id"] = true;
    filter["item"]["name"] = true;
    filter["item"]["duration_ms"] = true;
    filter["item"]["artists"][0]["name"] = true;
    filter["item"]["artists"][1]["name"] = true;
    filter["item"]["album"]["images"][0]["url"] = true;
    filter["item"]["album"]["images"][1]["url"] = true;
    filter["device"]["volume_percent"] = true;
    filter["device"]["supports_volume"] = true;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
    if (err) {
        Serial.printf("[SP] JSON err: %s (len=%u)\n", err.c_str(), (unsigned)payload.length());
        return false;
    }

    state.connected    = true;
    state.isPlaying    = doc["is_playing"] | false;
    state.progressMs   = doc["progress_ms"] | 0;
    state.shuffleState = doc["shuffle_state"] | false;
    state.smartShuffle = doc["smart_shuffle"] | false;
    state.deviceName   = doc["device"]["name"] | "Spotify";
    state.volumePct      = doc["device"]["volume_percent"] | -1;
    state.supportsVolume = doc["device"]["supports_volume"] | false;
    state.fetchedAtMs  = millis();

    if (doc["item"].isNull()) {
        state.hasTrack = false;
        return true;
    }

    state.hasTrack   = true;
    state.trackId    = doc["item"]["id"] | "";
    state.title      = doc["item"]["name"] | "Unknown Track";
    state.durationMs = doc["item"]["duration_ms"] | 0;

    String a0 = doc["item"]["artists"][0]["name"] | "";
    String a1 = doc["item"]["artists"][1]["name"] | "";
    state.artist = a1.isEmpty() ? a0 : (a0 + ", " + a1);

    String newArtUrl = doc["item"]["album"]["images"][0]["url"] | "";
    if (newArtUrl.isEmpty()) newArtUrl = doc["item"]["album"]["images"][1]["url"] | "";
    state.artUrl = newArtUrl;

    if (!newArtUrl.isEmpty() && newArtUrl != _lastArtId) {
        if (downloadAndDecodeArt(newArtUrl)) {
            _lastArtId = newArtUrl;
            artChanged = true;
        }
    }
    return true;
}

bool SpotifyClient::downloadAndDecodeArt(const String& url) {
    if (!_jpgBuf || !_artBuf) return false;
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, url)) return false;

    int code = http.GET();
    if (code != 200) { http.end(); return false; }

    int totalLen = http.getSize();
    WiFiClient* stream = http.getStreamPtr();
    size_t readBytes = 0;
    uint32_t start = millis();
    while (readBytes < 180 * 1024 && (millis() - start < 5000)) {
        size_t avail = stream->available();
        if (avail) {
            int r = stream->readBytes(_jpgBuf + readBytes, min(avail, (size_t)(180 * 1024) - readBytes));
            readBytes += r;
            if (totalLen > 0 && readBytes >= (size_t)totalLen) break;
        } else {
            if (!http.connected()) break;
            delay(4);
        }
    }
    http.end();
    if (readBytes < 100) return false;

    memset(_artBuf, 0, ART_SIZE * ART_SIZE * sizeof(uint16_t));
    s_decodeTarget = _artBuf;
    TJpgDec.setJpgScale(4);
    TJpgDec.setCallback(tjpgCallback);
    JRESULT res = TJpgDec.drawJpg(0, 0, _jpgBuf, readBytes);
    s_decodeTarget = nullptr;
    return (res == JDR_OK);
}

bool SpotifyClient::sendPlayerCmd(const char* method, const String& endpoint) {
    if (_accessToken.isEmpty()) return false;
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, "https://api.spotify.com/v1/me/player/" + endpoint)) return false;
    http.addHeader("Authorization", "Bearer " + _accessToken);
    http.addHeader("Content-Length", "0");

    int code = http.sendRequest(method, "");
    http.end();
    return (code >= 200 && code < 300);
}

bool SpotifyClient::togglePlayPause(bool currentlyPlaying) {
    return sendPlayerCmd("PUT", currentlyPlaying ? "pause" : "play");
}

bool SpotifyClient::nextTrack() {
    return sendPlayerCmd("POST", "next");
}

bool SpotifyClient::prevTrack() {
    return sendPlayerCmd("POST", "previous");
}

bool SpotifyClient::setShuffle(bool enable) {
    return sendPlayerCmd("PUT", String("shuffle?state=") + (enable ? "true" : "false"));
}

bool SpotifyClient::setVolume(int pct) {
    pct = constrain(pct, 0, 100);
    return sendPlayerCmd("PUT", "volume?volume_percent=" + String(pct));
}