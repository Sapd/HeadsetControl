# Using HeadsetControl as a Library

There are two ways to integrate HeadsetControl into your application:

1. **CLI Output Parsing** (Simple) - Run `headsetcontrol` as a subprocess and parse JSON/YAML output
2. **Library Linking** (Advanced) - Link against `libheadsetcontrol` for direct C/C++ integration

## CLI Output API

The simplest way to use HeadsetControl is via its structured output formats. This works from any language that can spawn processes.

### Output Formats

```bash
# JSON (recommended for parsing)
headsetcontrol -o json

# YAML
headsetcontrol -o yaml

# Environment variables (for shell scripts)
headsetcontrol -o env
```

### JSON Output Structure

```json
{
  "name": "HeadsetControl",
  "version": "3.0.0",
  "api_version": "1.13",
  "device_count": 1,
  "devices": [
    {
      "status": "success",
      "device": "Corsair VOID Pro",
      "id_vendor": "0x1b1c",
      "id_product": "0x1b27",
      "capabilities": ["CAP_SIDETONE", "CAP_BATTERY_STATUS", "CAP_LIGHTS"],
      "capabilities_str": ["sidetone", "battery", "lights"],
      "readable_capabilities": [],
      "readable_capabilities_str": [],
      "battery": {
        "status": "BATTERY_AVAILABLE",
        "level": 85
      }
    }
  ]
}
```

### Status Values

| Status    | Description                    |
| --------- | ------------------------------ |
| `success` | All queries completed normally |
| `partial` | Some queries failed            |
| `failure` | Device communication failed    |

### Battery Status Values

| Status                | Description                          |
| --------------------- | ------------------------------------ |
| `BATTERY_AVAILABLE`   | Battery level available              |
| `BATTERY_CHARGING`    | Currently charging (level may be -1) |
| `BATTERY_UNAVAILABLE` | Device unavailable/off               |

### Performing Actions

Query and set values in one call:

```bash
# Set sidetone and get battery
headsetcontrol -s 64 -b -o json

# Read the current sidetone setting (when supported)
headsetcontrol -s -o json

# Set the headset hardware volume (0-128, when supported)
headsetcontrol --volume 64
```

Action results include status:

```json
{
  "devices": [
    {
      "sidetone": {
        "status": "success",
        "level": 64
      },
      "battery": {
        "status": "BATTERY_AVAILABLE",
        "level": 85
      }
    }
  ]
}
```

### API Versioning

The `api_version` field uses semantic versioning:

- First number increments on **breaking changes**
- Second number increments on **additions**

Check this to ensure compatibility with your parser.

### Shell Script Example

```bash
#!/bin/bash
# Get battery level using jq

BATTERY=$(headsetcontrol -o json | jq -r '.devices[0].battery.level // "N/A"')
echo "Battery: $BATTERY%"
```

### Python Example (subprocess)

```python
import json
import subprocess

result = subprocess.run(['headsetcontrol', '-o', 'json'], capture_output=True, text=True)
data = json.loads(result.stdout)

for device in data.get('devices', []):
    print(f"{device['device']}: {device.get('battery', {}).get('level', 'N/A')}%")
```

---

## C++ Library API

For tighter integration, link against the HeadsetControl library directly. The library provides a high-level API that completely abstracts away HID details - you just work with `Headset` objects.

## Quick Start

```cpp
#include <headsetcontrol.hpp>
#include <iostream>

int main() {
    // Discover connected headsets (library auto-initializes)
    auto headsets = headsetcontrol::discover();

    if (headsets.empty()) {
        std::cout << "No supported headsets found\n";
        return 1;
    }

    for (auto& headset : headsets) {
        std::cout << "Found: " << headset.name() << "\n";

        // Check battery if supported
        if (headset.supports(CAP_BATTERY_STATUS)) {
            auto battery = headset.getBattery();
            if (battery) {
                std::cout << "  Battery: " << battery->level_percent << "%\n";
            }
        }

        // Set sidetone if supported
        if (headset.supports(CAP_SIDETONE)) {
            auto result = headset.setSidetone(64);
            if (result) {
                std::cout << "  Sidetone set to 64\n";
            }
        }
    }

    return 0;
}
```

## Building the Library

### Static Library (default)

```bash
mkdir build && cd build
cmake ..
make headsetcontrol_lib
```

This produces `libheadsetcontrol.a` (or `.lib` on Windows).

### Shared Library (for FFI bindings)

```bash
mkdir build && cd build
cmake -DBUILD_SHARED_LIBRARY=ON ..
make
```

This produces both `libheadsetcontrol.a` (static) and `libheadsetcontrol.dylib/.so/.dll` (shared).
The shared library is versioned with SOVERSION for proper linking.

## Installation

```bash
sudo make install

# Installs:
# - libheadsetcontrol.a to /usr/local/lib/
# - headsetcontrol.hpp, device.hpp, result_types.hpp to /usr/local/include/headsetcontrol/
```

## Linking with CMake

### Option 1: As a subdirectory (recommended)

```cmake
cmake_minimum_required(VERSION 3.12)
project(my_headset_app)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Add HeadsetControl as subdirectory
add_subdirectory(HeadsetControl)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE headsetcontrol_lib)
```

### Option 2: After installation

```cmake
cmake_minimum_required(VERSION 3.12)
project(my_headset_app)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_library(HEADSETCONTROL_LIB headsetcontrol)
find_package(hidapi REQUIRED)

add_executable(my_app main.cpp)
target_include_directories(my_app PRIVATE /usr/local/include/headsetcontrol)
target_link_libraries(my_app ${HEADSETCONTROL_LIB} ${HIDAPI_LIBRARIES} m)
```

## API Reference

### Discovery

```cpp
// Discover connected headsets (one per model)
std::vector<headsetcontrol::Headset> headsets = headsetcontrol::discover();

// Discover all (including duplicates of same model)
std::vector<headsetcontrol::Headset> all = headsetcontrol::discoverAll();

// Get library version
std::string_view ver = headsetcontrol::version();

// List all supported device names (even if not connected)
std::vector<std::string_view> supported = headsetcontrol::supportedDevices();
```

### Headset Information

```cpp
headsetcontrol::Headset& headset = headsets[0];

// Device info
std::string_view name = headset.name();           // "Logitech G535"
uint16_t vendor = headset.vendorId();             // 0x046d
uint16_t product = headset.productId();           // 0x0ac4
std::string_view vendorName = headset.vendorName();   // "Logitech"
std::string_view productName = headset.productName(); // "G PRO X 2 LIGHTSPEED"

// Capabilities
bool hasBattery = headset.supports(CAP_BATTERY_STATUS);
int capsMask = headset.capabilitiesMask();        // Bitmask
std::vector<std::string_view> capNames = headset.capabilityNames();

// Settings that can also be read back (same bits as capabilitiesMask())
bool canReadVolume = headset.canRead(CAP_HEADSET_VOLUME);
int readableMask = headset.readableCapabilitiesMask();
```

`vendorName()` and `productName()` come from HID enumeration metadata. If the OS or device does not provide these strings, they return an empty string.

Some devices know more than their USB strings: a Jabra Link dongle, for example, reports the headset paired to it. The first call that opens the device (such as `getBattery()`) lets it refine `productName()`, so read the name after that call to show the refined one. A name read earlier keeps the USB string and stays valid. The same applies to `hsc_get_product_name()` in the C API.

### Battery & Status

```cpp
// Get battery status
if (headset.supports(CAP_BATTERY_STATUS)) {
    auto result = headset.getBattery();
    if (result) {
        std::cout << "Level: " << result->level_percent << "%\n";

        if (result->status == BATTERY_CHARGING) {
            std::cout << "Charging\n";
        }

        // Optional extended info (device-dependent)
        if (result->voltage_mv) {
            std::cout << "Voltage: " << *result->voltage_mv << " mV\n";
        }
    } else {
        std::cerr << "Error: " << result.error().message << "\n";
    }
}

// Get chat-mix level
if (headset.supports(CAP_CHATMIX_STATUS)) {
    auto result = headset.getChatmix();
    if (result) {
        std::cout << "Chat-mix: " << result->level << "\n";
    }
}

// Get current sidetone level
if (headset.supports(CAP_SIDETONE_STATUS)) {
    auto result = headset.getSidetone();
    if (result) {
        std::cout << "Sidetone: " << (int)result->current_level
                  << " (device level " << (int)result->device_level << ")\n";
    }
}
```

### Audio Controls

Use `getSidetoneMode()` to choose a control after checking `CAP_SIDETONE`.
The query uses driver metadata, requires no HID connection, and works even
when current sidetone cannot be read. Use an on/off switch for
`SidetoneMode::OnOff` (write 0 or 128) and a level control for
`SidetoneMode::Levels`. Keep your existing level control when the driver
returns `SidetoneMode::Unknown`.

```cpp
// Sidetone (0-128, 0 = off)
if (headset.supports(CAP_SIDETONE)) {
    auto result = headset.setSidetone(64);
    if (result) {
        std::cout << "Sidetone range: " << (int)result->min_level
                  << "-" << (int)result->max_level << "\n";
    }
}

// Volume limiter
if (headset.supports(CAP_VOLUME_LIMITER)) {
    headset.setVolumeLimiter(true);  // Enable
}

// Headset (output) volume, 0-128: the headset hardware volume (the value the
// on-device wheel changes), not the OS mixer.
if (headset.supports(CAP_HEADSET_VOLUME)) {
    auto result = headset.setHeadsetVolume(64);
    if (result) {
        std::cout << "Volume set (device level " << (int)result->device_volume
                  << "/" << (int)result->device_max << ")\n";
    }
}

// Read it back, on devices that support that
if (headset.canRead(CAP_HEADSET_VOLUME)) {
    auto result = headset.getHeadsetVolume();
    if (result) {
        std::cout << "Volume: " << (int)result->volume << "\n";
    }
}
```

### Equalizer

```cpp
// Set preset
if (headset.supports(CAP_EQUALIZER_PRESET)) {
    headset.setEqualizerPreset(2);  // Preset #2

    // The active preset, on devices that can read it back
    if (headset.canRead(CAP_EQUALIZER_PRESET)) {
        if (auto active = headset.getEqualizerPreset()) {
            if (active->preset == EQUALIZER_PRESET_CUSTOM) {
                std::cout << "Active preset: custom\n";
            } else {
                std::cout << "Active preset: " << (int)active->preset << "\n";
            }
        }
    }

    int presetCount = headset.getEqualizerPresetsCount();

    if (auto presets = headset.getEqualizerPresets()) {
        for (const auto& preset : presets->presets) {
            std::cout << preset.name << ": " << preset.values.size() << " bands\n";
        }
    }
}

// Custom EQ curve
if (headset.supports(CAP_EQUALIZER)) {
    EqualizerSettings eq({ 0.0f, 2.0f, 4.0f, 2.0f, 0.0f, -2.0f });
    headset.setEqualizer(eq);

    // Get EQ info
    if (auto info = headset.getEqualizerInfo()) {
        std::cout << "Bands: " << info->bands_count << "\n";
        std::cout << "Range: " << info->bands_min << " to " << info->bands_max << "\n";
    }
}

// Parametric EQ
if (headset.supports(CAP_PARAMETRIC_EQUALIZER)) {
    ParametricEqualizerSettings peq;
    peq.bands.push_back({
        .frequency = 1000.0f,
        .gain = 3.0f,
        .q_factor = 1.0f,
        .type = EqualizerFilterType::Peaking
    });
    headset.setParametricEqualizer(peq);
}
```

### Microphone

```cpp
// Mic volume (0-128)
if (headset.supports(CAP_MICROPHONE_VOLUME)) {
    headset.setMicVolume(100);
}

// Mute LED brightness (0-3)
if (headset.supports(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS)) {
    headset.setMicMuteLedBrightness(2);
}

// Noise filter (0 = off, 1 = low, 2 = high)
if (headset.supports(CAP_NOISE_FILTER)) {
    headset.setNoiseFilter(1);

    // The current level, on devices that can read it back
    if (headset.canRead(CAP_NOISE_FILTER)) {
        if (auto filter = headset.getNoiseFilter()) {
            std::cout << "Noise filter: " << (int)filter->level << "\n";
        }
    }
}

// Rotate-to-mute
if (headset.supports(CAP_ROTATE_TO_MUTE)) {
    headset.setRotateToMute(true);
}
```

### Lights & Audio Cues

```cpp
// Lights on/off
if (headset.supports(CAP_LIGHTS)) {
    headset.setLights(true);
}

// Light color - applies to every zone and turns the lights on
if (headset.supports(CAP_LIGHT_COLOR)) {
    headset.setLightColor({ .r = 0xff, .g = 0x80, .b = 0x00 });
}

// Voice prompts on/off
if (headset.supports(CAP_VOICE_PROMPTS)) {
    headset.setVoicePrompts(false);
}

// Play notification sound
if (headset.supports(CAP_NOTIFICATION_SOUND)) {
    headset.playNotificationSound(1);  // Sound ID 1
}
```

### Power & Bluetooth

```cpp
// Auto power-off (0 = disabled, 1-90 minutes)
if (headset.supports(CAP_INACTIVE_TIME)) {
    headset.setInactiveTime(30);  // 30 minutes
}

// Bluetooth settings
if (headset.supports(CAP_BT_WHEN_POWERED_ON)) {
    headset.setBluetoothWhenPoweredOn(true);
}

if (headset.supports(CAP_BT_CALL_VOLUME)) {
    headset.setBluetoothCallVolume(2);
}
```

### Noise Cancelling & Microphone Status

```cpp
// ANC mode (0 = off, 1 = noise cancelling, 2 = ambient sound)
if (headset.supports(CAP_ANC)) {
    headset.setAnc(1);
}

// ANC mode at power-on (0-2 as above, 3 = mode at power off)
if (headset.supports(CAP_ANC_STARTUP_MODE)) {
    headset.setAncStartupMode(3);
}

// Modes the headset's ANC button cycles through (at least one)
if (headset.supports(CAP_ANC_BUTTON_MODES)) {
    headset.setAncButtonModes({ .off = true, .anc = true, .ambient = false });
}

if (auto r = headset.getMicAttachmentStatus()) {
    std::cout << "Boom mic: " << (r->attached ? "attached" : "detached") << "\n";
}

if (auto r = headset.getMicMuteStatus()) {
    std::cout << "Mic: " << (r->muted ? "muted" : "unmuted") << "\n";
}
```

## Error Handling

All feature methods return `Result<T>` for proper error handling:

```cpp
auto result = headset.getBattery();

if (result.hasValue()) {
    // Success - access the value
    const auto& battery = result.value();
    // Or use: *result, result->level_percent
} else {
    // Error - handle it
    const auto& error = result.error();

    switch (error.code) {
    case DeviceError::Code::Timeout:
        std::cerr << "Device didn't respond\n";
        break;
    case DeviceError::Code::DeviceOffline:
        std::cerr << "Headset is offline\n";
        break;
    case DeviceError::Code::NotSupported:
        std::cerr << "Feature not supported\n";
        break;
    default:
        std::cerr << "Error: " << error.message << "\n";
    }
}

// Or use the boolean conversion
if (result) {
    std::cout << "Battery: " << result->level_percent << "%\n";
}
```

## Complete Example

```cpp
#include <headsetcontrol.hpp>
#include <iostream>
#include <iomanip>

void printHeadsetInfo(headsetcontrol::Headset& headset) {
    std::cout << "=== " << headset.name() << " ===\n";
    std::cout << "Vendor:  0x" << std::hex << headset.vendorId() << "\n";
    std::cout << "Product: 0x" << std::hex << headset.productId() << std::dec << "\n";

    if (!headset.vendorName().empty()) {
        std::cout << "Vendor name:  " << headset.vendorName() << "\n";
    }
    if (!headset.productName().empty()) {
        std::cout << "Product name: " << headset.productName() << "\n";
    }

    std::cout << "Capabilities: ";
    for (auto cap : headset.capabilityNames()) {
        std::cout << cap << " ";
    }
    std::cout << "\n\n";

    // Battery
    if (headset.supports(CAP_BATTERY_STATUS)) {
        auto battery = headset.getBattery();
        if (battery) {
            std::cout << "Battery: " << battery->level_percent << "%";
            if (battery->status == BATTERY_CHARGING) {
                std::cout << " (charging)";
            }
            std::cout << "\n";
        }
    }

    // Chat-mix
    if (headset.supports(CAP_CHATMIX_STATUS)) {
        auto chatmix = headset.getChatmix();
        if (chatmix) {
            std::cout << "Chat-mix: " << chatmix->level << "\n";
        }
    }
}

int main() {
    std::cout << "HeadsetControl Library v" << headsetcontrol::version() << "\n\n";

    auto headsets = headsetcontrol::discover();

    if (headsets.empty()) {
        std::cout << "No supported headsets found.\n\n";
        std::cout << "Supported devices:\n";
        for (auto name : headsetcontrol::supportedDevices()) {
            std::cout << "  - " << name << "\n";
        }
        return 1;
    }

    for (auto& headset : headsets) {
        printHeadsetInfo(headset);
    }

    return 0;
}
```

## Test Device Mode

For development and testing without physical hardware, enable the test device:

```cpp
// C++ API
headsetcontrol::enableTestDevice(true);
auto headsets = headsetcontrol::discover();  // Includes test device (0xF00B:0xA00C)

// Check if test device is enabled
bool enabled = headsetcontrol::isTestDeviceEnabled();
```

```c
// C API
hsc_enable_test_device(true);
hsc_headset_t* headsets;
int count = hsc_discover(&headsets);  // Includes test device
```

The test device implements all capabilities and returns predictable values, making it useful for:

- Testing library integration
- Developing GUI applications
- CI/CD pipelines
- Unit tests

## Thread Safety

- `discover()` and `discoverAll()` are thread-safe
- Individual `Headset` objects are NOT thread-safe
- Use external synchronization if accessing the same headset from multiple threads
- Each thread should have its own `Headset` object if possible
- Whether to keep a `Headset` (or `hsc_headset_t`) open between polls depends on the device. A device that only reports changes and answers no requests must be kept open: the Sony PULSE 3D reports its battery only when it changes, to the connection that is open at the time. Most devices are asked and answer; some of their drivers take the first report after a request as the reply, and on a long-lived connection may read a report the device sent in the meantime instead, so for those, discovering for every poll and freeing the headsets afterwards is safer. The Razer BlackShark V2 Pro for PlayStation works either way: kept open it also sees the notifications its headset pushes, reopened it re-reads more often
- Some devices serialize a request across processes, because another program talking to the same device at the same time would take their replies. A call can then wait for the other process: the Razer BlackShark V2 Pro for PlayStation waits up to 5 seconds, then returns its recent reading or a timeout, and does not wait again for the next 10 seconds. A read in which the headset stops answering can hold the device for longer (up to about 40 seconds), and calls from other processes meanwhile end that way.

## Platform Notes

### Linux

- Requires udev rules for non-root access
- Generate with: `headsetcontrol -u > /etc/udev/rules.d/70-headset.rules`
- Reload: `sudo udevadm control --reload-rules && sudo udevadm trigger`

### macOS

- No special permissions needed

### Windows

- Uses SetupAPI for device access
- May require running as Administrator for some devices
- Links `advapi32` (CMake adds it; MSVC links it by default). When compiling the sources by hand with MinGW and linking from another toolchain, such as Rust's windows-gnu target, add it yourself

## Dependencies

When linking manually, you need:

- **HIDAPI**: `libhidapi` (automatically linked when using CMake subdirectory)
- **Math library**: `-lm` on Linux/macOS

---

# C API

HeadsetControl also provides a pure C API for use from C programs or for FFI bindings from other languages (Python, Rust, etc.).

## C Quick Start

```c
#include <headsetcontrol_c.h>
#include <stdio.h>

int main() {
    // Discover headsets
    hsc_headset_t* headsets = NULL;
    int count = hsc_discover(&headsets);

    if (count <= 0) {
        printf("No headsets found\n");
        return 1;
    }

    for (int i = 0; i < count; i++) {
        printf("Found: %s\n", hsc_get_name(headsets[i]));

        // Check battery
        if (hsc_supports(headsets[i], HSC_CAP_BATTERY_STATUS)) {
            hsc_battery_t battery;
            if (hsc_get_battery(headsets[i], &battery) == HSC_RESULT_OK) {
                printf("  Battery: %d%%\n", battery.level_percent);
            }
        }

        // Set sidetone
        if (hsc_supports(headsets[i], HSC_CAP_SIDETONE)) {
            if (hsc_set_sidetone(headsets[i], 64, NULL) == HSC_RESULT_OK) {
                printf("  Sidetone set to 64\n");
            }
        }
    }

    // Cleanup
    hsc_free_headsets(headsets, count);
    return 0;
}
```

## C API Reference

### Discovery

```c
// Discover connected headsets
hsc_headset_t* headsets = NULL;
int count = hsc_discover(&headsets);  // Returns count or negative error

// Free when done
hsc_free_headsets(headsets, count);

// Get library version
const char* version = hsc_version();

// List supported devices
int num_devices = hsc_supported_device_count();
for (int i = 0; i < num_devices; i++) {
    printf("%s\n", hsc_supported_device_name(i));
}
```

### Headset Information

```c
const char* name = hsc_get_name(headset);
uint16_t vendor = hsc_get_vendor_id(headset);
const char* vendor_name = hsc_get_vendor_name(headset);   // NULL if unavailable
uint16_t product = hsc_get_product_id(headset);
const char* product_name = hsc_get_product_name(headset); // NULL if unavailable

// Check capability
if (hsc_supports(headset, HSC_CAP_BATTERY_STATUS)) {
    // ...
}

// Get all capabilities as bitmask
int caps = hsc_get_capabilities(headset);

// Capabilities that can also be read back (same bits)
int readable = hsc_get_readable_capabilities(headset);
```

### Battery

```c
hsc_battery_t battery;
hsc_result_t result = hsc_get_battery(headset, &battery);

if (result == HSC_RESULT_OK) {
    printf("Level: %d%%\n", battery.level_percent);

    if (battery.status == HSC_BATTERY_CHARGING) {
        printf("Charging\n");
    }

    if (battery.voltage_mv >= 0) {
        printf("Voltage: %d mV\n", battery.voltage_mv);
    }
}
```

### Setting Features

With `HSC_CAP_SIDETONE`, call `hsc_get_sidetone_mode()` to choose between
an on/off control (`HSC_SIDETONE_MODE_ON_OFF`, write 0 or 128) and a level
control (`HSC_SIDETONE_MODE_LEVELS`). Keep your existing level control
for `HSC_SIDETONE_MODE_UNKNOWN`. This query does not open a HID connection.

Current sidetone can be queried separately on devices that advertise
`HSC_CAP_SIDETONE_STATUS`:

```c
hsc_sidetone_status_t sidetone_status;
if (hsc_get_sidetone(headset, &sidetone_status) == HSC_RESULT_OK) {
    printf("Sidetone: %u (%s, device level %u)\n",
        sidetone_status.current_level,
        sidetone_status.level_name ? sidetone_status.level_name : "unnamed",
        sidetone_status.device_level);
}
```

```c
// Sidetone (0-128)
hsc_sidetone_t sidetone_result;
hsc_set_sidetone(headset, 64, &sidetone_result);  // result param is optional (NULL ok)

// Lights
hsc_set_lights(headset, true);   // on
hsc_set_lights(headset, false);  // off

// Light color (r, g, b) - applies to every zone and turns the lights on
hsc_set_light_color(headset, 0xff, 0x80, 0x00);

// Inactive time (minutes, 0 = disabled)
hsc_inactive_time_t time_result;
hsc_set_inactive_time(headset, 30, &time_result);

// Equalizer preset
hsc_set_equalizer_preset(headset, 2);

// The active preset, on devices that can read it back
uint8_t active_preset;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_EQUALIZER_PRESET)) {
    if (hsc_get_equalizer_preset(headset, &active_preset) == HSC_RESULT_OK) {
        if (active_preset == HSC_EQUALIZER_PRESET_CUSTOM) {
            printf("Active preset: custom\n");
        } else {
            printf("Active preset: %u\n", active_preset);
        }
    }
}

// Custom EQ
float bands[] = { 0.0f, 2.0f, 4.0f, 2.0f, 0.0f, -2.0f };
hsc_set_equalizer(headset, bands, 6);

// Custom EQ layout: band count, baseline, range and step
// (HSC_RESULT_NOT_SUPPORTED if the device doesn't describe it)
hsc_equalizer_info_t eq_info;
if (hsc_get_equalizer_info(headset, &eq_info) == HSC_RESULT_OK) {
    printf("%d bands, %d to %d in steps of %.1f\n",
        eq_info.bands_count, eq_info.bands_min, eq_info.bands_max, eq_info.bands_step);
}

// Parametric EQ: check the ranges, then set bands that fit them.
// Every band uses a filter type the device lists in filter_types.
hsc_parametric_equalizer_info_t peq_info;
if (hsc_get_parametric_equalizer_info(headset, &peq_info) == HSC_RESULT_OK
    && (peq_info.filter_types & (1 << HSC_EQ_FILTER_PEAKING))) {
    float q = 1.0f;
    if (q < peq_info.q_factor_min) q = peq_info.q_factor_min;
    if (q > peq_info.q_factor_max) q = peq_info.q_factor_max;

    hsc_parametric_band_t peq[] = {
        { .frequency = 100.0f, .gain = 3.0f, .q_factor = q, .type = HSC_EQ_FILTER_PEAKING },
        { .frequency = 1000.0f, .gain = -2.0f, .q_factor = q, .type = HSC_EQ_FILTER_PEAKING },
    };
    if (hsc_set_parametric_equalizer(headset, peq, 2) != HSC_RESULT_OK) {
        // The device rejected a band, e.g. a gain outside gain_min..gain_max
    }
}

// Mic volume
hsc_set_mic_volume(headset, 100);
uint8_t mic_volume;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_MICROPHONE_VOLUME)) {
    hsc_get_mic_volume(headset, &mic_volume);
}

// Volume limiter
bool volume_limiter;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_VOLUME_LIMITER)) {
    hsc_get_volume_limiter(headset, &volume_limiter);
}

// Inactive time (minutes; 0 = never)
uint8_t inactive_time;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_INACTIVE_TIME)) {
    hsc_get_inactive_time(headset, &inactive_time);
}

// Mic mute LED brightness (0-3)
uint8_t mute_led;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_MICROPHONE_MUTE_LED_BRIGHTNESS)) {
    hsc_get_mic_mute_led_brightness(headset, &mute_led);
}

// Mic noise filter (0 = off, 1 = low, 2 = high)
hsc_set_noise_filter(headset, 1);

// The current level, on devices that can read it back
uint8_t noise_filter;
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_NOISE_FILTER)) {
    hsc_get_noise_filter(headset, &noise_filter);
}

// Voice prompts
hsc_set_voice_prompts(headset, false);

// ANC (0 = off, 1 = noise cancelling, 2 = ambient sound)
hsc_set_anc(headset, 1);
hsc_set_anc_startup_mode(headset, 3); // 3 = mode at power off
hsc_anc_button_modes_t modes = { .off = true, .anc = true, .ambient = false };
hsc_set_anc_button_modes(headset, &modes);

// Microphone status
hsc_mic_attachment_status_t attachment;
hsc_get_mic_attachment_status(headset, &attachment);

hsc_mic_mute_status_t mute;
hsc_get_mic_mute_status(headset, &mute);

// Headset hardware volume (0-128); result param is optional (NULL ok)
hsc_headset_volume_t volume_result;
hsc_set_headset_volume(headset, 64, &volume_result);

// Read it back, on devices that support that
if (hsc_get_readable_capabilities(headset) & (1 << HSC_CAP_HEADSET_VOLUME)) {
    hsc_get_headset_volume(headset, &volume_result);
}
```

### Error Handling

```c
hsc_result_t result = hsc_get_battery(headset, &battery);

switch (result) {
case HSC_RESULT_OK:
    // Success
    break;
case HSC_RESULT_NOT_SUPPORTED:
    printf("Feature not supported\n");
    break;
case HSC_RESULT_TIMEOUT:
    printf("Device timeout\n");
    break;
case HSC_RESULT_DEVICE_OFFLINE:
    printf("Device offline\n");
    break;
case HSC_RESULT_HID_ERROR:
    printf("HID communication error\n");
    break;
default:
    printf("Error: %d\n", result);
}
```

Sidetone, microphone volume and headset volume take a normalised 0-128 level. The library
checks that range itself and returns `HSC_RESULT_INVALID_PARAM` (C) or an
`InvalidParameter` error (C++) for anything above it, rather than passing it on to be
scaled into the device's maximum. Narrower limits are the device's own, so a device with
four hardware steps can still reject a level the library accepted.

### Capabilities

```c
// Available capability constants
HSC_CAP_SIDETONE
HSC_CAP_BATTERY_STATUS
HSC_CAP_NOTIFICATION_SOUND
HSC_CAP_LIGHTS
HSC_CAP_INACTIVE_TIME
HSC_CAP_CHATMIX_STATUS
HSC_CAP_VOICE_PROMPTS
HSC_CAP_ROTATE_TO_MUTE
HSC_CAP_EQUALIZER_PRESET
HSC_CAP_EQUALIZER
HSC_CAP_PARAMETRIC_EQUALIZER
HSC_CAP_MICROPHONE_MUTE_LED_BRIGHTNESS
HSC_CAP_MICROPHONE_VOLUME
HSC_CAP_VOLUME_LIMITER
HSC_CAP_BT_WHEN_POWERED_ON
HSC_CAP_BT_CALL_VOLUME
HSC_CAP_NOISE_FILTER
HSC_CAP_SIDETONE_STATUS
HSC_CAP_ANC
HSC_CAP_ANC_STARTUP_MODE
HSC_CAP_ANC_BUTTON_MODES
HSC_CAP_MICROPHONE_ATTACHMENT_STATUS
HSC_CAP_MICROPHONE_MUTE_STATUS
HSC_CAP_HEADSET_VOLUME
HSC_CAP_LIGHT_COLOR
```

## Compiling C Programs

```bash
# After installing the library
gcc -o my_app my_app.c -lheadsetcontrol -lhidapi -lm -lstdc++

# With pkg-config (if configured)
gcc -o my_app my_app.c $(pkg-config --cflags --libs headsetcontrol)
```

## FFI Bindings

The C API is designed for easy FFI bindings. Key points:

- All handles are opaque `void*` pointers
- All strings returned are owned by the library (don't free them)
- Memory allocated by `hsc_discover()` must be freed with `hsc_free_headsets()`
- All functions are `extern "C"` with C linkage
- No exceptions - all errors are returned as `hsc_result_t` codes

### Python Example (ctypes)

```python
#!/usr/bin/env python3
"""
HeadsetControl Python bindings using ctypes.

Requires: libheadsetcontrol.so/.dylib/.dll in library path
"""

import ctypes
from ctypes import c_int, c_uint8, c_uint16, c_char_p, c_void_p, c_bool, c_float, POINTER, Structure
from enum import IntEnum
from typing import Optional, List
import platform

# Load the library
if platform.system() == "Darwin":
    _lib = ctypes.CDLL("libheadsetcontrol.dylib")
elif platform.system() == "Windows":
    _lib = ctypes.CDLL("headsetcontrol.dll")
else:
    _lib = ctypes.CDLL("libheadsetcontrol.so")


# Result codes
class Result(IntEnum):
    OK = 0
    ERROR = -1
    NOT_SUPPORTED = -2
    DEVICE_OFFLINE = -3
    TIMEOUT = -4
    HID_ERROR = -5
    INVALID_PARAM = -6


# Capabilities
class Capability(IntEnum):
    SIDETONE = 0
    BATTERY_STATUS = 1
    NOTIFICATION_SOUND = 2
    LIGHTS = 3
    INACTIVE_TIME = 4
    CHATMIX_STATUS = 5
    VOICE_PROMPTS = 6
    ROTATE_TO_MUTE = 7
    EQUALIZER_PRESET = 8
    EQUALIZER = 9
    PARAMETRIC_EQUALIZER = 10
    MICROPHONE_MUTE_LED_BRIGHTNESS = 11
    MICROPHONE_VOLUME = 12
    VOLUME_LIMITER = 13
    BT_WHEN_POWERED_ON = 14
    BT_CALL_VOLUME = 15
    NOISE_FILTER = 16
    SIDETONE_STATUS = 17
    ANC = 18
    ANC_STARTUP_MODE = 19
    ANC_BUTTON_MODES = 20
    MICROPHONE_ATTACHMENT_STATUS = 21
    MICROPHONE_MUTE_STATUS = 22
    HEADSET_VOLUME = 23
    LIGHT_COLOR = 24


# Battery status
class BatteryStatus(IntEnum):
    UNAVAILABLE = 0
    CHARGING = 1
    AVAILABLE = 2
    ERROR = 3
    TIMEOUT = 4


# Structures
class BatteryInfo(Structure):
    _fields_ = [
        ("level_percent", c_int),
        ("status", c_int),
        ("voltage_mv", c_int),
        ("time_to_full_min", c_int),
        ("time_to_empty_min", c_int),
    ]


class SidetoneInfo(Structure):
    _fields_ = [
        ("current_level", c_uint8),
        ("min_level", c_uint8),
        ("max_level", c_uint8),
    ]


class ChatmixInfo(Structure):
    _fields_ = [
        ("level", c_int),
        ("game_volume_percent", c_int),
        ("chat_volume_percent", c_int),
    ]


# Function signatures
_lib.hsc_discover.argtypes = [POINTER(c_void_p)]
_lib.hsc_discover.restype = c_int

_lib.hsc_free_headsets.argtypes = [c_void_p, c_int]
_lib.hsc_free_headsets.restype = None

_lib.hsc_version.argtypes = []
_lib.hsc_version.restype = c_char_p

_lib.hsc_get_name.argtypes = [c_void_p]
_lib.hsc_get_name.restype = c_char_p

_lib.hsc_get_vendor_id.argtypes = [c_void_p]
_lib.hsc_get_vendor_id.restype = c_uint16

_lib.hsc_get_vendor_name.argtypes = [c_void_p]
_lib.hsc_get_vendor_name.restype = c_char_p

_lib.hsc_get_product_id.argtypes = [c_void_p]
_lib.hsc_get_product_id.restype = c_uint16

_lib.hsc_get_product_name.argtypes = [c_void_p]
_lib.hsc_get_product_name.restype = c_char_p

_lib.hsc_supports.argtypes = [c_void_p, c_int]
_lib.hsc_supports.restype = c_bool

_lib.hsc_get_capabilities.argtypes = [c_void_p]
_lib.hsc_get_capabilities.restype = c_int

_lib.hsc_get_battery.argtypes = [c_void_p, POINTER(BatteryInfo)]
_lib.hsc_get_battery.restype = c_int

_lib.hsc_get_chatmix.argtypes = [c_void_p, POINTER(ChatmixInfo)]
_lib.hsc_get_chatmix.restype = c_int

_lib.hsc_set_sidetone.argtypes = [c_void_p, c_uint8, POINTER(SidetoneInfo)]
_lib.hsc_set_sidetone.restype = c_int

_lib.hsc_set_lights.argtypes = [c_void_p, c_bool]
_lib.hsc_set_lights.restype = c_int

_lib.hsc_set_light_color.argtypes = [c_void_p, c_uint8, c_uint8, c_uint8]
_lib.hsc_set_light_color.restype = c_int

_lib.hsc_set_inactive_time.argtypes = [c_void_p, c_uint8, c_void_p]
_lib.hsc_set_inactive_time.restype = c_int

_lib.hsc_set_voice_prompts.argtypes = [c_void_p, c_bool]
_lib.hsc_set_voice_prompts.restype = c_int

_lib.hsc_set_equalizer_preset.argtypes = [c_void_p, c_uint8]
_lib.hsc_set_equalizer_preset.restype = c_int

_lib.hsc_set_equalizer.argtypes = [c_void_p, POINTER(c_float), c_int]
_lib.hsc_set_equalizer.restype = c_int


class Headset:
    """Wrapper for a HeadsetControl device."""

    def __init__(self, handle: c_void_p):
        self._handle = handle

    @property
    def name(self) -> str:
        return _lib.hsc_get_name(self._handle).decode("utf-8")

    @property
    def vendor_id(self) -> int:
        return _lib.hsc_get_vendor_id(self._handle)

    @property
    def vendor_name(self) -> Optional[str]:
        value = _lib.hsc_get_vendor_name(self._handle)
        return value.decode("utf-8") if value else None

    @property
    def product_id(self) -> int:
        return _lib.hsc_get_product_id(self._handle)

    @property
    def product_name(self) -> Optional[str]:
        value = _lib.hsc_get_product_name(self._handle)
        return value.decode("utf-8") if value else None

    def supports(self, cap: Capability) -> bool:
        return _lib.hsc_supports(self._handle, cap)

    def get_battery(self) -> Optional[BatteryInfo]:
        """Get battery status. Returns None on error."""
        if not self.supports(Capability.BATTERY_STATUS):
            return None
        info = BatteryInfo()
        if _lib.hsc_get_battery(self._handle, ctypes.byref(info)) == Result.OK:
            return info
        return None

    def get_chatmix(self) -> Optional[ChatmixInfo]:
        """Get chat-mix level. Returns None on error."""
        if not self.supports(Capability.CHATMIX_STATUS):
            return None
        info = ChatmixInfo()
        if _lib.hsc_get_chatmix(self._handle, ctypes.byref(info)) == Result.OK:
            return info
        return None

    def set_sidetone(self, level: int) -> bool:
        """Set sidetone level (0-128). Returns True on success."""
        if not self.supports(Capability.SIDETONE):
            return False
        return _lib.hsc_set_sidetone(self._handle, level, None) == Result.OK

    def set_lights(self, enabled: bool) -> bool:
        """Set lights on/off. Returns True on success."""
        if not self.supports(Capability.LIGHTS):
            return False
        return _lib.hsc_set_lights(self._handle, enabled) == Result.OK

    def set_light_color(self, r: int, g: int, b: int) -> bool:
        """Set the light color, which also turns the lights on. Returns True on success."""
        if not self.supports(Capability.LIGHT_COLOR):
            return False
        return _lib.hsc_set_light_color(self._handle, r, g, b) == Result.OK

    def set_inactive_time(self, minutes: int) -> bool:
        """Set auto power-off time (0 = disabled). Returns True on success."""
        if not self.supports(Capability.INACTIVE_TIME):
            return False
        return _lib.hsc_set_inactive_time(self._handle, minutes, None) == Result.OK

    def set_voice_prompts(self, enabled: bool) -> bool:
        """Set voice prompts on/off. Returns True on success."""
        if not self.supports(Capability.VOICE_PROMPTS):
            return False
        return _lib.hsc_set_voice_prompts(self._handle, enabled) == Result.OK

    def set_equalizer_preset(self, preset: int) -> bool:
        """Set equalizer preset. Returns True on success."""
        if not self.supports(Capability.EQUALIZER_PRESET):
            return False
        return _lib.hsc_set_equalizer_preset(self._handle, preset) == Result.OK

    def set_equalizer(self, bands: List[float]) -> bool:
        """Set custom equalizer curve. Returns True on success."""
        if not self.supports(Capability.EQUALIZER):
            return False
        arr = (c_float * len(bands))(*bands)
        return _lib.hsc_set_equalizer(self._handle, arr, len(bands)) == Result.OK


class HeadsetControl:
    """Main interface to HeadsetControl library."""

    def __init__(self):
        self._headsets_ptr = None
        self._count = 0
        self._headsets: List[Headset] = []

    def __enter__(self):
        self.discover()
        return self

    def __exit__(self, *args):
        self.close()

    def discover(self) -> List[Headset]:
        """Discover connected headsets."""
        self.close()  # Free any previous discovery

        ptr = c_void_p()
        count = _lib.hsc_discover(ctypes.byref(ptr))

        if count <= 0:
            return []

        self._headsets_ptr = ptr
        self._count = count

        # Create array of void pointers from the returned pointer
        arr = ctypes.cast(ptr, POINTER(c_void_p * count)).contents
        self._headsets = [Headset(arr[i]) for i in range(count)]

        return self._headsets

    def close(self):
        """Free discovered headsets."""
        if self._headsets_ptr and self._count > 0:
            _lib.hsc_free_headsets(self._headsets_ptr, self._count)
            self._headsets_ptr = None
            self._count = 0
            self._headsets = []

    @staticmethod
    def version() -> str:
        """Get library version."""
        return _lib.hsc_version().decode("utf-8")


# Example usage
if __name__ == "__main__":
    print(f"HeadsetControl v{HeadsetControl.version()}")

    with HeadsetControl() as hsc:
        headsets = hsc.discover()

        if not headsets:
            print("No headsets found")
            exit(1)

        for headset in headsets:
            print(f"\n=== {headset.name} ===")
            print(f"Vendor:  0x{headset.vendor_id:04x}")
            print(f"Product: 0x{headset.product_id:04x}")
            if headset.vendor_name:
                print(f"Vendor name:  {headset.vendor_name}")
            if headset.product_name:
                print(f"Product name: {headset.product_name}")

            # Battery
            battery = headset.get_battery()
            if battery:
                status = BatteryStatus(battery.status).name
                print(f"Battery: {battery.level_percent}% ({status})")
                if battery.voltage_mv >= 0:
                    print(f"Voltage: {battery.voltage_mv} mV")

            # Chat-mix
            chatmix = headset.get_chatmix()
            if chatmix:
                print(f"Chat-mix: {chatmix.level} (Game: {chatmix.game_volume_percent}%, Chat: {chatmix.chat_volume_percent}%)")

            # Set sidetone example (commented out)
            # if headset.supports(Capability.SIDETONE):
            #     headset.set_sidetone(64)
            #     print("Sidetone set to 64")
```

Save this as `headsetcontrol.py` and run:

```bash
# Make sure library is in path
export LD_LIBRARY_PATH=/usr/local/lib:$LD_LIBRARY_PATH  # Linux
export DYLD_LIBRARY_PATH=/usr/local/lib:$DYLD_LIBRARY_PATH  # macOS

python3 headsetcontrol.py
```

### Rust Example

For Rust, you can use the `bindgen` crate to auto-generate bindings from `headsetcontrol_c.h`, or manually define them:

```rust
// Cargo.toml:
// [dependencies]
// libc = "0.2"

use libc::{c_char, c_int, c_void};
use std::ffi::CStr;

#[repr(C)]
pub struct HscBattery {
    pub level_percent: c_int,
    pub status: c_int,
    pub voltage_mv: c_int,
    pub time_to_full_min: c_int,
    pub time_to_empty_min: c_int,
}

#[link(name = "headsetcontrol")]
extern "C" {
    fn hsc_discover(headsets: *mut *mut c_void) -> c_int;
    fn hsc_free_headsets(headsets: *mut c_void, count: c_int);
    fn hsc_get_name(headset: *mut c_void) -> *const c_char;
    fn hsc_supports(headset: *mut c_void, cap: c_int) -> bool;
    fn hsc_get_battery(headset: *mut c_void, battery: *mut HscBattery) -> c_int;
    fn hsc_set_sidetone(headset: *mut c_void, level: u8, result: *mut c_void) -> c_int;
}

fn main() {
    unsafe {
        let mut headsets: *mut c_void = std::ptr::null_mut();
        let count = hsc_discover(&mut headsets);

        if count <= 0 {
            println!("No headsets found");
            return;
        }

        let headset_array = std::slice::from_raw_parts(headsets as *const *mut c_void, count as usize);

        for &headset in headset_array {
            let name = CStr::from_ptr(hsc_get_name(headset));
            println!("Found: {}", name.to_string_lossy());

            // Battery (capability 1)
            if hsc_supports(headset, 1) {
                let mut battery = HscBattery {
                    level_percent: 0,
                    status: 0,
                    voltage_mv: -1,
                    time_to_full_min: -1,
                    time_to_empty_min: -1,
                };
                if hsc_get_battery(headset, &mut battery) == 0 {
                    println!("  Battery: {}%", battery.level_percent);
                }
            }
        }

        hsc_free_headsets(headsets, count);
    }
}
```
