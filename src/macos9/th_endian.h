#ifndef CORSIX_TH_ENDIAN_H_
#define CORSIX_TH_ENDIAN_H_

#include <stdint.h>

static inline uint16_t th_read_le16(const void *p)
{
    const uint8_t *b = (const uint8_t *)p;
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}

static inline uint32_t th_read_le32(const void *p)
{
    const uint8_t *b = (const uint8_t *)p;
    return (uint32_t)b[0]
         | ((uint32_t)b[1] << 8)
         | ((uint32_t)b[2] << 16)
         | ((uint32_t)b[3] << 24);
}

static inline int16_t th_read_le16s(const void *p)
{
    return (int16_t)th_read_le16(p);
}

static inline int32_t th_read_le32s(const void *p)
{
    return (int32_t)th_read_le32(p);
}

#endif
