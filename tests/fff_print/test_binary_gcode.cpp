#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "libslic3r/Exception.hpp"
#include "libslic3r/GCode/BinaryGCode.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PrintConfig.hpp"

#include "test_helpers.hpp"
#include "test_utils.hpp"

#include <LibBGCode/binarize/binarize.hpp>
#include <LibBGCode/core/core.hpp>

#include <boost/filesystem/operations.hpp>
#include <boost/nowide/cstdio.hpp>
#include <boost/nowide/fstream.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace Slic3r;
using bgcode::core::EBlockType;
using bgcode::core::EResult;

namespace {

using Metadata = std::map<std::string, std::string>;

struct DecodedGCode
{
    Metadata                                      file, printer, print, slicer;
    std::vector<bgcode::binarize::ThumbnailBlock> thumbnails;
    std::string                                   gcode;
};

void write_text(const std::string &path, const std::string &text)
{
    boost::nowide::ofstream(path, std::ios::binary) << text;
}

std::string read_bytes(const std::string &path)
{
    boost::nowide::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}

DecodedGCode decode(const std::string &path)
{
    const std::unique_ptr<FILE, int (*)(FILE *)> owner(boost::nowide::fopen(path.c_str(), "rb"), &std::fclose);
    REQUIRE(owner);
    FILE &file = *owner;

    // The checksums and the order of the blocks.
    std::array<std::byte, 4096> buffer;
    REQUIRE(bgcode::core::is_valid_binary_gcode(file, true, buffer.data(), buffer.size()) == EResult::Success);

    const auto             size = long(boost::filesystem::file_size(path));
    DecodedGCode           decoded;
    bgcode::core::FileHeader header;
    std::rewind(&file);
    REQUIRE(bgcode::core::read_header(file, header, nullptr) == EResult::Success);
    while (std::ftell(&file) < size) {
        bgcode::core::BlockHeader block;
        REQUIRE(bgcode::core::read_next_block_header(file, header, block) == EResult::Success);
        auto read = [&](auto data) {
            REQUIRE(data.read_data(file, header, block) == EResult::Success);
            return data;
        };
        auto read_metadata = [&](auto data) {
            const auto pairs = read(data).raw_data;
            return Metadata(pairs.begin(), pairs.end());
        };
        switch (EBlockType(block.type)) {
        case EBlockType::FileMetadata: decoded.file = read_metadata(bgcode::binarize::FileMetadataBlock()); break;
        case EBlockType::PrinterMetadata: decoded.printer = read_metadata(bgcode::binarize::PrinterMetadataBlock()); break;
        case EBlockType::PrintMetadata: decoded.print = read_metadata(bgcode::binarize::PrintMetadataBlock()); break;
        case EBlockType::SlicerMetadata: decoded.slicer = read_metadata(bgcode::binarize::SlicerMetadataBlock()); break;
        case EBlockType::Thumbnail: decoded.thumbnails.push_back(read(bgcode::binarize::ThumbnailBlock())); break;
        case EBlockType::GCode: decoded.gcode += read(bgcode::binarize::GCodeBlock()).raw_data; break;
        }
    }
    return decoded;
}

// The commands of the G-code without comments and spaces, which the encoding does not keep.
std::vector<std::string> commands(const std::string &gcode)
{
    std::vector<std::string> result;
    std::istringstream       in(gcode);
    for (std::string line; std::getline(in, line);) {
        line.erase(std::min(line.find(';'), line.size()));
        line.erase(std::remove_if(line.begin(), line.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r'; }), line.end());
        if (!line.empty())
            result.push_back(line);
    }
    return result;
}

} // namespace

TEST_CASE("Binary G-code holds the commands and metadata of the sliced G-code", "[BinaryGCode]")
{
    // Without the config block the format's slicer metadata has nothing to hold, and the export still has to work.
    const bool         skip_config_block = GENERATE(false, true);
    DynamicPrintConfig config            = DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({ { "gcode_flavor", "marlin2" },
                                    { "layer_height", 0.2 },
                                    { "filament_type", "PETG" },
                                    { "filament_colour", "#FF8000" },
                                    { "sparse_infill_density", "15%" },
                                    { "gcode_skip_config_block", skip_config_block } });
    Print print;
    Model model;
    Test::init_print({ Test::cube(20) }, print, model, config);
    const std::string gcode = Test::gcode(print);

    ScopedTemporaryFile text(".gcode"), binary(".bgcode");
    write_text(text.string(), gcode);
    export_binary_gcode(text.string(), binary.string(), print.full_print_config());
    const DecodedGCode decoded = decode(binary.string());

    REQUIRE_FALSE(commands(gcode).empty());
    CHECK(commands(decoded.gcode) == commands(gcode));
    CHECK(boost::filesystem::file_size(binary.path()) < boost::filesystem::file_size(text.path()));

    CHECK(decoded.file.count("Producer") == 1);
    CHECK(decoded.printer.at("filament_type") == "PETG");
    CHECK(decoded.printer.at("extruder_colour") == "#FF8000");
    CHECK(decoded.printer.at("fill_density") == "15%");
    for (const char *key : { "filament used [mm]", "estimated printing time (normal mode)" }) {
        CAPTURE(key);
        CHECK(decoded.printer.count(key) == 1);
        CHECK(decoded.print.count(key) == 1);
    }
    CHECK(decoded.slicer.count("sparse_infill_density") == (skip_config_block ? 0u : 1u));
    CHECK(decoded.gcode.find("CONFIG_BLOCK_START") == std::string::npos);
}

TEST_CASE("Binary G-code holds the thumbnails as images", "[BinaryGCode]")
{
    ScopedTemporaryFile text(".gcode"), binary(".bgcode");
    // "aGVsbG8=" is "hello" in base64, split over two lines as long images are.
    write_text(text.string(), "; THUMBNAIL_BLOCK_START\n\n;\n; thumbnail_QOI begin 16x24 8\n; aGVs\n; bG8=\n; thumbnail_QOI end\n"
                              "; THUMBNAIL_BLOCK_END\n\nG28\n");
    export_binary_gcode(text.string(), binary.string(), DynamicPrintConfig::full_print_config());
    const DecodedGCode decoded = decode(binary.string());

    REQUIRE(decoded.thumbnails.size() == 1);
    const auto &thumbnail = decoded.thumbnails.front();
    CHECK(thumbnail.params.format == uint16_t(bgcode::core::EThumbnailFormat::QOI));
    CHECK(thumbnail.params.width == 16);
    CHECK(thumbnail.params.height == 24);
    CHECK(std::string(reinterpret_cast<const char *>(thumbnail.data.data()), thumbnail.data.size()) == "hello");
    CHECK(decoded.gcode.find("thumbnail") == std::string::npos);
    CHECK(commands(decoded.gcode) == std::vector<std::string>{ "G28" });
}

TEST_CASE("G-code a script already made binary is exported unchanged", "[BinaryGCode]")
{
    ScopedTemporaryFile      text(".gcode"), binary(".bgcode"), again(".bgcode");
    const DynamicPrintConfig config = DynamicPrintConfig::full_print_config();
    write_text(text.string(), "G28\nG1 X10 Y10 F3000\n");
    export_binary_gcode(text.string(), binary.string(), config);
    export_binary_gcode(binary.string(), again.string(), config);

    CHECK(read_bytes(again.string()) == read_bytes(binary.string()));
}

TEST_CASE("A failed binary G-code export leaves no file", "[BinaryGCode]")
{
    ScopedTemporaryFile text(".gcode"), binary(".bgcode");
    // 0xFF cannot be encoded.
    write_text(text.string(), "G28\nM117 \xff\n");
    CHECK_THROWS_AS(export_binary_gcode(text.string(), binary.string(), DynamicPrintConfig::full_print_config()), ExportError);
    CHECK_FALSE(boost::filesystem::exists(binary.path()));
}
