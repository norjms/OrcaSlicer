// Parsing of the Snapmaker U1's toolhead filament slots from Moonraker.
//
// Adapted from Snapmaker's OrcaSlicer fork (https://github.com/Snapmaker/OrcaSlicer, commit 5e55489):
//   src/slic3r/Utils/GatewayDevice.cpp, GatewayDevice::parse_machine_slots()
//   src/libslic3r/SSWCPProtocol.cpp, SSWCPProtocol::parse_extruder_objects()
// Copyright (C) Snapmaker. Licensed under the GNU Affero General Public License v3.0,
// the same license as OrcaSlicer. Only the parsing logic was taken; Snapmaker's Gateway
// connection and account layer was not.
#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace Slic3r {

// One toolhead of a Snapmaker U1, as reported in the print_task_config object and the
// extruder, extruder1, extruder2 and extruder3 objects.
struct SnapmakerU1Slot
{
    int                      index        = 0;     // Toolhead number: 0 is T0
    bool                     has_filament = false; // False when the printer reports no spool, or type NONE
    std::string              vendor;               // filament_vendor, e.g. "Snapmaker" (empty when unknown)
    std::string              type;                 // filament_type, e.g. "PLA" (empty for an empty slot)
    std::string              sub_type;             // filament_sub_type, e.g. "Matte" (empty when none)
    std::string              display_name;         // "Snapmaker PLA Matte", or "NONE" for an empty slot
    std::string              color;                // RRGGBBAA, upper case
    std::vector<std::string> colors;               // Every color of a multi-color spool, RRGGBBAA; one entry otherwise
    bool                     colors_gradient = false; // With two or more colors: blend as a gradient instead of segments
    std::string              nozzle_diameter;      // "0.4", or empty when the extruder object does not say
    std::string              flow_type;            // "standard" or "high_flow"
};

// Whether a /printer/objects/query response (or its result.status object) carries the
// Snapmaker print_task_config object, which only Snapmaker firmware reports.
bool snapmaker_u1_has_print_task_config(const nlohmann::json& response);

// Parse a /printer/objects/query?print_task_config&extruder&extruder1&extruder2&extruder3 response,
// or its result.status object, into one slot per toolhead. Returns false when print_task_config
// or its filament_type array is missing. Sends nothing to the printer.
bool parse_snapmaker_u1_slots(const nlohmann::json& response, std::vector<SnapmakerU1Slot>& slots);

// Same, from the raw response body. Returns false on invalid JSON.
bool parse_snapmaker_u1_slots(const std::string& response_body, std::vector<SnapmakerU1Slot>& slots);

} // namespace Slic3r
