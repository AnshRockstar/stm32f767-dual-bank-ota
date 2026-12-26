/*
 * image_header.h
 *
 *  Created on: 14-Dec-2026
 *      Author: Ansh
 */



#ifndef IMAGE_HEADER_H
#define IMAGE_HEADER_H

#include <stdint.h>

#define IMG_MAGIC        0x21474D49U   /* "IMG!" in little-endian */
#define IMG_HDR_SIZE     0x200U        /* app vector table starts here */
#define FLAG_UNSET    0xFFFFFFFFu   /* erased flash */
#define FLAG_SET      0x00000000u   /* written once */

typedef struct
{
    uint32_t magic;      /* IMG_MAGIC                                  */
    uint32_t version;    /* e.g. 1, 2, 3 ... set by ota.py             */
    uint32_t size;       /* bytes of app image after the header        */
    uint32_t crc32;      /* CRC32 (zlib style) over those 'size' bytes */
    uint32_t confirmed;  /* 0x10  written by APP when healthy */
    uint32_t trial[3];   /* 0x14  written by BL before each trial boot */
    uint32_t bad;        /* 0x20  written by BL after 3 failed trials */
    uint32_t seq;
    uint8_t signature[64];
    uint32_t sec_version;
    uint8_t  nonce[16];  /* 0x6C  AES-CTR nonce (BL only) */
    /* rest of the 0x200 bytes: 0xFF padding (Phase 5: signature)      */
} image_header_t;


_Static_assert(sizeof(image_header_t) == 0x7C, "header layout");

/* safe-direction reads (a power cut can leave half-written words) */
#define FLAG_IS_CONFIRMED(w)  ((w) == FLAG_SET)    /* only exact 0 */
#define FLAG_IS_USED(w)       ((w) != FLAG_UNSET)  /* anything not FF */
#define SEQ_OF(h)  ((h)->seq == FLAG_UNSET ? 0u : (h)->seq)
#endif


