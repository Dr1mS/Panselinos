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

		explicit Impl(const TraceConfig& In) : Config(In) {}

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

		void Touch(TraceTile& T, int X, int Y)
		{
			T.X0 = std::min(T.X0, X); T.X1 = std::max(T.X1, X);
			T.Y0 = std::min(T.Y0, Y); T.Y1 = std::max(T.Y1, Y);
		}

		void Unpredict(const Pending& Pend)
		{
			std::set<MaskTileId> Changed;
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
				Changed.insert(T.Tile);
			}
			for (const MaskTileId Id : Changed) Tiles[Id].Revision = ++RevisionCounter;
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
		StampResult R;
		Pending Pend;
		Pend.TimeMs = NowMs;
		const MaskTileId Owner = CleanlinessAuthority::TileIdAt(Scale(Add(Stroke.From, Stroke.To), 0.5));
		std::set<MaskTileId> Changed;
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
			Changed.insert(Id);
		});
		for (const MaskTileId Id : Changed) P->Tiles[Id].Revision = ++P->RevisionCounter;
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
		std::set<MaskTileId> Changed;
		P->ForEachTexel(Stroke, [&](MaskTileId Id, const MaskTileFrame& F, uint32_t Index, int X, int Y, uint8_t Dir)
		{
			TraceTile& T = P->TileFor(Id, F);
			uint16_t& V = T.Texels[Index];
			// Les prédictions encore en vol (autres passages) restent comptées.
			V = static_cast<uint16_t>((unsigned(Dir) << 8) | Tool | kTraceConfirmed | (unsigned(V) & (kTracePendingMask | kTracePredicted)));
			P->Touch(T, X, Y);
			T.LastTouch = ++P->TouchCounter;
			Changed.insert(Id);
		});
		for (const MaskTileId Id : Changed) P->Tiles[Id].Revision = ++P->RevisionCounter;
		++P->Stats.Stamped;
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
		P->Candidates.clear();
	}

	uint16_t TraceLayer::TexelAt(MaskTileId Tile, uint32_t X, uint32_t Y) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end() || X >= kTexelsPerSide || Y >= kTexelsPerSide) return 0;
		return It->second.Texels[size_t(Y) * kTexelsPerSide + X];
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
		struct CachedMaskTile
		{
			uint32_t Revision = 0;
			MaskTileFrame Frame;
			std::vector<uint8_t> Removal;  // 2 octets par texel (CopyRemovalTexels), vide si rien
			int X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;
			bool bSeen = false;
		};

		struct CachedTraceTile
		{
			uint32_t Revision = 0;
			MaskTileFrame Frame;
			std::vector<uint16_t> Texels;
			int X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;
			bool bSeen = false;
		};
	}

	struct FeelWindow::Impl
	{
		std::map<MaskTileId, CachedMaskTile> MaskTiles;
		std::map<MaskTileId, CachedTraceTile> TraceTiles;
		std::vector<uint8_t> DepthCopy;
	};

	FeelWindow::FeelWindow() : P(new Impl()) {}
	FeelWindow::~FeelWindow() = default;

	WindowStats FeelWindow::Fill(const CleanlinessAuthority* Mask, const TraceLayer* Traces, const WindowFrame& W, std::vector<uint8_t>& Out)
	{
		WindowStats St;
		const int N = int(W.Texels);
		const size_t Total = size_t(N) * size_t(N) * 4;
		// Efface seulement la boîte de l'appel précédent.
		if (Out.size() != Total) Out.assign(Total, uint8_t(0));
		else
		{
			for (int J = BoxJ0; J < BoxJ1; ++J) std::fill(Out.begin() + std::ptrdiff_t((size_t(J) * size_t(N) + size_t(BoxI0)) * 4), Out.begin() + std::ptrdiff_t((size_t(J) * size_t(N) + size_t(BoxI1)) * 4), uint8_t(0));
		}
		BoxI0 = N; BoxJ0 = N; BoxI1 = 0; BoxJ1 = 0;
		if (N <= 0 || !(W.SizeM > 0.0)) return St;
		const Vec3d Center = Add(W.Origin, Add(Scale(W.East, 0.5 * W.SizeM), Scale(W.North, 0.5 * W.SizeM)));
		const int TS = int(kTexelsPerSide);
		auto Grow = [&](int I0, int I1, int J0, int J1)
		{
			BoxI0 = std::min(BoxI0, I0); BoxI1 = std::max(BoxI1, I1);
			BoxJ0 = std::min(BoxJ0, J0); BoxJ1 = std::max(BoxJ1, J1);
		};

		// 1. Masque : R = part touchée (bilinéaire dans la tuile), G = profondeur (plus proche).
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
				if (C.Revision != Rev || C.Frame.TexelsPerSide == 0)
				{
					C.Revision = Rev;
					C.X0 = TS; C.Y0 = TS; C.X1 = -1; C.Y1 = -1;
					if (!Mask->GetTileFrame(Tile, C.Frame)) continue;
					C.Removal.resize(kTileTexels * 2);
					if (!Mask->CopyRemovalTexels(Tile, 0, 0, kTexelsPerSide, kTexelsPerSide, C.Removal.data())) { C.Removal.clear(); continue; }
					for (int Y = 0; Y < TS; ++Y)
					{
						const uint8_t* Row = C.Removal.data() + size_t(Y) * TS * 2;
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
				}
				if (C.X1 < 0) continue;
				Affine A;
				if (!A.Build(C.Frame, W)) continue;
				++St.Tiles;
				int I0, I1, J0, J1;
				A.WindowBox(C.X0, C.Y0, C.X1, C.Y1, N, I0, I1, J0, J1);
				if (I0 >= I1 || J0 >= J1) continue;
				Grow(I0, I1, J0, J1);
				const uint8_t* Rem = C.Removal.data();
				auto At = [&](int Px, int Py, int Ch) -> double
				{
					return (Px >= 0 && Py >= 0 && Px < TS && Py < TS) ? double(Rem[(size_t(Py) * TS + size_t(Px)) * 2 + size_t(Ch)]) : 0.0;
				};
				for (int J = J0; J < J1; ++J)
				{
					for (int I = I0; I < I1; ++I)
					{
						const double Xf = A.X00 + A.Ax * (I + 0.5) + A.Bx * (J + 0.5) - 0.5;
						const double Yf = A.Y00 + A.Ay * (I + 0.5) + A.By * (J + 0.5) - 0.5;
						const int X = int(std::floor(Xf)), Y = int(std::floor(Yf));
						if (X < -1 || Y < -1 || X >= TS || Y >= TS) continue;
						const double Fx = Xf - X, Fy = Yf - Y;
						const double Cov = (At(X, Y, 0) * (1.0 - Fx) + At(X + 1, Y, 0) * Fx) * (1.0 - Fy) + (At(X, Y + 1, 0) * (1.0 - Fx) + At(X + 1, Y + 1, 0) * Fx) * Fy;
						if (Cov <= 0.0) continue;
						const int NX = int(std::floor(Xf + 0.5)), NY = int(std::floor(Yf + 0.5));
						const double Depth = At(NX, NY, 1);
						uint8_t* D = Out.data() + (size_t(J) * size_t(N) + size_t(I)) * 4;
						const uint8_t C8 = static_cast<uint8_t>(std::min(255.0, Cov + 0.5));
						if (C8 > D[0]) D[0] = C8;
						if (Depth > D[1]) D[1] = static_cast<uint8_t>(Depth);
					}
				}
			}
			for (auto It = P->MaskTiles.begin(); It != P->MaskTiles.end();) It = It->second.bSeen ? std::next(It) : P->MaskTiles.erase(It);
		}

		// 2. Traces : B = outil, prédit, quarts par passage ; A = sens. Prédiction ajoutée à R et G.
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
				if (C.Revision != Rev || C.Frame.TexelsPerSide == 0)
				{
					C.Revision = Rev;
					C.X0 = TS; C.Y0 = TS; C.X1 = -1; C.Y1 = -1;
					if (!Traces->GetTileFrame(Tile, C.Frame)) continue;
					C.Texels.resize(kTileTexels);
					if (!Traces->CopyTexels(Tile, 0, 0, kTexelsPerSide, kTexelsPerSide, C.Texels.data())) { C.Texels.clear(); continue; }
					for (int Y = 0; Y < TS; ++Y)
					{
						for (int X = 0; X < TS; ++X)
						{
							if (C.Texels[size_t(Y) * TS + size_t(X)])
							{
								C.X0 = std::min(C.X0, X); C.X1 = std::max(C.X1, X);
								C.Y0 = std::min(C.Y0, Y); C.Y1 = std::max(C.Y1, Y);
							}
						}
					}
				}
				if (C.X1 < 0) continue;
				Affine A;
				if (!A.Build(C.Frame, W)) continue;
				int I0, I1, J0, J1;
				A.WindowBox(C.X0, C.Y0, C.X1, C.Y1, N, I0, I1, J0, J1);
				if (I0 >= I1 || J0 >= J1) continue;
				Grow(I0, I1, J0, J1);
				for (int J = J0; J < J1; ++J)
				{
					for (int I = I0; I < I1; ++I)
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
							const int More = TracePending(V) * Q * 64;
							D[0] = 255;
							D[1] = static_cast<uint8_t>(std::min(255, int(D[1]) + More));
							++St.PredictedTexels;
						}
					}
				}
			}
			for (auto It = P->TraceTiles.begin(); It != P->TraceTiles.end();) It = It->second.bSeen ? std::next(It) : P->TraceTiles.erase(It);
		}

		// 3. Profondeur étendue d'un texel autour des texels touchés (la paroi
		//    garde la hauteur du fond, au lieu de tomber vers 0 par l'interpolation).
		if (BoxI0 >= BoxI1 || BoxJ0 >= BoxJ1) { BoxI0 = BoxJ0 = BoxI1 = BoxJ1 = 0; return St; }
		BoxI0 = std::max(0, BoxI0 - 1); BoxJ0 = std::max(0, BoxJ0 - 1);
		BoxI1 = std::min(N, BoxI1 + 1); BoxJ1 = std::min(N, BoxJ1 + 1);
		const int BW = BoxI1 - BoxI0, BH = BoxJ1 - BoxJ0;
		std::vector<uint8_t>& G = P->DepthCopy;
		G.assign(size_t(BW) * size_t(BH), uint8_t(0));
		for (int J = 0; J < BH; ++J)
		{
			for (int I = 0; I < BW; ++I) G[size_t(J) * size_t(BW) + size_t(I)] = Out[((size_t(J + BoxJ0)) * size_t(N) + size_t(I + BoxI0)) * 4 + 1];
		}
		for (int J = 0; J < BH; ++J)
		{
			for (int I = 0; I < BW; ++I)
			{
				uint8_t* D = Out.data() + ((size_t(J + BoxJ0)) * size_t(N) + size_t(I + BoxI0)) * 4;
				if (D[0]) ++St.TouchedTexels;
				if (D[2]) ++St.TracedTexels;
				if (G[size_t(J) * size_t(BW) + size_t(I)] != 0) continue;
				uint8_t Best = 0;
				for (int DJ = -1; DJ <= 1; ++DJ)
				{
					for (int DI = -1; DI <= 1; ++DI)
					{
						const int II = I + DI, JJ = J + DJ;
						if (II < 0 || JJ < 0 || II >= BW || JJ >= BH) continue;
						Best = std::max(Best, G[size_t(JJ) * size_t(BW) + size_t(II)]);
					}
				}
				D[1] = Best;
			}
		}
		return St;
	}
}
