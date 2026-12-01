#include "market_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

bool MarketClient::fetchSymbol(const char* symbol, float& price, float& pct, bool& isUp) {
    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    http.setTimeout(8000);
    String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") + symbol + "?interval=1d&range=1d";
    if (!http.begin(client, url)) return false;
    http.addHeader("User-Agent", "Mozilla/5.0");

    int code = http.GET();
    if (code != 200) {
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();

    JsonDocument filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;

    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::Filter(filter))) return false;

    JsonVariant meta = doc["chart"]["result"][0]["meta"];
    if (meta.isNull()) return false;

    price = meta["regularMarketPrice"].as<float>();
    float prev = meta["chartPreviousClose"].as<float>();
    isUp = (price >= prev);
    pct = (prev > 0.0f) ? (((price - prev) / prev) * 100.0f) : 0.0f;
    return price > 0.0f;
}

bool MarketClient::update(MarketData& out) {
    bool ok1 = fetchSymbol("GC=F", out.goldPrice, out.goldPct, out.goldUp);
    bool ok2 = fetchSymbol("%5EIXIC", out.nasdaqPrice, out.nasdaqPct, out.nasdaqUp);
    bool ok3 = fetchSymbol("%5EAXJO", out.asxPrice, out.asxPct, out.asxUp);
    if (ok1 || ok2 || ok3) {
        out.valid = true;
        return true;
    }
    return false;
}