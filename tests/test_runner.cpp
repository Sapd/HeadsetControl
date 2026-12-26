/**
 * @file test_runner.cpp
 * @brief Simple test runner for HeadsetControl unit tests
 *
 * This is a minimal test runner that demonstrates the mock HID interface.
 * For production use, consider integrating Google Test or Catch2.
 *
 * Build with: cmake -DBUILD_UNIT_TESTS=ON ..
 * Run with: make test
 */

#include "device_registry.hpp"
#include "headsetcontrol.hpp"
#include <cstdlib>
#include <iostream>

// Forward declarations for test suites
namespace headsetcontrol::testing {
void runAllOutputFormatTests();
void runAllCliOutputTests();
void runAllLibraryLinkageTests();
void runAllUtilityTests();
void runAllEdgeCaseTests();
void runAllHIDInterfaceTests();
void runAllDeviceRegistryTests();
void runAllStringEscapingTests();
void runAllLibraryApiTests();
void runAllProtocolTests();
void runAllSteelSeriesSidetoneTests();
void runAllHyperXCloudAlpha2WirelessTests();
void runAllHyperXCloudAlphaSTests();
void runAllHyperXCloud3SWirelessTests();
void runAllSonyPulse3DTests();
void runAllSennheiserGSP370Tests();
void runAllEposH3ProHybridTests();
void runAllCorsairVirtuosoTests();
void runAllCorsairVoidV2WTests();
void runAllRazerBlackSharkV2ProPSTests();
void runAllMchoseTests();
void runAllMdrpGM01ProTests();
void runAllAtkNeptuneN9V2UltraTests();
void runAllFifineTests();
void runAllLogitechG733Tests();
void runAllPlantronicsTests();
}

int main()
{
    std::cout << "HeadsetControl Unit Test Runner" << std::endl;
    std::cout << "================================" << std::endl;

    // Initialize device registry for library linkage tests
    headsetcontrol::DeviceRegistry::instance().initialize();

    try {
        // Run output format tests
        headsetcontrol::testing::runAllOutputFormatTests();

        // Run CLI output integration tests
        headsetcontrol::testing::runAllCliOutputTests();

        // Run library linkage tests
        headsetcontrol::testing::runAllLibraryLinkageTests();

        // Run utility function tests
        headsetcontrol::testing::runAllUtilityTests();

        // Run edge case tests
        headsetcontrol::testing::runAllEdgeCaseTests();

        // Run HID interface tests
        headsetcontrol::testing::runAllHIDInterfaceTests();

        // Run device registry tests
        headsetcontrol::testing::runAllDeviceRegistryTests();

        // Run string escaping tests
        headsetcontrol::testing::runAllStringEscapingTests();

        // Run library API tests
        headsetcontrol::testing::runAllLibraryApiTests();

        // Run protocol tests
        headsetcontrol::testing::runAllProtocolTests();

        headsetcontrol::testing::runAllSteelSeriesSidetoneTests();

        headsetcontrol::testing::runAllHyperXCloudAlpha2WirelessTests();
        headsetcontrol::testing::runAllHyperXCloudAlphaSTests();
        headsetcontrol::testing::runAllHyperXCloud3SWirelessTests();

        headsetcontrol::testing::runAllSonyPulse3DTests();
        headsetcontrol::testing::runAllSennheiserGSP370Tests();
        headsetcontrol::testing::runAllEposH3ProHybridTests();
        headsetcontrol::testing::runAllCorsairVirtuosoTests();
        headsetcontrol::testing::runAllCorsairVoidV2WTests();
        headsetcontrol::testing::runAllRazerBlackSharkV2ProPSTests();
        headsetcontrol::testing::runAllMchoseTests();
        headsetcontrol::testing::runAllMdrpGM01ProTests();
        headsetcontrol::testing::runAllAtkNeptuneN9V2UltraTests();
        headsetcontrol::testing::runAllFifineTests();
        headsetcontrol::testing::runAllLogitechG733Tests();
        headsetcontrol::testing::runAllPlantronicsTests();

        std::cout << "\n====================================================================" << std::endl;
        std::cout << "                    All tests passed successfully!                  " << std::endl;
        std::cout << "====================================================================" << std::endl;

        return EXIT_SUCCESS;

    } catch (const std::exception& e) {
        std::cerr << "\n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" << std::endl;
        std::cerr << "❌ Test failed with exception:" << std::endl;
        std::cerr << "   " << e.what() << std::endl;
        std::cerr << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" << std::endl;

        return EXIT_FAILURE;

    } catch (...) {
        std::cerr << "\n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" << std::endl;
        std::cerr << "❌ Test failed with unknown exception" << std::endl;
        std::cerr << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" << std::endl;

        return EXIT_FAILURE;
    }
}
