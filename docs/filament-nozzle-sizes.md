# Filament presets for several nozzle sizes

One filament preset can hold separate values for each nozzle size. On a printer whose tools have different nozzles,
such as the Prusa CORE One INDX, every tool then prints with the values for its own nozzle, and "Prusament PLA" is one
entry in the filament list instead of one per size.

This page explains how to work with such presets and how to test them. How they are stored and searched is described in
[Per-nozzle settings](HLSD/per-nozzle-settings.md).

## The row above the filament settings

On printers with several tools (except Bambu's), the filament tab shows a row with the sets of values the preset has.
The selected one is what the fields below show and change.

| You see | Meaning |
|---|---|
| HF 0.6 | values for 0.6 mm high flow nozzles |
| HF, other sizes | values for high flow nozzles of every size without its own set |
| Direct Drive HF | the preset has no separate sizes; the values apply to all |

The buttons next to it, from left to right:

1. **Add values for a nozzle size.** They start as a copy of the values shown.
2. **Remove the values of the selected nozzle size.** A flow type always keeps one set.
3. **Combine presets.** Joins presets made for one size each into one preset.

Settings with a coloured bar and the nozzle icon at the left have a value per size. The text below the row and the
settings' tooltips say so too. All others, such as the bed temperatures, the filament's price and
the notes, have one value for the whole preset. "Slow down for layer cooling" and the minimum print speed also have one value.

## Combining presets you already have

1. Select the 0.4 mm preset, for example "Prusament PLA @COREONEINDX HF0.4". Settings with one value for all sizes are
   taken from the preset you start with.
2. Click **Combine presets**. The list shows the presets whose names differ only in the size at the end. Leave the ones
   you want ticked and confirm.
3. The next message shows the new name, "Prusament PLA @COREONEINDX", and every setting that differs but has only one
   value. Check these, then confirm.

The new preset is saved, and filament slots that used the old presets switch to it. The old presets stay. Delete them
once you trust the new one; projects that use them open with the values stored in the project.

What to expect for the imported INDX presets:

- **Notes** are reported, because the 0.25, 0.6 and 0.8 presets contain `FLUSH10`, `FLUSH14` or `FLUSH18`. See
  [Purge volume](#purge-volume).
- **Bed temperatures** can be reported. For Generic PETG, the 0.4 preset has another bed temperature than the other sizes.
- The **0.25 presets** are marked High Flow, so the tag reads "HF 0.25". A 0.25 nozzle that is not high flow still
  uses these values, because no other set is for its size.

## Which values a tool uses

The first of these that the preset has:

1. the tool's flow type and nozzle size
2. its flow type, "other sizes"
3. its nozzle size with the other flow type
4. its flow type for the next smaller size, or else the next larger
5. the first set

The tool's nozzle size and "High flow nozzle" are set on the printer tab, one page per extruder. Synchronizing from
Prusa Connect sets both.

## Purge volume

The minimal purge on the wipe tower has a value per size. The purge at a tool change follows it on the INDX.

The imported printer presets "… (PrusaSlicer)" also look for `FLUSH14` and similar in the filament notes. That check never
matches: it was imported as `FLUSH14b` instead of `FLUSH14\b`. The purge has therefore always come from the minimal
purge setting, before and after combining. To purge the volumes the notes name (10, 14 or 18 mm³), enter them as the minimal purge
of each size.

## Older versions of OrcaSlicer

Versions that do not know nozzle sizes use the first set of values with the tool's flow type, for every tool. That is
why 0.4 mm comes first. Do not save a combined preset with such a version: it would lose the sizes.

## Testing

### Automated tests

In PowerShell, from the project folder, with `BUILD_TESTS` on:

```powershell
cmake --build build --config Release --target libslic3r_tests fff_print_tests slic3rutils_tests -- -m
.\build\tests\libslic3r\Release\libslic3r_tests.exe "[FilamentNozzleSizes],[FilamentVariants]"
.\build\tests\fff_print\Release\fff_print_tests.exe "Each filament cools*"
ctest --test-dir build/tests -C Release -j 8 --output-on-failure -LE "RequiresApp|RequiresDisplay"
```

The second and third commands run only the tests of this feature. The last one runs every suite that has been built.

| Test file | Covers |
|---|---|
| `tests/libslic3r/test_filament_nozzle_sizes.cpp` | combining presets |
| `tests/libslic3r/test_config_variant_expansion.cpp` | choosing the values for a tool, adding and removing sizes |
| `tests/libslic3r/test_preset_bundle_loading.cpp` | saving and loading sized presets, the changed settings a project lists |
| `tests/fff_print/test_multifilament.cpp` | layer times and fan speed in the G-code |
| `tests/slic3rutils/test_prusa_connect_sync.cpp` | reading nozzles from Prusa Connect |

### In the app

Back up `%APPDATA%\OrcaSlicer\user` first.

1. **Combine.** Select your INDX printer and "Prusament PLA @COREONEINDX HF0.4", and combine it with the other three sizes.
   Expect the tags HF 0.4, HF 0.25, HF 0.6 and HF 0.8.
2. **Compare.** Click through the tags and compare with the old presets. For Prusament PLA:

   | | 0.25 | 0.6 | 0.8 |
   |---|---|---|---|
   | Pressure advance | 0.13 | 0.021 | 0.012 |
   | Max volumetric speed | 10 | 40 | 46 |
   | Max fan speed threshold, layer time | 5 | 15 | 19 |

3. **Restart** OrcaSlicer and check that the tags and values are still there.
4. **Slice.** Give tool 1 a 0.4 and tool 2 a 0.6 nozzle and save the printer preset, because the old HF0.6 preset can only
   be selected once the nozzle change is saved. Use the combined preset in both slots. Slice two objects, one with each
   filament, and export the G-code. After the change to each tool, `M572 S` must show that size's pressure advance.
5. **Compare the G-code.** Slice the same project with the old presets, HF0.4 in slot 1 and HF0.6 in slot 2. The moves
   and temperatures must be the same; preset names, settings listed at the end and time stamps differ. Restart
   OrcaSlicer before each of the two slices: slicing again after a changed setting can put the printer's Z-hop in the
   tool change (`G27 … Z`) instead of the filament's, whichever presets are used.
6. **Reopen the project.** Save it, open it again and check that the tags and values are the same.
7. **Synchronize** from Prusa Connect and check the nozzle sizes and "High flow nozzle" on the printer tab.
8. **Check another printer** with one nozzle. Its filament tab must not show the new buttons.
