#include "lyrics_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

static String urlEnc(const String& s) {
    String out;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += c;
        else if (c == ' ') out += "%20";
        else {
            char buf[4];
            snprintf(buf, sizeof(buf), "%%%02X", (uint8_t)c);
            out += buf;
        }
    }
    return out;
}

bool LyricsClient::fetch(const String& trackId, const String& artist, const String& title, LyricsData& out) {
    out.trackId = trackId;
    out.hasSynced = false;
    out.lines.clear();

    if (artist.isEmpty() || title.isEmpty()) return false;

    String mainArtist = artist;
    int comma = mainArtist.indexOf(',');
    if (comma > 0) mainArtist = mainArtist.substring(0, comma);
    mainArtist.trim();

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);

    String url = "https://lrclib.net/api/get?artist_name=" + urlEnc(mainArtist) +
                 "&track_name=" + urlEnc(title);
    if (!http.begin(client, url)) return false;
    http.addHeader("User-Agent", "SpotifyDesk/1.0");

    int code = http.GET();
    if (code != 200) {
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument filter;
    filter["syncedLyrics"] = true;

    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::Filter(filter)) || doc["syncedLyrics"].isNull()) {
        return false;
    }

    String lrc = doc["syncedLyrics"].as<String>();
    if (lrc.isEmpty()) return false;

    parseLrc(lrc, out.lines);
    out.hasSynced = !out.lines.empty();
    return out.hasSynced;
}

void LyricsClient::parseLrc(const String& lrc, std::vector<LyricLine>& lines) {
    int pos = 0;
    
    while (pos < (int)lrc.length() && lines.size() < 160) {
        int nl = lrc.indexOf('\n', pos);
        if (nl < 0) nl = lrc.length();
        String line = lrc.substring(pos, nl);
        pos = nl + 1;

        if (line.length() > 9 && line[0] == '[') {
            int rb = line.indexOf(']');
            int colon = line.indexOf(':');
            if (rb > 4 && colon > 0 && colon < rb) {
                uint32_t mins = line.substring(1, colon).toInt();
                float secs = line.substring(colon + 1, rb).toFloat();
                uint32_t ms = mins * 60000UL + (uint32_t)(secs * 1000.0f);
                String txt = line.substring(rb + 1);
                int lt;
                while ((lt = txt.indexOf('<')) >= 0) {
                    int gt = txt.indexOf('>', lt);
                    if (gt > lt) txt.remove(lt, gt - lt + 1);
                    else break;
                }
                txt.trim();
                if (!txt.isEmpty()) {
                    lines.push_back({ms, txt});
                }
            }
        }
    }
}

String LyricsClient::getLineAt(const LyricsData& data, uint32_t posMs) {
    if (!data.hasSynced || data.lines.empty()) return "";
    String active = "";
    for (const auto& l : data.lines) {
        if (l.timeMs <= posMs + 300) {
            active = l.text;
        } else {
            break;
        }
    }
    return active;
}