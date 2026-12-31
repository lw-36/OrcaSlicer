#!/usr/bin/env python3
"""Editing a text in Compare presets before its transfer, as the test_compare_presets entry of
tools/mcp/test-entries/presets.md designs it.

    tools/mcp/orca_mcp.py launch
    tools/mcp/test_compare_presets.py

Exits 0 when every check passes.
"""

import glob
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import orca_mcp  # noqa: E402
from checks import GENERIC_PLA, KLIPPER, KLIPPER_STD, presets, start  # noqa: E402
from test_gui_tools import TRANSFER, GuiToolsTest  # noqa: E402

WINDOW = "Compare presets"
LEFT, RIGHT = "MCP Compare Left", "MCP Compare Right"
FILAMENT_LEFT, FILAMENT_RIGHT = "MCP Compare FL", "MCP Compare FR"
PRINTER_LEFT, PRINTER_RIGHT = "MCP Compare ML", "MCP Compare MR"
# The window's preset lists, by their place among its PresetComboBoxes.
COMBO = {"left printer": 0, "right printer": 1, "left filament": 2, "right filament": 3, "right process": 5}

ROLE_GCODE = "process_change_extrusion_role_gcode"
GCODE = "Others>Change extrusion role G-code>Change extrusion role G-code (process)"
NOTES = "Others>Notes>Configuration notes"
SCRIPTS = "Others>Post-processing Scripts>Post-processing Scripts"
FILAMENT_GCODE = "Advanced>Filament start G-code>Start G-code"
FILAMENT_NOTES = "Notes>Notes>Filament notes"
MACHINE_GCODE = "Machine G-code>Machine start G-code>Start G-code"
PRINTER_NOTES = "Notes>Notes>Printer notes"


class ComparePresetsTest(GuiToolsTest):
    def make(self, type, base, name, values):
        """Saves the user preset `name`: `base` with `values`. It stays selected."""
        self.run("preset_select", type=type, name=base, preset_changes="discard")
        self.run("settings_set", type=type, values=values)
        self.save(type, name)

    def save(self, type, name):
        self.run("preset_save", type=type, name=name, overwrite=True)

    def setting(self, type, key, **args):
        return self.c.call("settings_get", type=type, keys=[key], **args)["items"][0]["value"]

    def saved(self, name, key):
        """`key` in the file of the user preset `name`."""
        folder = glob.escape(self.state()["config_folder"])
        files = glob.glob(os.path.join(folder, "user", "**", name + ".json"), recursive=True)
        assert len(files) == 1, f"the files of {name}: {files}"
        with open(files[0], encoding="utf-8") as f:
            return json.load(f).get(key)

    def open(self, transfer, **picks):
        """Opens the window with `picks` in its preset lists and the transfer checkbox as `transfer`."""
        self.run("widget_click", target={"label": WINDOW})
        self.idle()
        for combo, name in picks.items():
            self.run("widget_set_value", value=name,
                     target={"class": "PresetComboBox", "within": WINDOW, "index": COMBO[combo.replace("_", " ")]})
        self.run("widget_set_value", target=TRANSFER, value=transfer)
        self.idle()

    def options(self):
        """The option rows by path, without the header row's label."""
        return {r["path"].split(">", 1)[1]: r for r in self.rows(WINDOW) if r["value"] is not None}

    def edit(self, path, text=None, button="OK"):
        """Double-clicks the option row `path`, sets the right value to `text` when given and presses `button`.
        Returns the dialog's tree as it opened."""
        job = self.c.call("widget_click", target={"row": path, "within": WINDOW}, double=True)
        title = path.rsplit(">", 1)[1]
        shown = self.listing("dialog")
        assert self.dialogs() == [title], f"the dialogs open: {self.dialogs()}"
        if text is not None:
            self.c.call("widget_set_value", target={"class": "wxTextCtrl", "within": title, "index": 1}, value=text)
        self.c.call("dialog_answer", button=button)
        self.c.await_job(job, timeout=60)
        self.idle()
        return shown

    def transfer(self, label):
        self.holds(f"{label}: Transfer lists as enabled", self.transfer_enabled, "Compare presets' Transfer enabled")
        self.run("widget_click", target={"label": "Transfer", "within": WINDOW})
        self.idle()
        self.t.check(f"{label}: Transfer closes the window", WINDOW not in self.windows(), self.windows())

    def process(self):
        t, s = self.t, "process"
        start(self.c)
        self.make("process", KLIPPER_STD, RIGHT, {"notes": "r1\nr2", "post_process": "r.py", ROLE_GCODE: "G1 R"})
        self.make("process", KLIPPER_STD, LEFT,
                  {"notes": "l1\nl2\nl3", "post_process": "a.py;b.py", ROLE_GCODE: "G1 A\nG1 B\nG1 C"})
        t.equal(f"{s}: the start: the process preset", presets(self.c)["process"], LEFT)

        self.open(False, right_process=RIGHT)
        t.equal(f"{s} 1: the option rows", sorted(self.options()), sorted([GCODE, NOTES, SCRIPTS]))
        shown = self.edit(GCODE)
        t.equal(f"{s} 2: without transfer the dialog has OK alone",
                ('button "OK"' in shown, 'button "Cancel"' in shown), (True, False))

        self.run("widget_set_value", target=TRANSFER, value=True)
        shown = self.edit(GCODE, "never", button="Cancel")
        t.check(f"{s} 3: with transfer the dialog has Cancel", 'button "Cancel"' in shown, shown)
        t.equal(f"{s} 3: Cancel keeps the row", self.options()[GCODE]["value"], "G1 A... | G1 R")

        self.edit(GCODE, "G1 R\nG1 B")
        self.edit(NOTES, "r1\nr2\nl3")
        self.edit(SCRIPTS, "r.py;b.py")
        t.equal(f"{s} 4: the rows show the edits", {p: r["value"] for p, r in self.options().items()},
                {GCODE: "G1 A... | Edited: G1 R...", NOTES: "l1... | Edited: r1...",
                 SCRIPTS: "a.py;b.py; | Edited: r.py;b.py"})
        shown = self.edit(SCRIPTS)
        t.check(f"{s} 5: opened again, the dialog holds the edit", '= "r.py;b.py"' in shown, shown)

        self.transfer(f"{s} 6")
        t.equal(f"{s} 6: the process preset", presets(self.c)["process"], RIGHT)
        t.equal(f"{s} 6: the right preset alone is modified", self.modified("process"), [RIGHT])
        t.equal(f"{s} 6: the G-code", self.setting("process", ROLE_GCODE), "G1 R\\nG1 B")
        t.equal(f"{s} 6: the notes", self.setting("process", "notes"), "r1\\nr2\\nl3")
        t.equal(f"{s} 6: the scripts", self.setting("process", "post_process"), "r.py;b.py")
        t.equal(f"{s} 6: the left preset's notes", self.setting("process", "notes", preset=LEFT), "l1\\nl2\\nl3")

        self.save("process", RIGHT)
        t.equal(f"{s} 7: the saved G-code", self.saved(RIGHT, ROLE_GCODE), "G1 R\nG1 B")
        t.equal(f"{s} 7: the saved notes", self.saved(RIGHT, "notes"), "r1\nr2\nl3")
        t.equal(f"{s} 7: the saved scripts", self.saved(RIGHT, "post_process"), ["r.py", "b.py"])

    def filament_and_printer(self):
        t, s = self.t, "filament and printer"
        start(self.c)
        self.make("printer", KLIPPER, PRINTER_LEFT, {"printer_notes": "p1\np2", "machine_start_gcode": "S1\nS2"})
        self.make("printer", KLIPPER, PRINTER_RIGHT, {"printer_notes": "q1", "machine_start_gcode": "T1"})
        self.make("filament", GENERIC_PLA, FILAMENT_LEFT,
                  {"filament_notes": "fl1\nfl2", "filament_start_gcode": "M1\nM2"})
        self.make("filament", GENERIC_PLA, FILAMENT_RIGHT, {"filament_notes": "fr1", "filament_start_gcode": "M9"})
        selected = {"printer": PRINTER_RIGHT, "process": KLIPPER_STD, "filaments": [FILAMENT_RIGHT]}
        t.equal(f"{s}: the start: the presets", presets(self.c), selected)

        self.open(True, left_printer=PRINTER_LEFT, right_printer=PRINTER_RIGHT,
                  left_filament=FILAMENT_LEFT, right_filament=FILAMENT_RIGHT)
        t.equal(f"{s} 8: the option rows", sorted(self.options()),
                sorted([MACHINE_GCODE, PRINTER_NOTES, FILAMENT_GCODE, FILAMENT_NOTES]))

        self.edit(MACHINE_GCODE, "T1\nS2")
        self.edit(PRINTER_NOTES, "q1\np2")
        self.edit(FILAMENT_GCODE, "M9\nM2")
        self.edit(FILAMENT_NOTES, "fr1\nfl2")
        self.run("widget_set_value", target={"row": PRINTER_NOTES, "within": WINDOW}, value=False)
        t.equal(f"{s} 9: the rows checked", {p: r["checked"] for p, r in self.options().items()},
                {MACHINE_GCODE: True, PRINTER_NOTES: False, FILAMENT_GCODE: True, FILAMENT_NOTES: True})

        self.transfer(f"{s} 10")
        t.equal(f"{s} 10: the presets", presets(self.c), selected)
        t.equal(f"{s} 10: the machine start G-code", self.setting("printer", "machine_start_gcode"), "T1\\nS2")
        t.equal(f"{s} 10: the unchecked printer notes", self.setting("printer", "printer_notes"), "q1")
        t.equal(f"{s} 10: the filament start G-code", self.setting("filament", "filament_start_gcode"), '"M9\\nM2"')
        t.equal(f"{s} 10: the filament notes", self.setting("filament", "filament_notes"), '"fr1\\nfl2"')

        self.save("filament", FILAMENT_RIGHT)
        self.save("printer", PRINTER_RIGHT)
        t.equal(f"{s} 11: the saved machine start G-code", self.saved(PRINTER_RIGHT, "machine_start_gcode"), "T1\nS2")
        t.equal(f"{s} 11: the saved printer notes", self.saved(PRINTER_RIGHT, "printer_notes"), "q1")
        t.equal(f"{s} 11: the saved filament start G-code", self.saved(FILAMENT_RIGHT, "filament_start_gcode"),
                ["M9\nM2"])
        t.equal(f"{s} 11: the saved filament notes", self.saved(FILAMENT_RIGHT, "filament_notes"), ["fr1\nfl2"])

    def run_all(self):
        self.t.scenario("a process's texts", self.process)
        self.t.scenario("a filament's and a printer's texts", self.filament_and_printer)
        return self.t.exit_code()


def main():
    client, session = orca_mcp.session_client()
    return ComparePresetsTest(client, None, session["pid"]).run_all()


if __name__ == "__main__":
    sys.exit(main())
