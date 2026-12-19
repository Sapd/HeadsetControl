#include "device_registry.hpp"

// Corsair devices
#include "devices/corsair_virtuoso_xt.hpp"
#include "devices/corsair_void_rich.hpp"
#include "devices/corsair_void_v2w.hpp"

// Logitech devices
#include "devices/logitech_astro_a20x.hpp"
#include "devices/logitech_astro_a50.hpp"
#include "devices/logitech_astro_a50_gen4.hpp"

// Logitech devices with HIDPPDevice protocol template
#include "devices/logitech_g325_lightspeed.hpp"
#include "devices/logitech_g432.hpp"
#include "devices/logitech_g522_lightspeed.hpp"
#include "devices/logitech_g533.hpp"
#include "devices/logitech_g535.hpp"
#include "devices/logitech_g633_g933_935.hpp"
#include "devices/logitech_g930.hpp"
#include "devices/logitech_gpro.hpp"
#include "devices/logitech_gpro_x2_lightspeed.hpp"
#include "devices/logitech_gpro_x3_lightspeed.hpp"
#include "devices/logitech_zone_wired.hpp"

// SteelSeries devices with SteelSeries protocol templates
#include "devices/steelseries_arctis_1.hpp"
#include "devices/steelseries_arctis_7.hpp"
#include "devices/steelseries_arctis_7_plus.hpp"
#include "devices/steelseries_arctis_9.hpp"
#include "devices/steelseries_arctis_gamebuds.hpp"
#include "devices/steelseries_arctis_nova_3.hpp"
#include "devices/steelseries_arctis_nova_3p_wireless.hpp"
#include "devices/steelseries_arctis_nova_5.hpp"
#include "devices/steelseries_arctis_nova_7.hpp"
#include "devices/steelseries_arctis_nova_7p.hpp"
#include "devices/steelseries_arctis_nova_pro_omni.hpp"
#include "devices/steelseries_arctis_nova_pro_wireless.hpp"
#include "devices/steelseries_arctis_pro_wireless.hpp"

// HyperX devices
#include "devices/hyperx_cloud_2_wireless.hpp"
#include "devices/hyperx_cloud_2_wireless_kingston.hpp"
#include "devices/hyperx_cloud_3.hpp"
#include "devices/hyperx_cloud_3s_wireless.hpp"
#include "devices/hyperx_cloud_alpha_2_wireless.hpp"
#include "devices/hyperx_cloud_alpha_s.hpp"
#include "devices/hyperx_cloud_alpha_wireless.hpp"
#include "devices/hyperx_cloud_flight.hpp"

// Roccat devices
#include "devices/roccat_elo_7_1_air.hpp"
#include "devices/roccat_elo_7_1_usb.hpp"

// Audeze devices
#include "devices/audeze_maxwell.hpp"
#include "devices/audeze_maxwell2.hpp"

// Lenovo devices
#include "devices/lenovo_wireless_voip.hpp"

// Plantronics / Poly devices
#include "devices/plantronics_bt600.hpp"
#include "devices/plantronics_bt700.hpp"

// Sennheiser / EPOS devices
#include "devices/epos_h3pro_hybrid.hpp"
#include "devices/sennheiser_gsp370.hpp"

// Jabra devices
#include "devices/jabra_evolve2_65_flex.hpp"
#include "devices/jabra_evolve3_75.hpp"
#include "devices/jabra_link_380.hpp"
#include "devices/jabra_link_390.hpp"

// FIFINE devices
#include "devices/fifine_ht6.hpp"

// Sony devices
#include "devices/sony_inzone_buds.hpp"
#include "devices/sony_inzone_h5.hpp"
#include "devices/sony_inzone_h9_ii.hpp"
#include "devices/sony_pulse_3d.hpp"

// MCHOSE devices
#include "devices/mchose_v9_pro.hpp"
#include "devices/mchose_x9.hpp"

// Razer devices
#include "devices/razer_blackshark_v2_pro_ps.hpp"

// Moondrop devices
#include "devices/moondrop_gm01_pro.hpp"

// ATK devices
#include "devices/atk_neptune_n9_v2_ultra.hpp"

// Test device
#include "devices/headsetcontrol_test.hpp"

namespace headsetcontrol {

DeviceRegistry& DeviceRegistry::instance()
{
    static DeviceRegistry registry;
    return registry;
}

// extern "C" bridge functions for C code compatibility
extern "C" {

/**
 * @brief Bridge function to get C++ device from C code
 *
 * This allows the C registry to delegate to the C++ registry
 */
HIDDevice* get_cpp_device(uint16_t vendor_id, uint16_t product_id)
{
    return DeviceRegistry::instance().getDevice(vendor_id, product_id);
}

/**
 * @brief Initialize the C++ device registry
 */
void init_cpp_devices()
{
    DeviceRegistry::instance().initialize();
}

} // extern "C"

void DeviceRegistry::initialize()
{
    // Use call_once to ensure thread-safe initialization
    std::call_once(init_flag_, [this]() {
        // Register all device implementations
        // Each device is managed by a unique_ptr for automatic cleanup

        // Logitech devices
        registerDevice(std::make_unique<LogitechAstroA20X>());
        registerDevice(std::make_unique<LogitechAstroA20XWireless>());
        registerDevice(std::make_unique<LogitechAstroA50Gen4>());
        registerDevice(std::make_unique<LogitechAstroA50>());

        // Logitech devices (using HIDPPDevice protocol template)
        registerDevice(std::make_unique<LogitechG325Lightspeed>());
        registerDevice(std::make_unique<LogitechG522Lightspeed>());
        registerDevice(std::make_unique<LogitechG533>());
        registerDevice(std::make_unique<LogitechG535>());
        registerDevice(std::make_unique<LogitechG633Family>());
        registerDevice(std::make_unique<LogitechG432>());
        registerDevice(std::make_unique<LogitechG930>());
        registerDevice(std::make_unique<LogitechGProX2Lightspeed>());
        registerDevice(std::make_unique<LogitechGProX3Lightspeed>());
        registerDevice(std::make_unique<LogitechGPro>());
        registerDevice(std::make_unique<LogitechZoneWired>());

        // Corsair devices
        registerDevice(std::make_unique<CorsairVoidRich>());
        registerDevice(std::make_unique<CorsairVoidV2W>());
        registerDevice(std::make_unique<CorsairVirtuosoXT>());

        // SteelSeries devices (using SteelSeries protocol templates)
        registerDevice(std::make_unique<SteelSeriesArctis1>());
        registerDevice(std::make_unique<SteelSeriesArctis7>());
        registerDevice(std::make_unique<SteelSeriesArctis9>());
        registerDevice(std::make_unique<SteelSeriesArctisProWireless>());
        registerDevice(std::make_unique<SteelSeriesArctisNova3>());
        registerDevice(std::make_unique<SteelSeriesArctisNova5>());
        registerDevice(std::make_unique<SteelSeriesArctisNova7>());
        registerDevice(std::make_unique<SteelSeriesArctisNova7P>());
        registerDevice(std::make_unique<SteelSeriesArctis7Plus>());
        registerDevice(std::make_unique<SteelSeriesArctisNovaProWireless>());
        registerDevice(std::make_unique<SteelSeriesArctisNovaProOmni>());
        registerDevice(std::make_unique<SteelSeriesArctisNova3PWireless>());
        registerDevice(std::make_unique<SteelSeriesArctisGamebuds>());

        // HyperX devices
        registerDevice(std::make_unique<HyperXCloudAlphaWireless>());
        registerDevice(std::make_unique<HyperXCloudAlpha2Wireless>());
        registerDevice(std::make_unique<HyperXCloudAlphaS>());
        registerDevice(std::make_unique<HyperXCloudFlight>());
        registerDevice(std::make_unique<HyperXCloud2Wireless>());
        registerDevice(std::make_unique<HyperXCloud2WirelessKingston>());
        registerDevice(std::make_unique<HyperXCloud3>());
        registerDevice(std::make_unique<HyperXCloud3SWireless>());

        // Roccat devices
        registerDevice(std::make_unique<RoccatElo71Air>());
        registerDevice(std::make_unique<RoccatElo71USB>());

        // Audeze devices
        registerDevice(std::make_unique<AudezeMaxwell>());
        registerDevice(std::make_unique<AudezeMaxwell2>());

        // Lenovo devices
        registerDevice(std::make_unique<LenovoWirelessVoip>());

        // Plantronics / Poly devices
        registerDevice(std::make_unique<PlantronicsBT600>());
        registerDevice(std::make_unique<PlantronicsBT700>());

        // Sennheiser / EPOS devices
        registerDevice(std::make_unique<SennheiserGSP370>());
        registerDevice(std::make_unique<EposH3ProHybrid>());

        // Jabra devices
        registerDevice(std::make_unique<JabraLink380>());
        registerDevice(std::make_unique<JabraLink390>());
        registerDevice(std::make_unique<JabraEvolve265Flex>());
        registerDevice(std::make_unique<JabraEvolve375>());

        // FIFINE devices
        registerDevice(std::make_unique<FifineHT6>());

        // Sony devices
        registerDevice(std::make_unique<SonyINZONEBuds>());
        registerDevice(std::make_unique<SonyINZONEH5>());
        registerDevice(std::make_unique<SonyINZONEH9II>());
        registerDevice(std::make_unique<SonyPulse3D>());

        // MCHOSE devices
        registerDevice(std::make_unique<MchoseX9>());
        registerDevice(std::make_unique<MchoseV9Pro>());

        // Razer devices
        registerDevice(std::make_unique<RazerBlackSharkV2ProPS>());

        // Moondrop devices
        registerDevice(std::make_unique<MoondropGM01Pro>());

        // ATK devices
        registerDevice(std::make_unique<AtkNeptuneN9V2Ultra>());

        // Test device
        registerDevice(std::make_unique<HeadsetControlTest>());
    });
}

HIDDevice* DeviceRegistry::getDevice(uint16_t vendor_id, uint16_t product_id)
{
    for (auto& device : devices_) {
        // Check if vendor ID matches
        if (device->getVendorId() != vendor_id) {
            continue;
        }

        // Check if any of the device's product IDs match
        auto product_ids = device->getProductIds();
        for (uint16_t pid : product_ids) {
            if (pid == product_id) {
                device->setMatchedProductId(product_id);
                return device.get();
            }
        }
    }

    return nullptr; // Device not found
}

const std::vector<std::unique_ptr<HIDDevice>>& DeviceRegistry::getAllDevices() const
{
    return devices_;
}

void DeviceRegistry::registerDevice(std::unique_ptr<HIDDevice> device)
{
    devices_.push_back(std::move(device));
}

} // namespace headsetcontrol
