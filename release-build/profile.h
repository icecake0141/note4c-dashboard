#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// USB v3: V + lowercase hex of a 108-byte profile and LE CRC32 + LF.
// The host and ESP32-S3 use little-endian signed hundredths of a degree.
typedef struct {
    uint8_t ssid[32], password[64];
    int32_t lat, lon;
    uint32_t markets; // bit 1 global, bit 2 gold, bit 3 FX
} weather_profile_t;
_Static_assert(sizeof(weather_profile_t)==108,"v3 wire size");
typedef struct {
    uint8_t bytes[112];
    unsigned digits;
    bool active;
} setup_rx_t;

static inline void profile_wipe(void *ptr, size_t n) {
    volatile uint8_t *p = ptr;
    while (n--) *p++ = 0;
}

static inline bool padded_text(const uint8_t *s, unsigned n, unsigned min, unsigned max) {
    unsigned len=0;
    while (len<n && s[len]) {
        if (s[len]=='\r' || s[len]=='\n') return false;
        len++;
    }
    if (len<min || len>max) return false;
    while (len<n) if (s[len++]) return false;
    return true;
}

static inline bool valid_profile(const weather_profile_t *p) {
    return padded_text(p->ssid,32,1,32) && padded_text(p->password,64,8,63)
        && !(p->markets & ~14u) && p->lat>=-9000 && p->lat<=9000 && p->lon>=-18000 && p->lon<=18000;
}

enum setup_event { OTHER, MORE, QUERY, SAVE, CLEAR, INVALID };
static inline enum setup_event profile_byte(setup_rx_t *rx, uint8_t c, weather_profile_t *out) {
    if (c=='?' || c=='V') {
        profile_wipe(rx,sizeof *rx);
        rx->active=c=='V';
        return c=='?' ? QUERY : MORE;
    }
    if (!rx->active) return OTHER;
    if (rx->digits<224 && ((c>='0' && c<='9') || (c>='a' && c<='f'))) {
        uint8_t *p=rx->bytes+rx->digits/2;
        *p=(*p<<4) | (c<='9'?c-'0':c-'a'+10);
        rx->digits++;
        return MORE;
    }
    enum setup_event event=INVALID;
    if (c=='\n' && rx->digits==224) {
        uint32_t crc=UINT32_MAX, received;
        bool blank=true;
        for (unsigned i=0;i<108;i++) {
            blank &= rx->bytes[i]==0;
            crc ^= rx->bytes[i];
            for (unsigned bit=0;bit<8;bit++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
        }
        memcpy(&received,rx->bytes+108,4);
        if (~crc==received) {
            memcpy(out,rx->bytes,108);
            if (blank) event=CLEAR;
            else if (valid_profile(out)) event=SAVE;
            else profile_wipe(out,sizeof *out);
        }
    }
    profile_wipe(rx,sizeof *rx);
    return event;
}
