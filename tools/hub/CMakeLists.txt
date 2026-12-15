# Pansélinos - tests du lot E0-22 (contrats et trésorerie du hub)
#   cmake -S tools/hub -B build/hub -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/hub
#   ctest --test-dir build/hub --output-on-failure
# Aussi pris par le CMake racine (tools/CMakeLists.txt, lot E0-11).
#
# Ce que le lot vérifie, avec les vrais cœurs et les vraies données :
#   - TxKind::Build et les coûts de Data/Balance/hub_ere0.json dans l'économie (E0-4) ;
#   - la trésorerie du QG (Economy/PanHqTreasury.h) sous le QG évolutif (E0-18) ;
#   - les 11 événements du QG au contrat 6 et leur relais au bus ;
#   - l'achat d'un bâtiment et l'instantané du QG portés par la coop (E0-10).
cmake_minimum_required(VERSION 3.16)
project(pan_hub CXX)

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
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(PAN_FP_FLAGS /fp:precise)
  endif()
  set(PAN_STRICT_FP /fp:precise)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  set(PAN_UNREAL_FLAGS -fno-exceptions -fno-rtti)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
  set(PAN_STRICT_FP -ffp-contract=off -fno-fast-math)
endif()

# Lecture seule : les cœurs des autres lots (pas de -Werror sur ce qui n'est pas à nous).
add_library(pan_hub_deps STATIC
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
  ${PAN_SRC}/Private/Hq/PanHqJson.cpp
  ${PAN_SRC}/Private/Hq/PanHqData.cpp
  ${PAN_SRC}/Private/Hq/PanHqProbe.cpp
  ${PAN_SRC}/Private/Hq/PanHq.cpp
  ${PAN_SRC}/Private/Coop/PanCoopProtocol.cpp
  ${PAN_SRC}/Private/Coop/PanCoopHost.cpp
  ${PAN_SRC}/Private/Coop/PanCoopClient.cpp
  ${PAN_SRC}/Private/Coop/PanCoopGeometry.cpp)
target_include_directories(pan_hub_deps PUBLIC ${PAN_SRC}/Public
  PRIVATE ${PAN_SRC}/Private/Cleanliness ${PAN_SRC}/Private/Economy ${PAN_SRC}/Private/Coop)
target_compile_options(pan_hub_deps PRIVATE ${PAN_FP_FLAGS})

# Positions des scénarios (banc de la coop, lecture seule), en flottant strict.
add_library(pan_hub_scenario STATIC ${PAN_ROOT}/tools/coop/coop_scenario.cpp)
target_include_directories(pan_hub_scenario PUBLIC ${PAN_SRC}/Public ${PAN_ROOT}/tools/coop)
target_compile_options(pan_hub_scenario PRIVATE ${PAN_STRICT_FP})
target_link_libraries(pan_hub_scenario PUBLIC pan_hub_deps)

# Cœur du lot : la trésorerie du QG. Avertissements stricts, sans exceptions ni RTTI.
add_library(pan_hub STATIC ${PAN_SRC}/Private/Economy/PanHqTreasury.cpp)
target_include_directories(pan_hub PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_hub PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_UNREAL_FLAGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_hub PUBLIC pan_hub_deps)

# L'en-tête public du lot compile seul.
set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/PanHqTreasury_seul.cpp)
file(WRITE ${TU}.in "#include \"Economy/PanHqTreasury.h\"\n#include \"Economy/PanHqTreasury.h\" // deux fois : #pragma once\nint PanHqTreasury_seul() { return 1; }\n")
configure_file(${TU}.in ${TU} COPYONLY)

add_executable(test_hub test_hub.cpp ${TU})
target_link_libraries(test_hub PRIVATE pan_hub pan_hub_scenario)
target_compile_options(test_hub PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_UNREAL_FLAGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_hub PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json"
  PAN_HUB_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/hub_ere0.json"
  PAN_HQ_DATA="${PAN_ROOT}/PanselinosPOC/Data/Hq/qg_ere0.json")

add_test(NAME hub_tresorerie COMMAND test_hub)
