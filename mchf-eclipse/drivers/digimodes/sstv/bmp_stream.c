/* EA2OY fork - streaming BMP writer. GPLv3. */
#include "bmp_stream.h"

static void put32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static int out(Bmp_Stream_t* b, const void* d, uint32_t n)
{
    if (b->err) { return b->err; }
    if (b->wr(b->ctx, d, n) != (int)n) { b->err = -1; }
    return b->err;
}

static void header(Bmp_Stream_t* b, uint8_t* h, uint32_t height)
{
    uint32_t img = b->rowbytes * height;
    uint32_t i;
    for (i = 0; i < 54u; i++) { h[i] = 0u; }
    h[0] = 'B'; h[1] = 'M';
    put32(h + 2, 54u + img);
    put32(h + 10, 54u);
    put32(h + 14, 40u);
    put32(h + 18, b->w);
    put32(h + 22, (uint32_t)(-(int32_t)height));   /* negative: rows are stored top-down */
    h[26] = 1u; h[28] = 24u;
    put32(h + 34, img);
    put32(h + 38, 2835u); put32(h + 42, 2835u);
}

int Bmp_Begin(Bmp_Stream_t* b, Bmp_WriteFn wr, Bmp_SeekFn sk, void* ctx, uint32_t width, uint32_t height)
{
    uint8_t h[54];
    b->wr = wr; b->sk = sk; b->ctx = ctx; b->w = width; b->h = height; b->rows = 0u; b->err = 0;
    b->rowbytes = (width * 3u + 3u) & ~3u;
    header(b, h, height);
    return out(b, h, 54u);
}

static int emit_row(Bmp_Stream_t* b, const uint16_t* r565, const uint8_t* r8)
{
    uint32_t x = 0u, pad = b->rowbytes - b->w * 3u;
    if (b->h && b->rows >= b->h) { return 0; }
    while (x < b->w) {
        uint32_t k = 0u;
        while (x < b->w && k + 3u <= sizeof(b->buf)) {
            uint8_t r, g, bl;
            if (r565) {
                uint16_t p = r565[x];
                r = (uint8_t)(((p >> 11) << 3) | (p >> 13));
                g = (uint8_t)((((p >> 5) & 63u) << 2) | ((p >> 9) & 3u));
                bl = (uint8_t)(((p & 31u) << 3) | ((p >> 2) & 7u));
            } else { r = g = bl = r8[x]; }
            b->buf[k++] = bl; b->buf[k++] = g; b->buf[k++] = r;
            x++;
        }
        if (out(b, b->buf, k)) { return b->err; }
    }
    if (pad) {
        static const uint8_t z[4] = { 0, 0, 0, 0 };
        if (out(b, z, pad)) { return b->err; }
    }
    b->rows++;
    return 0;
}

int Bmp_WriteRow565(Bmp_Stream_t* b, const uint16_t* row) { return emit_row(b, row, 0); }
int Bmp_WriteRowGray(Bmp_Stream_t* b, const uint8_t* row) { return emit_row(b, 0, row); }

int Bmp_End(Bmp_Stream_t* b)
{
    uint8_t h[54];
    if (b->h) {
        uint16_t blank[1] = { 0u };
        (void)blank;
        while (b->rows < b->h && !b->err) {          /* black rows for the missing part */
            uint32_t x, pad = b->rowbytes - b->w * 3u;
            static const uint8_t z[4] = { 0, 0, 0, 0 };
            for (x = 0; x < sizeof(b->buf); x++) { b->buf[x] = 0u; }
            for (x = 0; x < b->w * 3u; x += (uint32_t)sizeof(b->buf)) {
                uint32_t n = b->w * 3u - x;
                if (n > sizeof(b->buf)) { n = (uint32_t)sizeof(b->buf); }
                if (out(b, b->buf, n)) { break; }
            }
            if (pad) { out(b, z, pad); }
            b->rows++;
        }
        return b->err;
    }
    if (!b->sk) { return -2; }                      /* unknown height needs a seek callback */
    header(b, h, b->rows);
    if (b->sk(b->ctx, 0u) != 0) { return -3; }
    return out(b, h, 54u);
}
