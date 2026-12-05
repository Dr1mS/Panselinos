// Pansélinos - Ciel lunaire (lot C) : code du nœud Custom de M_PanStars (sortie float3, émissif).
// Entrées : UV0 (float2), Mag (float), VColor (float3), LimitingMagnitude, FadeMagnitudes, Gain,
//           Compression, MaxBrightness, Saturation, Exposure (nœud EyeAdaptation).
// Étoile = tache gaussienne de ~2 px à mi-hauteur, visible si Mag < LimitingMagnitude.
// Valeur d'écran indépendante de l'exposition : on divise par l'exposition courante.
float2 PanD = UV0 * 2.0 - 1.0;
float PanDisc = exp(-4.0 * dot(PanD, PanD));
float PanVis = saturate((LimitingMagnitude - Mag) / max(FadeMagnitudes, 1e-3));
// 1 à une magnitude sous la limite ; écart de flux comprimé (Compression = 1 : rapport réel).
float PanRel = min(pow(10.0, 0.4 * Compression * (LimitingMagnitude - Mag - 1.0)), MaxBrightness);
float PanLum = max(dot(VColor, float3(0.2126, 0.7152, 0.0722)), 1e-3);
float3 PanCol = lerp(float3(1.0, 1.0, 1.0), VColor / PanLum, Saturation);
return PanCol * (Gain * PanVis * PanRel * PanDisc) / max(Exposure, 1e-8);
