#include "devices/corsair_void_v2w.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace headsetcontrol::testing {

class VoidV2WTestFailure : public std::runtime_error {
public:
    explicit VoidV2WTestFailure(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#define VOID_V2W_ASSERT(condition, message)                                          \
    do {                                                                             \
        if (!(condition))                                                            \
            throw VoidV2WTestFailure(std::string("Assertion failed: ") + (message)); \
    } while (false)

constexpr uint8_t RECEIVER       = 0x08;
constexpr uint8_t HEADSET        = 0x09;
constexpr uint8_t PROP_LEVEL     = 0x0f;
constexpr uint8_t PROP_CHARGE    = 0x10;
constexpr uint8_t PROP_HEARTBEAT = 0x12;
constexpr uint8_t PROP_FIRMWARE  = 0x13;
constexpr uint8_t PROP_MIC_MUTE  = 0xa6;

using Reply = std::vector<uint8_t>;

// First 8 bytes of replies captured from an HS80 MAX (1b1c:0a97)
const Reply LEVEL_38    = { 0x01, 0x01, 0x02, 0x00, 0x7c, 0x01, 0x00, 0x00 };
const Reply CHARGING    = { 0x01, 0x01, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00 }; // cable plugged in
const Reply DISCHARGING = { 0x01, 0x01, 0x02, 0x00, 0x02, 0x00, 0x00, 0x00 }; // cable unplugged
const Reply MIC_MUTED   = { 0x01, 0x01, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00 }; // same bytes as CHARGING
const Reply LEVEL_25_7  = { 0x01, 0x01, 0x02, 0x00, 0x01, 0x01, 0x00, 0x00 }; // low byte as CHARGING

/// Answers each request by its target and property; requests without a reply time out
class VoidV2WMockHID final : public HIDInterface {
public:
    std::map<std::pair<uint8_t, uint8_t>, Reply> replies {
        { { RECEIVER, PROP_FIRMWARE }, { 0x01, 0x00, 0x02, 0x00, 0x00, 0x10, 0x76, 0x00 } },
        { { RECEIVER, PROP_HEARTBEAT }, { 0x01, 0x00, 0x02, 0x00, 0x97, 0x0a, 0x00, 0x00 } },
        { { HEADSET, PROP_HEARTBEAT }, { 0x01, 0x01, 0x02, 0x00, 0x96, 0x0a, 0x00, 0x00 } },
        { { HEADSET, PROP_LEVEL }, LEVEL_38 },
        { { HEADSET, PROP_MIC_MUTE }, MIC_MUTED },
    };
    std::deque<Reply> pending;
    std::map<uint8_t, Reply> stray; // seen once, just before the reply for this property
    bool mic_reply_late        = false;
    bool error_after_charge    = false; // HID error instead of a timeout once the charge state was read
    bool endless_after_mic     = false; // replies never stop once the mic state was requested
    size_t extra_charge_copies = 0; // repeat the charge state reply this many times
    std::vector<int> charge_read_timeouts; // timeouts of the reads after the charge request

    Result<void> write(hid_device*, std::span<const uint8_t> data) override
    {
        const std::pair<uint8_t, uint8_t> request { data[2], data[4] };
        if (auto node = stray.extract(request.second); !node.empty())
            pending.push_back(node.mapped());
        if (auto reply = replies.find(request); reply != replies.end())
            pending.insert(pending.end(), request.second == PROP_CHARGE ? 1 + extra_charge_copies : 1, reply->second);
        if (request.second == PROP_CHARGE)
            charge_requested_ = true;
        if (request.second == PROP_MIC_MUTE)
            mic_requested_ = true;
        if (mic_reply_late && request.second == PROP_MIC_MUTE)
            late_ = true;
        return {};
    }

    Result<void> write(hid_device* handle, std::span<const uint8_t> data, [[maybe_unused]] size_t size) override
    {
        return write(handle, data);
    }

    Result<size_t> readTimeout(hid_device*, std::span<uint8_t> data, int timeout_ms) override
    {
        if (charge_requested_)
            charge_read_timeouts.push_back(timeout_ms);

        if (error_after_charge && charge_requested_ && pending.empty())
            return DeviceError::hidError("Simulated HID read error");

        if (endless_after_mic && mic_requested_) {
            if (++endless_reads_ > 1000)
                throw VoidV2WTestFailure("The battery query does not stop reading");
            pending.push_back(MIC_MUTED);
        }

        // A late reply misses the read that waits for it and stays queued
        if (std::exchange(late_, false) || pending.empty())
            return DeviceError::timeout("Simulated timeout");

        const Reply reply = std::move(pending.front());
        pending.pop_front();
        const size_t size = std::min(reply.size(), data.size());
        std::copy_n(reply.begin(), size, data.begin());
        return size;
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this test");
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>, size_t) override
    {
        return DeviceError::notSupported("Not used by this test");
    }

    Result<size_t> getFeatureReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this test");
    }

    Result<size_t> getInputReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this test");
    }

private:
    bool late_             = false;
    bool charge_requested_ = false;
    bool mic_requested_    = false;
    int endless_reads_     = 0;
};

class TestableVoidV2W final : public CorsairVoidV2W {
public:
    explicit TestableVoidV2W(VoidV2WMockHID& hid)
        : hid_(hid)
    {
    }

protected:
    HIDInterface& getHIDInterface() const override { return hid_; }

private:
    VoidV2WMockHID& hid_;
};

void testVoidV2WChargeState()
{
    std::cout << "  Testing charge state..." << std::endl;

    VoidV2WMockHID hid;
    TestableVoidV2W device(hid);

    hid.replies[{ HEADSET, PROP_CHARGE }] = CHARGING;
    auto battery                          = device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue(), "battery should succeed while charging");
    VOID_V2W_ASSERT(battery->level_percent == 38, "level is reported in tenths of a percent");
    VOID_V2W_ASSERT(battery->status == BATTERY_CHARGING, "charge state 1 means charging");
    VOID_V2W_ASSERT(battery->mic_status == MICROPHONE_UP, "the mic state should still be read");

    hid.replies[{ HEADSET, PROP_CHARGE }] = DISCHARGING;
    battery                               = device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue(), "battery should succeed while discharging");
    VOID_V2W_ASSERT(battery->status == BATTERY_AVAILABLE, "charge state 2 means discharging");

    std::cout << "    OK charge state" << std::endl;
}

void testVoidV2WChargeStateIsAdvisory()
{
    std::cout << "  Testing battery without a usable charge state..." << std::endl;

    // No reply at all
    VoidV2WMockHID silent;
    TestableVoidV2W silent_device(silent);
    auto battery = silent_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->level_percent == 38, "the level should survive a timeout");
    VOID_V2W_ASSERT(battery->status == BATTERY_AVAILABLE, "no charge state means not known to be charging");

    // An error status must not be read as a value
    VoidV2WMockHID refusing;
    TestableVoidV2W refusing_device(refusing);
    refusing.replies[{ HEADSET, PROP_CHARGE }] = { 0x01, 0x01, 0x02, 0x05, 0x01, 0x00, 0x00, 0x00 };
    battery                                    = refusing_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE,
        "an error reply should not count as charging");

    std::cout << "    OK charge state is advisory" << std::endl;
}

void testVoidV2WLateMicReply()
{
    std::cout << "  Testing a late mic reply is not taken for the charge state..." << std::endl;

    VoidV2WMockHID hid;
    TestableVoidV2W device(hid);
    hid.mic_reply_late                    = true;
    hid.replies[{ HEADSET, PROP_CHARGE }] = DISCHARGING;

    auto battery = device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue(), "battery should succeed");
    VOID_V2W_ASSERT(battery->status == BATTERY_AVAILABLE, "\"mic muted\" must not be read as \"charging\"");

    std::cout << "    OK late mic reply discarded" << std::endl;
}

void testVoidV2WTruncatedLevel()
{
    std::cout << "  Testing truncated level replies..." << std::endl;

    const Reply truncated { 0x01, 0x01, 0x02, 0x00, 0x7c };

    VoidV2WMockHID once;
    TestableVoidV2W once_device(once);
    once.stray[PROP_LEVEL] = truncated;
    auto battery           = once_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->level_percent == 38, "a truncated level should be requested again");

    VoidV2WMockHID always;
    TestableVoidV2W always_device(always);
    always.replies[{ HEADSET, PROP_LEVEL }] = truncated;
    battery                                 = always_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_UNAVAILABLE, "a truncated level must not be parsed");

    std::cout << "    OK truncated level ignored" << std::endl;
}

void testVoidV2WRepliesToOtherProcesses()
{
    std::cout << "  Testing replies meant for another process..." << std::endl;

    // "mic muted" in place of the level would read as 0.1%
    VoidV2WMockHID level;
    TestableVoidV2W level_device(level);
    level.stray[PROP_LEVEL] = MIC_MUTED;
    auto battery            = level_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->level_percent == 38, "a stray reply must not be read as the level");

    // "mic muted" in place of the charge state would read as charging
    VoidV2WMockHID charge;
    TestableVoidV2W charge_device(charge);
    charge.stray[PROP_CHARGE]                = MIC_MUTED;
    charge.replies[{ HEADSET, PROP_CHARGE }] = DISCHARGING;
    battery                                  = charge_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE,
        "a stray reply must not be read as charging");

    std::cout << "    OK stray replies ignored" << std::endl;
}

void testVoidV2WChargingNeedsQuiet()
{
    std::cout << "  Testing charging is only reported after the receiver goes quiet..." << std::endl;

    VoidV2WMockHID truncated;
    TestableVoidV2W truncated_device(truncated);
    truncated.replies[{ HEADSET, PROP_CHARGE }] = { 0x01, 0x01, 0x02, 0x00, 0x01 };
    auto battery                                = truncated_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE, "a truncated reply should be ignored");

    VoidV2WMockHID failing;
    TestableVoidV2W failing_device(failing);
    failing.replies[{ HEADSET, PROP_CHARGE }] = CHARGING;
    failing.error_after_charge                = true;
    battery                                   = failing_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE, "a read error is not quiet");

    VoidV2WMockHID noisy;
    TestableVoidV2W noisy_device(noisy);
    noisy.replies[{ HEADSET, PROP_CHARGE }] = CHARGING;
    noisy.extra_charge_copies               = 50;
    battery                                 = noisy_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE, "endless replies are not quiet");

    // Replies that never stop must not block the level that was already read
    VoidV2WMockHID endless;
    TestableVoidV2W endless_device(endless);
    endless.endless_after_mic = true;
    battery                   = endless_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->level_percent == 38 && battery->status == BATTERY_AVAILABLE,
        "the level should still be returned");

    std::cout << "    OK charging needs quiet" << std::endl;
}

void testVoidV2WChargeStateUnanswered()
{
    std::cout << "  Testing a headset that does not answer the charge state..." << std::endl;

    // No reply to property 0x10: waits a short time, not the full device timeout
    VoidV2WMockHID silent;
    TestableVoidV2W silent_device(silent);
    auto battery = silent_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->level_percent == 38 && battery->status == BATTERY_AVAILABLE,
        "no charge reply means not known to be charging");
    VOID_V2W_ASSERT(!silent.charge_read_timeouts.empty(), "the charge state should be read");
    VOID_V2W_ASSERT(std::ranges::all_of(silent.charge_read_timeouts, [](int timeout_ms) { return timeout_ms <= 500; }),
        "the charge reply should not wait the full device timeout");

    // A negative device timeout blocks in hidapi; the advisory read must not
    const int saved_timeout = hsc_device_timeout;
    hsc_device_timeout      = -1;
    VoidV2WMockHID blocking;
    TestableVoidV2W blocking_device(blocking);
    battery            = blocking_device.getBattery(nullptr);
    hsc_device_timeout = saved_timeout;
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE, "the level should be returned");
    VOID_V2W_ASSERT(std::ranges::all_of(blocking.charge_read_timeouts, [](int timeout_ms) { return timeout_ms >= 0 && timeout_ms <= 500; }),
        "the charge reply should not block without a timeout");

    // A level reply meant for another process has the low byte of "charging"
    VoidV2WMockHID stray_level;
    TestableVoidV2W stray_level_device(stray_level);
    stray_level.stray[PROP_CHARGE] = LEVEL_25_7;
    battery                        = stray_level_device.getBattery(nullptr);
    VOID_V2W_ASSERT(battery.hasValue() && battery->status == BATTERY_AVAILABLE,
        "a level reply must not be read as \"charging\"");

    std::cout << "    OK unanswered charge state" << std::endl;
}

void runAllCorsairVoidV2WTests()
{
    std::cout << "\n=== Corsair Wireless V2 Tests ===" << std::endl;
    testVoidV2WChargeState();
    testVoidV2WChargeStateIsAdvisory();
    testVoidV2WLateMicReply();
    testVoidV2WTruncatedLevel();
    testVoidV2WRepliesToOtherProcesses();
    testVoidV2WChargingNeedsQuiet();
    testVoidV2WChargeStateUnanswered();
    std::cout << "  Corsair Wireless V2 tests passed" << std::endl;
}

} // namespace headsetcontrol::testing
