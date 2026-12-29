# =========================
# Unit tests
# =========================
# unit_tests: the line editor (line_editor.cpp, no framework, exit code 0 = ok), linked with the objects of the core
# (xcluster_core, compiled once); the front-ends that main() starts are not linked: what only they define is never called
add_executable(unit_tests ui/line_editor.cpp ui/background_view.cpp ui/json_field.cpp ui/markdown_tables.cpp ui/vision_view.cpp usage/burn.cpp usage/shares.cpp session/change_cost.cpp session/pictures.cpp tools/aliases.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(unit_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(unit_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(unit_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(unit_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# marks_tests: the marks of a prompt and of the answers of a question, the #label completion (prompt_marks.cpp), built like unit_tests
add_executable(marks_tests ui/prompt_marks.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(marks_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(marks_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(marks_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(marks_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(marks_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# voice_tests: the decisions of the voice and of Ctrl+C (voice_logic.cpp), built like unit_tests
add_executable(voice_tests voice/voice_logic.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(voice_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(voice_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(voice_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(voice_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(voice_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# tree_tests: the session trees and their policies (session_tree.cpp), with the only source they need
add_executable(tree_tests session/session_tree.cpp ${CMAKE_SOURCE_DIR}/src/cluster/session/Tree.cpp)
target_include_directories(tree_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(tree_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(tree_tests PRIVATE ${XCLUSTER_LIBS})

# layout_tests: the layout of the question popup in the terminal (ask_layout.cpp), with the only source it needs
add_executable(layout_tests ask/ask_layout.cpp ${CMAKE_SOURCE_DIR}/src/cluster/ask/AskLayout.cpp)
target_include_directories(layout_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(layout_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(layout_tests PRIVATE ${XCLUSTER_LIBS})

# report_tests: what a session reports to the one who started it (Report.hpp, header only)
add_executable(report_tests session/report_rules.cpp)
target_include_directories(report_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(report_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(report_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(report_tests PRIVATE ${XCLUSTER_LIBS})

# shared_cache_tests: the outside facts shared by every instance (shared_cache.cpp), built like unit_tests
add_executable(shared_cache_tests agent/shared_cache.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(shared_cache_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(shared_cache_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(shared_cache_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(shared_cache_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(shared_cache_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# delta_sync_tests: what a front-end holds after syncs of the changes only (delta_sync.cpp), built like unit_tests
add_executable(delta_sync_tests session/delta_sync.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(delta_sync_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(delta_sync_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(delta_sync_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(delta_sync_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(delta_sync_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# embedded_tests: the bytes a display leaves in the log of its session, read back (embedded.cpp), built like unit_tests
add_executable(embedded_tests session/embedded.cpp $<TARGET_OBJECTS:xcluster_core>)
target_include_directories(embedded_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(embedded_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(embedded_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(embedded_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(embedded_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# =========================
# Modes
# =========================
foreach(test unit_tests marks_tests voice_tests tree_tests layout_tests report_tests shared_cache_tests delta_sync_tests embedded_tests)
    target_compile_options(${test} PRIVATE
        $<$<CONFIG:Debug>:-g -ggdb3>
        $<$<CONFIG:Asan>:-fsanitize=address,undefined -fno-omit-frame-pointer -g -ggdb3>
        $<$<CONFIG:Optimized>:-O2 -pipe -DNDEBUG>
    )
    target_link_options(${test} PRIVATE
        $<$<CONFIG:Asan>:-fsanitize=address,undefined>
    )
endforeach()

# =========================
# CTest
# =========================
# The checks of the binary (each one isolated: its own HOME, config, data, socket and ports), given the xcluster just built
add_test(NAME line_editor COMMAND unit_tests)
add_test(NAME session_tree COMMAND tree_tests)
add_test(NAME ask_layout COMMAND layout_tests)
add_test(NAME prompt_marks COMMAND marks_tests)
add_test(NAME voice_logic COMMAND voice_tests)
add_test(NAME report_rules COMMAND report_tests)
add_test(NAME shared_cache COMMAND shared_cache_tests)
add_test(NAME delta_sync COMMAND delta_sync_tests)
add_test(NAME embedded COMMAND embedded_tests)
# every check through it: its temporary folders and processes removed even when it fails, times out or was killed before
set(ISOLATED ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/harness/run_test.py)
foreach(check session/name app/docs)
    get_filename_component(script ${check} NAME)
    add_test(NAME ${script} COMMAND ${ISOLATED} bash ${CMAKE_CURRENT_SOURCE_DIR}/${check}.sh $<TARGET_FILE:${TARGET}>)
endforeach()
add_test(NAME heavy_shims COMMAND ${ISOLATED} bash ${CMAKE_CURRENT_SOURCE_DIR}/tasks/heavy_shims.sh $<TARGET_FILE:xcluster-run>)
set(CHECKS_AGENT auth_probe change_notes skills_mcp prompt_tools shared_connectors mcp_budget code_mode nudges tool_manager tool_rotation mcp_reconnect vision compress_sync helper improve providers duplicates model_header compact_sizes tool_help)
set(CHECKS_APP close_fast start_choice start_menu update_live)
set(CHECKS_ASK ask_tool ask_restart ask_update ask_categories ask_global_live ask_popup_sizes ask_field_paste autonomous_popup ask_cancel later_questions autonomous_block interrupt_blocked)
set(CHECKS_CONTROL command_shapes claude_settings_shape display_shapes session_link relay security_gates)
set(CHECKS_DESKTOP images android_app stay_awake translate_view glossary)
set(CHECKS_MANAGER delegate_reminder team_review autonome perm_to_global)
set(CHECKS_SESSION queue_taken queue_modes sub_global sent_short interrupt_prompt queue_step no_replay session_tree_state session_policy session_tree_change grandchild_permission new_session_form session_settings restart_restore labels_auto retry_message interrupt_stuck queue_protect kill_session remote_guard pictures_drivers replies_wait relaunch_prompt)
set(CHECKS_UI settings_popup_back history_chips turn_line wipe fold_click older_fill live_bottom kind_views context_popup path_links compact_popup category_search action_popup session_list prompt_modes table_render palette_search)
set(CHECKS_USAGE footprint context_parts usage_scopes usage_total slash_cost keep_warm_ttl token_stats live_usage keep_warm_cooled account_shared account_ledger token_label percent_windows usage_numbers live_numbers)
set(CHECKS_VOICE voice_release)
set(CHECKS_WEB web_fuzz page_categories page_send code_mode_page web_picture web_gate web_prompt_whole tables)
foreach(domain agent app ask control desktop manager session ui usage voice web)
    string(TOUPPER ${domain} upper)
    foreach(script ${CHECKS_${upper}})
        add_test(NAME ${script} COMMAND ${ISOLATED} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${domain}/${script}.py $<TARGET_FILE:${TARGET}>)
        set_tests_properties(${script} PROPERTIES ENVIRONMENT "XC_NO_TRANSLATE=1") # no translated view in what they read (translate_view turns it on)
    endforeach()
endforeach()
# the web page drawn by Firefox at three sizes (every size: tests/web/layout_audit.py by hand)
add_test(NAME layout_audit COMMAND ${ISOLATED} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/web/layout_audit.py $<TARGET_FILE:${TARGET}> --size 320x568,740x360,1280x800)
set_tests_properties(line_editor name docs close_fast command_shapes claude_settings_shape web_fuzz display_shapes PROPERTIES TIMEOUT 600)
if(CMAKE_BUILD_TYPE STREQUAL "Asan")
    # display_shapes caps the memory of the terminal, where the shadow of a sanitizer does not fit: any ASAN_OPTIONS tells it
    set_property(TEST display_shapes APPEND PROPERTY ENVIRONMENT "ASAN_OPTIONS=detect_leaks=1")
    set_property(TEST footprint APPEND PROPERTY ENVIRONMENT "XC_SANITIZED=1") # its limits are those of a plain build
    set_property(TEST older_fill APPEND PROPERTY ENVIRONMENT "XC_SANITIZED=1") # its heavy entries lighter: a slower terminal
endif()
set_tests_properties(layout_audit PROPERTIES TIMEOUT 1200)
# past its time: asked to end, so the runner removes what the check made (CMake 3.27+, ignored before)
get_property(ALL_TESTS DIRECTORY PROPERTY TESTS)
set_tests_properties(${ALL_TESTS} PROPERTIES TIMEOUT_SIGNAL_NAME SIGTERM TIMEOUT_SIGNAL_GRACE_PERIOD 10)
