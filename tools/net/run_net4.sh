#!/usr/bin/env bash
# Banc réseau à quatre instances sur ce PC (A = hôte en écoute, B, C, D = clients 127.0.0.1), hors écran.
# Usage : tools/net/run_net4.sh <scénario> <durée_client_s> [options communes...]
#   ex. : tools/net/run_net4.sh Q 120 -PanNetHold=3
# Les clients partent à 20 s d'écart et finissent ensemble ; l'hôte finit 60 s après.
# Sorties : PanselinosPOC/Saved/Measurements/net_<scénario>_{A,B,C,D}.csv (+ _sol.csv), journaux Net_<scénario>_{A..D}.log
export MSYS_NO_PATHCONV=1
SC=$1; DUR=$2; shift 2
UE="C:/Users/adri7/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
PROJ="C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject"
COMMON=(-RenderOffscreen -game -windowed -ResX=640 -ResY=360 -nosplash -PanNet -PanNetScenario=$SC "$@")
"$UE" "$PROJ" "/Game/Maps/Apollo11_Balade?listen" "${COMMON[@]}" -PanNetRole=A -PanNetDuration=$((DUR + 120)) -log=Net_${SC}_A.log >/dev/null 2>&1 &
HOST=$!
PIDS=()
I=0
for R in B C D; do
  sleep 20
  "$UE" "$PROJ" 127.0.0.1 "${COMMON[@]}" -PanNetRole=$R -PanNetDuration=$((DUR + 40 - 20 * I)) -log=Net_${SC}_${R}.log >/dev/null 2>&1 &
  PIDS+=($!)
  I=$((I + 1))
done
wait "${PIDS[@]}"
wait $HOST
echo "fini $SC"
