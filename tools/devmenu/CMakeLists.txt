# Pansélinos - tests du lot E0-13 (menu de test, Proposition)
#   cmake -S tools/devmenu -B build/devmenu -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/devmenu
#   ctest --test-dir build/devmenu --output-on-failure
# Aussi pris par le CMake racine (tools/CMakeLists.txt, lot E0-11).
cmake_minimum_required(VERSION 3.16)
project(pan_devmenu CXX)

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
  set(PAN_UNREAL_FLAGS /EHs-c- /D_HAS_EXCEPTIONS=0 /GR- /D_CRT_SECURE_NO_WARNINGS)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(PAN_FP_FLAGS /fp:precise)
  endif()
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  # Comme un module Unreal : ni exceptions ni RTTI.
  set(PAN_UNREAL_FLAGS -fno-exceptions -fno-rtti)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Lecture seule : cœurs des autres lots (contrats E0-0, propreté E0-1, outils et
# dépôt E0-3, économie E0-4, coop E0-10) et le banc de la coop (tools/coop/),
# qui sert de monde de test. Pas de -Werror sur ce qui n'est pas à nous.
add_library(pan_devmenu_deps STATIC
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
  ${PAN_SRC}/Private/Hq/PanHq.cpp
  ${PAN_SRC}/Private/Coop/PanCoopProtocol.cpp
  ${PAN_SRC}/Private/Coop/PanCoopHost.cpp
  ${PAN_SRC}/Private/Coop/PanCoopClient.cpp
  ${PAN_SRC}/Private/Coop/PanCoopGeometry.cpp
  ${PAN_ROOT}/tools/coop/coop_scenario.cpp)
target_include_directories(pan_devmenu_deps PUBLIC ${PAN_SRC}/Public ${PAN_ROOT}/tools/coop
  PRIVATE ${PAN_SRC}/Private/Cleanliness ${PAN_SRC}/Private/Economy ${PAN_SRC}/Private/Coop)
target_compile_options(pan_devmenu_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot : avertissements stricts, sans exceptions ni RTTI.
add_library(pan_devmenu STATIC
  ${PAN_SRC}/Private/DevMenu/PanDevMenuCore.cpp
  ${PAN_SRC}/Private/DevMenu/PanDevMenuModel.cpp
  ${PAN_SRC}/Private/DevMenu/PanDevMenuTuning.cpp)
target_include_directories(pan_devmenu PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_devmenu PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_UNREAL_FLAGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_devmenu PUBLIC pan_devmenu_deps)

# Chaque en-tête public du cœur compile seul.
set(PAN_DEVMENU_SEUL)
foreach(H DevMenu/PanDevMenuCore.h DevMenu/PanDevMenuModel.h DevMenu/PanDevMenuTuning.h)
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_DEVMENU_SEUL ${TU})
endforeach()

add_executable(test_devmenu test_devmenu.cpp ${PAN_DEVMENU_SEUL})
target_link_libraries(test_devmenu PRIVATE pan_devmenu)
target_compile_options(test_devmenu PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_compile_definitions(test_devmenu PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

add_executable(test_devmenu_reglages test_devmenu_reglages.cpp)
target_link_libraries(test_devmenu_reglages PRIVATE pan_devmenu)
target_compile_options(test_devmenu_reglages PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

add_executable(test_devmenu_coop test_devmenu_coop.cpp)
target_link_libraries(test_devmenu_coop PRIVATE pan_devmenu)
# coop_world.h (banc de E0-10) n'est pas écrit pour -Wconversion : avertissements ordinaires.
target_compile_options(test_devmenu_coop PRIVATE ${PAN_FP_FLAGS})
target_compile_definitions(test_devmenu_coop PRIVATE
  PAN_BALANCE_DATA="${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json")

add_test(NAME devmenu_coeur COMMAND test_devmenu)
add_test(NAME devmenu_reglages COMMAND test_devmenu_reglages)
add_test(NAME devmenu_coop COMMAND test_devmenu_coop)
