# Pansélinos - test autonome du lot E0-21 (art et son du hub)
#   cmake -S tools/hubart -B build/hubart -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/hubart
#   ctest --test-dir build/hubart --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_hubart CXX)

# Unreal 5 compile en C++20 : tester aussi avec -DPAN_CXX_STANDARD=20.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ du test (17 ou 20)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)
set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
endif()

# Cœur du lot E0-21 : C++17 pur, sans Unreal. Seuls des en-têtes des contrats
# (E0-0) et du son (E0-9) sont lus, sans leurs sources.
add_library(pan_e021_core STATIC
  ${PAN_SRC}/Private/HubArt/PanHubArtJson.cpp
  ${PAN_SRC}/Private/HubArt/PanHubArtSettings.cpp
  ${PAN_SRC}/Private/HubArt/PanHubArtFx.cpp
  ${PAN_SRC}/Private/HubArt/PanHubArtScene.cpp
  ${PAN_SRC}/Private/HubArt/PanHubAudio.cpp)
target_include_directories(pan_e021_core PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/HubArt)
target_compile_options(pan_e021_core PRIVATE ${PAN_STRICT_WARNINGS})

# Chaque en-tête public du lot doit compiler seul.
set(PAN_E021_HEADERS HubArt/PanHubArtSettings.h HubArt/PanHubArtFx.h HubArt/PanHubArtScene.h HubArt/PanHubAudio.h)
set(PAN_SELF_CONTAINED_SOURCES)
foreach(H ${PAN_E021_HEADERS})
  string(MAKE_C_IDENTIFIER ${H} N)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"${H}\"\n#include \"${H}\" // deux fois : #pragma once\nint ${N}_seul() { return 1; }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_SELF_CONTAINED_SOURCES ${TU})
endforeach()

add_executable(test_hubart test_hubart.cpp ${PAN_SELF_CONTAINED_SOURCES})
target_link_libraries(test_hubart PRIVATE pan_e021_core)
target_compile_options(test_hubart PRIVATE ${PAN_STRICT_WARNINGS})
target_compile_definitions(test_hubart PRIVATE PAN_HUBART_DATA="${PAN_ROOT}/PanselinosPOC/Data/HubArt/hub_art.json")
add_test(NAME hub_art COMMAND test_hubart)

# Outil d'aperçu : déroule une scène type et écrit ses images en JSON (rendu
# three.js et vidéo, voir tools/hubart/apercu/).
add_executable(hubart_dump hubart_dump.cpp)
target_link_libraries(hubart_dump PRIVATE pan_e021_core)
target_compile_options(hubart_dump PRIVATE ${PAN_STRICT_WARNINGS})
