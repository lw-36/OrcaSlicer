#include "PrusaConnectSync.hpp"

#include "libslic3r/Config.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/libslic3r.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <nlohmann/json.hpp>

namespace Slic3r {

namespace {

// A field of another type than expected counts as missing.
std::string string_field(const nlohmann::json& node, const char* key)
{
    const auto it = node.find(key);
    return it != node.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool bool_field(const nlohmann::json& node, const char* key, bool missing)
{
    const auto it = node.find(key);
    return it != node.end() && it->is_boolean() ? it->get<bool>() : missing;
}

// "#rrggbbaa" to "#RRGGBB", or empty.
std::string rgb_colour(const std::string& rgba)
{
    if (rgba.size() < 7 || rgba.front() != '#' ||
        !std::all_of(rgba.begin() + 1, rgba.begin() + 7, [](unsigned char c) { return std::isxdigit(c) != 0; }))
        return {};
    return boost::to_upper_copy(rgba.substr(0, 7));
}

// The firmware's name for a material to Orca's filament_type. An empty tool reports "---".
std::string filament_type(std::string material)
{
    boost::trim(material);
    boost::to_upper(material);
    if (material == "---")
        return {};
    return material == "FLEX" ? "TPU" : material;
}

} // namespace

std::vector<PrusaConnectPrinter> parse_prusa_connect_printers(const nlohmann::json& printers)
{
    std::vector<PrusaConnectPrinter> result;
    if (!printers.is_array())
        return result;
    for (const nlohmann::json& node : printers) {
        if (!node.is_object() || !node.contains("tools") || !node["tools"].is_array() || node["tools"].empty())
            continue;
        PrusaConnectPrinter printer;
        printer.name = string_field(node, "name");
        for (const nlohmann::json& tool_node : node["tools"]) {
            PrusaConnectTool tool;
            if (tool_node.is_object()) {
                if (const auto it = tool_node.find("nozzle_diameter"); it != tool_node.end() && it->is_number())
                    tool.nozzle_diameter = std::max(0., it->get<double>());
                tool.hardened  = bool_field(tool_node, "hardened", true);
                if (const auto it = tool_node.find("high_flow"); it != tool_node.end() && it->is_boolean())
                    tool.high_flow = it->get<bool>();
                tool.material  = filament_type(string_field(tool_node, "material"));
                tool.brand     = string_field(tool_node, "brand");
                tool.colour    = rgb_colour(string_field(tool_node, "colour"));
            }
            printer.tools.push_back(std::move(tool));
        }
        result.push_back(std::move(printer));
    }
    return result;
}

std::string match_prusa_connect_filament(const PresetCollection& filaments, const PrusaConnectTool& tool, const std::string& current)
{
    if (tool.material.empty())
        return {};

    // Lower is better: the brand, the slot's own preset, a generic one, then the plainest name ("Generic PLA" before
    // "Generic PLA Silk").
    using Rank = std::tuple<bool, bool, bool, std::size_t, std::string>;
    Rank        best;
    std::string best_name;
    for (const Preset& preset : filaments.get_presets()) {
        if (preset.is_default || !preset.is_visible || !preset.is_compatible ||
            !boost::iequals(preset.config.opt_string("filament_type", 0u), tool.material))
            continue;
        const std::string vendor = preset.config.opt_string("filament_vendor", 0u);
        // Prusament's vendor is "Prusa Polymers", so the preset's name counts too.
        const bool brand = !tool.brand.empty() && (boost::icontains(preset.name, tool.brand) || boost::iequals(vendor, tool.brand));
        const std::string plain_name = preset.name.substr(0, preset.name.find('@'));
        Rank rank{!tool.brand.empty() && !brand, preset.name != current, !boost::iequals(vendor, "Generic"), plain_name.size(), preset.name};
        if (best_name.empty() || rank < best) {
            best      = std::move(rank);
            best_name = preset.name;
        }
    }
    return best_name;
}

std::pair<double, double> prusa_layer_height_limits(double nozzle_diameter)
{
    struct Limits { double diameter, min, max; };
    static constexpr Limits limits[] = {{0.25, 0.05, 0.15}, {0.3, 0.05, 0.22}, {0.4, 0.07, 0.3},
                                        {0.5, 0.07, 0.32},  {0.6, 0.15, 0.4},  {0.8, 0.2, 0.6}};
    const Limits* found = &limits[0];
    for (const Limits& entry : limits)
        if (entry.diameter <= nozzle_diameter + EPSILON)
            found = &entry;
    return {found->min, found->max};
}

} // namespace Slic3r
