# =========================
# Unit tests
# =========================
# unit_tests: the line editor (line_editor.cpp, no framework, exit code 0 = ok), built with the sources of the core and the same
# definitions (its objects come from ccache); the front-ends that main() starts are not linked: what only they define is never called
set(TEST_SRC ${SRC})
list(FILTER TEST_SRC EXCLUDE REGEX "/(main|Tty|Gui|Docs)\\.cpp$|/ui/(tty/(app|input|prompt|view|popup|page)|gui)/")
list(TRANSFORM TEST_SRC PREPEND ${CMAKE_SOURCE_DIR}/)

add_executable(unit_tests line_editor.cpp ${TEST_SRC})
target_include_directories(unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(unit_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(unit_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(unit_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(unit_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# marks_tests: the marks of a prompt and of the answers of a question, the #label completion (prompt_marks.cpp), built like unit_tests
add_executable(marks_tests prompt_marks.cpp ${TEST_SRC})
target_include_directories(marks_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_options(marks_tests PRIVATE "SHELL:-include ${CMAKE_SOURCE_DIR}/include/cluster/base/JsonAssert.hpp")
target_compile_definitions(marks_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(marks_tests PRIVATE ${XCLUSTER_LIBS})
target_link_options(marks_tests PRIVATE -Wl,--unresolved-symbols=ignore-all)

# tree_tests: the session trees and their policies (session_tree.cpp), with the only source they need
add_executable(tree_tests session_tree.cpp ${CMAKE_SOURCE_DIR}/src/cluster/session/Tree.cpp)
target_include_directories(tree_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(tree_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(tree_tests PRIVATE ${XCLUSTER_LIBS})

# layout_tests: the layout of the question popup in the terminal (ask_layout.cpp), with the only source it needs
add_executable(layout_tests ask_layout.cpp ${CMAKE_SOURCE_DIR}/src/cluster/ask/AskLayout.cpp)
target_include_directories(layout_tests PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(layout_tests PRIVATE ${XCLUSTER_DEFINITIONS})
target_link_libraries(layout_tests PRIVATE ${XCLUSTER_LIBS})

# =========================
# Modes
# =========================
foreach(test unit_tests tree_tests layout_tests)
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
foreach(script name docs)
    add_test(NAME ${script} COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/${script}.sh $<TARGET_FILE:${TARGET}>)
endforeach()
add_test(NAME heavy_shims COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/heavy_shims.sh $<TARGET_FILE:xcluster-run>)
foreach(script close_fast command_shapes claude_settings_shape web_fuzz display_shapes ask_tool ask_restart ask_update ask_categories ask_global_live page_categories queue_taken queue_modes change_notes delegate_reminder code_mode_page skills_mcp sub_global prompt_tools team_review shared_connectors images settings_popup_back sent_short interrupt_prompt history_chips turn_line web_picture queue_step wipe context_parts usage_scopes usage_total fold_click older_fill live_bottom slash_cost session_link keep_warm_ttl no_replay session_tree_state session_policy session_tree_change new_session_form kind_views ask_popup_sizes token_stats mcp_budget code_mode live_usage context_popup android_app nudges session_settings tool_manager keep_warm_cooled path_links account_shared restart_restore tool_rotation stay_awake compact_popup relay mcp_reconnect vision autonome account_ledger labels_auto translate_view compress_sync helper improve providers duplicates ask_field_paste token_label security_gates percent_windows usage_numbers category_search model_header live_numbers perm_to_global retry_message interrupt_stuck start_choice action_popup queue_protect glossary compact_sizes autonomous_popup)
    add_test(NAME ${script} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${script}.py $<TARGET_FILE:${TARGET}>)
    set_tests_properties(${script} PROPERTIES ENVIRONMENT "XC_NO_TRANSLATE=1") # no translated view in what they read (translate_view turns it on)
endforeach()
# the web page drawn by Firefox at three sizes (every size: tests/layout_audit.py by hand)
add_test(NAME layout_audit COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/layout_audit.py $<TARGET_FILE:${TARGET}> --size 320x568,740x360,1280x800)
set_tests_properties(line_editor name docs close_fast command_shapes claude_settings_shape web_fuzz display_shapes PROPERTIES TIMEOUT 600)
set_tests_properties(layout_audit PROPERTIES TIMEOUT 1200)
