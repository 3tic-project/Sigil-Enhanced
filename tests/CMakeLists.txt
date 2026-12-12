find_package(Qt6 6.4 COMPONENTS Concurrent Core Core5Compat Gui Network Svg WebEngineCore Widgets Xml REQUIRED)
find_package(EXPAT REQUIRED)
find_package(LibXml2 REQUIRED)

add_executable(translation_text_test
    translation_text_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/Translation/TranslationText.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.cpp
)
target_include_directories(translation_text_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${GUMBO_INCLUDE_DIRS})
target_link_libraries(translation_text_test PRIVATE Qt6::Core Qt6::Xml LibXml2::LibXml2 ${GUMBO_LIBRARIES})
target_compile_features(translation_text_test PRIVATE cxx_std_17)
add_test(NAME translation_text COMMAND translation_text_test)
set_tests_properties(translation_text PROPERTIES TIMEOUT 30)

add_executable(translation_batch_test translation_batch_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/Translation/TranslationBatch.cpp)
target_include_directories(translation_batch_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(translation_batch_test PRIVATE Qt6::Core)
target_compile_features(translation_batch_test PRIVATE cxx_std_17)
add_test(NAME translation_batch COMMAND translation_batch_test)
set_tests_properties(translation_batch PROPERTIES TIMEOUT 30)

set(TRANSLATION_TEST_SOURCES
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/Translation/TranslationController.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/Translation/TranslationText.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/Translation/TranslationBatch.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/TocTreeTransform.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentProviderPreset.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/OpenAICompatibleProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
)
add_executable(translation_controller_test translation_controller_test.cpp ${TRANSLATION_TEST_SOURCES})
target_sources(translation_controller_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/TranslationTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp)
set_target_properties(translation_controller_test PROPERTIES AUTOMOC ON)
target_include_directories(translation_controller_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${GUMBO_INCLUDE_DIRS})
target_link_libraries(translation_controller_test PRIVATE Qt6::Concurrent Qt6::Core Qt6::Network Qt6::Gui Qt6::Xml LibXml2::LibXml2 ${GUMBO_LIBRARIES})
target_compile_features(translation_controller_test PRIVATE cxx_std_17)
add_test(NAME translation_controller COMMAND translation_controller_test)
add_test(NAME translation_benchmark COMMAND translation_controller_test --benchmark)
set_tests_properties(translation_benchmark PROPERTIES TIMEOUT 30)
set_tests_properties(translation_controller PROPERTIES TIMEOUT 30)
foreach(translation_target translation_text_test translation_batch_test translation_controller_test)
    target_compile_definitions(${translation_target} PRIVATE QT_USE_QSTRINGBUILDER)
endforeach()
if(APPLE)
    add_test(NAME translation_window_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_translation_window_integration.py ${CMAKE_BINARY_DIR})
    set_tests_properties(translation_window_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME translation_agent_acceptance_smoke
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_translation_live_agent_acceptance.py ${CMAKE_BINARY_DIR} --smoke)
    set_tests_properties(translation_agent_acceptance_smoke PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
endif()

add_test(NAME xmlprocessor_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/xmlprocessor_legacy_golden_test.py
)
set_tests_properties(xmlprocessor_legacy_golden PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)

add_test(NAME sanitycheck_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sanitycheck_legacy_golden_test.py
)
set_tests_properties(sanitycheck_legacy_golden PROPERTIES TIMEOUT 30)

add_test(NAME ncxgenerator_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/ncxgenerator_legacy_golden_test.py
)
set_tests_properties(ncxgenerator_legacy_golden PROPERTIES TIMEOUT 30)

add_test(NAME checkpoint_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/checkpoint_legacy_golden_test.py
)
set_tests_properties(checkpoint_legacy_golden PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)

add_test(NAME functionsearch_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/functionsearch_legacy_golden_test.py
)
set_tests_properties(functionsearch_legacy_golden PROPERTIES TIMEOUT 30)

add_test(NAME opf_id_rebase_legacy_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_id_rebase_legacy_golden_test.py
)
set_tests_properties(opf_id_rebase_legacy_golden PROPERTIES TIMEOUT 30)

add_executable(default_replace_functions_test
    default_replace_functions_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/DefaultReplaceFunctions.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/DefaultReplaceFunctions.h
    ${CMAKE_SOURCE_DIR}/src/Resource_Files/data/DefaultReplaceFunctionsData.qrc
)
target_include_directories(default_replace_functions_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(default_replace_functions_test PRIVATE Qt6::Core)
target_compile_features(default_replace_functions_test PRIVATE cxx_std_17)
set_target_properties(default_replace_functions_test PROPERTIES AUTORCC ON)
add_test(NAME default_replace_functions COMMAND default_replace_functions_test)
set_tests_properties(default_replace_functions PROPERTIES TIMEOUT 30)

add_executable(gif_readback_probe gif_readback_probe.cpp)
target_link_libraries(gif_readback_probe PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(gif_readback_probe PRIVATE cxx_std_17)
add_test(NAME gif_legacy_readback
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gif_legacy_readback_test.py
            $<TARGET_FILE:gif_readback_probe>
)
set_tests_properties(gif_legacy_readback PROPERTIES TIMEOUT 30)
add_executable(static_gif_probe
    static_gif_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/StaticGif.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/StaticGif.h
)
target_include_directories(static_gif_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(static_gif_probe PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME static_gif_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/static_gif_parity_test.py
            $<TARGET_FILE:static_gif_probe> $<TARGET_FILE:gif_readback_probe>
)
set_tests_properties(static_gif_parity PROPERTIES TIMEOUT 120)
add_executable(replace_functions_probe
    replace_functions_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.h
)
target_include_directories(replace_functions_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(replace_functions_probe PRIVATE Qt6::Core)
add_test(NAME replace_functions_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/replace_functions_parity_test.py
            $<TARGET_FILE:replace_functions_probe>
)
set_tests_properties(replace_functions_parity PROPERTIES TIMEOUT 300)
add_executable(metadata_processor_probe
    metadata_processor_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/MetadataProcessor.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/MetadataProcessor.h
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.h
)
target_include_directories(metadata_processor_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(metadata_processor_probe PRIVATE Qt6::Core)
add_test(NAME metadata_processor_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/metadata_processor_parity_test.py
            $<TARGET_FILE:metadata_processor_probe>
)
set_tests_properties(metadata_processor_parity PROPERTIES TIMEOUT 300)

add_test(NAME codepoint_name_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/codepoint_name_golden_test.py
)
set_tests_properties(codepoint_name_golden PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)

add_executable(codepoint_names_test
    codepoint_names_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/CodepointNames.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/CodepointNames.h
    ${CMAKE_SOURCE_DIR}/src/Resource_Files/data/CodepointNamesData.qrc
)
target_include_directories(codepoint_names_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(codepoint_names_test PRIVATE Qt6::Core)
target_compile_features(codepoint_names_test PRIVATE cxx_std_17)
set_target_properties(codepoint_names_test PROPERTIES AUTORCC ON)
add_test(NAME codepoint_names COMMAND codepoint_names_test)
set_tests_properties(codepoint_names PROPERTIES TIMEOUT 30)

add_test(NAME codepoint_names_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/codepoint_names_parity_test.py
            $<TARGET_FILE:codepoint_names_test> --exhaustive
)
set_tests_properties(codepoint_names_parity PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)

add_test(NAME importtxt_golden
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/importtxt_golden_test.py
)
set_tests_properties(importtxt_golden PROPERTIES TIMEOUT 30)

add_executable(txt_encoding_test
    txt_encoding_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/TxtEncoding.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/TxtEncoding.h
)
target_include_directories(txt_encoding_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(txt_encoding_test PRIVATE Qt6::Core)
target_compile_features(txt_encoding_test PRIVATE cxx_std_17)
add_test(NAME txt_encoding COMMAND txt_encoding_test)
set_tests_properties(txt_encoding PROPERTIES TIMEOUT 30)

add_test(NAME txt_encoding_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/txt_encoding_parity_test.py
            $<TARGET_FILE:txt_encoding_test>
)
set_tests_properties(txt_encoding_parity PROPERTIES TIMEOUT 30)

add_executable(update_version_feed_test
    update_version_feed_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/UpdateVersionFeed.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/UpdateVersionFeed.h
)
target_include_directories(update_version_feed_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(update_version_feed_test PRIVATE Qt6::Core Qt6::Network)
target_compile_features(update_version_feed_test PRIVATE cxx_std_17)
add_test(NAME update_version_feed COMMAND update_version_feed_test)
set_tests_properties(update_version_feed PROPERTIES TIMEOUT 30)

add_executable(baseline_grid_model_test
    baseline_grid_model_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridSettingsStore.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridSettingsStore.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewLayoutMetrics.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewLayoutMetrics.h
)
target_include_directories(baseline_grid_model_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(baseline_grid_model_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(baseline_grid_model_test PRIVATE cxx_std_17)
add_test(NAME baseline_grid_model COMMAND baseline_grid_model_test)
set_tests_properties(baseline_grid_model PROPERTIES TIMEOUT 30)

add_executable(baseline_grid_overlay_test
    baseline_grid_overlay_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridOverlay.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/Overlay.h
)
target_include_directories(baseline_grid_overlay_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(baseline_grid_overlay_test PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_features(baseline_grid_overlay_test PRIVATE cxx_std_17)
set_target_properties(baseline_grid_overlay_test PROPERTIES AUTOMOC ON)
add_test(NAME baseline_grid_overlay COMMAND baseline_grid_overlay_test)
set_tests_properties(baseline_grid_overlay PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(baseline_grid_settings_dialog_test
    baseline_grid_settings_dialog_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Dialogs/BaselineGridSettingsDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/Dialogs/BaselineGridSettingsDialog.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/BaselineGridModel.h
)
target_include_directories(baseline_grid_settings_dialog_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(baseline_grid_settings_dialog_test PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_features(baseline_grid_settings_dialog_test PRIVATE cxx_std_17)
set_target_properties(baseline_grid_settings_dialog_test PROPERTIES AUTOMOC ON)
add_test(NAME baseline_grid_settings_dialog COMMAND baseline_grid_settings_dialog_test)
set_tests_properties(baseline_grid_settings_dialog PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(preview_metrics_webengine_test
    preview_metrics_webengine_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewLayoutMetrics.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewLayoutMetrics.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewMetricsJavascript.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewMetricsJavascript.h
)
target_include_directories(preview_metrics_webengine_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(preview_metrics_webengine_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::WebEngineCore
)
target_compile_features(preview_metrics_webengine_test PRIVATE cxx_std_17)
add_test(NAME preview_metrics_webengine COMMAND preview_metrics_webengine_test)
set_tests_properties(preview_metrics_webengine PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox"
)

add_executable(preview_metrics_request_tracker_test
    preview_metrics_request_tracker_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewMetricsRequestTracker.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/PreviewMetricsRequestTracker.h
)
target_include_directories(preview_metrics_request_tracker_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(preview_metrics_request_tracker_test PRIVATE Qt6::Core)
target_compile_features(preview_metrics_request_tracker_test PRIVATE cxx_std_17)
add_test(NAME preview_metrics_request_tracker COMMAND preview_metrics_request_tracker_test)
set_tests_properties(preview_metrics_request_tracker PROPERTIES TIMEOUT 30)

add_executable(tab_bar_middle_click_test
    tab_bar_middle_click_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Tabs/TabBar.cpp
    ${CMAKE_SOURCE_DIR}/src/Tabs/TabBar.h
)

target_include_directories(tab_bar_middle_click_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(tab_bar_middle_click_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
set_target_properties(tab_bar_middle_click_test PROPERTIES AUTOMOC ON)

add_test(NAME tab_bar_middle_click COMMAND tab_bar_middle_click_test)
set_tests_properties(tab_bar_middle_click PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(checkpoint_identifier_test
    checkpoint_identifier_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/CheckpointIdentifier.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/CheckpointIdentifier.h
)
target_include_directories(checkpoint_identifier_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(checkpoint_identifier_test PRIVATE Qt6::Core Qt6::Xml)
target_compile_features(checkpoint_identifier_test PRIVATE cxx_std_17)
add_test(NAME checkpoint_identifier COMMAND checkpoint_identifier_test)
set_tests_properties(checkpoint_identifier PROPERTIES TIMEOUT 30)

add_executable(html_named_entity_codepoint_test
    html_named_entity_codepoint_test.cpp
)
target_include_directories(html_named_entity_codepoint_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(html_named_entity_codepoint_test PRIVATE Qt6::Core)
target_compile_features(html_named_entity_codepoint_test PRIVATE cxx_std_17)
add_test(NAME html_named_entity_codepoint COMMAND html_named_entity_codepoint_test)
set_tests_properties(html_named_entity_codepoint PROPERTIES TIMEOUT 30)

add_executable(ncx_navigation_test
    ncx_navigation_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/NcxNavigation.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/NcxNavigation.h
)
target_include_directories(ncx_navigation_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ncx_navigation_test PRIVATE Qt6::Core)
target_compile_features(ncx_navigation_test PRIVATE cxx_std_17)
add_test(NAME ncx_navigation COMMAND ncx_navigation_test)
set_tests_properties(ncx_navigation PROPERTIES TIMEOUT 30)

add_executable(code_view_selection_policy_test
    code_view_selection_policy_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/TagLister.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/TagLister.h
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/CodeViewSelectionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/ViewEditors/CodeViewSelectionPolicy.h
)
target_include_directories(code_view_selection_policy_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(code_view_selection_policy_test PRIVATE Qt6::Core)
target_compile_features(code_view_selection_policy_test PRIVATE cxx_std_17)
add_test(NAME code_view_selection_policy COMMAND code_view_selection_policy_test)
set_tests_properties(code_view_selection_policy PROPERTIES TIMEOUT 30)

add_executable(code_view_text_drag_test code_view_text_drag_test.cpp)
target_include_directories(code_view_text_drag_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(code_view_text_drag_test PRIVATE Qt6::Core)
target_compile_features(code_view_text_drag_test PRIVATE cxx_std_17)
add_test(NAME code_view_text_drag COMMAND code_view_text_drag_test)
set_tests_properties(code_view_text_drag PROPERTIES TIMEOUT 15)

add_executable(shortcut_badge_model_test
    shortcut_badge_model_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/ShortcutBadgeModel.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/ShortcutBadgeModel.h
)
target_include_directories(shortcut_badge_model_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(shortcut_badge_model_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(shortcut_badge_model_test PRIVATE cxx_std_17)
add_test(NAME shortcut_badge_model COMMAND shortcut_badge_model_test)
set_tests_properties(shortcut_badge_model PROPERTIES TIMEOUT 30)

add_executable(action_shortcut_badge_test
    action_shortcut_badge_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/ActionShortcutBadge.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/ActionShortcutBadge.h
    ${CMAKE_SOURCE_DIR}/src/Widgets/ShortcutBadgeModel.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/ShortcutBadgeModel.h
)
target_include_directories(action_shortcut_badge_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(action_shortcut_badge_test PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_features(action_shortcut_badge_test PRIVATE cxx_std_17)
set_target_properties(action_shortcut_badge_test PROPERTIES AUTOMOC ON)
add_test(NAME action_shortcut_badge COMMAND action_shortcut_badge_test)
set_tests_properties(action_shortcut_badge PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(toc_tree_transform_test
    toc_tree_transform_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/TocTreeTransform.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/TocTreeTransform.h
)
target_include_directories(toc_tree_transform_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(toc_tree_transform_test PRIVATE Qt6::Core)
target_compile_features(toc_tree_transform_test PRIVATE cxx_std_17)
add_test(NAME toc_tree_transform COMMAND toc_tree_transform_test)
set_tests_properties(toc_tree_transform PROPERTIES TIMEOUT 30)

add_executable(epub_file_snapshot_test
    epub_file_snapshot_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/EpubFileSnapshot.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/EpubFileSnapshot.h
)
target_include_directories(epub_file_snapshot_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(epub_file_snapshot_test PRIVATE Qt6::Core)
target_compile_features(epub_file_snapshot_test PRIVATE cxx_std_17)
add_test(NAME epub_file_snapshot COMMAND epub_file_snapshot_test)
set_tests_properties(epub_file_snapshot PROPERTIES TIMEOUT 30)

add_executable(export_metadata_policy_test
    export_metadata_policy_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Exporters/ExportMetadataPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/Exporters/ExportMetadataPolicy.h
)
target_include_directories(export_metadata_policy_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(export_metadata_policy_test PRIVATE Qt6::Core)
target_compile_features(export_metadata_policy_test PRIVATE cxx_std_17)
add_test(NAME export_metadata_policy COMMAND export_metadata_policy_test)
set_tests_properties(export_metadata_policy PROPERTIES TIMEOUT 30)

add_executable(regex_match_enumerator_test
    regex_match_enumerator_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
)

target_include_directories(regex_match_enumerator_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_match_enumerator_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_match_enumerator_test PRIVATE cxx_std_17)

add_test(NAME regex_match_enumerator COMMAND regex_match_enumerator_test)
set_tests_properties(regex_match_enumerator PROPERTIES TIMEOUT 30)

add_executable(presearch_progress_test
    presearch_progress_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
)

target_include_directories(presearch_progress_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(presearch_progress_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(presearch_progress_test PRIVATE cxx_std_17)

add_test(NAME presearch_progress COMMAND presearch_progress_test)
set_tests_properties(presearch_progress PROPERTIES TIMEOUT 30)

add_executable(regex_secondary_match_test
    regex_secondary_match_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
)

target_include_directories(regex_secondary_match_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_secondary_match_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_secondary_match_test PRIVATE cxx_std_17)

add_test(NAME regex_secondary_match COMMAND regex_secondary_match_test)
set_tests_properties(regex_secondary_match PROPERTIES TIMEOUT 30)

add_executable(regex_apply_shared_test
    regex_apply_shared_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperationsApply.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperations.h
)

target_include_directories(regex_apply_shared_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(regex_apply_shared_test PRIVATE
    Qt6::Core
)
target_compile_features(regex_apply_shared_test PRIVATE cxx_std_17)

add_test(NAME regex_apply_shared COMMAND regex_apply_shared_test)
set_tests_properties(regex_apply_shared PROPERTIES TIMEOUT 30)

add_executable(regex_recursive_replace_test
    regex_recursive_replace_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperationsApply.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperations.h
)

target_include_directories(regex_recursive_replace_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_recursive_replace_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_recursive_replace_test PRIVATE cxx_std_17)

add_test(NAME regex_recursive_replace COMMAND regex_recursive_replace_test)
set_tests_properties(regex_recursive_replace PROPERTIES TIMEOUT 30)

add_executable(regex_capture_names_test
    regex_capture_names_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PCRE2/CaptureNameTable.cpp
    ${CMAKE_SOURCE_DIR}/src/PCRE2/CaptureNameTable.h
)

target_include_directories(regex_capture_names_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_capture_names_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_capture_names_test PRIVATE cxx_std_17)

add_test(NAME regex_capture_names COMMAND regex_capture_names_test)
set_tests_properties(regex_capture_names PROPERTIES TIMEOUT 30)

add_executable(regex_variable_store_test
    regex_variable_store_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.h
)

target_include_directories(regex_variable_store_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(regex_variable_store_test PRIVATE
    Qt6::Core
)
target_compile_features(regex_variable_store_test PRIVATE cxx_std_17)

add_test(NAME regex_variable_store COMMAND regex_variable_store_test)
set_tests_properties(regex_variable_store PROPERTIES TIMEOUT 30)

add_executable(regex_replacement_resolver_test
    regex_replacement_resolver_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PCRE2/PCREReplaceTextBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/PCRE2/PCREReplaceTextBuilder.h
    ${CMAKE_SOURCE_DIR}/src/PCRE2/ReplacementVariableResolver.h
)

target_include_directories(regex_replacement_resolver_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_replacement_resolver_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
target_compile_features(regex_replacement_resolver_test PRIVATE cxx_std_17)

add_test(NAME regex_replacement_resolver COMMAND regex_replacement_resolver_test)
set_tests_properties(regex_replacement_resolver PROPERTIES TIMEOUT 30)

add_executable(regex_filter_ingest_order_test
    regex_filter_ingest_order_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperationsApply.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperations.h
)

target_include_directories(regex_filter_ingest_order_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_filter_ingest_order_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_filter_ingest_order_test PRIVATE cxx_std_17)

add_test(NAME regex_filter_ingest_order COMMAND regex_filter_ingest_order_test)
set_tests_properties(regex_filter_ingest_order PROPERTIES TIMEOUT 30)

add_executable(regex_variable_executor_test
    regex_variable_executor_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchVariableExecutor.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchVariableExecutor.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStoreSPCRE.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperationsApply.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperations.h
)

target_include_directories(regex_variable_executor_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_variable_executor_test PRIVATE
    Qt6::Core
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_variable_executor_test PRIVATE cxx_std_17)

add_test(NAME regex_variable_executor COMMAND regex_variable_executor_test)
set_tests_properties(regex_variable_executor PROPERTIES TIMEOUT 30)

add_executable(regex_recipe_store_test
    regex_recipe_store_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeSearchEditorAdapter.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeSearchEditorAdapter.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeStore.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.h
)

target_include_directories(regex_recipe_store_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(regex_recipe_store_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
target_compile_features(regex_recipe_store_test PRIVATE cxx_std_17)
target_compile_definitions(regex_recipe_store_test PRIVATE
    SIGIL_REGEX_RECIPE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/regex_workbench_book"
)

add_test(NAME regex_recipe_store COMMAND regex_recipe_store_test)
set_tests_properties(regex_recipe_store PROPERTIES TIMEOUT 30)

add_executable(regex_workbench_batch_test
    regex_workbench_batch_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RecursiveReplaceGuard.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexRecipeStore.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchBatchRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchBatchRunner.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchEngine.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchTypes.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchVariableExecutor.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/RegexWorkbenchVariableExecutor.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStore.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SearchVariableStoreSPCRE.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/RegexWorkbench/SecondaryRegexMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/PreSearchMatcher.h
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/RegexMatchEnumerator.h
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.h
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperationsApply.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchOperations.h
    ${CMAKE_SOURCE_DIR}/src/Misc/StagedTextValidator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/StagedTextValidator.h
)

target_include_directories(regex_workbench_batch_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${PCRE2_INCLUDE_DIRS}
)

target_link_libraries(regex_workbench_batch_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    ${PCRE2_LIBRARIES}
)
target_compile_features(regex_workbench_batch_test PRIVATE cxx_std_17)

add_test(NAME regex_workbench_batch COMMAND regex_workbench_batch_test)
set_tests_properties(regex_workbench_batch PROPERTIES TIMEOUT 30)

add_executable(search_batch_runner_test
    search_batch_runner_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.h
)

target_include_directories(search_batch_runner_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(search_batch_runner_test PRIVATE
    Qt6::Core
)

add_test(NAME search_batch_runner COMMAND search_batch_runner_test)
set_tests_properties(search_batch_runner PROPERTIES TIMEOUT 30)

add_executable(search_batch_benchmark
    search_batch_benchmark.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SearchBatchRunner.h
)

target_include_directories(search_batch_benchmark PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(search_batch_benchmark PRIVATE
    Qt6::Core
)

add_test(NAME search_batch_benchmark COMMAND search_batch_benchmark)
set_tests_properties(search_batch_benchmark PROPERTIES TIMEOUT 60)

add_executable(staged_text_validator_test
    staged_text_validator_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/StagedTextValidator.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/StagedTextValidator.h
)

target_include_directories(staged_text_validator_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(staged_text_validator_test PRIVATE
    Qt6::Core
)
target_compile_features(staged_text_validator_test PRIVATE cxx_std_17)

add_test(NAME staged_text_validator COMMAND staged_text_validator_test)
set_tests_properties(staged_text_validator PROPERTIES TIMEOUT 30)

add_test(NAME search_operations_reentrancy
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/search_operations_reentrancy_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(search_operations_reentrancy PROPERTIES TIMEOUT 30)

add_executable(text_document_undo_test
    text_document_undo_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/TextDocument.cpp
    ${CMAKE_SOURCE_DIR}/src/Widgets/TextDocument.h
)

target_include_directories(text_document_undo_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(text_document_undo_test PRIVATE
    Qt6::Core
    Qt6::Gui
)
set_target_properties(text_document_undo_test PROPERTIES AUTOMOC ON)

add_test(NAME text_document_undo COMMAND text_document_undo_test)
set_tests_properties(text_document_undo PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_test(NAME search_undo_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/search_undo_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(search_undo_contract PROPERTIES TIMEOUT 30)

add_test(NAME regex_workbench_ui_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/regex_workbench_ui_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(regex_workbench_ui_contract PROPERTIES TIMEOUT 30)

add_test(NAME paragraph_normalizer_menu_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/paragraph_normalizer_menu_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(paragraph_normalizer_menu_contract PROPERTIES TIMEOUT 30)

add_test(NAME epub3_tools_menu_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/epub3_tools_menu_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(epub3_tools_menu_contract PROPERTIES TIMEOUT 30)

add_test(NAME epub_version_conv_entities_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/epub_version_conv_entities_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(epub_version_conv_entities_contract PROPERTIES TIMEOUT 30)

add_test(NAME epub_version_conv_nav_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/epub_version_conv_nav_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(epub_version_conv_nav_contract PROPERTIES TIMEOUT 30)

add_test(NAME kfx_worker
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/kfx_worker_test.py
)
set_tests_properties(kfx_worker PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1"
)

add_executable(kfx_import_protocol_test
    kfx_import_protocol_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/KfxImportProtocol.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/KfxImportProtocol.h
)
target_include_directories(kfx_import_protocol_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kfx_import_protocol_test PRIVATE Qt6::Core)
target_compile_features(kfx_import_protocol_test PRIVATE cxx_std_17)
add_test(NAME kfx_import_protocol COMMAND kfx_import_protocol_test)
set_tests_properties(kfx_import_protocol PROPERTIES TIMEOUT 30)

add_test(NAME kfx_import_ui_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/kfx_import_ui_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(kfx_import_ui_contract PROPERTIES TIMEOUT 30)

if ( APPLE AND CMAKE_BUILD_TYPE STREQUAL "Debug" )
    add_test(NAME kfx_internal_runtime
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/kfx_internal_runtime_test.py
                ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app
    )
    set_tests_properties(kfx_internal_runtime PROPERTIES TIMEOUT 30)
endif()

add_executable(highlighter_teardown_test
    highlighter_teardown_test.cpp
)
target_link_libraries(highlighter_teardown_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(highlighter_teardown_test PRIVATE cxx_std_17)
add_test(NAME highlighter_teardown COMMAND highlighter_teardown_test)
set_tests_properties(highlighter_teardown PROPERTIES TIMEOUT 30)

add_test(NAME flow_tab_teardown_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/flow_tab_teardown_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(flow_tab_teardown_contract PROPERTIES TIMEOUT 30)

add_test(NAME book_browser_drag_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/book_browser_drag_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(book_browser_drag_contract PROPERTIES TIMEOUT 30)

add_test(NAME preview_devtools_dock_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/preview_devtools_dock_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(preview_devtools_dock_contract PROPERTIES TIMEOUT 30)

add_test(NAME visual_typesetting_aids_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/visual_typesetting_aids_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(visual_typesetting_aids_contract PROPERTIES TIMEOUT 30)

add_test(NAME tab_group_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tab_group_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(tab_group_contract PROPERTIES TIMEOUT 30)

add_test(NAME split_editor_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/split_editor_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(split_editor_contract PROPERTIES TIMEOUT 30)

add_test(NAME open_other_group_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/open_other_group_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(open_other_group_contract PROPERTIES TIMEOUT 30)

add_test(NAME editor_group_focus_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/editor_group_focus_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(editor_group_focus_contract PROPERTIES TIMEOUT 30)

add_test(NAME cross_group_tab_drag_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/cross_group_tab_drag_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(cross_group_tab_drag_contract PROPERTIES TIMEOUT 30)

add_executable(settings_concurrency_test settings_concurrency_test.cpp)
target_link_libraries(settings_concurrency_test PRIVATE Qt6::Core)
add_test(NAME settings_concurrency COMMAND settings_concurrency_test)
set_tests_properties(settings_concurrency PROPERTIES TIMEOUT 60)

add_executable(agent_locking_test agent_locking_test.cpp ../src/Agent/Core/AgentSession.cpp)
target_include_directories(agent_locking_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_locking_test PRIVATE Qt6::Core)
add_test(NAME agent_locking COMMAND agent_locking_test)
set_tests_properties(agent_locking PROPERTIES TIMEOUT 30)

add_executable(window_startup_policy_test window_startup_policy_test.cpp)
target_include_directories(window_startup_policy_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(window_startup_policy_test PRIVATE Qt6::Widgets)
add_test(NAME window_startup_policy COMMAND window_startup_policy_test)
set_tests_properties(window_startup_policy PROPERTIES TIMEOUT 15 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(file_dialog_policy_test file_dialog_policy_test.cpp)
target_include_directories(file_dialog_policy_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(file_dialog_policy_test PRIVATE Qt6::Widgets)
add_test(NAME file_dialog_policy COMMAND file_dialog_policy_test)
set_tests_properties(file_dialog_policy PROPERTIES TIMEOUT 15)

add_test(NAME file_dialog_coverage_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/file_dialog_coverage_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(file_dialog_coverage_contract PROPERTIES TIMEOUT 30)

add_executable(plain_text_exporter_test
    plain_text_exporter_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/PlainTextExporter.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/PlainTextExporter.h
)
target_include_directories(plain_text_exporter_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${GUMBO_INCLUDE_DIRS})
target_link_libraries(plain_text_exporter_test PRIVATE Qt6::Core ${GUMBO_LIBRARIES})
add_test(NAME plain_text_exporter COMMAND plain_text_exporter_test)
set_tests_properties(plain_text_exporter PROPERTIES TIMEOUT 30)

add_executable(booklive_paragraph_normalizer_test
    booklive_paragraph_normalizer_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphStylesheetResolver.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphStylesheetResolver.h
)

target_include_directories(booklive_paragraph_normalizer_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(booklive_paragraph_normalizer_test PRIVATE
    Qt6::Core
    Qt6::Xml
)

add_test(NAME booklive_paragraph_normalizer COMMAND booklive_paragraph_normalizer_test)
set_tests_properties(booklive_paragraph_normalizer PROPERTIES TIMEOUT 30)

add_executable(booklive_normalizer_probe
    booklive_normalizer_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
)
target_include_directories(booklive_normalizer_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(booklive_normalizer_probe PRIVATE Qt6::Core Qt6::Xml)
add_test(NAME booklive_epub_regression
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/booklive_epub_regression_test.py
            $<TARGET_FILE:booklive_normalizer_probe>
)
set_tests_properties(booklive_epub_regression PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)

add_executable(cmoa_paragraph_normalizer_test
    cmoa_paragraph_normalizer_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.h
)
target_include_directories(cmoa_paragraph_normalizer_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(cmoa_paragraph_normalizer_test PRIVATE Qt6::Core Qt6::Xml)
add_test(NAME cmoa_paragraph_normalizer COMMAND cmoa_paragraph_normalizer_test)
set_tests_properties(cmoa_paragraph_normalizer PROPERTIES TIMEOUT 30)

add_test(NAME div_paragraph_normalization_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/div_paragraph_normalization_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(div_paragraph_normalization_contract PROPERTIES TIMEOUT 30)

add_executable(div_paragraph_performance_test
    div_paragraph_performance_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.h
)
target_include_directories(div_paragraph_performance_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(div_paragraph_performance_test PRIVATE Qt6::Core Qt6::Xml)
add_test(NAME div_paragraph_performance COMMAND div_paragraph_performance_test)
set_tests_properties(div_paragraph_performance PROPERTIES TIMEOUT 60)

add_executable(div_paragraph_dialog_test
    div_paragraph_dialog_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.h
    ${CMAKE_SOURCE_DIR}/src/Dialogs/DivParagraphNormalizationDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/Dialogs/DivParagraphNormalizationDialog.h
    ${CMAKE_SOURCE_DIR}/src/Dialogs/DivParagraphNormalizationPreviewDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/Dialogs/DivParagraphNormalizationPreviewDialog.h
)
target_include_directories(div_paragraph_dialog_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(div_paragraph_dialog_test PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Xml
)
set_target_properties(div_paragraph_dialog_test PROPERTIES AUTOMOC ON)
add_test(NAME div_paragraph_dialog COMMAND div_paragraph_dialog_test)
set_tests_properties(div_paragraph_dialog PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

set(V2H_TEST_SOURCES
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalLayoutAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalLayoutAnalyzer.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalProfileDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalProfileDetector.h
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalCssTransformer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalCssTransformer.h
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSDeNest.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/css_structure_parser.c
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSUtils.cpp
)

add_executable(vertical_layout_analyzer_test
    vertical_layout_analyzer_test.cpp
    ${V2H_TEST_SOURCES}
)
target_include_directories(vertical_layout_analyzer_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/internal/lexbor)
target_link_libraries(vertical_layout_analyzer_test PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_layout_analyzer_test PROPERTIES C_STANDARD 11)
add_test(NAME vertical_layout_analyzer COMMAND vertical_layout_analyzer_test)
set_tests_properties(vertical_layout_analyzer PROPERTIES TIMEOUT 30)

add_executable(vertical_profile_detector_test
    vertical_profile_detector_test.cpp
    ${V2H_TEST_SOURCES}
)
target_include_directories(vertical_profile_detector_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/internal/lexbor)
target_link_libraries(vertical_profile_detector_test PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_profile_detector_test PROPERTIES C_STANDARD 11)
add_test(NAME vertical_profile_detector COMMAND vertical_profile_detector_test)
set_tests_properties(vertical_profile_detector PROPERTIES TIMEOUT 30)

add_executable(vertical_stylesheet_resolver_test
    vertical_stylesheet_resolver_test.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalStylesheetResolver.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/VerticalStylesheetResolver.h
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSParser.h
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSDeNest.cpp
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSDeNest.h
    ${CMAKE_SOURCE_DIR}/src/Parsers/css_structure_parser.c
    ${CMAKE_SOURCE_DIR}/src/Parsers/CSSUtils.cpp
)
target_include_directories(vertical_stylesheet_resolver_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/internal/lexbor
)
target_link_libraries(vertical_stylesheet_resolver_test PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_stylesheet_resolver_test PROPERTIES C_STANDARD 11)
add_test(NAME vertical_stylesheet_resolver COMMAND vertical_stylesheet_resolver_test)
set_tests_properties(vertical_stylesheet_resolver PROPERTIES TIMEOUT 30)

add_executable(vertical_css_transformer_test
    vertical_css_transformer_test.cpp
    ${V2H_TEST_SOURCES}
)
target_include_directories(vertical_css_transformer_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/internal/lexbor)
target_link_libraries(vertical_css_transformer_test PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_css_transformer_test PROPERTIES C_STANDARD 11)
add_test(NAME vertical_css_transformer COMMAND vertical_css_transformer_test)
set_tests_properties(vertical_css_transformer PROPERTIES TIMEOUT 30)

add_executable(vertical_conversion_invariants_test
    vertical_conversion_invariants_test.cpp
    ${V2H_TEST_SOURCES}
)
target_include_directories(vertical_conversion_invariants_test PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/internal/lexbor)
target_link_libraries(vertical_conversion_invariants_test PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_conversion_invariants_test PROPERTIES C_STANDARD 11)
add_test(NAME vertical_conversion_invariants COMMAND vertical_conversion_invariants_test)
set_tests_properties(vertical_conversion_invariants PROPERTIES TIMEOUT 30)

add_test(NAME vertical_converter_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/vertical_converter_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(vertical_converter_contract PROPERTIES TIMEOUT 30)

# Manual real-book audit helper. It is intentionally not registered with
# CTest because it operates only on explicit temporary copies supplied by a
# developer and never on repository fixtures.
add_executable(vertical_layout_probe EXCLUDE_FROM_ALL
    vertical_layout_probe.cpp
    ${V2H_TEST_SOURCES}
)
target_include_directories(vertical_layout_probe PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/internal/lexbor)
target_link_libraries(vertical_layout_probe PRIVATE Qt6::Core Qt6::Xml lexborcss)
set_target_properties(vertical_layout_probe PROPERTIES C_STANDARD 11)

    add_executable(font_subset_smoke_test
        font_subset_smoke_test.cpp
    )
    target_link_libraries(font_subset_smoke_test PRIVATE
        Qt6::Core
        Sigil::HarfBuzzSubset
    )
    target_compile_definitions(font_subset_smoke_test PRIVATE
        SIGIL_FONT_TEST_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fonts/OpenSans-Test.ttf"
    )
    add_test(NAME font_subset_smoke COMMAND font_subset_smoke_test)
    set_tests_properties(font_subset_smoke PROPERTIES TIMEOUT 30)

    add_executable(font_subset_core_test
        font_subset_core_test.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontInspector.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontInspector.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetTypes.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzRAII.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzSubsetEngine.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzSubsetEngine.h
    )
    target_include_directories(font_subset_core_test PRIVATE
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(font_subset_core_test PRIVATE
        Qt6::Core
        Sigil::HarfBuzzSubset
    )
    target_compile_definitions(font_subset_core_test PRIVATE
        SIGIL_FONT_TEST_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fonts/OpenSans-Test.ttf"
    )
    add_test(NAME font_subset_core COMMAND font_subset_core_test)
    set_tests_properties(font_subset_core PROPERTIES TIMEOUT 30)

    add_executable(font_subset_workflow_test
        font_subset_workflow_test.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/GlobalFontUsageCollector.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/GlobalFontUsageCollector.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetTransaction.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetTransaction.h
        ${CMAKE_SOURCE_DIR}/src/Misc/XMLEntities.cpp
        ${CMAKE_SOURCE_DIR}/src/Misc/XMLEntities.h
    )
    target_include_directories(font_subset_workflow_test PRIVATE
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(font_subset_workflow_test PRIVATE
        Qt6::Core
    )
    add_test(NAME font_subset_workflow COMMAND font_subset_workflow_test)
    set_tests_properties(font_subset_workflow PROPERTIES TIMEOUT 30)

    add_executable(font_subset_batch_test
        font_subset_batch_test.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetBatchAnalysis.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetController.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontSubsetTypes.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontInspector.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontInspector.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/GlobalFontUsageCollector.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/GlobalFontUsageCollector.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontFaceAssigner.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/FontFaceAssigner.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzRAII.h
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzSubsetEngine.cpp
        ${CMAKE_SOURCE_DIR}/src/BookManipulation/FontSubset/HarfBuzzSubsetEngine.h
        ${CMAKE_SOURCE_DIR}/src/Misc/XMLEntities.cpp
        ${CMAKE_SOURCE_DIR}/src/Misc/XMLEntities.h
    )
    target_include_directories(font_subset_batch_test PRIVATE
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(font_subset_batch_test PRIVATE
        Qt6::Core
        Qt6::Xml
        Sigil::HarfBuzzSubset
    )
    target_compile_definitions(font_subset_batch_test PRIVATE
        SIGIL_FONT_TEST_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fonts/OpenSans-Test.ttf"
    )
    add_test(NAME font_subset_batch COMMAND font_subset_batch_test)
    set_tests_properties(font_subset_batch PROPERTIES TIMEOUT 30)
add_executable(safe_archive_extractor_test
    safe_archive_extractor_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SafeArchiveExtractor.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginInputValidator.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginInputValidator.h
)

target_include_directories(safe_archive_extractor_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${MINIZIP_INCLUDE_DIRS}
    ${ZLIB_INCLUDE_DIRS}
)

target_link_libraries(safe_archive_extractor_test PRIVATE
    Qt6::Core
    ${MINIZIP_LIBRARIES}
)

target_compile_definitions(safe_archive_extractor_test PRIVATE
    SIGIL_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

add_test(NAME safe_archive_extractor COMMAND safe_archive_extractor_test)
set_tests_properties(safe_archive_extractor PROPERTIES TIMEOUT 30)

add_executable(image_preview_service_test
    image_preview_service_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ImagePreviewService.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ImagePreviewService.h
    ${CMAKE_SOURCE_DIR}/src/Misc/WebpSupport.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/WebpSupport.h
)

set_target_properties(image_preview_service_test PROPERTIES AUTOMOC ON)

target_include_directories(image_preview_service_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(image_preview_service_test PRIVATE
    Qt6::Concurrent
    Qt6::Core
    Qt6::Gui
    Qt6::Svg
)

add_test(NAME image_preview_service COMMAND image_preview_service_test)
set_tests_properties(image_preview_service PROPERTIES TIMEOUT 30)

add_executable(image_preview_policy_test
    image_preview_policy_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ImagePreviewPolicy.h
)

target_include_directories(image_preview_policy_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME image_preview_policy COMMAND image_preview_policy_test)
set_tests_properties(image_preview_policy PROPERTIES TIMEOUT 10)

add_executable(webp_sanitize_test
    webp_sanitize_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/WebpSupport.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/WebpSupport.h
)
target_include_directories(webp_sanitize_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(webp_sanitize_test PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME webp_sanitize COMMAND webp_sanitize_test)
set_tests_properties(webp_sanitize PROPERTIES TIMEOUT 10)

add_executable(atomic_file_write_test
    atomic_file_write_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/AtomicFileWrite.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/AtomicFileWrite.h
)
target_include_directories(atomic_file_write_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(atomic_file_write_test PRIVATE Qt6::Core)
target_compile_features(atomic_file_write_test PRIVATE cxx_std_17)
add_test(NAME atomic_file_write COMMAND atomic_file_write_test)
set_tests_properties(atomic_file_write PROPERTIES TIMEOUT 10)

add_executable(font_preview_test
    font_preview_test.cpp
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewLanguage.cpp
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewLanguage.h
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewSamples.cpp
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewSamples.h
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontGlyphCoverage.cpp
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontGlyphCoverage.h
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewHtml.cpp
    ${CMAKE_SOURCE_DIR}/src/FontPreview/FontPreviewHtml.h
)
target_include_directories(font_preview_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(font_preview_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(font_preview_test PRIVATE cxx_std_17)
add_test(NAME font_preview COMMAND font_preview_test)
set_tests_properties(font_preview PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(opf_model_clear_benchmark
    opf_model_clear_benchmark.cpp
)

target_link_libraries(opf_model_clear_benchmark PRIVATE
    Qt6::Core
    Qt6::Gui
)

add_test(NAME opf_model_clear_benchmark COMMAND opf_model_clear_benchmark)
set_tests_properties(opf_model_clear_benchmark PROPERTIES TIMEOUT 30)

add_executable(chinese_conversion_core_test
    chinese_conversion_core_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionProfile.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionProfile.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionData.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionData.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionSettings.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionSettings.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionTypes.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/OpenCCConverter.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/OpenCCConverter.h
)

target_include_directories(chinese_conversion_core_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(chinese_conversion_core_test PRIVATE
    Qt6::Core
    OpenCC::OpenCC
)

target_compile_definitions(chinese_conversion_core_test PRIVATE
    SIGIL_OPENCC_TEST_DATA_DIR="${SIGIL_OPENCC_DATA_DIR}"
    SIGIL_OPENCC_BUILD_DATA_DIR="${SIGIL_OPENCC_DATA_DIR}"
)

add_dependencies(chinese_conversion_core_test sigil_opencc_data)
add_test(NAME chinese_conversion_core COMMAND chinese_conversion_core_test)
set_tests_properties(chinese_conversion_core PROPERTIES TIMEOUT 60)

add_executable(chinese_conversion_markup_test
    chinese_conversion_markup_test.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionProfile.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionProfile.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseConversionTypes.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseTextConversionPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/ChineseTextConversionPlan.h
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/OpenCCConverter.cpp
    ${CMAKE_SOURCE_DIR}/src/ChineseConversion/OpenCCConverter.h
)

target_include_directories(chinese_conversion_markup_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${GUMBO_INCLUDE_DIRS}
)

target_link_libraries(chinese_conversion_markup_test PRIVATE
    Qt6::Core
    OpenCC::OpenCC
    ${GUMBO_LIBRARIES}
)

target_compile_definitions(chinese_conversion_markup_test PRIVATE
    SIGIL_OPENCC_TEST_DATA_DIR="${SIGIL_OPENCC_DATA_DIR}"
)

add_dependencies(chinese_conversion_markup_test sigil_opencc_data)
add_test(NAME chinese_conversion_markup COMMAND chinese_conversion_markup_test)
set_tests_properties(chinese_conversion_markup PROPERTIES TIMEOUT 60)

add_executable(plugin_deployment_test
    plugin_deployment_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/Plugin.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/SafeArchiveExtractor.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginEngineering/PluginPackage.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginEngineering/PluginDeployment.cpp
)
target_include_directories(plugin_deployment_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src ${MINIZIP_INCLUDE_DIRS} ${ZLIB_INCLUDE_DIRS})
target_link_libraries(plugin_deployment_test PRIVATE Qt6::Core ${MINIZIP_LIBRARIES})
target_compile_features(plugin_deployment_test PRIVATE cxx_std_17)
add_test(NAME plugin_deployment COMMAND plugin_deployment_test)
set_tests_properties(plugin_deployment PROPERTIES TIMEOUT 45)

add_executable(plugin_run_log_test
    plugin_run_log_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginLogging/PluginRunLog.cpp
)
target_include_directories(plugin_run_log_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(plugin_run_log_test PRIVATE Qt6::Core Threads::Threads)
target_compile_features(plugin_run_log_test PRIVATE cxx_std_17)
add_test(NAME plugin_run_log COMMAND plugin_run_log_test)

add_executable(plugin_protocol_test
    plugin_protocol_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.h
)

target_include_directories(plugin_protocol_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(plugin_protocol_test PRIVATE
    Qt6::Core
)

add_test(NAME plugin_protocol COMMAND plugin_protocol_test)
set_tests_properties(plugin_protocol PROPERTIES TIMEOUT 30)

add_executable(plugin_metadata_test
    plugin_metadata_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/Plugin.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/Plugin.h
)

target_include_directories(plugin_metadata_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(plugin_metadata_test PRIVATE
    Qt6::Core
)

add_test(NAME plugin_metadata COMMAND plugin_metadata_test)
set_tests_properties(plugin_metadata PROPERTIES TIMEOUT 30)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_executable(ncx_generator_probe
    ncx_generator_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/NcxGenerator.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/NcxGenerator.h
)
target_include_directories(ncx_generator_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ncx_generator_probe PRIVATE Qt6::Core)
add_test(NAME ncx_generator_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/ncx_generator_parity_test.py
            $<TARGET_FILE:ncx_generator_probe>
)
set_tests_properties(ncx_generator_parity PROPERTIES TIMEOUT 30)
add_executable(opf_source_text_probe
    opf_source_text_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourceText.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourceText.h
)
target_include_directories(opf_source_text_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(opf_source_text_probe PRIVATE Qt6::Core)
add_test(NAME opf_source_text_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_source_text_parity_test.py
            $<TARGET_FILE:opf_source_text_probe>
)
set_tests_properties(opf_source_text_parity PROPERTIES TIMEOUT 30)
add_executable(opf_source_bytes_probe
    opf_source_bytes_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourceBytes.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourceBytes.h
    ${CMAKE_SOURCE_DIR}/src/Misc/TxtEncoding.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/TxtEncoding.h
    ${CMAKE_SOURCE_DIR}/src/Resource_Files/data/OPFLegacyCodecsData.qrc
)
target_include_directories(opf_source_bytes_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(opf_source_bytes_probe PRIVATE Qt6::Core Qt6::Core5Compat)
set_target_properties(opf_source_bytes_probe PROPERTIES AUTORCC ON)
add_test(NAME opf_source_bytes_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_source_bytes_parity_test.py
            $<TARGET_FILE:opf_source_bytes_probe>
)
set_tests_properties(opf_source_bytes_parity PROPERTIES TIMEOUT 900)
add_executable(opf_source_patch_probe
    opf_source_patch_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourcePatch.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourcePatch.h
)
target_include_directories(opf_source_patch_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(opf_source_patch_probe PRIVATE Qt6::Core EXPAT::EXPAT)
add_test(NAME opf_source_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_source_parity_test.py
            $<TARGET_FILE:opf_source_patch_probe>
)
set_tests_properties(opf_source_parity PROPERTIES TIMEOUT 60)
add_test(NAME opf_package_update_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_package_update_parity_test.py
            $<TARGET_FILE:opf_source_patch_probe>
)
set_tests_properties(opf_package_update_parity PROPERTIES TIMEOUT 120)
add_executable(manifest_id_rebase_probe
    manifest_id_rebase_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/ManifestIdRebase.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/ManifestIdRebase.h
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourcePatch.cpp
    ${CMAKE_SOURCE_DIR}/src/ResourceObjects/OPFSourcePatch.h
)
target_include_directories(manifest_id_rebase_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(manifest_id_rebase_probe PRIVATE Qt6::Core EXPAT::EXPAT)
add_test(NAME manifest_id_rebase_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/manifest_id_rebase_parity_test.py
            $<TARGET_FILE:manifest_id_rebase_probe>
)
set_tests_properties(manifest_id_rebase_parity PROPERTIES TIMEOUT 30)
add_executable(xml_well_formed_probe
    xml_well_formed_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.h
)
target_include_directories(xml_well_formed_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(xml_well_formed_probe PRIVATE Qt6::Core LibXml2::LibXml2)
add_test(NAME xml_well_formed_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/xml_well_formed_parity_test.py
            $<TARGET_FILE:xml_well_formed_probe>
)
set_tests_properties(xml_well_formed_parity PROPERTIES TIMEOUT 30)
add_executable(xml_processor_probe
    xml_processor_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlProcessor.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlProcessor.h
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/XmlWellFormed.h
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.cpp
    ${CMAKE_SOURCE_DIR}/src/Misc/ReplaceFunctions.h
)
target_include_directories(xml_processor_probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(xml_processor_probe PRIVATE Qt6::Core EXPAT::EXPAT LibXml2::LibXml2)
add_test(NAME xml_processor_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/xml_processor_parity_test.py
            $<TARGET_FILE:xml_processor_probe>
)
set_tests_properties(xml_processor_parity PROPERTIES TIMEOUT 300)
add_test(NAME opf_source
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_source_test.py
)
set_tests_properties(opf_source PROPERTIES TIMEOUT 30)
add_test(NAME opf_source_bytes
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_source_bytes_test.py
)
set_tests_properties(opf_source_bytes PROPERTIES TIMEOUT 30)

if(APPLE AND CMAKE_GENERATOR STREQUAL "Ninja" AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_test(NAME cmoa_epub_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_cmoa_epub_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(cmoa_epub_integration PROPERTIES
        TIMEOUT 120
        RUN_SERIAL TRUE
        SKIP_RETURN_CODE 77
    )
    add_test(NAME cmoa_preview_visual_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_cmoa_preview_visual_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(cmoa_preview_visual_integration PROPERTIES
        TIMEOUT 120
        RUN_SERIAL TRUE
        SKIP_RETURN_CODE 77
    )
    add_test(NAME opf_resource_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_opf_resource_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(opf_resource_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME navigation_repair_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_navigation_repair_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(navigation_repair_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME epub_version_spine_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_epub_version_spine_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(epub_version_spine_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME gumbo_empty_source_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_gumbo_empty_source_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(gumbo_empty_source_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME replace_function_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_replace_function_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(replace_function_integration PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME xml_processor_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_xml_processor_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(xml_processor_integration PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME plugin_package_update_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plugin_package_update_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(plugin_package_update_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME plugin_deployment_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plugin_deployment_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(plugin_deployment_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME plugin_session_package_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plugin_session_package_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(plugin_session_package_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME plugin_session_fault_recovery_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plugin_session_fault_recovery_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(plugin_session_fault_recovery_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME plugin_session_crash_recovery_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plugin_session_crash_recovery_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(plugin_session_crash_recovery_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME agent_workspace_package_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_workspace_package_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(agent_workspace_package_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME agent_plugin_development_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_plugin_development_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(agent_plugin_development_integration PROPERTIES TIMEOUT 100 RUN_SERIAL TRUE)
    add_test(NAME agent_interaction_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_interaction_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(agent_interaction_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME agent_conversation_navigation_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_conversation_navigation_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(agent_conversation_navigation_integration PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME agent_window_isolation_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_agent_window_isolation_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(agent_window_isolation_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME code_view_selection_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_code_view_selection_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(code_view_selection_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME code_view_replace_find_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_code_view_replace_find_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(code_view_replace_find_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME editor_undo_search_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_editor_undo_search_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(editor_undo_search_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME search_memory_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_search_memory_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(search_memory_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    foreach(version IN ITEMS epub2 epub3)
        add_test(NAME plain_text_export_${version}_integration
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_plain_text_export_integration.py
                    ${CMAKE_BINARY_DIR} --fixture ${version}
        )
        set_tests_properties(plain_text_export_${version}_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME main_window_noop_epub3_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_noop_integration.py
                ${CMAKE_BINARY_DIR} --fixture epub3
    )
    set_tests_properties(main_window_noop_epub3_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME main_window_noop_epub2_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_noop_integration.py
                ${CMAKE_BINARY_DIR} --fixture epub2
    )
    set_tests_properties(main_window_noop_epub2_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME main_window_layout_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_layout_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(main_window_layout_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME floating_stylesheet_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_floating_stylesheet_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(floating_stylesheet_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME non_rendering_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_non_rendering_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(non_rendering_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)

    add_test(NAME preview_scroll_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_preview_scroll_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(preview_scroll_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME book_browser_replace_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_book_browser_replace_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(book_browser_replace_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME book_browser_copy_rename_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_book_browser_copy_rename_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(book_browser_copy_rename_integration PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME lock_reentrancy_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_lock_reentrancy_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(lock_reentrancy_integration PROPERTIES TIMEOUT 200 RUN_SERIAL TRUE)
    add_test(NAME null_pointer_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_null_pointer_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(null_pointer_integration PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    foreach(epub_version IN ITEMS epub2 epub3)
        add_test(NAME legacy_plugin_binary_${epub_version}_integration
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_legacy_plugin_binary_integration.py
                    ${CMAKE_BINARY_DIR} --fixture ${epub_version}
        )
        set_tests_properties(legacy_plugin_binary_${epub_version}_integration PROPERTIES
            TIMEOUT 120 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME main_window_temp_cleanup_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_temp_cleanup_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(main_window_temp_cleanup_integration PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME main_window_noop_cmoa_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_noop_integration.py
                ${CMAKE_BINARY_DIR} --fixture cmoa
    )
    set_tests_properties(main_window_noop_cmoa_integration PROPERTIES
        TIMEOUT 120
        RUN_SERIAL TRUE
        SKIP_RETURN_CODE 77
    )
    add_test(NAME main_window_opf_completion_epub3_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_opf_completion_integration.py
                ${CMAKE_BINARY_DIR} --fixture epub3
    )
    set_tests_properties(main_window_opf_completion_epub3_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME main_window_opf_completion_epub2_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_main_window_opf_completion_integration.py
                ${CMAKE_BINARY_DIR} --fixture epub2
    )
    set_tests_properties(main_window_opf_completion_epub2_integration PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME clip_shortcut_badge_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_clip_shortcut_badge_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(clip_shortcut_badge_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME edit_toc_hierarchy_integration
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_edit_toc_hierarchy_integration.py
                ${CMAKE_BINARY_DIR}
    )
    set_tests_properties(edit_toc_hierarchy_integration PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
endif()

add_test(NAME vendored_source_manifest
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/vendored_source_manifest_test.py
)
set_tests_properties(vendored_source_manifest PROPERTIES TIMEOUT 30)

add_test(NAME ci_packaging
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/ci_packaging_test.py
)
set_tests_properties(ci_packaging PROPERTIES TIMEOUT 30)

add_test(NAME zh_cn_translation_coverage
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/zh_cn_translation_coverage_test.py
        --source-root ${CMAKE_SOURCE_DIR}
        --lupdate $<TARGET_FILE:Qt6::lupdate>
)
set_tests_properties(zh_cn_translation_coverage PROPERTIES TIMEOUT 60)

add_test(NAME zh_tw_translation_coverage
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/zh_cn_translation_coverage_test.py
        --source-root ${CMAKE_SOURCE_DIR}
        --lupdate $<TARGET_FILE:Qt6::lupdate>
        --locale zh_TW
)
set_tests_properties(zh_tw_translation_coverage PROPERTIES TIMEOUT 60)

add_test(NAME ja_translation_coverage
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/zh_cn_translation_coverage_test.py
        --source-root ${CMAKE_SOURCE_DIR}
        --lupdate $<TARGET_FILE:Qt6::lupdate>
        --locale ja
)
set_tests_properties(ja_translation_coverage PROPERTIES TIMEOUT 60)

add_test(NAME python_live_sdk
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/python_live_sdk_test.py
)
set_tests_properties(python_live_sdk PROPERTIES TIMEOUT 30)

add_test(NAME metaproc3_alternate_script
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/metaproc3_alternate_script_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(metaproc3_alternate_script PROPERTIES TIMEOUT 30)

add_test(NAME python_package_sync
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/python_package_sync_test.py
)
set_tests_properties(python_package_sync PROPERTIES TIMEOUT 30)

add_test(NAME sigil_mcp_backend
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sigil_mcp_backend_test.py
)
set_tests_properties(sigil_mcp_backend PROPERTIES TIMEOUT 30)

add_test(NAME sigil_mcp_proxy
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sigil_mcp_proxy_test.py
)
set_tests_properties(sigil_mcp_proxy PROPERTIES TIMEOUT 30)

add_test(NAME sigil_mcp_docs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sigil_mcp_docs_test.py
)
set_tests_properties(sigil_mcp_docs PROPERTIES TIMEOUT 30)

add_test(NAME sigil_epub_layout_skill
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sigil_epub_layout_skill_test.py
)
set_tests_properties(sigil_epub_layout_skill PROPERTIES TIMEOUT 30)

add_test(NAME sigil_mcp_protocol
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sigil_mcp_protocol_test.py
)
set_tests_properties(sigil_mcp_protocol PROPERTIES TIMEOUT 30)
if( APPLE )
    set_tests_properties(sigil_mcp_protocol PROPERTIES
        ENVIRONMENT "PYTHONPATH=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/python3lib"
    )
endif()

add_test(NAME plugin_openrpc_contract
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/plugin_openrpc_contract_test.py
)
set_tests_properties(plugin_openrpc_contract PROPERTIES TIMEOUT 30)

add_test(NAME legacy_plugin_api_surface
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/legacy_plugin_api_surface_test.py
)
set_tests_properties(legacy_plugin_api_surface PROPERTIES TIMEOUT 30)

add_test(NAME live_legacy_wrapper
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_legacy_wrapper_test.py
)
set_tests_properties(live_legacy_wrapper PROPERTIES TIMEOUT 30)

add_test(NAME live_launcher_compat
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_launcher_compat_test.py
)
set_tests_properties(live_launcher_compat PROPERTIES TIMEOUT 30)

add_test(NAME live_plugin_examples
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_plugin_examples_test.py
)
set_tests_properties(live_plugin_examples PROPERTIES TIMEOUT 30)

add_test(NAME live_plugin_docs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_plugin_docs_test.py
)
set_tests_properties(live_plugin_docs PROPERTIES TIMEOUT 30)

add_executable(plugin_transport_integration_test
    plugin_transport_integration_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.h
)

target_include_directories(plugin_transport_integration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_compile_definitions(plugin_transport_integration_test PRIVATE
    SIGIL_TEST_PYTHON="${Python3_EXECUTABLE}"
    SIGIL_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(plugin_transport_integration_test PRIVATE
    Qt6::Core
    Qt6::Network
)

add_test(NAME plugin_transport_integration COMMAND plugin_transport_integration_test)
set_tests_properties(plugin_transport_integration PROPERTIES TIMEOUT 30)

add_executable(plugin_launcher_integration_test
    plugin_launcher_integration_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginProtocol.h
)

target_include_directories(plugin_launcher_integration_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_compile_definitions(plugin_launcher_integration_test PRIVATE
    SIGIL_TEST_PYTHON="${Python3_EXECUTABLE}"
    SIGIL_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(plugin_launcher_integration_test PRIVATE
    Qt6::Core
    Qt6::Network
)

add_test(NAME plugin_launcher_integration COMMAND plugin_launcher_integration_test)
set_tests_properties(plugin_launcher_integration PROPERTIES TIMEOUT 30)

add_executable(plugin_text_edit_test
    plugin_text_edit_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.h
)

target_include_directories(plugin_text_edit_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(plugin_text_edit_test PRIVATE
    Qt6::Core
    Qt6::Gui
)

add_test(NAME plugin_text_edit COMMAND plugin_text_edit_test)
set_tests_properties(plugin_text_edit PROPERTIES TIMEOUT 30)

add_executable(plugin_text_transaction_test
    plugin_text_transaction_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.h
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.h
)

target_include_directories(plugin_text_transaction_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(plugin_text_transaction_test PRIVATE
    Qt6::Core
    Qt6::Gui
)

add_test(NAME plugin_text_transaction COMMAND plugin_text_transaction_test)
set_tests_properties(plugin_text_transaction PROPERTIES TIMEOUT 30)

add_executable(plugin_writer_lock_test
    plugin_writer_lock_test.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginWriterLock.h
)

target_include_directories(plugin_writer_lock_test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(plugin_writer_lock_test PRIVATE
    Qt6::Core
)

add_test(NAME plugin_writer_lock COMMAND plugin_writer_lock_test)
set_tests_properties(plugin_writer_lock PROPERTIES TIMEOUT 30)

add_test(NAME plugin_package_update
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/opf_package_update_test.py
)
set_tests_properties(plugin_package_update PROPERTIES TIMEOUT 30)

add_executable(agent_stream_decoder_test
    agent_stream_decoder_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentProviderPreset.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/OpenAICompatibleProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
)
target_include_directories(agent_stream_decoder_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_stream_decoder_test PRIVATE Qt6::Core Qt6::Network)
target_compile_features(agent_stream_decoder_test PRIVATE cxx_std_17)
add_test(NAME agent_stream_decoder COMMAND agent_stream_decoder_test)
set_tests_properties(agent_stream_decoder PROPERTIES TIMEOUT 30)

add_executable(agent_provider_cancel_test
    agent_provider_cancel_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentProviderPreset.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/OpenAICompatibleProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
)
target_include_directories(agent_provider_cancel_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_provider_cancel_test PRIVATE Qt6::Core Qt6::Network)
target_compile_features(agent_provider_cancel_test PRIVATE cxx_std_17)
add_test(NAME agent_provider_cancel COMMAND agent_provider_cancel_test)
set_tests_properties(agent_provider_cancel PROPERTIES TIMEOUT 15)

add_executable(agent_provider_catalog_test
    agent_provider_catalog_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentConnectionProbe.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentModelCatalog.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentProviderPreset.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/OpenAICompatibleProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Persistence/AgentSessionExport.cpp
)
target_include_directories(agent_provider_catalog_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_provider_catalog_test PRIVATE Qt6::Concurrent Qt6::Core Qt6::Network)
target_compile_features(agent_provider_catalog_test PRIVATE cxx_std_17)
add_test(NAME agent_provider_catalog COMMAND agent_provider_catalog_test)
set_tests_properties(agent_provider_catalog PROPERTIES TIMEOUT 30)

set(AGENT_CORE_SOURCES
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSkills.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/PromptAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/MockModelProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/BookTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ProofAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PreflightAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/TypesetEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
)

add_executable(agent_harness_test
    agent_harness_test.cpp
    ${AGENT_CORE_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentController.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/InteractionTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/DivParagraphTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/TocTools.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/TocTreeTransform.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphStylesheetResolver.cpp
)
target_include_directories(agent_harness_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_harness_test PRIVATE Qt6::Core Qt6::Gui Qt6::Xml)
target_compile_features(agent_harness_test PRIVATE cxx_std_17)
add_test(NAME agent_harness COMMAND agent_harness_test)
set_tests_properties(agent_harness PROPERTIES TIMEOUT 30)

add_executable(agent_prefix_cache_test
    agent_prefix_cache_test.cpp
    ${AGENT_CORE_SOURCES}
)
target_include_directories(agent_prefix_cache_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_prefix_cache_test PRIVATE Qt6::Core Qt6::Gui Qt6::Xml)
target_compile_features(agent_prefix_cache_test PRIVATE cxx_std_17)
add_test(NAME agent_prefix_cache COMMAND agent_prefix_cache_test)
set_tests_properties(agent_prefix_cache PROPERTIES TIMEOUT 30)

add_executable(agent_book_tools_test
    agent_book_tools_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/BookTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ProofAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PreflightAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/TypesetEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
)
target_include_directories(agent_book_tools_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_book_tools_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_book_tools_test PRIVATE cxx_std_17)
add_test(NAME agent_book_tools COMMAND agent_book_tools_test)
set_tests_properties(agent_book_tools PROPERTIES TIMEOUT 30)

add_executable(agent_preflight_test
    agent_preflight_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/BookTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ProofAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PreflightAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/TypesetEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
)
target_include_directories(agent_preflight_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_preflight_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_preflight_test PRIVATE cxx_std_17)
add_test(NAME agent_preflight COMMAND agent_preflight_test)
set_tests_properties(agent_preflight PROPERTIES TIMEOUT 30)

add_executable(agent_typeset_test
    agent_typeset_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSkills.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/PromptAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/BookTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ProofAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PreflightAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/TypesetEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
)
target_include_directories(agent_typeset_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_typeset_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_typeset_test PRIVATE cxx_std_17)
add_test(NAME agent_typeset COMMAND agent_typeset_test)
set_tests_properties(agent_typeset PROPERTIES TIMEOUT 30)

add_executable(agent_book_ops_test
    agent_book_ops_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Core/AgentSession.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/BookTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ProofAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PreflightAudit.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/TypesetEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
)
target_include_directories(agent_book_ops_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_book_ops_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_book_ops_test PRIVATE cxx_std_17)
add_test(NAME agent_book_ops COMMAND agent_book_ops_test)
set_tests_properties(agent_book_ops PROPERTIES TIMEOUT 30)

add_executable(agent_div_paragraph_tools_test
    agent_div_paragraph_tools_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/DivParagraphTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/BookLiveParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/CmoaParagraphNormalizer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphCssAnalyzer.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphNormalizationPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/BuiltinPlugins/DivParagraphStylesheetResolver.cpp
)
target_include_directories(agent_div_paragraph_tools_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_div_paragraph_tools_test PRIVATE Qt6::Core Qt6::Gui Qt6::Xml)
target_compile_features(agent_div_paragraph_tools_test PRIVATE cxx_std_17)
add_test(NAME agent_div_paragraph_tools COMMAND agent_div_paragraph_tools_test)
set_tests_properties(agent_div_paragraph_tools PROPERTIES TIMEOUT 30)

add_executable(agent_toc_tools_test
    agent_toc_tools_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/TocTools.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Tools/ToolRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/MemoryBookWorkspace.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/PatchRange.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ResourceMutations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/ContentOps.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Execution/BookEdits.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Security/PermissionPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Typeset/ManuscriptParser.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/PluginAPI/PluginTextTransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/BookManipulation/TocTreeTransform.cpp
)
target_include_directories(agent_toc_tools_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_toc_tools_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_toc_tools_test PRIVATE cxx_std_17)
add_test(NAME agent_toc_tools COMMAND agent_toc_tools_test)
set_tests_properties(agent_toc_tools PROPERTIES TIMEOUT 30)

add_executable(agent_launch_test
    agent_launch_test.cpp
    ${AGENT_CORE_SOURCES}
)
target_include_directories(agent_launch_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_launch_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_launch_test PRIVATE cxx_std_17)
add_test(NAME agent_launch COMMAND agent_launch_test)
set_tests_properties(agent_launch PROPERTIES TIMEOUT 30)

add_executable(agent_live_deepseek EXCLUDE_FROM_ALL
    agent_live_deepseek.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentModelCatalog.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/AgentProviderPreset.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/HistoryAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/OpenAICompatibleProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/Model/StreamingJsonDecoder.cpp
)
target_include_directories(agent_live_deepseek PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_live_deepseek PRIVATE Qt6::Core Qt6::Network)
target_compile_features(agent_live_deepseek PRIVATE cxx_std_17)

add_executable(agent_plan_comparison_dialog_test
    agent_plan_comparison_dialog_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentPlanComparisonDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentPlanComparisonDialog.h
)
target_include_directories(agent_plan_comparison_dialog_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_plan_comparison_dialog_test PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_features(agent_plan_comparison_dialog_test PRIVATE cxx_std_17)
add_test(NAME agent_plan_comparison_dialog COMMAND agent_plan_comparison_dialog_test)
set_tests_properties(agent_plan_comparison_dialog PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(agent_locations_test
    agent_locations_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentLocations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentLocations.h
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentMarkdown.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentMarkdown.h
)
target_include_directories(agent_locations_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_locations_test PRIVATE Qt6::Core Qt6::Gui)
target_compile_features(agent_locations_test PRIVATE cxx_std_17)
add_test(NAME agent_locations COMMAND agent_locations_test)
set_tests_properties(agent_locations PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(agent_dock_test
    agent_dock_test.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/AgentTypes.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentDock.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentDock.h
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentLocations.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentLocations.h
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentMarkdown.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentMarkdown.h
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentPlanComparisonDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/Agent/UI/AgentPlanComparisonDialog.h
)
target_include_directories(agent_dock_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(agent_dock_test PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_features(agent_dock_test PRIVATE cxx_std_17)
set_target_properties(agent_dock_test PROPERTIES AUTOMOC ON)
add_test(NAME agent_dock COMMAND agent_dock_test)
set_tests_properties(agent_dock PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_test(NAME agent_dock_contract
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/agent_dock_contract_test.py
            ${CMAKE_SOURCE_DIR}
)
set_tests_properties(agent_dock_contract PROPERTIES TIMEOUT 30)
