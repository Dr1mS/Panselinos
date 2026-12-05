# Pansélinos - tests du lot E0-7 (visière)
#   cmake -S tools/ui -B build/ui -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/ui
#   ctest --test-dir build/ui --output-on-failure
#
# Le cœur de la visière (Public/UI/PanVisor*.h, Private/UI/PanVisor*.cpp) est
# du C++17 pur ; la colle Unreal (APanVisorHUD, SPanVisor) n'est compilée
# qu'à l'intégration, par le fil POC. Les tests branchent le cœur sur les
# vrais cœurs des autres lots : économie (E0-4) avec Data/Balance/ere0.json
# (E0-5), patrimoine (E0-8), contrats et cube-sphère (E0-0, lot B).
cmake_minimum_required(VERSION 3.16)
project(pan_visor CXX)

# Le cœur est en C++17 ; Unreal 5 compile en C++20 : -DPAN_CXX_STANDARD=20 le vérifie.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ (17, ou 20 comme Unreal 5)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(VISOR_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(VISOR_SRC ${VISOR_ROOT}/PanselinosPOC/Source/PanselinosPOC)

# Exigences d'Unreal : ni exceptions ni RTTI, avertissements (dont l'ombrage) en erreur.
if(MSVC)
  set(VISOR_FLAGS /W4 /WX /utf-8 /permissive- /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
  set(VISOR_DEP_FLAGS /utf-8)
else()
  set(VISOR_FLAGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror
    -fno-exceptions -fno-rtti)
  set(VISOR_DEP_FLAGS -ffp-contract=off)
endif()

# Cœurs des autres lots, compilés ici sous des noms de cibles propres à ce lot
# (toutes les cibles du CMake racine partagent un même espace de noms).
add_library(visor_deps STATIC
  ${VISOR_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${VISOR_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${VISOR_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${VISOR_SRC}/Private/Economy/PanJsonLite.cpp
  ${VISOR_SRC}/Private/Economy/PanEconomyCatalog.cpp
  ${VISOR_SRC}/Private/Economy/PanEconomyAuthority.cpp
  ${VISOR_SRC}/Private/Economy/PanEconomySave.cpp
  ${VISOR_SRC}/Private/Heritage/PanHeritageCatalog.cpp
  ${VISOR_SRC}/Private/Narrative/PanNarrativeJson.cpp
  ${VISOR_SRC}/Private/Narrative/PanNarrativeData.cpp
  ${VISOR_SRC}/Private/Narrative/PanNarrativeDirector.cpp)
target_include_directories(visor_deps PUBLIC ${VISOR_SRC}/Public PRIVATE ${VISOR_SRC}/Private/Economy ${VISOR_SRC}/Private/GroundPatch
  ${VISOR_SRC}/Private/Narrative)
target_compile_options(visor_deps PRIVATE ${VISOR_DEP_FLAGS})

# Cœur de la visière.
add_library(visor_core STATIC
  ${VISOR_SRC}/Private/UI/PanVisorText.cpp
  ${VISOR_SRC}/Private/UI/PanVisorModel.cpp)
target_include_directories(visor_core PUBLIC ${VISOR_SRC}/Public)
target_link_libraries(visor_core PUBLIC visor_deps)
target_compile_options(visor_core PRIVATE ${VISOR_FLAGS})

# Chaque en-tête du cœur compile seul.
set(VISOR_SEUL ${CMAKE_CURRENT_BINARY_DIR}/visor_entetes_seuls.cpp)
file(WRITE ${VISOR_SEUL}.in
  "#include \"UI/PanVisorText.h\"\n#include \"UI/PanVisorText.h\"\n"
  "#include \"UI/PanVisorModel.h\"\n#include \"UI/PanVisorModel.h\"\n"
  "#include \"UI/PanVisorNarrative.h\"\n#include \"UI/PanVisorNarrative.h\"\n"
  "int VisorEntetesSeuls() { return 0; }\n")
configure_file(${VISOR_SEUL}.in ${VISOR_SEUL} COPYONLY)

add_executable(test_visor test_visor.cpp ${VISOR_SEUL})
target_link_libraries(test_visor PRIVATE visor_core)
target_include_directories(test_visor PRIVATE ${VISOR_SRC}/Private/Economy)
target_compile_options(test_visor PRIVATE ${VISOR_FLAGS})
target_compile_definitions(test_visor PRIVATE
  VISOR_BALANCE="${VISOR_ROOT}/PanselinosPOC/Data/Balance/ere0.json"
  VISOR_HERITAGE_TEXTS="${VISOR_ROOT}/PanselinosPOC/Data/Heritage/textes_fr.json"
  VISOR_NARRATIVE_TEXTS="${VISOR_ROOT}/PanselinosPOC/Data/Narrative/textes_fr.csv")

# Scénario de 2 h rejoué sur le cœur : trame écrite en JSON pour la maquette.
add_executable(visiere_scenario visiere_scenario.cpp)
target_link_libraries(visiere_scenario PRIVATE visor_core)
target_include_directories(visiere_scenario PRIVATE ${VISOR_SRC}/Private/Economy)
target_compile_options(visiere_scenario PRIVATE ${VISOR_FLAGS})

add_test(NAME visiere COMMAND test_visor)
add_test(NAME visiere_scenario COMMAND visiere_scenario
  ${VISOR_ROOT}/PanselinosPOC/Data/Balance/ere0.json
  ${VISOR_ROOT}/PanselinosPOC/Data/Narrative/textes_fr.csv
  ${VISOR_ROOT}/PanselinosPOC/Data/Heritage/textes_fr.json)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME visiere_textes_a_jour COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/make_ui_texts.py --check)
endif()
