cmake_minimum_required(VERSION 3.22)

project(myanmar_unicode_mod LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MOD_ID "myanmar_unicode" CACHE STRING "LeviLauncher mod id")
set(MOD_NAME "Myanmar Unicode Support" CACHE STRING "LeviLauncher mod display name")
set(MOD_AUTHOR "MyanmarMod" CACHE STRING "LeviLauncher mod author")
set(MOD_VERSION "0.1.0" CACHE STRING "LeviLauncher mod version")
set(MOD_LIBRARY_NAME "myanmar_unicode" CACHE STRING "Native library name without lib prefix or .so suffix")
set(MOD_MINECRAFT_VERSIONS "[\"1.26.60\",\"1.26.61\",\"1.26.62\",\"1.26.63\",\"1.26.64\",\"1.26.65\",\"1.26.66\"]"
    CACHE STRING "Raw JSON array for manifest minecraft_versions")
set(MOD_ICON "icon.png" CACHE STRING "Package-relative icon path")

include(FetchContent)

# Pinned LeviLauncher Preloader & Core C++ Libraries
FetchContent_Declare(
    preloader_android
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG 0.2.3
    SOURCE_SUBDIR cmake/preloader-sdk
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_Declare(
    boost_pfr
    GIT_REPOSITORY https://github.com/boostorg/pfr.git
    GIT_TAG boost-1.88.0
)
FetchContent_Declare(
    magic_enum
    GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
    GIT_TAG v0.9.7
)
FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 11.2.0
)

set(FMT_DOC OFF CACHE BOOL "Disable fmt docs" FORCE)
set(FMT_TEST OFF CACHE BOOL "Disable fmt tests" FORCE)
set(FMT_INSTALL OFF CACHE BOOL "Disable fmt install rules" FORCE)

# Pinned FreeType & HarfBuzz for Android ARM64 static linking
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static third-party font libs" FORCE)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    freetype
    GIT_REPOSITORY https://gitlab.freedesktop.org/freetype/freetype.git
    GIT_TAG VER-2-13-3
)

set(HB_HAVE_FREETYPE ON CACHE BOOL "" FORCE)
set(HB_HAVE_GLIB OFF CACHE BOOL "" FORCE)
set(HB_HAVE_ICU OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GRAPHITE2 OFF CACHE BOOL "" FORCE)
set(HB_HAVE_CORETEXT OFF CACHE BOOL "" FORCE)
set(HB_HAVE_UNISCRIBE OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GDI OFF CACHE BOOL "" FORCE)
set(HB_HAVE_DIRECTWRITE OFF CACHE BOOL "" FORCE)
set(HB_BUILD_UTILS OFF CACHE BOOL "" FORCE)
set(HB_BUILD_SUBSET OFF CACHE BOOL "" FORCE)
set(HB_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    harfbuzz
    GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
    GIT_TAG 10.2.0
)

FetchContent_MakeAvailable(
    preloader_android
    nlohmann_json
    boost_pfr
    magic_enum
    fmt
    freetype
)
FetchContent_MakeAvailable(harfbuzz)

FetchContent_GetProperties(preloader_android)
set(LEVI_PRELOADER_INCLUDE_DIR "${preloader_android_SOURCE_DIR}/include")

# Host-side tools & C++20 unit tests
if(NOT ANDROID)
    set(LEVI_GENERATED_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated-config")
    add_executable(levi_config_generator
        src/config_generator.cpp
        src/mod/Config.cpp
    )
    target_include_directories(levi_config_generator
        PRIVATE
            src
            "${LEVI_PRELOADER_INCLUDE_DIR}"
    )
    target_compile_definitions(levi_config_generator PRIVATE PL_CONFIG_NO_RUNTIME)
    target_link_libraries(levi_config_generator PRIVATE
        nlohmann_json::nlohmann_json
        Boost::pfr
        magic_enum::magic_enum
    )
    add_custom_target(levi_generate_config
        COMMAND levi_config_generator "${LEVI_GENERATED_CONFIG_DIR}"
        DEPENDS levi_config_generator
        COMMENT "Generating config.json and config.schema.json"
        VERBATIM
    )

    enable_testing()

    add_executable(shaping_test
        tests/shaping_test.cpp
        src/text/MyanmarShaper.cpp
        src/font/FontLoader.cpp
    )
    target_include_directories(shaping_test PRIVATE src "${harfbuzz_SOURCE_DIR}/src" "${freetype_SOURCE_DIR}/include")
    target_link_libraries(shaping_test PRIVATE harfbuzz freetype)
    target_compile_definitions(shaping_test PRIVATE MYANMAR_TEST_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    add_test(NAME shaping_test COMMAND shaping_test)

    add_executable(font_test
        tests/font_test.cpp
        src/font/FontLoader.cpp
        src/font/FontManager.cpp
        src/mod/Config.cpp
    )
    target_include_directories(font_test PRIVATE src "${LEVI_PRELOADER_INCLUDE_DIR}" "${harfbuzz_SOURCE_DIR}/src" "${freetype_SOURCE_DIR}/include")
    target_compile_definitions(font_test PRIVATE PL_CONFIG_NO_RUNTIME MYANMAR_TEST_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    target_link_libraries(font_test PRIVATE harfbuzz freetype nlohmann_json::nlohmann_json Boost::pfr magic_enum::magic_enum)
    add_test(NAME font_test COMMAND font_test)

    add_executable(config_test
        tests/config_test.cpp
        src/mod/Config.cpp
    )
    target_include_directories(config_test PRIVATE src "${LEVI_PRELOADER_INCLUDE_DIR}")
    target_compile_definitions(config_test PRIVATE PL_CONFIG_NO_RUNTIME)
    target_link_libraries(config_test PRIVATE nlohmann_json::nlohmann_json Boost::pfr magic_enum::magic_enum)
    add_test(NAME config_test COMMAND config_test)

    return()
endif()

# Android Native Build
if(NOT DEFINED LEVI_PACKAGE_CONFIG_DIR)
    set(LEVI_PACKAGE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config" CACHE PATH
        "Directory containing config.json and config.schema.json to package")
endif()

get_filename_component(LEVI_PACKAGE_CONFIG_DIR "${LEVI_PACKAGE_CONFIG_DIR}" ABSOLUTE)
set(LEVI_PACKAGE_CONFIG_JSON "${LEVI_PACKAGE_CONFIG_DIR}/config.json")
set(LEVI_PACKAGE_CONFIG_SCHEMA "${LEVI_PACKAGE_CONFIG_DIR}/config.schema.json")

if(NOT EXISTS "${LEVI_PACKAGE_CONFIG_JSON}")
    message(FATAL_ERROR "LEVI_PACKAGE_CONFIG_DIR must contain config.json: ${LEVI_PACKAGE_CONFIG_JSON}")
endif()
if(NOT EXISTS "${LEVI_PACKAGE_CONFIG_SCHEMA}")
    message(FATAL_ERROR "LEVI_PACKAGE_CONFIG_DIR must contain config.schema.json: ${LEVI_PACKAGE_CONFIG_SCHEMA}")
endif()

if(NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "Myanmar Unicode Mod targets arm64-v8a (received: ${CMAKE_ANDROID_ARCH_ABI})")
endif()

option(LEVI_LINK_PRELOADER
       "Build and link the preloader target instead of leaving SDK symbols for runtime lookup"
       ON)

if(LEVI_LINK_PRELOADER AND NOT TARGET preloader)
    add_subdirectory("${preloader_android_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_preloader_android")
endif()

add_library(${MOD_LIBRARY_NAME} SHARED
    src/main.cpp
    src/mod/Config.cpp
    src/mod/MyMod.cpp
    src/font/FontLoader.cpp
    src/font/FontManager.cpp
    src/text/MyanmarShaper.cpp
    src/render/TextRenderer.cpp
    src/chat/ChatIntegration.cpp
    src/hooks/RenderHooks.cpp
    src/ui/ModSettings.cpp
)

set_target_properties(${MOD_LIBRARY_NAME} PROPERTIES
    OUTPUT_NAME "${MOD_LIBRARY_NAME}"
)

target_include_directories(${MOD_LIBRARY_NAME}
    PRIVATE
        src
        "${LEVI_PRELOADER_INCLUDE_DIR}"
        "${harfbuzz_SOURCE_DIR}/src"
        "${freetype_SOURCE_DIR}/include"
)

target_compile_options(${MOD_LIBRARY_NAME}
    PRIVATE
        $<$<COMPILE_LANG_AND_ID:CXX,Clang,GNU>:-fvisibility=hidden -fvisibility-inlines-hidden>
)

# Android 16 KB page size compatibility
target_link_options(${MOD_LIBRARY_NAME}
    PRIVATE
        "-Wl,-z,max-page-size=16384"
)

find_library(log-lib log REQUIRED)
find_library(dl-lib dl REQUIRED)

target_link_libraries(${MOD_LIBRARY_NAME} PRIVATE
    ${log-lib}
    ${dl-lib}
    nlohmann_json::nlohmann_json
    Boost::pfr
    magic_enum::magic_enum
    fmt::fmt
    harfbuzz
    freetype
)

if(TARGET preloader)
    target_link_libraries(${MOD_LIBRARY_NAME} PRIVATE preloader)
else()
    target_link_options(${MOD_LIBRARY_NAME} PRIVATE
        "-Wl,--unresolved-symbols=ignore-all")
endif()

if(NOT CMAKE_STRIP)
    message(FATAL_ERROR "CMAKE_STRIP is required to strip the generated library.")
endif()

add_custom_command(TARGET ${MOD_LIBRARY_NAME} POST_BUILD
    COMMAND "${CMAKE_STRIP}" --strip-unneeded "$<TARGET_FILE:${MOD_LIBRARY_NAME}>"
    COMMENT "Stripping symbols from $<TARGET_FILE_NAME:${MOD_LIBRARY_NAME}>"
    VERBATIM
)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json.in"
    "${CMAKE_CURRENT_BINARY_DIR}/manifest.json"
    @ONLY
)

set(LEVI_PACKAGE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/package")
set(LEVI_PACKAGE_MOD_DIR "${LEVI_PACKAGE_ROOT}/${MOD_ID}")
set(LEVI_PACKAGE_FILE "${CMAKE_CURRENT_BINARY_DIR}/${MOD_ID}-${MOD_VERSION}-${CMAKE_ANDROID_ARCH_ABI}.levipack")

set(MOD_ICON_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/assets/${MOD_ICON}")
if(NOT EXISTS "${MOD_ICON_SOURCE}")
    message(FATAL_ERROR "Mod icon does not exist: ${MOD_ICON_SOURCE}")
endif()

set(MOD_FONT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/NotoSansMyanmar-Regular.ttf")
set(MOD_FONT_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/OFL.txt")
if(NOT EXISTS "${MOD_FONT_SOURCE}" OR NOT EXISTS "${MOD_FONT_LICENSE}")
    message(FATAL_ERROR "NotoSansMyanmar-Regular.ttf and OFL.txt are required in assets/fonts/")
endif()

add_custom_target(levi_package
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${LEVI_PACKAGE_ROOT}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${LEVI_PACKAGE_MOD_DIR}/resources/fonts"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${LEVI_PACKAGE_MOD_DIR}/resources/icons"
    COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${MOD_LIBRARY_NAME}>" "${LEVI_PACKAGE_MOD_DIR}/lib${MOD_LIBRARY_NAME}.so"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" "${LEVI_PACKAGE_MOD_DIR}/manifest.json"
    COMMAND "${CMAKE_COMMAND}" -E copy "${MOD_ICON_SOURCE}" "${LEVI_PACKAGE_MOD_DIR}/${MOD_ICON}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons" "${LEVI_PACKAGE_MOD_DIR}/resources/icons"
    COMMAND "${CMAKE_COMMAND}" -E copy "${MOD_FONT_SOURCE}" "${LEVI_PACKAGE_MOD_DIR}/resources/fonts/NotoSansMyanmar-Regular.ttf"
    COMMAND "${CMAKE_COMMAND}" -E copy "${MOD_FONT_LICENSE}" "${LEVI_PACKAGE_MOD_DIR}/resources/fonts/OFL.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${LEVI_PACKAGE_CONFIG_DIR}" "${LEVI_PACKAGE_MOD_DIR}/config"
    COMMAND "${CMAKE_COMMAND}" -E chdir "${LEVI_PACKAGE_ROOT}" "${CMAKE_COMMAND}" -E tar "cf" "${LEVI_PACKAGE_FILE}" --format=zip "${MOD_ID}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS ${MOD_LIBRARY_NAME}
    COMMENT "Packaging ${MOD_ID}-${MOD_VERSION}-${CMAKE_ANDROID_ARCH_ABI}.levipack for LeviLauncher"
    VERBATIM
)
