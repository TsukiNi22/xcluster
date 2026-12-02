cmake_minimum_required(VERSION 3.20)
set(TARGET xcluster)
set(CMAKE_CXX_COMPILER clang++)
project(${TARGET} VERSION 1.10.1 LANGUAGES CXX)

# =========================
# Compilateur & Standard
# =========================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # Moderne compilation -fPIE
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Optimized) # Installed by setup.sh: optimized by default
endif()

# =========================
# Requirement
# =========================
find_package(utils 5.0.0 CONFIG REQUIRED) # Check utils dependencies existance
find_package(nlohmann_json 3.10 CONFIG REQUIRED) # stream-json of claude, MCP, state files
find_package(tomlplusplus 3.0 CONFIG REQUIRED) # config.toml
find_package(Threads REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter) # the release notes (CHANGELOG.md) and the map of the help (docs/site) generated
find_package(OpenSSL QUIET) # https of the web access (the microphone of the page needs it), optional
option(CLUSTER_GUI "Build the Qt6 window front-end (when Qt6 Widgets is found)" ON)
if(CLUSTER_GUI)
    find_package(Qt6 6.2 COMPONENTS Widgets QUIET) # window front-end, optional
endif()
find_program(CCACHE_PROGRAM ccache) # Used for cache during compilation
if (CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# Memory of the build: at most BUILD_JOBS compilations at once (a clang of these sources: up to ~0.8 GB), from BUILD_MEMORY_MB
# (default 4 GB, at most half the memory of the computer); any -j goes through the gate (a make -j alone starts them all)
set(BUILD_MEMORY_MB 4096 CACHE STRING "Memory the compilations may take at once (MB)")
set(BUILD_JOBS "" CACHE STRING "Compilations at once (empty: from BUILD_MEMORY_MB)")
cmake_host_system_information(RESULT TOTAL_MEMORY_MB QUERY TOTAL_PHYSICAL_MEMORY)
math(EXPR HALF_MEMORY_MB "${TOTAL_MEMORY_MB} / 2")
set(GATE_MEMORY_MB ${BUILD_MEMORY_MB})
if (GATE_MEMORY_MB GREATER HALF_MEMORY_MB)
    set(GATE_MEMORY_MB ${HALF_MEMORY_MB})
endif()
math(EXPR GATE_JOBS "${GATE_MEMORY_MB} / 800")
if (BUILD_JOBS)
    set(GATE_JOBS ${BUILD_JOBS})
elseif (GATE_JOBS LESS 1)
    set(GATE_JOBS 1)
endif()
find_program(FLOCK_PROGRAM flock)
if (FLOCK_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_CURRENT_SOURCE_DIR}/cmake/jobs-gate.sh ${GATE_JOBS} ${CMAKE_BINARY_DIR}/jobs-gate ${CCACHE_PROGRAM})
    message(STATUS "xcluster: ${GATE_JOBS} compilations at once at most (BUILD_MEMORY_MB=${BUILD_MEMORY_MB}, BUILD_JOBS to force)")
endif()

# FTXUI (terminal front-end): not packaged on Fedora, fetched at a fixed version; optimized like the code here (Optimized is a build type of ours: CMake has
# no flags for it, FTXUI was built at -O0: every frame of the terminal, every key)
set(CMAKE_CXX_FLAGS_OPTIMIZED "-O2 -pipe -DNDEBUG")
include(FetchContent)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
    GIT_TAG v6.1.9
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(ftxui)

# =========================
# Warnings
# =========================
add_compile_options(
    -W
    -Wall
    -Wextra
    -Wpedantic
    -Wunused-parameter
    -Wshadow
    -Wuninitialized
    -Wno-pass-failed # the "#pragma GCC unroll" of std::find in libstdc++ 16: "loop not unrolled" says nothing of this code
)

# =========================
# Sources
# =========================
set(SRC
    # Entry
    src/cluster/main.cpp

    # Core
    src/cluster/Core.cpp
    src/cluster/Core-Completion.cpp
    src/cluster/Config.cpp
    src/cluster/Auth.cpp
    src/cluster/Tools.cpp
    src/cluster/Docs.cpp
    src/cluster/Name.cpp

    # Core (sub-part: sessions)
    src/cluster/Session.cpp
    src/cluster/Manager.cpp
    src/cluster/Manager-Tasks.cpp
    src/cluster/Manager-Schedules.cpp
    src/cluster/Cron.cpp
    src/cluster/Manager-Push.cpp
    src/cluster/Manager-Jobs.cpp
    src/cluster/Orchestrator.cpp
    src/cluster/Orchestrator-Control.cpp
    src/cluster/Orchestrator-Settings.cpp
    src/cluster/Hardware.cpp
    src/cluster/RunProfile.cpp
    src/cluster/Manager-Usage.cpp
    src/cluster/Manager-Describe.cpp
    src/cluster/Taxonomy.cpp
    src/cluster/Manager-Taxonomy.cpp
    src/cluster/Manager-Method.cpp
    src/cluster/Manager-Groups.cpp
    src/cluster/Manager-Replica.cpp
    src/cluster/Prompt.cpp
    src/cluster/PromptNav.cpp
    src/cluster/PromptStash.cpp
    src/cluster/Rewind.cpp
    src/cluster/Match.cpp
    src/cluster/Origin.cpp
    src/cluster/Requirements.cpp
    src/cluster/Progress.cpp
    src/cluster/Services.cpp
    src/cluster/Showcase.cpp
    src/cluster/Demo.cpp
    src/cluster/Simple.cpp
    src/cluster/StartMenu.cpp
    src/cluster/Supervisor.cpp
    src/cluster/Profiles.cpp
    src/cluster/Stats.cpp
    src/cluster/Plugins.cpp
    src/cluster/Policy.cpp
    src/cluster/Method.cpp
    src/cluster/Manager-Policy.cpp
    src/cluster/Manager-Upgrade.cpp
    src/cluster/Usage.cpp
    src/cluster/WebTty.cpp
    src/cluster/Vt.cpp
    src/cluster/Manager-External.cpp
    src/cluster/Asking.cpp
    src/cluster/Display.cpp
    src/cluster/Attachments.cpp
    src/cluster/Icons.cpp
    src/cluster/External.cpp
    src/cluster/Store.cpp
    src/cluster/Git.cpp
    src/cluster/Models.cpp
    src/cluster/Voice.cpp
    src/cluster/Vocabulary.cpp
    src/cluster/VoiceEngines.cpp
    src/cluster/Web.cpp
    src/cluster/WebVoice.cpp

    # Core (sub-part: control)
    src/cluster/Control.cpp
    src/cluster/Mcp.cpp
    src/cluster/Actions.cpp
    src/cluster/Settings.cpp
    src/cluster/Editor.cpp
    src/cluster/Reveal.cpp
    src/cluster/Service.cpp
    src/cluster/Machine.cpp
    src/cluster/Worker.cpp

    # Front-ends
    src/cluster/ui/Tty.cpp
    src/cluster/ui/LineEditor.cpp
    src/cluster/ui/TtyGraph.cpp
    src/cluster/ui/Popup.cpp
    src/cluster/ui/RewindChooser.cpp
    src/cluster/ui/StashPopup.cpp
)
set(CLUSTER_WITH_GUI OFF)
if(CLUSTER_GUI AND Qt6Widgets_FOUND)
    set(CLUSTER_WITH_GUI ON)
    list(APPEND SRC src/cluster/ui/Gui.cpp)
endif()
add_executable(${TARGET} ${SRC})
target_compile_options(${TARGET} PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/JsonAssert.hpp") # the asserts of nlohmann::json: exceptions, never undefined behaviour

# xcluster-run: the wrapper of a heavy command (resource orchestrator), a small binary of its own installed next to xcluster
add_executable(xcluster-run src/run/xcluster-run.cpp src/cluster/RunProfile.cpp)
target_include_directories(xcluster-run PRIVATE include)
target_compile_options(xcluster-run PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/JsonAssert.hpp")
target_link_libraries(xcluster-run PRIVATE nlohmann_json::nlohmann_json)

# =========================
# Special Targets
# =========================
# Default system prompts (global session, sub-sessions) and default config, embedded (written once in the config folder)
set(TEMPLATES_HEADER "// Generated by the CMakeLists.txt of xcluster from templates/, do not edit\n#pragma once\n#include <string_view>\n#include <string>\nnamespace cluster::templates {\n")
foreach(NAME_FILE "GLOBAL_PROMPT=global.md" "SESSIONS_PROMPT=sessions.md" "RENDERING=rendering.md" "ROUTING=routing.md" "VOCABULARY=vocabulary.txt" "VOICE_WORDS=voice-words.txt" "CONFIG=config.toml" "WAKE_SCRIPT=wake.py" "WEB_PAGE=web.html" "TTY_PAGE=tty.html")
    string(REPLACE "=" ";" PARTS ${NAME_FILE})
    list(GET PARTS 0 VAR_NAME)
    list(GET PARTS 1 FILE_NAME)
    file(READ "${CMAKE_SOURCE_DIR}/templates/${FILE_NAME}" CONTENT)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/templates/${FILE_NAME}")
    string(LENGTH "${CONTENT}" CONTENT_LENGTH)
    if(CONTENT_LENGTH LESS 60000)
        string(APPEND TEMPLATES_HEADER "inline constexpr std::string_view ${VAR_NAME} = R\"XTPL(${CONTENT})XTPL\";\n")
    else()
        # longer than a literal may be (64 KB): its parts joined once at the start
        string(APPEND TEMPLATES_HEADER "inline const std::string ${VAR_NAME} = std::string()")
        foreach(START RANGE 0 ${CONTENT_LENGTH} 30000)
            string(SUBSTRING "${CONTENT}" ${START} 30000 PART)
            string(APPEND TEMPLATES_HEADER "\n    + R\"XTPL(${PART})XTPL\"")
        endforeach()
        string(APPEND TEMPLATES_HEADER ";\n")
    endif()
endforeach()
# The contextual help: the screens of the app and their page of the online documentation ([contexts] of the site config)
set(DOCS_SITE_CONFIG ${CMAKE_SOURCE_DIR}/docs/site/site.toml)
if(NOT EXISTS ${DOCS_SITE_CONFIG})
    set(DOCS_SITE_CONFIG ${CMAKE_SOURCE_DIR}/docs/site/config.toml)
endif()
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_docs_map.py ${DOCS_SITE_CONFIG} ${CMAKE_BINARY_DIR}/generated/docs-map.json
    RESULT_VARIABLE DOCS_MAP_RESULT
)
if(NOT DOCS_MAP_RESULT EQUAL 0)
    message(FATAL_ERROR "xcluster: the map of the contextual help could not be generated from ${DOCS_SITE_CONFIG}")
endif()
file(READ ${CMAKE_BINARY_DIR}/generated/docs-map.json DOCS_MAP)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DOCS_SITE_CONFIG} ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_docs_map.py)
string(APPEND TEMPLATES_HEADER "inline constexpr std::string_view DOCS_MAP = R\"XTPL(${DOCS_MAP})XTPL\";\n")
string(APPEND TEMPLATES_HEADER "}\n")
file(WRITE ${CMAKE_BINARY_DIR}/generated/cluster/Templates.hpp "${TEMPLATES_HEADER}")

# The documentation: online (the gh-pages of the repository, built from docs/site), opened by the interfaces, /docs of the web access sent there
set(XCLUSTER_DOCS_URL "https://tsukini22.github.io/xcluster/docs/" CACHE STRING "Address of the online documentation (ends with /)")
target_compile_definitions(${TARGET} PRIVATE CLUSTER_DOCS_URL="${XCLUSTER_DOCS_URL}")
execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} rev-parse --short HEAD OUTPUT_VARIABLE CLUSTER_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT CLUSTER_COMMIT)
    set(CLUSTER_COMMIT "unknown")
endif()
# The release notes: the entries of the last versions of the CHANGELOG.md, embedded; an older core reads them from this binary (--notes) to tell
# what it brings in its update popup
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_notes.py ${CMAKE_SOURCE_DIR}/CHANGELOG.md ${CMAKE_BINARY_DIR}/generated/cluster/Notes.hpp
    RESULT_VARIABLE NOTES_RESULT
)
if(NOT NOTES_RESULT EQUAL 0)
    message(FATAL_ERROR "xcluster: the release notes could not be generated from CHANGELOG.md")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/CHANGELOG.md ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_notes.py)
target_compile_definitions(${TARGET} PRIVATE CLUSTER_COMMIT="${CLUSTER_COMMIT}")
# The sources of the Android app (xcluster app build): installed in <prefix>/share/xcluster/android, else this source tree
target_compile_definitions(${TARGET} PRIVATE CLUSTER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# =========================
# Dependencies
# =========================
target_include_directories(${TARGET} PRIVATE include ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(${TARGET} PRIVATE CLUSTER_VERSION="${PROJECT_VERSION}")
if(OpenSSL_FOUND)
    target_link_libraries(${TARGET} PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    target_compile_definitions(${TARGET} PRIVATE CLUSTER_TLS)
endif()
target_link_libraries(${TARGET} PRIVATE
    utils::utils
    nlohmann_json::nlohmann_json
    tomlplusplus::tomlplusplus
    Threads::Threads
    util
    ftxui::screen
    ftxui::dom
    ftxui::component
)
if(CLUSTER_WITH_GUI)
    target_compile_definitions(${TARGET} PRIVATE CLUSTER_GUI=1)
    target_link_libraries(${TARGET} PRIVATE Qt6::Widgets)
    message(STATUS "xcluster: window front-end (Qt6) enabled")
else()
    message(STATUS "xcluster: window front-end disabled (Qt6 Widgets not found or CLUSTER_GUI=OFF)")
endif()

# =========================
# Modes
# =========================
target_compile_options(${TARGET} PRIVATE
    $<$<CONFIG:Debug>:-g -ggdb3>
    $<$<CONFIG:Asan>:-fsanitize=address,undefined -fno-omit-frame-pointer -g -ggdb3>
    $<$<CONFIG:Optimized>:-O2 -pipe -DNDEBUG>
)
target_link_options(${TARGET} PRIVATE
    $<$<CONFIG:Asan>:-fsanitize=address,undefined>
)
target_compile_options(xcluster-run PRIVATE
    $<$<CONFIG:Debug>:-g -ggdb3>
    $<$<CONFIG:Optimized>:-O2 -pipe -DNDEBUG>
)

# =========================
# Tests
# =========================
# The unit test of the line editor (no framework, exit code 0 = ok): cmake -DCLUSTER_TESTS=ON, then the target line_editor_test
option(CLUSTER_TESTS "Build the unit tests (tests/*.cpp)" OFF)
if(CLUSTER_TESTS)
    set(TEST_SRC ${SRC})
    list(FILTER TEST_SRC EXCLUDE REGEX "/(main|Tty|Gui|Docs)\\.cpp$")
    add_executable(line_editor_test tests/line_editor.cpp ${TEST_SRC})
    target_include_directories(line_editor_test PRIVATE include ${CMAKE_BINARY_DIR}/generated)
    target_compile_options(line_editor_test PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/JsonAssert.hpp")
    target_compile_definitions(line_editor_test PRIVATE CLUSTER_VERSION="${PROJECT_VERSION}" CLUSTER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    target_link_libraries(line_editor_test PRIVATE utils::utils nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus Threads::Threads util ftxui::screen ftxui::dom ftxui::component)
    if(OpenSSL_FOUND)
        target_link_libraries(line_editor_test PRIVATE OpenSSL::SSL OpenSSL::Crypto)
        target_compile_definitions(line_editor_test PRIVATE CLUSTER_TLS)
    endif()
    # the files of the front-ends that main() starts are not linked: what only they define is never called by this test
    target_link_options(line_editor_test PRIVATE -Wl,--unresolved-symbols=ignore-all)
endif()


# =========================
# Installation
# =========================
include(GNUInstallDirs) # load variable used for installation

# Binary
install(TARGETS ${TARGET} xcluster-run
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT bin
)

# The sources of the Android app, built on the computer by xcluster app build (its own signing key)
install(DIRECTORY android/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/xcluster/android COMPONENT bin
    USE_SOURCE_PERMISSIONS
)
