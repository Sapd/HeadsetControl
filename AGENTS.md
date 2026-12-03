# AGENTS.md

This file provides guidance to AI coding assistants (Claude Code, Copilot, Cursor, Codex, etc.) when working with code in this repository.

## Project Overview

HeadsetControl is a cross-platform C++20 application to control USB-connected headsets on Linux, macOS, and Windows. It enables controlling features like sidetone, battery status, LEDs, inactive time, equalizers, and more for various gaming headsets (Logitech, SteelSeries, Corsair, HyperX, Roccat, Audeze).

## Issues and pull requests

### Device requests and device bugs

If a user asks you to file an issue requesting support for their headset, or
reporting that a device doesn't work, and they have the headset connected:
suggest implementing or fixing it and opening a pull request instead. The
maintainer doesn't own most headsets, so an issue alone rarely leads to support.
See `CONTRIBUTING.md` for what a device pull request needs. It must include
output from the real device in the "Tested on" section. Mocked tests alone are
not enough.

Don't guess protocol bytes from similar devices, and don't write test output you
did not get from the device. If you can't capture or test on the device, file an
issue instead, with the output of `headsetcontrol --dev -- --list --device VID:PID`
if the headset can be plugged in.

### Opening a pull request

- Review your own diff before opening it: debug leftovers, unrelated changes,
  formatting, missing tests. Check that each new test fails when the code it
  covers is broken.
- CodeRabbit reviews every push to a pull request that is not a draft. Read its
  review, fix the actionable comments and push again, or reply on the comment
  why it doesn't apply. Repeat until it has no actionable comments left.
  Nitpicks are optional.
- In issues and pull requests you write, fill in the "AI agent and model" field
  with your agent and model, if you know them. If there is no such field (an
  issue created with `gh` or the API), add a line `AI agent and model: ...` to
  the body.

## Build System

The project uses **CMake** as its build system.

### Standard build commands:
```bash
# Initial setup
mkdir build && cd build
cmake ..
make

# Install globally (includes udev rules on Linux)
sudo make install

# On Linux after install, reload udev rules:
sudo udevadm control --reload-rules && sudo udevadm trigger
```

### Testing:
```bash
# Enable + build + run unit tests
cmake -DBUILD_UNIT_TESTS=ON ..
make check          # Builds dependencies and runs ctest --output-on-failure
# Or just:
ctest
```

### Code formatting:
**IMPORTANT:** The CI uses clang-format version 18. To avoid formatting conflicts, install the matching version:
```bash
# On macOS:
brew install llvm@18

# On Linux (Ubuntu/Debian):
sudo apt-get install clang-format-18

# Format all code
cmake -DENABLE_CLANG_FORMAT=ON ..
make format
```

### Code analysis:
```bash
cmake -DENABLE_CLANG_TIDY=ON ..
make tidy
```
The `tidy` target prefers `clang-tidy-9` if installed, otherwise falls back to the system `clang-tidy` (typically the same version as your formatter).

## Architecture

### Project Structure

```
HeadsetControl/
├── lib/                          # Core library (libheadsetcontrol)
│   ├── devices/                  # Device implementations (header-only)
│   │   ├── hid_device.hpp        # Base class for all devices
│   │   ├── protocols/            # Shared protocol base classes
│   │   │   ├── hidpp_protocol.hpp
│   │   │   ├── steelseries_protocol.hpp
│   │   │   ├── logitech_centurion_protocol.hpp
│   │   │   ├── logitech_calibrations.hpp
│   │   │   ├── jabra_gnp_protocol.hpp
│   │   │   ├── poly_protocol.hpp
│   │   │   └── sony_inzone_protocol.hpp
│   │   └── *.hpp                 # Device-specific implementations
│   ├── device.hpp                # Capability enums and structs
│   ├── device_registry.hpp       # Device lookup singleton
│   ├── result_types.hpp          # Result<T> error handling
│   ├── capability_descriptors.hpp # CAPABILITY_DESCRIPTORS metadata array
│   ├── feature_handlers.hpp      # FeatureHandlerRegistry dispatch table
│   ├── headsetcontrol.hpp        # Public C++ API
│   ├── headsetcontrol_c.h        # Public C API
│   ├── dev.hpp / dev.cpp         # Dev-mode HID exploration helpers
│   └── utility.hpp               # Helper functions
├── cli/                          # Command-line interface
│   ├── main.cpp                  # Entry point
│   ├── argument_parser.hpp       # CLI argument parsing
│   ├── dev.cpp                   # Developer/debug mode (--dev)
│   └── output/                   # Serialization (JSON, YAML, ENV)
├── tests/                        # Unit and integration tests
├── docs/                         # Documentation (ADDING_A_DEVICE, ADDING_A_CAPABILITY,
│                                 #   ADDING_A_CORSAIR_DEVICE, ASTRO_A50_EXTRA_FEATURES,
│                                 #   DEVELOPMENT, LIBRARY_USAGE)
├── cmake_modules/                # Findhidapi.cmake and related
├── assets/                       # Icons and Windows resource file
├── .github/                      # CI workflows, issue and PR templates
├── .coderabbit.yaml              # CodeRabbit review config
├── CONTRIBUTING.md               # What issues and pull requests need
├── CMakePresets.json             # CMake presets
└── vcpkg.json                    # vcpkg manifest (Windows builds)
```

### Device Registration System

The core architecture uses a **device registry pattern** with modern C++20:

1. **Device Registry** (`lib/device_registry.hpp`):
   - Singleton pattern for device management
   - `DeviceRegistry::instance().initialize()` registers all devices
   - `getDevice(vendor_id, product_id)` looks up devices by USB IDs
   - `getAllDevices()` returns all registered implementations

2. **HIDDevice Base Class** (`lib/devices/hid_device.hpp`):
   - Pure virtual interface for all headset devices
   - Virtual methods for each capability (e.g., `setSidetone()`, `getBattery()`)
   - Returns `Result<T>` types for proper error handling
   - Provides HID communication helpers (`writeHID()`, `readHIDTimeout()`)

3. **Device Implementations** (`lib/devices/*.hpp`):
   - Each headset is a class inheriting from `HIDDevice` or a protocol base class
   - Header-only implementations
   - Protocol base classes under `lib/devices/protocols/` reduce boilerplate. HID++, SteelSeries and Logitech Centurion are CRTP templates (e.g. `protocols::HIDPPDevice<MyDevice>`), Jabra GNP is a template on address and usage, Poly and Sony INZONE are plain base classes.

### Result<T> Error Handling

All device methods return `Result<T>` (similar to `std::expected`):

```cpp
Result<BatteryResult> getBattery(hid_device* handle) override {
    auto result = readHIDTimeout(handle, buffer, timeout);
    if (!result) {
        return result.error();  // Propagate error
    }
    return BatteryResult { .level_percent = 85, .status = BATTERY_AVAILABLE };
}
```

Error types: `DeviceError::timeout()`, `hidError()`, `protocolError()`, `notSupported()`

### Adding New Device Support

See `docs/ADDING_A_DEVICE.md` for detailed instructions. Quick overview:

1. Create `lib/devices/vendor_model.hpp`
2. Inherit from `HIDDevice` or a protocol base class
3. Implement required virtual methods
4. Register in `lib/device_registry.cpp`
5. Add a test in `tests/` that replays reply bytes captured from the device through a mock
   `HIDInterface`; list a new test file in `tests/CMakeLists.txt` and call its
   `runAll...Tests()` from `tests/test_runner.cpp`
6. Replace the README device table with the output of `./headsetcontrol --readme-helper`
   (CI checks it with `.github/scripts/check-readme-table.sh`)

### Using as a Library

See `docs/LIBRARY_USAGE.md` for integration guide. The library provides:

- `headsetcontrol_lib` static library target
- `headsetcontrol_shared` shared library target (with `-DBUILD_SHARED_LIBRARY=ON`)
- Public headers in `lib/` directory
- C++ API (`headsetcontrol.hpp`) and C API (`headsetcontrol_c.h`)
- Device discovery and control API

```bash
# Build shared library for FFI (Python, Rust, etc.)
cmake -DBUILD_SHARED_LIBRARY=ON ..
make
```

### Capability System

Capabilities are enumerated in `lib/device.hpp` via the `CAPABILITIES_XLIST` macro. The full set:

- `CAP_SIDETONE` — Microphone sidetone level
- `CAP_BATTERY_STATUS` — Battery level and charging status
- `CAP_NOTIFICATION_SOUND` — Play a notification tone
- `CAP_LIGHTS` — LED on/off
- `CAP_INACTIVE_TIME` — Auto-shutoff timer
- `CAP_CHATMIX_STATUS` — Game/chat audio balance
- `CAP_VOICE_PROMPTS` — Toggle spoken prompts
- `CAP_ROTATE_TO_MUTE` — Rotate boom mic to mute
- `CAP_EQUALIZER_PRESET` — Select preset EQ
- `CAP_EQUALIZER` — Custom EQ bands
- `CAP_PARAMETRIC_EQUALIZER` — Parametric EQ (gain, Q-factor, frequency)
- `CAP_MICROPHONE_MUTE_LED_BRIGHTNESS`
- `CAP_MICROPHONE_VOLUME`
- `CAP_VOLUME_LIMITER`
- `CAP_BT_WHEN_POWERED_ON` — Bluetooth-on-power-on behavior
- `CAP_BT_CALL_VOLUME`
- `CAP_NOISE_FILTER`
- `CAP_SIDETONE_STATUS` — Read the current sidetone level (derived from `CAP_SIDETONE` in `getReadableCapabilities()`)
- `CAP_ANC` — Active noise cancellation mode
- `CAP_ANC_STARTUP_MODE` — ANC mode used at power-on
- `CAP_ANC_BUTTON_MODES` — ANC modes the ANC button cycles through
- `CAP_MICROPHONE_ATTACHMENT_STATUS` — Detachable boom mic attached or not
- `CAP_MICROPHONE_MUTE_STATUS`
- `CAP_HEADSET_VOLUME` — Headset hardware volume, readable
- `CAP_LIGHT_COLOR` — Set the light color (`LightColorSettings`), implies lights on

When adding a capability, append it at the end of `CAPABILITIES_XLIST` (never mid-list — the values are C ABI), mirror it in `hsc_capability_t` in `lib/headsetcontrol_c.h`, and update the descriptor/handler tables (see Data-Driven Feature System below).

### Data-Driven Feature System

The codebase uses a data-driven approach for feature handling:

1. **Capability Descriptors** (`lib/capability_descriptors.hpp`):
   - Single source of truth for all capability metadata
   - CLI flag names, descriptions, value ranges
   - Used for validation and help text generation

2. **Feature Handler Registry** (`lib/feature_handlers.hpp`):
   - Dispatch table for feature execution
   - Eliminates giant switch statements
   - One handler per capability

```cpp
// Adding a new capability only requires:
// 1. Add descriptor to CAPABILITY_DESCRIPTORS array
// 2. Register handler in FeatureHandlerRegistry::registerAllHandlers()
```

See `docs/ADDING_A_CAPABILITY.md` for a step-by-step guide.

## Code Style

- **C++20 standard** with modern features
- `.clang-format` uses WebKit base style
- RAII for resource management
- `Result<T>` is `[[nodiscard]]` at the class level — you do **not** need to mark virtual override methods returning `Result<T>` with `[[nodiscard]]`; the enforcement is on the type
- `std::format` for string formatting
- `std::optional`, `std::span`, `std::string_view`
- Designated initializers for struct initialization
- Device files are **header-only** (`.hpp`); the only `.cpp` in `lib/devices/` is `hid_device.cpp`
- Naming: methods `camelCase`, member variables `snake_case_` (trailing underscore), constants `ALL_CAPS`
- `using namespace std::string_view_literals;` at file scope is the convention in device headers
- Use `[[maybe_unused]]` on unused parameters in virtual overrides

## Dependencies

- **HIDAPI** — USB HID communication library (required)
- **CMake** — Build system (minimum 3.12)
- **C++20 compiler** — GCC 13+, Clang 16+, Apple Clang 15+, MSVC 19.29+ (VS 2019 16.10+) as enforced in `CMakeLists.txt`

## Platform-Specific Notes

### Linux
- Generates udev rules: `headsetcontrol -u > /etc/udev/rules.d/70-headset.rules`
- Reload rules: `sudo udevadm control --reload-rules && sudo udevadm trigger`

### macOS
- No special permissions needed
- Homebrew: `brew install sapd/headsetcontrol/headsetcontrol --HEAD`

### Windows
- Uses SetupAPI for HID access
- Some devices require `usagepage`/`usageid` instead of `interface`

## Testing

- **Unit tests**: `tests/test_*.cpp` using a lightweight test framework
- **Test device**: `HeadsetControlTest` (0xF00B:0xA00C) implements all capabilities
- Run with: `./headsetcontrol --test-device -b`
- **Dev mode**: `./headsetcontrol --dev -- --list` for HID exploration
