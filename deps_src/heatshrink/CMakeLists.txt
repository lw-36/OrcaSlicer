cmake_minimum_required(VERSION 3.13)
project(heatshrink C)

add_library(heatshrink STATIC
    heatshrink/heatshrink_common.h
    heatshrink/heatshrink_config.h
    heatshrink/heatshrink_decoder.c
    heatshrink/heatshrink_decoder.h
    heatshrink/heatshrink_encoder.c
    heatshrink/heatshrink_encoder.h
)

target_include_directories(heatshrink PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(heatshrink PUBLIC HEATSHRINK_DYNAMIC_ALLOC=1)
