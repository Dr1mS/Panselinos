# Pansélinos - test autonome du lot E0-16 (fusée et silo du hub de l'ère 0)
#   cmake -S tools/launch -B build/launch -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/launch
#   ctest --test-dir build/launch --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_launch CXX)

# Unreal 5 compile en C++20 : tester aussi avec -DPAN_CXX_STANDARD=20.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ du test (17 ou 20)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PAN_SRC ${PAN_ROOT}/PanselinosPOC/Source/PanselinosPOC)

option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast" OFF)
if(MSVC)
  set(PAN_LAUNCH_STRICT /W4 /WX /utf-8 /permissive- /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
  if(PAN_FAST_FP)
    set(PAN_LAUNCH_FP /fp:fast /arch:AVX2)
  else()
    set(PAN_LAUNCH_FP /fp:precise)
  endif()
else()
  set(PAN_LAUNCH_STRICT -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror
    -fno-exceptions -fno-rtti)
  if(PAN_FAST_FP)
    set(PAN_LAUNCH_FP -ffast-math -ffp-contract=off -march=native)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      list(APPEND PAN_LAUNCH_FP -Wno-invalid-feature-combination)  # clang 18 sur processeur AVX10
    endif()
  else()
    set(PAN_LAUNCH_FP -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Dépendances en lecture seule : lot B (maths), contrats E0-0, dépôt E0-3,
# économie E0-4. Compilées sans -Werror : elles ne sont pas à nous.
add_library(launch_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${PAN_SRC}/Private/Depot/PanDepot.cpp
  ${PAN_SRC}/Private/Economy/PanJsonLite.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyCatalog.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyAuthority.cpp)
target_include_directories(launch_deps PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Economy)
target_compile_options(launch_deps PRIVATE ${PAN_LAUNCH_FP})
if(NOT MSVC)
  target_compile_options(launch_deps PRIVATE -fno-exceptions -fno-rtti)
endif()

# Cœur du lot E0-16 : C++17 pur. La colle Unreal (acteur du pas de tir) est
# faite sur le PC, à l'intégration (voir INTEGRATION.md).
add_library(launch_core STATIC
  ${PAN_SRC}/Private/Launch/PanLaunchBalance.cpp
  ${PAN_SRC}/Private/Launch/PanLaunchPad.cpp)
target_include_directories(launch_core PUBLIC ${PAN_SRC}/Public)
target_link_libraries(launch_core PUBLIC launch_deps)
target_compile_options(launch_core PRIVATE ${PAN_LAUNCH_STRICT} ${PAN_LAUNCH_FP})

# Chaque en-tête public du lot doit compiler seul.
set(PAN_LAUNCH_SEUL)
foreach(H Launch/PanLaunchBalance.h Launch/PanLaunchPad.h)
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_LAUNCH_SEUL ${TU})
endforeach()

add_executable(test_launch test_launch.cpp ${PAN_LAUNCH_SEUL})
target_link_libraries(test_launch PRIVATE launch_core)
target_compile_options(test_launch PRIVATE ${PAN_LAUNCH_STRICT} ${PAN_LAUNCH_FP})
target_compile_definitions(test_launch PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json"
  PAN_LAUNCH_DATA="${PAN_ROOT}/PanselinosPOC/Data/Launch/ere0.json")

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
else()
  # Mesurée le 15 décembre 2026 (charges recalées par E0-17) : g++ 13 et clang 18, C++17 et C++20, clang en fast-math.
  target_compile_definitions(test_launch PRIVATE PAN_LAUNCH_REFERENCE=0x9c45fc14d1e3b94bull)
endif()

add_test(NAME fusee_silo COMMAND test_launch)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME fusee_charges_2_minutes COMMAND ${Python3_EXECUTABLE} -I -X utf8 ${CMAKE_CURRENT_SOURCE_DIR}/dimensionner.py
    ${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json --verifier ${PAN_ROOT}/PanselinosPOC/Data/Launch/ere0.json)
endif()
