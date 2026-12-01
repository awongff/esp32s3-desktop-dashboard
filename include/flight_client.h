#pragma once
#include <Arduino.h>
#include <vector>

struct AircraftInfo {
    String callsign;
    String reg;
    String type;
    String desc;
    String owner;
    String squawk;
    bool isHeli = false;
    String altMetric;
    String altImperial;
    int speedKmh = 0;
    int heading = 0;
    float distKm = 0.0f;
    float bearingDeg = 0.0f;
    String bearing;
};

struct FlightData {
    bool valid = false;
    int totalInRange = 0;
    std::vector<AircraftInfo> aircraft;
};

class FlightClient {
public:
    bool update(float homeLat, float homeLon, uint8_t radiusNm, FlightData& out);
private:
    float calcDistKm(float lat1, float lon1, float lat2, float lon2);
    float calcBearingDeg(float lat1, float lon1, float lat2, float lon2);
    String bearingToCompass(float deg);
};