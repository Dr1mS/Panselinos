# Pansélinos - coop à 8 joueurs sur 2 hôtes (Proposition) : Vérité séparée,
# hôtes de zone, bascule, passages compacts.
#   cmake -S tools/zones -B build/zones -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/zones
#   ctest --test-dir build/zones --output-on-failure
#   build/zones/sim_zones --traversees 1000     (essai long : 1 000 passages de frontière)
# Aussi pris par le CMake racine (tools/CMakeLists.txt, lot E0-11).
cmake_minimum_required(VERSION 3.16)
project(pan_zones CXX)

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
  set(PAN_UNREAL_FLAGS -fno-exceptions -fno-rtti)
  set(PAN_STRICT_FP -ffp-contract=off -fno-fast-math)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Lecture seule : lot B, contrats (E0-0) et cœurs transportés (E0-1, E0-3, E0-4).
add_library(zones_deps STATIC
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
  ${PAN_SRC}/Private/Economy/PanEconomySave.cpp)
target_include_directories(zones_deps PUBLIC ${PAN_SRC}/Public
  PRIVATE ${PAN_SRC}/Private/Cleanliness ${PAN_SRC}/Private/Economy)
target_compile_options(zones_deps PRIVATE ${PAN_FP_FLAGS})

# Coop E0-10 (crochets multi-hôte) et le lot : avertissements stricts, sans
# exceptions ni RTTI, mode flottant du module.
add_library(zones_core STATIC
  ${PAN_SRC}/Private/Coop/PanCoopProtocol.cpp
  ${PAN_SRC}/Private/Coop/PanCoopHost.cpp
  ${PAN_SRC}/Private/Coop/PanCoopClient.cpp
  ${PAN_SRC}/Private/Coop/PanCoopGeometry.cpp
  ${PAN_SRC}/Private/Zones/PanZoneMap.cpp
  ${PAN_SRC}/Private/Zones/PanZoneProtocol.cpp
  ${PAN_SRC}/Private/Zones/PanZoneGeometry.cpp
  ${PAN_SRC}/Private/Zones/PanTruth.cpp
  ${PAN_SRC}/Private/Zones/PanZoneHost.cpp
  ${PAN_SRC}/Private/Zones/PanZoneClient.cpp)
target_include_directories(zones_core PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Coop ${PAN_SRC}/Private/Zones)
target_compile_options(zones_core PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_UNREAL_FLAGS} ${PAN_FP_FLAGS})
target_link_libraries(zones_core PUBLIC zones_deps)

# Chaque en-tête public du lot compile seul.
set(PAN_ZONES_HEADERS Zones/PanZoneMap.h Zones/PanZoneProtocol.h Zones/PanTruth.h Zones/PanZoneHost.h Zones/PanZoneClient.h)
set(PAN_ZONES_SEUL)
foreach(H ${PAN_ZONES_HEADERS})
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_ZONES_SEUL ${TU})
endforeach()

# Positions et passages des scénarios, toujours en flottant strict.
add_library(zones_scenario STATIC zones_scenario.cpp)
target_include_directories(zones_scenario PUBLIC ${PAN_SRC}/Public ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(zones_scenario PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_STRICT_FP})
target_link_libraries(zones_scenario PUBLIC zones_deps)

add_executable(test_zones test_zones.cpp ${PAN_ZONES_SEUL})
target_link_libraries(test_zones PRIVATE zones_core zones_scenario)
target_compile_options(test_zones PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_zones PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

add_executable(sim_zones sim_zones.cpp)
target_link_libraries(sim_zones PRIVATE zones_core zones_scenario)
target_compile_options(sim_zones PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(sim_zones PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(sim_zones PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

add_test(NAME zones_protocole COMMAND test_zones)
add_test(NAME zones_scenarios COMMAND sim_zones)
