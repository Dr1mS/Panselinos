# Pansélinos - test autonome du lot E0-8 (Base Tranquillité)
#   cmake -S tools/heritage -B build/heritage -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/heritage
#   ctest --test-dir build/heritage --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_heritage CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

# Mêmes réglages que tools/contracts : avertissements stricts sur notre code
# (Unreal met l'ombrage en erreur), sources des lots B et E0-0 sans -Werror.
option(PAN_FAST_FP "Compiler en -ffast-math, comme Unreal sous MSVC en /fp:fast, pour vérifier la protection des pragmas" OFF)
if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS /fp:fast /arch:AVX2 /utf-8)
  else()
    set(PAN_FP_FLAGS /fp:precise /utf-8)
  endif()
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
  if(PAN_FAST_FP)
    set(PAN_FP_FLAGS -ffast-math -ffp-contract=off -mavx2 -mfma)
  else()
    set(PAN_FP_FLAGS -ffp-contract=off -fno-fast-math)
  endif()
endif()

# Lot B (cube-sphère, maths, patch de sol) et géométrie des contrats : lus, jamais modifiés.
add_library(pan_heritage_deps STATIC
  ${PAN_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${PAN_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${PAN_SRC}/Private/GroundPatch/PanGroundPatch.cpp
  ${PAN_SRC}/Private/Contracts/PanContractsGeometry.cpp)
target_include_directories(pan_heritage_deps PUBLIC ${PAN_SRC}/Public ${PAN_SRC}/Private/GroundPatch)
target_compile_options(pan_heritage_deps PRIVATE ${PAN_FP_FLAGS})

# Cœur du lot E0-8 (sans la colle Unreal PanHeritageSiteActor.cpp).
add_library(pan_heritage STATIC
  ${PAN_SRC}/Private/Heritage/PanHeritageCatalog.cpp
  ${PAN_SRC}/Private/Heritage/PanHeritageScan.cpp
  ${PAN_SRC}/Private/Heritage/PanHeritageGround.cpp)
target_link_libraries(pan_heritage PUBLIC pan_heritage_deps)
target_compile_options(pan_heritage PRIVATE ${PAN_STRICT_WARNINGS} ${PAN_FP_FLAGS})

find_package(Threads REQUIRED)
add_executable(test_heritage test_heritage.cpp)
target_include_directories(test_heritage PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../groundpatch)
target_link_libraries(test_heritage PRIVATE pan_heritage Threads::Threads)
# Le banc synthétique du lot B n'est pas écrit pour -Wconversion : avertissements ordinaires.
if(MSVC)
  target_compile_options(test_heritage PRIVATE /W4 ${PAN_FP_FLAGS})
else()
  target_compile_options(test_heritage PRIVATE -Wall -Wextra -Wshadow ${PAN_FP_FLAGS})
endif()
if(PAN_FAST_FP AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(WARNING "PAN_FAST_FP avec g++ : g++ ignore les pragmas de mode flottant, l'empreinte peut changer")
endif()

add_test(NAME patrimoine COMMAND test_heritage)

# Données : le .inl compilé correspond au JSON, et le JSON est valide.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME donnees_patrimoine
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/make_heritage_data.py --check)
  # Sites des rovers lunaires (rovers.json) : validés avec apollo11.json, pas compilés.
  add_test(NAME donnees_rovers
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/make_heritage_data.py --valider-tout)
  add_test(NAME manifeste_modeles
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/check_manifest.py)
endif()
