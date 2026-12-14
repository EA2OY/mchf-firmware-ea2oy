/* EA2OY fork - Maidenhead locator distance & bearing (pure float, no double). GPLv3. */
#include "ftx_geo.h"
#include <math.h>
#include <string.h>

static char up_ascii(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

bool Ftx_GridToLatLon(const char* grid, float* lat_deg, float* lon_deg)
{
    if (!grid) {
        return false;
    }
    size_t len = strlen(grid);
    if (len != 4u && len != 6u) {
        return false;
    }

    char c0 = up_ascii(grid[0]);
    char c1 = up_ascii(grid[1]);
    char c2 = grid[2];
    char c3 = grid[3];

    if (c0 < 'A' || c0 > 'R' || c1 < 'A' || c1 > 'R') {
        return false;
    }
    if (c2 < '0' || c2 > '9' || c3 < '0' || c3 > '9') {
        return false;
    }

    float lon = (float)(c0 - 'A') * 20.0f - 180.0f + (float)(c2 - '0') * 2.0f;
    float lat = (float)(c1 - 'A') * 10.0f - 90.0f + (float)(c3 - '0') * 1.0f;

    if (len == 6u) {
        char c4 = up_ascii(grid[4]);
        char c5 = up_ascii(grid[5]);
        if (c4 < 'A' || c4 > 'X' || c5 < 'A' || c5 > 'X') {
            return false;
        }
        lon += ((float)(c4 - 'A') + 0.5f) * (2.0f / 24.0f);
        lat += ((float)(c5 - 'A') + 0.5f) * (1.0f / 24.0f);
    } else {
        lon += 1.0f;
        lat += 0.5f;
    }

    if (lat_deg) {
        *lat_deg = lat;
    }
    if (lon_deg) {
        *lon_deg = lon;
    }
    return true;
}

void Ftx_GeoDistanceBearing(float lat1_deg, float lon1_deg,
                            float lat2_deg, float lon2_deg,
                            float* dist_km_out, float* bearing_deg_out)
{
    static const float DEG2RAD = 0.0174532925f;
    static const float RAD2DEG = 57.2957795f;
    static const float EARTH_R_KM = 6371.0f;

    float phi1 = lat1_deg * DEG2RAD;
    float phi2 = lat2_deg * DEG2RAD;
    float dphi = (lat2_deg - lat1_deg) * DEG2RAD;
    float dlam = (lon2_deg - lon1_deg) * DEG2RAD;

    float s_dphi = sinf(0.5f * dphi);
    float s_dlam = sinf(0.5f * dlam);
    float a = s_dphi * s_dphi + cosf(phi1) * cosf(phi2) * s_dlam * s_dlam;
    if (a < 0.0f) {
        a = 0.0f;
    } else if (a > 1.0f) {
        a = 1.0f;
    }
    float c = 2.0f * atan2f(sqrtf(a), sqrtf(1.0f - a));
    float dist = EARTH_R_KM * c;

    float y = sinf(dlam) * cosf(phi2);
    float x = cosf(phi1) * sinf(phi2) - sinf(phi1) * cosf(phi2) * cosf(dlam);
    float brg = atan2f(y, x) * RAD2DEG;
    if (brg < 0.0f) {
        brg += 360.0f;
    }
    if (brg >= 360.0f) {
        brg -= 360.0f;
    }

    if (dist_km_out) {
        *dist_km_out = dist;
    }
    if (bearing_deg_out) {
        *bearing_deg_out = brg;
    }
}

bool Ftx_GridDistanceBearing(const char* my_grid, const char* dx_grid,
                             uint32_t* dist_km_out, uint16_t* bearing_deg_out)
{
    float lat1 = 0.0f, lon1 = 0.0f;
    float lat2 = 0.0f, lon2 = 0.0f;
    if (!Ftx_GridToLatLon(my_grid, &lat1, &lon1) ||
        !Ftx_GridToLatLon(dx_grid, &lat2, &lon2)) {
        return false;
    }

    float dist_f = 0.0f;
    float brg_f = 0.0f;
    Ftx_GeoDistanceBearing(lat1, lon1, lat2, lon2, &dist_f, &brg_f);

    if (dist_km_out) {
        *dist_km_out = (uint32_t)(dist_f + 0.5f);
    }
    if (bearing_deg_out) {
        uint32_t b = (uint32_t)(brg_f + 0.5f);
        if (b >= 360u) {
            b -= 360u;
        }
        *bearing_deg_out = (uint16_t)b;
    }
    return true;
}
