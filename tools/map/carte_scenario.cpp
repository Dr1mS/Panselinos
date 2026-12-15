// Pansélinos - Carte et globe (lot E0-19) : scénario « fin de l'ère 0 autour d'Apollo 11 ».
//
// Une équipe de 4 a nettoyé ~10 000 m² (la fin de l'ère 0) : le sol du QG, ses
// carrés de travail, les allées vers le front, un dépôt avancé, et les traits
// de brosse du début. Le scénario passe tout par le vrai masque (E0-1), la
// couverture, la carte de poche et le globe, puis écrit les images et les
// trames que tools/map/maquette.py met en forme (PNG).
//
//   carte_scenario --verifier                 contrôle rapide (CTest), rien n'est écrit
//   carte_scenario <dossier> [<mnt>]          images .pgm et trames .json dans <dossier> ;
//                                             <mnt> = base du MNT NAC d'Apollo 11
//                                             (data/dem/apollo11/nac_apollo11, sans extension)
//
// Toutes les positions sont des Propositions de maquette (QG à 300 m à l'ouest
// d'Apollo 11, hors du rayon calme de 125 m).
#include "Cleanliness/PanCleanliness.h"
#include "Map/PanMapModel.h"
#include "map_scenario_support.h"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	using namespace Pan::Map;
	using Pan::Cleanliness::CleanlinessAuthority;

	// ------------------------------------------------------------------------
	// MNT NAC d'Apollo 11 (même lecture que FPanDem du POC, bilinéaire).
	// ------------------------------------------------------------------------

	class NacRelief final : public IReliefSampler
	{
	public:
		bool Load(const std::string& Base)
		{
			std::FILE* J = std::fopen((Base + ".json").c_str(), "rb");
			if (!J) return false;
			std::string Text;
			char Buf[4096];
			size_t N;
			while ((N = std::fread(Buf, 1, sizeof(Buf), J)) > 0) Text.append(Buf, N);
			std::fclose(J);
			auto Num = [&](const char* Key, double& Out)
			{
				const std::string K = std::string("\"") + Key + "\"";
				const size_t P = Text.find(K);
				if (P == std::string::npos) return false;
				const size_t C = Text.find(':', P);
				Out = std::strtod(Text.c_str() + C + 1, nullptr);
				return true;
			};
			double W = 0, H = 0;
			if (!Num("radius_m", Radius) || !Num("center_lat_deg", Lat0) || !Num("center_lon_deg", Lon0) || !Num("scale_m", Scale)
				|| !Num("line_offset", LineOff) || !Num("sample_offset", SampleOff) || !Num("width", W) || !Num("height", H))
			{
				return false;
			}
			Width = int64_t(W);
			Height = int64_t(H);
			Data.resize(size_t(Width * Height));
			std::FILE* F = std::fopen((Base + ".f32").c_str(), "rb");
			if (!F) return false;
			const size_t Got = std::fread(Data.data(), sizeof(float), Data.size(), F);
			std::fclose(F);
			return Got == Data.size();
		}

		bool HeightM(double LatDeg, double LonDeg, double& OutM) const override
		{
			constexpr double D2R = 3.14159265358979323846 / 180.0;
			double DLon = std::fmod(LonDeg - Lon0 + 540.0, 360.0) - 180.0;
			const double X = Radius * DLon * D2R * std::cos(Lat0 * D2R);
			const double Y = Radius * LatDeg * D2R;
			const double S = X / Scale + SampleOff - 0.5;
			const double L = LineOff - Y / Scale - 0.5;
			const double S0 = std::floor(S), L0 = std::floor(L);
			if (S0 < 0 || L0 < 0 || S0 + 1 >= double(Width) || L0 + 1 >= double(Height)) return false;
			const int64_t IS = int64_t(S0), IL = int64_t(L0);
			const float A = Data[size_t(IL * Width + IS)], B = Data[size_t(IL * Width + IS + 1)];
			const float C = Data[size_t((IL + 1) * Width + IS)], D = Data[size_t((IL + 1) * Width + IS + 1)];
			if (A < -1e6f || B < -1e6f || C < -1e6f || D < -1e6f) return false;  // pas de donnée
			const double TX = S - S0, TY = L - L0;
			OutM = (A * (1 - TX) + B * TX) * (1 - TY) + (C * (1 - TX) + D * TX) * TY;
			return true;
		}

	private:
		std::vector<float> Data;
		int64_t Width = 0, Height = 0;
		double Radius = 1737400.0, Lat0 = 0, Lon0 = 0, Scale = 1, LineOff = 0, SampleOff = 0;
	};

	// ------------------------------------------------------------------------
	// Sorties.
	// ------------------------------------------------------------------------

	bool WritePgm(const std::string& Path, const std::vector<uint8_t>& Img, uint32_t W, uint32_t H)
	{
		std::FILE* F = std::fopen(Path.c_str(), "wb");
		if (!F) return false;
		std::fprintf(F, "P5\n%u %u\n255\n", W, H);
		std::fwrite(Img.data(), 1, Img.size(), F);
		std::fclose(F);
		return true;
	}

	std::string JsonStr(const std::string& S)
	{
		std::string Out = "\"";
		for (char C : S)
		{
			if (C == '"' || C == '\\') { Out += '\\'; Out += C; }
			else Out += C;
		}
		return Out + "\"";
	}

	const char* KindName(MarkerKind K)
	{
		switch (K)
		{
		case MarkerKind::Self: return "self";
		case MarkerKind::Teammate: return "teammate";
		case MarkerKind::Hq: return "hq";
		case MarkerKind::Depot: return "depot";
		case MarkerKind::Objective: return "objective";
		case MarkerKind::Heritage: return "heritage";
		case MarkerKind::Rocket: return "rocket";
		case MarkerKind::Capsule: return "capsule";
		case MarkerKind::Station: return "station";
		}
		return "?";
	}

	bool WriteFrame(const std::string& Path, const MapFrame& F, const std::vector<std::vector<float>>& Graticule)
	{
		std::FILE* Out = std::fopen(Path.c_str(), "wb");
		if (!Out) return false;
		std::fprintf(Out, "{\n  \"title\": %s,\n  \"hint\": %s,\n", JsonStr(F.Title).c_str(), JsonStr(F.Hint).c_str());
		std::fprintf(Out, "  \"width_m\": %.1f, \"width_px\": %u, \"height_px\": %u, \"zoom_step\": %d, \"zoom_steps\": %d, \"whole_moon\": %s,\n",
			F.View.WidthM, F.View.WidthPx, F.View.HeightPx, F.ZoomStep, F.NumZoomSteps, F.bWholeMoon ? "true" : "false");
		std::fprintf(Out, "  \"scale\": {\"px\": %.2f, \"label\": %s},\n", double(F.Scale.LengthPx), JsonStr(F.Scale.Label).c_str());
		std::fprintf(Out, "  \"lines\": [");
		for (size_t I = 0; I < F.Lines.size(); ++I)
		{
			std::fprintf(Out, "%s[%s, %s]", I ? ", " : "", JsonStr(F.Lines[I].Label).c_str(), JsonStr(F.Lines[I].Value).c_str());
		}
		std::fprintf(Out, "],\n  \"markers\": [\n");
		for (size_t I = 0; I < F.Markers.size(); ++I)
		{
			const PlacedMarker& M = F.Markers[I];
			std::fprintf(Out, "    {\"kind\": \"%s\", \"x\": %.2f, \"y\": %.2f, \"edge\": %s, \"angle\": %.4f, \"distance_m\": %.1f, \"group\": %d, \"color\": %u, \"label\": %s, \"progress\": %d}%s\n",
				KindName(M.Marker.Kind), double(M.X), double(M.Y), M.bOnEdge ? "true" : "false", double(M.ScreenAngleRad), M.DistanceM,
				M.GroupCount, unsigned(M.Marker.ColorIndex), JsonStr(M.Marker.Label).c_str(), M.Marker.ProgressPermil,
				I + 1 < F.Markers.size() ? "," : "");
		}
		std::fprintf(Out, "  ],\n  \"graticule\": [");
		for (size_t I = 0; I < Graticule.size(); ++I)
		{
			std::fprintf(Out, "%s[", I ? ",\n    " : "");
			for (size_t K = 0; K < Graticule[I].size(); ++K) std::fprintf(Out, "%s%.1f", K ? "," : "", double(Graticule[I][K]));
			std::fprintf(Out, "]");
		}
		std::fprintf(Out, "]\n}\n");
		std::fclose(Out);
		return true;
	}

	// ------------------------------------------------------------------------
	// Le nettoyage de la fin de l'ère 0.
	// ------------------------------------------------------------------------

	struct Team
	{
		MapTest::Plane L;
		uint32_t Seq = 0;
		int64_t TimeMs = 0;
		AreaCm2 Area = 0;
	};

	/** Disque nettoyé en allers-retours (sol du QG ou d'un dépôt). */
	void SweepDisc(CleanlinessAuthority& Auth, Team& T, double CX, double CY, double R, Pan::Contracts::LengthMm Width)
	{
		const double Step = double(Width) / 1000.0 * 0.95;
		bool bFwd = true;
		for (double Y = -R + Step / 2; Y < R; Y += Step)
		{
			const double HalfW = std::sqrt(R * R - Y * Y);
			if (bFwd) T.Area += MapTest::Sweep(Auth, T.L, CX - HalfW, CY + Y, CX + HalfW, CY + Y, Width, T.Seq, T.TimeMs);
			else T.Area += MapTest::Sweep(Auth, T.L, CX + HalfW, CY + Y, CX - HalfW, CY + Y, Width, T.Seq, T.TimeMs);
			bFwd = !bFwd;
		}
	}

	/** Traits de brosse du début de partie : petits allers-retours autour d'un point. */
	void BrushScribbles(CleanlinessAuthority& Auth, Team& T, double CX, double CY, int Count, uint64_t Seed)
	{
		uint64_t S = Seed;
		auto Next = [&S]() { S = S * 6364136223846793005ull + 1442695040888963407ull; return double(S >> 11) / double(1ull << 53); };
		double X = CX, Y = CY;
		for (int K = 0; K < Count; ++K)
		{
			const double A = Next() * 6.283185307179586;
			const double NX = X + 1.2 * std::cos(A), NY = Y + 1.2 * std::sin(A);
			T.Area += MapTest::Sweep(Auth, T.L, X, Y, NX, NY, 20, T.Seq, T.TimeMs);
			X = NX; Y = NY;
			if (std::hypot(X - CX, Y - CY) > 12.0) { X = CX; Y = CY; }
		}
	}

	struct Scene
	{
		Team T;
		double QgX = -300.0, QgY = 0.0;  // m à l'est / au nord de l'étage de descente
	};

	struct UpdateTiming { double TotalMs = 0.0, MaxMs = 0.0; int Calls = 0; };
	UpdateTiming GUpdate;

	void TimedUpdate(CleanlinessAuthority& Auth, MapCoverage& Map, const std::vector<Vec3d>& Focus)
	{
		const auto T0 = std::chrono::steady_clock::now();
		Map.UpdateFromMask(Auth, Focus, 160.0, &Auth);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		GUpdate.TotalMs += Ms;
		GUpdate.MaxMs = std::max(GUpdate.MaxMs, Ms);
		++GUpdate.Calls;
	}

	void CleanEra0(CleanlinessAuthority& Auth, MapCoverage& Map, Scene& S)
	{
		Team& T = S.T;
		auto Sync = [&](double X, double Y)
		{
			const std::vector<Vec3d> Focus = { MapTest::At(T.L, X, Y) };
			TimedUpdate(Auth, Map, Focus);
			while (Map.PendingReads() > 0) TimedUpdate(Auth, Map, Focus);
		};
		const double QX = S.QgX, QY = S.QgY;
		// Les premières minutes : la brosse, autour de la capsule.
		BrushScribbles(Auth, T, QX + 6, QY - 4, 250, 1);
		BrushScribbles(Auth, T, QX - 8, QY + 5, 250, 2);
		Sync(QX, QY);
		// Le sol du QG (on ne bâtit que sur du propre) : 22 m de rayon.
		SweepDisc(Auth, T, QX, QY, 22.0, 600);
		Sync(QX, QY);
		// Les carrés de travail des 4 joueurs, et les allées qui y mènent.
		struct Patch { double X, Y, W, H; Pan::Contracts::LengthMm Width; };
		const Patch Patches[] = {
			{ QX + 40, QY - 10, 30, 24, 250 },   // balayette, juste à l'est
			{ QX - 95, QY + 30, 45, 30, 600 },   // balai, au nord-ouest
			{ QX - 30, QY - 120, 40, 40, 1000 }, // aspirateur, au sud
			{ QX + 60, QY + 70, 35, 28, 600 },   // balai, au nord-est
		};
		for (const Patch& P : Patches)
		{
			T.Area += MapTest::Sweep(Auth, T.L, QX, QY, P.X + P.W / 2, P.Y + P.H / 2, 1000, T.Seq, T.TimeMs);
			T.Area += MapTest::SweepRect(Auth, T.L, P.X, P.Y, P.W, P.H, P.Width, T.Seq, T.TimeMs);
			Sync(P.X + P.W / 2, P.Y + P.H / 2);
		}
		// Une longue allée vers le front, au nord-ouest, et le dépôt avancé au bout.
		const double DX = QX - 520.0, DY = QY + 380.0;
		T.Area += MapTest::Sweep(Auth, T.L, QX - 70, QY + 45, DX, DY, 1000, T.Seq, T.TimeMs);
		for (double F = 0.0; F <= 1.0; F += 0.1) Sync(QX - 70 + (DX - QX + 70) * F, QY + 45 + (DY - QY - 45) * F);
		SweepDisc(Auth, T, DX, DY, 12.0, 1000);
		T.Area += MapTest::SweepRect(Auth, T.L, DX - 60, DY + 15, 50, 35, 1000, T.Seq, T.TimeMs);
		Sync(DX - 35, DY + 30);
	}

	void Markers(const Scene& S, std::vector<MapMarker>& Out)
	{
		const MapTest::Plane& L = S.T.L;
		auto Add = [&](MarkerKind K, double X, double Y, const char* Label, uint8_t Color = 0, double Heading = 0.0, int32_t Progress = -1)
		{
			MapMarker M;
			M.Kind = K;
			M.Where = MapTest::At(L, X, Y);
			M.Label = Label;
			M.ColorIndex = Color;
			M.HeadingRad = Heading;
			M.ProgressPermil = Progress;
			Out.push_back(M);
		};
		Add(MarkerKind::Hq, S.QgX, S.QgY, "QG");
		Add(MarkerKind::Depot, S.QgX - 520.0, S.QgY + 380.0, "D\xC3\xA9p\xC3\xB4t avanc\xC3\xA9");
		Add(MarkerKind::Heritage, 0.0, 0.0, "Apollo 11");
		Add(MarkerKind::Teammate, S.QgX + 55, S.QgY - 2, "Camille", 1, 1.6);
		Add(MarkerKind::Teammate, S.QgX - 10, S.QgY - 100, "Sacha", 2, 3.0);
		Add(MarkerKind::Teammate, S.QgX + 75, S.QgY + 85, "No\xC3\xA9", 3, -0.7);
		Add(MarkerKind::Rocket, S.QgX + 12, S.QgY + 14, "Navette-cargo", 0, 0.0, 620);
		Add(MarkerKind::Capsule, S.QgX - 14, S.QgY + 12, "Capsule", 0, 0.0, 300);
	}
}

int main(int Argc, char** Argv)
{
	const bool bVerify = Argc >= 2 && std::strcmp(Argv[1], "--verifier") == 0;
	if (Argc < 2)
	{
		std::printf("usage : carte_scenario --verifier | <dossier> [<mnt NAC sans extension>]\n");
		return 2;
	}
	const std::string Dir = bVerify ? "" : Argv[1];
	NacRelief Nac;
	const bool bNac = !bVerify && Argc >= 3 && Nac.Load(Argv[2]);
	if (!bVerify && Argc >= 3 && !bNac) std::printf("MNT illisible : %s (relief plat)\n", Argv[2]);

	Scene S;
	S.T.L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
	CleanlinessAuthority Auth;
	Auth.UpdateResidency({ MapTest::At(S.T.L, S.QgX, S.QgY) });
	MapCoverage Map;
	CleanEra0(Auth, Map, S);
	const AreaCm2 Team = Auth.TeamCleanedCm2();
	const CoverageStats St = Map.Stats();
	std::printf("fin de l'ère 0 : %s nettoyés, carte : %zu vignettes (%zu Kio), estimée %s ; Lune %s\n",
		FormatArea(Team).c_str(), St.Tiles, St.Bytes / 1024, FormatArea(Map.EstimatedCleanCm2()).c_str(),
		FormatMoonPercent(Team).c_str());
	if (std::getenv("CARTE_DEBUG"))
	{
		std::vector<const TileThumb*> All;
		Map.AllTiles(All);
		for (const TileThumb* T : All)
		{
			int NZ = 0, Max = 0;
			for (int I = 0; I < kThumbPixels; ++I) { NZ += T->Px[I] ? 1 : 0; Max = T->Px[I] > Max ? T->Px[I] : Max; }
			std::printf("tuile %016llx : %d pixels non nuls, max %d\n", static_cast<unsigned long long>(T->Tile), NZ, Max);
			if (NZ == kThumbPixels && Max < 10)
			{
				std::vector<uint8_t> B(768 * 768);
				const bool bOk = Auth.CopyTexels(T->Tile, 0, 0, 768, 768, B.data());
				long Hist[256] = {};
				for (uint8_t V : B) ++Hist[V];
				std::printf("  copie %d :", bOk ? 1 : 0);
				for (int V = 0; V < 256; ++V) if (Hist[V]) std::printf(" %d:%ld", V, Hist[V]);
				std::printf("\n");
			}
		}
	}
	// Les tuiles « matérialisées » par E0-1 dans une cellule déjà un peu propre
	// (sous-échantillons tirés au hasard) ne doivent pas griser la carte.
	int Failures = 0;
	{
		std::vector<const TileThumb*> All;
		Map.AllTiles(All);
		size_t Speckled = 0;
		for (const TileThumb* T : All)
		{
			int NZ = 0;
			for (int I = 0; I < kThumbPixels; ++I) NZ += T->Px[I] ? 1 : 0;
			if (NZ == kThumbPixels && T->OwnedCleanCm2() < 100000) ++Speckled;
		}
		if (Speckled > 0) { std::printf("ÉCHEC : %zu vignettes grisées par la matérialisation\n", Speckled); ++Failures; }
	}
	std::vector<uint8_t> Full;
	Map.ExportAll(Full);
	std::printf("état complet de la carte (joueur qui arrive) : %zu octets\n", Full.size());
	std::printf("relecture du masque : %d appels, %.1f ms en moyenne, %.1f ms au pire (budget de %zu tuiles entières)\n",
		GUpdate.Calls, GUpdate.TotalMs / std::max(1, GUpdate.Calls), GUpdate.MaxMs, CoverageConfig().MaxFullReadsPerUpdate);
	std::printf("EMPREINTE fin_ere0=%016" PRIx64 "\n", Map.StateHash());

	// Le joueur local travaille au sud-ouest du QG, cap au nord-est.
	MapInputs In;
	In.SelfPos = MapTest::At(S.T.L, S.QgX - 80.0, S.QgY - 60.0);
	In.SelfHeadingRad = 0.8;
	In.TeamCleanedCm2 = Team;
	In.SelfCleanedCm2 = Team / 4;
	In.CoverageRevision = Map.Revision();
	Markers(S, In.Markers);

	PocketMapConfig Cfg;
	Cfg.ImagePx = 720;
	PocketMap Pocket(Cfg);
	Pocket.Apply(MapAction::Toggle);
	struct Shot { const char* Name; int Step; };
	const Shot Shots[] = { { "carte_3km", 0 }, { "carte_25km", 3 }, { "carte_200km", 6 }, { "carte_lune", 10 } };
	for (const Shot& Sh : Shots)
	{
		while (Pocket.Frame().ZoomStep < Sh.Step) { Pocket.Apply(MapAction::ZoomOut); Pocket.Update(In, 0.0); }
		for (int K = 0; K < 200; ++K) Pocket.Update(In, 0.016);
		const MapFrame& F = Pocket.Frame();
		const MapProjector P(F.View);
		std::vector<uint8_t> Cov, Rel;
		const auto T0 = std::chrono::steady_clock::now();
		RasterCoverage(Map, P, Cov);
		const auto T1 = std::chrono::steady_clock::now();
		RasterRelief(P, nullptr, Vec3d{}, Rel);
		const double Ms = std::chrono::duration<double, std::milli>(T1 - T0).count();
		const double ReliefMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count();
		size_t Lit = 0;
		for (uint8_t B : Cov) Lit += B > 0 ? 1u : 0u;
		std::printf("%-12s %9.0f m de large, %zu pixels propres, %zu repères, propreté %.1f ms, relief %.1f ms\n", Sh.Name, F.View.WidthM,
			Lit, F.Markers.size(), Ms, ReliefMs);
		if (Lit == 0) { std::printf("ÉCHEC : rien de propre sur %s\n", Sh.Name); ++Failures; }
		if (bVerify) continue;
		RasterRelief(P, bNac && F.View.WidthM <= 3500.0 ? &Nac : nullptr, Vec3d{}, Rel);
		std::vector<std::vector<float>> Grat;
		if (F.bGraticule) BuildGraticule(P, F.GraticuleStepDeg, Grat);
		WritePgm(Dir + "/" + Sh.Name + "_relief.pgm", Rel, F.View.WidthPx, F.View.HeightPx);
		WritePgm(Dir + "/" + Sh.Name + "_propre.pgm", Cov, F.View.WidthPx, F.View.HeightPx);
		WriteFrame(Dir + "/" + Sh.Name + ".json", F, Grat);
	}

	// Globe du QG : Lune entière et texture équirectangulaire du globe 3D.
	HqGlobeConfig GC;
	GC.ImagePx = 720;
	HqGlobe Globe(MapTest::At(S.T.L, S.QgX, S.QgY), GC);
	MapInputs GIn = In;
	GIn.SelfCleanedCm2 = 0;
	Globe.Update(GIn, 0.016);
	std::vector<uint8_t> Eq;
	const auto TE = std::chrono::steady_clock::now();
	RasterCoverageEquirect(Map, 1024, 512, Eq);
	std::printf("texture du globe 1024 × 512 : %.1f ms\n",
		std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - TE).count());
	size_t LitEq = 0;
	for (uint8_t B : Eq) LitEq += B > 0 ? 1u : 0u;
	std::printf("globe : %zu pixels propres sur la texture 1024 × 512\n", LitEq);
	if (LitEq == 0) { std::printf("ÉCHEC : texture du globe vide\n"); ++Failures; }
	if (!bVerify)
	{
		const MapProjector P(Globe.Frame().View);
		std::vector<uint8_t> Cov, Rel;
		RasterCoverage(Map, P, Cov);
		RasterRelief(P, nullptr, Vec3d{}, Rel);
		std::vector<std::vector<float>> Grat;
		BuildGraticule(P, Globe.Frame().GraticuleStepDeg, Grat);
		WritePgm(Dir + "/globe_qg_relief.pgm", Rel, 720, 720);
		WritePgm(Dir + "/globe_qg_propre.pgm", Cov, 720, 720);
		WriteFrame(Dir + "/globe_qg.json", Globe.Frame(), Grat);
		WritePgm(Dir + "/globe_equirect_propre.pgm", Eq, 1024, 512);
	}
	std::printf("%s\n", Failures == 0 ? "OK" : "ÉCHEC");
	return Failures == 0 ? 0 : 1;
}
