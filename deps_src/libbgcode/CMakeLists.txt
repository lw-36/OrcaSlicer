cmake_minimum_required(VERSION 3.13)
project(libbgcode CXX)

add_library(libbgcode STATIC
    LibBGCode/binarize/binarize.cpp
    LibBGCode/binarize/binarize.hpp
    LibBGCode/binarize/export.h
    LibBGCode/binarize/meatpack.cpp
    LibBGCode/binarize/meatpack.hpp
    LibBGCode/core/core.cpp
    LibBGCode/core/core.hpp
    LibBGCode/core/core_impl.hpp
    LibBGCode/core/export.h
)

# Avoid a doubled "lib" prefix.
set_target_properties(libbgcode PROPERTIES PREFIX "")

# The library's own headers include each other relative to LibBGCode/.
target_include_directories(libbgcode PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/LibBGCode
)
target_compile_definitions(libbgcode PRIVATE LibBGCode_VERSION="0.3.0")
target_link_libraries(libbgcode PRIVATE heatshrink ZLIB::ZLIB)
