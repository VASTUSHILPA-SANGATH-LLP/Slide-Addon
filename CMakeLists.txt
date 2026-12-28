cmake_minimum_required (VERSION 3.19)

include (Tools/CMakeCommon.cmake)

set_property (GLOBAL PROPERTY USE_FOLDERS ON)
set (AC_API_DEVKIT_DIR "$ENV{AC_API_DEVKIT_DIR}" CACHE PATH "API DevKit directory.")

if (NOT DEFINED AC_VERSION)
    message (FATAL_ERROR "AC_VERSION is not set!")
endif ()

message (STATUS "Archicad Version: ${AC_VERSION}")
SetGlobalCompilerDefinitions (${AC_VERSION})

ReadConfigJson ()
set (AC_ADDON_LANGUAGE "${addOnDefaultLanguage}" CACHE STRING "Add-On language code.")

project (${addOnName}-${AC_VERSION})

set (AC_ADDON_FOR_DISTRIBUTION OFF CACHE BOOL "")

set (AddOnSourcesFolder Src)
set (AddOnResourcesFolder .)

set (PCH_HEADER "Src/ExamplePrecompiledHeader.hpp")

GenerateAddOnProject (CMakeTarget ${AC_VERSION} "${AC_API_DEVKIT_DIR}" ${AddOnSourcesFolder} ${AddOnResourcesFolder} ${AC_ADDON_LANGUAGE} ${addOnDefaultLanguage} ${PCH_HEADER})

# ── Rust shilp_deck_core static library integration ─────────────────────────
set (RUST_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml")
set (RUST_TARGET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rust/target")

if (WIN32)
    set (RUST_LIB "${RUST_TARGET_DIR}/release/shilp_deck_core.lib")
    add_custom_command (
        OUTPUT "${RUST_LIB}"
        COMMAND cargo build --release --manifest-path "${RUST_MANIFEST}" -p shilp_deck_core
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/rust"
        COMMENT "Building Rust shilp_deck_core static library..."
        VERBATIM
    )
    add_custom_target (BuildRustCore DEPENDS "${RUST_LIB}")
    add_dependencies (CMakeTarget BuildRustCore)
    target_link_libraries (CMakeTarget "${RUST_LIB}" ws2_32 userenv bcrypt ntdll windowsapp)
elseif (APPLE)
    set (RUST_LIB_ARM64 "${RUST_TARGET_DIR}/aarch64-apple-darwin/release/libshilp_deck_core.a")
    set (RUST_LIB_X64 "${RUST_TARGET_DIR}/x86_64-apple-darwin/release/libshilp_deck_core.a")
    set (RUST_LIB_UNIVERSAL "${RUST_TARGET_DIR}/universal/libshilp_deck_core.a")

    add_custom_command (
        OUTPUT "${RUST_LIB_UNIVERSAL}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${RUST_TARGET_DIR}/universal"
        COMMAND cargo build --release --manifest-path "${RUST_MANIFEST}" -p shilp_deck_core --target aarch64-apple-darwin
        COMMAND cargo build --release --manifest-path "${RUST_MANIFEST}" -p shilp_deck_core --target x86_64-apple-darwin
        COMMAND lipo -create "${RUST_LIB_ARM64}" "${RUST_LIB_X64}" -output "${RUST_LIB_UNIVERSAL}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/rust"
        COMMENT "Building universal Rust shilp_deck_core static library..."
        VERBATIM
    )
    add_custom_target (BuildRustCore DEPENDS "${RUST_LIB_UNIVERSAL}")
    add_dependencies (CMakeTarget BuildRustCore)
    target_link_libraries (CMakeTarget "${RUST_LIB_UNIVERSAL}" "-framework CoreFoundation" "-framework Security")

    add_custom_command (
        TARGET CMakeTarget POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/ArchicadToKeynote.applescript"
            "$<TARGET_BUNDLE_DIR:CMakeTarget>/Contents/Resources/ArchicadToKeynote.applescript"
        COMMENT "Bundling ArchicadToKeynote.applescript into .bundle Resources..."
        VERBATIM
    )
endif ()

target_include_directories (CMakeTarget PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/rust/include")
