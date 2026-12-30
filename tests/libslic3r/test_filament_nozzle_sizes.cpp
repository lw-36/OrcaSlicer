#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "libslic3r/FilamentNozzleSizes.hpp"
#include "libslic3r/PlaceholderParser.hpp"
#include "libslic3r/PrintConfig.hpp"

#include <string>
#include <vector>

using namespace Slic3r;
using Catch::Matchers::WithinAbs;

namespace {

std::string indx_condition(const std::string &size)
{
    return "printer_model=~/Prusa CORE One INDX (4T|8T)/ and (nozzle_diameter[0]==" + size + " or nozzle_diameter[1]==" + size + ")";
}

DynamicPrintConfig make_filament(const std::string &size, const std::string &temperature, const std::string &layer_time)
{
    DynamicPrintConfig config;
    config.set_key_value("filament_extruder_variant", new ConfigOptionStrings({"Direct Drive High Flow"}));
    config.set_key_value("filament_extruder_diameter", new ConfigOptionFloats({0.}));
    config.set_key_value("compatible_printers", new ConfigOptionStrings());
    config.set_key_value("compatible_printers_condition", new ConfigOptionString(indx_condition(size)));
    config.set_key_value("filament_settings_id", new ConfigOptionStrings({"PLA " + size}));
    config.set_key_value("filament_cost", new ConfigOptionFloats({20.}));
    config.set_deserialize_strict("nozzle_temperature", temperature);
    config.set_deserialize_strict("slow_down_layer_time", layer_time);
    return config;
}

bool fits(const std::string &condition, const std::string &model, const std::vector<double> &nozzles)
{
    DynamicPrintConfig printer;
    printer.set_key_value("printer_model", new ConfigOptionString(model));
    printer.set_key_value("nozzle_diameter", new ConfigOptionFloats(nozzles));
    return PlaceholderParser::evaluate_boolean_expression(condition, printer);
}

} // namespace

TEST_CASE("The nozzle size of a filament preset is read from its condition or its name", "[FilamentNozzleSizes]")
{
    CHECK_THAT(filament_preset_nozzle_diameter("My PLA", indx_condition("0.25")), WithinAbs(0.25, 1e-9));
    CHECK_THAT(filament_preset_nozzle_diameter("Generic PLA @COREONEINDX HF0.6", ""), WithinAbs(0.6, 1e-9));
    CHECK_THAT(filament_preset_nozzle_diameter("Generic PLA @BBL A1 0.2 nozzle", ""), WithinAbs(0.2, 1e-9));
    // two sizes in the condition say no more than none
    CHECK_THAT(filament_preset_nozzle_diameter("Generic PLA @X", "nozzle_diameter[0]==0.4 or nozzle_diameter[0]==0.6"), WithinAbs(0., 1e-9));
    CHECK_THAT(filament_preset_nozzle_diameter("Prusament PLA @MK3.5", ""), WithinAbs(0., 1e-9));

    CHECK(filament_name_without_nozzle("Generic PLA @COREONEINDX HF0.6") == "Generic PLA @COREONEINDX");
    CHECK(filament_name_without_nozzle("Generic PLA @COREONEINDX 0.25") == "Generic PLA @COREONEINDX");
    CHECK(filament_name_without_nozzle("Generic PLA @BBL A1 0.2 nozzle") == "Generic PLA @BBL A1");
    CHECK(filament_name_without_nozzle("Prusament PLA @MK3.5") == "Prusament PLA @MK3.5");
}

TEST_CASE("Filaments for several nozzle sizes combine into one that keeps each size's values", "[FilamentNozzleSizes]")
{
    const DynamicPrintConfig pla_025 = make_filament("0.25", "210", "5");
    const DynamicPrintConfig pla_04  = make_filament("0.4", "215", "10");
    DynamicPrintConfig       pla_08  = make_filament("0.8", "230", "19");
    pla_08.set_deserialize_strict("filament_cost", "25");

    // Whichever preset is the base, 0.4 mm comes first.
    const bool         base_is_04 = GENERATE(true, false);
    DynamicPrintConfig combined   = base_is_04 ? pla_04 : pla_025;
    const std::vector<std::string> kept = combine_filaments_for_nozzles(
        combined, base_is_04 ? 0.4 : 0.25, {base_is_04 ? FilamentForNozzle{&pla_025, 0.25} : FilamentForNozzle{&pla_04, 0.4}, {&pla_08, 0.8}});

    CHECK(combined.filament_column_diameters() == std::vector<double>{0.4, 0.25, 0.8});
    CHECK(combined.option<ConfigOptionStrings>("filament_extruder_variant")->values == std::vector<std::string>(3, "Direct Drive High Flow"));
    CHECK(combined.opt_serialize("nozzle_temperature") == "215,210,230");
    CHECK(combined.opt_serialize("slow_down_layer_time") == "10,5,19");
    CHECK(combined.opt_serialize("filament_cost") == "20");
    CHECK(kept == std::vector<std::string>{"filament_cost"});

    const std::string condition = combined.opt_string("compatible_printers_condition");
    CHECK(fits(condition, "Prusa CORE One INDX 4T", {0.4, 0.4}));
    CHECK(fits(condition, "Prusa CORE One INDX 8T", {0.6, 0.6}));
    CHECK_FALSE(fits(condition, "Prusa MK4S", {0.4}));
}

TEST_CASE("Combining filaments keeps the values of a size that is already there", "[FilamentNozzleSizes]")
{
    DynamicPrintConfig       combined = make_filament("0.4", "215", "10");
    const DynamicPrintConfig pla_06   = make_filament("0.6", "225", "15");
    combine_filaments_for_nozzles(combined, 0.4, {{&pla_06, 0.6}});

    const DynamicPrintConfig other_06 = make_filament("0.6", "240", "1");
    const DynamicPrintConfig pla_08   = make_filament("0.8", "230", "19");
    combine_filaments_for_nozzles(combined, 0., {{&other_06, 0.6}, {&pla_08, 0.8}});
    CHECK(combined.filament_column_diameters() == std::vector<double>{0.4, 0.6, 0.8});
    CHECK(combined.opt_serialize("nozzle_temperature") == "215,225,230");
}

TEST_CASE("A combined filament fits the printers of every preset", "[FilamentNozzleSizes]")
{
    DynamicPrintConfig base  = make_filament("0.4", "215", "10");
    DynamicPrintConfig other = make_filament("0.6", "225", "15");

    SECTION("lists of printers are joined") {
        base.set_key_value("compatible_printers", new ConfigOptionStrings({"P 0.4", "Q"}));
        other.set_key_value("compatible_printers", new ConfigOptionStrings({"Q", "P 0.6"}));
        CHECK(combine_filaments_for_nozzles(base, 0.4, {{&other, 0.6}}).empty());
        CHECK(base.option<ConfigOptionStrings>("compatible_printers")->values == std::vector<std::string>{"P 0.4", "Q", "P 0.6"});
    }
    SECTION("conditions for different printers are alternatives") {
        other.set_key_value("compatible_printers_condition", new ConfigOptionString("printer_model==\"Q\""));
        CHECK(combine_filaments_for_nozzles(base, 0.4, {{&other, 0.6}}).empty());
        const std::string condition = base.opt_string("compatible_printers_condition");
        CHECK(fits(condition, "Q", {0.6, 0.6}));
        CHECK(fits(condition, "Prusa CORE One INDX 4T", {0.4, 0.6}));
        CHECK_FALSE(fits(condition, "R", {0.4, 0.4}));
    }
    SECTION("a list and a condition cannot be joined, which is reported") {
        base.set_key_value("compatible_printers", new ConfigOptionStrings({"P 0.4"}));
        CHECK(combine_filaments_for_nozzles(base, 0.4, {{&other, 0.6}}) == std::vector<std::string>{"compatible_printers"});
        CHECK(base.option<ConfigOptionStrings>("compatible_printers")->values == std::vector<std::string>{"P 0.4"});
    }
}
