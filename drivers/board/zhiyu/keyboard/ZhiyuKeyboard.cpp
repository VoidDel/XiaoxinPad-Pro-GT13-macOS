// SPDX-License-Identifier: GPL-2-Clause-Patent
// Native macOS IOKit driver for Lenovo Xiaoxin Pad Pro GT 13 (TB378FC / zhiyu)
// magnetic Pogo-pin keyboard & 4-finger multitouch clickpad (VID 0x17ef, PID 0x62b2).
// Transport: SM8750 QUPv3 WRAP1 SE2 UART (0xa88000, SPI 355) @ 921600 8N1, half-duplex
// tx-en GPIO 29 (450 us settle), power-en GPIO 81, plug-detect GPIO 31 (active-low),
// wake GPIO 87 (active-low).
#include "KeyboardBoard.h"
#include "HidReports.h"
#include "TrackpadMT.h"
#include "TrackpadFeatures.h"
#include "KeyboardUart.h"
#include "ZhiyuPogoSession.h"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMessage.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/hid/IOHIDDevice.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include <Sm8750BoardServices.h>
#include <ErhaiBacklightClient.h>

extern "C" void sm8750_cpu_input_boost(void);
extern "C" void sm8750_gpu_input_boost(void);

class ZhiyuCoverHID : public IOHIDDevice {
    OSDeclareDefaultStructors(ZhiyuCoverHID)
    bool isTrackpad_ = false;
    bool ready_ = false;
    IOLock *lock_ = nullptr;
    uint8_t ledMask_ = 0;

  public:
    bool initAs(bool trackpad);
    bool handleStart(IOService *provider) override;
    void handleStop(IOService *provider) override;
    void free() override;
    IOReturn newReportDescriptor(IOMemoryDescriptor **descriptor) const override;
    OSNumber *newVendorIDNumber() const override { return OSNumber::withNumber(uint64_t(erhaiboard::vid), 32); }
    OSNumber *newProductIDNumber() const override { return OSNumber::withNumber(uint64_t(erhaiboard::pid), 32); }
    OSString *newTransportString() const override { return OSString::withCString("Serial"); }
    OSString *newManufacturerString() const override { return OSString::withCString("Lenovo"); }
    OSString *newProductString() const override {
        return OSString::withCString(isTrackpad_ ? "Lenovo TB378FC Pogo Trackpad" : "Lenovo TB378FC Pogo Keyboard");
    }
    OSNumber *newPrimaryUsagePageNumber() const override {
        return OSNumber::withNumber(uint64_t(isTrackpad_ ? 0x0du : 0x01u), 32);
    }
    OSNumber *newPrimaryUsageNumber() const override {
        return OSNumber::withNumber(uint64_t(isTrackpad_ ? 0x05u : 0x06u), 32);
    }
    IOReturn setReport(IOMemoryDescriptor *report, IOHIDReportType reportType, IOOptionBits options) override;
    void pushReport(const uint8_t *bytes, size_t len);
    uint8_t pendingLedMask() const { return ledMask_; }
};

OSDefineMetaClassAndStructors(ZhiyuCoverHID, IOHIDDevice)

bool ZhiyuCoverHID::initAs(bool trackpad)
{
    if (!IOHIDDevice::init()) return false;
    isTrackpad_ = trackpad;
    lock_ = IOLockAlloc();
    return lock_ != nullptr;
}

bool ZhiyuCoverHID::handleStart(IOService *provider)
{
    if (!IOHIDDevice::handleStart(provider)) return false;
    setProperty("Built-In", true);
    if (isTrackpad_) {
        setProperty("SupportsGestureScrolling", true);
        setProperty("TrackpadMomentumScroll", true);
        setProperty("ActuateDetents", true);
    }
    ready_ = true;
    return true;
}

void ZhiyuCoverHID::handleStop(IOService *provider)
{
    ready_ = false;
    IOHIDDevice::handleStop(provider);
}

void ZhiyuCoverHID::free()
{
    if (lock_) { IOLockFree(lock_); lock_ = nullptr; }
    IOHIDDevice::free();
}

IOReturn ZhiyuCoverHID::newReportDescriptor(IOMemoryDescriptor **descriptor) const
{
    const uint8_t *src = isTrackpad_ ? erhaimt::kDescriptor : erhaikbd::kKeyboardDescriptor;
    const size_t len = isTrackpad_ ? sizeof(erhaimt::kDescriptor) : sizeof(erhaikbd::kKeyboardDescriptor);
    auto *buf = IOBufferMemoryDescriptor::withBytes(src, len, kIODirectionNone);
    if (!buf) return kIOReturnNoMemory;
    *descriptor = buf;
    return kIOReturnSuccess;
}

IOReturn ZhiyuCoverHID::setReport(IOMemoryDescriptor *report, IOHIDReportType reportType, IOOptionBits)
{
    if (!isTrackpad_ && reportType == kIOHIDReportTypeOutput && report && report->getLength() >= 1) {
        uint8_t data[2] = {};
        const size_t n = report->getLength() > sizeof(data) ? sizeof(data) : report->getLength();
        report->readBytes(0, data, n);
        ledMask_ = (n >= 2 && data[0] == 0x05u) ? data[1] : data[0];
        erhaiuart::notify();
        return kIOReturnSuccess;
    }
    return kIOReturnSuccess;
}

void ZhiyuCoverHID::pushReport(const uint8_t *bytes, size_t len)
{
    if (!ready_ || !bytes || !len) return;
    auto *buf = IOBufferMemoryDescriptor::withBytes(bytes, len, kIODirectionNone);
    if (!buf) return;
    (void)handleReport(buf, kIOHIDReportTypeInput);
    buf->release();
}

class ZhiyuKeyboard : public IOService {
    OSDeclareDefaultStructors(ZhiyuKeyboard)
    ZhiyuCoverHID *kbdHid_ = nullptr;
    ZhiyuCoverHID *tpHid_ = nullptr;
    zhiyupogo::StreamFramer framer_;
    erhaimt::FrameClock tpClock_;
    erhaibacklight::KeyWatch brightnessKeys_;
    bool running_ = false;
    bool attached_ = false;
    uint8_t txKeyIdx_ = 0;
    uint8_t appliedLedMask_ = 0xffu;
    unsigned kbdPackets_ = 0;
    unsigned tpPackets_ = 0;
    unsigned cusPackets_ = 0;

    static void workerEntry(void *arg, wait_result_t);
    void workerLoop();
    void handlePlainPacket(const uint8_t *pkt, size_t len);
    void sendHostCommand(const uint8_t *plain, size_t len);
    void publishTouchpad(const zhiyupogo::TouchpadReport &tp);
    void setAttached(bool plugged);

  public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
};

OSDefineMetaClassAndStructors(ZhiyuKeyboard, IOService)

void ZhiyuKeyboard::sendHostCommand(const uint8_t *plain, size_t len)
{
    uint8_t frame[zhiyupogo::kMaxFrameLen];
    const int encoded = zhiyupogo::encodeFrame(plain, len, txKeyIdx_++ & 0x7fu, frame, sizeof(frame));
    if (encoded > 0) {
        (void)erhaiuart::send(frame, unsigned(encoded), nullptr, nullptr);
    }
}

void ZhiyuKeyboard::publishTouchpad(const zhiyupogo::TouchpadReport &tp)
{
    if (!tpHid_) return;
    erhaimt::InputContact contacts[zhiyupogo::kTpMaxSlots] = {};
    unsigned valid = 0;
    for (unsigned i = 0; i < tp.fingerCount && i < zhiyupogo::kTpMaxSlots; ++i) {
        const auto &c = tp.fingers[i];
        if (!c.down || !c.validFinger) continue;
        contacts[valid].id = c.slot;
        contacts[valid].x = c.x;
        contacts[valid].y = c.y;
        contacts[valid].tip = true;
        ++valid;
    }
    uint8_t report[sizeof(erhaimt::kDescriptor)] = {};
    const size_t rlen = erhaimt::encodeFrame(contacts, valid, tp.leftButton,
                                             tpClock_.stamp(erhaiuart::milliseconds()),
                                             report, sizeof(report));
    if (rlen > 0) tpHid_->pushReport(report, rlen);
}

void ZhiyuKeyboard::handlePlainPacket(const uint8_t *pkt, size_t len)
{
    if (!pkt || len == 0) return;
    switch (pkt[0]) {
    case zhiyupogo::kCmdKbdReport: {
        zhiyupogo::KbdReport kbd;
        uint8_t macRep[9];
        if (zhiyupogo::parseKbdReport(pkt, len, kbd) && zhiyupogo::buildMacKeyboardReport(kbd, macRep)) {
            ++kbdPackets_;
            if (kbdHid_) kbdHid_->pushReport(macRep, sizeof(macRep));
            sm8750_cpu_input_boost();
            sm8750_gpu_input_boost();
        }
        break;
    }
    case zhiyupogo::kCmdCuskeyReport: {
        zhiyupogo::CuskeyReport cus;
        uint8_t macRep[5];
        if (zhiyupogo::parseCuskeyReport(pkt, len, cus)) {
            ++cusPackets_;
            zhiyupogo::buildMacConsumerReport(cus, macRep);
            if (erhaibacklight::keysEnabled()) {
                erhaibacklight::step(brightnessKeys_.consumer(cus.usages[0]), "zhiyu-pogo");
            }
            if (kbdHid_) kbdHid_->pushReport(macRep, sizeof(macRep));
        }
        break;
    }
    case zhiyupogo::kCmdTouchpadReport: {
        zhiyupogo::TouchpadReport tp;
        if (zhiyupogo::parseTouchpadReport(pkt, len, tp)) {
            ++tpPackets_;
            publishTouchpad(tp);
            sm8750_cpu_input_boost();
            sm8750_gpu_input_boost();
        }
        break;
    }
    default:
        break;
    }
}

void ZhiyuKeyboard::setAttached(bool plugged)
{
    if (plugged == attached_) return;
    attached_ = plugged;
    setProperty("zhiyu-pogo-attached", plugged);
    framer_.reset();
    erhaiuart::power(plugged);
    if (plugged) {
        IOSleep(15);
        uint8_t cmd[6];
        const size_t n = zhiyupogo::buildTpAutosleepCmd(false, cmd);
        sendHostCommand(cmd, n);
        appliedLedMask_ = 0xffu;
    }
    IOLog("ZhiyuKeyboard: magnetic pogo cover %s\n", plugged ? "attached" : "detached");
}

void ZhiyuKeyboard::workerEntry(void *arg, wait_result_t)
{
    thread_set_thread_name(current_thread(), "ZhiyuKeyboard");
    static_cast<ZhiyuKeyboard *>(arg)->workerLoop();
}

void ZhiyuKeyboard::workerLoop()
{
    uint8_t rx[256];
    while (running_) {
        const unsigned gen = erhaiuart::generation();
        const bool plugged = erhaiuart::detected();
        setAttached(plugged);

        if (attached_) {
            const unsigned n = erhaiuart::read(rx, sizeof(rx));
            if (n > 0) {
                framer_.feed(rx, n, [this](const uint8_t *plain, size_t plen) {
                    handlePlainPacket(plain, plen);
                });
            }
            if (kbdHid_) {
                const uint8_t wantLed = kbdHid_->pendingLedMask();
                if (wantLed != appliedLedMask_) {
                    appliedLedMask_ = wantLed;
                    uint8_t cmd[6];
                    const bool capsOn = (wantLed & 0x02u) != 0u;
                    const size_t clen = zhiyupogo::buildHostLedCmd(zhiyupogo::kSubcmdCapsLed, capsOn, cmd);
                    sendHostCommand(cmd, clen);
                }
            }
        }
        erhaiuart::wait(gen, attached_ ? 20u : 250u);
    }
}

bool ZhiyuKeyboard::start(IOService *provider)
{
    unsigned en = 1;
    if (PE_parse_boot_argn("zhiyu-keyboard", &en, sizeof(en)) && en == 0) return false;
    if (!IOService::start(provider)) return false;

    if (!erhaiuart::setupPins(this) || !erhaiuart::start(this)) {
        IOLog("ZhiyuKeyboard: UART2 (0xa88000) bring-up failed\n");
        return false;
    }

    kbdHid_ = OSTypeAlloc(ZhiyuCoverHID);
    tpHid_ = OSTypeAlloc(ZhiyuCoverHID);
    if (!kbdHid_ || !tpHid_ || !kbdHid_->initAs(false) || !tpHid_->initAs(true) ||
        !kbdHid_->attach(this) || !tpHid_->attach(this) ||
        !kbdHid_->start(this) || !tpHid_->start(this)) {
        OSSafeReleaseNULL(kbdHid_);
        OSSafeReleaseNULL(tpHid_);
        erhaiuart::stop();
        return false;
    }

    erhaiuart::armDetect();
    running_ = true;
    thread_t th = nullptr;
    if (kernel_thread_start(workerEntry, this, &th) != KERN_SUCCESS) {
        running_ = false;
        erhaiuart::stop();
        return false;
    }
    thread_deallocate(th);

    setName(SM8750_KEYBOARD_SERVICE);
    registerService();
    IOLog("ZhiyuKeyboard: Lenovo TB378FC magnetic pogo keyboard & clickpad ready (UART2 0xa88000 @ %u)\n",
          erhaiboard::baud);
    return true;
}

void ZhiyuKeyboard::stop(IOService *provider)
{
    running_ = false;
    erhaiuart::notify();
    erhaiuart::disarmDetect();
    erhaiuart::power(false);
    erhaiuart::stop();
    if (tpHid_) { tpHid_->terminate(); OSSafeReleaseNULL(tpHid_); }
    if (kbdHid_) { kbdHid_->terminate(); OSSafeReleaseNULL(kbdHid_); }
    IOService::stop(provider);
}
