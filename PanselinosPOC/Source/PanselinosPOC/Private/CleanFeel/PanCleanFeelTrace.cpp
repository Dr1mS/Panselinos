// Pansélinos - Ressenti du nettoyage : couche des sillons, prédiction locale,
// fenêtre lue par le shader du creusé. Voir Public/CleanFeel/PanCleanFeel.h.
//
// Cosmétique : rien ici n'entre dans une empreinte ni ne part sur le réseau.
// Les tuiles sont celles du masque (lot E0-1) : même repère, même projection
// centrale (CleanlinessAuthority::WorldToTexel), donc les sillons tombent
// exactement sur le creusé.
#include "CleanFeel/PanCleanFeel.h"

#include "Cleanliness/PanCleanliness.h"
#include "Contracts/PanHeritage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <unordered_map>

namespace Pan::CleanFeel
{
	using Pan::Cleanliness::CleanlinessAuthority;
	using Pan::Cleanliness::kTexelsPerSide;
	using Pan::Cleanliness::kTexelSizeMm;

	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr size_t kTileTexels = size_t(kTexelsPerSide) * kTexelsPerSide;

		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }

		struct TraceTile
		{
			MaskTileFrame Frame;
			Vec3d CenterM;
			std::vector<uint16_t> Texels;   // kTileTexels, alloué au premier tracé
			uint32_t Revision = 0;
			uint64_t LastTouch = 0;
			Pan::Cleanliness::TileChangeLog Changes;
			int32_t X0 = int32_t(kTexelsPerSide), Y0 = int32_t(kTexelsPerSide), X1 = -1, Y1 = -1;  // boîte des texels écrits
		};

		struct TouchedTexel
		{
			MaskTileId Tile = 0;
			uint32_t Index = 0;
		};

		struct Pending
		{
			int64_t TimeMs = 0;
			std::vector<TouchedTexel> Touched;
		};

		/** Texel d'un point (fractionnaire) par projection centrale, comme le masque. */
		bool ToTexel(const MaskTileFrame& F, const Vec3d& P, double& X, double& Y)
		{
			return CleanlinessAuthority::WorldToTexel(F, P, X, Y);
		}
	}

	uint8_t QuantizeDirection(double DX, double DY)
	{
		if (!(DX * DX + DY * DY > 1e-18)) return 0;
		double A = std::atan2(DY, DX);  // -π .. π
		if (A < 0.0) A += 2.0 * kPi;
		const int V = int(std::lround(A * 256.0 / (2.0 * kPi))) & 255;
		return static_cast<uint8_t>(V);
	}

	struct TraceLayer::Impl
	{
		TraceConfig Config;
		std::map<MaskTileId, TraceTile> Tiles;
		std::unordered_map<uint64_t, Pending> PendingStrokes;
		std::map<MaskTileId, MaskTileFrame> FrameCache;
		uint64_t TouchCounter = 0;
		uint32_t RevisionCounter = 0;
		TraceStats Stats;

		// Tuiles candidates autour du dernier passage (évite 25 recherches à chaque passage).
		Vec3d CandidateCenter{ 0.0, 0.0, 0.0 };
		std::vector<MaskTileId> Candidates;
		std::vector<uint8_t> MaskScratch;

		// Brouillon (passage en cours de la tête, pas encore envoyé).
		Pending Draft;
		bool bHasDraft = false;
		CleanStroke DraftStroke;

		explicit Impl(const TraceConfig& In) : Config(In) {}

		void ClearDraft()
		{
			if (!bHasDraft) return;
			Unpredict(Draft);
			Draft.Touched.clear();
			bHasDraft = false;
		}

		const MaskTileFrame* FrameOf(MaskTileId Id)
		{
			auto It = FrameCache.find(Id);
			if (It == FrameCache.end())
			{
				MaskTileFrame F;
				if (!CleanlinessAuthority::ComputeTileFrame(Id, F)) return nullptr;
				if (FrameCache.size() > 256) FrameCache.clear();
				It = FrameCache.emplace(Id, F).first;
			}
			return &It->second;
		}

		void RefreshCandidates(const Vec3d& Mid)
		{
			if (!Candidates.empty() && Pan::Contracts::DistanceM(Mid, CandidateCenter) < 2.0) return;
			CandidateCenter = Mid;
			Candidates.clear();
			Vec3d E, N, U;
			Pan::Contracts::LocalFrameAt(Mid, E, N, U);
			std::set<MaskTileId> Seen;
			// Un carré de tuile (30,72 m) dépasse sa cellule (~21 m) de ~5 m : toute
			// tuile dont le carré couvre un point à 2 m de Mid a sa cellule à moins
			// de ~18 m, donc l'un de ces points d'échantillonnage (pas de 6 m) dedans.
			for (int GY = -3; GY <= 3; ++GY)
			{
				for (int GX = -3; GX <= 3; ++GX)
				{
					const Vec3d Sample = Add(Mid, Add(Scale(E, 6.0 * GX), Scale(N, 6.0 * GY)));
					const MaskTileId Id = CleanlinessAuthority::TileIdAt(Sample);
					if (Seen.insert(Id).second) Candidates.push_back(Id);
				}
			}
		}

		TraceTile& TileFor(MaskTileId Id, const MaskTileFrame& F)
		{
			auto It = Tiles.find(Id);
			if (It == Tiles.end())
			{
				// Budget : on oublie la tuile la moins récemment touchée.
				while (Tiles.size() >= std::max<size_t>(Config.MaxTiles, 1))
				{
					auto Oldest = Tiles.begin();
					for (auto J = Tiles.begin(); J != Tiles.end(); ++J)
					{
						if (J->second.LastTouch < Oldest->second.LastTouch) Oldest = J;
					}
					Tiles.erase(Oldest);
				}
				TraceTile T;
				T.Frame = F;
				const double Half = 0.5 * F.TexelSizeM * double(F.TexelsPerSide);
				T.CenterM = Add(F.Origin, Add(Scale(F.East, Half), Scale(F.North, Half)));
				T.Texels.assign(kTileTexels, uint16_t(0));
				T.Changes.Reset(RevisionCounter);
				It = Tiles.emplace(Id, std::move(T)).first;
			}
			return It->second;
		}

		/** Parcourt les texels sous l'empreinte (capsule de demi-largeur au moins
		 *  un demi-texel, pour que la brosse de 2 cm laisse un trait continu). */
		template <typename FuncT>
		void ForEachTexel(const CleanStroke& S, FuncT&& Func)
		{
			const Vec3d Mid = Scale(Add(S.From, S.To), 0.5);
			RefreshCandidates(Mid);
			const double HalfTex = std::max(0.5, double(S.WidthMm) / double(kTexelSizeMm) * 0.5);
			for (const MaskTileId Id : Candidates)
			{
				const MaskTileFrame* F = FrameOf(Id);
				if (!F) continue;
				double X0, Y0, X1, Y1;
				if (!ToTexel(*F, S.From, X0, Y0) || !ToTexel(*F, S.To, X1, Y1)) continue;
				const double N = double(kTexelsPerSide);
				const double MinX = std::min(X0, X1) - HalfTex, MaxX = std::max(X0, X1) + HalfTex;
				const double MinY = std::min(Y0, Y1) - HalfTex, MaxY = std::max(Y0, Y1) + HalfTex;
				if (MaxX < 0.0 || MaxY < 0.0 || MinX >= N || MinY >= N) continue;
				const int IX0 = std::max(0, int(std::floor(MinX))), IX1 = std::min(int(kTexelsPerSide) - 1, int(std::floor(MaxX)));
				const int IY0 = std::max(0, int(std::floor(MinY))), IY1 = std::min(int(kTexelsPerSide) - 1, int(std::floor(MaxY)));
				const double DX = X1 - X0, DY = Y1 - Y0;
				const double L2 = DX * DX + DY * DY;
				const uint8_t Dir = QuantizeDirection(DX, DY);
				const double R2 = HalfTex * HalfTex;
				for (int Y = IY0; Y <= IY1; ++Y)
				{
					for (int X = IX0; X <= IX1; ++X)
					{
						const double CX = X + 0.5 - X0, CY = Y + 0.5 - Y0;
						double T = L2 > 0.0 ? (CX * DX + CY * DY) / L2 : 0.0;
						T = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
						const double EX = CX - T * DX, EY = CY - T * DY;
						if (EX * EX + EY * EY > R2) continue;
						Func(Id, *F, uint32_t(Y) * kTexelsPerSide + uint32_t(X), X, Y, Dir);
					}
				}
			}
		}

		/** Texels changés par l'opération en cours, par tuile. */
		std::map<MaskTileId, std::array<int32_t, 4>> Changed;

		void Note(MaskTileId Id, int X, int Y)
		{
			auto It = Changed.find(Id);
			if (It == Changed.end()) { Changed.emplace(Id, std::array<int32_t, 4>{ X, Y, X, Y }); return; }
			auto& B = It->second;
			B[0] = std::min(B[0], int32_t(X)); B[1] = std::min(B[1], int32_t(Y));
			B[2] = std::max(B[2], int32_t(X)); B[3] = std::max(B[3], int32_t(Y));
		}

		void Commit()
		{
			for (const auto& E : Changed)
			{
				auto It = Tiles.find(E.first);
				if (It == Tiles.end()) continue;
				It->second.Revision = ++RevisionCounter;
				It->second.Changes.Add(It->second.Revision, E.second[0], E.second[1], E.second[2], E.second[3]);
			}
			Changed.clear();
		}

		void Touch(TraceTile& T, int X, int Y)
		{
			T.X0 = std::min(T.X0, X); T.X1 = std::max(T.X1, X);
			T.Y0 = std::min(T.Y0, Y); T.Y1 = std::max(T.Y1, Y);
		}

		void Unpredict(const Pending& Pend)
		{
			Commit();
			for (const TouchedTexel& T : Pend.Touched)
			{
				auto It = Tiles.find(T.Tile);
				if (It == Tiles.end()) continue;
				uint16_t& V = It->second.Texels[T.Index];
				const int Count = TracePending(V);
				if (Count <= 0) continue;
				const int Left = Count - 1;
				if (Left == 0 && !TraceIsConfirmed(V)) V = 0;  // seule une prédiction était passée là
				else V = static_cast<uint16_t>((unsigned(V) & ~unsigned(kTracePendingMask | kTracePredicted)) | (unsigned(Left) << kTracePendingShift) | (Left > 0 ? unsigned(kTracePredicted) : 0u));
				Note(T.Tile, int(T.Index % kTexelsPerSide), int(T.Index / kTexelsPerSide));
			}
			Commit();
		}
	};

	TraceLayer::TraceLayer(const TraceConfig& InConfig) : P(new Impl(InConfig)) {}
	TraceLayer::~TraceLayer() = default;

	int TraceLayer::QuartersPerPass(ToolId Tool) const
	{
		const int V = int(Tool);
		if (V < 1 || V > 4) return 4;
		return std::clamp<int>(P->Config.QuartersPerPass[V], 1, 4);
	}

	StampResult TraceLayer::StampPredicted(const CleanStroke& Stroke, int64_t NowMs, const CleanlinessAuthority* Mask)
	{
		// Le vrai passage remplace le brouillon (qui couvrait le même chemin).
		if (Stroke.Id.Seq != 0) P->ClearDraft();
		StampResult R;
		Pending Pend;
		Pend.TimeMs = NowMs;
		const MaskTileId Owner = CleanlinessAuthority::TileIdAt(Scale(Add(Stroke.From, Stroke.To), 0.5));
		// Masque de la tuile propriétaire, pour savoir ce qui était déjà propre (son).
		bool bHaveMask = false;
		if (Mask && Mask->IsTileLoaded(Owner))
		{
			P->MaskScratch.resize(kTileTexels * 2);
			bHaveMask = Mask->CopyRemovalTexels(Owner, 0, 0, kTexelsPerSide, kTexelsPerSide, P->MaskScratch.data());
		}
		const uint16_t Tool = static_cast<uint16_t>(uint16_t(Stroke.Tool) & kTraceToolMask);
		P->ForEachTexel(Stroke, [&](MaskTileId Id, const MaskTileFrame& F, uint32_t Index, int X, int Y, uint8_t Dir)
		{
			TraceTile& T = P->TileFor(Id, F);
			uint16_t& V = T.Texels[Index];
			if (Id == Owner)
			{
				++R.Texels;
				bool bClean = TraceIsConfirmed(V) && QuartersPerPass(TraceTool(V)) >= 4;
				if (bHaveMask) bClean = P->MaskScratch[2 * Index + 1] == 255;  // couche entière déjà enlevée
				else if (TraceIsPredicted(V)) bClean = TracePending(V) * QuartersPerPass(Stroke.Tool) >= 4;
				if (!bClean) ++R.DirtyTexels;
			}
			const int Count = std::min(7, TracePending(V) + 1);
			V = static_cast<uint16_t>((unsigned(Dir) << 8) | Tool | kTracePredicted | (unsigned(Count) << kTracePendingShift) | (unsigned(V) & kTraceConfirmed));
			P->Touch(T, X, Y);
			T.LastTouch = ++P->TouchCounter;
			Pend.Touched.push_back(TouchedTexel{ Id, Index });
			P->Note(Id, X, Y);
		});
		P->Commit();
		if (!Pend.Touched.empty())
		{
			// Un même identifiant renvoyé : on remplace l'ancienne prédiction.
			auto Old = P->PendingStrokes.find(Stroke.Id.Key());
			if (Old != P->PendingStrokes.end()) P->Unpredict(Old->second);
			P->PendingStrokes[Stroke.Id.Key()] = std::move(Pend);
		}
		++P->Stats.Stamped;
		return R;
	}

	void TraceLayer::StampConfirmed(const CleanStroke& Stroke)
	{
		auto PIt = P->PendingStrokes.find(Stroke.Id.Key());
		if (PIt != P->PendingStrokes.end())
		{
			P->Unpredict(PIt->second);
			P->PendingStrokes.erase(PIt);
		}
		const uint16_t Tool = static_cast<uint16_t>(uint16_t(Stroke.Tool) & kTraceToolMask);
		P->ForEachTexel(Stroke, [&](MaskTileId Id, const MaskTileFrame& F, uint32_t Index, int X, int Y, uint8_t Dir)
		{
			TraceTile& T = P->TileFor(Id, F);
			uint16_t& V = T.Texels[Index];
			// Les prédictions encore en vol (autres passages) restent comptées.
			V = static_cast<uint16_t>((unsigned(Dir) << 8) | Tool | kTraceConfirmed | (unsigned(V) & (kTracePendingMask | kTracePredicted)));
			P->Touch(T, X, Y);
			T.LastTouch = ++P->TouchCounter;
			P->Note(Id, X, Y);
		});
		P->Commit();
		++P->Stats.Stamped;
	}

	void TraceLayer::SetDraft(const CleanStroke* Stroke)
	{
		if (Stroke && P->bHasDraft)
		{
			const CleanStroke& D = P->DraftStroke;
			if (D.Tool == Stroke->Tool && D.WidthMm == Stroke->WidthMm
				&& D.From.X == Stroke->From.X && D.From.Y == Stroke->From.Y && D.From.Z == Stroke->From.Z
				&& D.To.X == Stroke->To.X && D.To.Y == Stroke->To.Y && D.To.Z == Stroke->To.Z) return;  // rien n'a bougé
		}
		P->ClearDraft();
		if (!Stroke) return;
		CleanStroke S = *Stroke;
		S.Id.Seq = 0;
		const uint64_t Stamped = P->Stats.Stamped;
		StampPredicted(S, 0, nullptr);
		P->Stats.Stamped = Stamped;
		auto It = P->PendingStrokes.find(S.Id.Key());
		if (It == P->PendingStrokes.end()) return;
		P->Draft = std::move(It->second);
		P->PendingStrokes.erase(It);
		P->bHasDraft = true;
		P->DraftStroke = S;
	}

	void TraceLayer::Reject(CommandId Stroke)
	{
		auto It = P->PendingStrokes.find(Stroke.Key());
		if (It == P->PendingStrokes.end()) return;
		P->Unpredict(It->second);
		P->PendingStrokes.erase(It);
		++P->Stats.Rejected;
	}

	void TraceLayer::Expire(int64_t NowMs)
	{
		for (auto It = P->PendingStrokes.begin(); It != P->PendingStrokes.end();)
		{
			if (NowMs - It->second.TimeMs > int64_t(P->Config.PredictionTimeoutMs))
			{
				P->Unpredict(It->second);
				It = P->PendingStrokes.erase(It);
				++P->Stats.Expired;
			}
			else
			{
				++It;
			}
		}
	}

	void TraceLayer::Clear()
	{
		P->Tiles.clear();
		P->PendingStrokes.clear();
		P->Draft.Touched.clear();
		P->bHasDraft = false;
		P->Candidates.clear();
	}

	uint16_t TraceLayer::TexelAt(MaskTileId Tile, uint32_t X, uint32_t Y) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end() || X >= kTexelsPerSide || Y >= kTexelsPerSide) return 0;
		return It->second.Texels[size_t(Y) * kTexelsPerSide + X];
	}

	bool TraceLayer::TileChangedSince(MaskTileId Tile, uint32_t Since, int32_t& X0, int32_t& Y0, int32_t& X1, int32_t& Y1) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end()) return false;
		return It->second.Changes.Since(Since, X0, Y0, X1, Y1);
	}

	uint32_t TraceLayer::TileRevision(MaskTileId Tile) const
	{
		const auto It = P->Tiles.find(Tile);
		return It == P->Tiles.end() ? 0u : It->second.Revision;
	}

	void TraceLayer::TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const
	{
		Out.clear();
		for (const auto& Entry : P->Tiles)
		{
			if (Pan::Contracts::DistanceM(Where, Entry.second.CenterM) <= RadiusM + 22.0) Out.push_back(Entry.first);
		}
	}

	bool TraceLayer::GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end()) return false;
		Out = It->second.Frame;
		return true;
	}

	bool TraceLayer::CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint16_t* Out) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end() || !Out || uint64_t(X0) + W > kTexelsPerSide || uint64_t(Y0) + H > kTexelsPerSide) return false;
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			const uint16_t* Src = It->second.Texels.data() + size_t(Y0 + Y) * kTexelsPerSide + X0;
			std::copy(Src, Src + W, Out + size_t(Y) * W);
		}
		return true;
	}

	TraceStats TraceLayer::GetStats() const
	{
		TraceStats S = P->Stats;
		S.Tiles = P->Tiles.size();
		S.Bytes = P->Tiles.size() * kTileTexels * sizeof(uint16_t);
		S.PendingStrokes = P->PendingStrokes.size();
		return S;
	}

	// ------------------------------------------------------------------------
	// Fenêtre RGBA8.
	// ------------------------------------------------------------------------

	namespace
	{
		/** Fenêtre (I, J en texels depuis le coin) -> tuile (X, Y en texels) : affine,
		 *  calée sur la projection centrale en trois points (comme E0-2). */
		struct Affine
		{
			double X00 = 0, Y00 = 0, Ax = 0, Bx = 0, Ay = 0, By = 0, Det = 0;

			bool Build(const MaskTileFrame& F, const WindowFrame& W)
			{
				const double R = W.SizeM / double(W.Texels);
				auto Ground = [&](double I, double J) { return Add(W.Origin, Add(Scale(W.East, I * R), Scale(W.North, J * R))); };
				double X10, Y10, X01, Y01;
				if (!CleanlinessAuthority::WorldToTexel(F, Ground(0, 0), X00, Y00)
					|| !CleanlinessAuthority::WorldToTexel(F, Ground(W.Texels, 0), X10, Y10)
					|| !CleanlinessAuthority::WorldToTexel(F, Ground(0, W.Texels), X01, Y01)) return false;
				Ax = (X10 - X00) / W.Texels; Bx = (X01 - X00) / W.Texels;
				Ay = (Y10 - Y00) / W.Texels; By = (Y01 - Y00) / W.Texels;
				Det = Ax * By - Bx * Ay;
				return std::fabs(Det) > 1e-12;
			}

			/** Rectangle de la fenêtre couvert par la boîte [X0, X1] × [Y0, Y1] de la tuile. */
			void WindowBox(int TX0, int TY0, int TX1, int TY1, int N, int& I0, int& I1, int& J0, int& J1) const
			{
				double IMin = 1e30, IMax = -1e30, JMin = 1e30, JMax = -1e30;
				const double Cx[2] = { double(TX0), double(TX1 + 1) }, Cy[2] = { double(TY0), double(TY1 + 1) };
				for (const double X : Cx)
				{
					for (const double Y : Cy)
					{
						const double Dx = X - X00, Dy = Y - Y00;
						const double I = (Dx * By - Dy * Bx) / Det, J = (Ax * Dy - Ay * Dx) / Det;
						IMin = std::min(IMin, I); IMax = std::max(IMax, I);
						JMin = std::min(JMin, J); JMax = std::max(JMax, J);
					}
				}
				I0 = std::clamp(int(std::floor(IMin)) - 2, 0, N); I1 = std::clamp(int(std::ceil(IMax)) + 2, 0, N);
				J0 = std::clamp(int(std::floor(JMin)) - 2, 0, N); J1 = std::clamp(int(std::ceil(JMax)) + 2, 0, N);
			}
		};
	}

	namespace
	{
		struct WinRect
		{
			int I0 = 0, J0 = 0, I1 = 0, J1 = 0;
			bool Empty() const { return I0 >= I1 || J0 >= J1; }
			void Add(const WinRect& O)
			{
				if (O.Empty()) return;
				if (Empty()) { *this = O; return; }
				I0 = std::min(I0, O.I0); J0 = std::min(J0, O.J0);
				I1 = std::max(I1, O.I1); J1 = std::max(J1, O.J1);
			}
			WinRect Intersect(const WinRect& O) const
			{
				WinRect R{ std::max(I0, O.I0), std::max(J0, O.J0), std::min(I1, O.I1), std::min(J1, O.J1) };
				if (R.Empty()) R = WinRect{};
				return R;
			}
			WinRect Grow(int D, int N) const
			{
				if (Empty()) return *this;
				return WinRect{ std::max(0, I0 - D), std::max(0, J0 - D), std::min(N, I1 + D), std::min(N, J1 + D) };
			}
		};

		WinRect BoxOf(const Affine& A, int X0, int Y0, int X1, int Y1, int N)
		{
			WinRect R;
			if (X1 < X0 || Y1 < Y0) return R;
			A.WindowBox(X0, Y0, X1, Y1, N, R.I0, R.I1, R.J0, R.J1);
			if (R.Empty()) R = WinRect{};
			return R;
		}

		struct CachedMaskTile
		{
			uint32_t Revision = 0;
			MaskTileFrame Frame;
			std::vector<uint8_t> Removal;  // 2 octets par texel (CopyRemovalTexels), vide si rien
			int X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;
			WinRect Win;                   // rectangle de la fenêtre touché par cette tuile
			bool bSeen = false;
		};

		struct CachedTraceTile
		{
			uint32_t Revision = 0;
			MaskTileFrame Frame;
			std::vector<uint16_t> Texels;
			int X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;
			WinRect Win;
			bool bSeen = false;
		};

		bool SameFrame(const WindowFrame& A, const WindowFrame& B)
		{
			return A.Texels == B.Texels && A.SizeM == B.SizeM
				&& A.Origin.X == B.Origin.X && A.Origin.Y == B.Origin.Y && A.Origin.Z == B.Origin.Z
				&& A.East.X == B.East.X && A.East.Y == B.East.Y && A.East.Z == B.East.Z
				&& A.North.X == B.North.X && A.North.Y == B.North.Y && A.North.Z == B.North.Z;
		}

		/** Boîte des texels qui diffèrent entre Old (vide = tout à zéro) et New. */
		template <typename T>
		void DiffBox(const std::vector<T>& Old, const std::vector<T>& New, int Stride, int& X0, int& Y0, int& X1, int& Y1)
		{
			const int TS = int(kTexelsPerSide);
			X0 = TS; Y0 = TS; X1 = -1; Y1 = -1;
			for (int Y = 0; Y < TS; ++Y)
			{
				const size_t Row = size_t(Y) * size_t(TS) * size_t(Stride);
				for (int X = 0; X < TS; ++X)
				{
					bool bDiff = false;
					for (int C = 0; C < Stride; ++C)
					{
						const size_t K = Row + size_t(X) * size_t(Stride) + size_t(C);
						const T O = Old.empty() ? T(0) : Old[K];
						if (O != New[K]) { bDiff = true; break; }
					}
					if (bDiff)
					{
						X0 = std::min(X0, X); X1 = std::max(X1, X);
						Y0 = std::min(Y0, Y); Y1 = std::max(Y1, Y);
					}
				}
			}
		}
	}

	struct FeelWindow::Impl
	{
		std::map<MaskTileId, CachedMaskTile> MaskTiles;
		std::map<MaskTileId, CachedTraceTile> TraceTiles;
		std::vector<uint8_t> Depth0;      // profondeur avant l'extension d'un texel (N²)
		std::vector<uint8_t> NewRemoval;
		std::vector<uint16_t> NewTexels;
		WindowFrame Last;
		bool bHaveLast = false;
		WindowStats Totals;
	};

	FeelWindow::FeelWindow() : P(new Impl()) {}
	FeelWindow::~FeelWindow() = default;

	WindowStats FeelWindow::Fill(const CleanlinessAuthority* Mask, const TraceLayer* Traces, const WindowFrame& W, std::vector<uint8_t>& Out)
	{
		const int N = int(W.Texels);
		const size_t Total = size_t(N) * size_t(N) * 4;
		const int TS = int(kTexelsPerSide);
		const WinRect All{ 0, 0, N, N };
		DirtyI0 = DirtyJ0 = DirtyI1 = DirtyJ1 = 0;
		if (N <= 0 || !(W.SizeM > 0.0)) { Out.clear(); BoxI0 = BoxJ0 = BoxI1 = BoxJ1 = 0; return WindowStats{}; }

		// Tout refaire si la fenêtre a bougé (recentrage) ; sinon seulement ce
		// qui a changé dans les tuiles depuis l'appel précédent.
		const bool bFull = Out.size() != Total || P->Depth0.size() != size_t(N) * size_t(N) || !P->bHaveLast || !SameFrame(P->Last, W);
		if (bFull)
		{
			// Premier appel (ou autre taille) : Out peut venir d'ailleurs, on efface tout.
			if (Out.size() != Total || !P->bHaveLast) Out.assign(Total, uint8_t(0));
			if (P->Depth0.size() != size_t(N) * size_t(N) || !P->bHaveLast) P->Depth0.assign(size_t(N) * size_t(N), uint8_t(0));
			const WinRect Old = WinRect{ BoxI0, BoxJ0, BoxI1, BoxJ1 }.Intersect(All);
			for (int J = Old.J0; J < Old.J1; ++J)
			{
				std::fill(Out.begin() + std::ptrdiff_t((size_t(J) * size_t(N) + size_t(Old.I0)) * 4), Out.begin() + std::ptrdiff_t((size_t(J) * size_t(N) + size_t(Old.I1)) * 4), uint8_t(0));
				std::fill(P->Depth0.begin() + std::ptrdiff_t(size_t(J) * size_t(N) + size_t(Old.I0)), P->Depth0.begin() + std::ptrdiff_t(size_t(J) * size_t(N) + size_t(Old.I1)), uint8_t(0));
			}
			P->Totals = WindowStats{};
			P->Last = W;
			P->bHaveLast = true;
		}
		const Vec3d Center = Add(W.Origin, Add(Scale(W.East, 0.5 * W.SizeM), Scale(W.North, 0.5 * W.SizeM)));
		WinRect Dirty;
		WinRect Box;
		uint32_t MaskTilesWithContent = 0;

		// 1. Tuiles du masque : relire celles dont la révision a changé.
		if (Mask)
		{
			std::vector<MaskTileId> Tiles;
			Mask->TilesNear(Center, W.SizeM * 0.75, Tiles);
			for (auto& E : P->MaskTiles) E.second.bSeen = false;
			for (const MaskTileId Tile : Tiles)
			{
				CachedMaskTile& C = P->MaskTiles[Tile];
				C.bSeen = true;
				const uint32_t Rev = Mask->TileRevision(Tile);
				int DX0 = TS, DY0 = TS, DX1 = -1, DY1 = -1;
				const bool bChanged = C.Revision != Rev || C.Frame.TexelsPerSide == 0;
				int32_t CX0 = 0, CY0 = 0, CX1 = -1, CY1 = -1;
				const bool bPart = bChanged && C.Frame.TexelsPerSide != 0 && Mask->TileChangedSince(Tile, C.Revision, CX0, CY0, CX1, CY1);
				if (bPart)
				{
					// Seulement le rectangle changé depuis la dernière lecture.
					C.Revision = Rev;
					if (CX1 >= CX0 && CY1 >= CY0)
					{
						const uint32_t RW = uint32_t(CX1 - CX0 + 1), RH = uint32_t(CY1 - CY0 + 1);
						P->NewRemoval.resize(size_t(RW) * RH * 2);
						if (Mask->CopyRemovalTexels(Tile, uint32_t(CX0), uint32_t(CY0), RW, RH, P->NewRemoval.data()))
						{
							if (C.Removal.empty()) C.Removal.assign(kTileTexels * 2, uint8_t(0));
							for (uint32_t Y = 0; Y < RH; ++Y)
							{
								uint8_t* Dst = C.Removal.data() + (size_t(CY0 + int32_t(Y)) * TS + size_t(CX0)) * 2;
								const uint8_t* Src = P->NewRemoval.data() + size_t(Y) * RW * 2;
								for (uint32_t X = 0; X < RW; ++X)
								{
									if (Dst[2 * X] == Src[2 * X] && Dst[2 * X + 1] == Src[2 * X + 1]) continue;
									Dst[2 * X] = Src[2 * X]; Dst[2 * X + 1] = Src[2 * X + 1];
									const int XX = CX0 + int(X), YY = CY0 + int(Y);
									DX0 = std::min(DX0, XX); DX1 = std::max(DX1, XX); DY0 = std::min(DY0, YY); DY1 = std::max(DY1, YY);
									if (Src[2 * X]) { C.X0 = std::min(C.X0, XX); C.X1 = std::max(C.X1, XX); C.Y0 = std::min(C.Y0, YY); C.Y1 = std::max(C.Y1, YY); }
								}
							}
						}
					}
				}
				else if (bChanged)
				{
					C.Revision = Rev;
					if (!Mask->GetTileFrame(Tile, C.Frame)) { C.Removal.clear(); C.X1 = -1; continue; }
					P->NewRemoval.resize(kTileTexels * 2);
					if (!Mask->CopyRemovalTexels(Tile, 0, 0, kTexelsPerSide, kTexelsPerSide, P->NewRemoval.data())) P->NewRemoval.assign(kTileTexels * 2, uint8_t(0));
					DiffBox(C.Removal, P->NewRemoval, 2, DX0, DY0, DX1, DY1);
					C.X0 = TS; C.Y0 = TS; C.X1 = -1; C.Y1 = -1;
					for (int Y = 0; Y < TS; ++Y)
					{
						const uint8_t* Row = P->NewRemoval.data() + size_t(Y) * TS * 2;
						for (int X = 0; X < TS; ++X)
						{
							if (Row[2 * X])
							{
								C.X0 = std::min(C.X0, X); C.X1 = std::max(C.X1, X);
								C.Y0 = std::min(C.Y0, Y); C.Y1 = std::max(C.Y1, Y);
							}
						}
					}
					if (C.X1 < 0) { C.Removal.clear(); C.Removal.shrink_to_fit(); }
					else C.Removal.swap(P->NewRemoval);
				}
				Affine A;
				if (!A.Build(C.Frame, W)) { Dirty.Add(C.Win); C.Win = WinRect{}; continue; }
				if (bChanged) Dirty.Add(BoxOf(A, DX0 - 1, DY0 - 1, DX1 + 1, DY1 + 1, N));
				C.Win = C.X1 < 0 ? WinRect{} : BoxOf(A, C.X0, C.Y0, C.X1, C.Y1, N);
				if (!C.Win.Empty()) ++MaskTilesWithContent;
				Box.Add(C.Win);
			}
			for (auto It = P->MaskTiles.begin(); It != P->MaskTiles.end();)
			{
				if (It->second.bSeen) { ++It; continue; }
				Dirty.Add(It->second.Win);
				It = P->MaskTiles.erase(It);
			}
		}
		else
		{
			for (auto& E : P->MaskTiles) Dirty.Add(E.second.Win);
			P->MaskTiles.clear();
		}

		// 2. Tuiles des traces.
		if (Traces)
		{
			std::vector<MaskTileId> Tiles;
			Traces->TilesNear(Center, W.SizeM * 0.75, Tiles);
			for (auto& E : P->TraceTiles) E.second.bSeen = false;
			for (const MaskTileId Tile : Tiles)
			{
				CachedTraceTile& C = P->TraceTiles[Tile];
				C.bSeen = true;
				const uint32_t Rev = Traces->TileRevision(Tile);
				int DX0 = TS, DY0 = TS, DX1 = -1, DY1 = -1;
				const bool bChanged = C.Revision != Rev || C.Frame.TexelsPerSide == 0;
				int32_t CX0 = 0, CY0 = 0, CX1 = -1, CY1 = -1;
				const bool bPart = bChanged && C.Frame.TexelsPerSide != 0 && Traces->TileChangedSince(Tile, C.Revision, CX0, CY0, CX1, CY1);
				if (bPart)
				{
					// Seulement le rectangle changé (le brouillon de la tête : quelques texels par trame).
					C.Revision = Rev;
					if (CX1 >= CX0 && CY1 >= CY0)
					{
						const uint32_t RW = uint32_t(CX1 - CX0 + 1), RH = uint32_t(CY1 - CY0 + 1);
						P->NewTexels.resize(size_t(RW) * RH);
						if (Traces->CopyTexels(Tile, uint32_t(CX0), uint32_t(CY0), RW, RH, P->NewTexels.data()))
						{
							if (C.Texels.empty()) C.Texels.assign(kTileTexels, uint16_t(0));
							for (uint32_t Y = 0; Y < RH; ++Y)
							{
								uint16_t* Dst = C.Texels.data() + size_t(CY0 + int32_t(Y)) * TS + size_t(CX0);
								const uint16_t* Src = P->NewTexels.data() + size_t(Y) * RW;
								for (uint32_t X = 0; X < RW; ++X)
								{
									if (Dst[X] == Src[X]) continue;
									Dst[X] = Src[X];
									const int XX = CX0 + int(X), YY = CY0 + int(Y);
									DX0 = std::min(DX0, XX); DX1 = std::max(DX1, XX); DY0 = std::min(DY0, YY); DY1 = std::max(DY1, YY);
									if (Src[X]) { C.X0 = std::min(C.X0, XX); C.X1 = std::max(C.X1, XX); C.Y0 = std::min(C.Y0, YY); C.Y1 = std::max(C.Y1, YY); }
								}
							}
						}
					}
				}
				else if (bChanged)
				{
					C.Revision = Rev;
					if (!Traces->GetTileFrame(Tile, C.Frame)) { C.Texels.clear(); C.X1 = -1; continue; }
					P->NewTexels.resize(kTileTexels);
					if (!Traces->CopyTexels(Tile, 0, 0, kTexelsPerSide, kTexelsPerSide, P->NewTexels.data())) P->NewTexels.assign(kTileTexels, uint16_t(0));
					DiffBox(C.Texels, P->NewTexels, 1, DX0, DY0, DX1, DY1);
					C.X0 = TS; C.Y0 = TS; C.X1 = -1; C.Y1 = -1;
					for (int Y = 0; Y < TS; ++Y)
					{
						for (int X = 0; X < TS; ++X)
						{
							if (P->NewTexels[size_t(Y) * TS + size_t(X)])
							{
								C.X0 = std::min(C.X0, X); C.X1 = std::max(C.X1, X);
								C.Y0 = std::min(C.Y0, Y); C.Y1 = std::max(C.Y1, Y);
							}
						}
					}
					if (C.X1 < 0) { C.Texels.clear(); C.Texels.shrink_to_fit(); }
					else C.Texels.swap(P->NewTexels);
				}
				Affine A;
				if (!A.Build(C.Frame, W)) { Dirty.Add(C.Win); C.Win = WinRect{}; continue; }
				if (bChanged) Dirty.Add(BoxOf(A, DX0 - 1, DY0 - 1, DX1 + 1, DY1 + 1, N));
				C.Win = C.X1 < 0 ? WinRect{} : BoxOf(A, C.X0, C.Y0, C.X1, C.Y1, N);
				Box.Add(C.Win);
			}
			for (auto It = P->TraceTiles.begin(); It != P->TraceTiles.end();)
			{
				if (It->second.bSeen) { ++It; continue; }
				Dirty.Add(It->second.Win);
				It = P->TraceTiles.erase(It);
			}
		}
		else
		{
			for (auto& E : P->TraceTiles) Dirty.Add(E.second.Win);
			P->TraceTiles.clear();
		}

		if (bFull) Dirty = Box;
		Dirty = Dirty.Intersect(All);
		const WinRect OutBox = Box.Grow(1, N);
		BoxI0 = OutBox.I0; BoxJ0 = OutBox.J0; BoxI1 = OutBox.I1; BoxJ1 = OutBox.J1;
		auto Finish = [&]()
		{
			WindowStats St = P->Totals;
			St.Tiles = MaskTilesWithContent;
			return St;
		};
		if (Dirty.Empty()) return Finish();

		// 3. On efface la zone qui a changé (et on retire ses texels des comptes).
		for (int J = Dirty.J0; J < Dirty.J1; ++J)
		{
			for (int I = Dirty.I0; I < Dirty.I1; ++I)
			{
				uint8_t* D = Out.data() + (size_t(J) * size_t(N) + size_t(I)) * 4;
				if (!bFull)
				{
					if (D[0]) --P->Totals.TouchedTexels;
					if (D[2]) --P->Totals.TracedTexels;
					if (D[2] & 8u) --P->Totals.PredictedTexels;
				}
				D[0] = D[1] = D[2] = D[3] = 0;
				P->Depth0[size_t(J) * size_t(N) + size_t(I)] = 0;
			}
		}
		uint8_t* Depth = P->Depth0.data();

		// 4. Masque : R = part touchée (bilinéaire dans la tuile), profondeur (plus proche).
		for (auto& E : P->MaskTiles)
		{
			const CachedMaskTile& C = E.second;
			const WinRect R = C.Win.Intersect(Dirty);
			if (R.Empty() || C.Removal.empty()) continue;
			Affine A;
			if (!A.Build(C.Frame, W)) continue;
			const uint8_t* Rem = C.Removal.data();
			auto At = [&](int Px, int Py, int Ch) -> double
			{
				return (Px >= 0 && Py >= 0 && Px < TS && Py < TS) ? double(Rem[(size_t(Py) * TS + size_t(Px)) * 2 + size_t(Ch)]) : 0.0;
			};
			for (int J = R.J0; J < R.J1; ++J)
			{
				for (int I = R.I0; I < R.I1; ++I)
				{
					const double Xf = A.X00 + A.Ax * (I + 0.5) + A.Bx * (J + 0.5) - 0.5;
					const double Yf = A.Y00 + A.Ay * (I + 0.5) + A.By * (J + 0.5) - 0.5;
					const int X = int(std::floor(Xf)), Y = int(std::floor(Yf));
					if (X < -1 || Y < -1 || X >= TS || Y >= TS) continue;
					const double Fx = Xf - X, Fy = Yf - Y;
					const double Cov = (At(X, Y, 0) * (1.0 - Fx) + At(X + 1, Y, 0) * Fx) * (1.0 - Fy) + (At(X, Y + 1, 0) * (1.0 - Fx) + At(X + 1, Y + 1, 0) * Fx) * Fy;
					if (Cov <= 0.0) continue;
					const int NX = int(std::floor(Xf + 0.5)), NY = int(std::floor(Yf + 0.5));
					const double Dp = At(NX, NY, 1);
					uint8_t* D = Out.data() + (size_t(J) * size_t(N) + size_t(I)) * 4;
					uint8_t& G = Depth[size_t(J) * size_t(N) + size_t(I)];
					const uint8_t C8 = static_cast<uint8_t>(std::min(255.0, Cov + 0.5));
					if (C8 > D[0]) D[0] = C8;
					if (Dp > G) G = static_cast<uint8_t>(Dp);
				}
			}
		}

		// 5. Traces : B = outil, prédit, quarts par passage ; A = sens. Prédiction ajoutée à R et à la profondeur.
		for (auto& E : P->TraceTiles)
		{
			const CachedTraceTile& C = E.second;
			const WinRect R = C.Win.Intersect(Dirty);
			if (R.Empty() || C.Texels.empty()) continue;
			Affine A;
			if (!A.Build(C.Frame, W)) continue;
			for (int J = R.J0; J < R.J1; ++J)
			{
				for (int I = R.I0; I < R.I1; ++I)
				{
					const double Xf = A.X00 + A.Ax * (I + 0.5) + A.Bx * (J + 0.5);
					const double Yf = A.Y00 + A.Ay * (I + 0.5) + A.By * (J + 0.5);
					const int X = int(std::floor(Xf)), Y = int(std::floor(Yf));
					if (X < 0 || Y < 0 || X >= TS || Y >= TS) continue;
					const uint16_t V = C.Texels[size_t(Y) * TS + size_t(X)];
					if (V == 0) continue;
					const ToolId Tool = TraceTool(V);
					const int Q = Traces->QuartersPerPass(Tool);
					uint8_t* D = Out.data() + (size_t(J) * size_t(N) + size_t(I)) * 4;
					// Les carrés des tuiles se chevauchent (marges) et chaque passage
					// y est posé à l'identique : le premier qui écrit suffit.
					if (D[2] != 0) continue;
					D[2] = static_cast<uint8_t>(unsigned(Tool) | (TraceIsPredicted(V) ? 8u : 0u) | (unsigned(Q) << 4));
					D[3] = TraceDirection(V);
					if (TraceIsPredicted(V))
					{
						// Ce que l'hôte va confirmer : la couche descend de Q quarts par passage en vol.
						uint8_t& G = Depth[size_t(J) * size_t(N) + size_t(I)];
						const int More = TracePending(V) * Q * 64;
						D[0] = 255;
						G = static_cast<uint8_t>(std::min(255, int(G) + More));
					}
				}
			}
		}

		// 6. Comptes de la zone refaite.
		for (int J = Dirty.J0; J < Dirty.J1; ++J)
		{
			for (int I = Dirty.I0; I < Dirty.I1; ++I)
			{
				const uint8_t* D = Out.data() + (size_t(J) * size_t(N) + size_t(I)) * 4;
				if (D[0]) ++P->Totals.TouchedTexels;
				if (D[2]) ++P->Totals.TracedTexels;
				if (D[2] & 8u) ++P->Totals.PredictedTexels;
			}
		}

		// 7. Profondeur étendue d'un texel autour des texels touchés (la paroi
		//    garde la hauteur du fond, au lieu de tomber vers 0 par l'interpolation).
		const WinRect R1 = Dirty.Grow(1, N);
		for (int J = R1.J0; J < R1.J1; ++J)
		{
			for (int I = R1.I0; I < R1.I1; ++I)
			{
				uint8_t Best = Depth[size_t(J) * size_t(N) + size_t(I)];
				if (Best == 0)
				{
					for (int DJ = -1; DJ <= 1; ++DJ)
					{
						for (int DI = -1; DI <= 1; ++DI)
						{
							const int II = I + DI, JJ = J + DJ;
							if (II < 0 || JJ < 0 || II >= N || JJ >= N) continue;
							Best = std::max(Best, Depth[size_t(JJ) * size_t(N) + size_t(II)]);
						}
					}
				}
				Out[(size_t(J) * size_t(N) + size_t(I)) * 4 + 1] = Best;
			}
		}
		DirtyI0 = R1.I0; DirtyJ0 = R1.J0; DirtyI1 = R1.I1; DirtyJ1 = R1.J1;
		return Finish();
	}
}
