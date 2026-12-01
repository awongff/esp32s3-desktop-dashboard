#pragma once
#include <Arduino.h>

struct MarketData {
    bool valid = false;
    float goldPrice = 0.0f;
    float goldPct = 0.0f;
    bool goldUp = true;
    float nasdaqPrice = 0.0f;
    float nasdaqPct = 0.0f;
    bool nasdaqUp = true;
    float asxPrice = 0.0f;
    float asxPct = 0.0f;
    bool asxUp = true;
};

class MarketClient {
public:
    bool update(MarketData& out);
private:
    bool fetchSymbol(const char* symbol, float& price, float& pct, bool& isUp);
};