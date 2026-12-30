#ifdef _WIN32
// Keep this first: boost/regex needs the Win32 types declared already.
#include <Windows.h>
#endif

#include "FilamentNozzleSizes.hpp"

#include "Config.hpp"
#include "LocalesUtils.hpp"
#include "PrintConfig.hpp"
#include "libslic3r.h"

#include <boost/regex.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace Slic3r {

// "@<printer> HF0.6", "@<printer> 0.6 nozzle": the size is a word of its own, so "@MK3.5" has none.
static const boost::regex &nozzle_in_name()
{
    static const boost::regex re(R"((.*@.*?\S)\s+(?:HF\s*)?([01]\.\d+)(?:\s*mm)?(?:\s*nozzle)?\s*)");
    return re;
}

double filament_preset_nozzle_diameter(const std::string &name, const std::string &compatible_printers_condition)
{
    static const boost::regex asked_for(R"(nozzle_diameter\[\d+\]\s*==\s*(\d*\.?\d+))");
    std::set<double>          diameters;
    for (boost::sregex_iterator it(compatible_printers_condition.begin(), compatible_printers_condition.end(), asked_for), end; it != end; ++it)
        diameters.insert(string_to_double_decimal_point((*it)[1].str()));
    if (diameters.size() == 1)
        return *diameters.begin();
    boost::smatch match;
    return boost::regex_match(name, match, nozzle_in_name()) ? string_to_double_decimal_point(match[2].str()) : 0.;
}

std::string filament_name_without_nozzle(const std::string &name)
{
    boost::smatch match;
    return boost::regex_match(name, match, nozzle_in_name()) ? match[1].str() : name;
}

// The condition without a trailing "and (nozzle_diameter[0]==0.6 or nozzle_diameter[1]==0.6 ...)".
static std::string condition_without_nozzle(const std::string &condition)
{
    static const boost::regex clause(R"(\s*\band\s*\(\s*nozzle_diameter\[\d+\]\s*==\s*[\d.]+(?:\s*or\s+nozzle_diameter\[\d+\]\s*==\s*[\d.]+)*\s*\)\s*$)");
    return boost::regex_replace(condition, clause, "");
}

// Makes the config compatible with the printers of every preset. False when that cannot be expressed: a list of
// printers has priority over a condition, so presets using one of each keep the config's own.
static bool combine_compatible_printers(DynamicPrintConfig &config, const std::vector<FilamentForNozzle> &others)
{
    auto printers_of = [](const DynamicPrintConfig &filament) {
        const auto *printers = filament.option<ConfigOptionStrings>("compatible_printers");
        return printers ? printers->values : std::vector<std::string>();
    };
    auto condition_of = [](const DynamicPrintConfig &filament) {
        const auto *condition = filament.option<ConfigOptionString>("compatible_printers_condition");
        return condition ? condition->value : std::string();
    };

    std::vector<std::string> printers = printers_of(config);
    const bool               has_list = !printers.empty();
    for (const FilamentForNozzle &other : others) {
        const std::vector<std::string> added = printers_of(*other.config);
        if (added.empty() == has_list)
            return false;
        for (const std::string &printer : added)
            if (std::find(printers.begin(), printers.end(), printer) == printers.end())
                printers.push_back(printer);
    }
    if (has_list) {
        config.option<ConfigOptionStrings>("compatible_printers", true)->values = printers;
        return true;
    }

    std::vector<std::string> conditions{condition_of(config)};
    for (const FilamentForNozzle &other : others)
        conditions.push_back(condition_of(*other.config));
    // Without the nozzle the preset also fits a printer whose nozzles are of other sizes, as the column search does.
    std::set<std::string> without_nozzle;
    for (const std::string &condition : conditions)
        without_nozzle.insert(condition_without_nozzle(condition));
    std::string combined;
    if (without_nozzle.size() == 1)
        combined = *without_nozzle.begin();
    else if (std::find(conditions.begin(), conditions.end(), std::string()) == conditions.end())
        for (const std::string &condition : std::set<std::string>(conditions.begin(), conditions.end()))
            combined += (combined.empty() ? "(" : " or (") + condition + ")";
    config.option<ConfigOptionString>("compatible_printers_condition", true)->value = combined;
    return true;
}

std::vector<std::string> combine_filaments_for_nozzles(DynamicPrintConfig &config, double nozzle_diameter, const std::vector<FilamentForNozzle> &others)
{
    struct Column
    {
        const DynamicPrintConfig *config;
        size_t                    index;
        std::string               variant;
        double                    diameter;
    };
    const DynamicPrintConfig own = config;
    std::vector<Column>      columns;
    auto add_columns = [&columns](const DynamicPrintConfig &filament, double diameter) {
        const auto *variants = filament.option<ConfigOptionStrings>("filament_extruder_variant");
        if (variants == nullptr)
            return;
        const std::vector<double> diameters = filament.filament_column_diameters();
        for (size_t i = 0; i < variants->size(); ++i) {
            const Column column{&filament, i, variants->values[i], diameters[i] > 0. ? diameters[i] : diameter};
            if (std::none_of(columns.begin(), columns.end(), [&column](const Column &present) {
                    return present.variant == column.variant && std::abs(present.diameter - column.diameter) < EPSILON;
                }))
                columns.push_back(column);
        }
    };
    add_columns(own, nozzle_diameter);
    if (columns.empty())
        return {};
    for (const FilamentForNozzle &other : others)
        add_columns(*other.config, other.nozzle_diameter);
    std::stable_sort(columns.begin(), columns.end(), [](const Column &a, const Column &b) {
        auto rank = [](const Column &column) { return std::make_tuple(std::abs(column.diameter - 0.4) > EPSILON, column.diameter); };
        return rank(a) < rank(b);
    });

    for (const std::string &key : filament_options_with_variant) {
        auto *values = dynamic_cast<ConfigOptionVectorBase *>(config.option(key));
        if (values == nullptr || values->empty())
            continue;
        const std::unique_ptr<ConfigOption> fallback(values->clone());
        values->resize(columns.size(), fallback.get());
        for (size_t i = 0; i < columns.size(); ++i) {
            const auto *source = dynamic_cast<const ConfigOptionVectorBase *>(columns[i].config->option(key));
            const bool  usable = source != nullptr && !source->empty() && source->type() == values->type();
            values->set_at(usable ? source : fallback.get(), i, usable ? columns[i].index : 0);
        }
    }
    auto &diameters = config.option<ConfigOptionFloats>("filament_extruder_diameter", true)->values;
    diameters.clear();
    for (const Column &column : columns)
        diameters.push_back(column.diameter);

    std::vector<std::string> kept;
    if (!combine_compatible_printers(config, others))
        kept.emplace_back("compatible_printers");
    // What names a preset, or is combined above.
    static const std::set<std::string> not_compared{"filament_settings_id", "filament_ids", "filament_self_index", "inherits",
                                                    "compatible_printers", "compatible_printers_condition"};
    for (const std::string &key : own.keys()) {
        if (filament_options_with_variant.count(key) != 0 || not_compared.count(key) != 0)
            continue;
        const std::string value = own.opt_serialize(key);
        if (std::any_of(others.begin(), others.end(), [&](const FilamentForNozzle &other) {
                return other.config->has(key) && other.config->opt_serialize(key) != value;
            }))
            kept.push_back(key);
    }
    return kept;
}

} // namespace Slic3r
