# The programs with a window.  Visualization needs Coin and SoQt, the plots
# need Qat, everything needs Qt.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qat REQUIRED)
find_package(SoQt REQUIRED)
set(CMAKE_BUILD_RPATH "${Qat_DIR}/../..")

set(ROOT ${CMAKE_SOURCE_DIR})

# --- visualization: the scene and its colours (Coin only), the viewer widget
#     (SoQt), and pictures without a window (CGL, so macOS only)
add_library(argonvis STATIC
  ${ROOT}/src/vis/MoleculeScene.cpp
  ${ROOT}/src/vis/AtomColours.cpp
  ${ROOT}/src/vis/MoleculeViewer.cpp)
target_include_directories(argonvis PUBLIC ${ROOT}/src/vis)
target_link_libraries(argonvis PUBLIC argoncore SoQt::SoQt Qt6::Widgets Qt6::Gui)
# pictures without a window: with CGL on macOS, with an OpenGL context of Qt's
# elsewhere (or on macOS too, to try that one: -DARGON_QT_OFFSCREEN=ON)
option(ARGON_QT_OFFSCREEN "Draw off screen with Qt's OpenGL context instead of CGL" OFF)
if(APPLE AND NOT ARGON_QT_OFFSCREEN)
  target_sources(argonvis PRIVATE ${ROOT}/src/vis/OffscreenRenderer.cpp)
  target_link_libraries(argonvis PUBLIC "-framework OpenGL")
else()
  find_package(Qt6 REQUIRED COMPONENTS OpenGL)
  target_sources(argonvis PRIVATE ${ROOT}/src/vis/OffscreenRendererQt.cpp)
  target_link_libraries(argonvis PUBLIC Qt6::OpenGL)
  target_compile_definitions(argonvis PUBLIC ARGON_OFFSCREEN_QT)
endif()
target_compile_definitions(argonvis PUBLIC ARGON_OFFSCREEN)

# --- a picture of the atoms without a window
add_executable(snapshot ${ROOT}/apps/snapshot.cpp)
target_link_libraries(snapshot PRIVATE argonvis)

# --- the main window
set(CMAKE_AUTOMOC ON)
add_library(argongui STATIC
  ${ROOT}/src/gui/MainWindow.cpp
  ${ROOT}/src/gui/RunDialog.cpp
  ${ROOT}/src/gui/Plotables.cpp
  ${ROOT}/src/gui/PlotPane.cpp
  ${ROOT}/src/gui/SeriesPlot.cpp
  ${ROOT}/src/gui/Chart.cpp
  ${ROOT}/src/gui/PhaseDiagramWidget.cpp
  ${ROOT}/src/gui/StagePanel.cpp
  ${ROOT}/src/gui/Explorer.cpp
  ${ROOT}/src/gui/Intro.cpp
  ${ROOT}/src/gui/GifWriter.cpp)
target_include_directories(argongui PUBLIC ${ROOT}/src/gui)
# where the two typefaces of the window are, for a program that is not run from bin/
target_compile_definitions(argongui PUBLIC ARGON_FONT_DIR="${ROOT}/fonts")
target_link_libraries(argongui PUBLIC argonvis argoncore
  Qat::QatPlotWidgets Qat::QatPlotting Qat::QatDataAnalysis Qat::QatGenericFunctions
  Qt6::Widgets Qt6::Gui Qt6::Core)

add_executable(argon ${ROOT}/apps/argon.cpp)
target_link_libraries(argon PRIVATE argongui)

# --- the atoms of one run in a viewer: the test program of the visualization
add_executable(viewsystem ${ROOT}/apps/viewsystem.cpp)
target_link_libraries(viewsystem PRIVATE argonvis)

# --- a film of a recorded process, drawn without a window
add_executable(animate ${ROOT}/apps/animate.cpp)
target_link_libraries(animate PRIVATE argongui)

# --- an example of analysis after the runs, plotted with Qat
add_executable(analyse ${ROOT}/apps/analyse.cpp)
target_link_libraries(analyse PRIVATE argongui)

# --- the window tested without a screen
add_executable(test_gui ${ROOT}/tests/test_gui.cpp)
target_include_directories(test_gui PRIVATE ${ROOT}/tests)
target_link_libraries(test_gui PRIVATE argongui)
set_target_properties(test_gui PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
add_test(NAME gui COMMAND test_gui)
set_tests_properties(gui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# --- figures and tables of the report from the files of argonbatch
#     (Qat's interpolating function needs GSL)
find_package(GSL REQUIRED)
add_executable(makeplots ${ROOT}/apps/makeplots.cpp)
target_link_libraries(makeplots PRIVATE argongui GSL::gsl)
