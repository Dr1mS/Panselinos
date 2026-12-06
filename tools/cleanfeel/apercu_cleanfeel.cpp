// Pansélinos - aperçu hors moteur du creusé (fil « Rendre le nettoyage satisfaisant »).
//
// Construit une scène avec les vrais cœurs (masque E0-1 avec la couche entamée,
// tête d'outil E0-3, couche des sillons et fenêtre de Public/CleanFeel/), puis
// rend le sol en exécutant Shaders/CleanFeel/CleanFeel.ush compilé en C++ (cale
// hlsl_cale.h). Le régolithe autour est un remplaçant simple (Lambert, grain de
// bruit) : seul le creusé est le code du jeu.
//
//   apercu_cleanfeel <dossier> [--petit] [--profondeur 1] -> creuse_soleil11.ppm, creuse_soleil30.ppm, creuse_dessus.ppm
//   (python3 tools/cleanfeel/apercu_png.py <dossier> les convertit en PNG)
#include "CleanFeel/PanCleanFeel.h"
#include "CleaningTools/PanToolHead.h"
#include "Cleanliness/PanCleanliness.h"
#include "scenario.h"

#include "hlsl_cale.h"

namespace CfHlsl
{
#include "../../PanselinosPOC/Shaders/CleanFeel/CleanFeel.ush"
}

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// M_PI n'est pas standard (absent sous MSVC sans _USE_MATH_DEFINES).
static constexpr double kPi = 3.14159265358979323846;

using namespace Pan::Contracts;
using Pan::Cleanliness::CleanlinessAuthority;
using Pan::Cleanliness::CleanlinessConfig;
using Pan::CleanFeel::FeelWindow;
using Pan::CleanFeel::TraceConfig;
using Pan::CleanFeel::TraceLayer;
using Pan::CleanFeel::WindowFrame;
using PanTest::LocalPlane;

namespace
{
	constexpr double kApolloLat = 0.67408;
	constexpr double kApolloLon = 23.47297;
	constexpr double kWinCX = 1.5, kWinCY = 1.0;  // centre de la fenêtre (m, plan local)

	Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
	double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

	/** Pièce de l'outil en 3D, dans le plan local (m : est, nord, haut). */
	struct LocalPart
	{
		Pan::CleanFeel::ToolPart::Shape Kind;
		double C[3], X[3], Y[3], Z[3], H[3];
		float Albedo[3];
	};
	std::vector<LocalPart> gParts;

	double Dot3(const double* A, const double* B) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; }

	/** Rayon (O, D) contre les pièces : distance et normale du premier contact. */
	bool HitParts(const double* O, const double* D, double& BestT, double* N, int& Which)
	{
		bool bHit = false;
		for (size_t K = 0; K < gParts.size(); ++K)
		{
			const LocalPart& P = gParts[K];
			const double Rel[3] = { O[0] - P.C[0], O[1] - P.C[1], O[2] - P.C[2] };
			// Repère de la pièce, ramené à la boîte [-1, 1]³ ou au cylindre unité.
			const double Lo[3] = { Dot3(Rel, P.X) / P.H[0], Dot3(Rel, P.Y) / P.H[1], Dot3(Rel, P.Z) / P.H[2] };
			const double Ld[3] = { Dot3(D, P.X) / P.H[0], Dot3(D, P.Y) / P.H[1], Dot3(D, P.Z) / P.H[2] };
			double T = 1e30;
			double Ln[3] = { 0, 0, 0 };
			if (P.Kind == Pan::CleanFeel::ToolPart::Shape::Box)
			{
				double T0 = -1e30, T1 = 1e30;
				int Axis = -1;
				double Sgn = 0.0;
				bool bOk = true;
				for (int A = 0; A < 3 && bOk; ++A)
				{
					if (std::fabs(Ld[A]) < 1e-12) { if (std::fabs(Lo[A]) > 1.0) bOk = false; continue; }
					double Ta = (-1.0 - Lo[A]) / Ld[A], Tb = (1.0 - Lo[A]) / Ld[A];
					double S = -1.0;
					if (Ta > Tb) { std::swap(Ta, Tb); S = 1.0; }
					if (Ta > T0) { T0 = Ta; Axis = A; Sgn = S; }
					T1 = std::min(T1, Tb);
					if (T0 > T1) bOk = false;
				}
				if (!bOk || Axis < 0 || T0 <= 1e-6) continue;
				T = T0;
				Ln[Axis] = Sgn;
			}
			else
			{
				const double A = Ld[0] * Ld[0] + Ld[1] * Ld[1];
				const double B = 2.0 * (Lo[0] * Ld[0] + Lo[1] * Ld[1]);
				const double Cc = Lo[0] * Lo[0] + Lo[1] * Lo[1] - 1.0;
				if (A > 1e-12)
				{
					const double Disc = B * B - 4.0 * A * Cc;
					if (Disc >= 0.0)
					{
						const double Tc = (-B - std::sqrt(Disc)) / (2.0 * A);
						const double Z = Lo[2] + Ld[2] * Tc;
						if (Tc > 1e-6 && std::fabs(Z) <= 1.0) { T = Tc; Ln[0] = Lo[0] + Ld[0] * Tc; Ln[1] = Lo[1] + Ld[1] * Tc; }
					}
				}
				for (const double Cap : { -1.0, 1.0 })
				{
					if (std::fabs(Ld[2]) < 1e-12) continue;
					const double Tc = (Cap - Lo[2]) / Ld[2];
					const double X = Lo[0] + Ld[0] * Tc, Y = Lo[1] + Ld[1] * Tc;
					if (Tc > 1e-6 && Tc < T && X * X + Y * Y <= 1.0) { T = Tc; Ln[0] = 0; Ln[1] = 0; Ln[2] = Cap; }
				}
				if (T >= 1e29) continue;
			}
			if (T < BestT)
			{
				BestT = T;
				// Normale : gradient dans le repère réduit, ramené au monde.
				const double Gx = Ln[0] / P.H[0], Gy = Ln[1] / P.H[1], Gz = Ln[2] / P.H[2];
				for (int I = 0; I < 3; ++I) N[I] = P.X[I] * Gx + P.Y[I] * Gy + P.Z[I] * Gz;
				const double L = std::sqrt(Dot3(N, N));
				for (int I = 0; I < 3; ++I) N[I] /= L;
				Which = int(K);
				bHit = true;
			}
		}
		return bHit;
	}

	struct Scene
	{
		LocalPlane L;
		CleanlinessAuthority Mask;
		TraceLayer Traces;
		uint32_t Seq = 0;

		static CleanlinessConfig MaskConfig()
		{
			CleanlinessConfig C;
			C.QuartersPerPass[int(ToolId::Toothbrush)] = 1;  // décision du 6 décembre
			return C;
		}
		static TraceConfig TracesConfig()
		{
			TraceConfig C;
			C.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
			return C;
		}

		Scene() : L(PanTest::MakePlane(kApolloLat, kApolloLon, 0.0)), Mask(MaskConfig()), Traces(TracesConfig())
		{
			Mask.UpdateResidency({ PanTest::At(L, kWinCX, kWinCY) });
		}

		StrokeLimits Limits() const
		{
			StrokeLimits Lim;
			Lim.MaxDustG = int64_t(1) << 40;
			Lim.MaxWidthMm = 2000;
			Lim.MaxHeadSpeedMmPerS = 100000;
			return Lim;
		}

		void Apply(CleanStroke S, bool bPredictOnly = false)
		{
			S.Id.Player = 1;
			S.Id.Seq = ++Seq;
			S.TimeMs = int64_t(Seq) * 16;
			if (S.DurationMs == 0) S.DurationMs = 100;
			if (bPredictOnly)
			{
				Traces.StampPredicted(S, 0, &Mask);
				return;
			}
			if (Mask.ApplyStroke(S, Limits()).IsAccepted()) Traces.StampConfirmed(S);
		}

		void Line(double AX, double AY, double BX, double BY, LengthMm W, ToolId Tool, bool bPredict = false)
		{
			CleanStroke S;
			PanTest::StrokeMm(L, int64_t(std::lround(AX * 1000)), int64_t(std::lround(AY * 1000)), int64_t(std::lround(BX * 1000)), int64_t(std::lround(BY * 1000)), W, S);
			S.Tool = Tool;
			Apply(S, bPredict);
		}

		/** La vraie tête d'outil : joueur qui avance au pas des rangs. */
		void Session(ToolId Tool, LengthMm Width, SpeedMmPerS Speed, uint32_t Passes, double FeetX, double FeetY, double Seconds)
		{
			Pan::CleaningTools::ToolHead Head;
			Pan::CleaningTools::ToolHeadParams Params = Pan::CleaningTools::DefaultHeadParams(Tool);
			Params.PassesPerRow = Passes;
			ToolSpec Spec;
			Spec.Tool = Tool;
			Spec.WidthMm = Width;
			Spec.HeadSpeedMmPerS = Speed;
			Spec.ReserveCapacityG = 100000;
			const double RowSeconds = double(Params.SpanMm) / double(Speed);  // la tête va Passes fois plus vite
			const double Walk = double(Width) / 1000.0 / RowSeconds;  // m/s
			Pan::CleaningTools::ToolHeadInput In;
			In.bAction = true;
			In.Facing = L.North;
			std::vector<Pan::CleaningTools::HeadStroke> Out;
			const uint32_t Frames = uint32_t(Seconds * 1000.0 / 16.0);
			for (uint32_t F = 0; F < Frames; ++F)
			{
				In.Feet = PanTest::At(L, FeetX, FeetY + Walk * double(F) * 0.016);
				Out.clear();
				Head.Tick(In, Spec, Params, 16, Out);
				for (const auto& H : Out)
				{
					CleanStroke S;
					S.Tool = Tool;
					S.From = H.From;
					S.To = H.To;
					S.Up = H.Up;
					S.WidthMm = H.WidthMm;
					S.DurationMs = H.DurationMs;
					Apply(S);
				}
			}
		}

		/** La tête collée au curseur (FollowAim), comme en jeu : passages appliqués
		 *  (et prédits), brouillon du passage en cours, outil en 3D à la fin. */
		template <typename PathT>
		void FollowCursor(ToolId Tool, LengthMm Width, SpeedMmPerS Speed, uint32_t Passes, double Seconds, PathT&& Path, Pan::CleanFeel::ToolModel& Model)
		{
			Pan::CleaningTools::ToolHead Head;
			Pan::CleaningTools::ToolHeadParams Params = Pan::CleaningTools::DefaultHeadParams(Tool);
			Params.PassesPerRow = Passes;
			Params.Mode = Pan::CleaningTools::HeadMode::FollowAim;
			ToolSpec Spec;
			Spec.Tool = Tool;
			Spec.WidthMm = Width;
			Spec.HeadSpeedMmPerS = Speed;
			Spec.ReserveCapacityG = 100000;
			Pan::CleaningTools::ToolHeadInput In;
			In.bAction = true;
			In.bHasAim = true;
			std::vector<Pan::CleaningTools::HeadStroke> Out;
			const uint32_t Frames = uint32_t(Seconds * 1000.0 / 16.0);
			for (uint32_t F = 0; F < Frames; ++F)
			{
				double AX, AY, FX, FY;
				Path(double(F + 1) * 0.016, AX, AY, FX, FY);
				In.Aim = PanTest::At(L, AX, AY);
				In.Feet = PanTest::At(L, FX, FY);
				In.Facing = Sub(In.Aim, In.Feet);
				Out.clear();
				Head.Tick(In, Spec, Params, 16, Out);
				for (const auto& H : Out)
				{
					CleanStroke S;
					S.Tool = Tool;
					S.From = H.From;
					S.To = H.To;
					S.Up = H.Up;
					S.WidthMm = H.WidthMm;
					S.DurationMs = H.DurationMs;
					Apply(S);
				}
				Pan::CleaningTools::HeadStroke Pending;
				if (Head.PendingStroke(Pending))
				{
					CleanStroke D;
					D.Id = CommandId{ 1, 0 };
					D.Tool = Tool;
					D.From = Pending.From; D.To = Pending.To; D.Up = Pending.Up;
					D.WidthMm = Pending.WidthMm;
					D.DurationMs = Pending.DurationMs;
					Traces.SetDraft(&D);
				}
				else Traces.SetDraft(nullptr);
				Pan::CleanFeel::ToolModelInput MI;
				MI.Tool = Tool;
				MI.WidthMm = Width;
				MI.HeadPos = Head.HeadPosition();
				MI.Up = L.Up;
				MI.Feet = In.Feet;
				MI.bWorking = Head.IsWorking();
				MI.MaxSpeedMps = double(Speed) * double(Passes) / 1000.0;
				Model.Update(MI, 0.016);
			}
		}

		/** Pièces de l'outil dans le plan local, pour le rendu. */
		void SetParts(const Pan::CleanFeel::ToolModel& Model) const
		{
			gParts.clear();
			for (const Pan::CleanFeel::ToolPart& P : Model.Parts())
			{
				LocalPart Lp;
				Lp.Kind = P.Kind;
				const Vec3d Rel = Sub(P.Center, L.Origin);
				const Vec3d Ax[3] = { P.AxisX, P.AxisY, P.AxisZ };
				Lp.C[0] = Dot(Rel, L.East); Lp.C[1] = Dot(Rel, L.North); Lp.C[2] = Dot(Rel, L.Up);
				double* Dst[3] = { Lp.X, Lp.Y, Lp.Z };
				for (int K = 0; K < 3; ++K) { Dst[K][0] = Dot(Ax[K], L.East); Dst[K][1] = Dot(Ax[K], L.North); Dst[K][2] = Dot(Ax[K], L.Up); }
				Lp.H[0] = P.HalfM.X; Lp.H[1] = P.HalfM.Y; Lp.H[2] = P.HalfM.Z;
				const uint8_t Col[3] = { P.R, P.G, P.B };
				for (int K = 0; K < 3; ++K) Lp.Albedo[K] = float(std::pow(double(Col[K]) / 255.0, 2.2));
				gParts.push_back(Lp);
			}
		}
	};

	struct Rgb { float R, G, B; };

	CfHlsl::float3 V3(double X, double Y, double Z) { return CfHlsl::float3(float(X), float(Y), float(Z)); }

	/** Sol vu depuis une caméra ; Ortho = vue de dessus de la zone [X0, X1] × [Y0, Y1]. */
	struct Camera
	{
		bool bOrtho = false;
		double Px = 0, Py = 0, Pz = 0;  // m
		double Tx = 0, Ty = 0;          // point visé au sol
		double FovDeg = 60.0;
		double X0 = 0, X1 = 1, Y0 = 0, Y1 = 1;
	};

	double gDepthCm = 3.0;  // --profondeur N (MPC_Lune.CleanFeelDepthCm / pan.Nettoyage.ProfondeurCm)

	void Render(const std::vector<uint8_t>& Win, const WindowFrame& W, const Camera& Cam, double SunElevDeg, double SunAzDeg, int Width, int Height, const std::string& Path)
	{
		CfHlsl::CfTexture Tex;
		Tex.Data = Win.data();
		Tex.N = int(W.Texels);
		CfHlsl::FCleanFeelParams P = CfHlsl::CleanFeelDefaultParams();
		P.DepthCm = float(gDepthCm);
		P.PixelAngle = Cam.bOrtho ? 0.0006f : float(2.0 * std::tan(0.5 * Cam.FovDeg * kPi / 180.0) / Width);
		const double El = SunElevDeg * kPi / 180.0, Az = SunAzDeg * kPi / 180.0;
		// Azimut compté depuis le nord, vers l'est.
		const CfHlsl::float3 Sun = V3(std::cos(El) * std::sin(Az), std::cos(El) * std::cos(Az), std::sin(El));
		const CfHlsl::float3 East(1.0f, 0.0f, 0.0f), North(0.0f, 1.0f, 0.0f), Up(0.0f, 0.0f, 1.0f);
		const double Ox = kWinCX - 0.5 * W.SizeM, Oy = kWinCY - 0.5 * W.SizeM;

		// Repère de la caméra.
		double Fx = Cam.Tx - Cam.Px, Fy = Cam.Ty - Cam.Py, Fz = -Cam.Pz;
		const double Fl = std::sqrt(Fx * Fx + Fy * Fy + Fz * Fz);
		Fx /= Fl; Fy /= Fl; Fz /= Fl;
		double Rx = Fy, Ry = -Fx;  // droite = avant × haut (haut = z)
		const double Rl = std::sqrt(Rx * Rx + Ry * Ry);
		Rx /= Rl; Ry /= Rl;
		const double Ux = Ry * Fz, Uy = -Rx * Fz, Uz = Rx * Fy - Ry * Fx;  // haut = droite × avant
		const double Tan = std::tan(0.5 * Cam.FovDeg * kPi / 180.0);

		std::vector<uint8_t> Img(size_t(Width) * size_t(Height) * 3);
		for (int J = 0; J < Height; ++J)
		{
			for (int I = 0; I < Width; ++I)
			{
				double X, Y, Cx, Cy, Cz;
				if (Cam.bOrtho)
				{
					X = Cam.X0 + (Cam.X1 - Cam.X0) * (I + 0.5) / Width;
					Y = Cam.Y1 - (Cam.Y1 - Cam.Y0) * (J + 0.5) / Height;
					Cx = 0.0; Cy = -0.35; Cz = 1.0;  // regard un peu incliné, de 1 m
					const double Cl = std::sqrt(Cx * Cx + Cy * Cy + Cz * Cz);
					Cx /= Cl; Cy /= Cl; Cz /= Cl;
				}
				else
				{
					const double Sx = (2.0 * (I + 0.5) / Width - 1.0) * Tan;
					const double Sy = (1.0 - 2.0 * (J + 0.5) / Height) * Tan * Height / Width;
					const double Dx = Fx + Rx * Sx + Ux * Sy, Dy = Fy + Ry * Sx + Uy * Sy, Dz = Fz + Uz * Sy;
					// Outil en 3D (devant le sol, ou devant le ciel).
					if (!gParts.empty())
					{
						const double O[3] = { Cam.Px, Cam.Py, Cam.Pz }, Dr[3] = { Dx, Dy, Dz };
						double Tb = Dz < -1e-6 ? -Cam.Pz / Dz : 1e30, Nb[3];
						int Which = -1;
						if (HitParts(O, Dr, Tb, Nb, Which))
						{
							const double Hp[3] = { O[0] + Dx * Tb + Nb[0] * 1e-4, O[1] + Dy * Tb + Nb[1] * 1e-4, O[2] + Dz * Tb + Nb[2] * 1e-4 };
							const double SunD[3] = { double(Sun.x), double(Sun.y), double(Sun.z) };
							double Ts = 1e30, Ns[3];
							int Ws = -1;
							const bool bShadow = HitParts(Hp, SunD, Ts, Ns, Ws);
							const double Lam = bShadow ? 0.0 : std::max(0.0, Dot3(Nb, SunD));
							const float Exposure = float(0.33 / std::sin(std::max(El, 0.1)));
							const LocalPart& Pt = gParts[size_t(Which)];
							auto Encode = [](double V) { return uint8_t(std::lround(255.0 * std::pow(std::min(1.0, std::max(0.0, V)), 1.0 / 2.2))); };
							uint8_t* Dp = &Img[(size_t(J) * Width + I) * 3];
							for (int K = 0; K < 3; ++K) Dp[K] = Encode(Pt.Albedo[K] * (Lam * Exposure * 2.2 + 0.03));
							continue;
						}
					}
					if (Dz >= -1e-6) { Img[(size_t(J) * Width + I) * 3 + 0] = 0; Img[(size_t(J) * Width + I) * 3 + 1] = 0; Img[(size_t(J) * Width + I) * 3 + 2] = 0; continue; }
					const double T = -Cam.Pz / Dz;
					X = Cam.Px + Dx * T; Y = Cam.Py + Dy * T;
					const double Dl = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
					Cx = -Dx / Dl; Cy = -Dy / Dl; Cz = -Dz / Dl;
				}
				const double Dist = Cam.bOrtho ? 1.0 : std::sqrt((X - Cam.Px) * (X - Cam.Px) + (Y - Cam.Py) * (Y - Cam.Py) + Cam.Pz * Cam.Pz);
				const CfHlsl::float2 UV(float((X - Ox) / W.SizeM), float((Y - Oy) / W.SizeM));
				const CfHlsl::float3 Pos = V3(X * 100.0 + 3000.0, Y * 100.0 + 3000.0, 0.0);
				const CfHlsl::float3 CamV = V3(Cx, Cy, Cz);

				// Remplaçant du nœud Regolith : albédo 0,12 ± grain, normale du grain (1 cm).
				const float Gn = CfHlsl::CleanFeelValueNoise(Pos / 3.0f);
				const float Ge = CfHlsl::CleanFeelValueNoise(Pos / 0.7f + CfHlsl::float3(0.37f, 0.0f, 0.0f));
				const float Gw = CfHlsl::CleanFeelValueNoise(Pos / 0.7f - CfHlsl::float3(0.37f, 0.0f, 0.0f));
				const float Gs = CfHlsl::CleanFeelValueNoise(Pos / 0.7f + CfHlsl::float3(0.0f, 0.37f, 0.0f));
				const float Gt = CfHlsl::CleanFeelValueNoise(Pos / 0.7f - CfHlsl::float3(0.0f, 0.37f, 0.0f));
				const float GrainFade = float(1.0 - std::min(1.0, Dist / 6.0));
				const CfHlsl::float3 N0 = CfHlsl::normalize(Up - East * ((Ge - Gw) * 0.45f * GrainFade) - North * ((Gs - Gt) * 0.45f * GrainFade));
				const float Clean = CfHlsl::CleanFeelMask(Tex, UV, Pos, P);
				// Comme MPC_Lune.Regolith_CleanDarken = -0,8 posé par la colle (sol nettoyé plus clair au loin aussi).
				const float Albedo = 0.12f * (0.9f + 0.2f * Gn) * (1.0f + 0.8f * Clean);
				CfHlsl::float3 Base(Albedo), OutBase, OutN;
				CfHlsl::CleanFeelSurface(Tex, UV, Pos, East, North, CamV, Sun, float(Dist * 100.0), Base, N0, P, OutBase, OutN);
				float Lambert = std::max(0.0f, CfHlsl::dot(OutN, Sun));
				if (!gParts.empty() && !Cam.bOrtho)
				{
					// Ombre de l'outil sur le sol.
					const double O[3] = { X, Y, 0.0005 }, SunD[3] = { double(Sun.x), double(Sun.y), double(Sun.z) };
					double Ts = 1e30, Ns[3];
					int Ws = -1;
					if (HitParts(O, SunD, Ts, Ns, Ws)) Lambert = 0.0f;
				}
				const float Exposure = float(0.33 / std::sin(std::max(El, 0.1)));
				Rgb C{ OutBase.x * Lambert * Exposure * 7.0f, OutBase.y * Lambert * Exposure * 7.0f, OutBase.z * Lambert * Exposure * 7.0f };
				auto Encode = [](float V) { return uint8_t(std::lround(255.0 * std::pow(std::min(1.0f, std::max(0.0f, V)), 1.0 / 2.2))); };
				uint8_t* D = &Img[(size_t(J) * Width + I) * 3];
				D[0] = Encode(C.R * 1.00f); D[1] = Encode(C.G * 0.98f); D[2] = Encode(C.B * 0.95f);
			}
		}
		FILE* F = std::fopen(Path.c_str(), "wb");
		if (!F) { std::printf("impossible d'écrire %s\n", Path.c_str()); return; }
		std::fprintf(F, "P6\n%d %d\n255\n", Width, Height);
		std::fwrite(Img.data(), 1, Img.size(), F);
		std::fclose(F);
		std::printf("écrit %s\n", Path.c_str());
	}
}

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : ".";
	int Div = 1;
	std::string Suffix;
	for (int A = 2; A < Argc; ++A)
	{
		const std::string Arg = Argv[A];
		if (Arg == "--petit") Div = 4;  // test rapide (CI)
		else if (Arg == "--profondeur" && A + 1 < Argc)
		{
			gDepthCm = std::atof(Argv[++A]);
			Suffix = "_" + std::string(Argv[A]) + "cm";
		}
	}
	Scene S;
	// 1. Balayette avec la vraie tête : 4 rangs de 25 cm en va-et-vient (rides « pelouse tondue »).
	S.Session(ToolId::HandBroom, 250, 200, 1, 0.6, -0.5, 20.0);
	// 2. Brosse à dents : bandes de 12 cm frottées 1, 2, 3 et 4 fois (2,5 / 5 / 7,5 / 10 mm).
	for (int Band = 0; Band < 4; ++Band)
	{
		const double Y = 0.25 + 0.22 * Band;
		for (int Pass = 0; Pass <= Band; ++Pass)
		{
			for (int K = 0; K < 6; ++K)
			{
				const double Yk = Y + 0.02 * K;
				if (Pass % 2 == 0) S.Line(1.55, Yk, 2.65, Yk, 20, ToolId::Toothbrush);
				else S.Line(2.65, Yk, 1.55, Yk, 20, ToolId::Toothbrush);
			}
		}
	}
	// 3. Un trait de brosse sinueux, frotté 4 fois (précision).
	for (int Pass = 0; Pass < 4; ++Pass)
	{
		for (int K = 0; K < 60; ++K)
		{
			const double X0 = 0.2 + 2.6 * K / 60.0, X1 = 0.2 + 2.6 * (K + 1) / 60.0;
			S.Line(X0, 1.55 + 0.08 * std::sin(X0 * 5.0), X1, 1.55 + 0.08 * std::sin(X1 * 5.0), 20, ToolId::Toothbrush);
		}
	}
	// 4. Un passage de balayette prédit (pas encore confirmé par l'hôte) : visible tout de suite.
	S.Line(0.2, 1.85, 1.2, 1.85, 250, ToolId::HandBroom, true);

	WindowFrame W;
	W.Origin = PanTest::At(S.L, kWinCX - 32.0, kWinCY - 32.0);
	W.East = S.L.East;
	W.North = S.L.North;
	W.SizeM = 64.0;
	W.Texels = 1600;
	FeelWindow FW;
	std::vector<uint8_t> Win;
	const Pan::CleanFeel::WindowStats St = FW.Fill(&S.Mask, &S.Traces, W, Win);
	std::printf("fenêtre : %u texels touchés, %u tracés, %u prédits ; masque : %.3f m² comptés, %zu texels entamés\n",
		St.TouchedTexels, St.TracedTexels, St.PredictedTexels, double(S.Mask.TeamCleanedCm2()) / 1e4, S.Mask.PartialTexelCount());

	Camera Eye;
	Eye.Px = 1.45; Eye.Py = -1.2; Eye.Pz = 1.7;
	Eye.Tx = 1.45; Eye.Ty = 1.1;
	Eye.FovDeg = 62.0;
	Render(Win, W, Eye, 11.0, 290.0, 1600 / Div, 1000 / Div, Dir + "/creuse_soleil11" + Suffix + ".ppm");
	Render(Win, W, Eye, 30.0, 240.0, 1600 / Div, 1000 / Div, Dir + "/creuse_soleil30" + Suffix + ".ppm");
	Camera Top;
	Top.bOrtho = true;
	Top.X0 = 1.45; Top.X1 = 2.75; Top.Y0 = 0.15; Top.Y1 = 1.05;
	Render(Win, W, Top, 11.0, 290.0, 1560 / Div, 1080 / Div, Dir + "/creuse_dessus" + Suffix + ".ppm");

	// Outil en 3D collé au curseur, en plein geste (brouillon du passage en cours compris).
	{
		Scene B;
		Pan::CleanFeel::ToolModel Model;
		B.FollowCursor(ToolId::Toothbrush, 20, 100, 4, 2.1, [](double T, double& AX, double& AY, double& FX, double& FY)
		{
			AX = 1.15 + 0.25 * (1.0 - std::cos(2.0 * M_PI * T / 1.2));
			AY = 0.60 + 0.02 * T;
			FX = 1.40; FY = 0.10;
		}, Model);
		B.SetParts(Model);
		FeelWindow BW;
		std::vector<uint8_t> BWin;
		BW.Fill(&B.Mask, &B.Traces, W, BWin);
		Camera C;
		C.Px = 1.18; C.Py = 0.18; C.Pz = 0.30;
		C.Tx = 1.45; C.Ty = 0.66;
		C.FovDeg = 48.0;
		Render(BWin, W, C, 25.0, 245.0, 1600 / Div, 1000 / Div, Dir + "/outil_brosse" + Suffix + ".ppm");
	}
	{
		Scene H;
		Pan::CleanFeel::ToolModel Model;
		H.FollowCursor(ToolId::HandBroom, 250, 200, 1, 3.0, [](double T, double& AX, double& AY, double& FX, double& FY)
		{
			FX = 1.4; FY = 0.0 + 0.12 * T;
			AX = 1.4 + 0.35 * std::sin(2.0 * M_PI * T / 1.5);
			AY = FY + 0.75;
		}, Model);
		H.SetParts(Model);
		FeelWindow HW;
		std::vector<uint8_t> HWin;
		HW.Fill(&H.Mask, &H.Traces, W, HWin);
		Camera C;
		C.Px = 0.85; C.Py = 0.05; C.Pz = 0.75;
		C.Tx = 1.45; C.Ty = 1.0;
		C.FovDeg = 52.0;
		Render(HWin, W, C, 25.0, 245.0, 1600 / Div, 1000 / Div, Dir + "/outil_balayette" + Suffix + ".ppm");
	}
	gParts.clear();
	return 0;
}
