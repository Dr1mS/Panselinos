# Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#   cmake -S tools/progsim -B build/progsim -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/progsim
#   ctest --test-dir build/progsim --output-on-failure
# Régénérer le rapport docs/equilibrage/ere0.md : python3 -I tools/progsim/regenerer_rapport.py
cmake_minimum_required(VERSION 3.16)
project(pan_progsim CXX)

set(CMAKE_CXX_STANDARD 17)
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
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
endif()

add_library(pan_progsim STATIC
  src/PsJson.cpp
  src/PsBalance.cpp
  src/PsEconomyStub.cpp
  src/PsSim.cpp
  src/PsReport.cpp)
target_include_directories(pan_progsim PUBLIC ${PAN_SRC}/Public src)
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

# Les données respectent le schéma des contrats E0-0.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME equilibrage_schema
    COMMAND ${Python3_EXECUTABLE} -I ${PAN_REPO_ROOT}/tools/contracts/check_balance.py
      ${PAN_REPO_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
  add_test(NAME equilibrage_regles
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/verifier_regles.py
      ${PAN_REPO_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
endif()
