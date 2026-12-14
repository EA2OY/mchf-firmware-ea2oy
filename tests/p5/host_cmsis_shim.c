/* C version of arm_bitreversal_32 (the firmware uses arm_bitreversal2.S, same behaviour):
 * swaps the 8 byte elements at the byte offsets listed (in pairs) in the table. EA2OY P5. */
#include <stdint.h>
#include <string.h>
void arm_bitreversal_32(uint32_t* pSrc, const uint16_t bitRevLen, const uint16_t* pBitRevTab)
{
    uint8_t* base = (uint8_t*)pSrc;
    for (unsigned i = 0; i + 1 < (unsigned)bitRevLen + 1u && i < bitRevLen; i += 2)
    {
        uint8_t* a = base + pBitRevTab[i];
        uint8_t* b = base + pBitRevTab[i + 1];
        uint8_t t[8];
        memcpy(t, a, 8);
        memcpy(a, b, 8);
        memcpy(b, t, 8);
    }
}
