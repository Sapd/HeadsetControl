#pragma once
/**
 * @file headsetcontrol.hpp
 * @brief High-level API for HeadsetControl library
 *
 * This header provides a simple, HID-abstracted interface for controlling
 * USB headsets. Users don't need to deal with HID handles or device paths.
 *
 * Example usage:
 * @code
 * #include <headsetcontrol.hpp>
 *
 * int main() {
 *     // Discover connected headsets
 *     auto headsets = headsetcontrol::discover();
 *
 *     for (auto& headset : headsets) {
 *         std::cout << headset.name() << "\n";
 *
 *         if (headset.supports(CAP_BATTERY_STATUS)) {
 *             auto battery = headset.getBattery();
 *             if (battery) {
 *                 std::cout << "Battery: " << battery->level_percent << "%\n";
 *             }
 *         }
 *
 *         if (headset.supports(CAP_SIDETONE)) {
 *             headset.setSidetone(64);
 *         }
 *     }
 * }
 * @endcode
 */

#include "device.hpp"
#include "result_types.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace headsetcontrol {

// Forward declarations (internal implementation)
class HIDDevice;
class HeadsetImpl;

/**
 * @brief Represents a connected headset with high-level control API
 *
 * This class manages HID connections internally and provides a simple
 * interface for headset control. Connections are established lazily
 * when needed and cached for efficiency.
 *
 * The Headset object is movable but not copyable.
 */
class Headset {
public:
    Headset(Headset&&) noexcept;
    Headset& operator=(Headset&&) noexcept;
    ~Headset();

    // Non-copyable
    Headset(const Headset&)            = delete;
    Headset& operator=(const Headset&) = delete;

    // ========================================================================
    // Device Information
    // ========================================================================

    /**
     * @brief Get the device name
     */
    [[nodiscard]] std::string_view name() const;

    /**
     * @brief Get USB vendor ID
     */
    [[nodiscard]] uint16_t vendorId() const;

    /**
     * @brief Get USB product ID
     */
    [[nodiscard]] uint16_t productId() const;

    /**
     * @brief Get USB vendor name from HID enumeration
     * @return Empty string if unavailable
     */
    [[nodiscard]] std::string_view vendorName() const;

    /**
     * @brief Get the product name
     *
     * Starts as the USB product string from HID enumeration. The first call that
     * opens the device lets it refine the name, e.g. a dongle reporting the
     * headset paired to it, so read it after that call to get the refined name.
     * A view taken earlier keeps the USB string and stays valid.
     *
     * @return Empty string if unavailable
     */
    [[nodiscard]] std::string_view productName() const;

    /**
     * @brief Check if a capability is supported
     */
    [[nodiscard]] bool supports(enum capabilities cap) const;

    /**
     * @brief Get bitmask of all supported capabilities
     */
    [[nodiscard]] int capabilitiesMask() const;

    /**
     * @brief Check if a supported capability can also be read back
     *
     * E.g. canRead(CAP_HEADSET_VOLUME) means getHeadsetVolume() is available.
     */
    [[nodiscard]] bool canRead(enum capabilities cap) const;

    /**
     * @brief Get bitmask of capabilities that can also be read back
     *
     * Uses the same bits as capabilitiesMask().
     */
    [[nodiscard]] int readableCapabilitiesMask() const;

    /**
     * @brief Get list of supported capability names
     */
    [[nodiscard]] std::vector<std::string_view> capabilityNames() const;

    // ========================================================================
    // Battery & Status
    // ========================================================================

    /**
     * @brief Get battery status
     * @return Battery info or error
     */
    [[nodiscard]] Result<BatteryResult> getBattery();

    /**
     * @brief Get chat-mix level
     * @return Chat-mix info or error
     */
    [[nodiscard]] Result<ChatmixResult> getChatmix();

    /**
     * @brief Get the device's sidetone control mode without opening a HID connection.
     *
     * Works on write-only devices. Returns Unknown if sidetone is unsupported or
     * the driver has not declared a mode. Check CAP_SIDETONE for write support.
     */
    [[nodiscard]] SidetoneMode getSidetoneMode() const;

    /**
     * @brief Get the current sidetone level
     * @return Sidetone info or error
     */
    [[nodiscard]] Result<SidetoneResult> getSidetone();

    // ========================================================================
    // Audio Controls
    // ========================================================================

    /**
     * @brief Set sidetone level
     * @param level Sidetone level (0-128, 0 = off)
     * @return Result info or error
     */
    [[nodiscard]] Result<SidetoneResult> setSidetone(uint8_t level);

    /**
     * @brief Set volume limiter
     * @param enabled Enable/disable volume limiter
     */
    [[nodiscard]] Result<VolumeLimiterResult> setVolumeLimiter(bool enabled);

    /**
     * @brief Set the headset (output) volume
     *
     * Controls the volume of the headset hardware itself (the value the
     * on-device volume wheel changes), not the OS mixer volume.
     *
     * @param volume Volume level (0-128)
     */
    [[nodiscard]] Result<HeadsetVolumeResult> setHeadsetVolume(uint8_t volume);

    /**
     * @brief Read the headset (output) volume
     *
     * Only available when canRead(CAP_HEADSET_VOLUME) is true.
     */
    [[nodiscard]] Result<HeadsetVolumeResult> getHeadsetVolume();

    // ========================================================================
    // Equalizer
    // ========================================================================

    /**
     * @brief Set equalizer preset
     * @param preset Preset ID
     */
    [[nodiscard]] Result<EqualizerPresetResult> setEqualizerPreset(uint8_t preset);

    /**
     * @brief Read the active equalizer preset
     *
     * Only available when canRead(CAP_EQUALIZER_PRESET) is true. Returns
     * EQUALIZER_PRESET_CUSTOM on success when the active curve does not match
     * any selectable preset. Selectable custom slots retain their numeric ID.
     */
    [[nodiscard]] Result<EqualizerPresetResult> getEqualizerPreset();

    /**
     * @brief Set custom equalizer curve
     * @param settings Equalizer band values
     */
    [[nodiscard]] Result<EqualizerResult> setEqualizer(const EqualizerSettings& settings);

    /**
     * @brief Set parametric equalizer
     * @param settings Parametric EQ bands
     */
    [[nodiscard]] Result<ParametricEqualizerResult> setParametricEqualizer(
        const ParametricEqualizerSettings& settings);

    /**
     * @brief Get equalizer info (bands, range, etc.)
     */
    [[nodiscard]] std::optional<EqualizerInfo> getEqualizerInfo() const;

    /**
     * @brief Get parametric equalizer info
     */
    [[nodiscard]] std::optional<ParametricEqualizerInfo> getParametricEqualizerInfo() const;

    /**
     * @brief Get number of equalizer presets
     */
    [[nodiscard]] uint8_t getEqualizerPresetsCount() const;

    /**
     * @brief Get equalizer preset definitions
     */
    [[nodiscard]] std::optional<EqualizerPresets> getEqualizerPresets() const;

    // ========================================================================
    // Microphone
    // ========================================================================

    /**
     * @brief Set microphone volume
     * @param volume Volume level (0-128)
     */
    [[nodiscard]] Result<MicVolumeResult> setMicVolume(uint8_t volume);

    /**
     * @brief Set microphone mute LED brightness
     * @param brightness Brightness level (0-3)
     */
    [[nodiscard]] Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(uint8_t brightness);

    /**
     * @brief Read microphone mute LED brightness
     *
     * Only available when canRead(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS) is true.
     */
    [[nodiscard]] Result<MicMuteLedBrightnessResult> getMicMuteLedBrightness();

    /**
     * @brief Set microphone noise filter level
     * @param level 0 = off, 1 = low, 2 = high
     */
    [[nodiscard]] Result<NoiseFilterResult> setNoiseFilter(uint8_t level);

    /**
     * @brief Read the microphone noise filter level
     *
     * Only available when canRead(CAP_NOISE_FILTER) is true.
     */
    [[nodiscard]] Result<NoiseFilterResult> getNoiseFilter();

    /**
     * @brief Read the microphone volume level
     *
     * Only available when canRead(CAP_MICROPHONE_VOLUME) is true.
     */
    [[nodiscard]] Result<MicVolumeResult> getMicVolume();

    /**
     * @brief Read whether the volume limiter is enabled
     *
     * Only available when canRead(CAP_VOLUME_LIMITER) is true.
     */
    [[nodiscard]] Result<VolumeLimiterResult> getVolumeLimiter();

    /**
     * @brief Get microphone mute status
     */
    [[nodiscard]] Result<MicMuteStatusResult> getMicMuteStatus();

    /**
     * @brief Get whether the detachable boom mic is attached
     */
    [[nodiscard]] Result<MicAttachmentStatusResult> getMicAttachmentStatus();

    /**
     * @brief Set rotate-to-mute feature
     * @param enabled Enable/disable
     */
    [[nodiscard]] Result<RotateToMuteResult> setRotateToMute(bool enabled);

    // ========================================================================
    // Lights & Audio Cues
    // ========================================================================

    /**
     * @brief Set lights on/off
     * @param enabled Enable/disable lights
     */
    [[nodiscard]] Result<LightsResult> setLights(bool enabled);

    /**
     * @brief Set the color of the lights, which also turns them on
     *
     * Applies to every LED zone. Black is a valid color and may switch the
     * lights off on some devices.
     *
     * @param color Color to set
     */
    [[nodiscard]] Result<LightColorResult> setLightColor(const LightColorSettings& color);

    /**
     * @brief Set voice prompts on/off
     * @param enabled Enable/disable voice prompts
     */
    [[nodiscard]] Result<VoicePromptsResult> setVoicePrompts(bool enabled);

    /**
     * @brief Play notification sound
     * @param soundId Sound ID to play
     */
    [[nodiscard]] Result<NotificationSoundResult> playNotificationSound(uint8_t soundId);

    // ========================================================================
    // Power & Bluetooth
    // ========================================================================

    /**
     * @brief Set inactive time (auto power-off)
     * @param minutes Minutes until power-off (0 = disabled)
     */
    [[nodiscard]] Result<InactiveTimeResult> setInactiveTime(uint8_t minutes);

    /**
     * @brief Read inactive time (auto power-off)
     *
     * Only available when canRead(CAP_INACTIVE_TIME) is true.
     */
    [[nodiscard]] Result<InactiveTimeResult> getInactiveTime();

    /**
     * @brief Set Bluetooth when powered on
     * @param enabled Enable/disable Bluetooth at power-on
     */
    [[nodiscard]] Result<BluetoothWhenPoweredOnResult> setBluetoothWhenPoweredOn(bool enabled);

    /**
     * @brief Set Bluetooth call volume
     * @param volume Volume level
     */
    [[nodiscard]] Result<BluetoothCallVolumeResult> setBluetoothCallVolume(uint8_t volume);

    /**
     * @brief Set active noise cancellation mode
     * @param mode 0 = off, 1 = noise cancelling, 2 = ambient sound
     */
    [[nodiscard]] Result<AncResult> setAnc(uint8_t mode);

    /**
     * @brief Set ANC mode used at power-on
     * @param mode 0 = off, 1 = noise cancelling, 2 = ambient sound, 3 = mode at power off
     */
    [[nodiscard]] Result<AncStartupModeResult> setAncStartupMode(uint8_t mode);

    /**
     * @brief Set ANC modes the headset's ANC button cycles through
     * @param modes Modes to include; at least one must be set
     */
    [[nodiscard]] Result<AncButtonModesResult> setAncButtonModes(const AncButtonModes& modes);

private:
    friend class HeadsetImpl;
    friend std::vector<Headset> discover();
    friend std::vector<Headset> discoverAll();

    // Private constructor - use discover() to create instances
    explicit Headset(std::unique_ptr<HeadsetImpl> impl);

    std::unique_ptr<HeadsetImpl> impl_;
};

// ============================================================================
// Discovery Functions
// ============================================================================

/**
 * @brief Discover connected headsets
 *
 * Scans USB devices and returns a list of supported headsets.
 * The library is automatically initialized on first call.
 *
 * @return Vector of discovered headsets
 *
 * @code
 * auto headsets = headsetcontrol::discover();
 * if (headsets.empty()) {
 *     std::cout << "No supported headsets found\n";
 * }
 * @endcode
 */
[[nodiscard]] std::vector<Headset> discover();

/**
 * @brief Discover all supported headsets including duplicates
 *
 * Unlike discover(), this returns all matching USB devices even if
 * multiple devices of the same model are connected.
 *
 * @return Vector of all discovered headsets
 */
[[nodiscard]] std::vector<Headset> discoverAll();

/**
 * @brief Get library version string
 */
[[nodiscard]] std::string_view version();

/**
 * @brief Get list of all supported device names
 *
 * Returns names of all devices the library can control,
 * regardless of whether they're currently connected.
 */
[[nodiscard]] std::vector<std::string_view> supportedDevices();

/**
 * @brief Enable or disable test device mode
 *
 * When enabled, discover() and discoverAll() will include the
 * HeadsetControl Test device (0xF00B:0xA00C) even when no physical
 * device is connected. This is useful for testing and development.
 *
 * @param enable true to enable test device, false to disable
 *
 * @code
 * headsetcontrol::enableTestDevice(true);
 * auto headsets = headsetcontrol::discover();
 * // headsets will include the test device
 * @endcode
 */
void enableTestDevice(bool enable = true);

/**
 * @brief Check if test device mode is enabled
 *
 * @return true if test device mode is enabled
 */
[[nodiscard]] bool isTestDeviceEnabled();

// ============================================================================
// Configuration Functions
// ============================================================================

/**
 * @brief Set the HID device timeout
 *
 * Controls how long HID read operations wait for a response.
 * Default is 5000ms (5 seconds).
 *
 * @param timeout_ms Timeout in milliseconds
 */
void setDeviceTimeout(int timeout_ms);

/**
 * @brief Get the current HID device timeout
 *
 * @return Timeout in milliseconds
 */
[[nodiscard]] int getDeviceTimeout();

/**
 * @brief Set the test profile for the test device
 *
 * Controls the behavior of the HeadsetControl Test device.
 * Only useful when test device mode is enabled.
 *
 * Profiles:
 * - 0: Normal operation (default; 42%, 3650 mV, ~302 min to empty)
 * - 1: HID errors for battery and most get/set calls
 * - 2: Charging (50%, ~60 min to full)
 * - 3: Battery without extended info (64%, no optional fields)
 * - 4: Battery unavailable (device offline error)
 * - 5: Timeout errors
 * - 6: Full battery (100%, 720 min to empty); headset volume settable only
 * - 7: Low battery (10%, 72 min to empty)
 * - 8: Charging, level not yet reported (level -1, BATTERY_CHARGING)
 * - 9: Battery only (42%, available), no sidetone
 * - 10: Limited capabilities (sidetone, lights, battery only; nothing readable)
 *
 * @param profile Profile number
 */
void setTestProfile(int profile);

/**
 * @brief Get the current test profile
 *
 * @return Current test profile number
 */
[[nodiscard]] int getTestProfile();

} // namespace headsetcontrol
