#pragma once

#include <string>

namespace Slic3r {

class ConfigBase;

// Writes the plain text G-code file at `gcode_path` to `binary_path` in Prusa's binary G-code format (.bgcode).
// The thumbnails, the config block and the print statistics move from comments into the blocks the format has
// for them. `config` is the full print config the G-code was sliced with, for the metadata printers show.
// A file that already is binary G-code, as a post-processing script may leave it, is copied unchanged.
// Throws ExportError, and leaves no file at `binary_path`, when the G-code cannot be converted or written.
void export_binary_gcode(const std::string &gcode_path, const std::string &binary_path, const ConfigBase &config);

} // namespace Slic3r
