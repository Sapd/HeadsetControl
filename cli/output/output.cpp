/***
    HeadsetControl Output System

    Main entry point for output formatting. Uses the serializer abstraction
    from serializers.hpp and data model from output_data.hpp.
***/

#include "output.hpp"
#include "devices/hid_device.hpp"
#include "output_data.hpp"
#include "string_utils.hpp"
#include "version.h"

#include <format>
#include <hidapi.h>

namespace {

using namespace headsetcontrol::output;
using namespace headsetcontrol::serializers;

// ============================================================================
// Constants
// ============================================================================

// 1.5: an invocation that performs an action no longer reports info it was not
// explicitly asked for, and structured output gained an additive "sidetone"
// field for devices that support reading it back.
// 1.6: structured output gained the additive "mic_attached" and "mic_muted"
// fields, and the capability list grew by the ANC family plus the two
// microphone status capabilities.
// 1.7: the capability list grew by CAP_HEADSET_VOLUME.
// 1.8: structured output gained the additive "readable_capabilities" list and a
// "headset_volume" field for devices that support reading it back.
// 1.9: the capability list grew by CAP_LIGHT_COLOR, and action entries gained
// an additive "color" field ("#rrggbb") for it, whose "value" packs 0xRRGGBB and
// is reported even for black.
// 1.10: structured output gained the additive "equalizer_preset" and
// "noise_filter" fields for devices that support reading them back.
// 1.11: structured output gained the additive "microphone_volume" and
// "volume_limiter" fields for devices that support reading them back.
// 1.12: structured output gained "equalizer_preset_custom" (boolean true in
// JSON/YAML, 1 in ENV as ACTIVE_EQUALIZER_PRESET_CUSTOM) when a readable EQ
// preset reports EQUALIZER_PRESET_CUSTOM; "equalizer_preset" is omitted then.
// 1.13: structured output gained the additive "inactive_time" and
// "microphone_mute_led_brightness" fields for devices that support reading
// them back.
constexpr std::string_view API_VERSION = "1.13";
constexpr std::string_view APP_NAME    = "HeadsetControl";

// ============================================================================
// Feature Request Processing Helpers
// ============================================================================

// Process battery status result and update device data
void processBatteryResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        BatteryData bat;
        if (result.status2 == BATTERY_CHARGING) {
            bat.status = BATTERY_CHARGING;
            bat.level  = result.value;
        } else if (result.status2 == BATTERY_UNAVAILABLE) {
            bat.status = BATTERY_UNAVAILABLE;
            bat.level  = -1;
        } else {
            bat.status = BATTERY_AVAILABLE;
            bat.level  = result.value;
        }
        bat.voltage_mv        = result.battery_voltage_mv;
        bat.time_to_full_min  = result.battery_time_to_full_min;
        bat.time_to_empty_min = result.battery_time_to_empty_min;
        dev.battery           = bat;
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_BATTERY_STATUS), result.message);
        dev.status = STATUS_PARTIAL;
        // Populate battery with UNAVAILABLE status when device errors
        BatteryData bat;
        bat.status  = BATTERY_UNAVAILABLE;
        bat.level   = -1;
        dev.battery = bat;
    }
}

// Process chatmix status result and update device data
void processChatmixResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        dev.chatmix = result.value;
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_CHATMIX_STATUS), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

void processSidetoneResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        dev.sidetone = SidetoneData {
            .level        = result.value,
            .device_level = result.sidetone_device_level.value_or(0),
            .name         = result.sidetone_level_name.value_or("")
        };
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_SIDETONE_STATUS), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

void processHeadsetVolumeResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        dev.headset_volume = HeadsetVolumeData {
            .level        = result.value,
            .device_level = result.headset_volume_device_level.value_or(0)
        };
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_HEADSET_VOLUME), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

// A setting read back as a plain number (noise filter, microphone volume)
void processSettingResult(const FeatureResult& result, DeviceData& dev, capabilities cap, std::optional<int>& field)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        field = result.value;
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(cap), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

void processEqualizerPresetResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        if (result.value == headsetcontrol::EQUALIZER_PRESET_CUSTOM) {
            dev.equalizer_preset_custom = true;
        } else {
            dev.equalizer_preset = result.value;
        }
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_EQUALIZER_PRESET), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

void processMicAttachmentStatusResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        dev.mic_attached = (result.value != 0);
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_MICROPHONE_ATTACHMENT_STATUS), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

void processMicMuteStatusResult(const FeatureResult& result, DeviceData& dev)
{
    if (result.status == FEATURE_SUCCESS || result.status == FEATURE_INFO) {
        dev.mic_muted = (result.value != 0);
    } else if (result.status == FEATURE_ERROR) {
        dev.errors.emplace_back(capability_to_string(CAP_MICROPHONE_MUTE_STATUS), result.message);
        dev.status = STATUS_PARTIAL;
    }
}

// Process action capability result and add to device actions
void processActionResult(const FeatureRequest& req, DeviceData& dev, std::string_view device_name)
{
    ActionData action;
    action.capability     = capability_to_enum_string(req.cap);
    action.capability_str = capability_to_string(req.cap);
    action.device         = device_name;
    action.status         = req.result.status == FEATURE_SUCCESS ? STATUS_SUCCESS : STATUS_FAILURE;
    action.value          = req.result.value;
    action.error_message  = req.result.message;
    if (req.result.light_color) {
        const auto& c = *req.result.light_color;
        action.color  = std::format("#{:02x}{:02x}{:02x}", c.r, c.g, c.b);
    }
    dev.actions.push_back(std::move(action));
}

// Process a single feature request and update device data
void processFeatureRequest(const FeatureRequest& req, DeviceData& dev, std::string_view device_name)
{
    if (!req.should_process)
        return;

    if (req.result.status == FEATURE_DEVICE_FAILED_OPEN) {
        dev.errors.emplace_back(capability_to_string(req.cap), req.result.message);
        return;
    }

    if (req.cap == CAP_BATTERY_STATUS) {
        processBatteryResult(req.result, dev);
    } else if (req.cap == CAP_CHATMIX_STATUS) {
        processChatmixResult(req.result, dev);
    } else if (req.cap == CAP_SIDETONE_STATUS) {
        processSidetoneResult(req.result, dev);
    } else if (req.cap == CAP_MICROPHONE_ATTACHMENT_STATUS) {
        processMicAttachmentStatusResult(req.result, dev);
    } else if (req.cap == CAP_MICROPHONE_MUTE_STATUS) {
        processMicMuteStatusResult(req.result, dev);
    } else if (req.cap == CAP_HEADSET_VOLUME && req.type == CAPABILITYTYPE_INFO) {
        processHeadsetVolumeResult(req.result, dev);
    } else if (req.cap == CAP_EQUALIZER_PRESET && req.type == CAPABILITYTYPE_INFO) {
        processEqualizerPresetResult(req.result, dev);
    } else if (req.cap == CAP_NOISE_FILTER && req.type == CAPABILITYTYPE_INFO) {
        processSettingResult(req.result, dev, CAP_NOISE_FILTER, dev.noise_filter);
    } else if (req.cap == CAP_MICROPHONE_VOLUME && req.type == CAPABILITYTYPE_INFO) {
        processSettingResult(req.result, dev, CAP_MICROPHONE_VOLUME, dev.microphone_volume);
    } else if (req.cap == CAP_VOLUME_LIMITER && req.type == CAPABILITYTYPE_INFO) {
        if (req.result.status == FEATURE_SUCCESS || req.result.status == FEATURE_INFO) {
            dev.volume_limiter = (req.result.value != 0);
        } else if (req.result.status == FEATURE_ERROR) {
            dev.errors.emplace_back(capability_to_string(CAP_VOLUME_LIMITER), req.result.message);
            dev.status = STATUS_PARTIAL;
        }
    } else if (req.cap == CAP_INACTIVE_TIME && req.type == CAPABILITYTYPE_INFO) {
        processSettingResult(req.result, dev, CAP_INACTIVE_TIME, dev.inactive_time);
    } else if (req.cap == CAP_MICROPHONE_MUTE_LED_BRIGHTNESS && req.type == CAPABILITYTYPE_INFO) {
        processSettingResult(req.result, dev, CAP_MICROPHONE_MUTE_LED_BRIGHTNESS, dev.mic_mute_led_brightness);
    } else if (req.type == CAPABILITYTYPE_ACTION) {
        processActionResult(req, dev, device_name);
    }
}

// ============================================================================
// Data Building
// ============================================================================

[[nodiscard]] OutputData buildOutputData(DeviceList* deviceList)
{
    OutputData data;
    data.name        = std::string(APP_NAME);
    data.version     = VERSION;
    data.api_version = std::string(API_VERSION);

#if defined(HID_API_VERSION_MAJOR)
    data.hidapi_version = hid_version_str();
#else
    data.hidapi_version = "0.0.0";
#endif

    if (!deviceList)
        return data;

    int num_devices = deviceList->num_devices;

    for (int i = 0; i < num_devices; ++i) {
        DeviceData dev;
        auto* hid_device    = deviceList[i].device;
        uint16_t product_id = deviceList[i].product_id;

        dev.status      = STATUS_SUCCESS;
        dev.vendor_id   = std::format("0x{:04x}", hid_device->getVendorId());
        dev.product_id  = std::format("0x{:04x}", product_id);
        dev.device_name = hid_device->getDeviceName();

        // Vendor and product names from HID enumeration
        if (deviceList[i].vendor_name)
            dev.vendor_name = deviceList[i].vendor_name;
        if (deviceList[i].product_name)
            dev.product_name = deviceList[i].product_name;

        // Capabilities
        int device_caps = hid_device->getAdvertisedCapabilities();
        for (int j = 0; j < NUM_CAPABILITIES; ++j) {
            if (device_caps & B(j)) {
                dev.caps.emplace_back(capability_to_enum_string(static_cast<capabilities>(j)));
                dev.caps_str.emplace_back(capability_to_string(static_cast<capabilities>(j)));
                dev.caps_enum.emplace_back(static_cast<enum capabilities>(j));
            }
            if (hid_device->canRead(static_cast<capabilities>(j))) {
                dev.readable_caps.emplace_back(capability_to_enum_string(static_cast<capabilities>(j)));
                dev.readable_caps_str.emplace_back(capability_to_string(static_cast<capabilities>(j)));
            }
        }

        // Equalizer info
        if (device_caps & B(CAP_EQUALIZER)) {
            if (auto eq_info = hid_device->getEqualizerInfo()) {
                dev.equalizer = EqualizerData {
                    .bands_count = eq_info->bands_count,
                    .baseline    = eq_info->bands_baseline,
                    .step        = eq_info->bands_step,
                    .min         = eq_info->bands_min,
                    .max         = eq_info->bands_max
                };
            }
        }

        // Equalizer presets count and presets
        if (device_caps & B(CAP_EQUALIZER_PRESET)) {
            auto presets_count = hid_device->getEqualizerPresetsCount();
            if (presets_count > 0) {
                dev.equalizer_presets_count = presets_count;
            }

            // Get actual preset data if available
            auto presets = hid_device->getEqualizerPresets();
            if (presets.has_value() && !presets->empty()) {
                std::vector<EqualizerPresetData> preset_data;
                for (const auto& preset : presets->presets) {
                    preset_data.push_back(EqualizerPresetData {
                        .name   = preset.name,
                        .values = preset.values });
                }
                dev.equalizer_presets = std::move(preset_data);
            }
        }

        // Process feature requests
        auto* requests = deviceList[i].featureRequests;
        int req_size   = deviceList[i].size;

        for (int r = 0; r < req_size; ++r) {
            processFeatureRequest(requests[r], dev, hid_device->getDeviceName());
        }

        data.devices.push_back(std::move(dev));
    }

    return data;
}

// ============================================================================
// JSON Output
// ============================================================================

void outputJson(const OutputData& data)
{
    JsonSerializer s(std::cout);
    data.serialize(s);
}

// ============================================================================
// YAML Output
// ============================================================================

void outputYaml(const OutputData& data)
{
    YamlSerializer s(std::cout);

    s.beginDocument();
    s.write("name", data.name);
    s.write("version", data.version);
    s.write("api_version", data.api_version);
    s.write("hidapi_version", data.hidapi_version);

    // Actions
    if (data.hasActions()) {
        s.beginArray("actions");
        for (const auto& dev : data.devices) {
            for (const auto& action : dev.actions) {
                s.writeListItem("capability", action.capability);
                s.pushIndent(1); // Align subsequent keys with "capability" after "- "
                s.write("device", action.device);
                s.write("status", statusToString(action.status));
                if (action.hasValue())
                    s.write("value", action.value);
                if (action.color)
                    s.write("color", *action.color);
                if (!action.error_message.empty())
                    s.write("error_message", action.error_message);
                s.popIndent(1);
            }
        }
        s.endArray();
    }

    s.write("device_count", data.deviceCount());

    if (!data.devices.empty()) {
        s.beginArray("devices");
        for (const auto& dev : data.devices) {
            s.writeListItem("status", statusToString(dev.status));
            s.pushIndent(1); // Align subsequent keys with "status" after "- "
            s.write("device", dev.device_name);
            s.write("vendor", dev.vendor_name.empty() ? "" : headsetcontrol::wstring_to_utf8(dev.vendor_name));
            s.write("product", dev.product_name.empty() ? "" : headsetcontrol::wstring_to_utf8(dev.product_name));
            s.write("id_vendor", dev.vendor_id);
            s.write("id_product", dev.product_id);

            s.writeArray("capabilities", dev.caps);
            s.writeArray("capabilities_str", dev.caps_str);
            s.writeArray("readable_capabilities", dev.readable_caps);
            s.writeArray("readable_capabilities_str", dev.readable_caps_str);

            if (dev.battery.has_value()) {
                dev.battery->serialize(s);
            }

            if (dev.equalizer.has_value()) {
                dev.equalizer->serialize(s);
            }

            if (dev.equalizer_presets_count.has_value()) {
                s.write("equalizer_presets_count", *dev.equalizer_presets_count);
            }

            if (dev.equalizer_presets.has_value() && !dev.equalizer_presets->empty()) {
                s.beginObject("equalizer_presets");
                for (const auto& preset : *dev.equalizer_presets) {
                    // Convert name to lowercase for API compatibility
                    std::string lower_name;
                    lower_name.reserve(preset.name.size());
                    for (char c : preset.name) {
                        lower_name += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    }
                    s.writeArray(lower_name, preset.values);
                }
                s.endObject();
            }

            if (dev.parametric_eq.has_value()) {
                dev.parametric_eq->serialize(s);
            }

            if (dev.chatmix.has_value()) {
                s.write("chatmix", *dev.chatmix);
            }

            if (dev.sidetone.has_value()) {
                dev.sidetone->serialize(s);
            }

            if (dev.headset_volume.has_value()) {
                dev.headset_volume->serialize(s);
            }

            if (dev.equalizer_preset.has_value()) {
                s.write("equalizer_preset", *dev.equalizer_preset);
            } else if (dev.equalizer_preset_custom) {
                s.writeBool("equalizer_preset_custom", true);
            }

            if (dev.noise_filter.has_value()) {
                s.write("noise_filter", *dev.noise_filter);
            }

            if (dev.microphone_volume.has_value()) {
                s.write("microphone_volume", *dev.microphone_volume);
            }

            if (dev.volume_limiter.has_value()) {
                s.write("volume_limiter", *dev.volume_limiter);
            }

            if (dev.inactive_time.has_value()) {
                s.write("inactive_time", *dev.inactive_time);
            }

            if (dev.mic_mute_led_brightness.has_value()) {
                s.write("microphone_mute_led_brightness", *dev.mic_mute_led_brightness);
            }

            if (dev.mic_attached.has_value()) {
                s.write("mic_attached", *dev.mic_attached);
            }

            if (dev.mic_muted.has_value()) {
                s.write("mic_muted", *dev.mic_muted);
            }

            if (!dev.errors.empty()) {
                s.beginObject("errors");
                for (const auto& err : dev.errors) {
                    s.write(err.source, err.message);
                }
                s.endObject();
            }
            s.popIndent(1);
        }
        s.endArray();
    }

    s.endDocument();
}

// ============================================================================
// ENV Output
// ============================================================================

void outputEnv(const OutputData& data)
{
    EnvSerializer s(std::cout);

    s.write("HEADSETCONTROL_NAME", data.name);
    s.write("HEADSETCONTROL_VERSION", data.version);
    s.write("HEADSETCONTROL_API_VERSION", data.api_version);
    s.write("HEADSETCONTROL_HIDAPI_VERSION", data.hidapi_version);

    // Actions
    int action_count = 0;
    for (const auto& dev : data.devices) {
        action_count += static_cast<int>(dev.actions.size());
    }
    s.write("ACTION_COUNT", action_count);

    int action_idx = 0;
    for (const auto& dev : data.devices) {
        for (const auto& action : dev.actions) {
            std::string prefix = std::format("ACTION_{}", action_idx);
            s.write(prefix + "_CAPABILITY", action.capability);
            s.write(prefix + "_DEVICE", action.device);
            s.write(prefix + "_STATUS", statusToString(action.status));
            if (action.hasValue()) {
                s.write(prefix + "_VALUE", action.value);
            }
            if (action.color) {
                s.write(prefix + "_COLOR", *action.color);
            }
            if (!action.error_message.empty()) {
                s.write(prefix + "_ERROR_MESSAGE", action.error_message);
            }
            action_idx++;
        }
    }

    s.write("DEVICE_COUNT", data.deviceCount());

    for (size_t i = 0; i < data.devices.size(); ++i) {
        const auto& dev    = data.devices[i];
        std::string prefix = std::format("DEVICE_{}", i);

        s.write(prefix, dev.device_name);
        s.write(prefix + "_CAPABILITIES_AMOUNT", static_cast<int>(dev.caps.size()));

        for (size_t j = 0; j < dev.caps.size(); ++j) {
            s.write(std::format("{}_CAPABILITY_{}", prefix, j), dev.caps[j]);
        }

        s.write(prefix + "_READABLE_CAPABILITIES_AMOUNT", static_cast<int>(dev.readable_caps.size()));
        for (size_t j = 0; j < dev.readable_caps.size(); ++j) {
            s.write(std::format("{}_READABLE_CAPABILITY_{}", prefix, j), dev.readable_caps[j]);
        }

        if (dev.battery.has_value()) {
            s.write(prefix + "_BATTERY_STATUS", batteryStatusToString(dev.battery->status));
            s.write(prefix + "_BATTERY_LEVEL", dev.battery->level);
            s.writeOptional(prefix + "_BATTERY_VOLTAGE_MV", dev.battery->voltage_mv);
            s.writeOptional(prefix + "_BATTERY_TIME_TO_FULL_MIN", dev.battery->time_to_full_min);
            s.writeOptional(prefix + "_BATTERY_TIME_TO_EMPTY_MIN", dev.battery->time_to_empty_min);
        }

        if (dev.equalizer.has_value()) {
            s.write(prefix + "_EQUALIZER_BANDS", dev.equalizer->bands_count);
            s.write(prefix + "_EQUALIZER_BASELINE", dev.equalizer->baseline);
            s.write(prefix + "_EQUALIZER_STEP", static_cast<double>(dev.equalizer->step));
            s.write(prefix + "_EQUALIZER_MIN", dev.equalizer->min);
            s.write(prefix + "_EQUALIZER_MAX", dev.equalizer->max);
        }

        if (dev.equalizer_presets_count.has_value()) {
            s.write(prefix + "_EQUALIZER_PRESETS_COUNT", *dev.equalizer_presets_count);
        }

        if (dev.equalizer_presets.has_value() && !dev.equalizer_presets->empty()) {
            for (const auto& preset : *dev.equalizer_presets) {
                // Convert name to uppercase for ENV variable naming
                std::string upper_name;
                upper_name.reserve(preset.name.size());
                for (char c : preset.name) {
                    if (c == ' ')
                        upper_name += '_';
                    else
                        upper_name += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                }
                // Output values as comma-separated string
                std::string values_str;
                for (size_t k = 0; k < preset.values.size(); ++k) {
                    if (k > 0)
                        values_str += ",";
                    values_str += std::format("{:.1f}", preset.values[k]);
                }
                s.write(std::format("{}_EQUALIZER_PRESET_{}", prefix, upper_name), values_str);
            }
        }

        if (dev.chatmix.has_value()) {
            s.write(prefix + "_CHATMIX", *dev.chatmix);
        }

        if (dev.sidetone.has_value()) {
            s.write(prefix + "_SIDETONE_LEVEL", dev.sidetone->level);
            s.write(prefix + "_SIDETONE_DEVICE_LEVEL", dev.sidetone->device_level);
            if (!dev.sidetone->name.empty()) {
                s.write(prefix + "_SIDETONE_NAME", dev.sidetone->name);
            }
        }

        if (dev.headset_volume.has_value()) {
            s.write(prefix + "_HEADSET_VOLUME_LEVEL", dev.headset_volume->level);
            s.write(prefix + "_HEADSET_VOLUME_DEVICE_LEVEL", dev.headset_volume->device_level);
        }

        if (dev.equalizer_preset.has_value()) {
            s.write(prefix + "_ACTIVE_EQUALIZER_PRESET", *dev.equalizer_preset);
        } else if (dev.equalizer_preset_custom) {
            s.writeBool(prefix + "_ACTIVE_EQUALIZER_PRESET_CUSTOM", true);
        }

        if (dev.noise_filter.has_value()) {
            s.write(prefix + "_NOISE_FILTER", *dev.noise_filter);
        }

        if (dev.microphone_volume.has_value()) {
            s.write(prefix + "_MICROPHONE_VOLUME", *dev.microphone_volume);
        }

        if (dev.volume_limiter.has_value()) {
            s.write(prefix + "_VOLUME_LIMITER", *dev.volume_limiter ? 1 : 0);
        }

        if (dev.inactive_time.has_value()) {
            s.write(prefix + "_INACTIVE_TIME", *dev.inactive_time);
        }

        if (dev.mic_mute_led_brightness.has_value()) {
            s.write(prefix + "_MICROPHONE_MUTE_LED_BRIGHTNESS", *dev.mic_mute_led_brightness);
        }

        if (dev.mic_attached.has_value()) {
            s.write(prefix + "_MIC_ATTACHED", *dev.mic_attached ? 1 : 0);
        }

        if (dev.mic_muted.has_value()) {
            s.write(prefix + "_MIC_MUTED", *dev.mic_muted ? 1 : 0);
        }

        s.write(prefix + "_ERROR_COUNT", static_cast<int>(dev.errors.size()));
        for (size_t j = 0; j < dev.errors.size(); ++j) {
            s.write(std::format("{}_ERROR_{}_SOURCE", prefix, j + 1), dev.errors[j].source);
            s.write(std::format("{}_ERROR_{}_MESSAGE", prefix, j + 1), dev.errors[j].message);
        }
    }

    s.endDocument();
}

// ============================================================================
// Standard (Human-Readable) Output
// ============================================================================

void outputStandard(const OutputData& data, bool print_capabilities)
{
    TextSerializer s(std::cout);

    if (data.devices.empty()) {
        s.println("No supported device found");
        return;
    }

    s.println("Found {} supported device(s):", data.deviceCount());

    bool outputted = false;

    for (const auto& dev : data.devices) {
        if (!dev.product_name.empty()) {
            s.println(" {} ({}) [{}:{}]", dev.device_name, headsetcontrol::wstring_to_utf8(dev.product_name), dev.vendor_id, dev.product_id);
        } else {
            s.println(" {} [{}:{}]", dev.device_name, dev.vendor_id, dev.product_id);
        }

        if (print_capabilities) {
            s.println("\tCapabilities:");
            for (const auto& cap : dev.caps_str) {
                s.println("\t* {}", cap);
            }
            s.printLine("");
            outputted = true;
            continue;
        }

        if (dev.battery.has_value()) {
            s.println("Battery:");
            s.println("\tStatus: {}", batteryStatusToString(dev.battery->status));
            // A level below 0 means it is not known: the headset is off, or it is
            // charging and has not reported one yet. Printing it as "-1%" reads as
            // a real reading, so the line is left out like it is for an
            // unavailable battery. The structured formats keep -1 as the sentinel.
            if (dev.battery->status != BATTERY_UNAVAILABLE && dev.battery->level >= 0) {
                s.println("\tLevel: {}%", dev.battery->level);
            }
            if (dev.battery->voltage_mv.has_value()) {
                s.println("\tVoltage: {} mV", *dev.battery->voltage_mv);
            }
            if (dev.battery->time_to_full_min.has_value()) {
                s.println("\tTime to Full: {} minutes", *dev.battery->time_to_full_min);
            }
            if (dev.battery->time_to_empty_min.has_value()) {
                s.println("\tTime to Empty: {} minutes", *dev.battery->time_to_empty_min);
            }
            outputted = true;
        }

        if (dev.chatmix.has_value()) {
            s.println("Chatmix: {}", *dev.chatmix);
            outputted = true;
        }

        if (dev.sidetone.has_value()) {
            if (dev.sidetone->name.empty()) {
                s.println("Sidetone: {} (device level {})", dev.sidetone->level, dev.sidetone->device_level);
            } else {
                s.println("Sidetone: {} ({}; device level {})", dev.sidetone->name,
                    dev.sidetone->level, dev.sidetone->device_level);
            }
            outputted = true;
        }

        if (dev.headset_volume.has_value()) {
            s.println("Headset volume: {} (device level {})", dev.headset_volume->level, dev.headset_volume->device_level);
            outputted = true;
        }

        if (dev.equalizer_preset.has_value()) {
            s.println("Equalizer preset: {}", *dev.equalizer_preset);
            outputted = true;
        } else if (dev.equalizer_preset_custom) {
            s.println("Equalizer preset: custom");
            outputted = true;
        }

        if (dev.noise_filter.has_value()) {
            s.println("Noise filter: {}", *dev.noise_filter);
            outputted = true;
        }

        if (dev.microphone_volume.has_value()) {
            s.println("Microphone volume: {}", *dev.microphone_volume);
            outputted = true;
        }

        if (dev.volume_limiter.has_value()) {
            s.println("Volume limiter: {}", *dev.volume_limiter ? "on" : "off");
            outputted = true;
        }

        if (dev.inactive_time.has_value()) {
            if (*dev.inactive_time == 0) {
                s.println("Inactive time: never");
            } else {
                s.println("Inactive time: {} min", *dev.inactive_time);
            }
            outputted = true;
        }

        if (dev.mic_mute_led_brightness.has_value()) {
            s.println("Microphone mute LED brightness: {}", *dev.mic_mute_led_brightness);
            outputted = true;
        }

        if (dev.mic_attached.has_value()) {
            s.println("Mic: {}", *dev.mic_attached ? "attached" : "detached");
            outputted = true;
        }

        if (dev.mic_muted.has_value()) {
            s.println("Mic mute: {}", *dev.mic_muted ? "muted" : "unmuted");
            outputted = true;
        }

        for (const auto& err : dev.errors) {
            s.println("Error: [{}] {}", err.source, err.message);
            outputted = true;
        }
    }

    if (print_capabilities) {
        s.printLine("Hint: Use --help while the device is connected to get a filtered list of parameters");
    }

    for (const auto& dev : data.devices) {
        for (const auto& action : dev.actions) {
            outputted = true;
            if (action.status == STATUS_SUCCESS) {
                s.println("\nSuccessfully set {}!", action.capability_str);
            } else {
                s.println("\n{}", action.error_message);
            }
        }
    }

    if (!outputted) {
        s.println("\nHeadsetControl ({}) written by Sapd (Denis Arnst)", VERSION);
        s.printLine("\thttps://github.com/Sapd/HeadsetControl\n");
        s.printLine("You didn't set any arguments, so nothing happened.\nUse -h for help.");
    }
}

// ============================================================================
// Short (Legacy Compact) Output
// ============================================================================

void outputShort(const OutputData& data, bool print_capabilities)
{
    ShortSerializer s(std::cout, std::cerr);

    if (data.devices.empty()) {
        s.printWarning("No supported headset found\n");
        s.endDocument();
        return;
    }

    bool first = true;
    for (const auto& dev : data.devices) {
        if (!first) {
            s.printWarning("\nWarning: multiple headsets connected but not supported by short output\n");
            break;
        }
        first = false;

        if (!dev.errors.empty()) {
            for (const auto& err : dev.errors) {
                s.printError(err.source, err.message);
            }
            break;
        }

        if (print_capabilities) {
            for (auto cap : dev.caps_enum) {
                s.printChar(capability_to_short_char(cap));
            }
            continue;
        }

        if (dev.battery.has_value()) {
            if (dev.battery->status == BATTERY_CHARGING) {
                s.printValue(-1);
            } else if (dev.battery->status == BATTERY_UNAVAILABLE) {
                s.printValue(-2);
            } else {
                s.printValue(dev.battery->level);
            }
        } else if (dev.chatmix.has_value()) {
            s.printValue(*dev.chatmix);
        } else if (dev.sidetone.has_value()) {
            s.printValue(dev.sidetone->level);
        } else if (dev.headset_volume.has_value()) {
            s.printValue(dev.headset_volume->level);
        } else if (dev.equalizer_preset.has_value()) {
            s.printValue(*dev.equalizer_preset);
        } else if (dev.equalizer_preset_custom) {
            s.printValue(-1);
        } else if (dev.noise_filter.has_value()) {
            s.printValue(*dev.noise_filter);
        } else if (dev.microphone_volume.has_value()) {
            s.printValue(*dev.microphone_volume);
        } else if (dev.volume_limiter.has_value()) {
            s.printValue(*dev.volume_limiter ? 1 : 0);
        } else if (dev.inactive_time.has_value()) {
            s.printValue(*dev.inactive_time);
        } else if (dev.mic_mute_led_brightness.has_value()) {
            s.printValue(*dev.mic_mute_led_brightness);
        }
    }

    s.endDocument();
}

} // anonymous namespace

// ============================================================================
// Public API
// ============================================================================

void output(DeviceList* deviceList, bool print_capabilities, OutputType outputType)
{
    auto data = buildOutputData(deviceList);

    switch (outputType) {
    case OUTPUT_JSON:
        outputJson(data);
        break;
    case OUTPUT_YAML:
        outputYaml(data);
        break;
    case OUTPUT_ENV:
        outputEnv(data);
        break;
    case OUTPUT_STANDARD:
        outputStandard(data, print_capabilities);
        break;
    case OUTPUT_SHORT:
        outputShort(data, print_capabilities);
        break;
    }
}
