#pragma once

#include "device.hpp"
#include "hid_device.hpp"
#include "hidapi.h"
#include "result_types.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <thread>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {
/**
 * @brief Moondrop GM01 Pro
 *
 * Features:
 * - Battery level
 */

class MoondropGM01Pro : public HIDDevice {
public:
    static constexpr std::array<uint16_t, 1> PRODUCT_IDS { 0x0133 };

    static constexpr std::chrono::milliseconds MIN_GAP_TIME { 50 };

    static constexpr unsigned int MSG_SIZE = 64;
    using Message                          = std::vector<uint8_t>;

    static constexpr unsigned int OFFSET_REPORT_ID  = 0;
    static constexpr unsigned int OFFSET_MSG_TYPE   = 1;
    static constexpr unsigned int OFFSET_CMD        = 2;
    static constexpr unsigned int OFFSET_DATA_LEN   = 3;
    static constexpr unsigned int OFFSET_DATA_START = 4;

    static constexpr unsigned int OFFSET_LINK_STATUS   = 4;
    static constexpr unsigned int OFFSET_BATTERY_LEVEL = 9;
    static constexpr unsigned int OFFSET_PROMPT_STATUS = 4;
    static constexpr unsigned int OFFSET_PROMPT_VOLUME = 5;
    static constexpr unsigned int OFFSET_PROMPT_VOICE  = 6;

    static constexpr uint8_t REPORT_ID      = 0x4B;
    static constexpr uint8_t MSG_TYPE_READ  = 0x80;
    static constexpr uint8_t MSG_TYPE_WRITE = 0x01;

    static constexpr uint8_t CMD_LINK    = 0x31;
    static constexpr uint8_t CMD_BATTERY = 0x27;
    static constexpr uint8_t CMD_LED     = 0x28;
    static constexpr uint8_t CMD_PROMPT  = 0x2b;

    // For settings that have an ON or OFF state
    static constexpr uint8_t SETTING_STATE_ON  = 0x01;
    static constexpr uint8_t SETTING_STATE_OFF = 0x00;

    static constexpr uint8_t BATTERY_MAX_LEVEL = 100;

    static constexpr int expectedWriteDataSize(uint8_t cmd) noexcept
    {
        switch (cmd) {
        case CMD_LED:
            return 1;
        case CMD_PROMPT:
            return 3;
        default:
            // Command not writable or unknown command
            return -1;
        }
    }

    static constexpr int expectedReadDataSize(uint8_t cmd) noexcept
    {
        switch (cmd) {
        case CMD_LINK:
            return 1;
        case CMD_BATTERY:
            return 6;
        case CMD_LED:
            return 1;
        case CMD_PROMPT:
            return 3;
        default:
            // Unknown command
            return -1;
        }
    }

    uint16_t getVendorId() const override
    {
        return 0x35D8;
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { PRODUCT_IDS.begin(), PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "Moondrop GM01 Pro";
    }

    int getCapabilities() const override
    {
        // Return bitmask of supported capabilities
        return B(CAP_BATTERY_STATUS) | B(CAP_LIGHTS) | B(CAP_VOICE_PROMPTS);
    }

    constexpr uint8_t getSupportedPlatforms() const override
    {
        // Untested on Windows and Mac
        return PLATFORM_LINUX;
    }

    constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const override
    {
        return { .usagepage = 0x000C, .usageid = 0x0001, .interface_id = 3 };
    }

    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {

        auto response = getSetting(device_handle, CMD_BATTERY);

        if (!response) {
            return response.error();
        }

        const auto& battery_response = response.value();
        const auto battery_level     = battery_response.at(OFFSET_BATTERY_LEVEL);

        if (battery_level > BATTERY_MAX_LEVEL) {
            std::string error_msg = std::format("Invalid battery level: {}%. Is greater than 100%", battery_level);
            return DeviceError::protocolError(error_msg);
        }

        // Battery charging is not reported by the device
        return BatteryResult {
            .level_percent = battery_level,
            .status        = BATTERY_AVAILABLE,
            .raw_data      = std::vector<uint8_t> { battery_response.begin(), battery_response.end() },
        };
    }

    Result<LightsResult> setLights(hid_device* device_handle, bool state) override
    {
        Message lights_data  = { (state ? SETTING_STATE_ON : SETTING_STATE_OFF) };
        auto send_msg_result = setSetting(device_handle, CMD_LED, lights_data);

        if (send_msg_result.hasError()) {
            return send_msg_result.error();
        }

        return LightsResult {
            .enabled = state,
            .mode    = state ? "on" : "off",
        };
    }

    Result<VoicePromptsResult> setVoicePrompts(hid_device* device_handle, bool state) override
    {
        // Get current values for voice prompt volume and voice
        auto get_init_response = getSetting(device_handle, CMD_PROMPT);
        if (!get_init_response) {
            return get_init_response.error();
        }

        const uint8_t init_volume = get_init_response.value().at(OFFSET_PROMPT_VOLUME);
        const uint8_t init_voice  = get_init_response.value().at(OFFSET_PROMPT_VOICE);

        Message prompt_data = { (state ? SETTING_STATE_ON : SETTING_STATE_OFF), init_volume, init_voice };

        auto send_msg_result = setSetting(device_handle, CMD_PROMPT, prompt_data);
        if (send_msg_result.hasError()) {
            return send_msg_result.error();
        }

        return VoicePromptsResult { .enabled = state };
    }

private:
    using clock                 = std::chrono::steady_clock;
    using milliseconds          = std::chrono::milliseconds;
    clock::time_point last_send = clock::now() - MIN_GAP_TIME;

    Result<void> sendMessage(hid_device* device_handle, uint8_t cmd, std::span<const uint8_t> data = {}, uint8_t msg_type = MSG_TYPE_READ)
    {

        // Check if trying to send payload on MSG_TYPE_READ
        if (!data.empty() && msg_type == MSG_TYPE_READ) {
            std::string error_msg = std::format("Command {:02X} does not accept data on message type MSG_TYPE_READ", cmd);
            return DeviceError::invalidParameter(error_msg);
        }

        // Ensure messages are paced. Will be useful when doing multiple sends
        auto elapsed = clock::now() - last_send;
        if (elapsed < MIN_GAP_TIME)
            std::this_thread::sleep_for(std::chrono::duration_cast<milliseconds>(MIN_GAP_TIME - elapsed));

        int expected_size = expectedWriteDataSize(cmd);

        if (msg_type == MSG_TYPE_WRITE) {

            if (expected_size == -1) {
                std::string error_msg = std::format("Command {:02X} is not writable or unknown", cmd);
                return DeviceError::invalidParameter(error_msg);
            }

            if (static_cast<size_t>(expected_size) != data.size()) {
                std::string error_msg = std::format("Command {:02X} expects data size {}, got data size {}", cmd, expected_size, data.size());
                return DeviceError::invalidParameter(error_msg);
            }
        }

        auto data_size = static_cast<uint8_t>(data.size());

        Message request { REPORT_ID, msg_type, cmd, data_size };

        request.insert(request.end(), data.begin(), data.end());
        request.resize(MSG_SIZE, 0);

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        last_send = clock::now();
        return {};
    }

    Result<Message> receiveMessage(hid_device* device_handle, uint8_t cmd)
    {
        using std::chrono::milliseconds;
        const auto end = clock::now() + milliseconds { hsc_device_timeout };
        Message response(MSG_SIZE);

        while (true) {
            const auto remaining = std::chrono::duration_cast<milliseconds>(end - clock::now());
            if (remaining <= std::chrono::milliseconds::zero()) {
                std::string error_msg = std::format("Device did not respond with command: {:02X} in time", cmd);
                return DeviceError::timeout(error_msg);
            }

            auto read_result = readHIDTimeout(device_handle, response, static_cast<int>(remaining.count()));
            if (!read_result) {

                return read_result.error();
            }

            bool responded = *read_result == MSG_SIZE && response.at(OFFSET_REPORT_ID) == REPORT_ID
                && response.at(OFFSET_MSG_TYPE) == MSG_TYPE_READ && response.at(OFFSET_CMD) == cmd;
            if (!responded) {
                continue; // Ignore unsolicited packets
            }

            int expected_size      = expectedReadDataSize(cmd);
            int response_data_size = static_cast<int>(response.at(OFFSET_DATA_LEN));

            if (expected_size == -1) {
                std::string error_msg = std::format("Command {:02X} is unknown", cmd);
                return DeviceError::protocolError(error_msg);
            }

            if (expected_size != response_data_size) {
                std::string error_msg = std::format("Command {:02X} expected data size is {}, got data size {}", cmd, expected_size, response_data_size);
                return DeviceError::protocolError(error_msg);
            }

            return response;
        }
    }

    // Request link check
    Result<bool> checkLink(hid_device* device_handle)
    {

        auto send_verified = sendMessage(device_handle, CMD_LINK);

        if (send_verified.hasError()) {
            return send_verified.error();
        }

        auto response = receiveMessage(device_handle, CMD_LINK);

        if (!response) {
            return response.error();
        }

        const auto& link_response = response.value();

        return static_cast<bool>(link_response.at(OFFSET_LINK_STATUS));
    }

    // Verify headset connection to dongle
    Result<void> verifyLink(hid_device* device_handle)
    {
        auto link_result = checkLink(device_handle);
        if (link_result.hasError()) {
            return link_result.error();
        }

        if (!link_result.value()) {
            return DeviceError::deviceOffline("Headset is not connected to the dongle");
        }

        return {};
    }

    static std::span<const uint8_t> getMessageData(uint8_t cmd, std::span<const uint8_t> msg, uint8_t mode = MSG_TYPE_READ)
    {
        auto data_size = mode == MSG_TYPE_READ ? expectedReadDataSize(cmd) : expectedWriteDataSize(cmd);
        return msg.subspan(OFFSET_DATA_START, data_size);
    }

    Result<Message> getSetting(hid_device* device_handle, uint8_t cmd)
    {

        if (auto verify_link = verifyLink(device_handle); verify_link.hasError()) {
            return verify_link.error();
        }

        auto send_msg_result = sendMessage(device_handle, cmd);

        if (send_msg_result.hasError()) {
            return send_msg_result.error();
        }

        auto response = receiveMessage(device_handle, cmd);

        if (!response) {
            return response.error();
        }

        return response;
    }

    Result<void> setSetting(hid_device* device_handle, uint8_t cmd, std::span<const uint8_t> data)
    {
        if (auto verify_link = verifyLink(device_handle); verify_link.hasError()) {
            return verify_link.error();
        }

        if (auto send_msg_result = sendMessage(device_handle, cmd, data, MSG_TYPE_WRITE); send_msg_result.hasError()) {
            return send_msg_result.error();
        }

        // Verify if write is successful
        auto response = getSetting(device_handle, cmd);
        if (!response) {
            return response.error();
        }

        std::span<const uint8_t> response_data = getMessageData(cmd, response.value());
        if (!std::ranges::equal(response_data, data)) {
            std::string error_msg = std::format("Command {:02X} write failed", cmd);
            return DeviceError::protocolError(error_msg);
        }

        return {};
    }
};
} // namespace headsetcontrol
