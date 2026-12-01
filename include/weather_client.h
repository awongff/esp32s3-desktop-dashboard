#pragma once
#include <Arduino.h>

struct ForecastDay {
    String date;
    String condition;
    float tempMaxC = 0.0f;
    float tempMinC = 0.0f;
    int rainChance = 0;
};

struct WeatherData {
    bool valid = false;
    float tempC = 0.0f;
    float tempMaxC = 0.0f;
    float tempMinC = 0.0f;
    float windKmh = 0.0f;
    float feelsLikeC = 0.0f;
    int humidity = 0;
    int weatherCode = 0;
    bool isDay = true;
    String conditionText = "--";
    String cityResolved = "";
    int utcOffsetSec = 36000;
    int sunriseMin = 360;
    int sunsetMin  = 1140;
    ForecastDay forecast[5];
};

class WeatherClient {
public:
    bool update(const String& cityOrCoords, const String& tzPosix, WeatherData& out);
    float lat() const { return _hasCoords ? _lat : 51.5069f; }
    float lon() const { return _hasCoords ? _lon : -0.1243f; }
private:
    String _cachedInput;
    float _lat = 0.0f;
    float _lon = 0.0f;
    String _resolvedName;
    bool _hasCoords = false;

    bool parseLatLon(const String& input, float& lat, float& lon);
    bool geocode(const String& city, float& lat, float& lon, String& resolvedName);
    String mapWmoCode(int code);
    int parseIsoTimeToMinutes(const String& iso);
};