#include "device_registry.hpp"
#include "devices/atk_neptune_n9_v2_ultra.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace headsetcontrol::testing {

class AtkTestFailure : public std::runtime_error {
public:
    explicit AtkTestFailure(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#define ATK_ASSERT(condition, message)                                           \
    do {                                                                         \
        if (!(condition))                                                        \
            throw AtkTestFailure(std::string("Assertion failed: ") + (message)); \
    } while (false)

using Bytes = std::vector<uint8_t>;

auto* const ATK_TEST_HANDLE = reinterpret_cast<hid_device*>(0x1);

Bytes atkReport(Bytes head)
{
    head.resize(AtkNeptuneN9V2Ultra::REPORT_LENGTH, 0);
    return head;
}

class AtkMockHID final : public HIDInterface {
public:
    bool fail_write = false;
    std::vector<Bytes> writes;
    std::deque<Bytes> pending;

    Result<void> write(hid_device*, std::span<const uint8_t> data) override
    {
        if (fail_write)
            return DeviceError::hidError("Simulated write error");
        writes.emplace_back(data.begin(), data.end());
        return {};
    }

    Result<void> write(hid_device* handle, std::span<const uint8_t> data, size_t size) override
    {
        return write(handle, data.first(size));
    }

    Result<size_t> readTimeout(hid_device*, std::span<uint8_t> data, int) override
    {
        if (pending.empty())
            return DeviceError::timeout("Simulated silence");
        const Bytes next = pending.front();
        pending.pop_front();
        std::fill(data.begin(), data.end(), uint8_t { 0 });
        std::copy_n(next.begin(), std::min(next.size(), data.size()), data.begin());
        return std::min(next.size(), data.size());
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this device");
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>, size_t) override
    {
        return DeviceError::notSupported("Not used by this device");
    }

    Result<size_t> getFeatureReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this device");
    }

    Result<size_t> getInputReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("Not used by this device");
    }
};

class TestableAtkNeptuneN9V2Ultra final : public AtkNeptuneN9V2Ultra {
public:
    explicit TestableAtkNeptuneN9V2Ultra(AtkMockHID& hid)
        : hid_(hid)
    {
    }

protected:
    HIDInterface& getHIDInterface() const override { return hid_; }

private:
    AtkMockHID& hid_;
};

void testAtkNeptuneN9V2UltraRegistered()
{
    auto* dev = DeviceRegistry::instance().getDevice(0x373b, 0x12d6);
    ATK_ASSERT(dev != nullptr, "ATK Neptune N9 V2 Ultra should be registered");
    ATK_ASSERT(dev->getDeviceName() == "ATK Neptune N9 V2 Ultra", "device name");
    ATK_ASSERT(dev->getCapabilities()
            == (B(CAP_BATTERY_STATUS) | B(CAP_SIDETONE) | B(CAP_INACTIVE_TIME) | B(CAP_EQUALIZER_PRESET)),
        "supported capabilities");
    ATK_ASSERT(dev->getReadableCapabilities() == B(CAP_EQUALIZER_PRESET), "equalizer preset is readable");
    ATK_ASSERT(dev->canRead(CAP_EQUALIZER_PRESET), "canRead equalizer preset");
    ATK_ASSERT(!dev->canRead(CAP_SIDETONE), "sidetone is write-only");
    ATK_ASSERT(dev->getSidetoneMode() == SidetoneMode::Levels, "multi-level sidetone");
    ATK_ASSERT(dev->getEqualizerPresetsCount() == 3, "three EQ presets");
    auto presets = dev->getEqualizerPresets();
    ATK_ASSERT(presets.has_value() && presets->presets.size() == 3, "preset names");
    ATK_ASSERT(presets->presets[0].name == "Music" && presets->presets[1].name == "Game"
            && presets->presets[2].name == "Custom",
        "Music, Game, Custom preset order");
    ATK_ASSERT(dev->getSupportedPlatforms() == (PLATFORM_LINUX | PLATFORM_WINDOWS), "Linux and Windows");

    for (enum capabilities cap : { CAP_BATTERY_STATUS, CAP_SIDETONE, CAP_INACTIVE_TIME, CAP_EQUALIZER_PRESET }) {
        auto detail = dev->getCapabilityDetail(cap);
        ATK_ASSERT(detail.usagepage == 0xff90 && detail.usageid == 0x01 && detail.interface_id == 0,
            "should select the 0xff90 vendor collection on interface 0");
    }
}

void testAtkNeptuneN9V2UltraDischarging()
{
    AtkMockHID hid;
    // Exact first 16 bytes captured on hardware at 90% battery (discharging)
    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x5a, 0x02, 0x01, 0x00, 0x00, 0x02,
        0x00, 0x04, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00 }));

    TestableAtkNeptuneN9V2Ultra device(hid);
    auto battery = device.getBattery(ATK_TEST_HANDLE);
    ATK_ASSERT(battery.hasValue(), "battery read should succeed");
    ATK_ASSERT(battery->level_percent == 90, "55 65 5a 02 is 90%");
    ATK_ASSERT(battery->status == BATTERY_AVAILABLE, "status byte 0x02 is discharging");

    ATK_ASSERT(hid.writes.size() == 1, "one request");
    const Bytes& request = hid.writes.front();
    ATK_ASSERT(request.size() == AtkNeptuneN9V2Ultra::REPORT_LENGTH, "64-byte request");
    ATK_ASSERT(request[0] == 0x55 && request[1] == 0x65 && request[2] == 0x01 && request[3] == 0x00,
        "request is 55 65 01 00 ...");
}

void testAtkNeptuneN9V2UltraCharging()
{
    AtkMockHID hid;
    // Exact reply captured on hardware while charging at 100%
    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x64, 0x03, 0x01, 0x00, 0x00, 0x02,
        0x00, 0x04, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x03 }));

    TestableAtkNeptuneN9V2Ultra device(hid);
    auto battery = device.getBattery(ATK_TEST_HANDLE);
    ATK_ASSERT(battery.hasValue(), "charging battery read should succeed");
    ATK_ASSERT(battery->level_percent == 100, "55 65 64 03 is 100%");
    ATK_ASSERT(battery->status == BATTERY_CHARGING, "status byte 0x03 is charging");
}

void testAtkNeptuneN9V2UltraSkipsUnrelatedReports()
{
    AtkMockHID hid;
    hid.pending.push_back(Bytes { 0x55, 0x65, 0x37, 0x02 }); // truncated report (< 5 bytes)
    hid.pending.push_back(atkReport({ 0x55, 0x00, 0x01 })); // heartbeat
    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x37, 0x05 })); // other telemetry field
    hid.pending.push_back(atkReport({ 0x54, 0x65, 0x37, 0x02 })); // wrong report id
    hid.pending.push_back(atkReport({ 0x55, 0x64, 0x37, 0x02 })); // wrong message type
    // Exact reply captured on hardware after unplugging at 100%
    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x64, 0x02, 0x01, 0x00, 0x00, 0x02,
        0x00, 0x04, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x03 }));

    TestableAtkNeptuneN9V2Ultra device(hid);
    auto battery = device.getBattery(ATK_TEST_HANDLE);
    ATK_ASSERT(battery.hasValue() && battery->level_percent == 100 && battery->status == BATTERY_AVAILABLE,
        "unrelated reports are skipped before the battery reply");
}

void testAtkNeptuneN9V2UltraInvalidPercentage()
{
    AtkMockHID hid;
    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x65, 0x02 })); // 101%

    TestableAtkNeptuneN9V2Ultra device(hid);
    auto battery = device.getBattery(ATK_TEST_HANDLE);
    ATK_ASSERT(battery.hasError() && battery.error().code == DeviceError::Code::ProtocolError,
        "percentage above 100 returns protocol error");
}

void testAtkNeptuneN9V2UltraPoweredOffTimeout()
{
    AtkMockHID hid;
    TestableAtkNeptuneN9V2Ultra device(hid);
    auto battery = device.getBattery(ATK_TEST_HANDLE);
    ATK_ASSERT(battery.hasError() && battery.error().code == DeviceError::Code::Timeout,
        "silence while powered off returns timeout error, not 0%");
}

void testAtkNeptuneN9V2UltraSidetone()
{
    AtkMockHID hid;
    TestableAtkNeptuneN9V2Ultra device(hid);

    // Off: 55 07 01 00 00 ...
    auto off = device.setSidetone(ATK_TEST_HANDLE, 0);
    ATK_ASSERT(off.hasValue() && off->is_muted && off->device_level == 0 && off->current_level == 0, "sidetone off");
    ATK_ASSERT(hid.writes.back().size() == AtkNeptuneN9V2Ultra::REPORT_LENGTH, "64-byte sidetone write");
    ATK_ASSERT(hid.writes.back()[0] == 0x55 && hid.writes.back()[1] == 0x07 && hid.writes.back()[2] == 0x01
            && hid.writes.back()[3] == 0x00 && hid.writes.back()[4] == 0x00,
        "sidetone off packet");

    // Four equal buckets across 1..128 -> device levels 1..4 with enable byte 0x01
    struct Case {
        uint8_t input;
        uint8_t expected_device;
    };
    for (const auto& c : { Case { 1, 1 }, Case { 32, 1 }, Case { 33, 2 }, Case { 64, 2 },
             Case { 65, 3 }, Case { 96, 3 }, Case { 97, 4 }, Case { 128, 4 } }) {
        auto res = device.setSidetone(ATK_TEST_HANDLE, c.input);
        ATK_ASSERT(res.hasValue() && !res->is_muted && res->device_level == c.expected_device,
            "sidetone bucket mapping");
        const Bytes& pkt = hid.writes.back();
        ATK_ASSERT(pkt[0] == 0x55 && pkt[1] == 0x07 && pkt[2] == 0x01 && pkt[3] == 0x01 && pkt[4] == c.expected_device,
            "sidetone enabled packet");
    }

    const size_t writes_before = hid.writes.size();
    auto invalid               = device.setSidetone(ATK_TEST_HANDLE, 129);
    ATK_ASSERT(invalid.hasError() && invalid.error().code == DeviceError::Code::InvalidParameter,
        "sidetone above 128 rejected");
    ATK_ASSERT(hid.writes.size() == writes_before, "invalid sidetone sends nothing");

    hid.fail_write  = true;
    auto write_fail = device.setSidetone(ATK_TEST_HANDLE, 64);
    ATK_ASSERT(write_fail.hasError() && write_fail.error().code == DeviceError::Code::HIDError,
        "sidetone propagates write error");
}

void testAtkNeptuneN9V2UltraInactiveTime()
{
    AtkMockHID hid;
    TestableAtkNeptuneN9V2Ultra device(hid);

    struct Case {
        uint8_t requested;
        uint8_t expected_code;
        uint8_t expected_minutes;
    };
    for (const auto& c : { Case { 0, 0xff, 0 }, Case { 1, 0x01, 15 }, Case { 15, 0x01, 15 },
             Case { 16, 0x02, 20 }, Case { 20, 0x02, 20 }, Case { 25, 0x04, 30 }, Case { 30, 0x04, 30 },
             Case { 45, 0x09, 60 }, Case { 60, 0x09, 60 }, Case { 90, 0x09, 60 } }) {
        auto res = device.setInactiveTime(ATK_TEST_HANDLE, c.requested);
        ATK_ASSERT(res.hasValue() && res->minutes == c.expected_minutes && res->max_minutes == 60,
            "inactive time rounded to supported step");
        const Bytes& pkt = hid.writes.back();
        ATK_ASSERT(pkt.size() == AtkNeptuneN9V2Ultra::REPORT_LENGTH && pkt[0] == 0x55 && pkt[1] == 0x23
                && pkt[2] == 0x01 && pkt[3] == c.expected_code && pkt[4] == 0x00,
            "inactive time packet");
    }

    hid.fail_write  = true;
    auto write_fail = device.setInactiveTime(ATK_TEST_HANDLE, 20);
    ATK_ASSERT(write_fail.hasError() && write_fail.error().code == DeviceError::Code::HIDError,
        "inactive time propagates write error");
}

void testAtkNeptuneN9V2UltraEqualizerPreset()
{
    AtkMockHID hid;
    TestableAtkNeptuneN9V2Ultra device(hid);

    for (uint8_t preset : { uint8_t { 0 }, uint8_t { 1 }, uint8_t { 2 } }) {
        auto set_res = device.setEqualizerPreset(ATK_TEST_HANDLE, preset);
        ATK_ASSERT(set_res.hasValue() && set_res->preset == preset && set_res->total_presets == 3,
            "set EQ preset");
        const Bytes& pkt = hid.writes.back();
        ATK_ASSERT(pkt.size() == AtkNeptuneN9V2Ultra::REPORT_LENGTH && pkt[0] == 0x55 && pkt[1] == 0x21
                && pkt[2] == 0x01 && pkt[3] == preset && pkt[4] == 0x00,
            "EQ preset write packet");

        // Exact status replies captured on hardware for Music (00), Game (01), Custom (02)
        hid.pending.push_back(atkReport({ 0x55, 0x65, 0x64, 0x02, preset, 0x00, 0x00, 0x02,
            0x00, 0x00, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x03 }));
        auto get_res = device.getEqualizerPreset(ATK_TEST_HANDLE);
        ATK_ASSERT(get_res.hasValue() && get_res->preset == preset && get_res->total_presets == 3,
            "read back EQ preset from byte 4");
    }

    const size_t writes_before = hid.writes.size();
    auto invalid_set           = device.setEqualizerPreset(ATK_TEST_HANDLE, 3);
    ATK_ASSERT(invalid_set.hasError() && invalid_set.error().code == DeviceError::Code::InvalidParameter,
        "preset >= 3 rejected");
    ATK_ASSERT(hid.writes.size() == writes_before, "invalid preset sends nothing");

    hid.pending.push_back(atkReport({ 0x55, 0x65, 0x64, 0x02, 0x03 }));
    auto invalid_get = device.getEqualizerPreset(ATK_TEST_HANDLE);
    ATK_ASSERT(invalid_get.hasError() && invalid_get.error().code == DeviceError::Code::ProtocolError,
        "unknown preset byte in status reply returns protocol error");

    hid.fail_write  = true;
    auto write_fail = device.setEqualizerPreset(ATK_TEST_HANDLE, 1);
    ATK_ASSERT(write_fail.hasError() && write_fail.error().code == DeviceError::Code::HIDError,
        "EQ preset propagates write error");
}

void runAllAtkNeptuneN9V2UltraTests()
{
    std::cout << "\n=== ATK Neptune N9 V2 Ultra Tests ===" << std::endl;
    testAtkNeptuneN9V2UltraRegistered();
    testAtkNeptuneN9V2UltraDischarging();
    testAtkNeptuneN9V2UltraCharging();
    testAtkNeptuneN9V2UltraSkipsUnrelatedReports();
    testAtkNeptuneN9V2UltraInvalidPercentage();
    testAtkNeptuneN9V2UltraPoweredOffTimeout();
    testAtkNeptuneN9V2UltraSidetone();
    testAtkNeptuneN9V2UltraInactiveTime();
    testAtkNeptuneN9V2UltraEqualizerPreset();
    std::cout << "  ATK Neptune N9 V2 Ultra tests passed" << std::endl;
}

} // namespace headsetcontrol::testing
