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
    std::vector<Bytes> writes;
    std::deque<Bytes> pending;

    Result<void> write(hid_device*, std::span<const uint8_t> data) override
    {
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
    ATK_ASSERT(dev->getCapabilities() == B(CAP_BATTERY_STATUS), "battery is the only capability");
    ATK_ASSERT(dev->getSupportedPlatforms() == (PLATFORM_LINUX | PLATFORM_WINDOWS), "Linux and Windows");

    auto detail = dev->getCapabilityDetail(CAP_BATTERY_STATUS);
    ATK_ASSERT(detail.usagepage == 0xff90 && detail.usageid == 0x01 && detail.interface_id == 0,
        "should select the 0xff90 vendor collection on interface 0");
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

void runAllAtkNeptuneN9V2UltraTests()
{
    std::cout << "\n=== ATK Neptune N9 V2 Ultra Tests ===" << std::endl;
    testAtkNeptuneN9V2UltraRegistered();
    testAtkNeptuneN9V2UltraDischarging();
    testAtkNeptuneN9V2UltraCharging();
    testAtkNeptuneN9V2UltraSkipsUnrelatedReports();
    testAtkNeptuneN9V2UltraInvalidPercentage();
    testAtkNeptuneN9V2UltraPoweredOffTimeout();
    std::cout << "  ATK Neptune N9 V2 Ultra tests passed" << std::endl;
}

} // namespace headsetcontrol::testing
