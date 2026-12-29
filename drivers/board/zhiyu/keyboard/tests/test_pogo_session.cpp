// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../ZhiyuPogoSession.h"

using namespace zhiyupogo;

static void test_stream_framer_and_mac_translation() {
    StreamFramer framer;
    const uint8_t kbdPlain[] = {kCmdKbdReport, 0x08, 0x04, 0x00, 0x04, 0x72, 0, 0, 0, 0}; // LAlt + 'a' + Fn
    const uint8_t cusPlain[] = {kCmdCuskeyReport, 0x04, 0x8e, 0x03, 0x93, 0x03}; // Lenovo Lock + Search
    uint8_t f1[kMaxFrameLen], f2[kMaxFrameLen];
    const int n1 = encodeFrame(kbdPlain, sizeof(kbdPlain), 0x17u, f1, sizeof(f1));
    const int n2 = encodeFrame(cusPlain, sizeof(cusPlain), 0x3cu, f2, sizeof(f2));
    assert(n1 > 0 && n2 > 0);

    // Feed garbage + two back-to-back frames split byte-by-byte
    uint8_t wire[1024];
    size_t wlen = 0;
    wire[wlen++] = 0xaa;
    wire[wlen++] = 0x55;
    memcpy(wire + wlen, f1, size_t(n1)); wlen += size_t(n1);
    memcpy(wire + wlen, f2, size_t(n2)); wlen += size_t(n2);

    unsigned gotKbd = 0, gotCus = 0;
    for (size_t i = 0; i < wlen; ++i) {
        framer.feed(wire + i, 1, [&](const uint8_t *plain, size_t plen) {
            if (plain[0] == kCmdKbdReport) {
                KbdReport r;
                uint8_t mac[9];
                assert(parseKbdReport(plain, plen, r));
                assert(buildMacKeyboardReport(r, mac));
                assert(mac[0] == 0x05u);
                // LAlt (bit 2, 0xe2) remapped to LGUI/Command (bit 3, 0xe3)
                assert(mac[1] == (1u << 3));
                // Fn key (0x72) extracted to Apple Fn bit
                assert(mac[2] == 0x01u);
                assert(mac[3] == 0x04u && mac[4] == 0x00u);
                ++gotKbd;
            } else if (plain[0] == kCmdCuskeyReport) {
                CuskeyReport c;
                uint8_t mac[5];
                assert(parseCuskeyReport(plain, plen, c));
                buildMacConsumerReport(c, mac);
                assert(mac[0] == 0x06u);
                // 0x38e -> 0x19e (Lock), 0x393 -> 0x221 (Search)
                assert(uint16_t(mac[1] | (unsigned(mac[2]) << 8)) == 0x019eu);
                assert(uint16_t(mac[3] | (unsigned(mac[4]) << 8)) == 0x0221u);
                ++gotCus;
            }
        });
    }
    assert(gotKbd == 1u && gotCus == 1u);
    assert(framer.framesDecoded() == 2u);
    assert(framer.frameErrors() == 0u);

    // RollOver error packet must be dropped cleanly
    KbdReport err{};
    err.keys[0] = 0x01u;
    uint8_t mac[9];
    assert(!buildMacKeyboardReport(err, mac));

    // Caps Lock LED host command
    uint8_t ledCmd[6];
    assert(buildHostLedCmd(kSubcmdCapsLed, true, ledCmd) == 6u);
    assert(ledCmd[0] == 0x6au && ledCmd[2] == kSubcmdCapsLed && ledCmd[4] == 0x01u);
}

int main() {
    test_stream_framer_and_mac_translation();
    printf("PASS: test_pogo_session\n");
    return 0;
}
