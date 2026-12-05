# Pansélinos - test autonome du lot E0-3 (outils, réserve, dépôt)
#   cmake -S tools/cleaningtools -B build/cleaningtools -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/cleaningtools
#   ctest --test-dir build/cleaningtools --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_cleaningtools CXX)

# Unreal 5 compile en C++20 : tester aussi avec -DPAN_CXX_STANDARD=20.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ du test (17 ou 20)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)
set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

# Mêmes réglages que tools/contracts : avertissements stricts sur le code du
# lot (Unreal met l'ombrage en erreur), sources du lot B et des contrats sans
# -Werror (elles ne sont pas à nous).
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
add_library(pan_e03_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_e03_deps PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_e03_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot E0-3 : C++17 pur. La colle Unreal (PanCleaningToolComponent,
# PanDepotActor) n'est compilée que sur le PC, à l'intégration.
set(PAN_E03_CORE
  ${PAN_SRC}/Private/CleaningTools/PanToolJson.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolBalance.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolCatalog.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolHead.cpp
  ${PAN_SRC}/Private/CleaningTools/PanPlayerTools.cpp
  ${PAN_SRC}/Private/Depot/PanDepot.cpp
  ${PAN_SRC}/Private/Depot/PanPylon.cpp)
add_library(pan_e03_core STATIC ${PAN_E03_CORE})
target_include_directories(pan_e03_core PUBLIC ${PAN_SRC}/Public)
target_link_libraries(pan_e03_core PUBLIC pan_e03_deps)
target_compile_options(pan_e03_core PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# Chaque en-tête public du lot (hors colle Unreal) doit compiler seul.
set(PAN_E03_HEADERS
  CleaningTools/PanToolBalance.h
  CleaningTools/PanToolCatalog.h
  CleaningTools/PanToolHead.h
  CleaningTools/PanReserve.h
  CleaningTools/PanPlayerTools.h
  CleaningTools/PanInputScheme.h
  Depot/PanDepot.h
  Depot/PanPylon.h)
set(PAN_SELF_CONTAINED_SOURCES)
foreach(H ${PAN_E03_HEADERS})
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_SELF_CONTAINED_SOURCES ${TU})
endforeach()

add_executable(test_cleaningtools test_cleaningtools.cpp ${PAN_SELF_CONTAINED_SOURCES})
target_link_libraries(test_cleaningtools PRIVATE pan_e03_core)
target_compile_options(test_cleaningtools PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_cleaningtools PRIVATE
  PAN_BALANCE_EXAMPLE="${PAN_ROOT}/docs/contrats/exemples/balance_ere0.exemple.json"
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")
if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # g++ ignore les pragmas de mode flottant : l'empreinte peut changer.
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_cleaningtools PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

add_test(NAME outils_reserve_depot COMMAND test_cleaningtools)
