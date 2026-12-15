# Pansélinos - test autonome du lot E0-18 (QG évolutif)
#   cmake -S tools/hq -B build/hq -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/hq
#   ctest --test-dir build/hq --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_hq CXX)

# Unreal 5 compile en C++20 : tester aussi avec -DPAN_CXX_STANDARD=20.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ du test (17 ou 20)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)
set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

# Mêmes réglages que tools/cleaningtools : avertissements stricts sur le code du
# lot, sources du lot B et des contrats sans -Werror (elles ne sont pas à nous).
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast, pour vérifier la protection des pragmas" OFF)
if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(PAN_FP_FLAGS /fp:precise)
  endif()
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Dépendances en lecture seule : lot B (maths déterministes, cube-sphère) et contrats E0-0.
add_library(pan_e018_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_e018_deps PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_e018_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot E0-18 : C++17 pur, sans Unreal.
add_library(pan_e018_core STATIC
  ${PAN_SRC}/Private/Hq/PanHqJson.cpp
  ${PAN_SRC}/Private/Hq/PanHqData.cpp
  ${PAN_SRC}/Private/Hq/PanHqProbe.cpp
  ${PAN_SRC}/Private/Hq/PanHq.cpp)
target_include_directories(pan_e018_core PUBLIC ${PAN_SRC}/Public)
target_link_libraries(pan_e018_core PUBLIC pan_e018_deps)
target_compile_options(pan_e018_core PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# Chaque en-tête public du lot doit compiler seul.
set(PAN_E018_HEADERS Hq/PanHqData.h Hq/PanHqProbe.h Hq/PanHq.h)
set(PAN_SELF_CONTAINED_SOURCES)
foreach(H ${PAN_E018_HEADERS})
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_SELF_CONTAINED_SOURCES ${TU})
endforeach()

add_executable(test_hq test_hq.cpp ${PAN_SELF_CONTAINED_SOURCES})
target_link_libraries(test_hq PRIVATE pan_e018_core)
target_include_directories(test_hq PRIVATE ${PAN_SRC}/Private/Hq)
target_compile_options(test_hq PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_hq PRIVATE
  PAN_HQ_DATA="${PAN_ROOT}/PanselinosPOC/Data/Hq/qg_ere0.json"
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")
if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # g++ ignore les pragmas de mode flottant : l'empreinte peut changer.
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_hq PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

add_test(NAME qg_evolutif COMMAND test_hq)
