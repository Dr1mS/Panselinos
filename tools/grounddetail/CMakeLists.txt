# Pansélinos - test autonome du lot « sol proche » (cailloux, blocs, empreintes, ombre du micro-relief)
#   cmake -S tools/grounddetail -B build/grounddetail -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/grounddetail
#   ctest --test-dir build/grounddetail --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_grounddetail CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

# Mêmes options que tools/cleanliness : avertissements stricts, et un mode
# fast-math qui imite /fp:fast d'Unreal.
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast" OFF)
if(MSVC)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2)
  else()
    set(PAN_FP_FLAGS /fp:precise)
  endif()
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Comme MSVC en /fp:fast : contraction FMA permise partout où un pragma ne l'interdit
    # pas (-ffp-contract=on respecte les pragmas, « fast » les ignorerait). C'est ce qui a
    # attrapé les fonctions inline de PanGroundDetailCommon.h hors du flottant strict.
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=on -march=native)
  elseif(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Lot B (patch de sol, maths déterministes), contrats (E0-0) et propreté (E0-1), en lecture seule.
add_library(pan_grounddetail_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/GroundPatch/PanGroundPatch.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanliness.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessRaster.cpp)
target_include_directories(pan_grounddetail_deps PUBLIC ${PAN_SRC}/Public ${PAN_SRC}/Private/Cleanliness)
target_compile_options(pan_grounddetail_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot, avertissements stricts.
add_library(pan_grounddetail STATIC
  ${PAN_SRC}/Private/GroundDetail/PanPebbles.cpp
  ${PAN_SRC}/Private/GroundDetail/PanRockMesh.cpp
  ${PAN_SRC}/Private/GroundDetail/PanFootprints.cpp
  ${PAN_SRC}/Private/GroundDetail/PanMicroShadow.cpp)
target_include_directories(pan_grounddetail PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/GroundDetail)
target_compile_options(pan_grounddetail PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_grounddetail PUBLIC pan_grounddetail_deps)

# Les en-têtes publics compilent seuls.
set(PAN_SEUL ${CMAKE_CURRENT_BINARY_DIR}/seul/PanGroundDetail_seul.cpp)
file(WRITE ${PAN_SEUL}.in
  "#include \"GroundDetail/PanPebbles.h\"\n#include \"GroundDetail/PanPebbles.h\"\n"
  "#include \"GroundDetail/PanRockMesh.h\"\n#include \"GroundDetail/PanRockMesh.h\"\n"
  "#include \"GroundDetail/PanFootprints.h\"\n#include \"GroundDetail/PanFootprints.h\"\n"
  "#include \"GroundDetail/PanMicroShadow.h\"\n#include \"GroundDetail/PanMicroShadow.h\"\n"
  "int PanGroundDetail_seul() { return int(Pan::GroundDetail::kGroundDetailVersion); }\n")
configure_file(${PAN_SEUL}.in ${PAN_SEUL} COPYONLY)

# Entrées des tests calculées en flottant strict (comme tools/cleanliness).
add_library(pan_grounddetail_scenario STATIC scenario.cpp)
target_link_libraries(pan_grounddetail_scenario PUBLIC pan_grounddetail_deps)
target_include_directories(pan_grounddetail_scenario PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(pan_grounddetail_scenario PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

add_executable(test_grounddetail test_grounddetail.cpp ${PAN_SEUL})
target_link_libraries(test_grounddetail PRIVATE pan_grounddetail pan_grounddetail_scenario)
target_compile_options(test_grounddetail PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# Outils du PC : maillages OBJ des cailloux et blocs, carte d'horizon d'une texture.
add_executable(export_rocks export_rocks.cpp)
target_link_libraries(export_rocks PRIVATE pan_grounddetail)
target_compile_options(export_rocks PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

add_executable(bake_horizon bake_horizon.cpp)
target_link_libraries(bake_horizon PRIVATE pan_grounddetail)
target_compile_options(bake_horizon PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_grounddetail PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

# Noms CTest préfixés par le lot ; empreintes « EMPREINTE <nom>=<hex> »,
# références dans empreintes_reference.json.
add_test(NAME grounddetail COMMAND test_grounddetail)
