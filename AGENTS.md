# AGENTS.md

Guidance for AI coding agents working in this repository.

HeadsetControl is a C++20 CLI and library (CMake, hidapi) that controls USB gaming headsets on Linux, macOS and Windows: sidetone, battery, lights, equalizer, inactive time and more.

## Issues and pull requests

### Device requests and device bugs

If a user asks you to file an issue requesting support for their headset, or
reporting that a device doesn't work, tell them plainly: the maintainer doesn't
own most headsets, so an issue alone will most likely not get it supported or
fixed. Someone with the headset has to do it. If they have it, suggest
implementing or fixing it together and opening a pull request.

Partial support is fine. Implement only what you can verify on the device, e.g.
battery only, and leave out features whose protocol is unknown. List what is
missing in the pull request.

See `CONTRIBUTING.md` for what a device pull request needs. It must include
output from the real device in the "Tested on" section. Mocked tests alone are
not enough. Don't guess protocol bytes from similar devices, and don't write
test output you did not get from the device. If you can't capture or test on
the device, file the issue, with the output of
`headsetcontrol --dev -- --list --device VID:PID` if the headset can be plugged in.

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

## Build, test, format

```bash
mkdir build && cd build
cmake -DBUILD_UNIT_TESTS=ON ..
make check                      # builds and runs the unit tests

cmake -DENABLE_CLANG_FORMAT=ON .. && make format   # CI uses clang-format 18
cmake -DENABLE_CLANG_TIDY=ON .. && make tidy
```

Use clang-format 18 (`brew install llvm@18`, `apt install clang-format-18`); other versions format differently and CI fails.

Compilers: GCC 13+, Clang 16+, Apple Clang 15+, MSVC 19.29+ (enforced in `CMakeLists.txt`). More in `docs/DEVELOPMENT.md`.

## Layout

```
lib/                        core library (libheadsetcontrol)
  devices/                  one header per device, header-only
    hid_device.hpp          HIDDevice base class
    protocols/              shared protocol base classes
  device.hpp                capability enum (CAPABILITIES_XLIST) and result structs
  device_registry.cpp       every device is registered here
  capability_descriptors.hpp, feature_handlers.hpp   capability metadata and dispatch
  headsetcontrol.hpp, headsetcontrol_c.h             public C++ and C API
  hid_utility.cpp           picks the HID path for a device
cli/                        command line (main.cpp, dev.cpp for --dev)
tests/                      unit tests, test_runner.cpp
docs/                       ADDING_A_DEVICE, ADDING_A_CAPABILITY, DEVELOPMENT, LIBRARY_USAGE, ...
```

## Devices

- A device is a class deriving from `HIDDevice` or from a base in `lib/devices/protocols/`. HID++, SteelSeries and Logitech Centurion are CRTP templates (e.g. `protocols::HIDPPDevice<MyDevice>`); Jabra GNP is a template on address and usage; Poly and Sony INZONE are plain base classes. Check these before writing a protocol from scratch.
- Device methods return `Result<T>` (like `std::expected`). Errors: `DeviceError::timeout()`, `deviceOffline()`, `protocolError()`, `invalidParameter()`, `notSupported()`, `hidError()`. A headset that is off is `deviceOffline`, not 0%.
- HID path selection (`get_hid_path`): usage page + usage is matched first, the interface number is the fallback. macOS ignores the interface number. On Windows each top-level collection is its own path, so devices often need `usagepage`/`usageid` in `getCapabilityDetail()`.
- Steps for a new device (details in `docs/ADDING_A_DEVICE.md`):
  1. Create `lib/devices/vendor_model.hpp` and register it in `lib/device_registry.cpp`.
  2. Add a test in `tests/` that replays reply bytes captured from the device through a mock `HIDInterface`. List a new test file in `tests/CMakeLists.txt` and call its `runAll...Tests()` from `tests/test_runner.cpp`.
  3. Replace the README device table with the output of `./headsetcontrol --readme-helper`. CI checks it.

## Capabilities

Capabilities are listed in `CAPABILITIES_XLIST` in `lib/device.hpp`. To add one, append it at the end (never mid-list, the values are C ABI), mirror it in `hsc_capability_t` in `lib/headsetcontrol_c.h`, add its descriptor to `CAPABILITY_DESCRIPTORS` and register a handler in `FeatureHandlerRegistry`. See `docs/ADDING_A_CAPABILITY.md`.

## Code style

- `.clang-format` (WebKit base). Methods `camelCase`, members `snake_case_` with trailing underscore, constants `ALL_CAPS`.
- Device files are header-only; the only `.cpp` in `lib/devices/` is `hid_device.cpp`.
- `Result<T>` is `[[nodiscard]]` on the type, so overrides returning it don't need the attribute.
- `std::format`, `std::span`, `std::optional`, `std::string_view`, designated initializers.
- `using namespace std::string_view_literals;` at file scope in device headers.
- `[[maybe_unused]]` on unused parameters in virtual overrides.

## Testing without a headset

- `./headsetcontrol --test-device -b`: built-in test device (0xF00B:0xA00C) with every capability.
- `./headsetcontrol --dev -- --list`: list HID devices, interfaces and usage pages.
