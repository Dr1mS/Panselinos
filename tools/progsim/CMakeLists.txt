# Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#   cmake -S tools/progsim -B build/progsim -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/progsim
#   ctest --test-dir build/progsim --output-on-failure
# Régénérer le rapport docs/equilibrage/ere0.md : python3 -I tools/progsim/regenerer_rapport.py
cmake_minimum_required(VERSION 3.16)
project(pan_progsim CXX)

set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ (17, ou 20 comme Unreal 5)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

get_filename_component(PAN_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
set(PAN_SRC ${PAN_REPO_ROOT}/PanselinosPOC/Source/PanselinosPOC)

# Mêmes exigences que les contrats (Unreal met l'ombrage de variables en erreur).
# Le simulateur ne calcule qu'en entiers : le mode flottant ne change rien.
if(MSVC)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
endif()

# Hub de l'ère 0 (lot E0-17) : le simulateur joue le vrai pas de tir du lot
# E0-16 et le vrai dépôt du lot E0-3 en mode silo. Compilés sans -Werror :
# ils ne sont pas à nous (mêmes réglages que tools/launch).
add_library(pan_progsim_hub STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${PAN_SRC}/Private/Depot/PanDepot.cpp
  ${PAN_SRC}/Private/Economy/PanJsonLite.cpp
  ${PAN_SRC}/Private/Launch/PanLaunchBalance.cpp
  ${PAN_SRC}/Private/Launch/PanLaunchPad.cpp)
target_include_directories(pan_progsim_hub PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Economy)
if(MSVC)
  target_compile_options(pan_progsim_hub PRIVATE /utf-8 /fp:precise)
else()
  target_compile_options(pan_progsim_hub PRIVATE -ffp-contract=off -fno-fast-math)
endif()

add_library(pan_progsim STATIC
  src/PsJson.cpp
  src/PsBalance.cpp
  src/PsEconomyStub.cpp
  src/PsSim.cpp
  src/PsReport.cpp)
target_include_directories(pan_progsim PUBLIC ${PAN_SRC}/Public src)
target_link_libraries(pan_progsim PUBLIC pan_progsim_hub)
target_compile_options(pan_progsim PRIVATE ${PAN_STRICT_WARNINGS})

add_executable(progsim src/main.cpp)
target_link_libraries(progsim PRIVATE pan_progsim)
target_compile_options(progsim PRIVATE ${PAN_STRICT_WARNINGS})
target_compile_definitions(progsim PRIVATE PAN_REPO_ROOT="${PAN_REPO_ROOT}")

add_executable(test_progsim tests/test_progsim.cpp)
target_link_libraries(test_progsim PRIVATE pan_progsim)
target_compile_options(test_progsim PRIVATE ${PAN_STRICT_WARNINGS})
target_compile_definitions(test_progsim PRIVATE PAN_REPO_ROOT="${PAN_REPO_ROOT}")

# Tests unitaires : lecteur JSON, bouchon d'économie, débits du GDD, déterminisme, vitesse.
add_test(NAME progsim_unitaires COMMAND test_progsim)
# Les critères du lot (jalons du GDD à 4 joueurs, 3 profils).
add_test(NAME progsim_criteres COMMAND progsim --verifier)
# Le rapport du dépôt correspond aux données.
add_test(NAME progsim_rapport_a_jour COMMAND progsim --a-jour)

# Cœur de l'économie du lot E0-4 (PR #2) : s'il est dans le dépôt, le
# simulateur le compile aussi (progsim_e04) et vérifie qu'il joue exactement
# comme le bouchon du lot (même empreinte d'étude).
# (PanJsonLite.cpp est déjà dans pan_progsim_hub, que le pas de tir utilise.)
set(PAN_E04_SOURCES
  ${PAN_SRC}/Private/Economy/PanEconomyCatalog.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyAuthority.cpp
  ${PAN_SRC}/Private/Economy/PanEconomySave.cpp)
list(GET PAN_E04_SOURCES 1 PAN_E04_PROBE)
if(EXISTS ${PAN_E04_PROBE})
  add_library(pan_economy_e04 STATIC ${PAN_E04_SOURCES})
  target_include_directories(pan_economy_e04 PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Economy)
  target_link_libraries(pan_economy_e04 PUBLIC pan_progsim_hub)
  target_compile_options(pan_economy_e04 PRIVATE ${PAN_STRICT_WARNINGS})
  add_executable(progsim_e04
    src/main.cpp src/PsJson.cpp src/PsBalance.cpp src/PsEconomyStub.cpp src/PsSim.cpp src/PsReport.cpp)
  target_include_directories(progsim_e04 PRIVATE ${PAN_SRC}/Public src)
  target_link_libraries(progsim_e04 PRIVATE pan_economy_e04 pan_progsim_hub)
  target_compile_options(progsim_e04 PRIVATE ${PAN_STRICT_WARNINGS})
  target_compile_definitions(progsim_e04 PRIVATE PAN_REPO_ROOT="${PAN_REPO_ROOT}" PAN_PROGSIM_WITH_E04=1)
  add_test(NAME progsim_bouchon_egale_e04 COMMAND progsim_e04 --comparer-economies)
  add_test(NAME progsim_criteres_e04 COMMAND progsim_e04 --economie e04 --verifier)
else()
  message(STATUS "progsim : cœur de E0-4 absent (Private/Economy/), seul le bouchon est utilisé")
endif()

# Les données respectent le schéma des contrats E0-0.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME equilibrage_schema
    COMMAND ${Python3_EXECUTABLE} -I ${PAN_REPO_ROOT}/tools/contracts/check_balance.py
      ${PAN_REPO_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
  add_test(NAME equilibrage_regles
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/verifier_regles.py
      ${PAN_REPO_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
  # Hub (lot E0-17) : coûts repris par le QG, nettoyage des emplacements, nœuds des fusées.
  add_test(NAME equilibrage_hub
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/verifier_hub.py --racine ${PAN_REPO_ROOT})
endif()
