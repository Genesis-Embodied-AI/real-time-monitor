find_package(imgui REQUIRED)
find_package(argparse REQUIRED)

# Build GLFW for source
# ---- GLFW options (must be set BEFORE FetchContent_MakeAvailable) ----
set(GLFW_BUILD_NULL       ON  CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11        ON  CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND    ON  CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS      OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS       OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL          OFF CACHE BOOL "" FORCE)
set(GLFW_LIBRARY_TYPE     "STATIC"  CACHE STRING "" FORCE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(glfw
GIT_REPOSITORY    https://github.com/glfw/glfw.git
GIT_TAG           3.4
)
FetchContent_MakeAvailable(glfw)

if (LINUX)
    set(OS_LIB_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/backend/imgui_impl_glfw.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/backend/imgui_impl_opengl3.cpp
    )

    set(OS_MAIN_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/main.cc)

    find_package(OpenGL REQUIRED)
    set(OS_SPECIFIC_LIBRARIES OpenGL::GL)
endif()

if (APPLE)
    set(OS_LIB_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/backend/imgui_impl_glfw.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/backend/imgui_impl_metal.mm
    )

    set(OS_MAIN_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/main.mm)

    find_library(METAL_FRAMEWORK Metal REQUIRED)
    find_library(METALKIT_FRAMEWORK MetalKit REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    set(OS_SPECIFIC_LIBRARIES
        ${METAL_FRAMEWORK}
        ${METALKIT_FRAMEWORK}
        ${QUARTZCORE_FRAMEWORK}
    )
endif()

set(IMPLOT_SRCS
    ${CMAKE_CURRENT_SOURCE_DIR}/implot/implot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/implot/implot_items.cpp
    )
add_library(implot STATIC ${IMPLOT_SRCS} ${OS_LIB_SOURCES})
target_include_directories(implot PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/implot
    ${CMAKE_CURRENT_SOURCE_DIR}/backend)
target_link_libraries(implot PUBLIC imgui::imgui glfw ${OS_SPECIFIC_LIBRARIES})
target_compile_options(implot PRIVATE -Wno-conversion -Wno-cast-qual)

# Embed the bundled fonts (assets/fonts/*.ttf) into a generated source file so
# rtm_gui has no runtime font-file dependency (it ships as a packaged script).
file(GLOB RTM_BUNDLED_FONTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.otf"
)
set(RTM_BUNDLED_FONTS_CC "${CMAKE_CURRENT_BINARY_DIR}/bundled_fonts.cc")
add_custom_command(
    OUTPUT  "${RTM_BUNDLED_FONTS_CC}"
    COMMAND ${CMAKE_COMMAND}
            -DOUTPUT=${RTM_BUNDLED_FONTS_CC}
            "-DFONTS=${RTM_BUNDLED_FONTS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_fonts.cmake"
    DEPENDS ${RTM_BUNDLED_FONTS}
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_fonts.cmake"
    VERBATIM
)

# Third-party code and assets that rtm_gui contains: extend it with each new dependency.
set(RTM_LICENSES
    "real-time-monitor=${PROJECT_SOURCE_DIR}/LICENSE"
    "argparse=${argparse_INCLUDE_DIR}/../licenses/LICENSE"
    "Dear ImGui=${imgui_INCLUDE_DIR}/../licenses/LICENSE.txt"
    "DejaVu fonts=${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE"
    "GLFW=${glfw_SOURCE_DIR}/LICENSE.md"
    "ImPlot=${CMAKE_CURRENT_SOURCE_DIR}/implot/LICENSE"
)
set(RTM_LICENSE_FILES "")
foreach(license IN LISTS RTM_LICENSES)
    string(REGEX REPLACE "^[^=]+=" "" license_file "${license}")
    if (NOT EXISTS "${license_file}")
        message(FATAL_ERROR "License file not found: ${license_file}")
    endif()
    list(APPEND RTM_LICENSE_FILES "${license_file}")
endforeach()
set(RTM_BUNDLED_LICENSES_CC "${CMAKE_CURRENT_BINARY_DIR}/bundled_licenses.cc")
add_custom_command(
    OUTPUT  "${RTM_BUNDLED_LICENSES_CC}"
    COMMAND ${CMAKE_COMMAND}
            -DOUTPUT=${RTM_BUNDLED_LICENSES_CC}
            "-DLICENSES=${RTM_LICENSES}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_licenses.cmake"
    DEPENDS ${RTM_LICENSE_FILES}
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_licenses.cmake"
    VERBATIM
)

set(MONITOR_SRCS
    ${OS_MAIN_SOURCE}
    ${CMAKE_CURRENT_SOURCE_DIR}/curve_list.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/distribution.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/editor.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/envelope.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/inspector.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/log.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/log_page.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/main_window.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/metadata_page.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/overview.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/plot.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/serie.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/shell.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/spikes.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/theme.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/workspace.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/fonts.cc
    ${RTM_BUNDLED_FONTS_CC}
    ${RTM_BUNDLED_LICENSES_CC}
    )
add_executable(rtm_gui ${MONITOR_SRCS})
set_target_properties(rtm_gui implot PROPERTIES CXX_STANDARD 23)
target_include_directories(rtm_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rtm_gui PRIVATE implot rtm argparse::argparse)

if (SKBUILD)
    install(TARGETS rtm_gui DESTINATION ${SKBUILD_SCRIPTS_DIR})
endif()
