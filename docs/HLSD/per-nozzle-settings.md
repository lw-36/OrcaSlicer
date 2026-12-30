# Per-nozzle settings — High Level Design

## Purpose and scope

On printers with several extruders, or with extruders that take different
nozzles, some settings must differ per nozzle: speeds and accelerations depend
on the nozzle's flow, retraction on the drive, and a filament's flow ratio or
temperature on both. These settings are stored once per *nozzle variant* instead
of once per preset. This document covers how the variants are stored, how a
value is found for an extruder, how the settings tabs edit them, and how the copy
button moves values between extruders or variants.

## Variants and columns

A variant is the pair of an extruder type and a nozzle volume type, written as
one string such as "Direct Drive Standard" or "Direct Drive High Flow". The
printer's `extruder_variant_list` holds, per extruder, the comma-separated
variants that extruder can take. Which one is in use comes from the project's
`nozzle_volume_type`, one entry per extruder, set in the sidebar. A Hybrid
extruder carries both Standard and High Flow nozzles, and each filament's own
volume type picks between them.

An extruder whose list holds a single variant, Standard or High Flow, has a fixed
flow type that belongs to the printer preset. The "High flow nozzle" checkbox on
the Extruder page changes it: `set_extruder_fixed_flow` rewrites the extruder's
`extruder_variant_list` entry and default type and renames its column, whose
values stay. The project's flow type follows. A preset takes its columns from its
parent when it loads, so `name_single_variant_columns` renames them again there.
The checkbox is read-only for an extruder that offers several variants, and
hidden on Bambu printers.

Each per-variant setting is a vector with one value per *column*. Two parallel
vectors describe the columns of a preset:

| Scope    | Settings                                          | Column keys                                       | Values per column |
|----------|---------------------------------------------------|---------------------------------------------------|-------------------|
| Process  | `print_options_with_variant`                      | `print_extruder_id`, `print_extruder_variant`     | 1                 |
| Printer  | `printer_options_with_variant_1`                  | `printer_extruder_id`, `printer_extruder_variant` | 1                 |
| Printer  | `printer_options_with_variant_2` (machine limits) | `printer_extruder_id`, `printer_extruder_variant` | 2: normal, silent |
| Filament | `filament_options_with_variant`                   | `filament_extruder_variant`                       | 1                 |

A process or printer column belongs to one extruder (the id, 1-based) and one
variant. A filament column belongs only to a variant, and every extruder of that
variant shares it. Printer settings outside these sets that are still vectors,
such as `nozzle_diameter`, `extruder_type` or `extruder_offset`, have one value
per extruder instead.

A filament column can also be for one nozzle size, so that one preset serves a
printer whose tools have different nozzles. `filament_extruder_diameter`, a
second key parallel to `filament_extruder_variant`, holds the diameter each
column is for, 0 for any. The size is not part of the variant string because
that string is parsed in many places and other versions would not know it.

`DynamicPrintConfig::get_index_for_extruder` finds the column of an extruder:
the first whose id matches and whose variant string equals the extruder's type
and nozzle volume type, Hybrid counting as Standard. Given a stride, it returns
the position of the column's first value, and -1 when there is no such column.

A filament with sizes is searched by `find_filament_column` instead, which takes
the first of these that exists:

1. the extruder's variant and nozzle size
2. its variant for any size
3. its size and extruder type with another flow
4. its variant for the next smaller size, else the next larger
5. the filament's first column

Rule 2 is above rule 3 so that a Standard nozzle keeps the filament's Standard
values when only High Flow has values for its size. Rule 4 prefers the smaller
size because its flow limit is safe on a larger nozzle. A filament without sizes
is searched by variant alone.

## Loading, sizing and slicing

Profiles may store fewer values than columns, often a single value meant for
every column. `extend_default_config_length` pads every per-variant setting to
its column count with its first value whenever a preset is loaded: system, user,
cloud and project presets alike. User presets start from their parent's padded
vectors and apply their own values per variant. After loading, every column has
a value of its own, so editing one column never changes another.

A user filament normally takes its columns from its parent. One that adds,
removes or reorders sizes has its own: `Preset::get_options_to_store` stores
`filament_extruder_diameter` with it whenever it or its parent has sizes, and
loading then lays the parent's values out on the preset's columns
(`adopt_filament_columns`) before applying the preset's own. Saving compares
values against that same layout, because equal positions can mean different sizes.
A project's list of changed settings (`different_settings_to_system`) is made the
same way. It names `filament_extruder_diameter` when the sizes differ from the
parent's, which tells loading that the columns are the filament's own.

The printer's columns follow its extruder count. `set_num_extruders` rebuilds
`printer_extruder_id` and `printer_extruder_variant` from `extruder_variant_list`
and resizes the per-variant and per-extruder printer settings, padding new
entries with the first value.

A process ships with columns for the tools of its profile. Raising the printer's
extruder count does not give it columns for the new tools, so
`add_process_columns_for_new_tools` adds one per variant of each such tool,
copied from tool 1's column of the same variant (the first column when tool 1
has no such variant). The settings tabs run it in memory on every copy the
edited process is compared with: the selected preset, its parent, the edited
preset and, when it was clean, the saved baseline. The added columns therefore
never show as changes. A process with a single column is left alone: its one
value applies to every tool, and splitting it would make an edit reach the first
tool only.

For slicing, `update_values_to_printer_extruders` reduces each per-variant
setting to one value per slot, a slot being an extruder and a nozzle volume type
it prints with. A slot without a column of its own reads the first column. A
process that still has one column is given a column per extruder variant first
(`ensure_process_variant_columns`), all holding that value.

## Editing in the settings tabs

The process and printer tabs have an extruder switch, the filament tab a variant
switch. Its tags name the selection as the user sees it: "T2 HF" on the process
tab, "Extruder 2: HF" on the printer tab, "Direct Drive HF" on the filament tab,
and the left and right nozzle names on Bambu dual-nozzle printers.
`switch_excluder` points every per-variant field of the pages at the selected
column. On the printer's Extruder page, the fields of per-extruder settings point
at the selected extruder instead. Groups holding such fields draw the per-nozzle
icon next to them.

Rows of per-variant settings also carry a coloured bar at the left edge. The
legend below the switch names the selected tag as the one their values are for, and
says that the other settings are shared; on a page without such rows it says that
all settings are shared. The tooltips repeat this per setting
(`Tab::update_variant_legend`). The marking relies on each per-variant setting
being added to its page with a column index: a setting added without one looks
shared, and editing it changes the first column only.

A filament with sizes names them in its tags, "HF 0.6", and "HF, other sizes"
for a column for any size. Two buttons next to the switch add a size, as a copy
of the selected column, and remove the selected one. When a variant has a single
column left, that column is for any size again. The buttons appear on printers
with several extruders, except Bambu's, and wherever the filament has sizes.
[Filament presets for several nozzle sizes](../filament-nozzle-sizes.md) is the user's guide.

## Combining filament presets

Presets made for one nozzle size each can be combined into one with sizes.
`filament_preset_nozzle_diameter` reads the size a preset is for from the
`nozzle_diameter[…]==` comparisons of its compatibility condition, or from the end
of its name. Presets whose names differ only in that ending belong together
(`filament_name_without_nozzle`).

`combine_filaments_for_nozzles` takes the columns of every preset, gives those
for any size the size of their preset, and sorts them by size with 0.4 mm first,
because versions that do not know sizes read the first column of a variant. A
variant and size that is already there keeps its values, so a combined preset can
take more sizes later. Settings with a single value stay those of the preset
combined into, and the ones that differ are returned for the user to see.

The result must be selectable wherever a source was. Lists of compatible
printers are joined. From conditions, the part that asks for a nozzle size is
dropped when the rest is the same everywhere, which also makes the preset
available for sizes added later; other conditions are joined with "or". A list
cannot be joined with a condition, as the list has priority, and is reported.

The filament tab applies the result to the edited preset and saves it under the
common name, so it is stored like any other preset, relative to the same parent.
The source presets are left alone, and the filament slots that use them switch to
the new one.

## Reading a filament value while generating G-code

After the expansion, a filament can have several slots, so the filament's number
is not the position of its values. Every reader of a setting in
`filament_options_with_variant` uses `GCode::get_filament_config_index`, and
`update_placeholder_parser_with_variant_params` lays the settings out by filament
again for custom G-code. The layer times and fan speeds of the cooling are among
them: `CoolingBuffer` runs apart from the generator and therefore passes the
layer it works on.

## Copying between extruders and variants

The copy button next to the switch copies the values modified on the current
page, for the selected extruder or variant, to the others. What a value may be
copied to depends on the page:

- On the process tab and the printer's Motion ability page, to every extruder
  with the same extruder type whose nozzle has the selected nozzle volume type,
  or is Hybrid. Values go into that extruder's column of the same variant.
- On the printer's Extruder page, per-extruder settings go to every other
  extruder. Per-variant settings follow the rule above, so an extruder with
  another nozzle volume type gets only the per-extruder ones.
- On the filament tab, to the filament's other variants.

Values are never copied across nozzle volume types on the process and printer
tabs: Standard and High Flow values are tuned separately, and a copy would
overwrite one with the other.

The copy is confirmed in the unsaved changes dialog in a copy mode. It shows one
column per extruder or variant, titled with the switch tags, and one row per
setting. Each setting carries its own position in every column, because one page
can mix per-variant and per-extruder settings. A cell whose value would change
has a checkbox, ticked by default. A cell without a value of that setting stays
empty. Tick-all boxes cover each row, group, category and column, and one covers
everything. Only the ticked values are written.

## Implementation and verification

The column handling lives in `PrintConfig.cpp` (`get_index_for_extruder`,
`find_filament_column`,
`update_values_to_printer_extruders`, `set_num_extruders`) and `Preset.cpp`
(`extend_default_config_length`). `add_process_columns_for_new_tools` is in
`ParameterUtils.cpp`, combining in `FilamentNozzleSizes.cpp`. The switches, the copy button and the in-memory
completion are in `Tab.cpp`, the dialog in `UnsavedChangesDialog.cpp`.

`tests/libslic3r/test_parameter_utils.cpp` covers the columns added for new
tools, and `tests/libslic3r/test_config_variant_expansion.cpp` the slicing
expansion and the choice of a filament column.
`tests/libslic3r/test_filament_nozzle_sizes.cpp` covers combining,
`test_preset_bundle_loading.cpp` storing and loading sizes, and
`tests/fff_print/test_multifilament.cpp` the G-code of filaments with columns.
