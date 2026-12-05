# Pansélinos - tests transverses de la CI (lot E0-11).
# Inclus en dernier par tools/CMakeLists.txt. Ne se configure pas seul.
#
# - lots déjà livrés qui n'ont pas de add_test (lot B, ciel, régolithe) ;
# - données d'équilibrage de l'ère 0 (Data/Balance/ere0.json, lot E0-5) ;
# - tests des scripts de la CI eux-mêmes.
# Python est lancé avec -B : pas de __pycache__ dans les dossiers des lots.
set(PAN_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(PAN_SRC ${PAN_ROOT}/PanselinosPOC/Source/PanselinosPOC)

if(MSVC)
  set(PAN_CI_FP /fp:precise /utf-8)
else()
  set(PAN_CI_FP -ffp-contract=off -fno-fast-math)
endif()

# Lot B : banc du patch de sol (cible définie par tools/groundpatch/).
# Le banc mesure aussi des temps : sur une machine partagée de la CI, un temps
# trop long est signalé mais ne fait pas échouer (run_bench.py).
if(TARGET groundpatch_bench AND Python3_FOUND)
  add_test(NAME groundpatch
    COMMAND ${Python3_EXECUTABLE} -I -B ${CMAKE_CURRENT_SOURCE_DIR}/run_bench.py
      $<TARGET_FILE:groundpatch_bench> --quick)
endif()

# Lot C : calculs du ciel (pas de CMakeLists.txt dans tools/sky/).
if(EXISTS ${PAN_ROOT}/tools/sky/test_skymath.cpp)
  add_executable(ci_test_skymath
    ${PAN_ROOT}/tools/sky/test_skymath.cpp
    ${PAN_SRC}/Private/Sky/PanSkyMath.cpp)
  target_include_directories(ci_test_skymath PRIVATE ${PAN_SRC}/Private/Sky)
  target_compile_options(ci_test_skymath PRIVATE ${PAN_CI_FP})
  add_test(NAME ciel COMMAND ci_test_skymath)
endif()

if(Python3_FOUND)
  # Lot A : textures et photométrie du régolithe (Python seul, sans dépendance).
  # Lancé par run_regolithe.py, qui fige la durée écrite dans le manifeste (sinon test instable).
  if(EXISTS ${PAN_ROOT}/tools/regolith/test_regolith.py)
    add_test(NAME regolithe COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/run_regolithe.py)
  endif()

  # E0-5 écrit Data/Balance/ere0.json ; le vérificateur est celui de E0-0.
  set(PAN_BALANCE ${PAN_ROOT}/PanselinosPOC/Data/Balance/ere0.json)
  if(EXISTS ${PAN_BALANCE})
    add_test(NAME equilibrage_ere0
      COMMAND ${Python3_EXECUTABLE} -I -B ${PAN_ROOT}/tools/contracts/check_balance.py ${PAN_BALANCE})
  else()
    message(STATUS "Pansélinos : Data/Balance/ere0.json absent, test equilibrage_ere0 non créé")
  endif()

  # Les scripts de la CI ont leurs propres tests (propriété, secrets, empreintes).
  add_test(NAME ci_scripts
    COMMAND ${Python3_EXECUTABLE} -I -B -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -t ${CMAKE_CURRENT_SOURCE_DIR} -v)
endif()
