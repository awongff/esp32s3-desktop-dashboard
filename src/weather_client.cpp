#include "weather_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

static String urlEncode(const String& s) {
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

bool WeatherClient::parseLatLon(const String& input, float& lat, float& lon) {
    int comma = input.indexOf(',');
    if (comma < 0) return false;
    String s1 = input.substring(0, comma); s1.trim();
    String s2 = input.substring(comma + 1); s2.trim();
    if (s1.isEmpty() || s2.isEmpty()) return false;
    if (!(isdigit(s1[0]) || s1[0] == '-')) return false;
    if (!(isdigit(s2[0]) || s2[0] == '-')) return false;
    lat = s1.toFloat();
    lon = s2.toFloat();
    return (lat != 0.0f || lon != 0.0f);
}

bool WeatherClient::geocode(const String& city, float& lat, float& lon, String& resolvedName) {
    String query = city;
    int comma = query.indexOf(',');
    if (comma > 0) query = query.substring(0, comma);
    query.trim();

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    String url = "https://geocoding-api.open-meteo.com/v1/search?name=" + urlEncode(query) + "&count=1&language=en&format=json";
    if (!http.begin(client, url)) return false;
    int code = http.GET();
    if (code != 200) { http.end(); return false; }

    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, payload) || !doc["results"][0]) return false;

    lat = doc["results"][0]["latitude"].as<float>();
    lon = doc["results"][0]["longitude"].as<float>();
    resolvedName = doc["results"][0]["name"].as<String>();
    return true;
}

int WeatherClient::parseIsoTimeToMinutes(const String& iso) {
    int tIdx = iso.indexOf('T');
    if (tIdx < 0 || iso.length() < (unsigned)(tIdx + 6)) return -1;
    int hh = iso.substring(tIdx + 1, tIdx + 3).toInt();
    int mm = iso.substring(tIdx + 4, tIdx + 6).toInt();
    return hh * 60 + mm;
}

String WeatherClient::mapWmoCode(int code) {
    if (code == 0) return "Clear";
    if (code <= 3) return "Cloudy";
    if (code <= 48) return "Fog";
    if (code <= 67) return "Rain";
    if (code <= 77) return "Snow";
    if (code <= 82) return "Showers";
    if (code >= 95) return "Storm";
    return "Cloudy";
}

bool WeatherClient::update(const String& cityOrCoords, const String& tzPosix, WeatherData& out) {
    String input = cityOrCoords;
    input.trim();
    if (input.isEmpty()) input = "Brisbane";

    if (!_hasCoords || _cachedInput != input) {
        if (parseLatLon(input, _lat, _lon)) {
            _resolvedName = "Local";
            _hasCoords = true;
            _cachedInput = input;
        } else {
            if (!geocode(input, _lat, _lon, _resolvedName)) return false;
            _hasCoords = true;
            _cachedInput = input;
        }
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(_lat, 4) +
                 "&longitude=" + String(_lon, 4) +
                 "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day"
                 "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
                 "&timezone=auto&forecast_days=5";

    if (!http.begin(client, url)) return false;
    int code = http.GET();
    if (code != 200) { http.end(); return false; }

    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, payload)) return false;

    out.cityResolved  = _resolvedName;
    out.tempC         = doc["current"]["temperature_2m"].as<float>();
    out.feelsLikeC    = doc["current"]["apparent_temperature"].as<float>();
    out.humidity      = doc["current"]["relative_humidity_2m"].as<int>();
    out.windKmh       = doc["current"]["wind_speed_10m"].as<float>();
    out.weatherCode   = doc["current"]["weather_code"].as<int>();
    out.isDay         = doc["current"]["is_day"].as<int>() == 1;
    out.tempMaxC      = doc["daily"]["temperature_2m_max"][0].as<float>();
    out.tempMinC      = doc["daily"]["temperature_2m_min"][0].as<float>();
    out.conditionText = mapWmoCode(out.weatherCode);
    out.utcOffsetSec  = doc["utc_offset_seconds"].as<int>();

    for (int i = 0; i < 5; i++) {
        out.forecast[i].date       = doc["daily"]["time"][i].as<String>();
        out.forecast[i].condition  = mapWmoCode(doc["daily"]["weather_code"][i].as<int>());
        out.forecast[i].tempMaxC   = doc["daily"]["temperature_2m_max"][i].as<float>();
        out.forecast[i].tempMinC   = doc["daily"]["temperature_2m_min"][i].as<float>();
        out.forecast[i].rainChance = doc["daily"]["precipitation_probability_max"][i].as<int>();
    }

    int sr = parseIsoTimeToMinutes(doc["daily"]["sunrise"][0].as<String>());
    int ss = parseIsoTimeToMinutes(doc["daily"]["sunset"][0].as<String>());
    if (sr >= 0) out.sunriseMin = sr;
    if (ss >= 0) out.sunsetMin  = ss;

    if (tzPosix == "AUTO" || tzPosix.isEmpty()) {
        configTime(out.utcOffsetSec, 0, "pool.ntp.org", "time.nist.gov");
    } else {
        configTzTime(tzPosix.c_str(), "pool.ntp.org", "time.nist.gov");
    }

    out.valid = true;
    return true;
}