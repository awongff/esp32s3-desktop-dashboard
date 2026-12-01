#pragma once
#include <Arduino.h>

#define ART_SIZE 160

struct SpotifyState {
    bool connected = false;
    bool hasTrack = false;
    bool isPlaying = false;
    bool shuffleState = false;
    bool smartShuffle = false;
    bool supportsVolume = false;
    int volumePct = -1;
    
    String trackId;
    String title;
    String artist;
    String deviceName;
    String artUrl;

    uint32_t progressMs = 0;
    uint32_t durationMs = 0;
    uint32_t fetchedAtMs = 0;
    uint32_t rateLimitSec = 0;
};

class SpotifyClient {
public:
    void begin(uint16_t* artPsramBuf);
    bool refreshAccessToken(const String& clientId, const String& clientSecret, const String& refreshToken);
    bool exchangeAuthCode(const String& clientId, const String& clientSecret, const String& code,
                          const String& redirectUri, String& outRefreshToken);

    bool fetchPlayback(const String& clientId, const String& clientSecret, const String& refreshToken,
                       SpotifyState& state, bool& artChanged);

    bool togglePlayPause(bool currentlyPlaying);
    bool nextTrack();
    bool prevTrack();
    bool setShuffle(bool enable);
    bool setVolume(int pct);

    uint32_t rateLimitRemainingSec() const {
        if (millis() >= _rateLimitUntilMs) return 0;
        return (_rateLimitUntilMs - millis() + 999) / 1000;
    }

private:
    String _accessToken;
    uint32_t _tokenExpiryMs = 0;
    uint32_t _rateLimitUntilMs = 0;
    String _lastArtId;

    uint8_t* _jpgBuf = nullptr;
    uint16_t* _artBuf = nullptr;

    bool ensureToken(const String& id, const String& sec, const String& ref);
    bool sendPlayerCmd(const char* method, const String& endpoint);
    bool downloadAndDecodeArt(const String& url);
};