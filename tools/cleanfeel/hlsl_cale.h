// Pansélinos - cale minimale pour compiler Shaders/CleanFeel/CleanFeel.ush en C++
// (aperçu hors moteur : on exécute le code du shader tel quel). Seulement ce
// que CleanFeel.ush utilise : float2/3/4 sans « swizzle », fonctions HLSL usuelles.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace CfHlsl
{
	struct float2
	{
		float x = 0.0f, y = 0.0f;
		float2() = default;
		float2(float X, float Y) : x(X), y(Y) {}
	};

	struct float3
	{
		float x = 0.0f, y = 0.0f, z = 0.0f;
		float3() = default;
		float3(float S) : x(S), y(S), z(S) {}
		float3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
	};

	struct float4
	{
		float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
		float4() = default;
		float4(float X, float Y, float Z, float W) : x(X), y(Y), z(Z), w(W) {}
	};

	inline float3 operator+(float3 A, float3 B) { return float3(A.x + B.x, A.y + B.y, A.z + B.z); }
	inline float3 operator-(float3 A, float3 B) { return float3(A.x - B.x, A.y - B.y, A.z - B.z); }
	inline float3 operator*(float3 A, float S) { return float3(A.x * S, A.y * S, A.z * S); }
	inline float3 operator*(float S, float3 A) { return A * S; }
	inline float3 operator*(float3 A, float3 B) { return float3(A.x * B.x, A.y * B.y, A.z * B.z); }
	inline float3 operator/(float3 A, float S) { return float3(A.x / S, A.y / S, A.z / S); }
	inline float3 operator+(float3 A, float S) { return float3(A.x + S, A.y + S, A.z + S); }

	inline float frac(float X) { return X - std::floor(X); }
	inline float floor(float X) { return std::floor(X); }
	inline float sqrt(float X) { return std::sqrt(X); }
	inline float abs(float X) { return std::fabs(X); }
	inline float cos(float X) { return std::cos(X); }
	inline float sin(float X) { return std::sin(X); }
	inline float pow(float X, float Y) { return std::pow(X, Y); }
	inline float min(float A, float B) { return A < B ? A : B; }
	inline float max(float A, float B) { return A > B ? A : B; }
	inline float clamp(float X, float A, float B) { return min(max(X, A), B); }
	inline float saturate(float X) { return clamp(X, 0.0f, 1.0f); }
	inline float lerp(float A, float B, float T) { return A + (B - A) * T; }
	inline float smoothstep(float A, float B, float X)
	{
		const float T = saturate((X - A) / (B - A));
		return T * T * (3.0f - 2.0f * T);
	}
	inline float dot(float3 A, float3 B) { return A.x * B.x + A.y * B.y + A.z * B.z; }
	inline float3 cross(float3 A, float3 B) { return float3(A.y * B.z - A.z * B.y, A.z * B.x - A.x * B.z, A.x * B.y - A.y * B.x); }
	inline float3 normalize(float3 A) { return A / std::sqrt(dot(A, A)); }

	/** Texture RGBA8 lue texel par texel (Texture2D.Load). */
	struct CfTexture
	{
		const uint8_t* Data = nullptr;
		int N = 0;
		float4 Load(int X, int Y) const
		{
			X = std::clamp(X, 0, N - 1);
			Y = std::clamp(Y, 0, N - 1);
			const uint8_t* P = Data + (size_t(Y) * size_t(N) + size_t(X)) * 4;
			return float4(P[0] / 255.0f, P[1] / 255.0f, P[2] / 255.0f, P[3] / 255.0f);
		}
	};
}

#define CF_CPP 1
#define CF_TEX const CfHlsl::CfTexture&
#define CF_LOAD(T, X, Y) (T).Load(X, Y)
#define CF_OUT(Type) Type&
