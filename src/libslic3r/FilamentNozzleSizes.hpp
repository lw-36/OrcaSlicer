#pragma once

#include <string>
#include <vector>

namespace Slic3r {

class DynamicPrintConfig;

// The nozzle diameter a filament preset is made for: the only one its compatible_printers_condition asks for, else the
// one at the end of its name ("Generic PLA @COREONEINDX HF0.6"). 0 when neither names one.
double filament_preset_nozzle_diameter(const std::string &name, const std::string &compatible_printers_condition);

// The preset name without that ending: "Generic PLA @COREONEINDX". Presets that differ only in the nozzle share it.
std::string filament_name_without_nozzle(const std::string &name);

struct FilamentForNozzle
{
    const DynamicPrintConfig *config;
    double                    nozzle_diameter; // what its columns for any size are for
};

// Adds the columns of `others` to a single filament's config, whose own columns for any size become ones for
// nozzle_diameter (0: they stay for any size). A variant and size already present keeps its values. The 0.4 mm columns
// come first, because versions that do not know sizes read the first column. The config becomes compatible with the
// printers of every preset.
// Returns the settings that have one value for all columns and differ in `others`; the config's own value stays.
std::vector<std::string> combine_filaments_for_nozzles(DynamicPrintConfig &config, double nozzle_diameter, const std::vector<FilamentForNozzle> &others);

} // namespace Slic3r
