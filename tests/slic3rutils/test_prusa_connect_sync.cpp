#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "libslic3r/Config.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "slic3r/Utils/PrusaConnectSync.hpp"

using namespace Slic3r;

namespace {

struct FilamentTestCollection : public PresetCollection
{
    FilamentTestCollection()
        : PresetCollection(Preset::TYPE_FILAMENT, Preset::filament_options(),
                           static_cast<const PrintRegionConfig &>(FullPrintConfig::defaults()))
    {
        add("Generic PLA @INDX", "PLA", "Generic");
        add("Generic PLA Silk @INDX", "PLA", "Generic");
        add("Prusament PLA @INDX", "PLA", "Prusa Polymers");
        add("Generic PETG @INDX", "PETG", "Generic");
        add("Hidden ASA @INDX", "ASA", "Generic");
        for (auto it = begin(); it != end(); ++it) {
            it->is_visible    = it->name != "Hidden ASA @INDX";
            it->is_compatible = true;
        }
    }

private:
    void add(const char *name, const char *type, const char *vendor)
    {
        DynamicPrintConfig config(default_preset().config);
        config.option<ConfigOptionStrings>("filament_type", true)->values   = {type};
        config.option<ConfigOptionStrings>("filament_vendor", true)->values = {vendor};
        load_preset(std::string(), name, config, /*select=*/false);
    }
};

PrusaConnectTool loaded(const std::string &material, const std::string &brand = {})
{
    PrusaConnectTool tool;
    tool.material = material;
    tool.brand    = brand;
    return tool;
}

} // namespace

TEST_CASE("Prusa Connect tools are read with their nozzle and filament", "[PrusaConnectSync]")
{
    const auto printers = parse_prusa_connect_printers(nlohmann::json::parse(R"([
        {"name": "INDX", "tools": [
            {"nozzle_diameter": 0.4, "hardened": true, "high_flow": true, "material": "---"},
            {"nozzle_diameter": 0.6, "hardened": false, "high_flow": false, "material": "FLEX", "brand": "Prusament", "colour": "#008fbeff"},
            null,
            {"nozzle_diameter": "0.4", "material": 5, "colour": "#12"}]},
        {"name": "No tools", "tools": []},
        7])"));

    REQUIRE(printers.size() == 1);
    CHECK(printers[0].name == "INDX");
    const auto &tools = printers[0].tools;
    REQUIRE(tools.size() == 4);
    CHECK(tools[0].nozzle_diameter == Catch::Approx(0.4));
    CHECK(tools[0].material.empty());
    CHECK(tools[1].nozzle_diameter == Catch::Approx(0.6));
    CHECK_FALSE(tools[1].hardened);
    CHECK(tools[0].high_flow == true);
    CHECK(tools[1].high_flow == false);
    CHECK(tools[1].material == "TPU");
    CHECK(tools[1].brand == "Prusament");
    CHECK(tools[1].colour == "#008FBE");
    CHECK(tools[2].nozzle_diameter == 0.);
    CHECK(tools[3].nozzle_diameter == 0.);
    CHECK_FALSE(tools[3].high_flow.has_value());
    CHECK(tools[3].material.empty());
    CHECK(tools[3].colour.empty());
    CHECK(parse_prusa_connect_printers(nlohmann::json::object()).empty());
}

TEST_CASE("A Prusa Connect filament is matched to a preset", "[PrusaConnectSync]")
{
    const FilamentTestCollection filaments;
    // Another material than the slot's: the plain generic preset.
    CHECK(match_prusa_connect_filament(filaments, loaded("PLA"), "Generic PETG @INDX") == "Generic PLA @INDX");
    // The slot's preset is of the material already.
    CHECK(match_prusa_connect_filament(filaments, loaded("PLA"), "Generic PLA Silk @INDX") == "Generic PLA Silk @INDX");
    // A known brand comes before the slot's preset, an unknown one does not.
    CHECK(match_prusa_connect_filament(filaments, loaded("PLA", "Prusament"), "Generic PLA @INDX") == "Prusament PLA @INDX");
    CHECK(match_prusa_connect_filament(filaments, loaded("PETG", "Acme"), "Generic PLA @INDX") == "Generic PETG @INDX");
    // Nothing loaded, and no visible preset.
    CHECK(match_prusa_connect_filament(filaments, loaded(""), "Generic PLA @INDX").empty());
    CHECK(match_prusa_connect_filament(filaments, loaded("ASA"), "Generic PLA @INDX").empty());
}

TEST_CASE("Layer height limits follow the nozzle", "[PrusaConnectSync]")
{
    CHECK(prusa_layer_height_limits(0.4).first == Catch::Approx(0.07));
    CHECK(prusa_layer_height_limits(0.4).second == Catch::Approx(0.3));
    CHECK(prusa_layer_height_limits(0.6).second == Catch::Approx(0.4));
    // A size without a profile takes the next smaller one's, the smallest where there is none.
    CHECK(prusa_layer_height_limits(0.7).second == Catch::Approx(0.4));
    CHECK(prusa_layer_height_limits(0.1).second == Catch::Approx(0.15));
}
