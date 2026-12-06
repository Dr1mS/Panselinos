#!/usr/bin/env python3
"""Compile les shaders du lot « sol proche » hors d'Unreal (dxc, SM 6.6, HLSL 2021).

Chaque .ush de PanselinosPOC/Shaders/GroundDetail/ est inclus deux fois (garde
d'inclusion) dans un petit pixel shader qui appelle ses fonctions, avec les mêmes
bouchons que tools/regolith/check_shader.py. dxc vient du Windows SDK (ou de
DirectXShaderCompiler) ; sans dxc, le script le dit et rend 2.

Usage : python tools/grounddetail/check_shaders.py
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SHADERS = os.path.join(ROOT, "PanselinosPOC", "Shaders", "GroundDetail")

STUBS = r"""
#define MaterialFloat float
#define MaterialFloat2 float2
#define MaterialFloat4 float4
MaterialFloat4 Texture2DSampleGrad(Texture2D Tex, SamplerState Sampler, float2 UV, MaterialFloat2 DDX, MaterialFloat2 DDY)
{
	return Tex.SampleGrad(Sampler, UV, DDX, DDY);
}
Texture2D H0; Texture2D H1; SamplerState S0; SamplerState S1;
"""

MAIN = r"""
#include "MicroShadow.ush"
#include "MicroShadow.ush"
#include "Footprint.ush"
#include "Footprint.ush"
#include "Pebble.ush"
#include "Pebble.ush"
float4 main(float4 Pos : SV_Position, float2 Uv : TEXCOORD0, float3 L : TEXCOORD1) : SV_Target
{
	const float2 SunUv = MicroShadowSunUv(L, float3(1, 0, 0), float3(0, 1, 0), float2x2(1, 0, 0, 1));
	const float Lit = MicroShadowLit(H0, S0, H1, S1, Uv, ddx(Uv), ddy(Uv), SunUv, L.z, 0.02);
	float Opacity, HeightM, AlbedoMul;
	FootprintShade(FootprintDecalPos(Uv, float2(0.38, 0.18)), 0.015, 1u, Pos.x, Opacity, HeightM, AlbedoMul);
	const float S = PebbleCleanScale(1.0, Pos.y);
	const float3 W = PebbleCleanWpo(L, S);
	return float4(Lit, Opacity * AlbedoMul + HeightM, PebbleAlbedo(0.12, 1.1, Uv.x) + W.x, 1);
}
"""


def find_dxc():
    found = shutil.which("dxc")
    if found:
        return found
    for pat in [r"C:\Program Files (x86)\Windows Kits\10\bin\*\x64\dxc.exe"]:
        hits = sorted(glob.glob(pat))
        if hits:
            return hits[-1]
    return None


def main():
    dxc = find_dxc()
    if not dxc:
        print("dxc introuvable (Windows SDK ou DirectXShaderCompiler) : rien de compilé")
        return 2
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "grounddetail_check.hlsl")
        with open(src, "w", encoding="utf-8") as f:
            f.write(STUBS + MAIN)
        cmd = [dxc, "-T", "ps_6_6", "-HV", "2021", "-E", "main", "-I", SHADERS, src, "-Fo", os.path.join(tmp, "out.dxil")]
        r = subprocess.run(cmd, capture_output=True, text=True)
        print(r.stdout + r.stderr)
        print("OK" if r.returncode == 0 else "ECHEC")
        return r.returncode


if __name__ == "__main__":
    sys.exit(main())
