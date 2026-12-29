#pragma once

#include "../capability_descriptors.hpp"
#include "../device.hpp"
#include "../result_types.hpp"
#include "../string_utils.hpp"
#include "hid_interface.hpp"
#include "serial_interface.hpp"
#include <array>
#include <concepts>
#include <cstdint>
#include <hidapi.h>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace headsetcontrol {

// Concepts for type safety
template <typename T>
concept DeviceImpl = requires(T device, hid_device* handle, uint8_t val) {
    { device.getVendorId() } -> std::same_as<uint16_t>;
    { device.getProductIds() } -> std::convertible_to<std::vector<uint16_t>>;
    { device.getDeviceName() } -> std::convertible_to<std::string>;
};

/**
 * @brief Base class for all HID-based headset devices
 *
 * This class provides common functionality for HID communication,
 * error handling, and capability management. Device-specific
 * implementations should inherit from this class and override
 * the virtual methods for features they support.
 */
class HIDDevice {
public:
    virtual ~HIDDevice() = default;

    /**
     * @brief Get/set the matched USB product ID
     *
     * Set by DeviceRegistry when the device is matched to actual hardware.
     * This allows device implementations to tailor behavior (e.g., battery
     * protocol) based on the specific product variant.
     */
    void setMatchedProductId(uint16_t pid) { matched_product_id_ = pid; }
    uint16_t getMatchedProductId() const { return matched_product_id_; }

    /**
     * @brief Get USB vendor ID
     */
    virtual uint16_t getVendorId() const = 0;

    /**
     * @brief Get list of supported USB product IDs
     */
    virtual std::vector<uint16_t> getProductIds() const = 0;

    /**
     * @brief Get human-readable device name
     */
    virtual std::string_view getDeviceName() const = 0;

    /**
     * @brief Get supported platform bitmask
     */
    virtual constexpr uint8_t getSupportedPlatforms() const
    {
        return PLATFORM_ALL; // Default to all platforms
    }

    /**
     * @brief Whether the device also needs access to a USB serial port
     *
     * Adds the device's serial port to the generated udev rules. The device
     * reaches the port through getSerialInterface().
     */
    virtual constexpr bool usesSerialPort() const
    {
        return false;
    }

    /**
     * @brief Get capabilities bitmask
     */
    virtual int getCapabilities() const = 0;

    /**
     * @brief Get the bitmask of capabilities that can also be read back
     *
     * Same enum as getCapabilities(): a set bit means the device implements the
     * getter for a capability it already lists there (e.g. CAP_HEADSET_VOLUME
     * -> getHeadsetVolume()). Readability is a property of a capability, so new
     * code sets a bit here instead of adding a *_STATUS capability.
     */
    virtual constexpr int getReadableCapabilities() const
    {
        return 0;
    }

    /**
     * @brief Capabilities as reported to users and API consumers
     *
     * getCapabilities() plus CAP_SIDETONE_STATUS for devices that can read
     * sidetone back. CAP_SIDETONE_STATUS shipped before the readable mask and
     * can't be removed, so it is derived here and new devices only set the mask.
     */
    [[nodiscard]] int getAdvertisedCapabilities() const
    {
        int caps = getCapabilities();
        if (canRead(CAP_SIDETONE)) {
            caps |= B(CAP_SIDETONE_STATUS);
        }
        return caps;
    }

    /**
     * @brief Check whether a capability can be read back
     *
     * Only true for capabilities the device also lists in getCapabilities().
     */
    [[nodiscard]] bool canRead(enum capabilities cap) const
    {
        return (getCapabilities() & getReadableCapabilities() & B(cap)) != 0;
    }

    /**
     * @brief Check whether a capability is supported in the given direction
     *
     * Info capabilities (battery, chatmix, ...) are read by nature. For a
     * settable capability, CAPABILITYTYPE_INFO asks whether it can be read back.
     */
    [[nodiscard]] bool supports(enum capabilities cap, capabilitytype type) const
    {
        if (type == CAPABILITYTYPE_INFO && getCapabilityDescriptor(cap).isActionFeature()) {
            return canRead(cap);
        }
        return (getAdvertisedCapabilities() & B(cap)) != 0;
    }

    /**
     * @brief Get capability details for a specific capability
     */
    virtual constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const
    {
        // Default: interface 0, no usage page/id (C++20 designated initializers)
        return { .usagepage = 0, .usageid = 0, .interface_id = 0 };
    }

    /**
     * @brief Told when the library's Headset opens a HID handle, with the device path it was opened on.
     *
     * Optional. Lets a device recognise the same physical device behind a new
     * handle, for frontends that close and reopen it between requests.
     */
    virtual void onConnectionOpened(hid_device* /*device_handle*/, std::string_view /*path*/) const { }

    /**
     * @brief Release per-connection protocol state when a HID handle is closed.
     *
     * Optional. Devices that keep per-handle state recover on their own if this is
     * skipped; calling it before hid_close() avoids a bounded delay on the next
     * request if the handle address is reused.
     */
    virtual void onConnectionClosed(hid_device* /*device_handle*/) const { }

    /**
     * @brief Describe the sidetone control using driver metadata only.
     *
     * Overrides must not open a device or perform any HID I/O.
     */
    virtual constexpr SidetoneMode getSidetoneMode() const
    {
        return SidetoneMode::Unknown;
    }

    /**
     * @brief Get equalizer presets count
     */
    virtual uint8_t getEqualizerPresetsCount() const
    {
        return 0; // Default: no presets
    }

    /**
     * @brief Get parametric equalizer info
     */
    virtual std::optional<ParametricEqualizerInfo> getParametricEqualizerInfo() const
    {
        return std::nullopt; // Default: no parametric equalizer
    }

    /**
     * @brief Get equalizer info
     */
    virtual std::optional<EqualizerInfo> getEqualizerInfo() const
    {
        return std::nullopt; // Default: no equalizer info
    }

    /**
     * @brief Get equalizer presets
     */
    virtual std::optional<EqualizerPresets> getEqualizerPresets() const
    {
        return std::nullopt; // Default: no equalizer presets
    }

    // ========================================================================
    // Feature implementations (override in subclasses)
    // ========================================================================

    /**
     * @brief Set sidetone with rich result
     *
     * @param device_handle HID device handle
     * @param level Sidetone level (0-128)
     * @return Result with actual level set and supported range, or error
     */
    virtual Result<SidetoneResult> setSidetone(hid_device* /*device_handle*/, uint8_t /*level*/)
    {
        return DeviceError::notSupported("Device does not support sidetone");
    }

    /**
     * @brief Get the current sidetone level
     */
    virtual Result<SidetoneResult> getSidetone(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device does not support reading sidetone");
    }

    /**
     * @brief Get battery information with rich details
     *
     * @param device_handle HID device handle
     * @return Result with comprehensive battery info, or error
     */
    virtual Result<BatteryResult> getBattery(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device does not support battery status");
    }

    /**
     * @brief Set lights on/off with rich result
     */
    virtual Result<LightsResult> setLights(hid_device* /*device_handle*/, bool /*on*/)
    {
        return DeviceError::notSupported("Device does not support lights control");
    }

    /**
     * @brief Set the color of the lights
     *
     * Implies the lights are on. Takes a struct rather than three bytes so that
     * per-zone colors can be added later without changing the signature.
     */
    virtual Result<LightColorResult> setLightColor(
        hid_device* /*device_handle*/, const LightColorSettings& /*color*/)
    {
        return DeviceError::notSupported("Device does not support setting the light color");
    }

    /**
     * @brief Set inactive time with rich result
     */
    virtual Result<InactiveTimeResult> setInactiveTime(hid_device* /*device_handle*/, uint8_t /*minutes*/)
    {
        return DeviceError::notSupported("Device does not support inactive time setting");
    }

    /**
     * @brief Read inactive time (auto power-off timer)
     *
     * Only called for devices that list CAP_INACTIVE_TIME in
     * getReadableCapabilities().
     */
    virtual Result<InactiveTimeResult> getInactiveTime(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the inactive time setting");
    }

    /**
     * @brief Get device metadata
     *
     * This can query firmware version, serial number, etc. if device supports it.
     */
    virtual Result<DeviceMetadata> getMetadata(hid_device* device_handle)
    {
        DeviceMetadata meta {
            .name       = getDeviceName(),
            .vendor_id  = getVendorId(),
            .product_id = 0 // Will be set by derived class
        };

        // Try to read HID device strings
        wchar_t manufacturer[128] = {};
        wchar_t product[128]      = {};
        wchar_t serial[128]       = {};

        if (hid_get_manufacturer_string(device_handle, manufacturer, 128) == 0) {
            meta.manufacturer = wstring_to_utf8(manufacturer);
        }

        if (hid_get_product_string(device_handle, product, 128) == 0) {
            meta.product = wstring_to_utf8(product);
        }

        if (hid_get_serial_number_string(device_handle, serial, 128) == 0 && serial[0] != 0) {
            meta.serial_number = wstring_to_utf8(serial);
        }

        return meta;
    }

    /**
     * @brief Get capability information
     */
    virtual Result<CapabilityInfo> getCapabilityInfo(enum capabilities cap)
    {
        CapabilityInfo info {
            .capability  = cap,
            .supported   = (getAdvertisedCapabilities() & B(cap)) != 0,
            .description = capability_to_string(cap),
            .hid_details = getCapabilityDetail(cap)
        };

        return info;
    }

    /**
     * @brief Send notification sound
     */
    virtual Result<NotificationSoundResult> notificationSound(hid_device* /*device_handle*/, uint8_t /*sound_id*/)
    {
        return DeviceError::notSupported("Device does not support notification sounds");
    }

    /**
     * @brief Request chat-mix level
     */
    virtual Result<ChatmixResult> getChatmix(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device does not support chat-mix");
    }

    /**
     * @brief Set voice prompts on/off
     */
    virtual Result<VoicePromptsResult> setVoicePrompts(hid_device* /*device_handle*/, bool /*enabled*/)
    {
        return DeviceError::notSupported("Device does not support voice prompts");
    }

    /**
     * @brief Set rotate-to-mute on/off
     */
    virtual Result<RotateToMuteResult> setRotateToMute(hid_device* /*device_handle*/, bool /*enabled*/)
    {
        return DeviceError::notSupported("Device does not support rotate-to-mute");
    }

    /**
     * @brief Set equalizer preset
     */
    virtual Result<EqualizerPresetResult> setEqualizerPreset(hid_device* /*device_handle*/, uint8_t /*preset*/)
    {
        return DeviceError::notSupported("Device does not support equalizer presets");
    }

    /**
     * @brief Read the active equalizer preset
     *
     * Only called for devices that list CAP_EQUALIZER_PRESET in
     * getReadableCapabilities().
     *
     * Return EQUALIZER_PRESET_CUSTOM (with success) when the active curve does
     * not match any selectable preset. Selectable custom slots retain their
     * numeric preset ID. Reserve DeviceError::notSupported() for devices that
     * cannot read equalizer presets at all.
     */
    virtual Result<EqualizerPresetResult> getEqualizerPreset(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the equalizer preset");
    }

    /**
     * @brief Set custom equalizer settings
     */
    virtual Result<EqualizerResult> setEqualizer(hid_device* /*device_handle*/, const EqualizerSettings& /*settings*/)
    {
        return DeviceError::notSupported("Device does not support custom equalizer");
    }

    /**
     * @brief Set parametric equalizer settings
     */
    virtual Result<ParametricEqualizerResult> setParametricEqualizer(hid_device* /*device_handle*/, const ParametricEqualizerSettings& /*settings*/)
    {
        return DeviceError::notSupported("Device does not support parametric equalizer");
    }

    /**
     * @brief Set microphone mute LED brightness
     */
    virtual Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(hid_device* /*device_handle*/, uint8_t /*brightness*/)
    {
        return DeviceError::notSupported("Device does not support microphone mute LED brightness");
    }

    /**
     * @brief Read microphone mute LED brightness
     *
     * Only called for devices that list CAP_MICROPHONE_MUTE_LED_BRIGHTNESS in
     * getReadableCapabilities().
     */
    virtual Result<MicMuteLedBrightnessResult> getMicMuteLedBrightness(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the microphone mute LED brightness");
    }

    /**
     * @brief Set microphone volume
     */
    virtual Result<MicVolumeResult> setMicVolume(hid_device* /*device_handle*/, uint8_t /*volume*/)
    {
        return DeviceError::notSupported("Device does not support microphone volume");
    }

    /**
     * @brief Set volume limiter
     */
    virtual Result<VolumeLimiterResult> setVolumeLimiter(hid_device* /*device_handle*/, bool /*enabled*/)
    {
        return DeviceError::notSupported("Device does not support volume limiter");
    }

    /**
     * @brief Set bluetooth when powered on setting
     */
    virtual Result<BluetoothWhenPoweredOnResult> setBluetoothWhenPoweredOn(hid_device* /*device_handle*/, bool /*enabled*/)
    {
        return DeviceError::notSupported("Device does not support Bluetooth when powered on");
    }

    /**
     * @brief Set bluetooth call volume
     */
    virtual Result<BluetoothCallVolumeResult> setBluetoothCallVolume(hid_device* /*device_handle*/, uint8_t /*volume*/)
    {
        return DeviceError::notSupported("Device does not support Bluetooth call volume");
    }

    /**
     * @brief Set mic noise filter level
     */
    virtual Result<NoiseFilterResult> setNoiseFilter(hid_device*, uint8_t /*level*/)
    {
        return DeviceError::notSupported("Device does not support mic noise filtering");
    }

    /**
     * @brief Read the mic noise filter level
     *
     * Only called for devices that list CAP_NOISE_FILTER in
     * getReadableCapabilities().
     */
    virtual Result<NoiseFilterResult> getNoiseFilter(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the mic noise filter level");
    }

    /**
     * @brief Read the microphone volume level
     *
     * Only called for devices that list CAP_MICROPHONE_VOLUME in
     * getReadableCapabilities().
     */
    virtual Result<MicVolumeResult> getMicVolume(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the microphone volume level");
    }

    /**
     * @brief Read whether the volume limiter is enabled
     *
     * Only called for devices that list CAP_VOLUME_LIMITER in
     * getReadableCapabilities().
     */
    virtual Result<VolumeLimiterResult> getVolumeLimiter(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read the volume limiter state");
    }

    /**
     * @brief Set headphone active noise cancellation mode (0=off, 1=ANC, 2=ambient)
     */
    virtual Result<AncResult> setAnc(hid_device* /*device_handle*/, uint8_t /*mode*/)
    {
        return DeviceError::notSupported("Device does not support ANC");
    }

    /**
     * @brief Set ANC mode used at power-on (0=off, 1=NC, 2=ambient, 3=mode at power off)
     */
    virtual Result<AncStartupModeResult> setAncStartupMode(hid_device* /*device_handle*/, uint8_t /*mode*/)
    {
        return DeviceError::notSupported("Device does not support ANC startup mode");
    }

    /**
     * @brief Set ANC modes the headset's ANC button cycles through
     */
    virtual Result<AncButtonModesResult> setAncButtonModes(
        hid_device* /*device_handle*/, const AncButtonModes& /*modes*/)
    {
        return DeviceError::notSupported("Device does not support ANC button modes");
    }

    /**
     * @brief Query whether the detachable boom mic is physically attached
     */
    virtual Result<MicAttachmentStatusResult> getMicAttachmentStatus(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device does not support mic attachment status");
    }

    /**
     * @brief Query whether the microphone is muted
     */
    virtual Result<MicMuteStatusResult> getMicMuteStatus(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device does not support microphone mute status");
    }

    /**
     * @brief Set the headset (output) volume
     *
     * Controls the volume of the headset hardware itself (e.g. the same value
     * the on-device volume wheel changes), not the OS mixer volume.
     */
    virtual Result<HeadsetVolumeResult> setHeadsetVolume(hid_device* /*device_handle*/, uint8_t /*volume*/)
    {
        return DeviceError::notSupported("Device does not support headset volume control");
    }

    /**
     * @brief Read the headset (output) volume
     *
     * Only called for devices that list CAP_HEADSET_VOLUME in
     * getReadableCapabilities().
     */
    virtual Result<HeadsetVolumeResult> getHeadsetVolume(hid_device* /*device_handle*/)
    {
        return DeviceError::notSupported("Device cannot read headset volume");
    }

    // ========================================================================
    // C interface conversion
    // ========================================================================

    /**
     * @brief Convert this C++ device to a C struct device
     *
     * This allows the C++ implementation to interoperate with
     * the existing C codebase.
     */
    virtual struct device* toCDevice();

protected:
    // ========================================================================
    // HID Interface
    // ========================================================================

    /**
     * @brief Get HID interface singleton
     */
    [[nodiscard]] virtual auto getHIDInterface() const -> HIDInterface&
    {
        static RealHIDInterface instance;
        return instance;
    }

    /**
     * @brief Get serial interface singleton, for devices that use a serial port
     */
    [[nodiscard]] virtual auto getSerialInterface() const -> SerialInterface&
    {
        static RealSerialInterface instance;
        return instance;
    }
    // ========================================================================
    // Modern HID Abstractions (C++20 style with Result<T>)
    // ========================================================================

    /**
     * @brief Write data to HID device with modern error handling
     *
     * Modern C++20 abstraction over raw HID write operations. Uses dependency
     * injection for testability, std::span for safety, Result<T> for error
     * handling, and [[nodiscard]] to ensure errors are handled.
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Data to write (automatically sized via std::span)
     * @return Result<void> - success or descriptive error
     *
     * @example
     * std::array<uint8_t, 3> cmd { 0x0, 0x39, level };
     * if (auto result = writeHID(device_handle, cmd); !result) {
     *     return result.error();
     * }
     */
    [[nodiscard]] auto writeHID(hid_device* device_handle,
        std::span<const uint8_t> data) const -> Result<void>
    {
        return getHIDInterface().write(device_handle, data);
    }

    /**
     * @brief Write data with explicit size to HID device
     *
     * Overload for when you need to write a specific size (e.g., MSG_SIZE = 64)
     * even when the actual data buffer is smaller.
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Data buffer
     * @param size Number of bytes to write (will pad with zeros if needed)
     * @return Result<void> - success or error with context
     */
    [[nodiscard]] auto writeHID(hid_device* device_handle,
        std::span<const uint8_t> data,
        size_t size) const -> Result<void>
    {
        return getHIDInterface().write(device_handle, data, size);
    }

    /**
     * @brief Read from HID device with timeout
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Buffer to read into
     * @param timeout_ms Timeout in milliseconds (0 = non-blocking, -1 = blocking)
     * @return Result<size_t> - number of bytes read or error
     */
    [[nodiscard]] auto readHIDTimeout(hid_device* device_handle,
        std::span<uint8_t> data,
        int timeout_ms) const -> Result<size_t>
    {
        return getHIDInterface().readTimeout(device_handle, data, timeout_ms);
    }

    /**
     * @brief Send feature report to HID device
     *
     * Feature reports are used for device configuration and settings that
     * persist across power cycles.
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Feature report data (first byte is usually report ID)
     * @return Result<void> - success or error
     */
    [[nodiscard]] auto sendFeatureReport(hid_device* device_handle,
        std::span<const uint8_t> data) const -> Result<void>
    {
        return getHIDInterface().sendFeatureReport(device_handle, data);
    }

    /**
     * @brief Send feature report with explicit size
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Feature report buffer
     * @param size Number of bytes to send
     * @return Result<void> - success or error
     */
    [[nodiscard]] auto sendFeatureReport(hid_device* device_handle,
        std::span<const uint8_t> data,
        size_t size) const -> Result<void>
    {
        return getHIDInterface().sendFeatureReport(device_handle, data, size);
    }

    /**
     * @brief Get feature report from HID device
     *
     * Retrieves a feature report from the device. The first byte of the
     * buffer should be set to the report ID you want to retrieve.
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Buffer to read into (first byte = report ID)
     * @return Result<size_t> - number of bytes read or error
     */
    [[nodiscard]] auto getFeatureReport(hid_device* device_handle,
        std::span<uint8_t> data) const -> Result<size_t>
    {
        return getHIDInterface().getFeatureReport(device_handle, data);
    }

    /**
     * @brief Get input report from HID device
     *
     * Retrieves an input report using the control channel. The first byte
     * should be set to the report ID.
     *
     * @param device_handle HID device handle (can be nullptr for mocks)
     * @param data Buffer to read into (first byte = report ID)
     * @return Result<size_t> - number of bytes read or error
     */
    [[nodiscard]] auto getInputReport(hid_device* device_handle,
        std::span<uint8_t> data) const -> Result<size_t>
    {
        return getHIDInterface().getInputReport(device_handle, data);
    }

private:
    uint16_t matched_product_id_ = 0;

    // Cache for C struct conversion (allocated on first call to toCDevice)
    std::unique_ptr<struct device> c_device_cache;
};

} // namespace headsetcontrol
