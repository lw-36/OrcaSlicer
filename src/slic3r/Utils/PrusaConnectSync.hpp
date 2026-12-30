#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace Slic3r {

class PresetCollection;

// The nozzles and filaments a multi-tool Prusa printer reports to Prusa Connect.
struct PrusaConnectTool
{
    double              nozzle_diameter = 0.; // 0: not reported
    bool                hardened        = true;
    std::optional<bool> high_flow;            // empty: not reported
    std::string         material; // "PLA"; empty: nothing loaded
    std::string         brand;    // empty unless a certain filament is assigned to the tool
    std::string         colour;   // "#RRGGBB", or empty
};

struct PrusaConnectPrinter
{
    std::string                   name;
    std::vector<PrusaConnectTool> tools; // tool 1 first
};

// Reads the printers the script in the Prusa Connect page picked (PrinterWebViewHandler.cpp). Skips those without tools.
std::vector<PrusaConnectPrinter> parse_prusa_connect_printers(const nlohmann::json& printers);

// The name of the visible, compatible filament preset for the tool's filament, or empty when there is none. `current`,
// the slot's preset, stays when it is of the tool's material, and of its brand unless no preset is.
std::string match_prusa_connect_filament(const PresetCollection& filaments, const PrusaConnectTool& tool, const std::string& current);

// The layer height limits {min, max} of Prusa's CORE One profiles for the nozzle; those of the next smaller one for a
// size they lack.
std::pair<double, double> prusa_layer_height_limits(double nozzle_diameter);

} // namespace Slic3r
