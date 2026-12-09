#include "devices/hyperx_cloud_3s_wireless.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace headsetcontrol::testing {

class Cloud3STestFailure : public std::runtime_error {
public:
    explicit Cloud3STestFailure(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#define CLOUD3S_ASSERT(condition, message)                                           \
    do {                                                                             \
        if (!(condition))                                                            \
            throw Cloud3STestFailure(std::string("Assertion failed: ") + (message)); \
    } while (false)

class Cloud3SMockHID final : public HIDInterface {
public:
    std::deque<std::vector<uint8_t>> reads;
    std::vector<std::vector<uint8_t>> writes;

    Result<void> write(hid_device*, std::span<const uint8_t> data) override
    {
        writes.emplace_back(data.begin(), data.end());
        return {};
    }

    Result<void> write(hid_device* handle, std::span<const uint8_t> data, size_t size) override
    {
        std::vector<uint8_t> padded(size);
        std::copy_n(data.begin(), std::min(data.size(), size), padded.begin());
        return write(handle, padded);
    }

    Result<size_t> readTimeout(hid_device*, std::span<uint8_t> data, int) override
    {
        if (reads.empty())
            return DeviceError::timeout("Simulated timeout");
        auto response = std::move(reads.front());
        reads.pop_front();
        const size_t size = std::min(response.size(), data.size());
        std::copy_n(response.begin(), size, data.begin());
        return size;
    }

    Result<void> sendFeatureReport(hid_device* handle, std::span<const uint8_t> data) override { return write(handle, data); }
    Result<void> sendFeatureReport(hid_device* handle, std::span<const uint8_t> data, size_t size) override { return write(handle, data, size); }
    Result<size_t> getFeatureReport(hid_device*, std::span<uint8_t>) override { return DeviceError::notSupported("Not used"); }
    Result<size_t> getInputReport(hid_device*, std::span<uint8_t>) override { return DeviceError::notSupported("Not used"); }
};

class TestableCloud3S final : public HyperXCloud3SWireless {
public:
    explicit TestableCloud3S(Cloud3SMockHID& hid)
        : hid_(hid)
    {
    }

protected:
    HIDInterface& getHIDInterface() const override { return hid_; }

private:
    Cloud3SMockHID& hid_;
};

// Reply of the dongle to a read request: 0c 02 03 01 00 <opcode> <value...>, padded to 64 bytes
std::vector<uint8_t> reply(uint8_t opcode, std::initializer_list<uint8_t> value)
{
    std::vector<uint8_t> r(64, 0);
    r[0] = 0x0c;
    r[1] = 0x02;
    r[2] = 0x03;
    r[3] = 0x01;
    r[5] = opcode;
    std::copy(value.begin(), value.end(), r.begin() + 6);
    return r;
}

std::vector<uint8_t> request(uint8_t access, uint8_t opcode, std::initializer_list<uint8_t> params = {})
{
    std::vector<uint8_t> r(64, 0);
    r[0] = 0x0c;
    r[1] = 0x02;
    r[2] = 0x03;
    r[3] = access;
    r[5] = opcode;
    std::copy(params.begin(), params.end(), r.begin() + 6);
    return r;
}

void testCloud3SBattery()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    // Captured from the headset: connected, 97% at 4179 mV, not charging
    hid.reads.push_back(reply(0x02, { 0x02 }));
    hid.reads.push_back(reply(0x4d, { 0x00 })); // reply to another program's query, must be skipped
    hid.reads.push_back(reply(0x06, { 0x61, 0x10, 0x53 }));
    hid.reads.push_back(reply(0x48, { 0x00 }));

    auto result = device.getBattery(nullptr);
    CLOUD3S_ASSERT(result.hasValue(), "connected headset should report battery");
    CLOUD3S_ASSERT(result->level_percent == 97, "level is byte 6");
    CLOUD3S_ASSERT(result->voltage_mv == 4179, "voltage is big-endian bytes 7-8");
    CLOUD3S_ASSERT(result->status == BATTERY_AVAILABLE, "charge state 0 is not charging");
    CLOUD3S_ASSERT(hid.writes.size() == 3, "link, battery, then charge state");
    CLOUD3S_ASSERT(hid.writes[0] == request(0x01, 0x02), "link query");
    CLOUD3S_ASSERT(hid.writes[1] == request(0x01, 0x06), "battery query");
    CLOUD3S_ASSERT(hid.writes[2] == request(0x01, 0x48), "charge state query");
}

void testCloud3SBatteryCharging()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    // Captured from the headset on its USB cable: 97% at 4109 mV, charging
    hid.reads.push_back(reply(0x02, { 0x02 }));
    hid.reads.push_back(reply(0x06, { 0x61, 0x10, 0x0d }));
    hid.reads.push_back(reply(0x48, { 0x01 }));

    auto result = device.getBattery(nullptr);
    CLOUD3S_ASSERT(result.hasValue(), "charging headset should report battery");
    CLOUD3S_ASSERT(result->status == BATTERY_CHARGING, "charge state 1 is charging");
    CLOUD3S_ASSERT(result->level_percent == 97, "level is still reported while charging");
    CLOUD3S_ASSERT(result->voltage_mv == 4109, "voltage while charging");
}

void testCloud3SHeadsetOff()
{
    {
        Cloud3SMockHID hid;
        TestableCloud3S device(hid);
        // Captured with the headset switched off: the dongle reports link 00
        hid.reads.push_back(reply(0x02, { 0x00 }));
        auto result = device.getBattery(nullptr);
        CLOUD3S_ASSERT(result.hasError() && result.error().code == DeviceError::Code::DeviceOffline, "link 00 is offline");
        CLOUD3S_ASSERT(hid.writes.size() == 1, "battery must not be queried when offline");
    }
    {
        Cloud3SMockHID hid;
        TestableCloud3S device(hid);
        // The dongle answers ff for the battery while the headset is off
        hid.reads.push_back(reply(0x02, { 0x02 }));
        hid.reads.push_back(reply(0x06, { 0xff }));
        auto result = device.getBattery(nullptr);
        CLOUD3S_ASSERT(result.hasError() && result.error().code == DeviceError::Code::DeviceOffline, "battery ff is offline");
    }
}

void testCloud3SBatteryTruncated()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    hid.reads.push_back(reply(0x02, { 0x02 }));
    auto truncated = reply(0x06, { 0x61, 0x10, 0x53 });
    truncated.resize(7);
    hid.reads.push_back(truncated);
    hid.reads.push_back(reply(0x48, { 0x00 }));
    auto result = device.getBattery(nullptr);
    CLOUD3S_ASSERT(result.hasError(), "a battery reply without the voltage must not be used");
}

void testCloud3SNoReply()
{
    // A dongle that stopped passing the headset's replies on answers the link query only
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    hid.reads.push_back(reply(0x02, { 0x02 }));
    auto result = device.getBattery(nullptr);
    CLOUD3S_ASSERT(result.hasError() && result.error().code == DeviceError::Code::Timeout, "missing reply is a timeout");
    CLOUD3S_ASSERT(result.error().details.find("03f0:02cc:r") != std::string::npos, "timeout should point to the usbcore quirk");
}

void testCloud3SSidetone()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    auto on  = device.setSidetone(nullptr, 64);
    auto off = device.setSidetone(nullptr, 0);
    CLOUD3S_ASSERT(on.hasValue() && on->device_level == 1 && !on->is_muted, "sidetone on");
    CLOUD3S_ASSERT(off.hasValue() && off->device_level == 0 && off->is_muted, "sidetone off");
    CLOUD3S_ASSERT(hid.writes.size() == 2, "one report each");
    CLOUD3S_ASSERT(hid.writes[0] == request(0x00, 0x0d, { 0x01 }), "any level turns mic monitoring on");
    CLOUD3S_ASSERT(hid.writes[1] == request(0x00, 0x0d, { 0x00 }), "level 0 turns it off");
}

void testCloud3SInactiveTime()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    CLOUD3S_ASSERT(device.setInactiveTime(nullptr, 10).hasValue(), "10 minutes");
    CLOUD3S_ASSERT(device.setInactiveTime(nullptr, 0).hasValue(), "never");
    CLOUD3S_ASSERT(hid.writes[0] == request(0x00, 0x4a, { 0x02, 0x58 }), "minutes are sent as seconds, big-endian");
    CLOUD3S_ASSERT(hid.writes[1] == request(0x00, 0x4a, { 0x7a, 0xc0 }), "0 is sent as 7ac0, as NGENUITY does for never");
    CLOUD3S_ASSERT(device.setInactiveTime(nullptr, 90).hasValue(), "90 minutes is the maximum");
    auto too_long = device.setInactiveTime(nullptr, 91);
    CLOUD3S_ASSERT(too_long.hasError() && too_long.error().code == DeviceError::Code::InvalidParameter, "91 minutes is rejected");
    CLOUD3S_ASSERT(hid.writes.size() == 3, "nothing is sent for 91 minutes");
}

void testCloud3SEqualizer()
{
    Cloud3SMockHID hid;
    TestableCloud3S device(hid);
    EqualizerSettings settings { std::vector<float> { 6.0f, -3.5f, 0, 0, 0, 0, 0, 0, 0, 12.0f } };
    CLOUD3S_ASSERT(device.setEqualizer(nullptr, settings).hasValue(), "equalizer");
    CLOUD3S_ASSERT(hid.writes.size() == 10, "one report per band");
    CLOUD3S_ASSERT(hid.writes[0] == request(0x00, 0x5f, { 0x00, 0x02, 0x58 }), "+6 dB is 600 centi-dB");
    CLOUD3S_ASSERT(hid.writes[1] == request(0x00, 0x5f, { 0x01, 0xfe, 0xa2 }), "-3.5 dB is -350 centi-dB");
    CLOUD3S_ASSERT(hid.writes[9] == request(0x00, 0x5f, { 0x09, 0x04, 0xb0, 0x01 }), "the last band applies the curve");

    Cloud3SMockHID bad_hid;
    TestableCloud3S bad(bad_hid);
    EqualizerSettings too_loud { std::vector<float>(10, 12.5f) };
    CLOUD3S_ASSERT(bad.setEqualizer(nullptr, too_loud).hasError(), "gain above 12 dB is rejected");
    CLOUD3S_ASSERT(bad_hid.writes.empty(), "nothing is sent for invalid gains");
}

void runAllHyperXCloud3SWirelessTests()
{
    std::cout << "\n=== HyperX Cloud III S Wireless Tests ===" << std::endl;
    testCloud3SBattery();
    testCloud3SBatteryCharging();
    testCloud3SHeadsetOff();
    testCloud3SBatteryTruncated();
    testCloud3SNoReply();
    testCloud3SSidetone();
    testCloud3SInactiveTime();
    testCloud3SEqualizer();
    std::cout << "  HyperX Cloud III S Wireless tests passed" << std::endl;
}
} // namespace headsetcontrol::testing
