cmake_minimum_required(VERSION 3.21)
project(vibe VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# 6.4 is what Debian 12 and Ubuntu 24.04 ship.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Svg Network DBus Concurrent)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB vibe_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM vibe_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(vibe_core STATIC ${vibe_sources})
target_include_directories(vibe_core PUBLIC src)
target_link_libraries(vibe_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg Qt6::Network Qt6::DBus Qt6::Concurrent)
target_compile_options(vibe_core PUBLIC -Wall -Wextra)
target_compile_definitions(vibe_core PUBLIC VIBE_VERSION="${PROJECT_VERSION}" QT_NO_CAST_FROM_BYTEARRAY)

# The QML goes in as source, never as compiled caches: those only match the
# one Qt version they were built with, and release binaries run on several.
file(GLOB vibe_qml CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} src/qml/*.qml src/qml/*.js)
file(GLOB vibe_assets CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}
  src/i18n/*.json src/icons/*.svg src/fonts/*.ttf src/demo/*)
function(vibe_resources target)
  foreach(file ${vibe_qml})
    get_filename_component(name ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS qml/${name})
  endforeach()
  foreach(file ${vibe_assets})
    string(REGEX REPLACE "^src/" "" name ${file})
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
  endforeach()
  set_source_files_properties(share/vibe.svg PROPERTIES QT_RESOURCE_ALIAS vibe.svg)
  set_source_files_properties(share/vibe-symbolic.svg PROPERTIES QT_RESOURCE_ALIAS icons/vibe.svg)
  qt_add_resources(${target} "vibe_files" PREFIX "/"
    FILES ${vibe_qml} ${vibe_assets} share/vibe.svg share/vibe-symbolic.svg)
endfunction()

add_executable(vibe src/main.cpp)
target_link_libraries(vibe PRIVATE vibe_core)
vibe_resources(vibe)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
  target_link_options(vibe PRIVATE -s)
endif()

# Each tests/<name>_tests.cpp is one test program. A release build for other
# distros turns them off.
option(VIBE_TESTS "Build the tests" ON)
if(VIBE_TESTS)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  enable_testing()
  file(GLOB vibe_tests CONFIGURE_DEPENDS tests/*_tests.cpp)
  foreach(source ${vibe_tests})
    get_filename_component(test ${source} NAME_WE)
    add_executable(${test} ${source} tests/helpers.h)
    target_include_directories(${test} PRIVATE tests)
    target_compile_definitions(${test} PRIVATE VIBE_SOURCE_DIR="${CMAKE_SOURCE_DIR}" VIBE_BINARY="$<TARGET_FILE:vibe>")
    target_link_libraries(${test} PRIVATE vibe_core Qt6::Test)
    vibe_resources(${test})
    add_dependencies(${test} vibe)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 180
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
  endforeach()
  add_test(NAME installer_tests COMMAND bash ${CMAKE_SOURCE_DIR}/tests/installer_test.sh $<TARGET_FILE:vibe>)
endif()

include(GNUInstallDirs)
install(TARGETS vibe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/vibe.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/vibe.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES share/folder-vibe.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/places)
install(FILES share/vibe-symbolic.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/vibe)
