# Relief NASA du site d'Apollo 11 (MNT LROC NAC, 2 m/px)

Le patch de sol (`APanGroundPatchActor`) utilise ce MNT comme relief brut quand il est présent.
Sans lui, il retombe sur les tuiles Cesium (≈ 59 m/px). Les données ne sont pas versionnées
(`data/` est ignoré par git).

1. Télécharger dans `data/dem/apollo11/` (≈ 118 Mo, domaine public NASA/LROC) :
   - https://pds.lroc.im-ldi.com/data/LRO-L-LROC-5-RDR-V1.0/LROLRC_2001/DATA/SDP/NAC_DTM/APOLLO11/NAC_DTM_APOLLO11.TIF
   - https://pds.lroc.im-ldi.com/data/LRO-L-LROC-5-RDR-V1.0/LROLRC_2001/DATA/SDP/NAC_DTM/APOLLO11/NAC_DTM_APOLLO11.LBL
2. Convertir :
   `python tools/dem/nac_to_raw.py data/dem/apollo11/NAC_DTM_APOLLO11.TIF data/dem/apollo11/nac_apollo11`

Le jeu charge `data/dem/apollo11/nac_apollo11.{json,f32}`. Les hauteurs NAC sont rapportées à la sphère
de 1737,4 km ; Cesium Moon est ≈ 2,52 km plus haut au site. Le patch mesure l'écart (médiane sur sa
grille de 640 m, arrondie à 0,5 m) et décale le MNT d'autant pour rester raccordé au terrain Cesium.
