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

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include <wx/timer.h>

#include "slic3r/GUI/DeviceManager.hpp"
#include "slic3r/GUI/DeviceCore/DevFilaSystem.h"
#include "slic3r/GUI/DeviceCore/DevNozzleRack.h"
#include "slic3r/GUI/DeviceCore/DevNozzleSystem.h"

#include <nlohmann/json.hpp>

using json = nlohmann::json;
using namespace Slic3r;

namespace {

std::vector<DevAmsTray> ext_spools_with_ids(MachineObject& obj, const std::vector<std::string>& ids)
{
    std::vector<DevAmsTray> spools;
    for (const auto& id : ids)
        spools.push_back(obj.parse_vt_tray(json{{"id", id}}));
    return spools;
}

} // namespace

// The external spools a Bambu Lab H3C reported on Dec 27, 2026, trimmed to the fields the parser reads, in the
// order the printer sent them. Spool 248 is the bypass feed of the 2.85 mm TPU hotend in dock 8 (rack address 7),
// loaded with Bambu TPU 75A; 255 to 250 have nothing loaded.
TEST_CASE("Every external spool a rack printer reports is listed for mapping, hotend 1's first", "[DevFilaSystem][H3C]")
{
    MachineObject obj(nullptr, nullptr, "test", "test_dev", "127.0.0.1");

    json device = json::parse(R"({
        "holder": { "info": 1, "info2": 16355, "pos": 2, "stat": 0 },
        "nozzle": { "exist": 33488896, "hc": 511, "info": [] }
    })");
    for (int addr = 0; addr < 9; ++addr) {
        device["nozzle"]["info"].push_back(json{{"addr_id", addr},
                                                {"id", 16 + addr},
                                                {"diameter", 0.4},
                                                {"type", addr == 7 ? "HT01" : "HS01"},
                                                {"stat", 0},
                                                {"snow", 65279}});
    }
    DevNozzleSystemParser::ParseV2_0(device, obj.GetNozzleSystem());

    const json reported = json::parse(R"json([
        {"id": "247", "tray_type": "TPU", "tray_info_idx": "OFgbpcy9", "tray_color": "951751FF", "tag_uid": "0000000000000000"},
        {"id": "248", "tray_type": "TPU", "tray_info_idx": "OFdcTYDD", "tray_color": "7CCC6CFF", "tray_sub_brands": "TPU 75A (2.85mm)", "tag_uid": "0000000000000000"},
        {"id": "249", "tray_type": "TPU", "tray_info_idx": "OFgbpcy9", "tray_color": "951751FF", "tag_uid": "0000000000000000"},
        {"id": "250", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"},
        {"id": "251", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"},
        {"id": "252", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"},
        {"id": "253", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"},
        {"id": "254", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"},
        {"id": "255", "tray_type": "", "tray_info_idx": "", "tray_color": "00000000", "tag_uid": "0000000000000000"}
    ])json");
    obj.vt_slot.clear();
    for (const auto& spool : reported)
        obj.vt_slot.push_back(obj.parse_vt_tray(spool));

    const std::vector<std::string> listed = DevFilaSystem::GetListedExtSpoolIds(obj.vt_slot);
    CHECK(listed == std::vector<std::string>{"255", "254", "253", "252", "251", "250", "249", "248", "247"});

    // the bypass spool can be mapped like any tray: the Send dialog sends it as ams_id 248, slot 0
    REQUIRE(obj.is_vt_slot_id("248"));
    const DevAmsTray* bypass = obj.get_vt_slot("248");
    REQUIRE(bypass != nullptr);
    CHECK(bypass->setting_id == "OFdcTYDD");
    CHECK(obj.get_tray("248", "0").id == "248");

    // and it feeds the hotend in dock 8, so the dialog's hotend checks find that hotend
    const DevNozzleSystem& system = *obj.GetNozzleSystem();
    REQUIRE(system.GetNozzleRack()->IsDirectConnectedRack());
    CHECK(system.GetAddrIdByBindSlot({248, 0}) == 7);
    CHECK(system.GetAddrIdByBindSlot({255, 0}) == 0);
}

TEST_CASE("A printer with only main and deputy external spools keeps its single external slots", "[DevFilaSystem]")
{
    MachineObject obj(nullptr, nullptr, "test", "test_dev", "127.0.0.1");

    CHECK(DevFilaSystem::GetListedExtSpoolIds({}).empty());
    CHECK(DevFilaSystem::GetListedExtSpoolIds(ext_spools_with_ids(obj, {"255"})).empty());
    CHECK(DevFilaSystem::GetListedExtSpoolIds(ext_spools_with_ids(obj, {"255", "254"})).empty());
    CHECK(DevFilaSystem::GetListedExtSpoolIds(ext_spools_with_ids(obj, {"", "not a number", "254"})).empty());
}

TEST_CASE("Listed external spools are ordered by id, highest first, each once", "[DevFilaSystem]")
{
    MachineObject obj(nullptr, nullptr, "test", "test_dev", "127.0.0.1");

    CHECK(DevFilaSystem::GetListedExtSpoolIds(ext_spools_with_ids(obj, {"248", "255", "248", "bad"})) ==
          std::vector<std::string>{"255", "248"});
    CHECK(DevFilaSystem::GetListedExtSpoolIds(ext_spools_with_ids(obj, {"253"})) == std::vector<std::string>{"253"});
}
