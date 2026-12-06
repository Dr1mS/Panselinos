# Pansélinos - tests hors moteur du ressenti du nettoyage (fil « Rendre le nettoyage satisfaisant »)
#   cmake -S tools/cleanfeel -B build/cleanfeel -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/cleanfeel
#   ctest --test-dir build/cleanfeel --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_cleanfeel CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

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
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -march=native)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Dépendances en lecture seule : lot B, contrats E0-0.
add_library(pan_cleanfeel_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_cleanfeel_deps PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_cleanfeel_deps PRIVATE ${PAN_FP_FLAGS})

# Masque de propreté (E0-1) et outils (E0-3), avec la couche entamée de ce fil.
add_library(pan_cleanfeel_mask STATIC
  ${PAN_SRC}/Private/Cleanliness/PanCleanliness.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessGeometry.cpp
  ${PAN_SRC}/Private/Cleanliness/PanCleanlinessRaster.cpp)
target_include_directories(pan_cleanfeel_mask PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Cleanliness)
target_compile_options(pan_cleanfeel_mask PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_cleanfeel_mask PUBLIC pan_cleanfeel_deps)

add_library(pan_cleanfeel_tools STATIC
  ${PAN_SRC}/Private/CleaningTools/PanToolJson.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolBalance.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolCatalog.cpp
  ${PAN_SRC}/Private/CleaningTools/PanToolHead.cpp
  ${PAN_SRC}/Private/CleaningTools/PanPlayerTools.cpp
  ${PAN_SRC}/Private/Depot/PanDepot.cpp
  ${PAN_SRC}/Private/Depot/PanPylon.cpp)
target_include_directories(pan_cleanfeel_tools PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_cleanfeel_tools PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_cleanfeel_tools PUBLIC pan_cleanfeel_deps)

# Cœur du ressenti : C++17 pur, avertissements stricts.
add_library(pan_cleanfeel_core STATIC
  ${PAN_SRC}/Private/CleanFeel/PanCleanFeelTrace.cpp
  ${PAN_SRC}/Private/CleanFeel/PanCleanFeelDust.cpp
  ${PAN_SRC}/Private/CleanFeel/PanCleanFeelTool.cpp)
target_include_directories(pan_cleanfeel_core PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_cleanfeel_core PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
target_link_libraries(pan_cleanfeel_core PUBLIC pan_cleanfeel_mask)

# Générateur de passages du lot E0-1 (compilé en flottant strict).
add_library(pan_cleanfeel_scenario STATIC ${CMAKE_CURRENT_SOURCE_DIR}/../cleanliness/scenario.cpp)
target_include_directories(pan_cleanfeel_scenario PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../cleanliness)
target_link_libraries(pan_cleanfeel_scenario PUBLIC pan_cleanfeel_deps)
target_compile_options(pan_cleanfeel_scenario PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

# L'en-tête public compile seul.
set(PAN_SEUL ${CMAKE_CURRENT_BINARY_DIR}/seul/PanCleanFeel_seul.cpp)
file(WRITE ${PAN_SEUL}.in "#include \"CleanFeel/PanCleanFeel.h\"\n#include \"CleanFeel/PanCleanFeel.h\"\nint PanCleanFeel_seul() { return int(Pan::CleanFeel::kCleanFeelVersion); }\n")
configure_file(${PAN_SEUL}.in ${PAN_SEUL} COPYONLY)

add_executable(test_cleanfeel test_cleanfeel.cpp ${PAN_SEUL})
target_link_libraries(test_cleanfeel PRIVATE pan_cleanfeel_core pan_cleanfeel_tools pan_cleanfeel_scenario)
target_compile_options(test_cleanfeel PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
add_test(NAME cleanfeel_ressenti COMMAND test_cleanfeel)

# Aperçu : fenêtre du creusé après une séance de brosse (PGM), lu par apercu_creuse.py.
# Le shader Shaders/CleanFeel/CleanFeel.ush y est compilé en C++ (cale hlsl_cale.h) :
# style HLSL, donc sans les avertissements de conversion du C++ strict.
add_executable(apercu_cleanfeel apercu_cleanfeel.cpp)
target_link_libraries(apercu_cleanfeel PRIVATE pan_cleanfeel_core pan_cleanfeel_tools pan_cleanfeel_scenario)
if(MSVC)
  target_compile_options(apercu_cleanfeel PRIVATE /W3 /utf-8 ${PAN_FP_FLAGS})
else()
  target_compile_options(apercu_cleanfeel PRIVATE -Wall -Werror -Wno-unused-function ${PAN_FP_FLAGS})
endif()
# Le shader doit au moins compiler et tourner : l'aperçu est un test (images dans le dossier de build).
add_test(NAME cleanfeel_shader_cpp COMMAND apercu_cleanfeel ${CMAKE_CURRENT_BINARY_DIR} --petit)
