cmake_minimum_required(VERSION 3.16)
project(mcprack-tui VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl>=7.66)
find_package(nlohmann_json REQUIRED)
pkg_check_modules(MD4C REQUIRED IMPORTED_TARGET md4c)
find_package(Intl REQUIRED)
find_program(MSGFMT_EXECUTABLE msgfmt REQUIRED)

# FreeBSD's tvision has a CMake config only.
pkg_check_modules(TVISION IMPORTED_TARGET tvision)
if(TVISION_FOUND)
    set(TVISION_TARGET PkgConfig::TVISION)
else()
    find_package(tvision CONFIG REQUIRED)
    set(TVISION_TARGET tvision::tvision)
endif()

# Where there is no tvterm package, tvterm-core can be built in from its source.
set(MCPRACK_TUI_TVTERM_SOURCE "" CACHE PATH "tvterm source tree to build and link statically")
if(MCPRACK_TUI_TVTERM_SOURCE)
    set(TVTERM_BUILD_APP OFF CACHE BOOL "" FORCE)
    set(TVTERM_USE_SYSTEM_TVISION ON CACHE BOOL "" FORCE)
    set(TVTERM_USE_SYSTEM_LIBVTERM ON CACHE BOOL "" FORCE)
    set(TVTERM_OPTIMIZE_BUILD OFF CACHE BOOL "" FORCE)
    add_subdirectory("${MCPRACK_TUI_TVTERM_SOURCE}" "${CMAKE_BINARY_DIR}/tvterm" EXCLUDE_FROM_ALL)
    set(TVTERM_TARGET tvterm-core)
else()
    pkg_check_modules(TVTERM REQUIRED IMPORTED_TARGET tvterm-core)
    set(TVTERM_TARGET PkgConfig::TVTERM)
endif()

# Likewise tvision-widgets (https://github.com/VitexSoftware/tvision-widgets).
set(MCPRACK_TUI_TVWIDGETS_SOURCE "" CACHE PATH "tvision-widgets source tree to build and link statically")
if(MCPRACK_TUI_TVWIDGETS_SOURCE)
    # Its own tests are not ours to run.
    set(BUILD_TESTING OFF)
    add_subdirectory("${MCPRACK_TUI_TVWIDGETS_SOURCE}" "${CMAKE_BINARY_DIR}/tvwidgets" EXCLUDE_FROM_ALL)
    unset(BUILD_TESTING)
else()
    find_package(tvision-widgets 0.2.1 CONFIG REQUIRED)
endif()

set(MCPRACK_TUI_LOCALEDIR "${CMAKE_INSTALL_FULL_LOCALEDIR}" CACHE PATH
    "Directory the .mo catalogs are loaded from at runtime")
set(MO_FILES "")
foreach(lang cs)
    set(po_file "${CMAKE_SOURCE_DIR}/po/${lang}.po")
    # Next to the binary, so that an uninstalled build is translated too.
    set(mo_dir "${CMAKE_BINARY_DIR}/locale/${lang}/LC_MESSAGES")
    set(mo_file "${mo_dir}/mcprack-tui.mo")
    file(MAKE_DIRECTORY "${mo_dir}")
    add_custom_command(OUTPUT "${mo_file}"
        COMMAND "${MSGFMT_EXECUTABLE}" --check -o "${mo_file}" "${po_file}"
        DEPENDS "${po_file}")
    list(APPEND MO_FILES "${mo_file}")
    install(FILES "${mo_file}" DESTINATION "${CMAKE_INSTALL_LOCALEDIR}/${lang}/LC_MESSAGES")
endforeach()
add_custom_target(translations ALL DEPENDS ${MO_FILES})

# Everything that does not need a terminal; shared with the tests.
add_library(core STATIC
    source/AgentTools.cpp
    source/ApiClient.cpp
    source/Caterpillar.cpp
    source/Chat.cpp
    source/Comparison.cpp
    source/Fields.cpp
    source/Markdown.cpp
    source/Paste.cpp
    source/Results.cpp
    source/Settings.cpp
    source/SyncTools.cpp
    source/Util.cpp
    source/i18n.cpp
)
target_include_directories(core PUBLIC include ${Intl_INCLUDE_DIRS})
target_link_libraries(core PUBLIC PkgConfig::CURL PkgConfig::MD4C nlohmann_json::nlohmann_json ${Intl_LIBRARIES})
target_compile_options(core PUBLIC -Wall -Wextra)
target_compile_definitions(core PUBLIC
    MCPRACK_TUI_LOCALEDIR="${MCPRACK_TUI_LOCALEDIR}"
    MCPRACK_TUI_GETTEXT_DOMAIN="mcprack-tui"
    MCPRACK_TUI_VERSION="${PROJECT_VERSION}"
)

add_executable(mcprack-tui
    source/main.cpp
    source/AboutView.cpp
    source/AgentWindow.cpp
    source/BroadcastWindow.cpp
    source/CheckList.cpp
    source/ComparisonsWindow.cpp
    source/AppButton.cpp
    source/ApprovalPanel.cpp
    source/AppDeskTop.cpp
    source/AppShell.cpp
    source/Benchmark.cpp
    source/BenchmarkWizard.cpp
    source/Handover.cpp
    source/AppStatusLine.cpp
    source/ChatInput.cpp
    source/ChatWindow.cpp
    source/Dialogs.cpp
    source/EntityDetailView.cpp
    source/EntityListView.cpp
    source/EntityRegistry.cpp
    source/FormDialog.cpp
    source/Operations.cpp
    source/SavedChats.cpp
    source/SimpleListViewer.cpp
    source/StatusView.cpp
    source/SyncWindow.cpp
    source/TranscriptView.cpp
    source/WindowColors.cpp
)
target_link_libraries(mcprack-tui PRIVATE core ${TVTERM_TARGET} tvwidgets::tvwidgets ${TVISION_TARGET})
add_dependencies(mcprack-tui translations)
install(TARGETS mcprack-tui RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

# The benchmark runner; a copy next to the binary serves the uninstalled build.
foreach(file bench.py tasks.py tasks.list)
    configure_file("benchmark/${file}" "${CMAKE_BINARY_DIR}/benchmark/${file}" COPYONLY)
endforeach()
install(PROGRAMS benchmark/bench.py DESTINATION "${CMAKE_INSTALL_DATADIR}/mcprack-tui/benchmark")
install(FILES benchmark/tasks.py benchmark/tasks.list DESTINATION "${CMAKE_INSTALL_DATADIR}/mcprack-tui/benchmark")

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(core-check tests/core_check.cpp)
    target_link_libraries(core-check PRIVATE core)
    add_test(NAME core COMMAND core-check)
    add_test(NAME api COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tests/run_api_check.py" $<TARGET_FILE:core-check>)
    set_tests_properties(core api PROPERTIES TIMEOUT 60)
endif()
