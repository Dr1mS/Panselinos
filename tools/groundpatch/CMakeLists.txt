# Pansélinos - banc autonome GroundPatch (lot B)
#   cmake -S tools/groundpatch -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#   build/groundpatch_bench --out .
cmake_minimum_required(VERSION 3.16)
project(groundpatch_bench CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)

add_executable(groundpatch_bench
  bench_main.cpp
  ${GP_SRC}/Private/GroundPatch/PanDetMath.cpp
  ${GP_SRC}/Private/GroundPatch/PanCubeSphere.cpp
  ${GP_SRC}/Private/GroundPatch/PanGroundPatch.cpp)

target_include_directories(groundpatch_bench PRIVATE
  ${GP_SRC}/Public
  ${GP_SRC}/Private/GroundPatch
  ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Threads REQUIRED)
target_link_libraries(groundpatch_bench PRIVATE Threads::Threads)

# Déterminisme : pas de contraction FMA, pas de fast-math.
# GP_FAST_FP=ON compile comme Unreal sous MSVC (/fp:fast, AVX2) pour vérifier
# que les pragmas de PanFloatModel.h protègent le résultat : le hash doit rester
# celui de la référence.
option(GP_FAST_FP "Compiler en /fp:fast (MSVC) pour tester la protection des pragmas" OFF)
if(MSVC)
  if(GP_FAST_FP)
    target_compile_options(groundpatch_bench PRIVATE /fp:fast /arch:AVX2 /W4 /utf-8)
  else()
    target_compile_options(groundpatch_bench PRIVATE /fp:precise /W4 /utf-8)
  endif()
else()
  if(GP_FAST_FP)
    # clang/gcc appliquent -ffp-contract=fast même contre les pragmas : on le coupe.
    target_compile_options(groundpatch_bench PRIVATE -ffast-math -ffp-contract=off -march=native -Wall -Wextra -Wshadow)
  else()
    target_compile_options(groundpatch_bench PRIVATE -ffp-contract=off -fno-fast-math -Wall -Wextra -Wshadow)
  endif()
endif()
