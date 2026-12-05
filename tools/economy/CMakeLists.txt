# Pansélinos - tests du lot E0-4 (économie et Matrice)
#   cmake -S tools/economy -B build/economy -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/economy
#   ctest --test-dir build/economy --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_economy CXX)

# Le cœur est en C++17 ; Unreal 5 compile en C++20 : -DPAN_CXX_STANDARD=20 le vérifie.
set(PAN_CXX_STANDARD 17 CACHE STRING "Norme C++ (17, ou 20 comme Unreal 5)")
set(CMAKE_CXX_STANDARD ${PAN_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PAN_SRC ${PAN_ROOT}/PanselinosPOC/Source/PanselinosPOC)

# Mêmes exigences que les contrats, plus celles d'Unreal : ni exceptions ni RTTI
# (Unreal compile ses modules sans), avertissements en erreur.
if(MSVC)
  set(PAN_ECO_FLAGS /W4 /WX /utf-8 /permissive- /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
  set(PAN_ECO_FLAGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror
    -fno-exceptions -fno-rtti)
endif()

add_library(pan_economy STATIC
  ${PAN_SRC}/Private/Economy/PanJsonLite.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyCatalog.cpp
  ${PAN_SRC}/Private/Economy/PanEconomyAuthority.cpp
  ${PAN_SRC}/Private/Economy/PanEconomySave.cpp)
target_include_directories(pan_economy PUBLIC ${PAN_SRC}/Public PRIVATE ${PAN_SRC}/Private/Economy)
target_compile_options(pan_economy PRIVATE ${PAN_ECO_FLAGS})

add_executable(test_economy test_economy.cpp)
target_link_libraries(test_economy PRIVATE pan_economy)
target_include_directories(test_economy PRIVATE ${PAN_SRC}/Private/Economy)
target_compile_options(test_economy PRIVATE ${PAN_ECO_FLAGS})
target_compile_definitions(test_economy PRIVATE
  PAN_EXEMPLE_EQUILIBRAGE="${PAN_ROOT}/docs/contrats/exemples/balance_ere0.exemple.json")

# Outil en ligne de commande : lit un fichier d'équilibrage comme le jeu le lira.
add_executable(economie_catalogue economie_catalogue.cpp)
target_link_libraries(economie_catalogue PRIVATE pan_economy)
target_compile_options(economie_catalogue PRIVATE ${PAN_ECO_FLAGS})

add_test(NAME economie COMMAND test_economy)
add_test(NAME catalogue_exemple COMMAND economie_catalogue
  ${PAN_ROOT}/docs/contrats/exemples/balance_ere0.exemple.json)
# Le vrai fichier d'équilibrage (écrit par E0-5) est vérifié dès qu'il existe.
if(EXISTS ${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
  add_test(NAME catalogue_ere0 COMMAND economie_catalogue
    ${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
endif()
