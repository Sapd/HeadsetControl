#pragma once

#include "../result_types.hpp"
#include "hid_device.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief HyperX Cloud III S Wireless (2.4 GHz dongle)
 *
 * Features:
 * - Sidetone (mic monitoring) on/off
 * - Inactive time (auto power-off)
 * - Equalizer (10 bands, 32 Hz to 16 kHz)
 *
 * The dongle's interface 3 has a vendor collection (usage page 0x01c0, usage 0x0001) that takes
 * 64-byte output reports with report ID 0x0c, laid out as 0c 02 03 <read 01 | write 00> 00
 * <opcode> <parameters...>:
 *   0d <on>                    mic monitoring on (01) or off (00)
 *   4a <seconds, u16 BE>       auto power-off delay; 0x7ac0 is what NGENUITY sends for "never"
 *   5f <band> <gain, s16 BE>   one equalizer band, gain in hundredths of a dB; the report for
 *                              the last band (9) carries 01 at offset 9 to apply the curve
 * Read requests (e.g. 06, battery) get no reply on Linux, so nothing is read back.
 */
class HyperXCloud3SWireless : public HIDDevice {
public:
    static constexpr uint16_t VENDOR_HP = 0x03f0;
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS {
        0x02cc // Cloud III S Wireless dongle
    };

    static constexpr int MSG_SIZE         = 64;
    static constexpr uint8_t REPORT_ID    = 0x0c;
    static constexpr uint8_t PREFIX_1     = 0x02;
    static constexpr uint8_t PREFIX_2     = 0x03;
    static constexpr uint8_t ACCESS_WRITE = 0x00;
    static constexpr size_t OPCODE_INDEX  = 5;
    static constexpr size_t PARAM_INDEX   = 6;

    static constexpr uint8_t OP_SIDETONE      = 0x0d;
    static constexpr uint8_t OP_INACTIVE_TIME = 0x4a;
    static constexpr uint8_t OP_EQUALIZER     = 0x5f;

    static constexpr uint16_t INACTIVE_TIME_NEVER = 0x7ac0;
    static constexpr uint8_t INACTIVE_TIME_MAX    = 90;

    static constexpr int EQUALIZER_BANDS          = 10;
    static constexpr float EQUALIZER_BAND_MIN     = -12.0f;
    static constexpr float EQUALIZER_BAND_MAX     = 12.0f;
    static constexpr float EQUALIZER_BAND_STEP    = 0.01f;
    static constexpr size_t EQUALIZER_APPLY_INDEX = 9;

    constexpr uint16_t getVendorId() const override
    {
        return VENDOR_HP;
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "HyperX Cloud III S Wireless"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_INACTIVE_TIME) | B(CAP_EQUALIZER);
    }

    constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const override
    {
        return { .usagepage = 0x01c0, .usageid = 0x0001, .interface_id = 3 };
    }

    std::optional<EqualizerInfo> getEqualizerInfo() const override
    {
        return EqualizerInfo {
            .bands_count    = EQUALIZER_BANDS,
            .bands_baseline = 0,
            .bands_step     = EQUALIZER_BAND_STEP,
            .bands_min      = static_cast<int>(EQUALIZER_BAND_MIN),
            .bands_max      = static_cast<int>(EQUALIZER_BAND_MAX)
        };
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        const uint8_t on = level > 0 ? 1 : 0;
        if (auto result = writeCommand(device_handle, OP_SIDETONE, { on }); !result) {
            return result.error();
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0,
            .device_max    = 1
        };
    }

    Result<InactiveTimeResult> setInactiveTime(hid_device* device_handle, uint8_t minutes) override
    {
        const uint16_t seconds = minutes == 0 ? INACTIVE_TIME_NEVER : static_cast<uint16_t>(minutes * 60);
        const auto high        = static_cast<uint8_t>(seconds >> 8);
        const auto low         = static_cast<uint8_t>(seconds & 0xff);
        if (auto result = writeCommand(device_handle, OP_INACTIVE_TIME, { high, low }); !result) {
            return result.error();
        }

        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = INACTIVE_TIME_MAX
        };
    }

    Result<EqualizerResult> setEqualizer(hid_device* device_handle, const EqualizerSettings& settings) override
    {
        if (settings.size() != EQUALIZER_BANDS) {
            return DeviceError::invalidParameter("Device requires exactly 10 equalizer bands");
        }
        for (float gain : settings.bands) {
            if (!(gain >= EQUALIZER_BAND_MIN && gain <= EQUALIZER_BAND_MAX)) {
                return DeviceError::invalidParameter("Gain values must be between -12 and +12");
            }
        }

        for (int band = 0; band < EQUALIZER_BANDS; band++) {
            const auto centi_db = static_cast<int16_t>(std::lround(settings.bands[band] * 100.0f));
            const auto raw      = static_cast<uint16_t>(centi_db);
            auto request        = makeRequest(OP_EQUALIZER,
                       { static_cast<uint8_t>(band), static_cast<uint8_t>(raw >> 8), static_cast<uint8_t>(raw & 0xff) });
            if (band == EQUALIZER_BANDS - 1) {
                request[EQUALIZER_APPLY_INDEX] = 0x01;
            }
            if (auto result = writeHID(device_handle, request); !result) {
                return result.error();
            }
        }

        return EqualizerResult {};
    }

    static std::array<uint8_t, MSG_SIZE> makeRequest(uint8_t opcode, std::initializer_list<uint8_t> params)
    {
        std::array<uint8_t, MSG_SIZE> request { REPORT_ID, PREFIX_1, PREFIX_2, ACCESS_WRITE, 0x00, opcode };
        std::copy(params.begin(), params.end(), request.begin() + PARAM_INDEX);
        return request;
    }

private:
    Result<void> writeCommand(hid_device* device_handle, uint8_t opcode, std::initializer_list<uint8_t> params) const
    {
        auto request = makeRequest(opcode, params);
        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }
        return {};
    }
};
} // namespace headsetcontrol
