# Pansélinos - test autonome de P.É.N.É.L.O.P.E. et des objectifs (lot E0-6)
#   cmake -S tools/narrative -B build/narrative -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/narrative
#   ctest --test-dir build/narrative --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_narrative CXX)

# Unreal 5 compile les modules en C++20 : tester aussi avec -DPAN_CXX_STANDARD=20.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ (17 ou 20)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PAN_SRC ${PAN_ROOT}/PanselinosPOC/Source/PanselinosPOC)
set(PAN_DATA ${PAN_ROOT}/PanselinosPOC/Data/Narrative)

# Avertissements stricts, comme les contrats (E0-0). Sans exceptions ni RTTI,
# comme un module Unreal par défaut.
if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
  set(PAN_NO_EXCEPTIONS /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  set(PAN_NO_EXCEPTIONS -fno-exceptions -fno-rtti)
endif()

# Géométrie partagée des contrats (lot E0-0) et cube-sphère du lot B : pas à nous,
# compilées sans -Werror et en mode flottant strict.
add_library(pan_narrative_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_narrative_deps PUBLIC ${PAN_SRC}/Public)
if(NOT MSVC)
  target_compile_options(pan_narrative_deps PRIVATE -ffp-contract=off -fno-fast-math)
endif()

# Cœur du lot E0-6 : C++17 pur, aucun en-tête Unreal.
add_library(pan_narrative_core STATIC
  ${PAN_SRC}/Private/Narrative/PanNarrativeJson.cpp
  ${PAN_SRC}/Private/Narrative/PanNarrativeData.cpp
  ${PAN_SRC}/Private/Narrative/PanNarrativeDirector.cpp)
target_include_directories(pan_narrative_core PUBLIC ${PAN_SRC}/Public ${PAN_SRC}/Private/Narrative)
target_link_libraries(pan_narrative_core PUBLIC pan_narrative_deps)
target_compile_options(pan_narrative_core PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_NO_EXCEPTIONS})

add_executable(test_narrative test_narrative.cpp)
target_link_libraries(test_narrative PRIVATE pan_narrative_core)
target_compile_options(test_narrative PRIVATE ${PAN_STRICT_WARNINGS})
target_compile_definitions(test_narrative PRIVATE PAN_NARRATIVE_DATA="${PAN_DATA}/ere0.json")

add_executable(rejoue_journal rejoue_journal.cpp)
target_link_libraries(rejoue_journal PRIVATE pan_narrative_core)
target_compile_options(rejoue_journal PRIVATE ${PAN_STRICT_WARNINGS})

add_test(NAME narrative_unitaires COMMAND test_narrative)
add_test(NAME narrative_journal_2h
  COMMAND rejoue_journal ${PAN_DATA}/ere0.json
    ${CMAKE_CURRENT_SOURCE_DIR}/journaux/session_2h_4j.journal
    --attendu ${CMAKE_CURRENT_SOURCE_DIR}/journaux/session_2h_4j.attendu)

# Avec les vraies durées de voix d'E0-9, quand elles sont dans l'arbre (après intégration) :
# mêmes critères, sans suite attendue (elle dépend des durées).
set(PAN_VOICE ${PAN_ROOT}/PanselinosPOC/Data/Audio/voix_penelope.json)
if(EXISTS ${PAN_VOICE})
  add_test(NAME narrative_journal_2h_voix
    COMMAND rejoue_journal ${PAN_DATA}/ere0.json
      ${CMAKE_CURRENT_SOURCE_DIR}/journaux/session_2h_4j.journal --voix ${PAN_VOICE})
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  # Table de chaînes et fiche de relecture à jour avec ere0.json ; journal à jour avec son script.
  add_test(NAME narrative_export_a_jour
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/export.py --verifier)
  add_test(NAME narrative_journal_a_jour
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/make_journal.py --verifier
      ${CMAKE_CURRENT_SOURCE_DIR}/journaux/session_2h_4j.journal)
endif()
