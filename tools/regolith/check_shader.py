#!/usr/bin/env python3
"""Compile Regolith.ush hors d'Unreal pour attraper les erreurs HLSL avant l'éditeur.

Reproduit ce que fait le traducteur de matériaux d'UE 5.8 pour un nœud Custom :
une fonction CustomExpression0(FMaterialPixelParameters Parameters, <entrées>, inout <sorties>)
dont le corps est tools/regolith/custom_node_code.hlsl, Regolith.ush inclus deux fois
(vérifie le #pragma once), puis appel depuis un pixel shader.

Compile avec dxc (SM 6.6, HLSL 2021, comme le D3D12 d'UE 5.8) et, s'il est présent,
fxc (SM 5.0). Les compilateurs viennent du Windows SDK (Windows Kits 10).

Usage : python tools/regolith/check_shader.py
Code de sortie 0 si tout compile.
"""

import glob
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SHADERS = os.path.join(ROOT, "PanselinosPOC", "Shaders")

STUBS = r"""
// Bouchons minimaux de Common.ush / MaterialTemplate.ush (UE 5.8).
#define MaterialFloat float
#define MaterialFloat2 float2
#define MaterialFloat3 float3
#define MaterialFloat4 float4
struct FMaterialPixelParameters { float4 SvPosition; };
MaterialFloat4 Texture2DSampleGrad(Texture2D Tex, SamplerState Sampler, float2 UV, MaterialFloat2 DDX, MaterialFloat2 DDY)
{
	return Tex.SampleGrad(Sampler, UV, DDX, DDY);
}
"""

HARNESS = r"""
{stubs}
#include "Regolith/Regolith.ush"
#include "Regolith/Regolith.ush"

MaterialFloat3 CustomExpression0(FMaterialPixelParameters Parameters,
	MaterialFloat3 UvwGrain, MaterialFloat3 UvwRelief, MaterialFloat3 UvwMacro, MaterialFloat3 UvwMeso, MaterialFloat3 UvwTile,
	MaterialFloat3 GeoNormal, MaterialFloat3 CameraVec, MaterialFloat3 SunDir, MaterialFloat PixelDist,
	MaterialFloat3 CesiumColor,
	Texture2D GrainNormal, SamplerState GrainNormalSampler,
	Texture2D GrainPack, SamplerState GrainPackSampler,
	Texture2D ReliefNormal, SamplerState ReliefNormalSampler,
	Texture2D ReliefPack, SamplerState ReliefPackSampler,
	MaterialFloat MareFactor, MaterialFloat ColorAccent, MaterialFloat CesiumColorWeight,
	MaterialFloat CleanMask, MaterialFloat CleanDarken, MaterialFloat ShadowFill, MaterialFloat SunIlluminance,
	MaterialFloat NormalStrength, MaterialFloat OppositionAmplitude, MaterialFloat LunarLambertWeight,
	MaterialFloat CesiumReference, MaterialFloat AntiTiling, MaterialFloat LowFreqAlbedo, MaterialFloat MesoStrength,
	MaterialFloat DistanceScale, MaterialFloat CleanAlbedo,
	Texture2D Horizon0, SamplerState Horizon0Sampler, Texture2D Horizon1, SamplerState Horizon1Sampler,
	MaterialFloat MicroShadow,
	inout MaterialFloat3 RegNormal, inout MaterialFloat RegRoughness, inout MaterialFloat RegSpecular, inout MaterialFloat3 RegEmissive)
{{
{body}
}}

Texture2D Material_GrainNormal; SamplerState Material_GrainNormalSampler;
Texture2D Material_GrainPack; SamplerState Material_GrainPackSampler;
Texture2D Material_ReliefNormal; SamplerState Material_ReliefNormalSampler;
Texture2D Material_ReliefPack; SamplerState Material_ReliefPackSampler;
Texture2D Material_Horizon0; SamplerState Material_Horizon0Sampler;
Texture2D Material_Horizon1; SamplerState Material_Horizon1Sampler;

cbuffer MaterialParams
{{
	float3 SunDirection;
	float SunIlluminanceLux;
	float4 Scalars0;
	float4 Scalars1;
	float2 Scalars2;
	float4 Scalars3;
	float Scalars4;
}};

struct FOut
{{
	float4 BaseColor : SV_Target0;
	float4 Normal : SV_Target1;
	float4 Emissive : SV_Target2;
}};

FOut MainPS(float4 SvPosition : SV_Position, float3 WorldPosCm : TEXCOORD0, float3 GeoNormal : TEXCOORD1, float3 CameraVec : TEXCOORD2)
{{
	FMaterialPixelParameters Parameters;
	Parameters.SvPosition = SvPosition;
	// Le graphe fait Frac(AbsoluteWorldPosition / période) en LWC ; ici en float, pour le test.
	const float3 UvwGrain = frac(WorldPosCm / 50.0);
	const float3 UvwRelief = frac(WorldPosCm / 800.0);
	const float3 UvwMacro = frac(WorldPosCm / 6400.0);
	const float3 UvwMeso = frac(WorldPosCm / 51200.0);
	const float3 UvwTile = frac(WorldPosCm / 1638400.0);
	float3 N = 0; float R = 0; float S = 0; float3 E = 0;
	const float3 C = CustomExpression0(Parameters, UvwGrain, UvwRelief, UvwMacro, UvwMeso, UvwTile, GeoNormal, CameraVec, SunDirection,
		SvPosition.w * 0.01, float3(0.1, 0.1, 0.1),
		Material_GrainNormal, Material_GrainNormalSampler, Material_GrainPack, Material_GrainPackSampler,
		Material_ReliefNormal, Material_ReliefNormalSampler, Material_ReliefPack, Material_ReliefPackSampler,
		Scalars0.x, Scalars0.y, Scalars0.z, Scalars0.w, Scalars1.x, Scalars1.y, SunIlluminanceLux,
		Scalars1.z, Scalars1.w, Scalars2.x,
		Scalars2.y, Scalars3.x, Scalars3.y, Scalars3.z, Scalars3.w, Scalars4,
		Material_Horizon0, Material_Horizon0Sampler, Material_Horizon1, Material_Horizon1Sampler, 1.0,
		N, R, S, E);
	FOut O;
	O.BaseColor = float4(C, R);
	O.Normal = float4(N, S);
	O.Emissive = float4(E, 1);
	return O;
}}
"""


def find_tool(name):
    kits = sorted(glob.glob(r"C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\%s" % name))
    return kits[-1] if kits else None


def main():
    with open(os.path.join(HERE, "custom_node_code.hlsl"), encoding="utf-8") as f:
        body = f.read()
    src = HARNESS.format(stubs=STUBS, body=body)
    tmp = tempfile.mkdtemp(prefix="regolith_")
    path = os.path.join(tmp, "RegolithHarness.hlsl")
    with open(path, "w", encoding="utf-8") as f:
        f.write(src)

    runs = []
    dxc = find_tool("dxc.exe")
    if dxc:
        runs.append(("dxc SM6.6 HLSL2021", [dxc, "-nologo", "-T", "ps_6_6", "-E", "MainPS", "-HV", "2021",
                                              "-WX", "-D", "PAN_SHADER_HARNESS", "-I", SHADERS, path, "-Fo", os.path.join(tmp, "a.dxil")]))
    fxc = find_tool("fxc.exe")
    if fxc:
        runs.append(("fxc SM5.0", [fxc, "/nologo", "/T", "ps_5_0", "/E", "MainPS", "/O3",
                                   "/D", "PAN_SHADER_HARNESS", "/I", SHADERS, path, "/Fo", os.path.join(tmp, "a.dxbc")]))
    if not runs:
        print("Aucun compilateur HLSL trouvé (Windows Kits 10).")
        return 2

    ok = True
    for label, cmd in runs:
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
        status = "OK" if p.returncode == 0 else "ÉCHEC"
        print("[%s] %s" % (label, status))
        out = (p.stdout + p.stderr).strip()
        if out:
            print(out)
        ok = ok and p.returncode == 0
    print("Harness :", path)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
