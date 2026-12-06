// Pansélinos - Détails du sol proche : outils internes communs (hash, vecteurs, tirages).
#pragma once

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <cstdint>
#include <cstring>

// Les fonctions inline de cet en-tête (produits scalaires, normalisations, tirage de
// Poisson) sont définies AVANT le PAN_FP_STRICT_BEGIN des .cpp qui l'incluent : sans ce
// bloc, MSVC en /fp:fast (Unreal) les compile avec contraction FMA et les cailloux
// changent au dernier bit (empreinte MSVC 9d5dbbd720c23e65 au lieu de b4ed42f4392a2dde).
PAN_FP_STRICT_BEGIN

namespace Pan::GroundDetail::Detail
{
	constexpr uint64_t kFnvOffset = 1469598103934665603ull;
	constexpr uint64_t kFnvPrime = 1099511628211ull;

	inline uint64_t HashBytes(uint64_t H, const void* Data, size_t Size)
	{
		const unsigned char* P = static_cast<const unsigned char*>(Data);
		for (size_t I = 0; I < Size; ++I)
		{
			H ^= uint64_t(P[I]);
			H *= kFnvPrime;
		}
		return H;
	}
	inline uint64_t HashU64(uint64_t H, uint64_t V)
	{
		unsigned char B[8];
		for (int I = 0; I < 8; ++I) B[I] = static_cast<unsigned char>((V >> (8 * I)) & 0xFFu);
		return HashBytes(H, B, 8);
	}
	inline uint64_t HashF32(uint64_t H, float V)
	{
		uint32_t Bits;
		std::memcpy(&Bits, &V, 4);
		return HashU64(H, Bits);
	}
	inline uint64_t HashF64(uint64_t H, double V)
	{
		uint64_t Bits;
		std::memcpy(&Bits, &V, 8);
		return HashU64(H, Bits);
	}

	struct V3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
	};
	inline V3 Add(const V3& A, const V3& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
	inline V3 Sub(const V3& A, const V3& B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
	inline V3 Mul(const V3& A, double S) { return { A.X * S, A.Y * S, A.Z * S }; }
	inline double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	inline V3 Cross(const V3& A, const V3& B)
	{
		return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
	}
	inline double Length(const V3& A) { return PanGround::DetMath::Sqrt(Dot(A, A)); }
	inline V3 Normalize(const V3& A)
	{
		const double L = Length(A);
		return L > 0.0 ? Mul(A, 1.0 / L) : V3{ 0.0, 0.0, 1.0 };
	}
	inline V3 FromArray(const double A[3]) { return { A[0], A[1], A[2] }; }

	/** Tirage de Poisson déterministe (Knuth sous 30, approximation normale au-delà). */
	template <class RngT>
	inline int PoissonDraw(RngT& Rng, double Lambda, int MaxCount)
	{
		if (!(Lambda > 0.0)) return 0;
		int K = 0;
		if (Lambda < 30.0)
		{
			const double L = PanGround::DetMath::Exp(-Lambda);
			double P = 1.0;
			do
			{
				++K;
				P *= Rng.Uniform01();
			} while (P > L && K <= MaxCount);
			K -= 1;
		}
		else
		{
			double U1 = Rng.Uniform01();
			const double U2 = Rng.Uniform01();
			if (U1 < 1e-300) U1 = 1e-300;
			const double Z = PanGround::DetMath::Sqrt(-2.0 * PanGround::DetMath::Log(U1)) * PanGround::DetMath::Cos(PanGround::DetMath::kTwoPi * U2);
			const double V = PanGround::DetMath::Floor(Lambda + PanGround::DetMath::Sqrt(Lambda) * Z + 0.5);
			K = V < 0.0 ? 0 : int(V > double(MaxCount) ? double(MaxCount) : V);
		}
		return K < 0 ? 0 : (K > MaxCount ? MaxCount : K);
	}
}

PAN_FP_STRICT_END
