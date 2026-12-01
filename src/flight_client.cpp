#include "flight_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <algorithm>

static float deg2rad(float d) { return d * 0.0174532925f; }

float FlightClient::calcDistKm(float lat1, float lon1, float lat2, float lon2) {
    float dLat = deg2rad(lat2 - lat1);
    float dLon = deg2rad(lon2 - lon1);
    float a = sinf(dLat / 2) * sinf(dLat / 2) +
              cosf(deg2rad(lat1)) * cosf(deg2rad(lat2)) * sinf(dLon / 2) * sinf(dLon / 2);
    return 6371.0f * 2.0f * atan2f(sqrtf(a), sqrtf(1.0f - a));
}

float FlightClient::calcBearingDeg(float lat1, float lon1, float lat2, float lon2) {
    float dLon = deg2rad(lon2 - lon1);
    float y = sinf(dLon) * cosf(deg2rad(lat2));
    float x = cosf(deg2rad(lat1)) * sinf(deg2rad(lat2)) -
              sinf(deg2rad(lat1)) * cosf(deg2rad(lat2)) * cosf(dLon);
    return fmodf((atan2f(y, x) * 57.2957795f) + 360.0f, 360.0f);
}

String FlightClient::bearingToCompass(float deg) {
    const char* dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return String(dirs[((int)((deg + 22.5f) / 45.0f)) & 7]);
}

bool FlightClient::update(float homeLat, float homeLon, uint8_t radiusNm, FlightData& out) {
    if (homeLat == 0.0f && homeLon == 0.0f) return false;

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(6000);

    String url = "https://opendata.adsb.fi/api/v2/lat/" + String(homeLat, 4) +
                "/lon/" + String(homeLon, 4) + "/dist/" + String(radiusNm);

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
    filter["aircraft"][0]["flight"] = true;
    filter["aircraft"][0]["r"] = true;
    filter["aircraft"][0]["t"] = true;
    filter["aircraft"][0]["desc"] = true;
    filter["aircraft"][0]["ownOp"] = true;
    filter["aircraft"][0]["category"] = true;
    filter["aircraft"][0]["squawk"] = true;
    filter["aircraft"][0]["alt_baro"] = true;
    filter["aircraft"][0]["gs"] = true;
    filter["aircraft"][0]["track"] = true;
    filter["aircraft"][0]["true_heading"] = true;
    filter["aircraft"][0]["lat"] = true;
    filter["aircraft"][0]["lon"] = true;

    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::Filter(filter))) return false;

    JsonArray arr = doc["aircraft"].as<JsonArray>();
    std::vector<AircraftInfo> list;
    for (JsonObject a : arr) {
        if (a["lat"].isNull() || a["lon"].isNull()) continue;
        AircraftInfo info;
        info.callsign = a["flight"] | "";
        info.callsign.trim();
        if (info.callsign.isEmpty()) info.callsign = a["r"] | "UNKNOWN";
        info.reg    = a["r"] | "--";
        info.type   = a["t"] | "--";
        info.desc   = a["desc"] | "";
        info.owner  = a["ownOp"] | "";
        info.squawk = a["squawk"] | "--";

        String cat = a["category"] | "";
        String dUp = info.desc; dUp.toUpperCase();
        info.isHeli = (cat == "A7") || (dUp.indexOf("HELI") >= 0) ||
                      (dUp.indexOf("ROBINSON") >= 0) || (dUp.indexOf("BELL ") >= 0) ||
                      (dUp.indexOf("SIKORSKY") >= 0) || (dUp.indexOf("EUROCOPTER") >= 0);

        if (a["alt_baro"].is<const char*>()) {
            info.altMetric   = a["alt_baro"].as<String>();
            info.altImperial = info.altMetric;
        } else if (!a["alt_baro"].isNull()) {
            int ft = a["alt_baro"].as<int>();
            int m  = (int)roundf(ft * 0.3048f);
            info.altMetric   = String(m) + " m";
            info.altImperial = String(ft) + " ft";
        } else {
            info.altMetric   = "-- m";
            info.altImperial = "-- ft";
        }

        float kts = a["gs"].isNull() ? 0.0f : a["gs"].as<float>();
        info.speedKmh = (int)roundf(kts * 1.852f);
        float trk = a["track"].isNull() ? (a["true_heading"] | 0.0f) : a["track"].as<float>();
        info.heading = ((int)roundf(trk) + 360) % 360;
        float alat      = a["lat"].as<float>();
        float alon      = a["lon"].as<float>();
        info.distKm     = calcDistKm(homeLat, homeLon, alat, alon);
        info.bearingDeg = calcBearingDeg(homeLat, homeLon, alat, alon);
        info.bearing    = bearingToCompass(info.bearingDeg);
        list.push_back(info);
    }

    std::sort(list.begin(), list.end(), [](const AircraftInfo& a, const AircraftInfo& b) {
        return a.distKm < b.distKm;
    });

    out.totalInRange = (int)list.size();
    if (list.size() > 10) list.resize(10);
    out.aircraft = list;
    out.valid = true;
    return true;
}