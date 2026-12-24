/* EA2OY fork - station identity checks (callsign / locator). GPLv3. Original code.
 * The firmware ships with both empty: nothing that identifies the station is transmitted until they are set. */
#ifndef STATION_ID_H
#define STATION_ID_H

#include <stdbool.h>

/* 3..10 characters, A-Z 0-9 and '/', with at least one letter and one digit, no '/' at either end. */
bool Station_CallValid(const char* call);

/* Maidenhead locator of exactly 4 or 6 characters (IN83 / IN83lh), any case. */
bool Station_GridValid(const char* grid);

/* In place: inner blanks/NULs become spaces, trailing ones are removed. buf holds max_len + 1 bytes. */
void Station_TrimField(char* buf, int max_len);

#endif
