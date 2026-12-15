# Pansélinos - tests du lot E0-19 (carte et globe)
#   cmake -S tools/map -B build/map -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/map
#   ctest --test-dir build/map --output-on-failure
#
# Le cœur de la carte (Public/Map/PanMap*.h, Private/Map/PanMap*.cpp) est du
# C++17 pur ; la colle Unreal (APanMapActor, SPanMap) n'est compilée qu'à
# l'intégration, sur le PC. Les tests branchent le cœur sur le vrai masque de
# propreté (E0-1), la géométrie des contrats (E0-0) et la cube-sphère (lot B).
cmake_minimum_required(VERSION 3.16)
project(pan_map CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

set(MAP_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(MAP_SRC ${MAP_ROOT}/PanselinosPOC/Source/PanselinosPOC)

# Comme tools/cleanliness : avertissements d'Unreal en erreur, sans exceptions
# ni RTTI, et un mode fast-math qui imite /fp:fast d'Unreal sous MSVC.
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast" OFF)
if(MSVC)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
  set(MAP_WARNINGS /W4 /WX /utf-8 /permissive- /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
  set(MAP_DEP_WARNINGS /utf-8)
  if(PAN_FAST_FP)
    set(MAP_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(MAP_FP_FLAGS /fp:precise)
  endif()
else()
  set(MAP_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror
    -fno-exceptions -fno-rtti)
  set(MAP_DEP_WARNINGS)
  if(PAN_FAST_FP)
    set(MAP_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(MAP_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Cœurs des autres lots (lecture seule), sous des noms de cibles propres à ce lot.
add_library(map_deps STATIC
  ${MAP_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${MAP_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${MAP_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${MAP_SRC}/Private/Cleanliness/PanCleanliness.cpp
  ${MAP_SRC}/Private/Cleanliness/PanCleanlinessGeometry.cpp
  ${MAP_SRC}/Private/Cleanliness/PanCleanlinessRaster.cpp)
target_include_directories(map_deps PUBLIC ${MAP_SRC}/Public PRIVATE ${MAP_SRC}/Private/Cleanliness ${MAP_SRC}/Private/GroundPatch)
target_compile_options(map_deps PRIVATE ${MAP_DEP_WARNINGS} ${MAP_FP_FLAGS})

# Cœur de la carte.
add_library(map_core STATIC
  ${MAP_SRC}/Private/Map/PanMapCoverage.cpp
  ${MAP_SRC}/Private/Map/PanMapGeometry.cpp
  ${MAP_SRC}/Private/Map/PanMapText.cpp
  ${MAP_SRC}/Private/Map/PanMapView.cpp
  ${MAP_SRC}/Private/Map/PanMapModel.cpp)
target_include_directories(map_core PUBLIC ${MAP_SRC}/Public PRIVATE ${MAP_SRC}/Private/GroundPatch)
target_link_libraries(map_core PUBLIC map_deps)
target_compile_options(map_core PRIVATE ${MAP_WARNINGS} ${MAP_FP_FLAGS})

# Chaque en-tête public compile seul (deux fois : gardes d'inclusion).
set(MAP_SEUL ${CMAKE_CURRENT_BINARY_DIR}/map_entetes_seuls.cpp)
file(WRITE ${MAP_SEUL}.in
  "#include \"Map/PanMapText.h\"\n#include \"Map/PanMapText.h\"\n"
  "#include \"Map/PanMapCoverage.h\"\n#include \"Map/PanMapCoverage.h\"\n"
  "#include \"Map/PanMapView.h\"\n#include \"Map/PanMapView.h\"\n"
  "#include \"Map/PanMapModel.h\"\n#include \"Map/PanMapModel.h\"\n"
  "int MapEntetesSeuls() { return int(Pan::Map::kMapVersion); }\n")
configure_file(${MAP_SEUL}.in ${MAP_SEUL} COPYONLY)

# Scénarios de nettoyage (flottant strict : mêmes passages partout).
add_library(map_test_support STATIC map_scenario_support.cpp)
target_link_libraries(map_test_support PUBLIC map_deps)
target_include_directories(map_test_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${MAP_SRC}/Private/GroundPatch)
target_compile_options(map_test_support PRIVATE ${MAP_WARNINGS} ${MAP_FP_FLAGS})

add_executable(test_map test_map.cpp ${MAP_SEUL})
target_link_libraries(test_map PRIVATE map_core map_test_support)
target_compile_options(test_map PRIVATE ${MAP_WARNINGS} ${MAP_FP_FLAGS})

# Scénario « une heure d'ère 0 autour d'Apollo 11 » : images et trames pour la maquette.
add_executable(carte_scenario carte_scenario.cpp)
target_link_libraries(carte_scenario PRIVATE map_core map_test_support)
target_compile_options(carte_scenario PRIVATE ${MAP_WARNINGS} ${MAP_FP_FLAGS})

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_map PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

# Noms CTest préfixés par le lot ; l'empreinte s'écrit « EMPREINTE carte=<hex> »,
# référence dans empreintes_reference.json.
add_test(NAME carte COMMAND test_map)
add_test(NAME carte_scenario COMMAND carte_scenario --verifier)
