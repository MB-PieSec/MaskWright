cmake_minimum_required(VERSION 3.14)

# Product identity is defined here and nowhere else (AGENTS.md §14).
# branding.h is generated from these values, so the temporary name never
# appears as a literal in source, paths, or UI strings.
set(MW_PRODUCT_NAME "Maskwright")
set(MW_PRODUCT_SLUG "maskwright")

project(${MW_PRODUCT_NAME} VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# AGENTS.md §8 hardening. Debug also gets ASan + UBSan.
add_compile_options(
    -Wall -Wextra -Wpedantic -Werror
    -fstack-protector-strong
    -D_FORTIFY_SOURCE=2
    -fPIE
)
add_link_options(-pie -Wl,-z,relro -Wl,-z,now)

# shortcut: assumes a single-config generator (Make/Ninja); a multi-config
# generator would need $<CONFIG:Debug> instead. Upgrade if we add Ninja Multi-Config.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

configure_file(
    include/mw/branding.h.in
    ${CMAKE_BINARY_DIR}/include/mw/branding.h
)

add_library(mw_common STATIC
    src/common/version.c
)
target_include_directories(mw_common
    PUBLIC
        ${CMAKE_BINARY_DIR}/include
        ${CMAKE_SOURCE_DIR}/include
)
