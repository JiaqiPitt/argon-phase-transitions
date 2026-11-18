cmake_minimum_required(VERSION 3.28)
project(argon LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Eigen3 REQUIRED)
find_package(Threads REQUIRED)

# The programs are put in bin/, next to the sources, so that they are run as
# ./bin/argon from the folder of the project.  The tests stay in the build
# folder.  A second build that should leave bin/ alone (with a sanitizer, say)
# names another place: -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=...
if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
endif()

# --- the simulation code: the model, MD, MC, post-processing and the
#     framework that runs them.  Standard C++ and Eigen only, no Qt.
add_library(argoncore STATIC
  src/model/System.cpp
  src/md/MolecularDynamics.cpp
  src/mc/MonteCarlo.cpp
  src/post/RadialDistribution.cpp
  src/post/Statistics.cpp
  src/post/Structure.cpp
  src/framework/RunConfig.cpp
  src/framework/Frame.cpp
  src/framework/Recorder.cpp
  src/framework/PhaseDiagram.cpp
  src/framework/SimulationFactory.cpp
  src/framework/Run.cpp
  src/framework/RunManager.cpp
  src/framework/Results.cpp
  src/framework/Data.cpp)
target_include_directories(argoncore PUBLIC
  src/model src/md src/mc src/post src/framework)
target_link_libraries(argoncore PUBLIC Eigen3::Eigen Threads::Threads)

# --- runs a configuration file without any window
add_executable(argonbatch apps/argonbatch.cpp)
target_link_libraries(argonbatch PRIVATE argoncore)

# --- looks into a folder of results; turns recorded frames into text
add_executable(argondata apps/argondata.cpp)
target_link_libraries(argondata PRIVATE argoncore)

# --- tests:  ctest --output-on-failure
enable_testing()
foreach(name system md mc post framework agreement)
  add_executable(test_${name} tests/test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE argoncore)
  set_target_properties(test_${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  add_test(NAME ${name} COMMAND test_${name})
endforeach()

# --- everything with a window: Qt, Qat and Open Inventor
option(ARGON_GUI "Build the graphical programs" ON)
if(ARGON_GUI)
  add_subdirectory(src/gui)
endif()
