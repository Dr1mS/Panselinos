# Pansélinos - test autonome des contrats de l'ère 0 (lot E0-0)
#   cmake -S tools/contracts -B build/contracts -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/contracts
#   ctest --test-dir build/contracts --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_contracts CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

# Avertissements stricts sur le code des contrats (Unreal compile ses modules
# avec les avertissements d'ombrage en erreur). Les sources du lot B sont
# compilées sans -Werror : elles ne sont pas à nous.
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast, pour vérifier la protection des pragmas" OFF)
if(MSVC)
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

# Lot B (cube-sphère, maths déterministes) + géométrie des contrats.
add_library(pan_contracts_core STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_contracts_core PUBLIC ${PAN_SRC}/Public)
target_compile_options(pan_contracts_core PRIVATE ${PAN_FP_FLAGS})
set_source_files_properties(${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp
  PROPERTIES COMPILE_OPTIONS "${PAN_STRICT_WARNINGS}")

# Chaque en-tête doit compiler seul : une unité de compilation par en-tête.
file(GLOB PAN_CONTRACT_HEADERS CONFIGURE_DEPENDS ${PAN_SRC}/Public/Contracts/*.h)
set(PAN_SELF_CONTAINED_SOURCES)
foreach(H ${PAN_CONTRACT_HEADERS})
  get_filename_component(N ${H} NAME_WE)
  set(TU ${CMAKE_CURRENT_BINARY_DIR}/seul/${N}_seul.cpp)
  file(WRITE ${TU}.in "#include \"Contracts/${N}.h\"\n#include \"Contracts/${N}.h\" // deux fois : #pragma once\nint ${N}_seul() { return int(Pan::Contracts::kVersion); }\n")
  configure_file(${TU}.in ${TU} COPYONLY)
  list(APPEND PAN_SELF_CONTAINED_SOURCES ${TU})
endforeach()

add_executable(test_contracts test_contracts.cpp ${PAN_SELF_CONTAINED_SOURCES})
target_link_libraries(test_contracts PRIVATE pan_contracts_core)
target_compile_options(test_contracts PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})
list(LENGTH PAN_CONTRACT_HEADERS PAN_HEADER_COUNT)
target_compile_definitions(test_contracts PRIVATE PAN_CONTRACT_HEADER_COUNT=${PAN_HEADER_COUNT})

if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # g++ ignore les pragmas de mode flottant : l'empreinte peut changer, ce n'est
  # pas une configuration d'Unreal (MSVC sous Windows, clang sous Linux).
  message(WARNING "PAN_FAST_FP avec g++ : empreinte de référence non vérifiée")
  target_compile_definitions(test_contracts PRIVATE PAN_SKIP_REFERENCE_HASH)
endif()

add_test(NAME contrats COMMAND test_contracts)

# Schéma des données d'équilibrage partagées par E0-3, E0-4 et E0-5.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME schema_equilibrage
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/check_balance.py
      ${CMAKE_CURRENT_SOURCE_DIR}/../../docs/contrats/exemples/balance_ere0.exemple.json)
endif()
