#!/usr/bin/env bash
# End-to-end check that binary G-code output leaves the plain text G-code in an exported 3MF.
#
# With the printer option binary_gcode on, the CLI writes plate_N.bgcode and deletes the plain text G-code
# it was made from. A 3MF packs the plain text G-code after slicing, so the file must stay when one is
# exported. The CLI handles its actions in command line order, so a 10 mm cube is sliced with --export-3mf
# before and after --slice. Without a 3MF, only the .bgcode file must be left.
#
# usage: test_cli_binary_gcode_3mf.sh <orca-slicer binary> <python3> <resources/profiles>
set -u

BIN="${1:-}"
PY="${2:-python3}"
PROFILES="${3:-}"
# 77 is the test's SKIP_RETURN_CODE.
[ -x "$BIN" ] || { echo "SKIP: orca-slicer binary not found: $BIN"; exit 77; }
[ -d "$PROFILES/Prusa" ] || { echo "FAIL: profiles directory not found: $PROFILES/Prusa"; exit 1; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/orca-cli-binary-gcode-3mf.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

"$PY" - "$WORK/cube.stl" <<'EOF'
import sys

v = [(x, y, z) for z in (0, 10) for y in (0, 10) for x in (0, 10)]
with open(sys.argv[1], "w") as f:
    f.write("solid cube\n")
    for a, b, c, d in ((0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)):
        for tri in ((v[a], v[b], v[c]), (v[a], v[c], v[d])):
            f.write("facet normal 0 0 0\nouter loop\n")
            for p in tri:
                f.write("vertex %g %g %g\n" % p)
            f.write("endloop\nendfacet\n")
    f.write("endsolid cube\n")
EOF

# The CLI resolves a user preset only from its data directory, next to the system presets it inherits from.
DATA="$WORK/datadir"
mkdir -p "$DATA/system" "$DATA/user/default/machine"
for vendor in Prusa OrcaFilamentLibrary; do
    cp -R "$PROFILES/$vendor" "$PROFILES/$vendor.json" "$DATA/system/" || { echo "FAIL: cannot copy the $vendor profiles"; exit 1; }
done
PRINTER="$DATA/user/default/machine/Binary printer.json"
cat > "$PRINTER" <<'EOF'
{"type": "machine", "name": "Binary printer", "from": "User", "inherits": "Prusa CORE One 0.4 nozzle",
 "version": "2.3.0.0", "printer_settings_id": "Binary printer", "binary_gcode": "1"}
EOF

# slice <tag> <action...>: slice the cube into $WORK/<tag>; the run must succeed.
slice() {
    local tag="$1"; shift
    mkdir -p "$WORK/$tag"
    timeout 300 "$BIN" --datadir "$DATA" \
        --load-settings "$PRINTER;$PROFILES/Prusa/process/0.20mm SPEED @CORE One 0.4.json" \
        --load-filaments "$PROFILES/Prusa/filament/Prusament PLA @CORE One.json" \
        --outputdir "$WORK/$tag" "$@" "$WORK/cube.stl" > "$WORK/$tag.log" 2>&1 \
        || { echo "FAIL: $tag: orca-slicer exited $?"; tail -n 40 "$WORK/$tag.log"; exit 1; }
    [ "$(head -c 4 "$WORK/$tag/plate_1.bgcode")" = GCDE ] || { echo "FAIL: $tag: plate_1.bgcode is missing or not binary G-code"; exit 1; }
}

slice slice_first --slice 0 --export-3mf out.3mf
slice export_first --export-3mf out.3mf --slice 0
slice no_3mf --slice 0

[ ! -e "$WORK/no_3mf/plate_1.gcode" ] || { echo "FAIL: no_3mf: the plain text G-code was left behind"; exit 1; }

"$PY" - "$WORK/slice_first/out.3mf" "$WORK/export_first/out.3mf" <<'EOF' || exit 1
import re, sys, zipfile

errors = []
for path in sys.argv[1:]:
    with zipfile.ZipFile(path) as z:
        if "Metadata/plate_1.gcode" not in z.namelist():
            errors.append("%s holds no G-code" % path)
        elif not re.search(rb"^G1 .*E", z.read("Metadata/plate_1.gcode"), re.M):
            errors.append("the G-code in %s is not plain text with extrusions" % path)
for e in errors:
    print("FAIL: " + e)
sys.exit(1 if errors else 0)
EOF
echo "PASS"
