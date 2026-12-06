// Pansélinos - Détails du sol proche : empreintes persistantes, pas, poussière soulevée (chantier 2).
#include "GroundDetail/PanFootprints.h"

#include "PanGroundDetailCommon.h"

#include "Cleanliness/PanCleanliness.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>

PAN_FP_STRICT_BEGIN

namespace Pan::GroundDetail
{
	using namespace Pan::GroundDetail::Detail;
	using Pan::Cleanliness::CleanlinessAuthority;
	using PanGround::PanMix64;
	using PanGround::PanRng;
	namespace DetMath = PanGround::DetMath;

	namespace
	{
		constexpr uint64_t kStepSalt = 0x5354455053414C54ull; // "STEPSALT"
		constexpr uint64_t kDustSalt = 0x44555354534C5431ull;
		constexpr double kTexels = double(Pan::Cleanliness::kTexelsPerSide);
		constexpr uint8_t kCleanTexel = 224; // 7 sous-échantillons sur 8

		V3 ToV(const Vec3d& A) { return { A.X, A.Y, A.Z }; }
		Vec3d ToC(const V3& A) { Vec3d R; R.X = A.X; R.Y = A.Y; R.Z = A.Z; return R; }

		bool Quantize(const Vec3d& Where, const Vec3d& Forward, double DepthM, uint8_t Flags, uint32_t Order,
			FootprintEvent& Out, double& OutTexX, double& OutTexY)
		{
			const MaskTileId Tile = CleanlinessAuthority::TileIdAt(Where);
			MaskTileFrame F;
			if (!CleanlinessAuthority::ComputeTileFrame(Tile, F)) return false;
			double TX, TY;
			if (!CleanlinessAuthority::WorldToTexel(F, Where, TX, TY)) return false;
			if (!(TX >= 0.0) || !(TY >= 0.0) || TX >= kTexels || TY >= kTexels) return false;
			double QX = DetMath::Floor(TX / kTexels * 65536.0 + 0.5);
			double QY = DetMath::Floor(TY / kTexels * 65536.0 + 0.5);
			if (QX > 65535.0) QX = 65535.0;
			if (QY > 65535.0) QY = 65535.0;
			const double FE = Dot(ToV(Forward), ToV(F.East)), FN = Dot(ToV(Forward), ToV(F.North));
			double A = (FE == 0.0 && FN == 0.0) ? 0.0 : DetMath::Atan2(FN, FE);
			if (A < 0.0) A += DetMath::kTwoPi;
			const int64_t YawQ = int64_t(DetMath::Floor(A / DetMath::kTwoPi * 256.0 + 0.5)) & 255;
			double DQ = DetMath::Floor(DepthM / kFootprintDepthUnitM + 0.5);
			if (DQ < 1.0) DQ = 1.0;
			if (DQ > 255.0) DQ = 255.0;
			Out.Tile = Tile;
			Out.Print.X = uint16_t(QX);
			Out.Print.Y = uint16_t(QY);
			Out.Print.Yaw = uint8_t(YawQ);
			Out.Print.DepthQ = uint8_t(DQ);
			Out.Print.Flags = Flags;
			Out.Print.Kind = 0;
			Out.Print.Order = Order;
			OutTexX = TX;
			OutTexY = TY;
			return true;
		}

		void PutPrint(std::vector<uint8_t>& Out, const Footprint& F)
		{
			const uint8_t B[kFootprintWireBytes] = {
				uint8_t(F.X & 0xFF), uint8_t(F.X >> 8), uint8_t(F.Y & 0xFF), uint8_t(F.Y >> 8),
				F.Yaw, F.DepthQ, F.Flags, F.Kind,
				uint8_t(F.Order & 0xFF), uint8_t((F.Order >> 8) & 0xFF), uint8_t((F.Order >> 16) & 0xFF), uint8_t(F.Order >> 24) };
			Out.insert(Out.end(), B, B + kFootprintWireBytes);
		}
		Footprint GetPrint(const uint8_t* B)
		{
			Footprint F;
			F.X = uint16_t(B[0] | (uint16_t(B[1]) << 8));
			F.Y = uint16_t(B[2] | (uint16_t(B[3]) << 8));
			F.Yaw = B[4];
			F.DepthQ = B[5];
			F.Flags = B[6];
			F.Kind = B[7];
			F.Order = uint32_t(B[8]) | (uint32_t(B[9]) << 8) | (uint32_t(B[10]) << 16) | (uint32_t(B[11]) << 24);
			return F;
		}
		void PutU32(std::vector<uint8_t>& Out, uint32_t V)
		{
			for (int I = 0; I < 4; ++I) Out.push_back(uint8_t((V >> (8 * I)) & 0xFF));
		}
		void PutU64(std::vector<uint8_t>& Out, uint64_t V)
		{
			for (int I = 0; I < 8; ++I) Out.push_back(uint8_t((V >> (8 * I)) & 0xFF));
		}
		uint32_t GetU32(const uint8_t* B) { return uint32_t(B[0]) | (uint32_t(B[1]) << 8) | (uint32_t(B[2]) << 16) | (uint32_t(B[3]) << 24); }
		uint64_t GetU64(const uint8_t* B)
		{
			uint64_t V = 0;
			for (int I = 0; I < 8; ++I) V |= uint64_t(B[I]) << (8 * I);
			return V;
		}

		double DistPointSegment(double PX, double PY, double AX, double AY, double BX, double BY)
		{
			const double DX = BX - AX, DY = BY - AY;
			const double L2 = DX * DX + DY * DY;
			double T = L2 > 0.0 ? ((PX - AX) * DX + (PY - AY) * DY) / L2 : 0.0;
			if (T < 0.0) T = 0.0;
			if (T > 1.0) T = 1.0;
			const double QX = AX + T * DX - PX, QY = AY + T * DY - PY;
			return DetMath::Sqrt(QX * QX + QY * QY);
		}
	}

	void EncodeFootprintEvent(const FootprintEvent& Event, uint8_t Out[kFootprintEventBytes])
	{
		std::vector<uint8_t> B;
		B.reserve(kFootprintEventBytes);
		PutU64(B, Event.Tile);
		PutPrint(B, Event.Print);
		for (size_t I = 0; I < kFootprintEventBytes; ++I) Out[I] = B[I];
	}

	bool DecodeFootprintEvent(const uint8_t* Data, size_t Size, FootprintEvent& Out)
	{
		if (!Data || Size < kFootprintEventBytes) return false;
		Out.Tile = GetU64(Data);
		Out.Print = GetPrint(Data + 8);
		return true;
	}

	bool FootprintCenter(const MaskTileFrame& Frame, const Footprint& Print, Vec3d& OutCenter)
	{
		if (Frame.TexelsPerSide == 0 || !(Frame.TexelSizeM > 0.0)) return false;
		const double Side = double(Frame.TexelsPerSide) * Frame.TexelSizeM;
		const double U = double(Print.X) / 65536.0 * Side, V = double(Print.Y) / 65536.0 * Side;
		OutCenter = ToC(Add(Add(ToV(Frame.Origin), Mul(ToV(Frame.East), U)), Mul(ToV(Frame.North), V)));
		return true;
	}

	bool FootprintCenterAtRadius(const MaskTileFrame& Frame, const Footprint& Print, double RadiusM, Vec3d& OutCenter)
	{
		Vec3d C;
		if (!FootprintCenter(Frame, Print, C) || !(RadiusM > 0.0)) return false;
		const V3 D = ToV(C);
		if (!(Length(D) > 0.0)) return false;
		OutCenter = ToC(Mul(Normalize(D), RadiusM));
		return true;
	}

	double FootprintYawRad(const Footprint& Print) { return double(Print.Yaw) * (DetMath::kTwoPi / 256.0); }
	double FootprintDepthM(const Footprint& Print) { return double(Print.DepthQ) * kFootprintDepthUnitM; }

	// ---------------------------------------------------------------------------
	// Magasin d'empreintes.
	// ---------------------------------------------------------------------------

	FootprintStore::FootprintStore(const FootprintParams& InParams) : P(InParams) {}

	bool FootprintStore::MakeFootprint(const IMaskTiles* Mask, const Vec3d& Where, const Vec3d& Forward, double DepthM,
		bool bLeft, uint32_t HostOrder, FootprintEvent& Out) const
	{
		double TX, TY;
		if (!Quantize(Where, Forward, DepthM, bLeft ? uint8_t(Foot_Left) : uint8_t(Foot_None), HostOrder, Out, TX, TY)) return false;
		if (Mask)
		{
			uint8_t V = 0;
			if (Mask->CopyTexels(Out.Tile, uint32_t(TX), uint32_t(TY), 1, 1, &V) && V == 255) Out.Print.Flags |= Foot_OnClean;
		}
		return true;
	}

	void FootprintStore::FoldOldest(TileData& T)
	{
		for (size_t I = 0; I < T.Prints.size(); ++I)
		{
			if (T.Prints[I].Flags & Foot_Heritage) continue;
			if (T.Trample.empty()) T.Trample.assign(size_t(kTrampleCellsPerSide) * kTrampleCellsPerSide, 0);
			const size_t CX = size_t(T.Prints[I].X >> 11), CY = size_t(T.Prints[I].Y >> 11);
			uint8_t& C = T.Trample[CY * kTrampleCellsPerSide + CX];
			const int V = int(C) + int(P.TrampleStep);
			C = uint8_t(V > 255 ? 255 : V);
			T.Prints.erase(T.Prints.begin() + std::ptrdiff_t(I));
			return;
		}
	}

	void FootprintStore::Apply(const FootprintEvent& Event)
	{
		TileData& T = Tiles[Event.Tile];
		T.Prints.push_back(Event.Print);
		++T.Revision;
		if (Event.Print.Flags & Foot_Heritage) return;
		size_t Ordinary = 0;
		for (const Footprint& F : T.Prints) Ordinary += (F.Flags & Foot_Heritage) ? 0u : 1u;
		while (Ordinary > size_t(P.MaxPerTile))
		{
			FoldOldest(T);
			--Ordinary;
		}
	}

	int FootprintStore::ApplyStroke(const IMaskTiles& Mask, const CleanStroke& Stroke)
	{
		if (Tiles.empty()) return 0;
		const V3 A = ToV(Stroke.From), B = ToV(Stroke.To);
		const double HalfLen = 0.5 * Length(Sub(B, A));
		const double HalfW = 0.0005 * double(Stroke.WidthMm);
		const Vec3d Mid = ToC(Mul(Add(A, B), 0.5));
		std::vector<MaskTileId> Near;
		Mask.TilesNear(Mid, HalfLen + HalfW + P.SoleLengthM + 0.5, Near);
		std::sort(Near.begin(), Near.end());
		int Erased = 0;
		for (MaskTileId Tile : Near)
		{
			const auto It = Tiles.find(Tile);
			if (It == Tiles.end() || It->second.Prints.empty()) continue;
			MaskTileFrame F;
			if (!CleanlinessAuthority::ComputeTileFrame(Tile, F)) continue;
			double AX, AY, BX, BY;
			if (!CleanlinessAuthority::WorldToTexel(F, Stroke.From, AX, AY) || !CleanlinessAuthority::WorldToTexel(F, Stroke.To, BX, BY)) continue;
			const double Texel = F.TexelSizeM;
			const double HalfWT = HalfW / Texel;
			const double SoleHalfL = 0.5 * P.SoleLengthM / Texel, SoleHalfW = 0.5 * P.SoleWidthM / Texel;
			const double Reach = HalfWT + SoleHalfL + 1.5;
			const double MarginT = P.OnCleanEraseMarginM / Texel;
			std::vector<Footprint>& Prints = It->second.Prints;
			std::vector<uint8_t> Block;
			size_t Kept = 0;
			int TileErased = 0;
			for (size_t I = 0; I < Prints.size(); ++I)
			{
				const Footprint& Fp = Prints[I];
				bool bErase = false;
				if (!(Fp.Flags & Foot_Heritage))
				{
					const double CX = double(Fp.X) / 65536.0 * kTexels, CY = double(Fp.Y) / 65536.0 * kTexels;
					const double D = DistPointSegment(CX, CY, AX, AY, BX, BY);
					if (D <= Reach)
					{
						if (Fp.Flags & Foot_OnClean)
						{
							bErase = D <= HalfWT + MarginT;
						}
						else
						{
							// Part de la semelle nettoyée : 9 × 4 points, texels lus d'un bloc.
							const int X0 = int(DetMath::Floor(CX - SoleHalfL - 1.0)), Y0 = int(DetMath::Floor(CY - SoleHalfL - 1.0));
							const int W = int(2.0 * SoleHalfL + 3.0);
							const int BX0 = X0 < 0 ? 0 : X0, BY0 = Y0 < 0 ? 0 : Y0;
							int BX1 = X0 + W, BY1 = Y0 + W;
							if (BX1 > int(kTexels)) BX1 = int(kTexels);
							if (BY1 > int(kTexels)) BY1 = int(kTexels);
							if (BX1 > BX0 && BY1 > BY0)
							{
								const uint32_t BW = uint32_t(BX1 - BX0), BH = uint32_t(BY1 - BY0);
								Block.assign(size_t(BW) * BH, 0);
								if (Mask.CopyTexels(Tile, uint32_t(BX0), uint32_t(BY0), BW, BH, Block.data()))
								{
									double S, C;
									DetMath::SinCos(FootprintYawRad(Fp), S, C);
									int Clean = 0;
									for (int Iu = 0; Iu < 9; ++Iu)
									{
										const double U = (double(Iu) + 0.5) / 9.0 * 2.0 - 1.0;
										for (int Iv = 0; Iv < 4; ++Iv)
										{
											const double V = (double(Iv) + 0.5) / 4.0 * 2.0 - 1.0;
											const double PX = CX + U * SoleHalfL * C - V * SoleHalfW * S;
											const double PY = CY + U * SoleHalfL * S + V * SoleHalfW * C;
											const int TX = int(DetMath::Floor(PX)) - BX0, TY = int(DetMath::Floor(PY)) - BY0;
											if (TX >= 0 && TY >= 0 && TX < int(BW) && TY < int(BH) && Block[size_t(TY) * BW + size_t(TX)] >= kCleanTexel) ++Clean;
										}
									}
									bErase = Clean * 1000 >= P.EraseCoveragePermil * 36;
								}
							}
						}
					}
				}
				if (bErase) ++TileErased;
				else Prints[Kept++] = Fp;
			}
			if (TileErased > 0)
			{
				Prints.resize(Kept);
				++It->second.Revision;
				Erased += TileErased;
				// Une tuile vide disparaît : hôte et joueur arrivé (instantané vide) gardent le même état.
				if (Prints.empty() && It->second.Trample.empty()) Tiles.erase(It);
			}
		}
		return Erased;
	}

	const std::vector<Footprint>* FootprintStore::TilePrints(MaskTileId Tile) const
	{
		const auto It = Tiles.find(Tile);
		return It == Tiles.end() ? nullptr : &It->second.Prints;
	}

	const uint8_t* FootprintStore::TrampleMap(MaskTileId Tile) const
	{
		const auto It = Tiles.find(Tile);
		return (It == Tiles.end() || It->second.Trample.empty()) ? nullptr : It->second.Trample.data();
	}

	uint32_t FootprintStore::TileRevision(MaskTileId Tile) const
	{
		const auto It = Tiles.find(Tile);
		return It == Tiles.end() ? 0u : It->second.Revision;
	}

	void FootprintStore::TilesWithPrints(std::vector<MaskTileId>& Out) const
	{
		Out.clear();
		for (const auto& E : Tiles)
			if (!E.second.Prints.empty() || !E.second.Trample.empty()) Out.push_back(E.first);
	}

	size_t FootprintStore::TotalPrints() const
	{
		size_t N = 0;
		for (const auto& E : Tiles) N += E.second.Prints.size();
		return N;
	}

	bool FootprintStore::ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const
	{
		Out.clear();
		const uint8_t Magic[4] = { 'P', 'F', 'T', '1' };
		Out.insert(Out.end(), Magic, Magic + 4);
		PutU64(Out, Tile);
		const auto It = Tiles.find(Tile);
		if (It == Tiles.end())
		{
			PutU32(Out, 0);
			Out.push_back(0);
			return true;
		}
		PutU32(Out, uint32_t(It->second.Prints.size()));
		for (const Footprint& F : It->second.Prints) PutPrint(Out, F);
		Out.push_back(It->second.Trample.empty() ? 0 : 1);
		Out.insert(Out.end(), It->second.Trample.begin(), It->second.Trample.end());
		return true;
	}

	bool FootprintStore::ImportTile(const std::vector<uint8_t>& Data)
	{
		if (Data.size() < 17 || Data[0] != 'P' || Data[1] != 'F' || Data[2] != 'T' || Data[3] != '1') return false;
		const MaskTileId Tile = GetU64(Data.data() + 4);
		const uint32_t Count = GetU32(Data.data() + 12);
		const size_t Need = 16 + size_t(Count) * kFootprintWireBytes + 1;
		if (Data.size() < Need) return false;
		const bool bTrample = Data[Need - 1] != 0;
		const size_t TrampleBytes = size_t(kTrampleCellsPerSide) * kTrampleCellsPerSide;
		if (Data.size() != Need + (bTrample ? TrampleBytes : 0)) return false;
		if (Count == 0 && !bTrample)
		{
			Tiles.erase(Tile);
			return true;
		}
		TileData& T = Tiles[Tile];
		T.Prints.clear();
		for (uint32_t I = 0; I < Count; ++I) T.Prints.push_back(GetPrint(Data.data() + 16 + size_t(I) * kFootprintWireBytes));
		T.Trample.clear();
		if (bTrample) T.Trample.assign(Data.begin() + std::ptrdiff_t(Need), Data.end());
		++T.Revision;
		return true;
	}

	void FootprintStore::ReleaseTile(MaskTileId Tile) { Tiles.erase(Tile); }

	uint64_t FootprintStore::TileHash(MaskTileId Tile) const
	{
		const auto It = Tiles.find(Tile);
		if (It == Tiles.end()) return 0;
		std::vector<uint8_t> B;
		ExportTile(Tile, B);
		return HashBytes(kFnvOffset, B.data(), B.size());
	}

	void FootprintStore::SaveState(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		const uint8_t Magic[4] = { 'P', 'F', 'S', '1' };
		Out.insert(Out.end(), Magic, Magic + 4);
		PutU32(Out, uint32_t(Tiles.size()));
		std::vector<uint8_t> One;
		for (const auto& E : Tiles)
		{
			ExportTile(E.first, One);
			PutU32(Out, uint32_t(One.size()));
			Out.insert(Out.end(), One.begin(), One.end());
		}
	}

	bool FootprintStore::LoadState(const std::vector<uint8_t>& Data)
	{
		if (Data.size() < 8 || Data[0] != 'P' || Data[1] != 'F' || Data[2] != 'S' || Data[3] != '1') return false;
		FootprintStore Tmp(P);
		const uint32_t Count = GetU32(Data.data() + 4);
		size_t Pos = 8;
		for (uint32_t I = 0; I < Count; ++I)
		{
			if (Pos + 4 > Data.size()) return false;
			const uint32_t Len = GetU32(Data.data() + Pos);
			Pos += 4;
			if (Pos + Len > Data.size()) return false;
			const std::vector<uint8_t> One(Data.begin() + std::ptrdiff_t(Pos), Data.begin() + std::ptrdiff_t(Pos + Len));
			if (!Tmp.ImportTile(One)) return false;
			Pos += Len;
		}
		if (Pos != Data.size()) return false;
		Tiles.swap(Tmp.Tiles);
		return true;
	}

	uint64_t FootprintStore::StateHash() const
	{
		uint64_t H = HashU64(kFnvOffset, Tiles.size());
		std::vector<uint8_t> B;
		for (const auto& E : Tiles)
		{
			H = HashU64(H, E.first);
			B.clear();
			for (const Footprint& F : E.second.Prints) PutPrint(B, F);
			H = HashU64(H, B.size());
			if (!B.empty()) H = HashBytes(H, B.data(), B.size());
			H = HashU64(H, E.second.Trample.size());
			if (!E.second.Trample.empty()) H = HashBytes(H, E.second.Trample.data(), E.second.Trample.size());
		}
		return H;
	}

	// ---------------------------------------------------------------------------
	// Pas.
	// ---------------------------------------------------------------------------

	void StepTracker::Reset()
	{
		bHasLast = false;
		bWasGrounded = true;
		bHasHeading = false;
		Accum = 0.0;
		bNextLeft = false;
	}

	void StepTracker::Update(const Vec3d& FeetPos, const Vec3d& Up, bool bGrounded, double DtS, uint64_t Seed,
		PlayerId Player, std::vector<StepOut>& Out)
	{
		const V3 U = Normalize(ToV(Up));
		if (!bGrounded)
		{
			bWasGrounded = false;
			bHasLast = false;
			return;
		}
		auto HeadingOrDefault = [&]() -> V3
		{
			if (bHasHeading)
			{
				const V3 H = ToV(Heading);
				const V3 T = Sub(H, Mul(U, Dot(H, U)));
				if (Length(T) > 1e-6) return Normalize(T);
			}
			V3 E = Cross({ 0.0, 0.0, 1.0 }, U);
			if (Length(E) < 1e-6) E = { 1.0, 0.0, 0.0 };
			return Normalize(E);
		};
		if (!bWasGrounded)
		{
			// Réception d'un bond : deux empreintes côte à côte, plus profondes.
			bWasGrounded = true;
			const V3 Fw = HeadingOrDefault();
			const V3 Left = Normalize(Cross(U, Fw));
			for (int K = 0; K < 2; ++K)
			{
				StepOut S;
				const double Side = K == 0 ? SP.FootOffsetM : -SP.FootOffsetM;
				S.Where = ToC(Add(ToV(FeetPos), Mul(Left, Side)));
				S.Forward = ToC(Fw);
				S.DepthM = SP.LandingDepthM;
				S.bLeft = K == 0;
				Out.push_back(S);
				++Steps;
			}
			Last = FeetPos;
			bHasLast = true;
			Accum = 0.0;
			return;
		}
		if (!bHasLast)
		{
			Last = FeetPos;
			bHasLast = true;
			return;
		}
		const V3 D = Sub(ToV(FeetPos), ToV(Last));
		const V3 T = Sub(D, Mul(U, Dot(D, U)));
		const double Len = Length(T);
		Last = FeetPos;
		if (Len > 1e-6)
		{
			Heading = ToC(Mul(T, 1.0 / Len));
			bHasHeading = true;
		}
		const double Speed = DtS > 0.0 ? Len / DtS : 0.0;
		if (Speed < SP.MinSpeedMps) return;
		Accum += Len;
		while (Accum >= SP.StrideM)
		{
			Accum -= SP.StrideM;
			const V3 Fw = HeadingOrDefault();
			const V3 Left = Normalize(Cross(U, Fw));
			StepOut S;
			const double Side = bNextLeft ? SP.FootOffsetM : -SP.FootOffsetM;
			// Le pied se pose là où il était il y a Accum mètres.
			S.Where = ToC(Add(Sub(ToV(FeetPos), Mul(Fw, Accum)), Mul(Left, Side)));
			S.Forward = ToC(Fw);
			PanRng R(PanMix64(Seed ^ PanMix64(kStepSalt ^ (uint64_t(Player) << 32) ^ uint64_t(Steps))));
			double SpeedT = Speed / SP.SpeedForMaxDepthMps;
			if (SpeedT > 1.0) SpeedT = 1.0;
			S.DepthM = SP.DepthMinM + (SP.DepthMaxM - SP.DepthMinM) * SpeedT * (0.7 + 0.3 * R.Uniform01());
			S.bLeft = bNextLeft;
			Out.push_back(S);
			bNextLeft = !bNextLeft;
			++Steps;
		}
	}

	void HeritageTrailEvents(const std::vector<Vec3d>& Polyline, uint64_t Seed, const StepParams& Params,
		std::vector<FootprintEvent>& Out)
	{
		if (Polyline.size() < 2) return;
		double Carry = 0.0;
		uint32_t K = 0;
		for (size_t I = 0; I + 1 < Polyline.size(); ++I)
		{
			const V3 A = ToV(Polyline[I]), B = ToV(Polyline[I + 1]);
			const V3 Seg = Sub(B, A);
			const double L = Length(Seg);
			if (!(L > 0.0)) continue;
			const V3 Up = Normalize(A);
			V3 Fw = Sub(Seg, Mul(Up, Dot(Seg, Up)));
			Fw = Normalize(Fw);
			const V3 Left = Normalize(Cross(Up, Fw));
			double S = Carry;
			while (S < L)
			{
				const bool bLeft = (K & 1u) == 0u;
				const V3 Where = Add(Add(A, Mul(Seg, S / L)), Mul(Left, bLeft ? Params.FootOffsetM : -Params.FootOffsetM));
				PanRng R(PanMix64(Seed ^ PanMix64(kStepSalt + 0x48455249ull + uint64_t(K))));
				const double Depth = 0.015 + 0.015 * R.Uniform01();
				FootprintEvent E;
				double TX, TY;
				const uint8_t Flags = uint8_t(Foot_Heritage | (bLeft ? Foot_Left : Foot_None));
				if (Quantize(ToC(Where), ToC(Fw), Depth, Flags, 0u, E, TX, TY)) Out.push_back(E);
				++K;
				S += Params.StrideM;
			}
			Carry = S - L;
		}
	}

	// ---------------------------------------------------------------------------
	// Poussière soulevée.
	// ---------------------------------------------------------------------------

	DustKick DustKickForStep(double DepthM, double SpeedMps, double Visibility)
	{
		if (Visibility < 0.0) Visibility = 0.0;
		DustKick K;
		double N = (120.0 + 8000.0 * (DepthM > 0.0 ? DepthM : 0.0)) * (1.0 + 1.5 * Visibility);
		if (N < 40.0) N = 40.0;
		if (N > 1200.0) N = 1200.0;
		K.Count = int(N);
		const double S = SpeedMps > 0.0 ? (SpeedMps < 4.0 ? SpeedMps : 4.0) : 0.0;
		K.SpeedMinMps = 0.5 + 0.15 * S;
		K.SpeedMaxMps = K.SpeedMinMps + 0.9;
		K.ElevationRad = 30.0 * DetMath::kDegToRad;
		K.ElevationJitterRad = 2.5 * DetMath::kDegToRad;
		K.AzimuthJitterRad = 12.0 * DetMath::kDegToRad;
		K.SpawnRadiusM = 0.06;
		K.GrainSizeM = 0.004 * (1.0 + Visibility);
		K.GravityMps2 = 1.62;
		K.LifetimeS = 2.0 * K.SpeedMaxMps * DetMath::Sin(K.ElevationRad + K.ElevationJitterRad) / K.GravityMps2 + 0.05;
		return K;
	}

	void SampleDustKick(const DustKick& Kick, uint64_t Seed, std::vector<DustParticle>& Out)
	{
		Out.clear();
		if (Kick.Count <= 0 || !(Kick.GravityMps2 > 0.0)) return;
		PanRng R(PanMix64(Seed ^ kDustSalt));
		Out.reserve(size_t(Kick.Count));
		for (int I = 0; I < Kick.Count; ++I)
		{
			const double UR = R.Uniform01(), UA = R.Uniform01(), US = R.Uniform01(), UE = R.Uniform01(), UZ = R.Uniform01();
			double SA, CA;
			DetMath::SinCos(DetMath::kTwoPi * UA, SA, CA);
			const double Rad = Kick.SpawnRadiusM * DetMath::Sqrt(UR);
			const double Speed = Kick.SpeedMinMps + (Kick.SpeedMaxMps - Kick.SpeedMinMps) * US;
			const double El = Kick.ElevationRad + (2.0 * UE - 1.0) * Kick.ElevationJitterRad;
			const double Az = (2.0 * UZ - 1.0) * Kick.AzimuthJitterRad;
			double SE, CE, SZ, CZ;
			DetMath::SinCos(El, SE, CE);
			DetMath::SinCos(Az, SZ, CZ);
			DustParticle Pp;
			const double Z0 = 0.005;
			Pp.Pos[0] = float(0.12 + Rad * CA);
			Pp.Pos[1] = float(Rad * SA);
			Pp.Pos[2] = float(Z0);
			const double VZ = Speed * SE;
			Pp.Vel[0] = float(Speed * CE * CZ);
			Pp.Vel[1] = float(Speed * CE * SZ);
			Pp.Vel[2] = float(VZ);
			Pp.SizeM = float(Kick.GrainSizeM);
			Pp.LandS = float((VZ + DetMath::Sqrt(VZ * VZ + 2.0 * Kick.GravityMps2 * Z0)) / Kick.GravityMps2);
			Out.push_back(Pp);
		}
	}
}

PAN_FP_STRICT_END
