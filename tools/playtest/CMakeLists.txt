# Pansélinos - télémétrie de playtest (lot E0-11) : test du cœur et du rapport.
#   cmake -S tools -B build && cmake --build build && ctest --test-dir build -R telemetrie
# (ou seul : cmake -S tools/playtest -B build/playtest)
cmake_minimum_required(VERSION 3.16)
project(pan_playtest CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

if(MSVC)
  set(PAN_PLAYTEST_WARNINGS /W4 /WX /utf-8 /permissive-)
else()
  set(PAN_PLAYTEST_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
endif()

add_library(playtest_telemetry STATIC ${PAN_SRC}/Private/Telemetry/PanTelemetry.cpp)
target_include_directories(playtest_telemetry PUBLIC ${PAN_SRC}/Public)
target_compile_options(playtest_telemetry PRIVATE ${PAN_PLAYTEST_WARNINGS})

add_executable(test_telemetry test_telemetry.cpp)
target_link_libraries(test_telemetry PRIVATE playtest_telemetry)
target_compile_options(test_telemetry PRIVATE ${PAN_PLAYTEST_WARNINGS})

set(PAN_SYNTH ${CMAKE_CURRENT_BINARY_DIR}/session_synthetique.jsonl)
add_test(NAME telemetrie COMMAND test_telemetry ${PAN_SYNTH})

if(NOT Python3_FOUND)
  find_package(Python3 COMPONENTS Interpreter)
endif()
if(Python3_FOUND)
  add_test(NAME rapport_session
    COMMAND ${Python3_EXECUTABLE} -I -B ${CMAKE_CURRENT_SOURCE_DIR}/test_rapport.py ${PAN_SYNTH})
  set_tests_properties(rapport_session PROPERTIES DEPENDS telemetrie)
endif()
