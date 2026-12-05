# Pansélinos - CMake racine des tests hors moteur (lot E0-11).
#
# Ajoute tout seul chaque tools/<lot>/ qui contient un CMakeLists.txt : aucun
# lot n'a besoin d'éditer ce fichier. tools/ci/ passe en dernier (il teste les
# lots déjà livrés qui n'ont pas de CMakeLists.txt, ou pas de add_test).
#
#   cmake -S tools -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ctest --test-dir build --output-on-failure
#
# Options :
#   -DPAN_FAST_FP=ON             compile les cœurs comme Unreal sous MSVC (/fp:fast) :
#                                les empreintes doivent rester les mêmes (clang seulement)
#   -DPAN_CXX20=ON               compile toutes les cibles en C++20, comme Unreal 5 :
#                                un cœur C++17 doit aussi compiler et donner les mêmes empreintes
#   -DPAN_LOTS="contracts;playtest"   ne prend que ces dossiers (débogage)
#   -DPAN_LOTS_EXCLUS="progsim"       saute ces dossiers
#
# Règles pour les lots (voir tools/ci/README.md) :
#   - noms de cibles préfixés par le lot (cleanliness_core, test_cleanliness...),
#     car toutes les cibles partagent un même espace de noms ;
#   - chaque test passe par add_test, sans dépendre du dossier courant ;
#   - une empreinte de déterminisme s'écrit « EMPREINTE <nom>=<hex> » sur la
#     sortie du test : la CI la compare entre g++, clang et clang en fast-math.
cmake_minimum_required(VERSION 3.16)
project(panselinos_tools CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

option(PAN_FAST_FP "Compiler les cœurs en fast-math comme Unreal sous MSVC" OFF)
option(PAN_CXX20 "Compiler toutes les cibles en C++20, comme Unreal 5" OFF)
set(PAN_LOTS "" CACHE STRING "Dossiers de tools/ à prendre (vide : tous)")
set(PAN_LOTS_EXCLUS "" CACHE STRING "Dossiers de tools/ à sauter")

# Le banc du lot B a sa propre option.
if(PAN_FAST_FP)
  set(GP_FAST_FP ON CACHE BOOL "" FORCE)
else()
  set(GP_FAST_FP OFF CACHE BOOL "" FORCE)
endif()

# clang 18 avec -march=native (options fast-math des lots B et E0-0) sur un processeur
# AVX10 : « invalid feature combination », que -Werror rend bloquant. Sans effet
# sur le code produit.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wno-invalid-feature-combination)
endif()

find_package(Python3 COMPONENTS Interpreter)

file(GLOB PAN_TOOL_DIRS LIST_DIRECTORIES true RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/*)
list(SORT PAN_TOOL_DIRS)
set(PAN_ADDED_LOTS)
foreach(D ${PAN_TOOL_DIRS})
  if(D STREQUAL "ci" OR NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${D}/CMakeLists.txt)
    continue()
  endif()
  if(PAN_LOTS AND NOT D IN_LIST PAN_LOTS)
    continue()
  endif()
  if(D IN_LIST PAN_LOTS_EXCLUS)
    continue()
  endif()
  message(STATUS "Pansélinos : tools/${D}/")
  add_subdirectory(${D})
  list(APPEND PAN_ADDED_LOTS ${D})
endforeach()

# En dernier : tests transverses et lots livrés sans add_test.
add_subdirectory(ci)

# C++20 : les lots fixent CMAKE_CXX_STANDARD à 17 dans leur CMakeLists.txt ; on
# relève la propriété de chaque cible après coup, sans toucher à leurs fichiers.
if(PAN_CXX20)
  set(PAN_TARGET_DIRS ci)
  foreach(D ${PAN_ADDED_LOTS})
    list(APPEND PAN_TARGET_DIRS ${D})
  endforeach()
  foreach(D ${PAN_TARGET_DIRS})
    get_property(PAN_TARGETS DIRECTORY ${D} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(T ${PAN_TARGETS})
      get_target_property(PAN_TYPE ${T} TYPE)
      if(PAN_TYPE MATCHES "EXECUTABLE|LIBRARY")
        set_target_properties(${T} PROPERTIES CXX_STANDARD 20)
      endif()
    endforeach()
  endforeach()
  message(STATUS "Pansélinos : toutes les cibles en C++20")
endif()

list(LENGTH PAN_ADDED_LOTS PAN_N)
message(STATUS "Pansélinos : ${PAN_N} dossiers de lots ajoutés (${PAN_ADDED_LOTS}) + tools/ci/")
