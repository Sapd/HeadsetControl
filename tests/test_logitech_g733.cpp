#include "devices/logitech_g633_g933_935.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace headsetcontrol::testing {

class G733TestFailure : public std::runtime_error {
public:
    explicit G733TestFailure(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#define G733_ASSERT(condition, message)                                           \
    do {                                                                          \
        if (!(condition))                                                         \
            throw G733TestFailure(std::string("Assertion failed: ") + (message)); \
    } while (false)

class G733MockHID final : public HIDInterface {
public:
    std::deque<std::vector<uint8_t>> reads;
    bool endless = false; // keeps repeating the last report

    Result<void> write(hid_device*, std::span<const uint8_t>) override { return {}; }
    Result<void> write(hid_device*, std::span<const uint8_t>, size_t) override { return {}; }

    Result<size_t> readTimeout(hid_device*, std::span<uint8_t> data, int) override
    {
        if (reads.empty())
            return DeviceError::timeout("Simulated timeout");
        const auto response = reads.front();
        if (!endless || reads.size() > 1)
            reads.pop_front();
        const size_t size = std::min(response.size(), data.size());
        std::copy_n(response.begin(), size, data.begin());
        return size;
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>) override { return DeviceError::notSupported("Not used"); }
    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>, size_t) override { return DeviceError::notSupported("Not used"); }
    Result<size_t> getFeatureReport(hid_device*, std::span<uint8_t>) override { return DeviceError::notSupported("Not used"); }
    Result<size_t> getInputReport(hid_device*, std::span<uint8_t>) override { return DeviceError::notSupported("Not used"); }
};

class TestableG733 final : public LogitechG633Family {
public:
    explicit TestableG733(G733MockHID& hid)
        : hid_(hid)
    {
    }

protected:
    HIDInterface& getHIDInterface() const override { return hid_; }

private:
    G733MockHID& hid_;
};

// Captured from a G733 (046d:0ab5) on its LIGHTSPEED receiver
const std::vector<uint8_t> G733_IN_USE { 0x11, 0xff, 0x08, 0x0a, 0x0f, 0x55, 0x01, 0x00 };
// Replies to another program (OpenLogi) listing the headset's features and reading its battery meanwhile
const std::vector<uint8_t> G733_OTHER_FEATURE { 0x11, 0xff, 0x01, 0x11, 0x1f, 0x20, 0x00, 0x00 };
const std::vector<uint8_t> G733_OTHER_NAME { 0x11, 0xff, 0x03, 0x11, 0x47, 0x37, 0x33, 0x33 };

void testG733Battery()
{
    G733MockHID hid;
    TestableG733 device(hid);
    hid.reads.push_back(G733_IN_USE);
    auto battery = device.getBattery(nullptr);
    G733_ASSERT(battery.hasValue(), "battery should be read");
    G733_ASSERT(battery->status == BATTERY_AVAILABLE, "in use is available");
    G733_ASSERT(battery->voltage_mv == 3925, "voltage should be 3925 mV");
}

void testG733SkipsOtherReplies()
{
    G733MockHID hid;
    TestableG733 device(hid);
    hid.reads.push_back(G733_OTHER_FEATURE); // was read as 7968 mV
    hid.reads.push_back(G733_OTHER_NAME); // was read as 18231 mV
    hid.reads.push_back(G733_IN_USE);
    auto battery = device.getBattery(nullptr);
    G733_ASSERT(battery.hasValue(), "battery should be read");
    G733_ASSERT(battery->voltage_mv == 3925, "replies to other programs should be skipped");
}

void testG733ComparesBothBytes()
{
    // Made up from the captured replies: only one of the two bytes is ours
    const std::vector<std::vector<uint8_t>> others {
        { 0x11, 0xff, 0x08, 0x01, 0x1f, 0x20, 0x00, 0x00 }, // our feature index, another software ID
        { 0x11, 0xff, 0x03, 0x0a, 0x47, 0x37, 0x33, 0x33 }, // another feature index, our function/software ID
    };
    for (const auto& other : others) {
        G733MockHID hid;
        TestableG733 device(hid);
        hid.reads.push_back(other);
        hid.reads.push_back(G733_IN_USE);
        auto battery = device.getBattery(nullptr);
        G733_ASSERT(battery.hasValue(), "battery should be read");
        G733_ASSERT(battery->voltage_mv == 3925, "a reply that matches in one byte only should be skipped");
    }
}

void testG733ErrorReplies()
{
    // An error for our own request means offline
    const std::vector<std::vector<uint8_t>> own {
        { 0x10, 0xff, 0x8f, 0x08, 0x0a, 0x09, 0x00 }, // HID++ 1.0 (made up)
        { 0x11, 0xff, 0xff, 0x08, 0x0a, 0x05, 0x00, 0x00 }, // HID++ 2.0, captured with the G733 switched off
    };
    for (const auto& error : own) {
        G733MockHID hid;
        TestableG733 device(hid);
        hid.reads.push_back(error);
        auto battery = device.getBattery(nullptr);
        G733_ASSERT(!battery.hasValue(), "an error is not a battery level");
        G733_ASSERT(battery.error().code == DeviceError::Code::DeviceOffline, "an error for our request is offline");
    }

    // An error for another program's request says nothing about ours
    const std::vector<std::vector<uint8_t>> others {
        { 0x10, 0xff, 0x8f, 0x03, 0x11, 0x09, 0x00 },
        { 0x11, 0xff, 0xff, 0x03, 0x11, 0x05, 0x00, 0x00 },
        { 0x11, 0xff, 0xff, 0x08, 0x11, 0x05, 0x00, 0x00 },
        { 0x11, 0xff, 0xff, 0x03, 0x0a, 0x05, 0x00, 0x00 },
    };
    for (const auto& error : others) {
        G733MockHID hid;
        TestableG733 device(hid);
        hid.reads.push_back(error);
        hid.reads.push_back(G733_IN_USE);
        auto battery = device.getBattery(nullptr);
        G733_ASSERT(battery.hasValue(), "an error for another program should be skipped");
        G733_ASSERT(battery->voltage_mv == 3925, "and our own reply read");
    }
}

void testG733OnlyOtherRepliesTimesOut()
{
    G733MockHID hid;
    TestableG733 device(hid);
    hid.endless = true;
    hid.reads.push_back(G733_OTHER_FEATURE);
    const int timeout  = hsc_device_timeout;
    hsc_device_timeout = 20;
    auto battery       = device.getBattery(nullptr);
    hsc_device_timeout = timeout;
    G733_ASSERT(!battery.hasValue(), "no reply of our own is an error");
    G733_ASSERT(battery.error().code == DeviceError::Code::Timeout, "and that error is a timeout");
}

void testG733ZeroTimeoutStillReads()
{
    G733MockHID hid;
    TestableG733 device(hid);
    hid.reads.push_back(G733_IN_USE);
    const int timeout  = hsc_device_timeout;
    hsc_device_timeout = 0;
    auto battery       = device.getBattery(nullptr);
    hsc_device_timeout = timeout;
    G733_ASSERT(battery.hasValue(), "a reply that is already there is read with --timeout 0");

    hid.reads.push_back({ 0x11, 0xff, 0x01, 0x11, 0x1f, 0x20, 0x00, 0x00 });
    hid.reads.push_back(G733_IN_USE);
    hsc_device_timeout = 0;
    auto second        = device.getBattery(nullptr);
    auto none          = device.getBattery(nullptr);
    hsc_device_timeout = timeout;
    G733_ASSERT(second.hasValue() && second->voltage_mv == 3925, "also when another program's reply is before it");
    G733_ASSERT(!none.hasValue(), "and with nothing waiting it returns an error");
}

void runAllLogitechG733Tests()
{
    std::cout << "\n=== Logitech G733 Tests ===" << std::endl;
    testG733Battery();
    testG733SkipsOtherReplies();
    testG733ComparesBothBytes();
    testG733ErrorReplies();
    testG733OnlyOtherRepliesTimesOut();
    testG733ZeroTimeoutStillReads();
    std::cout << "  ✓ All Logitech G733 tests passed" << std::endl;
}

} // namespace headsetcontrol::testing
