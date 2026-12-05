// Pansélinos - Ciel lunaire (lot C) : code du nœud Custom de M_PanEarth (sortie float3, émissif).
// Entrées : LocalNormal, WorldNormal, CameraVec, SunDir (float3), SunLux, AlbedoScale, LocalYSign,
//           EarthTex (objet texture, Blue Marble équirectangulaire, sRGB).
// Luminance lambertienne réelle dans les unités de lumière du jeu : même exposition que le sol.
float3 PanN = normalize(LocalNormal);
// Repère terrestre : X méridien de Greenwich, Y 90° E, Z pôle nord (Y inversé si le repère
// Unreal est en miroir du repère lunaire : LocalYSign = -1, posé par APanSky).
float3 PanB = float3(PanN.x, LocalYSign * PanN.y, PanN.z);
float PanLon = atan2(PanB.y, PanB.x);
float PanLat = asin(clamp(PanB.z, -1.0, 1.0));
float2 PanUV = float2(0.5 + PanLon / (2.0 * PI), 0.5 - PanLat / PI);
// Dérivées sans saut à la ligne de changement de date (sinon trait visible avec les mips).
float2 PanUV2 = float2(frac(PanUV.x + 0.5), PanUV.y);
float2 PanDx = ddx(PanUV), PanDy = ddy(PanUV);
float2 PanDx2 = ddx(PanUV2), PanDy2 = ddy(PanUV2);
if (dot(PanDx2, PanDx2) + dot(PanDy2, PanDy2) < dot(PanDx, PanDx) + dot(PanDy, PanDy))
{
	PanDx = PanDx2;
	PanDy = PanDy2;
}
float3 PanAlbedo = Texture2DSampleGrad(EarthTex, EarthTexSampler, PanUV, PanDx, PanDy).rgb * AlbedoScale;
float3 PanW = normalize(WorldNormal);
float PanNdL = dot(PanW, normalize(SunDir));
// Liseré d'atmosphère côté jour (proposition, discret).
float PanNdV = saturate(dot(PanW, normalize(CameraVec)));
float PanRim = pow(1.0 - PanNdV, 4.0) * saturate(PanNdL * 2.0 + 0.3);
float3 PanRadiance = PanAlbedo * saturate(PanNdL) / PI + float3(0.25, 0.45, 1.0) * 0.08 * PanRim;
return PanRadiance * SunLux;
