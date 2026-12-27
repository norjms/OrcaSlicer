// Same include order as test_dev_nozzle_system.cpp: Windows.h first on Windows, and wx/timer.h before
// DeviceManager.hpp.
#ifdef WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <Windows.h>
#endif

#include <catch2/catch_test_macros.hpp>

#include <string>

#include <wx/timer.h>

#include "slic3r/GUI/DeviceManager.hpp"
#include "slic3r/GUI/DeviceCore/DevFilaBlackList.h"

using namespace Slic3r;

// The Send dialog locks Flow Dynamics Calibration Off while a filament of the print matches a prohibition with
// calib_mode "auto_pa" in resources/printers/filaments_blacklist.json. Bambu Studio's copy of that rule names the
// H2D (O1D), H2D Pro (O1E), A2L (N9), H3C (N10) and P3C (N11).
TEST_CASE("Automatic flow calibration is ruled out for TPU on the printers Bambu Studio lists", "[DevFilaBlacklist]")
{
    for (const std::string model : {"O1D", "O1E", "N9", "N10", "N11"}) {
        INFO(model);
        CHECK_FALSE(DevFilaBlacklist::GetAutoFlowCaliProhibition(model, "TPU", "Bambu TPU 75A (2.85mm)", "Bambu Lab").empty());
        CHECK_FALSE(DevFilaBlacklist::GetAutoFlowCaliProhibition(model, "TPU", "Generic TPU", "Generic").empty());
        CHECK_FALSE(DevFilaBlacklist::GetAutoFlowCaliProhibition(model, "TPU", "", "").empty()); // no preset name
    }
}

TEST_CASE("Automatic flow calibration stays open for other filaments and other printers", "[DevFilaBlacklist]")
{
    CHECK(DevFilaBlacklist::GetAutoFlowCaliProhibition("N10", "PLA", "Bambu PLA Basic", "Bambu Lab").empty());
    CHECK(DevFilaBlacklist::GetAutoFlowCaliProhibition("N10", "ABS", "Generic ABS", "Generic").empty());
    CHECK(DevFilaBlacklist::GetAutoFlowCaliProhibition("O1C", "TPU", "Generic TPU", "Generic").empty()); // H2C
    CHECK(DevFilaBlacklist::GetAutoFlowCaliProhibition("BL-P001", "TPU", "Generic TPU", "Generic").empty()); // X1C

    // only the calib_mode rules count: "TPU is not supported by AMS." (slot "ams") does not lock it
    const wxString reason = DevFilaBlacklist::GetAutoFlowCaliProhibition("N10", "TPU", "Generic TPU", "Generic");
    CHECK(reason.ToStdString().find("AMS") == std::string::npos);
}
