#!/usr/bin/env bash
# Pansélinos - GroundPatch : vérifie que le hash ne dépend ni du compilateur,
# ni du niveau d'optimisation, ni des instructions FMA/AVX.
# Usage : tools/groundpatch/check_determinism.sh   (depuis la racine du dépôt ou d'ailleurs)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../../PanselinosPOC/Source/PanselinosPOC"
OUT="${TMPDIR:-/tmp}/gp_det"
mkdir -p "$OUT"
FILES="$HERE/bench_main.cpp $SRC/Private/GroundPatch/PanDetMath.cpp $SRC/Private/GroundPatch/PanCubeSphere.cpp $SRC/Private/GroundPatch/PanGroundPatch.cpp"
INC="-I$SRC/Public -I$SRC/Private/GroundPatch -I$HERE"

# nom | compilateur | options | attendu (same = doit donner le hash de référence)
# Les variantes _TEMOIN montrent ce qui casse le déterminisme : contraction FMA
# imposée par la ligne de commande (-ffp-contract=fast, que clang applique même
# contre les pragmas). gcc -O0 échoue au test de temps, c'est normal.
VARIANTS=(
  "gcc_O2|g++|-O2 -ffp-contract=off|same"
  "gcc_O0|g++|-O0 -ffp-contract=off|same"
  "gcc_O3_native|g++|-O3 -march=native -ffp-contract=off|same"
  "clang_O3_native|clang++|-O3 -march=native|same"
  "clang_O3_native_fastmath_contractoff|clang++|-O3 -march=native -ffast-math -ffp-contract=off|same"
  "clang_O3_native_fastmath_TEMOIN|clang++|-O3 -march=native -ffast-math|diff"
  "gcc_O3_native_fpcontract_fast_TEMOIN|g++|-O3 -march=native -ffp-contract=fast|diff"
)

REF=""
STATUS=0
for V in "${VARIANTS[@]}"; do
  IFS='|' read -r NAME CXX FLAGS EXPECT <<< "$V"
  if ! command -v "$CXX" > /dev/null; then echo "SAUTE  $NAME ($CXX absent)"; continue; fi
  if ! $CXX -std=c++17 $FLAGS $INC $FILES -o "$OUT/$NAME" -pthread 2> "$OUT/$NAME.log"; then
    echo "ECHEC  $NAME : compilation (voir $OUT/$NAME.log)"; STATUS=1; continue
  fi
  "$OUT/$NAME" --runs 2 > "$OUT/$NAME.txt"
  grep '^HASH' "$OUT/$NAME.txt" > "$OUT/$NAME.hash"
  [ -z "$REF" ] && REF="$OUT/$NAME.hash"
  if cmp -s "$REF" "$OUT/$NAME.hash"; then RES=same; else RES=diff; fi
  if [ "$RES" = "$EXPECT" ]; then MARK="OK    "; else MARK="ECHEC "; STATUS=1; fi
  echo "$MARK $NAME : hash $( [ $RES = same ] && echo identique || echo different ) (attendu : $( [ $EXPECT = same ] && echo identique || echo different )) ; $(grep -c '^TEST.*ECHEC' "$OUT/$NAME.txt") test(s) en echec"
done
echo
echo "Reference : $(grep apollo11 "$REF")"
exit $STATUS
