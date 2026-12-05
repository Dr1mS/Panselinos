# Pansélinos - lot E0-9 (son de l'ère 0) : tests hors Unreal
#   cmake -S tools/audio -B build/audio -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/audio
#   ctest --test-dir build/audio --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pan_audio CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

set(PAN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../PanselinosPOC/Source/PanselinosPOC)
set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

# Mêmes avertissements que les contrats (Unreal met l'ombrage en erreur).
if(MSVC)
  set(PAN_STRICT_WARNINGS /W4 /WX /utf-8 /permissive-)
else()
  set(PAN_STRICT_WARNINGS -Wall -Wextra -Wshadow -Wpedantic -Wconversion -Wsign-conversion -Wold-style-cast -Werror)
endif()

add_executable(test_audio_core
  test_audio_core.cpp
  ${PAN_SRC}/Private/Audio/PanSoundDirector.cpp
  ${PAN_SRC}/Private/Audio/PanFootsteps.cpp)
target_include_directories(test_audio_core PRIVATE ${PAN_SRC}/Public)
target_compile_options(test_audio_core PRIVATE ${PAN_STRICT_WARNINGS})
add_test(NAME son_coeur COMMAND test_audio_core)

# Chaîne Python : outils (sonie, nombres, filtres), puis vérification des sons
# livrés (manifeste, licences, niveaux, banque C++ = banque Python, voix à jour).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy, scipy"
    RESULT_VARIABLE PAN_PY_DEPS OUTPUT_QUIET ERROR_QUIET)
  if(PAN_PY_DEPS EQUAL 0)
    add_test(NAME son_outils COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_audio.py)
    add_test(NAME son_livraison COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/check_audio.py --racine ${PAN_ROOT})
  else()
    message(WARNING "numpy/scipy absents : tests Python du son ignorés (pip install -r tools/audio/requirements.txt)")
  endif()
endif()
