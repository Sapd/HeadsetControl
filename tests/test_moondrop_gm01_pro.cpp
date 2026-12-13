#include "device.hpp"
#include "device_registry.hpp"
#include "devices/moondrop_gm01_pro.hpp"
#include "headsetcontrol_c.h"
#include "hid_interface.hpp"
#include "result_types.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace headsetcontrol::testing {
class MdrpGM01ProTestFailure : public std::runtime_error {

public:
    explicit MdrpGM01ProTestFailure(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#define MDRP_GM01_PRO_ASSERT(condition, message)                                         \
    do {                                                                                 \
        if (!(condition))                                                                \
            throw MdrpGM01ProTestFailure(std::string("Assertion failed: ") + (message)); \
    } while (false)

using Message = std::vector<uint8_t>;

auto* const MDRP_GM01_PRO_TEST_HANDLE = reinterpret_cast<hid_device*>(0x1);

class MdrpGM01ProMockHID final : public HIDInterface {
public:
    bool answer                = true;
    bool answer_with_unrelated = false;
    bool wrong_data_size       = false;
    bool wrong_write           = false;
    bool fail_write            = false;
    bool short_reply           = false;
    /*
     * CMD_LINK is called before almost every known command
     * needs its own flags in order to properly test
     * wrong frame for other commands
     */
    bool answer_link          = true;
    bool wrong_link_data_size = false;
    bool short_link_reply     = false;
    Message battery_reply     = { 0x4B, 0x80, 0x27, 0x06, 0x00, 0x00, 0x00, 0x00, 0x01, 0x32 };
    Message link_reply        = { 0x4B, 0x80, 0x31, 0x01, 0x01 };
    Message led_reply         = { 0x4B, 0x80, 0x28, 0x01, 0x01 };
    Message prompt_reply      = { 0x4B, 0x80, 0x2b, 0x03, 0x01, 0x64, 0x00 };
    std::vector<Message> writes;
    std::deque<Message> pending;

    Result<void> write(hid_device*, std::span<const uint8_t> data) override
    {
        writes.emplace_back(data.begin(), data.end());
        if (answer_with_unrelated) {
            /*
             * Simulate device responding with unrelated packet before target response
             * link_reply cannot be used as dummy filler reply
             * because it is called before almost every request
             */
            if (data.size() > 2 && data[2] == MoondropGM01Pro::CMD_LED) {
                pending.push_back(resizeReplyToMsgSize(battery_reply));
            } else {
                pending.push_back(resizeReplyToMsgSize(led_reply));
            }
        }

        if (data.size() >= 2 && data[0] == MoondropGM01Pro::REPORT_ID) {
            if (data[1] == MoondropGM01Pro::MSG_TYPE_READ) {
                if (data[2] == MoondropGM01Pro::CMD_BATTERY && answer) {
                    Message final_reply = battery_reply;
                    if (wrong_data_size) {
                        final_reply = resizeReplyToWrongDataSize(final_reply, INVALID_BATTERY_DATA_SIZE_MSG_SIZE, INVALID_BATTERY_DATA_SIZE);
                    }
                    pending.push_back(resizeReplyToMsgSize(final_reply, short_reply));
                } else if (data[2] == MoondropGM01Pro::CMD_LED && answer) {
                    Message final_reply = led_reply;
                    if (wrong_data_size) {
                        final_reply = resizeReplyToWrongDataSize(final_reply, INVALID_LED_DATA_SIZE_MSG_SIZE, INVALID_LED_DATA_SIZE);
                    }
                    pending.push_back(resizeReplyToMsgSize(final_reply, short_reply));
                } else if (data[2] == MoondropGM01Pro::CMD_LINK && answer_link) {
                    Message final_reply = link_reply;
                    if (wrong_link_data_size) {
                        final_reply = resizeReplyToWrongDataSize(final_reply, INVALID_LINK_DATA_SIZE_MSG_SIZE, INVALID_LINK_DATA_SIZE);
                    }
                    pending.push_back(resizeReplyToMsgSize(final_reply, short_link_reply));
                } else if (data[2] == MoondropGM01Pro::CMD_PROMPT && answer) {
                    Message final_reply = prompt_reply;
                    if (wrong_data_size) {
                        final_reply = resizeReplyToWrongDataSize(final_reply, INVALID_PROMPT_DATA_MSG_SIZE, INVALID_PROMPT_DATA_SIZE);
                    }
                    pending.push_back(resizeReplyToMsgSize(final_reply, short_reply));
                }
            } else if (data[1] == MoondropGM01Pro::MSG_TYPE_WRITE) {
                if (data[2] == MoondropGM01Pro::CMD_LED && !fail_write) {
                    auto data_value = getWriteDataValue(MoondropGM01Pro::CMD_LED, data, wrong_write);
                    std::ranges::copy(data_value, led_reply.begin() + MoondropGM01Pro::OFFSET_DATA_START);
                }
                if (data[2] == MoondropGM01Pro::CMD_PROMPT && !fail_write) {
                    auto data_value = getWriteDataValue(MoondropGM01Pro::CMD_PROMPT, data, wrong_write);
                    std::ranges::copy(data_value, prompt_reply.begin() + MoondropGM01Pro::OFFSET_DATA_START);
                }
            }
        }

        return {};
    }

    Result<void> write(hid_device* device_handle, std::span<const uint8_t> data, size_t size) override
    {
        return write(device_handle, data.first(size));
    }

    Result<size_t> readTimeout(hid_device*, std::span<uint8_t> data, int) override
    {
        if (pending.empty())
            return DeviceError::timeout("Simulated silence");
        const Message next = pending.front();
        pending.pop_front();
        const size_t count = std::min(next.size(), data.size());
        std::ranges::fill(data, uint8_t { 0 });
        std::copy_n(next.begin(), count, data.begin());

        return count;
    }

    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>) override
    {
        return DeviceError::notSupported("unused");
    }
    Result<void> sendFeatureReport(hid_device*, std::span<const uint8_t>, size_t) override
    {
        return DeviceError::notSupported("unused");
    }
    Result<size_t> getFeatureReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("unused");
    }
    Result<size_t> getInputReport(hid_device*, std::span<uint8_t>) override
    {
        return DeviceError::notSupported("unused");
    }

private:
    const uint8_t INVALID_BATTERY_DATA_SIZE = 1;
    const uint8_t INVALID_LINK_DATA_SIZE    = 2;
    const uint8_t INVALID_LED_DATA_SIZE     = 3;
    const uint8_t INVALID_PROMPT_DATA_SIZE  = 1;

    const size_t INVALID_BATTERY_DATA_SIZE_MSG_SIZE = 5;
    const size_t INVALID_LED_DATA_SIZE_MSG_SIZE     = 7;
    const size_t INVALID_LINK_DATA_SIZE_MSG_SIZE    = 80;
    const uint8_t INVALID_PROMPT_DATA_MSG_SIZE      = 67;

    const Message WRONG_WRITE_LED_DATA { 0x03 };

    static Message resizeReplyToMsgSize(Message reply, bool short_reply = false)
    {
        if (!short_reply) {
            reply.resize(MoondropGM01Pro::MSG_SIZE, 0);
        }

        return reply;
    }

    static Message resizeReplyToWrongDataSize(Message reply, size_t new_msg_size, size_t new_data_size)
    {
        reply[3] = static_cast<uint8_t>(new_data_size);
        reply.resize(new_msg_size, 0);
        return reply;
    }

    Message getWriteDataValue(uint8_t cmd, std::span<const uint8_t> data, bool send_wrong_data = false)
    {
        return send_wrong_data ? WRONG_WRITE_LED_DATA : Message(data.begin() + MoondropGM01Pro::OFFSET_DATA_START, data.begin() + MoondropGM01Pro::OFFSET_DATA_START + MoondropGM01Pro::expectedWriteDataSize(cmd));
    }
};

class TestableMdrpGM01Pro final : public MoondropGM01Pro {
public:
    explicit TestableMdrpGM01Pro(MdrpGM01ProMockHID& hid)
        : hid_(hid)
    {
    }

protected:
    HIDInterface& getHIDInterface() const override { return hid_; }

private:
    MdrpGM01ProMockHID& hid_;
};

void testMdrpGM01ProRegistered()
{
    auto* device = DeviceRegistry::instance().getDevice(0x35D8, 0x0133);
    MDRP_GM01_PRO_ASSERT(device != nullptr, "Moondrop GM01 Pro should be registered");
    MDRP_GM01_PRO_ASSERT(device->getDeviceName() == "Moondrop GM01 Pro", "device name");

    constexpr int expected = B(CAP_BATTERY_STATUS) | B(CAP_LIGHTS) | B(CAP_VOICE_PROMPTS);
    MDRP_GM01_PRO_ASSERT(device->getCapabilities() == expected, "capabilities");

    auto detail = device->getCapabilityDetail(CAP_BATTERY_STATUS);
    MDRP_GM01_PRO_ASSERT(detail.usagepage == 0x000C && detail.usageid == 0x0001 && detail.interface_id == 3,
        "should select the consumer collection");

    MDRP_GM01_PRO_ASSERT(DeviceRegistry::instance().getDevice(0x35D8, 0x0123) == nullptr, "wrong product id");
    MDRP_GM01_PRO_ASSERT(DeviceRegistry::instance().getDevice(0x35D7, 0x0133) == nullptr, "wrong vendor id");
}

void testMdrpGM01ProBattery()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    auto battery = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);

    MDRP_GM01_PRO_ASSERT(battery.hasValue(), "(battery) read success");
    MDRP_GM01_PRO_ASSERT(battery->level_percent == 50, "(battery) 0x32 is 50%");
    MDRP_GM01_PRO_ASSERT(battery->status == BATTERY_AVAILABLE, "(battery) status available");
    MDRP_GM01_PRO_ASSERT(battery->raw_data.has_value(), "(battery) raw packet is exposed");

    MDRP_GM01_PRO_ASSERT(hid.writes.size() == 2, "(battery) two requests (CMD_LINK <MSG_READ> and CMD_BATTERY <MSG_READ>)");

    const Message& link_request = hid.writes[0];
    MDRP_GM01_PRO_ASSERT(link_request.size() == MoondropGM01Pro::MSG_SIZE, "(battery) 64-byte link request");
    MDRP_GM01_PRO_ASSERT(link_request[0] == 0x4B && link_request[1] == 0x80 && link_request[2] == 0x31 && link_request[3] == 0x00,
        "(battery) request 0 is 4B 80 31 00 (LINK CHECK)...");
    const Message& battery_request = hid.writes[1];
    MDRP_GM01_PRO_ASSERT(battery_request.size() == MoondropGM01Pro::MSG_SIZE, "(battery) 64-byte battery status request");
    MDRP_GM01_PRO_ASSERT(battery_request[0] == 0x4B && battery_request[1] == 0x80 && battery_request[2] == 0x27 && battery_request[3] == 0x00,
        "(battery) request 1 is 4B 80 27 00 (BATTERY STATUS CHECK)...");
}

void testMdrpGM01ProLightsOff()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    auto led = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(led.hasValue(), "(lights) write successful");
    MDRP_GM01_PRO_ASSERT(led->enabled == false, "(lights) enabled is false");
    MDRP_GM01_PRO_ASSERT(led->mode == "off", "(lights) mode is off");

    MDRP_GM01_PRO_ASSERT(hid.writes.size() == 4, "(lights) four requests (CMD_LINK <MSG_READ>, CMD_LED <MSG_WRITE>, CMD_LINK <MSG_READ>, and CMD_LED <MSG_READ> )");

    const Message& link_request_1 = hid.writes[0];
    MDRP_GM01_PRO_ASSERT(link_request_1[0] == 0x4B && link_request_1[1] == 0x80 && link_request_1[2] == 0x31 && link_request_1[3] == 0x00,
        "(lights) request 0 is 4B 80 31 00 (LINK CHECK)...");
    const Message& led_write = hid.writes[1];
    MDRP_GM01_PRO_ASSERT(led_write[0] == 0x4B && led_write[1] == 0x01 && led_write[2] == 0x28 && led_write[3] == 0x01 && led_write[4] == 0x00,
        "(lights) request 1 is 4B 01 28 01 00 (LED WRITE)...");
    const Message& link_request_2 = hid.writes[2];
    MDRP_GM01_PRO_ASSERT(link_request_2[0] == 0x4B && link_request_2[1] == 0x80 && link_request_2[2] == 0x31 && link_request_2[3] == 0x00,
        "(lights) request 2 is 4B 80 31 00 (LINK CHECK)...");
    const Message& led_read = hid.writes[3];
    MDRP_GM01_PRO_ASSERT(led_read[0] == 0x4B && led_read[1] == 0x80 && led_read[2] == 0x28 && led_read[3] == 0x00,
        "(lights) request 3 is 4B 80 28 00 (LED READ)...");
}

void testMdrpGM01ProPromptOff()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    auto prompt = device.setVoicePrompts(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(prompt.hasValue(), "(prompt) write successful");
    MDRP_GM01_PRO_ASSERT(prompt->enabled == false, "(prompt) enabled is false");

    MDRP_GM01_PRO_ASSERT(hid.writes.size() == 6,
        "(prompt) six requests ( CMD_LINK <MSG_READ>, CMD_PROMPT <MSG_READ>, CMD_LINK <MSG_READ>, CMD_PROMPT <MSG_WRITE>, CMD_LINK <MSG_READ>, and CMD_PROMPT <MSG_READ> )");

    const Message& link_request_1 = hid.writes[0];
    MDRP_GM01_PRO_ASSERT(link_request_1[0] == 0x4B && link_request_1[1] == 0x80 && link_request_1[2] == 0x31 && link_request_1[3] == 0x00,
        "(prompt) request 0 is 4B 80 31 00 (LINK CHECK)...");
    const Message& prompt_read_1 = hid.writes[1];
    MDRP_GM01_PRO_ASSERT(prompt_read_1[0] == 0x4B && prompt_read_1[1] == 0x80 && prompt_read_1[2] == 0x2b && prompt_read_1[3] == 0x00,
        "(prompt) request 1 is 4B 80 2b 00 (PROMPT READ)...");
    const Message& link_request_2 = hid.writes[2];
    MDRP_GM01_PRO_ASSERT(link_request_2[0] == 0x4B && link_request_2[1] == 0x80 && link_request_2[2] == 0x31 && link_request_2[3] == 0x00,
        "(prompt) request 2 is 4B 80 31 00 (LINK CHECK)...");
    const Message& prompt_write = hid.writes[3];
    MDRP_GM01_PRO_ASSERT(prompt_write[0] == 0x4B && prompt_write[1] == 0x01 && prompt_write[2] == 0x2b && prompt_write[3] == 0x03 && prompt_write[4] == 0x00 && prompt_write[5] == 0x64 && prompt_write[6] == 0x00,
        "(prompt) request 3 is 4B 01 2b 03 00 64 00 (PROMPT WRITE)...");
    const Message& link_request_3 = hid.writes[4];
    MDRP_GM01_PRO_ASSERT(link_request_3[0] == 0x4B && link_request_3[1] == 0x80 && link_request_3[2] == 0x31 && link_request_3[3] == 0x00,
        "(prompt) request 4 is 4B 80 31 00 (LINK CHECK)...");
    const Message& prompt_read_2 = hid.writes[5];
    MDRP_GM01_PRO_ASSERT(prompt_read_2[0] == 0x4B && prompt_read_2[1] == 0x80 && prompt_read_2[2] == 0x2b && prompt_read_2[3] == 0x00,
        "(prompt) request 5 is 4B 80 2b 00 (PROMPT READ)...");
}

void testMdrpGM01ProHeadsetOff()
{
    MdrpGM01ProMockHID hid;
    hid.link_reply[4] = 0x00;
    TestableMdrpGM01Pro device(hid);

    auto battery = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(!battery, "headset is not connected is an error, not 0%");
    MDRP_GM01_PRO_ASSERT(battery.error().code == DeviceError::Code::DeviceOffline,
        "reported as offline, not as timeout");
}

void testMdrpGM01ProNoAnswer()
{
    MdrpGM01ProMockHID hid;
    hid.answer = false;
    TestableMdrpGM01Pro device(hid);

    // No answer test for a getter
    auto battery_response = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(battery_response.hasError(), "(battery no answer) silence is an error");
    MDRP_GM01_PRO_ASSERT(battery_response.error().code == DeviceError::Code::Timeout, "(battery no answer) is a timeout error");

    // No answer test for a setter
    auto led_response = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(led_response.hasError(), "(led no answer) silence is an error");
    MDRP_GM01_PRO_ASSERT(led_response.error().code == DeviceError::Code::Timeout, "(led no answer) is a timeout error");

    // No answer test for link check
    hid.answer         = true;
    hid.answer_link    = false;
    auto link_response = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(link_response.hasError(), "(link no answer) silence is an error");
    MDRP_GM01_PRO_ASSERT(link_response.error().code == DeviceError::Code::Timeout, "(link no answer) is a timeout error");
}

void testMdrpGM01ProUnrelatedResponse()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    // Unrelated response test for a getter
    hid.answer_with_unrelated = true;
    auto get_response_raw     = *device.getBattery(MDRP_GM01_PRO_TEST_HANDLE).value().raw_data;
    uint8_t get_response_cmd  = get_response_raw[2];
    MDRP_GM01_PRO_ASSERT(get_response_cmd == 0x27, "(getter unrelated response) unrelated response ignored");

    // Unrelated response test for a setter
    auto set_response = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    // Setter verification step should ignore unrelated response
    MDRP_GM01_PRO_ASSERT(set_response.hasValue(), "(setter unrelated response) unrelated response ignored");
}

void testMdrpGM01ProWrongDataSize()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    // Wrong data size test for a getter
    hid.wrong_data_size          = true;
    auto wrong_data_size_battery = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(wrong_data_size_battery.hasError(), "(battery wrong size) is an error");
    MDRP_GM01_PRO_ASSERT(wrong_data_size_battery.error().code == DeviceError::Code::ProtocolError,
        "(battery wrong size) error is a ProtocolError");

    // Wrong data size test for a setter
    auto wrong_data_size_led = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(wrong_data_size_led.hasError(), "(led wrong size) is an error");
    MDRP_GM01_PRO_ASSERT(wrong_data_size_led.error().code == DeviceError::Code::ProtocolError,
        "(led wrong size) error is a ProtocolError");

    // Wrong data size test for link check
    hid.wrong_data_size       = false;
    hid.wrong_link_data_size  = true;
    auto wrong_data_size_link = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(wrong_data_size_link.hasError(), "(link wrong size) is an error");
    MDRP_GM01_PRO_ASSERT(wrong_data_size_link.error().code == DeviceError::Code::ProtocolError,
        "(link wrong size) error is a ProtocolError");
}

void testMdrpGM01ProShortRead()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    // Short read test for a getter
    hid.short_reply          = true;
    auto short_reply_battery = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(short_reply_battery.hasError(), "(battery short reply) is an error");
    MDRP_GM01_PRO_ASSERT(short_reply_battery.error().code == DeviceError::Code::Timeout,
        "(battery short reply) error is a Timeout");

    // Short read test for a setter
    auto short_reply_led = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(short_reply_led.hasError(), "(led short reply) is an error");
    MDRP_GM01_PRO_ASSERT(short_reply_led.error().code == DeviceError::Code::Timeout,
        "(led short reply) error is a Timeout");

    // Short read test for link check
    hid.short_reply       = false;
    hid.short_link_reply  = true;
    auto short_reply_link = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(short_reply_link.hasError(), "(link short reply) is an error");
    MDRP_GM01_PRO_ASSERT(short_reply_link.error().code == DeviceError::Code::Timeout,
        "(link short reply) error is a Timeout");
}

void testMdrpGM01ProFailWrite()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    hid.fail_write      = true;
    auto fail_write_led = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(fail_write_led.hasError(), "(led fail write) is an error");
    MDRP_GM01_PRO_ASSERT(fail_write_led.error().code == DeviceError::Code::ProtocolError,
        "(led fail write) is a ProtocolError");
}

// Test when device writes data != write request data
void testMdrpGM01ProWrongWrite()
{
    MdrpGM01ProMockHID hid;
    TestableMdrpGM01Pro device(hid);

    hid.wrong_write      = true;
    auto wrong_write_led = device.setLights(MDRP_GM01_PRO_TEST_HANDLE, false);
    MDRP_GM01_PRO_ASSERT(wrong_write_led.hasError(), "(led wrong write) is an error");
    MDRP_GM01_PRO_ASSERT(wrong_write_led.error().code == DeviceError::Code::ProtocolError,
        "(led wrong write) is a ProtocolError");
}

void testMdrpGM01ProBatteryLevelAbove100()
{
    MdrpGM01ProMockHID hid;
    hid.battery_reply[9] = 0x65; // 101%
    TestableMdrpGM01Pro device(hid);

    auto battery = device.getBattery(MDRP_GM01_PRO_TEST_HANDLE);
    MDRP_GM01_PRO_ASSERT(battery.hasError(), "(battery above 100%) is an error");
    MDRP_GM01_PRO_ASSERT(battery.error().code == DeviceError::Code::ProtocolError,
        "(battery above 100%) error is a ProtocolError");
}

void runAllMdrpGM01ProTests()
{
    std::cout << "\n=== Moondrop GM01 Pro Tests ===" << std::endl;
    testMdrpGM01ProRegistered();
    testMdrpGM01ProBattery();
    testMdrpGM01ProLightsOff();
    testMdrpGM01ProHeadsetOff();
    testMdrpGM01ProPromptOff();
    testMdrpGM01ProNoAnswer();
    testMdrpGM01ProUnrelatedResponse();
    testMdrpGM01ProWrongDataSize();
    testMdrpGM01ProShortRead();
    testMdrpGM01ProFailWrite();
    testMdrpGM01ProWrongWrite();
    testMdrpGM01ProBatteryLevelAbove100();
}

} // namespace headsetcontrol::testing
