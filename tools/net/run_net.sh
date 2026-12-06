#!/usr/bin/env bash
# Banc réseau phase A : deux instances du jeu sur ce PC (A = hôte en écoute, B = client 127.0.0.1).
# Usage : tools/net/run_net.sh <scénario> <durée_client_s> [options client...] [-- options hôte...]
#   ex. : tools/net/run_net.sh R1 90
#         tools/net/run_net.sh R2 700 -PanNetHold=120 -PanNetWalkKm=10 -PanNetSpeed=20
#         tools/net/run_net.sh R4 700 -PanNetHold=120 "-ExecCmds=NetEmulation.PktLag 150,NetEmulation.PktLoss 1"
# Sorties : PanselinosPOC/Saved/Measurements/net_<scénario>_{A,B}.csv (+ _sol.csv), journaux Net_<scénario>_{A,B}.log
export MSYS_NO_PATHCONV=1
SC=$1; DUR=$2; shift 2
CLIENT_OPTS=(); HOST_OPTS=()
while [ $# -gt 0 ]; do
  if [ "$1" = "--" ]; then shift; HOST_OPTS=("$@"); break; fi
  CLIENT_OPTS+=("$1"); shift
done
UE="C:/Users/adri7/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
PROJ="C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject"
COMMON=(-RenderOffscreen -game -windowed -ResX=960 -ResY=540 -nosplash -PanNet -PanNetScenario=$SC)
HOST_DUR=$((DUR + 60))
"$UE" "$PROJ" "/Game/Maps/Apollo11_Balade?listen" "${COMMON[@]}" -WinX=0 -WinY=40 -PanNetRole=A -PanNetDuration=$HOST_DUR -log=Net_${SC}_A.log "${HOST_OPTS[@]}" >/dev/null 2>&1 &
HOST=$!
sleep 20
"$UE" "$PROJ" 127.0.0.1 "${COMMON[@]}" -WinX=960 -WinY=40 -PanNetRole=B -PanNetDuration=$DUR -log=Net_${SC}_B.log "${CLIENT_OPTS[@]}" >/dev/null 2>&1
wait $HOST
echo "fini $SC"
