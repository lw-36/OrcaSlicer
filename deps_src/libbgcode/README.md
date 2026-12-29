# libbgcode

The `core` and `binarize` components of [libbgcode](https://github.com/prusa3d/libbgcode), Prusa's library for
binary G-code (`.bgcode`), version 0.3.0 at commit `d7353765dfc4b74d2503e4c86f081b5429ecec8b`, AGPL-3.0.

The sources are unmodified. The two `export.h` headers are ours: upstream generates them with CMake, and a static
library needs no export macros. The `convert` component is left out because it only accepts G-code written by
PrusaSlicer; `src/libslic3r/GCode/BinaryGCode.cpp` converts Orca's.
