/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Novatek NT36526E / NT36536 cascade protocol for Lenovo Xiaoxin Pad Pro GT 13 (TB378FC / zhiyu).
 * Header only, C and C++, zero libc; shared by both ZhiyuTouch.kext and UniXNU boot menu touch.
 * Verified against tb378fc-ubuntu patch 0005 (trim ID {0x15, *, *, 0x23, 0x65, 0x03}) and
 * zhiyu-macos NT36526E-THP protocol (2190x3504 sensor -> 3504x2190 landscape panel). */
#ifndef ERHAI_NT36536_PROTOCOL_H
#define ERHAI_NT36536_PROTOCOL_H
#include "TouchSpiTiming.h"
#include "Nt36536FwHeader.h"

#define NT36536_SETTLE_MS       500u

#define NT36536_REPORT          0x130900u
#define NT36536_HOST_COMMAND    0x130950u
#define NT36536_RESET_STATE     0x130960u
#define NT36536_FIRMWARE_INFO   0x130978u
#define NT36536_BOOTLOADER      0x1fb43eu
#define NT36536_AUTO_COPY       0x1fc825u

#define NT36536_INFO_BYTES      38u
#define NT36536_TOUCH_BYTES     65u
#define NT36536_MAX_CONTACTS    10u

struct nt36536_trim {
    uint8_t id[6];
    uint8_t address_rx, dummy_rx;
};

struct nt36536_reply {
    uint8_t bytes[NT36536_INFO_BYTES];
    unsigned length;
};

struct nt36536_contact {
    uint8_t id;
    int32_t x, y;
};

static inline void nt36536_select_page(struct touch_spi *spi, uint32_t address)
{
    int mosi_high = 1;
    touch_spi_begin(spi);
    touch_spi_set(spi, TOUCH_SPI_MOSI, 1);
    touch_spi_write_byte(spi, 0xff, &mosi_high, 1);
    touch_spi_write_byte(spi, (uint8_t)(address >> 15), &mosi_high, 1);
    touch_spi_write_byte(spi, (uint8_t)(address >> 7), &mosi_high, 1);
    touch_spi_end(spi);
}

static inline void nt36536_write(struct touch_spi *spi, uint32_t address, const uint8_t *data, unsigned size)
{
    int mosi_high = 1;
    nt36536_select_page(spi, address);
    touch_spi_begin(spi);
    touch_spi_set(spi, TOUCH_SPI_MOSI, 1);
    touch_spi_write_byte(spi, (uint8_t)(0x80u | (address & 0x7fu)), &mosi_high, 1);
    for (unsigned n = 0; n < size; ++n) touch_spi_write_byte(spi, data[n], &mosi_high, 1);
    touch_spi_end(spi);
}

static inline void nt36536_write_word(struct touch_spi *spi, uint32_t address, uint32_t value, unsigned size)
{
    uint8_t data[4];
    for (unsigned i = 0; i < size; ++i) data[i] = (uint8_t)(value >> (8 * i));
    nt36536_write(spi, address, data, size);
}

static inline void nt36536_read(struct touch_spi *spi, uint32_t address, uint8_t *data, unsigned size)
{
    int mosi_high = 0;
    nt36536_select_page(spi, address);
    touch_spi_begin(spi);
    touch_spi_set(spi, TOUCH_SPI_MOSI, 0);
    touch_spi_write_byte(spi, (uint8_t)(address & 0x7fu), &mosi_high, 0);
    touch_spi_write_byte(spi, 0, &mosi_high, 0);
    touch_spi_pace(spi);
    for (unsigned n = 0; n < size; ++n) data[n] = touch_spi_read_byte(spi);
    touch_spi_end(spi);
}

static inline void nt36536_bootloader_reset(struct touch_spi *spi)
{
    nt36536_write_word(spi, NT36536_BOOTLOADER, 0x69, 1);
    touch_sleep_ms(5);
}

/* Lenovo TB378FC trim ID table: {0x15, *, *, 0x23, 0x65, 0x03} (mask {1, 0, 0, 1, 1, 1}). */
static inline int nt36536_read_trim(struct touch_spi *spi, struct nt36536_trim *trim, struct touch_spi_levels *levels)
{
    const uint8_t zeros[6] = {0, 0, 0, 0, 0, 0};
    nt36536_bootloader_reset(spi);
    nt36536_write(spi, 0x1fb104, zeros, sizeof(zeros));
    touch_spi_sample(spi, levels, 1u << TOUCH_SPI_CS);
    touch_spi_begin(spi);
    trim->address_rx = touch_spi_exchange_byte(spi, 0x04, levels);
    trim->dummy_rx = touch_spi_exchange_byte(spi, 0, 0);
    for (unsigned n = 0; n < sizeof(trim->id); ++n) trim->id[n] = touch_spi_exchange_byte(spi, 0, 0);
    touch_spi_end(spi);
    return trim->id[0] == 0x15 && trim->id[3] == 0x23 && trim->id[4] == 0x65 && trim->id[5] == 0x03;
}

static inline int nt36536_reset_complete(uint8_t state)
{
    return state >= 0xa0 && state <= 0xaf;
}

/* Downloads the self-describing Lenovo novatek_ts_fw.bin image (253952 B) after nt36536_read_trim(). */
static inline const char *nt36536_load_sized(struct touch_spi *spi, const uint8_t *image, size_t image_bytes,
                                             struct nt36536_reply *reply)
{
    struct nt36536_fw_part parts[4];
    uint8_t *state = reply->bytes;

    if (!nt36536_parse_fw_parts(image, image_bytes, parts))
        return "firmware header";

    reply->length = 1;
    nt36536_read(spi, 0x1fb12c, state, 1);
    if (*state & 1) return "cascade";
    nt36536_bootloader_reset(spi);
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t reg = 0x1fcc30 + 16 * i;
        nt36536_write_word(spi, reg, parts[i].address, 3);
        nt36536_write_word(spi, reg + 4, parts[i].size - 1, 3);
        nt36536_write_word(spi, reg + 8, parts[i].crc, 4);
    }
    nt36536_write_word(spi, NT36536_AUTO_COPY, 0x56, 1);
    for (unsigned i = 0; i < 4; ++i) {
        for (uint32_t n = 0; n < parts[i].size; n += 1024) {
            const uint32_t left = parts[i].size - n;
            nt36536_write(spi, parts[i].address + n, image + parts[i].offset + n, left < 1024 ? left : 1024);
        }
    }
    *state = 0xff;
    for (unsigned n = 0; n < 200 && *state; ++n) {
        nt36536_read(spi, NT36536_AUTO_COPY, state, 1);
        if (*state) touch_sleep_ms(1);
    }
    if (*state) return "SRAM copy";
    nt36536_write_word(spi, NT36536_RESET_STATE, 0, 1);
    nt36536_write_word(spi, NT36536_HOST_COMMAND, 0xae, 1);
    nt36536_write_word(spi, 0x1fb50d, 1, 1);
    for (unsigned n = 0; n < 11; ++n) {
        touch_sleep_ms(10);
        nt36536_read(spi, NT36536_RESET_STATE, state, 1);
        if (nt36536_reset_complete(*state)) break;
    }
    if (!nt36536_reset_complete(*state)) return "boot state";
    reply->length = NT36536_INFO_BYTES;
    nt36536_read(spi, NT36536_FIRMWARE_INFO, reply->bytes, NT36536_INFO_BYTES);
    if ((unsigned)reply->bytes[0] + reply->bytes[1] != 255) return "firmware info";
    return 0;
}

static inline const char *nt36536_load(struct touch_spi *spi, const uint8_t *image, struct nt36536_reply *reply)
{
    return nt36536_load_sized(spi, image, 253952u, reply);
}

static inline int nt36536_wide_contacts(const uint8_t *info)
{
    return info[12] == 0xf1;
}

static inline int nt36536_running(uint8_t reset_state, uint8_t version, uint8_t version_bar, uint8_t expected_version)
{
    if (!nt36536_reset_complete(reset_state)) return 0;
    if (!version || version == 0xff || (unsigned)version + version_bar != 255) return 0;
    return !expected_version || version == expected_version;
}

static inline int nt36536_recovery_report(const uint8_t *report)
{
    for (unsigned i = 0; i < 6; ++i)
        if (report[i] != 0x77) return 0;
    return 1;
}

#define NT36536_WATCHDOG_REPORTS 4
static inline int nt36536_watchdog_report(const uint8_t *report)
{
    for (unsigned i = 0; i < 6; ++i)
        if (report[i] != 0xfd && report[i] != 0xfe) return 0;
    return 1;
}

static inline int nt36536_touch_checksum_ok(const uint8_t *report)
{
    uint8_t sum = 0;
    for (unsigned i = 0; i < NT36536_TOUCH_BYTES; ++i) sum = (uint8_t)(sum + report[i]);
    return !sum;
}

static inline unsigned nt36536_contacts(const uint8_t *report, int wide, int32_t width, int32_t height,
                                        struct nt36536_contact out[NT36536_MAX_CONTACTS])
{
    unsigned count = 0, seen = 0;
    for (unsigned slot = 0; slot < NT36536_MAX_CONTACTS; ++slot) {
        const uint8_t *p = report + 6 * slot;
        const unsigned id = p[0] >> 3, status = p[0] & 7u;
        if (!id || id > NT36536_MAX_CONTACTS || (status != 1 && status != 2) || (seen & (1u << (id - 1)))) continue;
        const int32_t x = wide ? ((p[1] << 8) | p[2]) / 10 : (p[1] << 4) | (p[3] >> 4);
        const int32_t y = wide ? ((p[3] << 8) | p[4]) / 10 : (p[2] << 4) | (p[3] & 15);
        if (x >= width || y >= height) continue;
        seen |= 1u << (id - 1);
        out[count].id = (uint8_t)id;
        out[count].x = y;
        out[count].y = width - 1 - x;
        ++count;
    }
    return count;
}

#endif
