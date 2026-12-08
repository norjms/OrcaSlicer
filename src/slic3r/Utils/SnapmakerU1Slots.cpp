// Parsing of the Snapmaker U1's toolhead filament slots from Moonraker.
//
// Adapted from Snapmaker's OrcaSlicer fork (https://github.com/Snapmaker/OrcaSlicer, commit 5e55489):
//   src/slic3r/Utils/GatewayDevice.cpp, GatewayDevice::parse_machine_slots() and its helpers
//   src/libslic3r/SSWCPProtocol.cpp, SSWCPProtocol::parse_extruder_objects()
// Copyright (C) Snapmaker. Licensed under the GNU Affero General Public License v3.0,
// the same license as OrcaSlicer. Only the parsing logic was taken; Snapmaker's Gateway
// connection and account layer was not.
#include "SnapmakerU1Slots.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <map>
#include <sstream>

namespace Slic3r {

namespace {

constexpr const char* FLOW_STANDARD  = "standard";
constexpr const char* FLOW_HIGH_FLOW = "high_flow";
constexpr const char* WHITE_RGBA     = "FFFFFFFF";

const nlohmann::json* find_array(const nlohmann::json& object, const char* key)
{
    if (!object.is_object())
        return nullptr;
    const auto it = object.find(key);
    return it != object.end() && it->is_array() ? &*it : nullptr;
}

std::string array_string(const nlohmann::json* array, size_t index)
{
    if (array == nullptr || index >= array->size() || !(*array)[index].is_string())
        return {};
    return (*array)[index].get<std::string>();
}

std::string trim(const std::string& value)
{
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    const auto last  = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) { return std::isspace(c) != 0; }).base();
    return first < last ? std::string(first, last) : std::string();
}

// The firmware writes "NONE" for a field it has no value for.
bool is_none(const std::string& value)
{
    std::string upper = trim(value);
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return upper.empty() || upper == "NONE";
}

// RRGGBB or RRGGBBAA, with or without '#' or 0x, to upper case RRGGBBAA. Empty when unusable.
std::string normalize_rgba(const std::string& color)
{
    std::string value = trim(color);
    if (value.size() >= 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X'))
        value = value.substr(2);
    if (!value.empty() && value[0] == '#')
        value = value.substr(1);
    if (value.size() != 6 && value.size() != 8)
        return {};
    for (char& c : value) {
        if (std::isxdigit(static_cast<unsigned char>(c)) == 0)
            return {};
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return value.size() == 6 ? value + "FF" : value;
}

// filament_color_rgba first; then filament_color, which the firmware sends as an ARGB integer.
std::string slot_color(const nlohmann::json& config, size_t index)
{
    if (const std::string rgba = normalize_rgba(array_string(find_array(config, "filament_color_rgba"), index)); !rgba.empty())
        return rgba;

    const nlohmann::json* colors = find_array(config, "filament_color");
    if (colors == nullptr || index >= colors->size())
        return WHITE_RGBA;
    const nlohmann::json& value = (*colors)[index];
    if (value.is_string()) {
        const std::string rgba = normalize_rgba(value.get<std::string>());
        return rgba.empty() ? WHITE_RGBA : rgba;
    }
    if (value.is_number_unsigned() || value.is_number_integer()) {
        const std::uint64_t argb = (value.is_number_unsigned() ? value.get<std::uint64_t>() :
                                                                 static_cast<std::uint64_t>(value.get<std::int64_t>())) &
                                   0xffffffffULL;
        const std::uint64_t rgba = ((argb << 8) & 0xffffffffULL) | (argb >> 24);
        std::ostringstream  stream;
        stream << std::uppercase << std::setfill('0') << std::setw(8) << std::hex << rgba;
        return stream.str();
    }
    return WHITE_RGBA;
}

std::string display_name(const std::string& vendor, const std::string& type, const std::string& sub_type)
{
    if (sub_type == "Support")
        return (vendor.empty() ? std::string() : vendor + " ") + "Support For " + type;
    std::string name = vendor.empty() ? type : vendor + " " + type;
    if (!sub_type.empty())
        name += " " + sub_type;
    return name;
}

std::string nozzle_string(const nlohmann::json& value)
{
    double diameter = 0.0;
    if (value.is_number())
        diameter = value.get<double>();
    else if (value.is_string()) {
        try {
            diameter = std::stod(value.get<std::string>());
        } catch (...) {
            return {};
        }
    }
    if (!(diameter > 0.0) || diameter > 10.0)
        return {};
    std::ostringstream stream;
    stream << diameter;
    return stream.str();
}

std::string flow_string(const nlohmann::json& value)
{
    return value.is_string() && value.get<std::string>() == FLOW_HIGH_FLOW ? FLOW_HIGH_FLOW : FLOW_STANDARD;
}

// Toolhead number of a Klipper extruder object name: "extruder" is 0, "extruder3" is 3. -1 otherwise.
int extruder_index(const std::string& key)
{
    if (key == "extruder")
        return 0;
    if (key.size() <= 8 || key.size() > 12 || key.compare(0, 8, "extruder") != 0)
        return -1;
    if (!std::all_of(key.begin() + 8, key.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
        return -1;
    return std::stoi(key.substr(8));
}

// Nozzle diameter and flow type per toolhead from the extruder objects, then from print_task_config's
// own nozzle_diameters / nozzle_volume_types arrays where the firmware sends them.
void read_nozzles(const nlohmann::json& status, const nlohmann::json& config, std::map<int, std::pair<std::string, std::string>>& out)
{
    for (auto it = status.begin(); it != status.end(); ++it) {
        const int index = extruder_index(it.key());
        if (index < 0 || !it->is_object())
            continue;
        auto& entry = out[index];
        if (const auto nozzle = it->find("nozzle_diameter"); nozzle != it->end())
            entry.first = nozzle_string(*nozzle);
        if (const auto flow = it->find("nozzle_volume_type"); flow != it->end())
            entry.second = flow_string(*flow);
    }
    if (const nlohmann::json* values = find_array(config, "nozzle_diameters"); values != nullptr)
        for (size_t index = 0; index < values->size(); ++index)
            if (const std::string nozzle = nozzle_string((*values)[index]); !nozzle.empty())
                out[static_cast<int>(index)].first = nozzle;
    if (const nlohmann::json* values = find_array(config, "nozzle_volume_types"); values != nullptr)
        for (size_t index = 0; index < values->size(); ++index)
            if ((*values)[index].is_string())
                out[static_cast<int>(index)].second = flow_string((*values)[index]);
}

const nlohmann::json* find_status(const nlohmann::json& response)
{
    if (!response.is_object())
        return nullptr;
    if (const auto result = response.find("result"); result != response.end() && result->is_object()) {
        if (const auto status = result->find("status"); status != result->end() && status->is_object())
            return &*status;
        return nullptr;
    }
    if (const auto status = response.find("status"); status != response.end() && status->is_object())
        return &*status;
    return &response;
}

} // namespace

bool snapmaker_u1_has_print_task_config(const nlohmann::json& response)
{
    const nlohmann::json* status = find_status(response);
    if (status == nullptr)
        return false;
    const auto config = status->find("print_task_config");
    return config != status->end() && config->is_object() && !config->empty();
}

bool parse_snapmaker_u1_slots(const nlohmann::json& response, std::vector<SnapmakerU1Slot>& slots)
{
    slots.clear();
    const nlohmann::json* status = find_status(response);
    if (status == nullptr)
        return false;
    const auto config_it = status->find("print_task_config");
    if (config_it == status->end() || !config_it->is_object())
        return false;
    const nlohmann::json& config = *config_it;

    const nlohmann::json* types = find_array(config, "filament_type");
    if (types == nullptr)
        return false;
    const nlohmann::json* vendors      = find_array(config, "filament_vendor");
    const nlohmann::json* sub_types    = find_array(config, "filament_sub_type");
    const nlohmann::json* exists       = find_array(config, "filament_exist");
    const nlohmann::json* multi_colors = find_array(config, "filament_color_multi");

    size_t count = types->size();
    if (vendors != nullptr)
        count = std::max(count, vendors->size());
    if (exists != nullptr)
        count = std::max(count, exists->size());
    // The U1 has four toolheads; a longer array would be a firmware oddity, not more toolheads.
    count = std::min<size_t>(count, 16);

    std::map<int, std::pair<std::string, std::string>> nozzles;
    read_nozzles(*status, config, nozzles);

    std::vector<SnapmakerU1Slot> parsed;
    parsed.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        SnapmakerU1Slot slot;
        slot.index = static_cast<int>(index);

        const std::string vendor   = trim(array_string(vendors, index));
        const std::string type     = trim(array_string(types, index));
        const std::string sub_type = trim(array_string(sub_types, index));

        // A missing filament_exist entry counts as present, as in Snapmaker's parser. Type NONE is
        // empty whatever filament_exist says: the firmware reports exist=true with vendor and type
        // NONE for a toolhead it has no spool data for.
        const bool exist_reported = exists != nullptr && index < exists->size();
        const bool exist          = !exist_reported || ((*exists)[index].is_boolean() && (*exists)[index].get<bool>());
        slot.has_filament         = exist && !is_none(type);

        if (const auto it = nozzles.find(slot.index); it != nozzles.end()) {
            slot.nozzle_diameter = it->second.first;
            slot.flow_type       = it->second.second;
        }
        if (slot.flow_type.empty())
            slot.flow_type = FLOW_STANDARD;

        if (!slot.has_filament) {
            slot.display_name = "NONE";
            parsed.emplace_back(std::move(slot));
            continue;
        }

        slot.vendor       = is_none(vendor) ? std::string() : vendor;
        slot.type         = type;
        slot.sub_type     = is_none(sub_type) ? std::string() : sub_type;
        slot.display_name = display_name(slot.vendor, slot.type, slot.sub_type);
        slot.color        = slot_color(config, index);

        if (multi_colors != nullptr && index < multi_colors->size() && (*multi_colors)[index].is_object()) {
            const nlohmann::json& entry = (*multi_colors)[index];
            int alpha = 255;
            if (const auto a = entry.find("alpha"); a != entry.end() && a->is_number())
                alpha = static_cast<int>(std::clamp(a->get<double>(), 0.0, 255.0));
            std::ostringstream alpha_hex;
            alpha_hex << std::uppercase << std::setfill('0') << std::setw(2) << std::hex << alpha;

            if (const auto colors = entry.find("colors"); colors != entry.end() && colors->is_array()) {
                size_t limit = colors->size();
                if (const auto nums = entry.find("nums"); nums != entry.end() && nums->is_number_integer())
                    limit = std::min(limit, static_cast<size_t>(std::max(nums->get<int>(), 0)));
                for (size_t c = 0; c < limit; ++c) {
                    if (!(*colors)[c].is_string())
                        continue;
                    std::string value = trim((*colors)[c].get<std::string>());
                    if (value.size() == 6 || (value.size() == 7 && value[0] == '#'))
                        value += alpha_hex.str();
                    if (const std::string rgba = normalize_rgba(value); !rgba.empty())
                        slot.colors.push_back(rgba);
                }
            }
            if (slot.colors.size() > 1)
                if (const auto mode = entry.find("mode"); mode != entry.end() && mode->is_number_integer())
                    // Mode 0 is a co-extruded spool (segments); other modes are gradients.
                    slot.colors_gradient = mode->get<std::int64_t>() != 0;
        }
        if (slot.colors.size() <= 1)
            slot.colors = {slot.color};

        parsed.emplace_back(std::move(slot));
    }

    slots = std::move(parsed);
    return true;
}

bool parse_snapmaker_u1_slots(const std::string& response_body, std::vector<SnapmakerU1Slot>& slots)
{
    slots.clear();
    const nlohmann::json json = nlohmann::json::parse(response_body, nullptr, false, true);
    if (json.is_discarded())
        return false;
    return parse_snapmaker_u1_slots(json, slots);
}

} // namespace Slic3r
