/* EA2OY fork - station identity checks (callsign / locator). GPLv3. Original code. */
#include "station_id.h"

#include <stddef.h>

static bool in_range(char c, char lo, char hi)
{
    if (c >= 'a' && c <= 'z') { c = (char)(c - 'a' + 'A'); }
    return c >= lo && c <= hi;
}

bool Station_CallValid(const char* call)
{
    if (call == NULL) { return false; }
    int n = 0;
    bool letter = false, digit = false;
    for (; call[n] != '\0'; n++) {
        const char c = call[n];
        if (n >= 10) { return false; }
        if (c >= 'A' && c <= 'Z')      { letter = true; }
        else if (c >= '0' && c <= '9') { digit = true; }
        else if (c != '/')             { return false; }
    }
    return n >= 3 && letter && digit && call[0] != '/' && call[n - 1] != '/';
}

bool Station_GridValid(const char* grid)
{
    if (grid == NULL) { return false; }
    int n = 0;
    while (n < 7 && grid[n] != '\0') { n++; }
    if (n != 4 && n != 6) { return false; }
    return in_range(grid[0], 'A', 'R') && in_range(grid[1], 'A', 'R') &&
           in_range(grid[2], '0', '9') && in_range(grid[3], '0', '9') &&
           (n == 4 || (in_range(grid[4], 'A', 'X') && in_range(grid[5], 'A', 'X')));
}

void Station_TrimField(char* buf, int max_len)
{
    int last = max_len;
    while (last > 0 && (buf[last - 1] == ' ' || buf[last - 1] == '\0')) { last--; }
    for (int i = 0; i < last; i++) {
        if (buf[i] == '\0') { buf[i] = ' '; }
    }
    buf[last] = '\0';
}
