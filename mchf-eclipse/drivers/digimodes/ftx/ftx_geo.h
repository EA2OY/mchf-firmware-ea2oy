/* EA2OY fork - Maidenhead locator distance & bearing (pure float, no double). GPLv3. */
#ifndef FTX_GEO_H
#define FTX_GEO_H

#include <stdbool.h>
#include <stdint.h>

/* Converts a 4-char (e.g. "IN83") or 6-char (e.g. "IN83ab") Maidenhead locator
 * to center latitude [-90..+90] deg and longitude [-180..+180] deg.
 * Returns false if grid is NULL or syntactically invalid. */
bool Ftx_GridToLatLon(const char* grid, float* lat_deg, float* lon_deg);

/* Computes great-circle distance in km (spherical Earth R = 6371.0f km) and
 * initial azimuth bearing in degrees [0, 360) from (lat1, lon1) to (lat2, lon2). */
void Ftx_GeoDistanceBearing(float lat1_deg, float lon1_deg,
                            float lat2_deg, float lon2_deg,
                            float* dist_km_out, float* bearing_deg_out);

/* Convenience helper: computes rounded great-circle distance (km) and azimuth
 * bearing (0..359 deg) between two 4/6-char Maidenhead locators.
 * Returns false if either locator is invalid. */
bool Ftx_GridDistanceBearing(const char* my_grid, const char* dx_grid,
                             uint32_t* dist_km_out, uint16_t* bearing_deg_out);

#endif
