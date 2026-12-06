// Code du nœud Custom « Regolith » (à coller tel quel dans la propriété Code du nœud).
// Include File Paths : /Project/Regolith/Regolith.ush
// Output Type : CMOT Float 3 (BaseColor)
// Additional Outputs : RegNormal (Float3), RegRoughness (Float1), RegSpecular (Float1), RegEmissive (Float3)
// Entrées : voir tools/regolith/README.md (les noms comptent, pas l'ordre).
// Ce fichier est aussi compilé par tools/regolith/check_shader.py : garder les deux en accord.
FRegolithParams P = RegolithDefaultParams();
P.MareFactor = MareFactor;
P.ColorAccent = ColorAccent;
P.CesiumColorWeight = CesiumColorWeight;
P.CesiumReference = CesiumReference;
P.CleanMask = CleanMask;
P.CleanDarken = CleanDarken;
P.CleanAlbedo = CleanAlbedo;
P.MicroShadow = MicroShadow;
P.ShadowFill = ShadowFill;
P.SunIlluminance = SunIlluminance;
P.NormalStrength = NormalStrength;
P.OppositionAmplitude = OppositionAmplitude;
P.LunarLambertWeight = LunarLambertWeight;
P.AntiTiling = AntiTiling;
P.LowFreqAlbedo = LowFreqAlbedo;
P.MesoStrength = MesoStrength;
P.DistanceScale = DistanceScale;
float3 BaseColorOut = 0;
float3 NormalOut = 0;
float RoughnessOut = 1;
float SpecularOut = 0;
float3 EmissiveOut = 0;
RegolithEvaluate(UvwGrain, UvwRelief, UvwMacro, UvwMeso, UvwTile, GeoNormal, CameraVec, SunDir, PixelDist, CesiumColor,
	GrainNormal, GrainNormalSampler, GrainPack, GrainPackSampler,
	ReliefNormal, ReliefNormalSampler, ReliefPack, ReliefPackSampler,
	Horizon0, Horizon0Sampler, Horizon1, Horizon1Sampler,
	P, BaseColorOut, NormalOut, RoughnessOut, SpecularOut, EmissiveOut);
RegNormal = NormalOut;
RegRoughness = RoughnessOut;
RegSpecular = SpecularOut;
RegEmissive = EmissiveOut;
return BaseColorOut;
