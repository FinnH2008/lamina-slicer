cmake_minimum_required(VERSION 3.24)
project(Lamina VERSION 0.5.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(LAMINA_DEV_SHOTS "Bildschirmfotos aller Seiten fuer die Entwicklung" OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick Quick3D QuickControls2 Network Concurrent CorePrivate ShaderTools Test)
qt_standard_project_setup(REQUIRES 6.8)
if(MSVC)
  add_compile_options(/W4 /utf-8 /wd4100)
else()
  add_compile_options(-Wall -Wextra)
endif()

add_library(lamina_core STATIC
  src/core/Library.cpp src/core/Recipe.cpp src/core/Rig.cpp src/core/Mesh.cpp src/core/Paint.cpp src/core/Plate3mf.cpp src/core/GCode.cpp src/core/Glide.cpp src/core/Thermo.cpp
  src/core/Engine.cpp src/core/Engine.h src/core/Uploader.cpp src/core/Uploader.h
  src/core/Updater.cpp src/core/Updater.h src/core/Monitor.cpp src/core/Monitor.h
  src/core/Settings.cpp src/core/Thumbnail.cpp src/core/Advisor.cpp src/core/Brain.cpp src/core/Brain.h
  src/core/Shape.cpp src/core/Analysis.cpp src/core/Project.cpp)
target_include_directories(lamina_core PUBLIC src)
target_link_libraries(lamina_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network PRIVATE Qt6::CorePrivate Qt6::Concurrent)

qt_add_executable(lamina src/main.cpp)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
file(GLOB LAMINA_QML RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml)
set(LAMINA_MATERIALS qml/toolpath.vert qml/toolpath.frag qml/thing.vert qml/thing.frag)
foreach(f ${LAMINA_QML} ${LAMINA_MATERIALS})
  get_filename_component(n ${f} NAME)
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
endforeach()
qt_add_qml_module(lamina URI Lamina VERSION 1.0
  QML_FILES ${LAMINA_QML}
  SOURCES src/App.cpp src/Workshop.cpp src/App.h src/Guide.cpp src/Guide.h src/Scene.cpp src/Scene.h src/Geometry.cpp src/Geometry.h
  RESOURCES ${LAMINA_MATERIALS})
qt_add_shaders(lamina backdrop PREFIX /shader BASE qml FILES qml/backdrop.frag)
file(GLOB LAMINA_PROFILES CONFIGURE_DEPENDS profiles/*.json)
qt_add_resources(lamina profiles PREFIX / BASE ${CMAKE_SOURCE_DIR} FILES ${LAMINA_PROFILES})
qt_add_resources(lamina assets PREFIX / BASE ${CMAKE_SOURCE_DIR}/assets FILES
  assets/BricolageGrotesque.ttf assets/AtkinsonHyperlegibleNext.ttf assets/samples/lamina-turm.stl assets/lamina.png assets/ai.json)
target_link_libraries(lamina PRIVATE lamina_core Qt6::Qml Qt6::Quick Qt6::Quick3D Qt6::QuickControls2 Qt6::Concurrent)
target_compile_definitions(lamina PRIVATE LAMINA_VERSION="${PROJECT_VERSION}" $<$<BOOL:${LAMINA_DEV_SHOTS}>:LAMINA_DEV_SHOTS>)
set_target_properties(lamina PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME Lamina
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
if(WIN32)
  configure_file(packaging/lamina.rc.in lamina.rc @ONLY)
  target_sources(lamina PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/lamina.rc)
endif()

enable_testing()
qt_add_executable(lamina_tests tests/tests.cpp)
target_link_libraries(lamina_tests PRIVATE lamina_core Qt6::Test Qt6::CorePrivate)
target_compile_definitions(lamina_tests PRIVATE LAMINA_SOURCE="${CMAKE_SOURCE_DIR}")
target_include_directories(lamina_tests PRIVATE src)
add_test(NAME core COMMAND lamina_tests)
