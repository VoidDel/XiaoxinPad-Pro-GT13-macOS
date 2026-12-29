// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../Dw9807Vcm.h"
#include "../Ov13b10.h"

using namespace sm8750camera;

struct MockVcmOps {
    bool railOn = false;
    uint8_t regs[16] = {};
    unsigned twoByteWrites = 0;
    unsigned burstWrites = 0;
    unsigned busyPollsLeft = 2;

    bool rail(bool on) { railOn = on; return true; }
    bool write(const uint8_t *b, size_t n) {
        if (n == 2 && b[0] < sizeof(regs)) {
            regs[b[0]] = b[1];
            ++twoByteWrites;
            return true;
        }
        ++burstWrites;
        return false; // Simulate TB378FC GT9772B/DW9807 ignoring 3-byte bursts
    }
    bool read(uint8_t reg, uint8_t &val) {
        if (reg == kDw9807StatusAddr && busyPollsLeft > 0) {
            --busyPollsLeft;
            val = kDw9807StatusBusy;
            return true;
        }
        val = (reg < sizeof(regs)) ? regs[reg] : 0u;
        return true;
    }
    void delay(unsigned) {}
};

struct MockOv13Io {
    uint8_t chipId[3] = {0x56u, 0x0du, 0x42u};
    uint8_t lastMode = 0xffu;
    uint8_t exp[3] = {};
    uint8_t gain[2] = {};
    unsigned writes = 0;

    bool read8(uint16_t reg, uint8_t &val) {
        if (reg == kOv13b10RegChipIdH) { val = chipId[0]; return true; }
        if (reg == kOv13b10RegChipIdM) { val = chipId[1]; return true; }
        if (reg == kOv13b10RegChipIdL) { val = chipId[2]; return true; }
        val = 0;
        return true;
    }
    bool write8(uint16_t reg, uint8_t val) {
        ++writes;
        if (reg == kOv13b10RegModeSelect) lastMode = val;
        if (reg == kOv13b10RegExposureH) exp[0] = val;
        if (reg == kOv13b10RegExposureM) exp[1] = val;
        if (reg == kOv13b10RegExposureL) exp[2] = val;
        if (reg == kOv13b10RegGainH) gain[0] = val;
        if (reg == kOv13b10RegGainL) gain[1] = val;
        return true;
    }
    void delayUs(unsigned) {}
};

int main() {
    MockVcmOps vcmOps;
    Dw9807Vcm<MockVcmOps &> vcm(vcmOps);
    assert(vcm.powerOn());
    assert(vcm.ready() && vcmOps.railOn);
    assert(vcm.move(320u));
    assert(vcm.position() == 320u);
    assert(vcmOps.burstWrites == 0u);
    assert(vcmOps.regs[kDw9807MsbAddr] == ((320u >> 8) & 0x03u));
    assert(vcmOps.regs[kDw9807LsbAddr] == (320u & 0xffu));
    // Clamp above TB378FC max (400)
    assert(vcm.move(999u));
    assert(vcm.position() == kDw9807FocusMax);
    vcm.powerOff();
    assert(!vcm.ready() && !vcmOps.railOn && vcm.position() == 0u);

    MockOv13Io ov;
    uint32_t id = 0;
    assert(ov13b10Identify(ov, id) && id == kOv13b10ChipId);
    assert(ov13b10Configure(ov));
    assert(ov13b10SetExposure(ov, 1500u));
    assert(((uint32_t(ov.exp[0]) << 16) | (uint32_t(ov.exp[1]) << 8) | ov.exp[2]) == 1500u);
    assert(ov13b10SetGain(ov, 0x200u));
    assert(ov13b10SetStream(ov, true) && ov.lastMode == 1u);
    assert(ov13b10SetStream(ov, false) && ov.lastMode == 0u);

    printf("PASS: zhiyu_camera_host\n");
    return 0;
}
