// Pansélinos - Détails du sol proche : maillages procéduraux de cailloux et de blocs (chantier 1).
#include "GroundDetail/PanRockMesh.h"

#include "PanGroundDetailCommon.h"

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <map>
#include <utility>

PAN_FP_STRICT_BEGIN

namespace Pan::GroundDetail
{
	using namespace Pan::GroundDetail::Detail;
	using PanGround::PanMix64;
	using PanGround::PanRng;
	namespace DetMath = PanGround::DetMath;

	namespace
	{
		constexpr uint64_t kRockSalt = 0x524F434B4D455348ull; // "ROCKMESH"
		constexpr uint64_t kPlaceSalt = 0x524F434B504F5345ull; // "ROCKPOSE"

		struct Ico
		{
			std::vector<V3> V;
			std::vector<uint32_t> T;
		};

		Ico MakeIcosphere(int Subdivisions)
		{
			Ico M;
			const double Phi = (1.0 + DetMath::Sqrt(5.0)) * 0.5;
			const double Raw[12][3] = {
				{ -1, Phi, 0 }, { 1, Phi, 0 }, { -1, -Phi, 0 }, { 1, -Phi, 0 },
				{ 0, -1, Phi }, { 0, 1, Phi }, { 0, -1, -Phi }, { 0, 1, -Phi },
				{ Phi, 0, -1 }, { Phi, 0, 1 }, { -Phi, 0, -1 }, { -Phi, 0, 1 } };
			for (const auto& R : Raw) M.V.push_back(Normalize({ R[0], R[1], R[2] }));
			const uint32_t F[20][3] = {
				{ 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
				{ 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
				{ 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
				{ 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
			for (const auto& Tri : F) { M.T.push_back(Tri[0]); M.T.push_back(Tri[1]); M.T.push_back(Tri[2]); }
			for (int S = 0; S < Subdivisions; ++S)
			{
				std::map<std::pair<uint32_t, uint32_t>, uint32_t> Mid;
				auto MidPoint = [&](uint32_t A, uint32_t B) -> uint32_t
				{
					const std::pair<uint32_t, uint32_t> Key = A < B ? std::make_pair(A, B) : std::make_pair(B, A);
					const auto It = Mid.find(Key);
					if (It != Mid.end()) return It->second;
					const uint32_t I = uint32_t(M.V.size());
					M.V.push_back(Normalize(Mul(Add(M.V[A], M.V[B]), 0.5)));
					Mid.emplace(Key, I);
					return I;
				};
				std::vector<uint32_t> NT;
				NT.reserve(M.T.size() * 4);
				for (size_t I = 0; I < M.T.size(); I += 3)
				{
					const uint32_t A = M.T[I], B = M.T[I + 1], C = M.T[I + 2];
					const uint32_t AB = MidPoint(A, B), BC = MidPoint(B, C), CA = MidPoint(C, A);
					const uint32_t Q[12] = { A, AB, CA, B, BC, AB, C, CA, BC, AB, BC, CA };
					NT.insert(NT.end(), Q, Q + 12);
				}
				M.T.swap(NT);
			}
			return M;
		}

		V3 RandomUnit(PanRng& Rng)
		{
			const double Z = 2.0 * Rng.Uniform01() - 1.0;
			double S, C;
			DetMath::SinCos(DetMath::kTwoPi * Rng.Uniform01(), S, C);
			const double R = DetMath::Sqrt(1.0 - Z * Z > 0.0 ? 1.0 - Z * Z : 0.0);
			return { R * C, R * S, Z };
		}

		/** Bruit de valeur 3D déterministe (treillis haché, interpolation trilinéaire lissée). */
		double ValueNoise(uint64_t Seed, const V3& P)
		{
			const double FX = DetMath::Floor(P.X), FY = DetMath::Floor(P.Y), FZ = DetMath::Floor(P.Z);
			const int64_t IX = int64_t(FX), IY = int64_t(FY), IZ = int64_t(FZ);
			double TX = P.X - FX, TY = P.Y - FY, TZ = P.Z - FZ;
			TX = TX * TX * (3.0 - 2.0 * TX);
			TY = TY * TY * (3.0 - 2.0 * TY);
			TZ = TZ * TZ * (3.0 - 2.0 * TZ);
			auto Corner = [&](int64_t X, int64_t Y, int64_t Z) -> double
			{
				const uint64_t H = PanMix64(Seed ^ PanMix64(uint64_t(X) * 0x8DA6B343ull ^ PanMix64(uint64_t(Y) * 0xD8163841ull ^ uint64_t(Z) * 0xCB1AB31Full)));
				return double(H >> 11) * (1.0 / 9007199254740992.0) * 2.0 - 1.0;
			};
			double C[2][2][2];
			for (int A = 0; A < 2; ++A)
				for (int B = 0; B < 2; ++B)
					for (int D = 0; D < 2; ++D)
						C[A][B][D] = Corner(IX + A, IY + B, IZ + D);
			const double X00 = C[0][0][0] + (C[1][0][0] - C[0][0][0]) * TX;
			const double X10 = C[0][1][0] + (C[1][1][0] - C[0][1][0]) * TX;
			const double X01 = C[0][0][1] + (C[1][0][1] - C[0][0][1]) * TX;
			const double X11 = C[0][1][1] + (C[1][1][1] - C[0][1][1]) * TX;
			const double Y0 = X00 + (X10 - X00) * TY;
			const double Y1 = X01 + (X11 - X01) * TY;
			return Y0 + (Y1 - Y0) * TZ;
		}
	}

	RockMesh BuildRockMesh(RockStyle Style, int Variant, int Subdivisions, uint64_t LibrarySeed)
	{
		if (Subdivisions < 0) Subdivisions = 0;
		if (Subdivisions > 5) Subdivisions = 5;
		Ico M = MakeIcosphere(Subdivisions);
		const bool Block = Style == RockStyle::Fractured;
		PanRng Rng(PanMix64(LibrarySeed ^ PanMix64(kRockSalt + static_cast<uint64_t>(Style) * uint64_t(1000003) + static_cast<uint64_t>(static_cast<uint32_t>(Variant)))));

		// Demi-espaces : le caillou est l'intersection de la sphère unité et de K plans.
		const int K = Block ? 9 + int(Rng.Next() % 6) : 7 + int(Rng.Next() % 4);
		std::vector<V3> PN(static_cast<size_t>(K));
		std::vector<double> PD(static_cast<size_t>(K));
		for (int I = 0; I < K; ++I)
		{
			PN[size_t(I)] = RandomUnit(Rng);
			PD[size_t(I)] = Block ? 0.55 + 0.4 * Rng.Uniform01() : 0.72 + 0.25 * Rng.Uniform01();
		}
		// Fractures en V (blocs seulement).
		const int NF = Block ? 1 + int(Rng.Next() % 2) : 0;
		std::vector<V3> FN(static_cast<size_t>(NF));
		std::vector<double> FO(static_cast<size_t>(NF));
		for (int I = 0; I < NF; ++I)
		{
			FN[size_t(I)] = RandomUnit(Rng);
			FO[size_t(I)] = (Rng.Uniform01() - 0.5) * 0.4;
		}
		const V3 Scale = { 0.8 + 0.4 * Rng.Uniform01(), 0.7 + 0.4 * Rng.Uniform01(),
			Block ? 0.6 + 0.3 * Rng.Uniform01() : 0.55 + 0.25 * Rng.Uniform01() };
		const uint64_t NoiseSeed = Rng.Next();
		const double Rough = Block ? 0.03 : 0.015;

		std::vector<V3> P(M.V.size());
		for (size_t I = 0; I < M.V.size(); ++I)
		{
			const V3 Dir = M.V[I];
			double R = 1.0;
			for (int J = 0; J < K; ++J)
			{
				const double C = Dot(PN[size_t(J)], Dir);
				if (C > 1e-6)
				{
					const double RJ = PD[size_t(J)] / C;
					if (RJ < R) R = RJ;
				}
			}
			if (!Block) R = R + (0.9 - R) * 0.25; // émoussé
			for (int J = 0; J < NF; ++J)
			{
				const double Dist = Dot(FN[size_t(J)], Dir) * R - FO[size_t(J)];
				const double W = 0.09;
				const double A = Dist < 0.0 ? -Dist : Dist;
				if (A < W) R *= 1.0 - 0.14 * (1.0 - A / W);
			}
			const double N1 = ValueNoise(NoiseSeed, Mul(Dir, 3.0));
			const double N2 = ValueNoise(NoiseSeed ^ 0x55ull, Mul(Dir, 8.0));
			R *= 1.0 + Rough * (N1 + 0.5 * N2);
			P[I] = { Dir.X * R * Scale.X, Dir.Y * R * Scale.Y, Dir.Z * R * Scale.Z };
		}

		// Diamètre horizontal 1 m, pivot au point le plus bas, centré en x, y.
		double MinX = P[0].X, MaxX = P[0].X, MinY = P[0].Y, MaxY = P[0].Y, MinZ = P[0].Z, MaxZ = P[0].Z;
		for (const V3& Q : P)
		{
			if (Q.X < MinX) MinX = Q.X;
			if (Q.X > MaxX) MaxX = Q.X;
			if (Q.Y < MinY) MinY = Q.Y;
			if (Q.Y > MaxY) MaxY = Q.Y;
			if (Q.Z < MinZ) MinZ = Q.Z;
			if (Q.Z > MaxZ) MaxZ = Q.Z;
		}
		const double Span = (MaxX - MinX) > (MaxY - MinY) ? (MaxX - MinX) : (MaxY - MinY);
		const double S = Span > 0.0 ? 1.0 / Span : 1.0;
		const V3 C0 = { 0.5 * (MinX + MaxX), 0.5 * (MinY + MaxY), MinZ };
		for (V3& Q : P) Q = Mul(Sub(Q, C0), S);

		// Normales pondérées par l'aire.
		std::vector<V3> N(P.size());
		for (size_t I = 0; I < M.T.size(); I += 3)
		{
			const V3& A = P[M.T[I]];
			const V3& B = P[M.T[I + 1]];
			const V3& C = P[M.T[I + 2]];
			const V3 FNrm = Cross(Sub(B, A), Sub(C, A));
			for (int J = 0; J < 3; ++J) N[M.T[I + size_t(J)]] = Add(N[M.T[I + size_t(J)]], FNrm);
		}

		RockMesh Out;
		Out.Positions.reserve(P.size() * 3);
		Out.Normals.reserve(P.size() * 3);
		for (size_t I = 0; I < P.size(); ++I)
		{
			const V3 Nn = Normalize(N[I]);
			Out.Positions.push_back(float(P[I].X));
			Out.Positions.push_back(float(P[I].Y));
			Out.Positions.push_back(float(P[I].Z));
			Out.Normals.push_back(float(Nn.X));
			Out.Normals.push_back(float(Nn.Y));
			Out.Normals.push_back(float(Nn.Z));
		}
		Out.Indices = M.T;
		Out.HeightM = float((MaxZ - MinZ) * S);
		uint64_t H = HashU64(kFnvOffset, Out.Indices.size());
		for (float F : Out.Positions) H = HashF32(H, F);
		for (float F : Out.Normals) H = HashF32(H, F);
		for (uint32_t I : Out.Indices) H = HashU64(H, I);
		Out.Hash = H;
		return Out;
	}

	int RockVariantForSeed(uint64_t RockSeed, int VariantCount)
	{
		if (VariantCount <= 1) return 0;
		return int(PanMix64(RockSeed ^ kRockSalt) % uint64_t(VariantCount));
	}

	RockPlacement RockPlacementForSeed(uint64_t RockSeed)
	{
		PanRng Rng(PanMix64(RockSeed ^ kPlaceSalt));
		RockPlacement P;
		P.YawRad = float(DetMath::kTwoPi * Rng.Uniform01());
		P.TiltXRad = float((Rng.Uniform01() - 0.5) * 0.25);
		P.TiltYRad = float((Rng.Uniform01() - 0.5) * 0.25);
		P.Burial = float(0.15 + 0.3 * Rng.Uniform01());
		P.ScaleZ = float(0.8 + 0.3 * Rng.Uniform01());
		return P;
	}

	bool IsClosedManifold(const RockMesh& Mesh)
	{
		if (Mesh.Indices.size() % 3 != 0 || Mesh.Indices.empty()) return false;
		// Chaque arête orientée (a, b) doit apparaître une fois, et son opposée (b, a) une fois.
		std::map<std::pair<uint32_t, uint32_t>, int> Edges;
		for (size_t I = 0; I < Mesh.Indices.size(); I += 3)
		{
			for (int J = 0; J < 3; ++J)
			{
				const uint32_t A = Mesh.Indices[I + size_t(J)], B = Mesh.Indices[I + size_t((J + 1) % 3)];
				if (++Edges[std::make_pair(A, B)] > 1) return false;
			}
		}
		for (const auto& E : Edges)
		{
			if (Edges.find(std::make_pair(E.first.second, E.first.first)) == Edges.end()) return false;
		}
		return true;
	}
}

PAN_FP_STRICT_END
