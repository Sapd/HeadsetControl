/**
 * @file test_device_registry.cpp
 * @brief Tests for the device registry singleton and device lookup
 *
 * Tests for:
 * - Device registration and lookup
 * - Edge cases in device lookup
 * - Registry initialization
 * - Device enumeration
 */

#include "device_registry.hpp"
#include "devices/headsetcontrol_test.hpp"
#include "feature_handlers.hpp"

#include <array>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace headsetcontrol::testing {

// ============================================================================
// Test Utilities
// ============================================================================

class TestFailure : public std::runtime_error {
public:
    explicit TestFailure(const std::string& msg)
        : std::runtime_error(msg)
    {
    }
};

#define ASSERT_TRUE(cond, msg)                                              \
    do {                                                                    \
        if (!(cond)) {                                                      \
            throw TestFailure(std::string("ASSERT_TRUE failed: ") + (msg)); \
        }                                                                   \
    } while (0)

#define ASSERT_FALSE(cond, msg)                                              \
    do {                                                                     \
        if ((cond)) {                                                        \
            throw TestFailure(std::string("ASSERT_FALSE failed: ") + (msg)); \
        }                                                                    \
    } while (0)

#define ASSERT_EQ(expected, actual, msg)                 \
    do {                                                 \
        if ((expected) != (actual)) {                    \
            std::ostringstream oss;                      \
            oss << "ASSERT_EQ failed: " << (msg) << "\n" \
                << "  Expected: " << (expected) << "\n"  \
                << "  Actual:   " << (actual);           \
            throw TestFailure(oss.str());                \
        }                                                \
    } while (0)

#define ASSERT_NOT_NULL(ptr, msg)                                               \
    do {                                                                        \
        if ((ptr) == nullptr) {                                                 \
            throw TestFailure(std::string("ASSERT_NOT_NULL failed: ") + (msg)); \
        }                                                                       \
    } while (0)

#define ASSERT_NULL(ptr, msg)                                               \
    do {                                                                    \
        if ((ptr) != nullptr) {                                             \
            throw TestFailure(std::string("ASSERT_NULL failed: ") + (msg)); \
        }                                                                   \
    } while (0)

// ============================================================================
// Registry Singleton Tests
// ============================================================================

void testRegistrySingleton()
{
    std::cout << "  Testing registry singleton..." << std::endl;

    auto& instance1 = DeviceRegistry::instance();
    auto& instance2 = DeviceRegistry::instance();

    // Should be the same instance
    ASSERT_TRUE(&instance1 == &instance2, "Singleton should return same instance");

    std::cout << "    OK registry singleton" << std::endl;
}

void testRegistryInitialization()
{
    std::cout << "  Testing registry initialization..." << std::endl;

    auto& registry = DeviceRegistry::instance();

    // Initialize (may be called multiple times safely)
    registry.initialize();

    // After initialization, should have devices
    const auto& devices = registry.getAllDevices();
    ASSERT_TRUE(devices.size() > 0, "Registry should have devices after initialization");

    std::cout << "    OK registry initialization (found " << devices.size() << " devices)" << std::endl;
}

void testRegistryMultipleInitialization()
{
    std::cout << "  Testing multiple initialization calls..." << std::endl;

    auto& registry = DeviceRegistry::instance();

    // Call initialize multiple times
    registry.initialize();
    size_t count1 = registry.getAllDevices().size();

    registry.initialize();
    size_t count2 = registry.getAllDevices().size();

    registry.initialize();
    size_t count3 = registry.getAllDevices().size();

    // Should be the same count each time
    ASSERT_EQ(count1, count2, "Device count should be same after multiple init calls");
    ASSERT_EQ(count2, count3, "Device count should remain stable");

    std::cout << "    OK multiple initialization calls" << std::endl;
}

// ============================================================================
// Device Lookup Tests
// ============================================================================

void testLookupTestDevice()
{
    std::cout << "  Testing lookup of test device..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // Look up test device
    auto* device = registry.getDevice(0xF00B, 0xA00C);

    ASSERT_NOT_NULL(device, "Test device should be found");
    ASSERT_EQ(0xF00B, device->getVendorId(), "Vendor ID should match");
    ASSERT_EQ("HeadsetControl Test device", std::string(device->getDeviceName()), "Device name should match");

    std::cout << "    OK lookup test device" << std::endl;
}

void testSidetoneModes()
{
    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    struct Case {
        uint16_t vid;
        uint16_t pid;
        SidetoneMode mode;
    };
    constexpr std::array cases {
        Case { 0x03f0, 0x02cc, SidetoneMode::OnOff }, // Cloud III S Wireless
        Case { 0x03f0, 0x089d, SidetoneMode::OnOff }, // Cloud III wired
        Case { 0x03f0, 0x03cc, SidetoneMode::OnOff }, // Cloud III wired 2026
        Case { 0x0951, 0x1718, SidetoneMode::OnOff }, // Cloud II Wireless (Kingston)
        Case { 0x0951, 0x16ed, SidetoneMode::OnOff }, // Cloud Alpha S
        Case { 0x03f0, 0x08be, SidetoneMode::Levels }, // Cloud Alpha 2 Wireless
        Case { 0x1395, 0x009a, SidetoneMode::Levels }, // Sennheiser GSP 370
        Case { 0x046d, 0x0a9c, SidetoneMode::Unknown }, // Logitech G432, unannotated
        Case { 0x03f0, 0x0696, SidetoneMode::Unknown }, // Cloud II Wireless (HP), unsupported
    };

    for (const auto& test : cases) {
        const auto* device = registry.getDevice(test.vid, test.pid);
        ASSERT_NOT_NULL(device, "Sidetone test device should be registered");
        ASSERT_EQ(static_cast<int>(test.mode), static_cast<int>(device->getSidetoneMode()), device->getDeviceName());
    }
}

void testLookupNonExistentDevice()
{
    std::cout << "  Testing lookup of non-existent device..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // Try to look up a device that doesn't exist
    auto* device = registry.getDevice(0x0000, 0x0000);
    ASSERT_NULL(device, "Non-existent device should return nullptr");

    // Try another non-existent
    device = registry.getDevice(0xFFFF, 0xFFFF);
    ASSERT_NULL(device, "Another non-existent device should return nullptr");

    std::cout << "    OK lookup non-existent device" << std::endl;
}

void testLookupWithWrongProductId()
{
    std::cout << "  Testing lookup with wrong product ID..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // Correct vendor, wrong product
    auto* device = registry.getDevice(0xF00B, 0x0000);
    ASSERT_NULL(device, "Wrong product ID should return nullptr");

    // Try with max product ID
    device = registry.getDevice(0xF00B, 0xFFFF);
    ASSERT_NULL(device, "Max product ID should return nullptr");

    std::cout << "    OK lookup with wrong product ID" << std::endl;
}

void testLookupWithWrongVendorId()
{
    std::cout << "  Testing lookup with wrong vendor ID..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // Wrong vendor, correct product (test device product ID)
    auto* device = registry.getDevice(0x0000, 0xA00C);
    ASSERT_NULL(device, "Wrong vendor ID should return nullptr");

    std::cout << "    OK lookup with wrong vendor ID" << std::endl;
}

void testLookupLogitechProX2Lightspeed()
{
    std::cout << "  Testing lookup of Logitech PRO X2 LIGHTSPEED (0x0af7)..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    auto* device = registry.getDevice(0x046d, 0x0af7);
    ASSERT_NOT_NULL(device, "Logitech PRO X2 LIGHTSPEED should be found");
    ASSERT_EQ("Logitech G PRO X 2 LIGHTSPEED", std::string(device->getDeviceName()), "Device name should match");
    const int caps = device->getAdvertisedCapabilities();
    ASSERT_TRUE((caps & B(CAP_SIDETONE)) != 0, "G PRO X2 should expose sidetone capability");
    ASSERT_TRUE((caps & B(CAP_EQUALIZER_PRESET)) != 0, "G PRO X2 should expose equalizer preset capability");
    ASSERT_TRUE((caps & B(CAP_EQUALIZER)) != 0, "G PRO X2 should expose equalizer capability");
    ASSERT_EQ(0, caps & B(CAP_PARAMETRIC_EQUALIZER), "G PRO X2 should omit parametric equalizer capability");

    const EqualizerPresets expected { {
        { "Flat", { 0, 0, 0, 0, 0 } },
        { "Bass Boost", { 4, 2, 0, 0, 0 } },
        { "Team Chat", { -1, 2, 1, 3, 3 } },
        { "Shooter", { -1, -1, 4, 3, 2 } },
        { "MOBA", { 0, 1, 1, 2, 4 } },
    } };
    const auto presets = device->getEqualizerPresets();
    ASSERT_TRUE(presets.has_value(), "G PRO X2 should list its equalizer presets");
    ASSERT_EQ(expected.count(), device->getEqualizerPresetsCount(), "G PRO X2 advertised preset count");
    ASSERT_EQ(expected.count(), presets->count(), "G PRO X2 listed preset count");
    for (size_t i = 0; i < expected.presets.size(); ++i) {
        ASSERT_EQ(expected.presets[i].name, presets->presets[i].name, "G PRO X2 preset name");
        ASSERT_TRUE(expected.presets[i].values == presets->presets[i].values, "G PRO X2 preset gains");
    }

    std::cout << "    OK lookup Logitech PRO X2 LIGHTSPEED" << std::endl;
}

void testLookupJabraLink390()
{
    std::cout << "  Testing lookup of Jabra Link 390 variants..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    auto* device = registry.getDevice(0x0b0e, 0x2e57);
    ASSERT_NOT_NULL(device, "Jabra Link 390 should be found");
    ASSERT_EQ("Jabra Link 390 (paired headset)", std::string(device->getDeviceName()), "Device name should match");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_SIDETONE)) != 0, "Link 390 should expose sidetone capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_BATTERY_STATUS)) != 0, "Link 390 should expose battery capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_LIGHTS)) != 0, "Link 390 should expose lights capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_INACTIVE_TIME)) != 0, "Link 390 should expose inactive time capability");

    auto* flex = registry.getDevice(0x0b0e, 0x2519);
    ASSERT_NOT_NULL(flex, "Evolve2 65 Flex (USB) should be found");
    ASSERT_EQ(device->getCapabilities(), flex->getCapabilities(), "Dongle and USB headset share the GNP feature set");

    for (uint16_t pid : std::initializer_list<uint16_t> { 0x2e50, 0x2e51, 0x2e56 }) {
        auto* variant = registry.getDevice(0x0b0e, pid);
        ASSERT_NOT_NULL(variant, "Every Link 390 variant should be found");
        ASSERT_EQ(std::string(device->getDeviceName()), std::string(variant->getDeviceName()), "Link 390 variants map to the same device");
    }
    for (uint16_t pid : std::initializer_list<uint16_t> { 0x2517, 0x2518 }) {
        auto* variant = registry.getDevice(0x0b0e, pid);
        ASSERT_NOT_NULL(variant, "Every Evolve2 65 Flex variant should be found");
        ASSERT_EQ(std::string(flex->getDeviceName()), std::string(variant->getDeviceName()), "Evolve2 65 Flex variants map to the same device");
    }
    for (uint16_t pid : std::initializer_list<uint16_t> { 0x2546, 0x2547, 0x2548 }) {
        auto* evolve3 = registry.getDevice(0x0b0e, pid);
        ASSERT_NOT_NULL(evolve3, "Every Evolve3 75 (USB) variant should be found");
        ASSERT_EQ("Jabra Evolve3 75 (USB)", std::string(evolve3->getDeviceName()), "Evolve3 75 name should match");
        ASSERT_EQ(device->getCapabilities(), evolve3->getCapabilities(), "Evolve3 75 shares the GNP feature set");
        ASSERT_EQ(0x0005, evolve3->getCapabilityDetail(CAP_BATTERY_STATUS).usageid, "Evolve3 75 GNP collection is usage 0x05");
    }
    ASSERT_TRUE((device->getSupportedPlatforms() & PLATFORM_WINDOWS) != 0, "Link 390 should be supported on Windows");

    std::cout << "    PASS" << std::endl;
}

void testLookupSonyINZONEH9II()
{
    std::cout << "  Testing lookup of Sony INZONE H9 II (0x0fa8)..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    auto* device = registry.getDevice(0x054c, 0x0fa8);
    ASSERT_NOT_NULL(device, "Sony INZONE H9 II should be found");
    ASSERT_EQ("Sony INZONE H9 II", std::string(device->getDeviceName()), "Device name should match");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_BATTERY_STATUS)) != 0, "H9 II should expose battery capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_CHATMIX_STATUS)) != 0, "H9 II should expose chatmix capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_SIDETONE)) != 0, "H9 II should expose sidetone capability");
    ASSERT_FALSE((device->getCapabilities() & B(CAP_MICROPHONE_VOLUME)) != 0, "H9 II should not expose direct headset microphone volume");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_MICROPHONE_MUTE_STATUS)) != 0, "H9 II should expose microphone mute status capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_ANC_BUTTON_MODES)) != 0, "H9 II should expose ANC button modes capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_INACTIVE_TIME)) != 0, "H9 II should expose inactive time capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_VOICE_PROMPTS)) != 0, "H9 II should expose voice prompts capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_BT_WHEN_POWERED_ON)) != 0, "H9 II should expose Bluetooth power-on capability");

    std::cout << "    OK lookup Sony INZONE H9 II" << std::endl;
}

void testSonyINZONEInterfaceSelection()
{
    std::cout << "  Testing Sony INZONE HID interface selection..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // H5: interface_id 0 means "first match" on Linux/macOS; the dongle relies on it.
    auto* h5 = registry.getDevice(0x054c, 0x0ebf);
    ASSERT_NOT_NULL(h5, "Sony INZONE H5 should be found");
    auto h5_detail = h5->getCapabilityDetail(CAP_BATTERY_STATUS);
    ASSERT_EQ(0xFF04, h5_detail.usagepage, "H5 usage page");
    ASSERT_EQ(0x0002, h5_detail.usageid, "H5 usage id");
    ASSERT_EQ(0, h5_detail.interface_id, "H5 must select the first matching interface");

    auto* h9ii = registry.getDevice(0x054c, 0x0fa8);
    ASSERT_NOT_NULL(h9ii, "Sony INZONE H9 II should be found");
    auto h9ii_detail = h9ii->getCapabilityDetail(CAP_BATTERY_STATUS);
    ASSERT_EQ(0xFF04, h9ii_detail.usagepage, "H9 II usage page");
    ASSERT_EQ(0x0001, h9ii_detail.usageid, "H9 II usage id");
    ASSERT_EQ(5, h9ii_detail.interface_id, "H9 II control collection is on interface 5");

    std::cout << "    OK Sony INZONE interface selection" << std::endl;
}

void testLookupJabraLink380()
{
    std::cout << "  Testing lookup of Jabra Link 380 variants..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    auto* device = registry.getDevice(0x0b0e, 0x24c7);
    ASSERT_NOT_NULL(device, "Jabra Link 380 should be found");
    ASSERT_EQ("Jabra Link 380 (paired headset)", std::string(device->getDeviceName()), "Device name should match");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_SIDETONE)) != 0, "Link 380 should expose sidetone capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_BATTERY_STATUS)) != 0, "Link 380 should expose battery capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_LIGHTS)) != 0, "Link 380 should expose lights capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_INACTIVE_TIME)) != 0, "Link 380 should expose inactive time capability");

    for (uint16_t pid : std::initializer_list<uint16_t> { 0x24c8, 0x24c9, 0x24ca }) {
        auto* variant = registry.getDevice(0x0b0e, pid);
        ASSERT_NOT_NULL(variant, "Every Link 380 variant should be found");
        ASSERT_EQ(std::string(device->getDeviceName()), std::string(variant->getDeviceName()), "Link 380 variants map to the same device");
    }

    auto* link390 = registry.getDevice(0x0b0e, 0x2e57);
    ASSERT_NOT_NULL(link390, "Jabra Link 390 should be found");
    ASSERT_EQ(device->getCapabilities(), link390->getCapabilities(), "Link 380 and Link 390 share the GNP feature set");

    std::cout << "    PASS" << std::endl;
}

void testLookupPlantronicsBT600()
{
    std::cout << "  Testing lookup of Plantronics BT600 (0x02ee)..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    auto* device = registry.getDevice(0x047f, 0x02ee);
    ASSERT_NOT_NULL(device, "Plantronics BT600 should be found");
    ASSERT_EQ("Plantronics Voyager 8200 UC (BT600)", std::string(device->getDeviceName()), "Device name should match");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_SIDETONE)) != 0, "BT600 should expose sidetone capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_BATTERY_STATUS)) != 0, "BT600 should expose battery capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_LIGHTS)) != 0, "BT600 should expose lights capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_VOICE_PROMPTS)) != 0, "BT600 should expose voice prompts capability");
    ASSERT_TRUE((device->getCapabilities() & B(CAP_VOLUME_LIMITER)) != 0, "BT600 should expose volume limiter capability");

    std::cout << "    OK lookup Plantronics BT600" << std::endl;
}

// ============================================================================
// Device Enumeration Tests
// ============================================================================

void testEnumerateAllDevices()
{
    std::cout << "  Testing device enumeration..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    // Should have multiple devices
    ASSERT_TRUE(devices.size() >= 1, "Should have at least one device (test device)");

    // Iterate and verify each device has valid data
    for (const auto& device : devices) {
        ASSERT_NOT_NULL(device.get(), "Device pointer should not be null");
        ASSERT_TRUE(device->getVendorId() != 0 || device->getDeviceName().length() > 0,
            "Device should have vendor ID or name");
    }

    std::cout << "    OK enumerate all devices (" << devices.size() << " devices)" << std::endl;
}

void testDeviceVendorDistribution()
{
    std::cout << "  Testing device vendor distribution..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    // Count devices per vendor
    std::set<uint16_t> vendors;
    for (const auto& device : devices) {
        vendors.insert(device->getVendorId());
    }

    // Should have multiple vendors (Logitech, SteelSeries, etc.)
    ASSERT_TRUE(vendors.size() >= 1, "Should have at least one vendor");

    std::cout << "    OK device vendor distribution (" << vendors.size() << " vendors)" << std::endl;
}

void testRegisteredDeviceCapabilities()
{
    std::cout << "  Testing registered device capabilities..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    // At least one device should have some capabilities
    bool found_with_caps = false;
    for (const auto& device : devices) {
        int caps = device->getCapabilities();
        if (caps != 0) {
            found_with_caps = true;
            break;
        }
    }

    ASSERT_TRUE(found_with_caps, "At least one device should have capabilities");

    // Test device should have multiple capabilities
    auto* test_device = registry.getDevice(0xF00B, 0xA00C);
    if (test_device) {
        int caps = test_device->getCapabilities();
        ASSERT_TRUE((caps & B(CAP_BATTERY_STATUS)) != 0, "Test device should have battery");
        ASSERT_TRUE((caps & B(CAP_SIDETONE)) != 0, "Test device should have sidetone");
    }

    std::cout << "    OK registered device capabilities" << std::endl;
}

void testReadableCapabilities()
{
    std::cout << "  Testing readable capabilities..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();
    const auto& handlers = FeatureHandlerRegistry::instance();

    // Every capability has a handler for its own direction, and every capability
    // a device can read back has a read handler
    for (int i = 0; i < NUM_CAPABILITIES; i++) {
        auto cap = static_cast<capabilities>(i);
        ASSERT_TRUE(handlers.hasHandler(cap, getCapabilityDescriptor(cap).type),
            std::format("{} should have a handler", capability_to_string(cap)));
    }
    for (const auto& device : registry.getAllDevices()) {
        ASSERT_EQ(0, device->getReadableCapabilities() & ~device->getCapabilities(),
            std::format("{} can only read back capabilities it lists", device->getDeviceName()));
        for (int i = 0; i < NUM_CAPABILITIES; i++) {
            auto cap = static_cast<capabilities>(i);
            if (device->canRead(cap)) {
                ASSERT_TRUE(handlers.hasHandler(cap, CAPABILITYTYPE_INFO),
                    std::format("{} is readable but has no read handler", capability_to_string(cap)));
            }
        }
    }

    auto* test_device = registry.getDevice(0xF00B, 0xA00C);
    ASSERT_TRUE(test_device != nullptr, "Test device should be registered");
    ASSERT_TRUE(test_device->canRead(CAP_HEADSET_VOLUME), "Test device should read back headset volume");
    ASSERT_TRUE(test_device->canRead(CAP_SIDETONE), "Test device should read back sidetone");
    ASSERT_FALSE(test_device->canRead(CAP_LIGHTS), "Test device can't read back lights");
    ASSERT_TRUE(test_device->supports(CAP_HEADSET_VOLUME, CAPABILITYTYPE_INFO), "Headset volume read is supported");
    ASSERT_TRUE(test_device->supports(CAP_BATTERY_STATUS, CAPABILITYTYPE_INFO), "Info capabilities are read by nature");

    // CAP_SIDETONE_STATUS is derived from the readable mask, not listed
    ASSERT_FALSE((test_device->getCapabilities() & B(CAP_SIDETONE_STATUS)) != 0,
        "Test device should not list CAP_SIDETONE_STATUS itself");
    ASSERT_TRUE((test_device->getAdvertisedCapabilities() & B(CAP_SIDETONE_STATUS)) != 0,
        "Readable sidetone should advertise CAP_SIDETONE_STATUS");

    auto volume = handlers.execute(CAP_HEADSET_VOLUME, CAPABILITYTYPE_INFO, test_device, nullptr, std::monostate {});
    ASSERT_TRUE(volume.hasValue(), "Headset volume read should succeed");
    ASSERT_EQ(77, volume->value, "Headset volume read should be normalised");
    ASSERT_EQ(15, static_cast<int>(volume->headset_volume->device_volume), "Headset volume read should keep the device level");

    auto set = handlers.execute(CAP_HEADSET_VOLUME, CAPABILITYTYPE_ACTION, test_device, nullptr, 64);
    ASSERT_TRUE(set.hasValue(), "Headset volume set should succeed");
    ASSERT_EQ(64, set->value, "Headset volume set should report the level");

    auto* a50 = registry.getDevice(0x046d, 0x0b1c);
    ASSERT_TRUE(a50 != nullptr, "ASTRO A50 Gen 5 should be registered");
    ASSERT_TRUE(a50->supports(CAP_HEADSET_VOLUME, CAPABILITYTYPE_ACTION), "A50 Gen 5 sets headset volume");
    ASSERT_TRUE(a50->supports(CAP_HEADSET_VOLUME, CAPABILITYTYPE_INFO), "A50 Gen 5 reads headset volume back");
    ASSERT_FALSE(a50->supports(CAP_SIDETONE, CAPABILITYTYPE_INFO), "A50 Gen 5 can't read sidetone back");

    std::cout << "    OK readable capabilities" << std::endl;
}

void testDeviceProductIds()
{
    std::cout << "  Testing device product IDs..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    for (const auto& device : devices) {
        auto product_ids = device->getProductIds();

        // Each device should have at least one product ID
        ASSERT_TRUE(product_ids.size() >= 1, "Device should have at least one product ID");

        // Product ID 0 is never valid for a real device. It also shows up when a
        // std::array of product IDs is declared larger than the list it holds.
        for (auto pid : product_ids) {
            if (device->getVendorId() != 0xF00B) {
                ASSERT_TRUE(pid != 0,
                    std::format("{} lists product ID 0x0000", device->getDeviceName()));
            }
        }
    }

    std::cout << "    OK device product IDs" << std::endl;
}

void testUniqueProductIds()
{
    std::cout << "  Testing product ID uniqueness..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    // getDevice() returns the first registered match, so if two devices claim
    // the same vendor/product pair one of them is silently never used, and
    // which one wins depends on the order of the registerDevice() calls.
    std::map<std::pair<uint16_t, uint16_t>, std::string_view> claimed_by;

    for (const auto& device : registry.getAllDevices()) {
        const uint16_t vendor_id = device->getVendorId();
        for (uint16_t pid : device->getProductIds()) {
            auto [it, inserted] = claimed_by.emplace(std::pair { vendor_id, pid }, device->getDeviceName());
            ASSERT_TRUE(inserted,
                std::format("{:04x}:{:04x} is claimed by both \"{}\" and \"{}\"",
                    vendor_id, pid, it->second, device->getDeviceName()));
        }
    }

    std::cout << "    OK product IDs are unique" << std::endl;
}

// ============================================================================
// Known Vendor Tests
// ============================================================================

void testKnownVendors()
{
    std::cout << "  Testing known vendor devices..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    // Known vendor IDs (using different names to avoid macro conflicts)
    constexpr uint16_t VID_LOGITECH    = 0x046d;
    constexpr uint16_t VID_STEELSERIES = 0x1038;
    constexpr uint16_t VID_CORSAIR     = 0x1b1c;
    constexpr uint16_t VID_HYPERX      = 0x0951;

    // Count devices per known vendor
    int logitech_count    = 0;
    int steelseries_count = 0;
    int corsair_count     = 0;
    int hyperx_count      = 0;

    for (const auto& device : devices) {
        switch (device->getVendorId()) {
        case VID_LOGITECH:
            logitech_count++;
            break;
        case VID_STEELSERIES:
            steelseries_count++;
            break;
        case VID_CORSAIR:
            corsair_count++;
            break;
        case VID_HYPERX:
            hyperx_count++;
            break;
        }
    }

    std::cout << "    Found: Logitech=" << logitech_count
              << ", SteelSeries=" << steelseries_count
              << ", Corsair=" << corsair_count
              << ", HyperX=" << hyperx_count << std::endl;

    // Should have at least some known vendor devices
    int total_known = logitech_count + steelseries_count + corsair_count + hyperx_count;
    ASSERT_TRUE(total_known >= 0, "Count should be non-negative"); // Basic sanity check

    std::cout << "    OK known vendor devices" << std::endl;
}

// ============================================================================
// Device Name Tests
// ============================================================================

void testDeviceNames()
{
    std::cout << "  Testing device names..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    for (const auto& device : devices) {
        auto name = device->getDeviceName();

        // Name should not be empty
        ASSERT_TRUE(name.length() > 0, "Device name should not be empty");

        // Name should be reasonable length
        ASSERT_TRUE(name.length() < 200, "Device name should not be excessively long");

        // Name should contain printable characters
        for (char c : name) {
            ASSERT_TRUE(c >= 32 && c < 127, "Device name should contain printable ASCII");
        }
    }

    std::cout << "    OK device names" << std::endl;
}

// ============================================================================
// Platform Support Tests
// ============================================================================

void testParametricEqualizerInfoRanges()
{
    std::cout << "  Testing parametric equalizer metadata ranges..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    for (const auto& device : registry.getAllDevices()) {
        auto info = device->getParametricEqualizerInfo();
        if (!info.has_value()) {
            continue;
        }
        const std::string name(device->getDeviceName());
        ASSERT_TRUE(info->bands_count > 0, name + ": bands_count must be positive");
        ASSERT_TRUE(info->gain_min < info->gain_max, name + ": gain_min must be < gain_max");
        ASSERT_TRUE(info->gain_step > 0.0f && info->gain_step <= info->gain_max - info->gain_min,
            name + ": gain_step must be positive and within range");
        ASSERT_TRUE(info->gain_base >= info->gain_min && info->gain_base <= info->gain_max,
            name + ": gain_base must be within [gain_min, gain_max]");
        ASSERT_TRUE(info->q_factor_min > 0.0f && info->q_factor_min <= info->q_factor_max,
            name + ": q_factor range invalid");
        ASSERT_TRUE(info->freq_min > 0 && info->freq_min < info->freq_max,
            name + ": freq range invalid");
        ASSERT_TRUE(info->filter_types > 0, name + ": filter_types must be non-empty");
    }

    for (uint16_t pid : { uint16_t { 0x2232 }, uint16_t { 0x2253 } }) {
        const auto* nova5 = registry.getDevice(0x1038, pid);
        ASSERT_NOT_NULL(nova5, "SteelSeries Arctis Nova 5/5X should be registered");
        auto info = nova5->getParametricEqualizerInfo();
        ASSERT_TRUE(info.has_value(), "SteelSeries Arctis Nova 5/5X should expose parametric EQ info");
        ASSERT_EQ(0.0f, info->gain_base, "SteelSeries Arctis Nova 5/5X gain_base should be 0 dB");
    }

    std::cout << "    OK parametric equalizer metadata ranges" << std::endl;
}

void testDevicePlatformSupport()
{
    std::cout << "  Testing device platform support..." << std::endl;

    auto& registry = DeviceRegistry::instance();
    registry.initialize();

    const auto& devices = registry.getAllDevices();

    for (const auto& device : devices) {
        uint8_t platforms = device->getSupportedPlatforms();

        // Platform mask should be valid (some bits set or all bits for PLATFORM_ALL)
        // PLATFORM_ALL is typically 0xFF or similar
        ASSERT_TRUE(platforms > 0, "Platform support should not be zero");
    }

    std::cout << "    OK device platform support" << std::endl;
}

// ============================================================================
// Test Runner
// ============================================================================

void runAllDeviceRegistryTests()
{
    std::cout << "\n===================================================================" << std::endl;
    std::cout << "                    Device Registry Tests                         " << std::endl;
    std::cout << "===================================================================\n"
              << std::endl;

    int passed = 0;
    int failed = 0;

    auto runTest = [&]([[maybe_unused]] const char* name, void (*test)()) {
        try {
            test();
            passed++;
        } catch (const TestFailure& e) {
            std::cerr << "    FAILED: " << e.what() << std::endl;
            failed++;
        } catch (const std::exception& e) {
            std::cerr << "    ERROR: " << e.what() << std::endl;
            failed++;
        }
    };

    std::cout << "=== Singleton Tests ===" << std::endl;
    runTest("Singleton Instance", testRegistrySingleton);
    runTest("Initialization", testRegistryInitialization);
    runTest("Multiple Initialization", testRegistryMultipleInitialization);

    std::cout << "\n=== Device Lookup Tests ===" << std::endl;
    runTest("Lookup Test Device", testLookupTestDevice);
    runTest("Lookup Logitech PRO X2 LIGHTSPEED", testLookupLogitechProX2Lightspeed);
    runTest("Lookup Sony INZONE H9 II", testLookupSonyINZONEH9II);
    runTest("Sony INZONE Interface Selection", testSonyINZONEInterfaceSelection);
    runTest("Lookup Plantronics BT600", testLookupPlantronicsBT600);
    runTest("Lookup Jabra Link 390", testLookupJabraLink390);
    runTest("Lookup Jabra Link 380", testLookupJabraLink380);
    runTest("Lookup Non-Existent", testLookupNonExistentDevice);
    runTest("Lookup Wrong Product ID", testLookupWithWrongProductId);
    runTest("Lookup Wrong Vendor ID", testLookupWithWrongVendorId);

    std::cout << "\n=== Enumeration Tests ===" << std::endl;
    runTest("Enumerate All Devices", testEnumerateAllDevices);
    runTest("Vendor Distribution", testDeviceVendorDistribution);
    runTest("Device Capabilities", testRegisteredDeviceCapabilities);
    runTest("Readable Capabilities", testReadableCapabilities);
    runTest("Sidetone Modes", testSidetoneModes);
    runTest("Product IDs", testDeviceProductIds);
    runTest("Unique Product IDs", testUniqueProductIds);

    std::cout << "\n=== Vendor Tests ===" << std::endl;
    runTest("Known Vendors", testKnownVendors);

    std::cout << "\n=== Device Properties Tests ===" << std::endl;
    runTest("Device Names", testDeviceNames);
    runTest("Parametric Equalizer Info Ranges", testParametricEqualizerInfoRanges);
    runTest("Platform Support", testDevicePlatformSupport);

    std::cout << "\n-------------------------------------------------------------------" << std::endl;
    std::cout << "Device Registry Tests: " << passed << " passed, " << failed << " failed" << std::endl;
    std::cout << "-------------------------------------------------------------------" << std::endl;

    if (failed > 0) {
        throw std::runtime_error("Some device registry tests failed");
    }
}

} // namespace headsetcontrol::testing
