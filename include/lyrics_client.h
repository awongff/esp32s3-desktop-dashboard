#pragma once
#include <Arduino.h>
#include <vector>

struct LyricLine {
    uint32_t timeMs;
    String text;
};

struct LyricsData {
    String trackId;
    bool hasSynced = false;
    std::vector<LyricLine> lines;
};

class LyricsClient {
public:
    bool fetch(const String& trackId, const String& artist, const String& title, LyricsData& out);
    static String getLineAt(const LyricsData& data, uint32_t posMs);

private:
    void parseLrc(const String& lrc, std::vector<LyricLine>& lines);
};