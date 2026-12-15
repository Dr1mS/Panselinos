# Pansélinos - tests du lot E0-10 (coop du gameplay)
#   cmake -S tools/coop -B build/coop -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/coop
#   ctest --test-dir build/coop --output-on-failure
# Aussi pris par le CMake racine (tools/CMakeLists.txt, lot E0-11).
cmake_minimum_required(VERSION 3.16)
project(pan_coop CXX)

# Le cœur est en C++17 ; Unreal 5 compile en C++20 : -DPAN_CXX_STANDARD=20 le vérifie
# (le CMake racine le fait avec -DPAN_CXX20=ON).
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ (17, ou 20 comme Unreal 5)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PAN_SRC ${PAN_ROOT}/PanselinosPOC/Source/PanselinosPOC)

option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast" OFF)
if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
  set(PAN_UNREAL_FLAGS /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
  set(PAN_STRICT_FP /fp:precise)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(PAN_FP_FLAGS /fp:precise)
  endif()
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  # Comme un module Unreal : ni exceptions ni RTTI.
  set(PAN_UNREAL_FLAGS -fno-exceptions -fno-rtti)
  set(PAN_STRICT_FP -ffp-contract=off -fno-fast-math)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Lecture seule : lot B (maths déterministes, cube-sphère), géométrie des contrats (E0-0),
# et les cœurs que la coop transporte : propreté (E0-1), outils et dépôt (E0-3), économie (E0-4),
# QG évolutif (E0-18) et sa trésorerie (E0-22).
# Mêmes options flottantes que le module ; pas de -Werror sur ce qui n'est pas à nous.
add_library(pan_coop_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanliness.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessRaster.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolJson.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolBalance.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolCatalog.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolHead.cpp
  ${PAN_SRC}/Private/CleaningTools/PanPlayerTools.cpp
  ${PAN_SRC}/Private/Depot/PanDepot.cpp
  ${PAN_SRC}/Private/Economy/PanJsonLite.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyCatalog.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyAuthority.cpp
  ${PAN_SRC}/Private/Economy/PanEconomySave.cpp
  ${PAN_SRC}/Private/Economy/PanHqTreasury.cpp
  ${PAN_SRC}/Private/Hq/PanHqJson.cpp
  ${PAN_SRC}/Private/Hq/PanHqData.cpp
  ${PAN_SRC}/Private/Hq/PanHqProbe.cpp
  ${PAN_SRC}/Private/Hq/PanHq.cpp)
target_include_directories(pan_coop_deps PUBLIC ${PAN_SRC}/Public
  PRIVATE ${PAN_SRC}/Private/Cleanliness ${PAN_SRC}/Private/Economy)
target_compile_options(pan_coop_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot E0-10 : avertissements stricts, sans exceptions ni RTTI, mode flottant du module.
add_library(pan_coop STATIC
  ${PAN_SRC}/Private/Coop/PanCoopProtocol.cpp
  ${PAN_SRC}/Private/Coop/PanCoopHost.cpp
  ${PAN_SRC}/Private/Coop/PanCoopClient.cpp
  ${PAN_SRC}/Private/Coop/PanCoopGeometry.cpp)
target_include_directories(pan_coop PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Coop)
target_compile_options(pan_coop PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_UNREAL_FLAGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_coop PUBLIC pan_coop_deps)

# Chaque en-tête public du lot compile seul.
set(PAN_COOP_HEADERS Coop/PanCoopProtocol.h Coop/PanCoopHost.h Coop/PanCoopClient.h)
set(PAN_COOP_SEUL)
foreach(H ${PAN_COOP_HEADERS})
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_COOP_SEUL ${TU})
endforeach()

# Positions des scénarios, toujours en flottant strict : mêmes entrées dans
# toutes les configurations (le test compare une empreinte).
add_library(pan_coop_scenario STATIC coop_scenario.cpp)
target_include_directories(pan_coop_scenario PUBLIC ${PAN_SRC}/Public ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pan_coop_scenario PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_STRICT_FP})
target_link_libraries(pan_coop_scenario PUBLIC pan_coop_deps)

add_executable(test_coop test_coop.cpp ${PAN_COOP_SEUL})
target_link_libraries(test_coop PRIVATE pan_coop pan_coop_scenario)
target_compile_options(test_coop PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_coop PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

add_executable(sim_coop sim_coop.cpp)
target_link_libraries(sim_coop PRIVATE pan_coop pan_coop_scenario)
target_compile_options(sim_coop PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(sim_coop PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

# Carte partagée en coop : le cœur de la couverture du lot E0-19 (lecture seule),
# transporté par le protocole du lot.
add_library(pan_coop_map STATIC
  ${PAN_SRC}/Private/Map/PanMapCoverage.cpp
  ${PAN_SRC}/Private/Map/PanMapGeometry.cpp)
target_include_directories(pan_coop_map PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/GroundPatch)
target_compile_options(pan_coop_map PRIVATE ${PAN_FP_FLAGS})
target_link_libraries(pan_coop_map PUBLIC pan_coop_deps)

add_executable(sim_carte_coop sim_carte_coop.cpp)
target_link_libraries(sim_carte_coop PRIVATE pan_coop pan_coop_scenario pan_coop_map)
target_compile_options(sim_carte_coop PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(sim_carte_coop PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # g++ ignore les pragmas de mode flottant : l'empreinte peut changer, ce n'est
  # pas une configuration d'Unreal (MSVC sous Windows, clang sous Linux).
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(sim_coop PRIVATE PAN_SKIP_REFERENCE_HASH)
  target_compile_definitions(sim_carte_coop PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

# Noms CTest préfixés par le lot ; l'empreinte s'écrit « EMPREINTE <nom>=<hex> ».
add_test(NAME coop_protocole COMMAND test_coop)
add_test(NAME coop_scenarios COMMAND sim_coop)
add_test(NAME coop_carte COMMAND sim_carte_coop)
