cmake_minimum_required(VERSION 3.20)
set(TARGET xcluster)
if(NOT DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++) # -DCMAKE_CXX_COMPILER wins
endif()
project(${TARGET} VERSION 3.24.3 LANGUAGES CXX)

# =========================
# Options
# =========================
# An executable only (xcluster and its helper xcluster-run), Linux: the packages xcluster-op / -db / -as and the global xcluster,
# each one in the stable and the -pre channel
option(XCLUSTER_GUI "Build the Qt6 window front-end (when Qt6 Widgets is found)" ON)

# Package building (set by the package_release target)
option(XCLUSTER_PACKAGE "Build global package" OFF)
option(XCLUSTER_APP "Build the Android app at the install (cmake --install: the Android SDK and a JDK found)" ON)
option(XCLUSTER_STABLE_RELEASE "Channel as stable release" OFF)
option(BUILD_TESTS "Build unit tests" OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Optimized) # A plain build: the optimized one
endif()

# =========================
# Compilateur & Standard
# =========================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}) # TARGET destination
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # Moderne compilation -fPIE

# =========================
# Requirement
# =========================
set(LIBUTILS_VERSION 5.0.0) # Minimal libutils (its own major only)
find_package(utils ${LIBUTILS_VERSION} CONFIG REQUIRED) # Check utils dependencies existance
find_package(nlohmann_json 3.10 CONFIG REQUIRED) # stream-json of claude, MCP, state files
find_package(tomlplusplus 3.0 CONFIG REQUIRED) # config.toml
find_package(Threads REQUIRED)
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter) # the release notes (CHANGELOG.md) and the map of the help (docs/site) generated; 3.11: tomllib
find_package(OpenSSL QUIET) # https of the web access (the microphone of the page needs it), optional
if(XCLUSTER_GUI)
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
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_CURRENT_SOURCE_DIR}/cmake/jobs-gate.sh ${GATE_JOBS} ${CMAKE_BINARY_DIR}/jobs-gate ${CMAKE_CXX_COMPILER_LAUNCHER}) # ccache when found
    message(STATUS "xcluster: ${GATE_JOBS} compilations at once at most (BUILD_MEMORY_MB=${BUILD_MEMORY_MB}, BUILD_JOBS to force)")
endif()

# FTXUI (terminal front-end): not packaged on Fedora, fetched at a fixed version and linked statically; optimized like the code here
# (Optimized is a build type of ours: CMake has no flags for it, FTXUI was built at -O0: every frame of the terminal, every key)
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
    PATCH_COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/patch_ftxui.py # no wake-up of an idle screen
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
    src/cluster/app/main.cpp

    # Core
    src/cluster/app/core/Core.cpp
    src/cluster/app/core/Front.cpp
    src/cluster/app/core/Commands.cpp
    src/cluster/app/Core-Completion.cpp
    src/cluster/config/Config.cpp
    src/cluster/session/Context.cpp
    src/cluster/agent/Auth.cpp
    src/cluster/base/tools/Paths.cpp
    src/cluster/base/tools/Text.cpp
    src/cluster/base/tools/Paste.cpp
    src/cluster/base/tools/Format.cpp
    src/cluster/base/tools/Process.cpp
    src/cluster/base/tools/Models.cpp
    src/cluster/base/tools/Upgrade.cpp
    src/cluster/base/tools/Files.cpp
    src/cluster/base/tools/Memory.cpp
    src/cluster/base/tools/Shared.cpp
    src/cluster/base/tools/Debug.cpp
    src/cluster/base/tools/Regex.cpp
    src/cluster/app/Docs.cpp
    src/cluster/app/Name.cpp
    src/cluster/app/Apk.cpp

    # Core (sub-part: sessions)
    src/cluster/session/live/Session.cpp
    src/cluster/session/live/Claude.cpp
    src/cluster/session/live/Process.cpp
    src/cluster/session/live/Backends.cpp
    src/cluster/session/live/Transcript.cpp
    src/cluster/session/live/Agents.cpp
    src/cluster/session/live/Send.cpp
    src/cluster/session/live/Answer.cpp
    src/cluster/session/live/Settings.cpp
    src/cluster/session/live/History.cpp
    src/cluster/session/live/Stop.cpp
    src/cluster/session/live/Handover.cpp
    src/cluster/manager/core/Spawn.cpp
    src/cluster/manager/core/Manager.cpp
    src/cluster/manager/core/Events.cpp
    src/cluster/manager/core/Turns.cpp
    src/cluster/manager/core/Sessions.cpp
    src/cluster/manager/core/Warm.cpp
    src/cluster/manager/core/Global.cpp
    src/cluster/manager/core/Notify.cpp
    src/cluster/manager/Manager-Tasks.cpp
    src/cluster/manager/Manager-Schedules.cpp
    src/cluster/manager/Manager-Stall.cpp
    src/cluster/manager/Manager-Handover.cpp
    src/cluster/base/Cron.cpp
    src/cluster/manager/Manager-Push.cpp
    src/cluster/manager/Manager-Review.cpp
    src/cluster/manager/Manager-Connectors.cpp
    src/cluster/manager/Manager-Images.cpp
    src/cluster/manager/Manager-Jobs.cpp
    src/cluster/manager/Manager-Notes.cpp
    src/cluster/manager/Manager-Tree.cpp
    src/cluster/orchestrator/Orchestrator.cpp
    src/cluster/orchestrator/Orchestrator-Control.cpp
    src/cluster/orchestrator/Orchestrator-Settings.cpp
    src/cluster/orchestrator/Hardware.cpp
    src/cluster/orchestrator/RunProfile.cpp
    src/cluster/manager/Manager-Usage.cpp
    src/cluster/manager/Manager-Autonome.cpp
    src/cluster/voice/Translate.cpp
    src/cluster/manager/Manager-Describe.cpp
    src/cluster/session/Taxonomy.cpp
    src/cluster/manager/Manager-Taxonomy.cpp
    src/cluster/manager/Manager-Method.cpp
    src/cluster/manager/Manager-Groups.cpp
    src/cluster/manager/Manager-Replica.cpp
    src/cluster/manager/sync/Delta.cpp
    src/cluster/session/Prompt.cpp
    src/cluster/session/PromptNav.cpp
    src/cluster/session/PromptStash.cpp
    src/cluster/session/Rewind.cpp
    src/cluster/base/Match.cpp
    src/cluster/session/Origin.cpp
    src/cluster/config/Requirements.cpp
    src/cluster/session/Progress.cpp
    src/cluster/manager/Services.cpp
    src/cluster/app/Showcase.cpp
    src/cluster/ui/Cells.cpp
    src/cluster/ui/background/Data.cpp
    src/cluster/ui/background/Layout.cpp
    src/cluster/ui/vision/Data.cpp
    src/cluster/ui/vision/Layout.cpp
    src/cluster/ui/vision/Svg.cpp
    src/cluster/agent/Helper.cpp
    src/cluster/desktop/Clipboard.cpp
    src/cluster/agent/Improve.cpp
    src/cluster/app/Demo.cpp
    src/cluster/ui/Simple.cpp
    src/cluster/app/StartMenu.cpp
    src/cluster/app/supervisor/Tty.cpp
    src/cluster/app/supervisor/Supervisor.cpp
    src/cluster/app/supervisor/Agents.cpp
    src/cluster/config/Profiles.cpp
    src/cluster/usage/Stats.cpp
    src/cluster/usage/TokenStats.cpp
    src/cluster/usage/Burn.cpp
    src/cluster/usage/Shares.cpp
    src/cluster/tools/ToolManager.cpp
    src/cluster/tools/ToolDuplicates.cpp
    src/cluster/tools/CodeMode.cpp
    src/cluster/tools/CodeExternal.cpp
    src/cluster/tools/CodeMode-Settings.cpp
    src/cluster/tools/Skills.cpp
    src/cluster/tools/Plugins.cpp
    src/cluster/tools/Aliases.cpp
    src/cluster/manager/Policy.cpp
    src/cluster/session/Tree.cpp
    src/cluster/base/Paths.cpp
    src/cluster/manager/Method.cpp
    src/cluster/manager/Manager-Policy.cpp
    src/cluster/manager/Manager-Upgrade.cpp
    src/cluster/usage/Usage.cpp
    src/cluster/web/WebTty.cpp
    src/cluster/term/Vt.cpp
    src/cluster/manager/Manager-External.cpp
    src/cluster/ask/asking/Moves.cpp
    src/cluster/ask/asking/Own.cpp
    src/cluster/ask/asking/Fill.cpp
    src/cluster/ask/asking/Asking.cpp
    src/cluster/ask/asking/Chat.cpp
    src/cluster/ask/asking/Cancel.cpp
    src/cluster/ask/asking/Answers.cpp
    src/cluster/ask/AskLayout.cpp
    src/cluster/session/Display.cpp
    src/cluster/session/Attachments.cpp
    src/cluster/session/Pictures.cpp
    src/cluster/desktop/Icons.cpp
    src/cluster/session/Embedded.cpp
    src/cluster/session/External.cpp
    src/cluster/manager/Store.cpp
    src/cluster/base/Git.cpp
    src/cluster/agent/Models.cpp
    src/cluster/voice/Voice.cpp
    src/cluster/voice/Vocabulary.cpp
    src/cluster/voice/VoiceLogic.cpp
    src/cluster/voice/VoiceEngines.cpp
    src/cluster/web/server/Io.cpp
    src/cluster/web/server/Trust.cpp
    src/cluster/web/server/Requests.cpp
    src/cluster/web/server/Network.cpp
    src/cluster/web/server/Socket.cpp
    src/cluster/web/server/Web.cpp
    src/cluster/web/server/Tls.cpp
    src/cluster/voice/WebVoice.cpp

    # Core (sub-part: control)
    src/cluster/control/server/Control.cpp
    src/cluster/control/server/Gate.cpp
    src/cluster/control/server/Jobs.cpp
    src/cluster/control/server/Commands.cpp
    src/cluster/control/server/Handle.cpp
    src/cluster/control/Mcp.cpp
    src/cluster/control/McpHelp.cpp
    src/cluster/ui/actions/Actions.cpp
    src/cluster/ui/actions/Refs.cpp
    src/cluster/ui/actions/Slash.cpp
    src/cluster/ui/actions/Markdown.cpp
    src/cluster/ui/actions/Marks.cpp
    src/cluster/ui/actions/Completion.cpp
    src/cluster/ui/actions/Info.cpp
    src/cluster/ui/actions/Popup.cpp
    src/cluster/config/settings/Settings.cpp
    src/cluster/config/settings/Pages.cpp
    src/cluster/config/settings/Keys.cpp
    src/cluster/ui/Editor.cpp
    src/cluster/session/Reveal.cpp
    src/cluster/desktop/Service.cpp
    src/cluster/desktop/Machine.cpp
    src/cluster/base/Worker.cpp

    # Front-ends
    src/cluster/ui/tty/Tty.cpp
    src/cluster/ui/tty/app/Run.cpp
    src/cluster/ui/tty/app/Helpers.cpp
    src/cluster/ui/tty/input/Events.cpp
    src/cluster/ui/tty/input/Shortcuts.cpp
    src/cluster/ui/tty/input/Mouse.cpp
    src/cluster/ui/tty/input/Paste.cpp
    src/cluster/ui/tty/prompt/Prompt.cpp
    src/cluster/ui/tty/prompt/Editing.cpp
    src/cluster/ui/tty/prompt/Rewind.cpp
    src/cluster/ui/tty/prompt/Improve.cpp
    src/cluster/ui/tty/view/Frame.cpp
    src/cluster/ui/tty/view/Sessions.cpp
    src/cluster/ui/tty/view/Transcript.cpp
    src/cluster/ui/tty/view/Markdown.cpp
    src/cluster/ui/tty/view/Panels.cpp
    src/cluster/ui/tty/view/Agents.cpp
    src/cluster/ui/tty/view/Voice.cpp
    src/cluster/ui/tty/popup/Modal.cpp
    src/cluster/ui/tty/popup/Ask.cpp
    src/cluster/ui/tty/popup/AskView.cpp
    src/cluster/ui/tty/popup/Forms.cpp
    src/cluster/ui/tty/page/Settings.cpp
    src/cluster/ui/tty/page/SettingsKeys.cpp
    src/cluster/ui/tty/page/Services.cpp
    src/cluster/ui/tty/page/Plugins.cpp
    src/cluster/ui/tty/page/Tasks.cpp
    src/cluster/ui/tty/page/Simple.cpp
    src/cluster/ui/tty/LineEditor.cpp
    src/cluster/ui/tty/TtyGraph.cpp
    src/cluster/ui/tty/TtyVision.cpp
    src/cluster/ui/tty/TtyBackground.cpp
    src/cluster/ui/tty/TtyCells.cpp
    src/cluster/ui/tty/Popup.cpp
    src/cluster/ui/tty/RewindChooser.cpp
    src/cluster/ui/tty/StashPopup.cpp
)
set(SRC_GUI
    src/cluster/ui/gui/Gui.cpp
    src/cluster/ui/gui/app/Helpers.cpp
    src/cluster/ui/gui/app/Rebuild.cpp
    src/cluster/ui/gui/app/Tick.cpp
    src/cluster/ui/gui/app/Window.cpp
    src/cluster/ui/gui/hub/HubView.cpp
    src/cluster/ui/gui/input/Shortcuts.cpp
    src/cluster/ui/gui/page/Settings.cpp
    src/cluster/ui/gui/popup/Ask.cpp
    src/cluster/ui/gui/popup/Dialogs.cpp
    src/cluster/ui/gui/popup/Menus.cpp
    src/cluster/ui/gui/popup/Plugins.cpp
    src/cluster/ui/gui/popup/Tasks.cpp
    src/cluster/ui/gui/popup/Web.cpp
    src/cluster/ui/gui/prompt/FieldEdit.cpp
    src/cluster/ui/gui/prompt/Improve.cpp
    src/cluster/ui/gui/prompt/PromptEdit.cpp
    src/cluster/ui/gui/view/Agents.cpp
    src/cluster/ui/gui/view/Charts.cpp
    src/cluster/ui/gui/view/Html.cpp
    src/cluster/ui/gui/view/SessionView.cpp
    src/cluster/ui/gui/view/Simple.cpp
    src/cluster/ui/gui/view/TermView.cpp
    src/cluster/ui/gui/view/Transcript.cpp
    src/cluster/ui/gui/view/Widgets.cpp
)
set(XCLUSTER_WITH_GUI OFF)
if(XCLUSTER_GUI AND Qt6Widgets_FOUND)
    set(XCLUSTER_WITH_GUI ON)
    list(APPEND SRC ${SRC_GUI})
endif()

# Helper: the wrapper of a heavy command (resource orchestrator), a small binary of its own installed next to xcluster
set(SRC_RUN
    src/run/xcluster-run.cpp
    src/cluster/orchestrator/RunProfile.cpp
)

# Helper: the MCP server of a session, one per agent (what it needs taken from the core, nothing of the window or the web)
set(SRC_MCP
    src/run/xcluster-mcp.cpp
)

# The core: the sources the tests link too, compiled once and shared with them; the front: what only xcluster links
set(FRONT_REGEX "/(main|Tty|Gui)\\.cpp$|/ui/(tty/(app|input|prompt|view|popup|page)|gui)/")
set(CORE_SRC ${SRC})
list(FILTER CORE_SRC EXCLUDE REGEX "${FRONT_REGEX}")
set(FRONT_SRC ${SRC})
list(FILTER FRONT_SRC INCLUDE REGEX "${FRONT_REGEX}")
add_library(xcluster_core OBJECT ${CORE_SRC})
add_executable(${TARGET} ${FRONT_SRC} $<TARGET_OBJECTS:xcluster_core>)
add_executable(xcluster-run ${SRC_RUN})
add_library(xcluster_static STATIC $<TARGET_OBJECTS:xcluster_core>)
set_target_properties(xcluster_static PROPERTIES LINKER_LANGUAGE CXX)
add_executable(xcluster-mcp ${SRC_MCP})
set(COMPILED_TARGETS ${TARGET} xcluster-run xcluster-mcp xcluster_core)

# =========================
# Special Targets
# =========================
# Default system prompts (global session, sub-sessions), default config and the pages of the web access, embedded (written once in the
# config folder, served by the core)
set(TEMPLATES_HEADER "// Generated by the CMakeLists.txt of xcluster from templates/, do not edit\n#pragma once\n#include <string_view>\n#include <string>\nnamespace cluster::templates {\n")
foreach(NAME_FILE "GLOBAL_PROMPT=global.md" "SESSIONS_PROMPT=sessions.md" "RENDERING=rendering.md" "ROUTING=routing.md" "LEAD_PROMPT=lead.md" "VOCABULARY=vocabulary.txt" "VOICE_WORDS=voice-words.txt" "CONFIG=config.toml" "WAKE_SCRIPT=wake.py" "IMAGES_SCRIPT=images.py" "TRANSLATE_SCRIPT=translate.py" "GLOSSARY=glossary.txt" "WEB_PAGE=web.html" "TTY_PAGE=tty.html")
    string(REPLACE "=" ";" PARTS ${NAME_FILE})
    list(GET PARTS 0 VAR_NAME)
    list(GET PARTS 1 FILE_NAME)
    file(READ "${CMAKE_SOURCE_DIR}/templates/${FILE_NAME}" CONTENT)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/templates/${FILE_NAME}")
    string(LENGTH "${CONTENT}" CONTENT_LENGTH)
    if(CONTENT_LENGTH LESS 60000)
        string(APPEND TEMPLATES_HEADER "inline constexpr std::string_view ${VAR_NAME} = R\"XTPL(${CONTENT})XTPL\";\n")
    else()
        # longer than a literal may be (64 KB): its parts joined once at the start, each cut after a line (never inside a UTF-8 character)
        string(APPEND TEMPLATES_HEADER "inline const std::string ${VAR_NAME} = std::string()")
        set(START 0)
        while(START LESS CONTENT_LENGTH)
            string(SUBSTRING "${CONTENT}" ${START} 30000 PART)
            string(LENGTH "${PART}" PART_LENGTH)
            math(EXPR END "${START} + ${PART_LENGTH}")
            if(END LESS CONTENT_LENGTH)
                string(FIND "${PART}" "\n" CUT REVERSE)
                if(CUT GREATER 0)
                    math(EXPR PART_LENGTH "${CUT} + 1")
                    string(SUBSTRING "${PART}" 0 ${PART_LENGTH} PART)
                endif()
            endif()
            string(APPEND TEMPLATES_HEADER "\n    + R\"XTPL(${PART})XTPL\"")
            math(EXPR START "${START} + ${PART_LENGTH}")
        endwhile()
        string(APPEND TEMPLATES_HEADER ";\n")
    endif()
endforeach()

# The contextual help: the screens of the app and their page of the online documentation ([contexts] of the site config)
set(DOCS_SITE_CONFIG ${CMAKE_SOURCE_DIR}/docs/site/site.toml)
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

# The documentation: online (the gh-pages of the repository, built from docs/site), opened by the interfaces, /docs of the web access sent there
set(XCLUSTER_DOCS_URL "https://tsukini22.github.io/xcluster/docs/" CACHE STRING "Address of the online documentation (ends with /)")
execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} rev-parse --short HEAD OUTPUT_VARIABLE XCLUSTER_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT XCLUSTER_COMMIT)
    set(XCLUSTER_COMMIT "unknown")
endif()

# =========================
# Release (build Debug, Asan & Optimized)
# =========================
cmake_host_system_information(RESULT XCLUSTER_DEFAULT_JOBS QUERY NUMBER_OF_LOGICAL_CORES)
set(XCLUSTER_JOBS ${XCLUSTER_DEFAULT_JOBS} CACHE STRING "Jobs of the inner builds of release / install_release / package_release (the gate above bounds them)")

add_custom_target(release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${XCLUSTER_JOBS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${XCLUSTER_JOBS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${XCLUSTER_JOBS}
    COMMENT "Building the debug versions Debug & Asan and the Optimized one (the executable at the root is the last one built)"
    VERBATIM
)
add_custom_target(install_release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel ${XCLUSTER_JOBS}
    COMMENT "Installing the Optimized version (one executable: the variants share its path)"
    VERBATIM
)

# Packages: one build per variant (-db, -as, -op), then the global one
add_custom_target(package_release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug -DXCLUSTER_PACKAGE=OFF
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${XCLUSTER_JOBS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan -DXCLUSTER_PACKAGE=OFF
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${XCLUSTER_JOBS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXCLUSTER_PACKAGE=OFF
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${XCLUSTER_JOBS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXCLUSTER_PACKAGE=ON
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${XCLUSTER_JOBS}
    COMMENT "Building the packages: the variants -db, -as, -op and the global one"
    VERBATIM
)

# =========================
# Dependencies
# =========================
set(XCLUSTER_LIBS
    utils::utils
    nlohmann_json::nlohmann_json
    tomlplusplus::tomlplusplus
    Threads::Threads
    util # forkpty
    ftxui::screen
    ftxui::dom
    ftxui::component
)
set(XCLUSTER_DEFINITIONS
    CLUSTER_VERSION="${PROJECT_VERSION}"
    CLUSTER_COMMIT="${XCLUSTER_COMMIT}"
    CLUSTER_DOCS_URL="${XCLUSTER_DOCS_URL}"
    CLUSTER_SOURCE_DIR="${CMAKE_SOURCE_DIR}" # the sources of the Android app (xcluster app build) when not installed
)
if(OpenSSL_FOUND)
    list(APPEND XCLUSTER_LIBS OpenSSL::SSL OpenSSL::Crypto)
    list(APPEND XCLUSTER_DEFINITIONS CLUSTER_TLS)
endif()
if(XCLUSTER_WITH_GUI)
    list(APPEND XCLUSTER_LIBS Qt6::Widgets)
    list(APPEND XCLUSTER_DEFINITIONS CLUSTER_GUI=1)
    message(STATUS "xcluster: window front-end (Qt6) enabled")
else()
    message(STATUS "xcluster: window front-end disabled (Qt6 Widgets not found or XCLUSTER_GUI=OFF)")
endif()
target_link_libraries(${TARGET} PRIVATE ${XCLUSTER_LIBS})
target_compile_definitions(${TARGET} PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(xcluster_core PRIVATE ${XCLUSTER_LIBS})
target_compile_definitions(xcluster_core PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(xcluster-run PRIVATE nlohmann_json::nlohmann_json)
# a static library: only the objects MCP refers to, only the shared libraries these objects need
target_link_libraries(xcluster-mcp PRIVATE xcluster_static ${XCLUSTER_LIBS})
target_compile_definitions(xcluster-mcp PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_options(xcluster-mcp PRIVATE -Wl,--as-needed)

# Unit tests (after the libraries and definitions: they link the same ones)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# =========================
# Includes
# =========================
foreach(target ${COMPILED_TARGETS})
    target_include_directories(${target} PRIVATE include ${CMAKE_BINARY_DIR}/generated)
    target_compile_options(${target} PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp") # the asserts of nlohmann::json: exceptions, never undefined behaviour
endforeach()

# =========================
# Modes
# =========================
# No -march=native: the executable is distributed (packages)
foreach(target ${COMPILED_TARGETS})
    target_compile_options(${target} PRIVATE
        $<$<CONFIG:Debug>:-g -ggdb3>
        $<$<CONFIG:Asan>:-fsanitize=address,undefined -fno-omit-frame-pointer -g -ggdb3>
        $<$<CONFIG:Optimized>:-O2 -pipe -DNDEBUG>
    )
    target_link_options(${target} PRIVATE
        $<$<CONFIG:Asan>:-fsanitize=address,undefined>
    )
endforeach()

# =========================
# Installation
# =========================
if(NOT XCLUSTER_PACKAGE)
include(GNUInstallDirs) # load variable used for installation

# Executables (component bin): same path for every variant (packages in conflict)
install(TARGETS ${TARGET} xcluster-run xcluster-mcp
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT bin
)

# The sources of the Android app, built on the computer by xcluster app build (its own signing key)
install(DIRECTORY android/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/xcluster/android COMPONENT bin
    USE_SOURCE_PERMISSIONS
)

# license
install(
    FILES ${CMAKE_SOURCE_DIR}/LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${TARGET}
    COMPONENT bin
)

# Completion of the shells (component bin), generated by "xcluster --completion <shell>" after each build (its own folders: nothing
# written in the home of the build)
set(COMPLETION_DIR ${CMAKE_BINARY_DIR}/completion)
add_custom_command(TARGET ${TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${COMPLETION_DIR}
    COMMAND ${CMAKE_COMMAND} -E env ASAN_OPTIONS=detect_leaks=0 XCLUSTER_CONFIG_DIR=${COMPLETION_DIR}/config XCLUSTER_DATA_DIR=${COMPLETION_DIR}/data
        sh -c "$0 --completion bash > $1/xcluster && $0 --completion zsh > $1/_xcluster && $0 --completion fish > $1/xcluster.fish" $<TARGET_FILE:${TARGET}> ${COMPLETION_DIR}
    COMMENT "Generating the bash / zsh / fish completion of xcluster"
    VERBATIM
)
install(FILES ${COMPLETION_DIR}/xcluster DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions COMPONENT bin)
install(FILES ${COMPLETION_DIR}/_xcluster DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions COMPONENT bin)
install(FILES ${COMPLETION_DIR}/xcluster.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d COMPONENT bin)

# The Android app built with the binary installed (xcluster app build, in the data folder of the user: the web access serves it, xcluster app
# install puts it on a phone plugged in); its tools missing: told, the install goes on; never as root nor into a DESTDIR (a package: built by
# its first core, [web] app)
if(XCLUSTER_APP)
install(CODE "
    execute_process(COMMAND id -u OUTPUT_VARIABLE uid OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(\"\$ENV{DESTDIR}\" STREQUAL \"\" AND NOT uid STREQUAL \"0\")
        message(STATUS \"Building the Android app (xcluster app build)\")
        execute_process(COMMAND \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/${TARGET}\" app build RESULT_VARIABLE built ERROR_VARIABLE why)
        if(NOT built STREQUAL \"0\")
            message(STATUS \"The Android app not built: \${why}\")
        endif()
    endif()
" COMPONENT bin)
endif()

endif()
# =========================
# Utils
# =========================
add_custom_target(get_unregistered_files
    COMMAND bash ${CMAKE_SOURCE_DIR}/cmake/scripts/check_files.sh unregistered ${SRC} ${SRC_RUN} ${SRC_GUI}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

# =========================
# Package Building
# =========================
set(CPACK_PACKAGE_VENDOR "TsukiNi22")
set(CPACK_PACKAGE_CONTACT "contact@tsukini.studio")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")

set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION # folders owned by the shells and the system
    /usr/share/bash-completion
    /usr/share/bash-completion/completions
    /usr/share/zsh
    /usr/share/zsh/site-functions
    /usr/share/fish
    /usr/share/fish/vendor_completions.d
    /usr/share/licenses
)

# The shared libraries of a package are those of the system that builds it: the CI builds each format in its own distribution
# (RPM Fedora, DEB Debian, ARCH Arch Linux) and sets XCLUSTER_PACKAGE_FORMATS to this format
set(XCLUSTER_PACKAGE_FORMATS "" CACHE STRING "Formats of the packages: RPM, DEB, ARCH (empty: all of them)")
set(PACKAGE_FORMATS ${XCLUSTER_PACKAGE_FORMATS})
find_program(BSDTAR_PROGRAM bsdtar)
if(NOT PACKAGE_FORMATS)
    set(PACKAGE_FORMATS RPM DEB)
    if(BSDTAR_PROGRAM)
        list(APPEND PACKAGE_FORMATS ARCH)
    else()
        message(STATUS "Arch packages skipped: bsdtar (libarchive) not found")
    endif()
elseif("ARCH" IN_LIST PACKAGE_FORMATS AND NOT BSDTAR_PROGRAM)
    message(FATAL_ERROR "Arch packages need bsdtar (libarchive)")
endif()

# Arch Linux (pacman): CPack External generator, one .pkg.tar.zst per component written by cmake/package/CPackArch.cmake
set(CPACK_GENERATOR ${PACKAGE_FORMATS})
if("ARCH" IN_LIST PACKAGE_FORMATS)
    list(TRANSFORM CPACK_GENERATOR REPLACE "^ARCH$" "External")
    set(CPACK_EXTERNAL_ENABLE_STAGING ON)
    set(CPACK_EXTERNAL_PACKAGE_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/package/CPackArch.cmake")
endif()
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_SOURCE_DIR}/cmake/package/CPackProjectConfig.cmake") # prefix of each generator

# Package base: the executable <name>
set(PACKAGE_BIN "${TARGET}")

# Setup the channel name
if(XCLUSTER_STABLE_RELEASE)
    set(CHANNEL "")
    set(MIRROR_CHANNEL "-pre")
else()
    set(CHANNEL "-pre")
    set(MIRROR_CHANNEL "")
endif()

# Edit release value (run count)
if(XCLUSTER_STABLE_RELEASE)
    # A stable version should never have to be rebuild and should always be removed or marked as depreacted
    set(CPACK_RPM_PACKAGE_RELEASE "1")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
    set(CPACK_ARCH_PACKAGE_RELEASE "1")
elseif(DEFINED PACKAGE_RELEASE)
    set(CPACK_RPM_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_ARCH_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
else() # 0 is impossible for github.run_number
    set(CPACK_RPM_PACKAGE_RELEASE "0")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "0")
    set(CPACK_ARCH_PACKAGE_RELEASE "0")
endif()

# Version constraint of the packages of the same build: exact for a pre-release, minimal for a stable one
if(XCLUSTER_STABLE_RELEASE)
    set(RPM_SAME_VERSION ">= ${PROJECT_VERSION}")
    set(DEB_SAME_VERSION "(>= ${PROJECT_VERSION})")
    set(ARCH_SAME_VERSION ">=${PROJECT_VERSION}")
else()
    set(RPM_SAME_VERSION "= ${PROJECT_VERSION}-${CPACK_RPM_PACKAGE_RELEASE}")
    set(DEB_SAME_VERSION "(= ${PROJECT_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
    set(ARCH_SAME_VERSION "=${PROJECT_VERSION}-${CPACK_ARCH_PACKAGE_RELEASE}")
endif()

# Conflict between the stable & unstable channels of a package (the stable one obsoletes the -pre one)
macro(package_channel_conflict COMPONENT NAME)
    # COMPONENT: "" for the main package, else the component in upper case (BIN)
    if("${COMPONENT}" STREQUAL "")
        set(RPM_KEY "CPACK_RPM_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_PACKAGE")
    else()
        set(RPM_KEY "CPACK_RPM_${COMPONENT}_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_${COMPONENT}_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_${COMPONENT}_PACKAGE")
    endif()
    if(XCLUSTER_STABLE_RELEASE)
        # If a recent stable version exist the <package>-pre installation will result in the stable version
        set(${RPM_KEY}_OBSOLETES "${NAME}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
        set(${DEB_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
        set(${ARCH_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
    endif()
    set(${RPM_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_BREAKS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${ARCH_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
endmacro()

# Separate the executable from the global package
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_DEB_COMPONENT_INSTALL ON)
if(XCLUSTER_PACKAGE)
    # Global package: installs the default package (Optimized variant)
    set(CPACK_PACKAGE_NAME "${PACKAGE_BIN}${CHANNEL}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Project xcluster (global)")
    set(CPACK_COMPONENTS_ALL "")
    set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF) # In case~
    package_channel_conflict("" "${PACKAGE_BIN}")
    set(CPACK_RPM_PACKAGE_REQUIRES "${PACKAGE_BIN}-op${CHANNEL} ${RPM_SAME_VERSION}")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "${PACKAGE_BIN}-op${CHANNEL} ${DEB_SAME_VERSION}")
    set(CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_BIN}-op${CHANNEL}${ARCH_SAME_VERSION}")
else()
    # One variant of the executable: -db (Debug), -as (Asan), -op (Optimized, default)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(VARIANT "db")
        set(VARIANT_SUMMARY "debug")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Asan")
        set(VARIANT "as")
        set(VARIANT_SUMMARY "asan")
    else()
        set(VARIANT "op")
        set(VARIANT_SUMMARY "optimized")
    endif()
    set(CPACK_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}") # file name base: <base>-<variant>-<version>-<system>-<component>
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Project xcluster (${VARIANT_SUMMARY})")
    set(CPACK_COMPONENTS_ALL bin)

    # Executable: a single /usr/bin/xcluster -> the variants conflict with each other (one installed at a time)
    set(CPACK_RPM_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
    set(CPACK_DEBIAN_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
    set(CPACK_ARCH_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
    set(BIN_CONFLICTS "")
    foreach(other db as op)
        foreach(other_channel "" "-pre")
            if(NOT "${other}${other_channel}" STREQUAL "${VARIANT}${CHANNEL}")
                list(APPEND BIN_CONFLICTS "${PACKAGE_BIN}-${other}${other_channel}")
            endif()
        endforeach()
    endforeach()
    set(CPACK_ARCH_BIN_PACKAGE_CONFLICTS ${BIN_CONFLICTS}) # list
    list(JOIN BIN_CONFLICTS ", " BIN_CONFLICTS)
    if(XCLUSTER_STABLE_RELEASE)
        set(CPACK_RPM_BIN_PACKAGE_OBSOLETES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
        set(CPACK_DEBIAN_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
        set(CPACK_ARCH_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
    endif()
    set(CPACK_RPM_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")
    set(CPACK_DEBIAN_BIN_PACKAGE_BREAKS "${BIN_CONFLICTS}")
    set(CPACK_DEBIAN_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")

    # Shared libraries: found by the RPM auto requires; written for Debian and Arch (OpenSSL, toml++, Qt6 Widgets when the window is built)
    set(DEB_BIN_DEPENDS "libssl3 | libssl3t64, libtomlplusplus3 | libtomlplusplus3t64")
    set(CPACK_ARCH_BIN_PACKAGE_DEPENDS "openssl" "tomlplusplus")
    if(XCLUSTER_WITH_GUI)
        string(APPEND DEB_BIN_DEPENDS ", libqt6widgets6 | libqt6widgets6t64")
        list(APPEND CPACK_ARCH_BIN_PACKAGE_DEPENDS "qt6-base")
    endif()
    set(CPACK_DEBIAN_BIN_PACKAGE_DEPENDS "${DEB_BIN_DEPENDS}")

    # Python (the wake phrase of the voice), curl (the search of the online documentation), git (the repositories of the sessions)
    set(CPACK_RPM_BIN_PACKAGE_SUGGESTS "python3, curl, git")
    set(CPACK_DEBIAN_BIN_PACKAGE_SUGGESTS "python3, curl, git")
    set(CPACK_ARCH_BIN_PACKAGE_OPTDEPENDS "python: the wake phrase of the voice" "curl: the search of the online documentation" "git: the repositories of the sessions")
    if(VARIANT STREQUAL "db")
        string(APPEND CPACK_RPM_BIN_PACKAGE_SUGGESTS ", gdb") # Suggests the installation of gdb along side the debug version
        string(APPEND CPACK_DEBIAN_BIN_PACKAGE_SUGGESTS ", gdb")
        list(APPEND CPACK_ARCH_BIN_PACKAGE_OPTDEPENDS "gdb: debugging")
    endif()
endif()

# Arch (same names, channels and dependencies as the RPM / DEB, read by cmake/package/CPackArch.cmake)
set(CPACK_ARCH_PACKAGE_NAME ${CPACK_PACKAGE_NAME})
set(CPACK_ARCH_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY}")
set(CPACK_ARCH_PACKAGE_URL "https://github.com/TsukiNi22/xcluster")
set(CPACK_ARCH_PACKAGE_PACKAGER "${CPACK_PACKAGE_VENDOR} <${CPACK_PACKAGE_CONTACT}>")
set(CPACK_ARCH_PACKAGE_LICENSE "MIT")
set(CPACK_ARCH_PACKAGE_ARCHITECTURE "any") # global package
set(CPACK_ARCH_BIN_PACKAGE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")

# RPM
set(CPACK_RPM_PACKAGE_LICENSE "MIT")

# Debian
# Written: read from dpkg when unset, empty where it is missing, and apt ignores a package without an architecture
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
# Built on Debian: the versions of the shared libraries are read from the executable (dpkg-shlibdeps)
find_program(SHLIBDEPS_PROGRAM dpkg-shlibdeps)
if(SHLIBDEPS_PROGRAM AND EXISTS "/etc/debian_version")
    set(CPACK_DEBIAN_BIN_PACKAGE_SHLIBDEPS ON)
endif()
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "TsukiNi22")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/TsukiNi22/xcluster")
# Half the size of the default gzip: the packages repository takes no file over 100 MB
set(CPACK_DEBIAN_COMPRESSION_TYPE "xz")

include(CPack)
