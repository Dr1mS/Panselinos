// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Tête d'outil (voir PanToolHead.h). Mode flottant strict (PanFloatModel.h du
// lot B) : le simulateur E0-5 et les tests obtiennent les mêmes passages quel
// que soit le mode flottant du fichier appelant.
#include "CleaningTools/PanToolHead.h"

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace Pan::CleaningTools
{
	namespace
	{
		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }
		Vec3d Cross(const Vec3d& A, const Vec3d& B)
		{
			return Vec3d{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
		}
		/** Vecteur unitaire, ou false si V est nul ou non fini. */
		bool Normalize(const Vec3d& V, Vec3d& Out)
		{
			const double L2 = Dot(V, V);
			if (!(L2 > 1e-24) || !(L2 < 1e300)) return false;
			const double L = PanGround::DetMath::Sqrt(L2);
			Out = Vec3d{ V.X / L, V.Y / L, V.Z / L };
			return true;
		}
		/** Composante de V dans le plan perpendiculaire à N (unitaire). */
		Vec3d Flatten(const Vec3d& V, const Vec3d& N) { return Sub(V, Scale(N, Dot(V, N))); }

		/** 30° : au-delà, le joueur a tourné et le motif repart du point visé. */
		constexpr double kCosReanchorAngle = 0.8660254037844386;
	}

	ToolHeadParams DefaultHeadParams(ToolId Tool)
	{
		// Proposition : rangs assez longs pour que le geste se lise (le sillon
		// fait plusieurs fois la largeur), portée d'un astronaute à genoux pour
		// la brosse, debout pour les autres.
		switch (Tool)
		{
		case ToolId::Toothbrush: return ToolHeadParams{ 300, 100, 300, 900, 500, 100 };
		case ToolId::HandBroom: return ToolHeadParams{ 1000, 300, 400, 1500, 700, 100 };
		case ToolId::PushBroom: return ToolHeadParams{ 1800, 600, 600, 2200, 1000, 100 };
		case ToolId::BackpackVacuum: return ToolHeadParams{ 2400, 1000, 800, 3000, 1300, 100 };
		default: return ToolHeadParams{};
		}
	}

	void ToolHead::Reset()
	{
		*this = ToolHead{};
	}

	Vec3d ToolHead::RowPoint(int64_t AtUm) const
	{
		const double Along = (static_cast<double>(AtUm) - 0.5 * static_cast<double>(RowLenUm)) * 1e-6 * static_cast<double>(RowDir);
		const Vec3d Center = Add(Anchor, Scale(Fwd, RowOffsetM));
		return Add(Center, Scale(Right, Along));
	}

	Vec3d ToolHead::HeadPosition() const
	{
		if (bFollowing) return FollowPos;
		return bHasRow ? RowPoint(ProgressUm) : Anchor;
	}

	void ToolHead::EmitFollowChunk(uint32_t EndOffsetMs, std::vector<HeadStroke>& Out)
	{
		const Vec3d D = Sub(FollowPos, FollowFrom);
		const double Len = PanGround::DetMath::Sqrt(Dot(D, D));
		if (FollowMs > 0 && Len > 1e-4)
		{
			HeadStroke S;
			S.From = FollowFrom;
			S.To = FollowPos;
			S.Up = FollowUp;
			S.WidthMm = FollowWidthMm;
			S.DurationMs = FollowMs;
			S.EndOffsetMs = EndOffsetMs;
			S.LengthUm = static_cast<int64_t>(Len * 1e6);
			Out.push_back(S);
		}
		FollowFrom = FollowPos;
		FollowMs = 0;
		bFollowHasDir = false;
	}

	void ToolHead::TickFollow(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params, uint32_t DtMs, std::vector<HeadStroke>& Out)
	{
		// Plan et point visé, comme StartRow ; borné à kFollowReachM des pieds.
		Vec3d UpFeet;
		if (!Normalize(Input.Feet, UpFeet)) return;
		Vec3d UpNow;
		if (!(Input.bHasGroundUp && Normalize(Input.GroundUp, UpNow))) UpNow = UpFeet;
		Vec3d FwdNow;
		if (!Normalize(Flatten(Input.Facing, UpFeet), FwdNow)) FwdNow = Vec3d{ 0.0, 0.0, 0.0 };
		const double AimDistM = static_cast<double>(Params.AimDistanceMm) * 1e-3;
		Vec3d Target = Input.bHasAim ? Input.Aim : Add(Input.Feet, Scale(FwdNow, AimDistM));
		const Vec3d FromFeet = Sub(Target, Input.Feet);
		const Vec3d Flat = Flatten(FromFeet, UpFeet);
		const double FlatLen = PanGround::DetMath::Sqrt(Dot(Flat, Flat));
		if (FlatLen > kFollowReachM) Target = Add(Input.Feet, Scale(FromFeet, kFollowReachM / FlatLen));

		bFollowing = true;
		if (!Input.bAction || Spec.WidthMm <= 0 || Spec.HeadSpeedMmPerS <= 0)
		{
			// Relâché : le passage entamé part tout de suite ; l'anneau montre où la brosse se posera.
			if (bFollowHead) EmitFollowChunk(0, Out);
			bFollowHead = false;
			FollowPos = Target;
			return;
		}
		if (!bFollowHead || FollowWidthMm != Spec.WidthMm)
		{
			// Appui (ou changement d'outil) : la tête se pose sur le point visé, sans frotter.
			if (bFollowHead) EmitFollowChunk(0, Out);
			bFollowHead = true;
			FollowPos = Target;
			FollowFrom = Target;
			FollowUp = UpNow;
			FollowMs = 0;
			bFollowHasDir = false;
			FollowWidthMm = Spec.WidthMm;
			return;
		}

		// La tête rejoint le point visé, au plus à la vitesse de l'outil (× passages par rang, comme
		// le motif : débit du GDD). 2 % de marge sous la limite de l'hôte (contrôle TooFast).
		const double Speed = static_cast<double>(Spec.HeadSpeedMmPerS) * static_cast<double>(Params.PassesPerRow > 0 ? Params.PassesPerRow : 1) * 1e-3 * 0.98;
		const double MaxStepM = Speed * static_cast<double>(DtMs) * 1e-3;
		const Vec3d Delta = Sub(Target, FollowPos);
		const double Dist = PanGround::DetMath::Sqrt(Dot(Delta, Delta));
		Vec3d Next = Target;
		if (Dist > MaxStepM) Next = Add(FollowPos, Scale(Delta, MaxStepM / Dist));

		// Un passage est un segment droit : on le coupe quand la tête tourne (frotter en va-et-vient),
		// et au plus tous les MaxStrokeMs (effet au sol rapide).
		Vec3d StepDir;
		if (Normalize(Sub(Next, FollowPos), StepDir))
		{
			if (bFollowHasDir && Dot(StepDir, FollowDir) < 0.9063077870366499)  // 25°
			{
				EmitFollowChunk(0, Out);
			}
			if (!bFollowHasDir)
			{
				FollowDir = StepDir;
				bFollowHasDir = true;
			}
		}
		FollowPos = Next;
		FollowUp = UpNow;
		FollowMs += DtMs;
		if (FollowMs >= Params.MaxStrokeMs)
		{
			EmitFollowChunk(DtMs, Out);
		}
	}

	void ToolHead::EmitChunk(uint32_t EndOffsetMs, std::vector<HeadStroke>& Out)
	{
		if (ChunkMs == 0 || ProgressUm <= ChunkStartUm)
		{
			ChunkStartUm = ProgressUm;
			ChunkMs = 0;
			return;
		}
		HeadStroke S;
		S.From = RowPoint(ChunkStartUm);
		S.To = RowPoint(ProgressUm);
		S.Up = Up;
		S.WidthMm = RowWidthMm;
		S.DurationMs = ChunkMs;
		S.EndOffsetMs = EndOffsetMs;
		S.LengthUm = ProgressUm - ChunkStartUm;
		Out.push_back(S);
		ChunkStartUm = ProgressUm;
		ChunkMs = 0;
	}

	bool ToolHead::IsPatternStillValid(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params) const
	{
		Vec3d UpNow;
		if (!Normalize(Input.Feet, UpNow)) return false;
		Vec3d FwdNow;
		if (!Normalize(Flatten(Input.Facing, UpNow), FwdNow)) return true;  // regard vertical : rien ne dit qu'il a tourné
		if (Dot(FwdNow, Fwd) < kCosReanchorAngle) return false;
		const double AimDistM = static_cast<double>(Params.AimDistanceMm) * 1e-3;
		const Vec3d Aim = Input.bHasAim ? Input.Aim : Add(Input.Feet, Scale(FwdNow, AimDistM));
		const Vec3d Center = Add(Anchor, Scale(Fwd, RowOffsetM));
		const Vec3d ToAim = Flatten(Sub(Aim, Center), UpNow);
		const double SpanM = static_cast<double>(Input.bPrecision ? Params.PrecisionSpanMm : Params.SpanMm) * 1e-3;
		const double WidthM = static_cast<double>(Spec.WidthMm) * 1e-3;
		const double AimTol = SpanM > 2.0 * WidthM ? SpanM : 2.0 * WidthM;
		return Dot(ToAim, ToAim) <= AimTol * AimTol;
	}

	void ToolHead::StartRow(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params)
	{
		// Plan du sol : normale donnée par la colle, sinon verticale de la sphère.
		Vec3d UpNow;
		if (!(Input.bHasGroundUp && Normalize(Input.GroundUp, UpNow)))
		{
			if (!Normalize(Input.Feet, UpNow)) UpNow = Vec3d{ 0.0, 0.0, 1.0 };
		}
		Vec3d FwdNow;
		if (!Normalize(Flatten(Input.Facing, UpNow), FwdNow))
		{
			// Regard vertical : on garde l'avancée précédente, sinon le nord local.
			if (!(bHasPattern && Normalize(Flatten(Fwd, UpNow), FwdNow)))
			{
				if (!Normalize(Flatten(Vec3d{ 0.0, 0.0, 1.0 }, UpNow), FwdNow)) FwdNow = Vec3d{ 1.0, 0.0, 0.0 };
			}
		}
		const double AimDistM = static_cast<double>(Params.AimDistanceMm) * 1e-3;
		const Vec3d Aim = Input.bHasAim ? Input.Aim : Add(Input.Feet, Scale(FwdNow, AimDistM));

		const LengthMm Span = Input.bPrecision ? Params.PrecisionSpanMm : Params.SpanMm;
		const double WidthM = static_cast<double>(Spec.WidthMm) * 1e-3;
		const double SpanM = static_cast<double>(Span) * 1e-3;

		// Passages répétés : le même rang, dans l'autre sens, tant qu'il en reste
		// et que le joueur vise toujours le même endroit.
		if (bHasPattern && RowPass + 1 < Params.PassesPerRow && RowSpanMm == Span)
		{
			const Vec3d Current = Add(Anchor, Scale(Fwd, RowOffsetM));
			const Vec3d ToAimNow = Flatten(Sub(Aim, Current), UpNow);
			const double AimTolNow = SpanM > 2.0 * WidthM ? SpanM : 2.0 * WidthM;
			if (Dot(FwdNow, Fwd) >= kCosReanchorAngle && Dot(ToAimNow, ToAimNow) <= AimTolNow * AimTolNow && Spec.WidthMm == RowWidthMm)
			{
				++RowPass;
				RowDir = -RowDir;
				RowLenUm = int64_t(Span) * 1000;
				ProgressUm = 0;
				ChunkStartUm = 0;
				ChunkMs = 0;
				bHasRow = true;
				return;
			}
		}
		RowPass = 0;

		bool bContinue = false;
		double NextOffsetM = 0.0;
		if (bHasPattern)
		{
			// Rang suivant : décalé de la demi-largeur de l'ancien plus la demi-largeur du nouveau.
			NextOffsetM = RowOffsetM + 0.5 * (static_cast<double>(RowWidthMm) + static_cast<double>(Spec.WidthMm)) * 1e-3;
			const Vec3d Candidate = Add(Anchor, Scale(Fwd, NextOffsetM));
			const double Reach = Dot(Flatten(Sub(Candidate, Input.Feet), UpNow), FwdNow);
			const double MaxReachM = static_cast<double>(Params.MaxReachMm) * 1e-3;
			const double MaxReachEffM = MaxReachM > AimDistM + 2.0 * WidthM ? MaxReachM : AimDistM + 2.0 * WidthM;
			const double MinReachM = static_cast<double>(Params.MinReachMm) * 1e-3;
			const Vec3d ToAim = Flatten(Sub(Aim, Candidate), UpNow);
			const double AimTol = SpanM > 2.0 * WidthM ? SpanM : 2.0 * WidthM;
			bContinue = Dot(FwdNow, Fwd) >= kCosReanchorAngle
				&& Reach >= MinReachM && Reach <= MaxReachEffM
				&& Dot(ToAim, ToAim) <= AimTol * AimTol;
		}

		if (bContinue)
		{
			++Row;
			RowOffsetM = NextOffsetM;
			RowDir = -RowDir;
		}
		else
		{
			Anchor = Aim;
			Fwd = FwdNow;
			Up = UpNow;
			Right = Cross(Fwd, Up);  // Fwd et Up unitaires et orthogonaux
			Row = 0;
			RowOffsetM = 0.0;
			RowDir = 1;
			bHasPattern = true;
			++Reanchors;
		}
		RowWidthMm = Spec.WidthMm;
		RowSpanMm = Span;
		RowLenUm = int64_t(Span) * 1000;
		ProgressUm = 0;
		ChunkStartUm = 0;
		ChunkMs = 0;
		bHasRow = true;
	}

	void ToolHead::Tick(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params, uint32_t DtMs, std::vector<HeadStroke>& Out)
	{
		if (Input.bFollowAim)
		{
			TickFollow(Input, Spec, Params, DtMs, Out);
			return;
		}
		bFollowing = false;
		if (!Input.bAction)
		{
			// Relâché : le passage entamé part tout de suite, la tête s'arrête.
			EmitChunk(0, Out);
			bWasAction = false;
			return;
		}
		if (!bWasAction)
		{
			bWasAction = true;
			// Nouvel appui : le motif ne reprend que si le joueur est resté au même endroit.
			if (bHasPattern && !IsPatternStillValid(Input, Spec, Params))
			{
				bHasPattern = false;
				bHasRow = false;
			}
		}
		if (Spec.WidthMm <= 0 || Spec.HeadSpeedMmPerS <= 0 || Params.SpanMm <= 0 || Params.PrecisionSpanMm <= 0 || Params.MaxStrokeMs == 0) return;

		// Passages répétés : la tête va PassesPerRow fois plus vite, pour que l'aire
		// finie par seconde reste largeur × HeadSpeedMmPerS (débit du GDD, décision du
		// 6 décembre 2026). 1 mm/s = 1 µm/ms.
		const int64_t SpeedUmPerMs = int64_t(Spec.HeadSpeedMmPerS) * int64_t(Params.PassesPerRow > 0 ? Params.PassesPerRow : 1);
		uint32_t Elapsed = 0;
		while (Elapsed < DtMs)
		{
			if (!bHasRow) StartRow(Input, Spec, Params);
			const uint32_t Remaining = DtMs - Elapsed;
			const int64_t LeftUm = RowLenUm - ProgressUm;
			const int64_t ToEndMs = (LeftUm + SpeedUmPerMs - 1) / SpeedUmPerMs;  // arrondi au-dessus
			const uint32_t ChunkLeft = Params.MaxStrokeMs > ChunkMs ? Params.MaxStrokeMs - ChunkMs : 1u;
			uint32_t Step = Remaining < ChunkLeft ? Remaining : ChunkLeft;
			if (ToEndMs < int64_t(Step)) Step = static_cast<uint32_t>(ToEndMs);
			if (Step == 0) Step = 1;  // garde-fou : LeftUm > 0 implique ToEndMs >= 1

			const int64_t Advance = int64_t(Step) * SpeedUmPerMs;
			ProgressUm += Advance < LeftUm ? Advance : LeftUm;
			ChunkMs += Step;
			Elapsed += Step;

			if (ProgressUm >= RowLenUm)
			{
				EmitChunk(Elapsed, Out);
				bHasRow = false;
			}
			else if (ChunkMs >= Params.MaxStrokeMs)
			{
				EmitChunk(Elapsed, Out);
			}
		}
	}
}

PAN_FP_STRICT_END
