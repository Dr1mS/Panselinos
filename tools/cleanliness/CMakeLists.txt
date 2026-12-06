# Pansélinos - test autonome du lot E0-1 (propreté)
#   cmake -S tools/cleanliness -B build/cleanliness -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/cleanliness
#   ctest --test-dir build/cleanliness --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_cleanliness CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

# Mêmes options que tools/contracts : avertissements stricts (Unreal met
# l'ombrage en erreur), et un mode fast-math qui imite /fp:fast d'Unreal pour
# vérifier que les pragmas de flottant strict protègent bien le lot.
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast" OFF)
if(MSVC)
  # fopen (aperçu) et getenv (banc) déclenchent C4996, que /WX passe en erreur ;
  # ces outils de test ne sont pas compilés dans Unreal.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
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

# Lot B (cube-sphère, maths déterministes) et géométrie des contrats (E0-0), en lecture seule.
add_library(pan_cleanliness_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_cleanliness_deps PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_cleanliness_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot E0-1, avertissements stricts.
add_library(pan_cleanliness STATIC
  ${PAN_SRC}/Private/Cleanliness/PanCleanliness.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessRaster.cpp)
target_include_directories(pan_cleanliness PUBLIC ${PAN_SRC}/Public ${PAN_SRC}/Private/Cleanliness)
target_compile_options(pan_cleanliness PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_cleanliness PUBLIC pan_cleanliness_deps)

# L'en-tête public compile seul.
set(PAN_SEUL ${CMAKE_CURRENT_BINARY_DIR}/seul/PanCleanliness_seul.cpp)
file(WRITE ${PAN_SEUL}.in "#include \"Cleanliness/PanCleanliness.h\"\n#include \"Cleanliness/PanCleanliness.h\"\nint PanCleanliness_seul() { return int(Pan::Cleanliness::kCleanlinessVersion); }\n")
configure_file(${PAN_SEUL}.in ${PAN_SEUL} COPYONLY)

# Générateur de scénarios en flottant strict (entrées identiques partout).
add_library(pan_cleanliness_scenario STATIC scenario.cpp)
target_link_libraries(pan_cleanliness_scenario PUBLIC pan_cleanliness_deps)
target_include_directories(pan_cleanliness_scenario PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pan_cleanliness_scenario PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

add_executable(test_cleanliness test_cleanliness.cpp ${PAN_SEUL})
target_link_libraries(test_cleanliness PRIVATE pan_cleanliness pan_cleanliness_scenario)
target_compile_options(test_cleanliness PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# Passages répétés (couche entamée, décision du 6 décembre 2026).
add_executable(test_cleanliness_passages test_passages.cpp)
target_link_libraries(test_cleanliness_passages PRIVATE pan_cleanliness pan_cleanliness_scenario)
target_compile_options(test_cleanliness_passages PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

add_executable(bench_cleanliness bench_cleanliness.cpp)
target_link_libraries(bench_cleanliness PRIVATE pan_cleanliness pan_cleanliness_scenario)
target_compile_options(bench_cleanliness PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# Aperçu du masque (image PGM, voir README pour la conversion en PNG).
add_executable(apercu_cleanliness apercu_cleanliness.cpp)
target_link_libraries(apercu_cleanliness PRIVATE pan_cleanliness pan_cleanliness_scenario)
target_compile_options(apercu_cleanliness PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # g++ ignore les pragmas de mode flottant : l'empreinte peut changer, ce n'est
  # pas une configuration d'Unreal (MSVC sous Windows, clang sous Linux).
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_cleanliness PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

# Noms CTest préfixés par le lot (CMake racine du lot E0-11) ; l'empreinte s'écrit
# « EMPREINTE masque=<hex> », référence dans empreintes_reference.json.
add_test(NAME cleanliness COMMAND test_cleanliness)
add_test(NAME cleanliness_banc COMMAND bench_cleanliness)
add_test(NAME cleanliness_passages COMMAND test_cleanliness_passages)
