#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "slic3r/Utils/SnapmakerU1Slots.hpp"

using namespace Slic3r;

namespace {

// Trimmed from a live /printer/objects/query?print_task_config&extruder&extruder1&extruder2&extruder3
// answer of a Snapmaker U1 running paxx12's Extended Firmware (2.1.2-paxx12-develop-8e851cf).
const char* U1_RESPONSE = R"({"result": {"eventtime": 258600.37, "status": {
  "print_task_config": {
    "filament_vendor": ["NONE", "Snapmaker", "Snapmaker", "Generic"],
    "filament_type": ["NONE", "PLA", "PLA", "PETG"],
    "filament_sub_type": ["NONE", "Matte", "SnapSpeed", ""],
    "filament_color": [4294967295, 4278190080, 4293058267, 4280191205],
    "filament_color_rgba": ["FFFFFFFF", "000000FF", "E2DEDBFF", "1E88E5FF"],
    "filament_color_multi": [
      {"nums": 1, "alpha": 255, "mode": 0, "colors": ["FFFFFF"]},
      {"nums": 1, "alpha": 255, "mode": 0, "colors": ["000000"]},
      {"nums": 1, "alpha": 255, "mode": 0, "colors": ["E2DEDB"]},
      {"nums": 1, "alpha": 255, "mode": 0, "colors": ["1E88E5"]}],
    "filament_exist": [true, true, true, true],
    "extruder_map_table": [0, 1, 2, 3, 0, 0, 0, 0]},
  "extruder":  {"extruder_index": 0, "nozzle_diameter": 0.4, "nozzle_volume_type": "high_flow"},
  "extruder1": {"extruder_index": 1, "nozzle_diameter": 0.4, "nozzle_volume_type": "high_flow"},
  "extruder2": {"extruder_index": 2, "nozzle_diameter": 0.4, "nozzle_volume_type": "high_flow"},
  "extruder3": {"extruder_index": 3, "nozzle_diameter": 0.4, "nozzle_volume_type": "high_flow"}}}})";

} // namespace

TEST_CASE("Snapmaker U1 toolheads parse from print_task_config", "[SnapmakerU1Slots]")
{
    std::vector<SnapmakerU1Slot> slots;
    REQUIRE(parse_snapmaker_u1_slots(std::string(U1_RESPONSE), slots));
    REQUIRE(slots.size() == 4);

    // Vendor and type NONE is an empty toolhead, even though filament_exist says true.
    CHECK(slots[0].index == 0);
    CHECK_FALSE(slots[0].has_filament);
    CHECK(slots[0].display_name == "NONE");
    CHECK(slots[0].type.empty());

    CHECK(slots[1].has_filament);
    CHECK(slots[1].type == "PLA");
    CHECK(slots[1].vendor == "Snapmaker");
    CHECK(slots[1].sub_type == "Matte");
    CHECK(slots[1].display_name == "Snapmaker PLA Matte");
    CHECK(slots[1].color == "000000FF");

    CHECK(slots[2].has_filament);
    CHECK(slots[2].type == "PLA");
    CHECK(slots[2].display_name == "Snapmaker PLA SnapSpeed");
    CHECK(slots[2].color == "E2DEDBFF");

    CHECK(slots[3].has_filament);
    CHECK(slots[3].type == "PETG");
    CHECK(slots[3].sub_type.empty());
    CHECK(slots[3].display_name == "Generic PETG");
    CHECK(slots[3].color == "1E88E5FF");
    CHECK(slots[3].colors == std::vector<std::string>{"1E88E5FF"});

    for (const SnapmakerU1Slot& slot : slots) {
        CHECK(slot.nozzle_diameter == "0.4");
        CHECK(slot.flow_type == "high_flow");
    }
}

TEST_CASE("Snapmaker U1 slot with filament_exist false is empty", "[SnapmakerU1Slots]")
{
    std::vector<SnapmakerU1Slot> slots;
    REQUIRE(parse_snapmaker_u1_slots(std::string(R"({"result": {"status": {"print_task_config": {
        "filament_vendor": ["Snapmaker"], "filament_type": ["PLA"], "filament_exist": [false]}}}})"),
                                     slots));
    REQUIRE(slots.size() == 1);
    CHECK_FALSE(slots[0].has_filament);
    CHECK(slots[0].flow_type == "standard");
    CHECK(slots[0].nozzle_diameter.empty());
}

TEST_CASE("Snapmaker U1 colour falls back to the ARGB integer and keeps multi-colour spools", "[SnapmakerU1Slots]")
{
    std::vector<SnapmakerU1Slot> slots;
    REQUIRE(parse_snapmaker_u1_slots(std::string(R"({"result": {"status": {"print_task_config": {
        "filament_type": ["PLA", "PLA"],
        "filament_color": [4293058267, 4278190080],
        "filament_color_multi": [
          {"nums": 1, "alpha": 255, "mode": 0, "colors": ["E2DEDB"]},
          {"nums": 2, "alpha": 128, "mode": 1, "colors": ["FF0000", "0000FF", "00FF00"]}]},
      "extruder1": {"nozzle_diameter": "0.6", "nozzle_volume_type": "standard"}}}})"),
                                     slots));
    REQUIRE(slots.size() == 2);
    CHECK(slots[0].color == "E2DEDBFF");
    CHECK(slots[0].display_name == "PLA");
    CHECK(slots[1].colors == std::vector<std::string>{"FF000080", "0000FF80"});
    CHECK(slots[1].colors_gradient);
    CHECK(slots[1].nozzle_diameter == "0.6");
    CHECK(slots[1].flow_type == "standard");
}

TEST_CASE("A Moonraker answer without print_task_config is not a U1", "[SnapmakerU1Slots]")
{
    const auto plain = nlohmann::json::parse(R"({"result": {"status": {"extruder": {"nozzle_diameter": 0.4}}}})");
    CHECK_FALSE(snapmaker_u1_has_print_task_config(plain));
    std::vector<SnapmakerU1Slot> slots;
    CHECK_FALSE(parse_snapmaker_u1_slots(plain, slots));
    CHECK(slots.empty());
    CHECK_FALSE(parse_snapmaker_u1_slots(std::string("not json"), slots));
}
