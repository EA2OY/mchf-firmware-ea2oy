/* EA2OY P9: host unit test for common/digitext.c (ISR-safe SPSC ring buffer). */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../../mchf-eclipse/drivers/digimodes/common/digitext.h"

static int check_eq(const char* got, int len, const char* exp)
{
    int elen = (int)strlen(exp);
    if (len != elen || memcmp(got, exp, (size_t)elen) != 0)
    {
        printf("FAIL: got len=%d '%.*s', expected len=%d '%s'\n", len, len, got, elen, exp);
        return 0;
    }
    return 1;
}

int main(void)
{
    char buf[DIGITEXT_SIZE + 32];
    int ok = 1;

    DigiText_Clear();

    /* 1. Empty read */
    if (DigiText_Get(buf, sizeof(buf)) != 0) { printf("FAIL: expected empty\n"); ok = 0; }

    /* 2. Basic Put/Get and partial reads */
    const char* msg = "CQ DE EA2OY K\n";
    for (const char* p = msg; *p; p++) { DigiText_Put(*p); }
    int n1 = DigiText_Get(buf, 5);
    ok &= check_eq(buf, n1, "CQ DE");
    int n2 = DigiText_Get(buf, sizeof(buf));
    ok &= check_eq(buf, n2, " EA2OY K\n");
    if (DigiText_Get(buf, sizeof(buf)) != 0) { printf("FAIL: expected drained\n"); ok = 0; }

    /* 3. Wrap-around without overflow (10 rounds of 200 chars = 2000 chars) */
    for (int round = 0; round < 10; round++)
    {
        char in[200];
        for (int i = 0; i < 200; i++)
        {
            in[i] = (char)('A' + ((round + i) % 26));
            DigiText_Put(in[i]);
        }
        int got = DigiText_Get(buf, sizeof(buf));
        if (got != 200 || memcmp(buf, in, 200) != 0)
        {
            printf("FAIL: wrap round %d got=%d\n", round, got);
            ok = 0;
        }
    }
    if (DigiText_Dropped() != 0) { printf("FAIL: unexpected drops %u\n", (unsigned)DigiText_Dropped()); ok = 0; }

    /* 4. Overflow: write 650 chars without reading -> oldest dropped, newest 511 intact */
    for (int i = 0; i < 650; i++)
    {
        DigiText_Put((char)('0' + (i % 10)));
    }
    int got_ov = DigiText_Get(buf, sizeof(buf));
    if (got_ov != DIGITEXT_SIZE - 1)
    {
        printf("FAIL: overflow got %d, expected %d\n", got_ov, DIGITEXT_SIZE - 1);
        ok = 0;
    }
    for (int i = 0; i < got_ov; i++)
    {
        int orig_idx = 650 - (DIGITEXT_SIZE - 1) + i;
        char exp = (char)('0' + (orig_idx % 10));
        if (buf[i] != exp)
        {
            printf("FAIL: overflow mismatch at %d: got '%c' exp '%c'\n", i, buf[i], exp);
            ok = 0;
            break;
        }
    }
    if (DigiText_Dropped() == 0) { printf("FAIL: expected non-zero dropped count\n"); ok = 0; }

    /* 5. Clear */
    DigiText_Put('X');
    DigiText_Put('Y');
    DigiText_Clear();
    if (DigiText_Get(buf, sizeof(buf)) != 0) { printf("FAIL: clear did not empty ring\n"); ok = 0; }

    /* 6. Status channel: FIFO, signed int16_t, overflow */
    uint8_t code = 0;
    int16_t val = 0;
    while (DigiText_GetStatus(&code, &val)) {}
    DigiText_PutStatus(1, -123);
    DigiText_PutStatus(2, 4567);
    if (!DigiText_GetStatus(&code, &val) || code != 1 || val != -123) { printf("FAIL: status 1\n"); ok = 0; }
    if (!DigiText_GetStatus(&code, &val) || code != 2 || val != 4567) { printf("FAIL: status 2\n"); ok = 0; }
    if (DigiText_GetStatus(&code, &val) != 0) { printf("FAIL: status should be empty\n"); ok = 0; }

    for (int i = 0; i < 25; i++) { DigiText_PutStatus((uint8_t)i, (int16_t)(i - 10)); }
    int scnt = 0;
    int first_val = 999;
    while (DigiText_GetStatus(&code, &val))
    {
        if (scnt == 0) { first_val = val; }
        scnt++;
    }
    if (scnt != DIGITEXT_STATUS_SIZE - 1 || first_val != (25 - (DIGITEXT_STATUS_SIZE - 1) - 10))
    {
        printf("FAIL: status overflow scnt=%d first_val=%d\n", scnt, first_val);
        ok = 0;
    }

    printf("DIGITEXT RESULT: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
