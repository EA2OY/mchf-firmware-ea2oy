/* EA2OY fork - streaming BMP writer (24-bit, top-down). Original code, GPLv3.
 *
 * The file is written strictly sequentially: 54 byte header, then the rows as they
 * arrive (top-down BMP = negative height field, so no row reordering is needed).
 * If the image height is not known in advance (WEFAX) pass height 0 and provide a
 * seek callback: Bmp_End() then rewrites the size and height fields in the header.
 * If the height is known, rows missing at Bmp_End() are filled with black so the
 * file is always valid.  No malloc; a 192 byte staging buffer is inside the struct. */
#ifndef BMP_STREAM_H
#define BMP_STREAM_H
#include <stdint.h>

/* returns the number of bytes written, or <0 on error */
typedef int (*Bmp_WriteFn)(void* ctx, const void* data, uint32_t n);
/* absolute seek in the output (e.g. f_lseek); 0 on success. May be NULL. */
typedef int (*Bmp_SeekFn)(void* ctx, uint32_t offset);

typedef struct {
    Bmp_WriteFn wr;
    Bmp_SeekFn  sk;
    void*       ctx;
    uint32_t    w, h;        /* h == 0: unknown until Bmp_End */
    uint32_t    rows;
    uint32_t    rowbytes;    /* padded to 4 */
    int         err;
    uint8_t     buf[192];
} Bmp_Stream_t;

/* Writes the header. Returns 0 on success. */
int Bmp_Begin(Bmp_Stream_t* b, Bmp_WriteFn wr, Bmp_SeekFn sk, void* ctx, uint32_t width, uint32_t height);
/* One RGB565 row of 'width' pixels. Rows beyond a known height are ignored. */
int Bmp_WriteRow565(Bmp_Stream_t* b, const uint16_t* row);
/* Same for one 8-bit grey row. */
int Bmp_WriteRowGray(Bmp_Stream_t* b, const uint8_t* row);
/* Pads / patches the header. Returns 0 on success. */
int Bmp_End(Bmp_Stream_t* b);

#endif
