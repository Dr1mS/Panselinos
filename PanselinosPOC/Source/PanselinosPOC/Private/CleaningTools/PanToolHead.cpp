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

		/** Jonctions (FollowFast::FullWidth) : longueur ajoutée au plus, en ‰ de
		 *  la longueur permise, sous la tolérance de E0-1 (1 250 ‰). */
		constexpr int64_t kJoinAllowancePermil = 150;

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
		if (bFollowing) return bHeadDown ? FollowPos : Anchor;
		return bHasRow ? RowPoint(ProgressUm) : Anchor;
	}

	bool ToolHead::MakeFollowStroke(HeadStroke& S) const
	{
		const Vec3d Chord = Sub(FollowPos, FollowFrom);
		const double ChordM = PanGround::DetMath::Sqrt(Dot(Chord, Chord));
		const int64_t ChordUm = static_cast<int64_t>(ChordM * 1e6);
		if (ChunkMs == 0 || ChordUm <= 0 || FollowWidthMm <= 0 || FollowSpeedUmPerMs <= 0) return false;
		// Débit du GDD : largeur × longueur <= largeur de l'outil × vitesse × durée.
		const int64_t AllowedUm = FollowSpeedUmPerMs * int64_t(ChunkMs);  // longueur permise à pleine largeur
		S = HeadStroke{};
		S.From = FollowFrom;
		S.To = FollowPos;
		S.Up = FollowUp;
		S.WidthMm = FollowWidthMm;
		S.LengthUm = ChordUm;
		if (bFollowFull)
		{
			// Pleine largeur (décision du 15 décembre 2026). Au-delà du plafond de
			// vraisemblance, le trait est raccourci, toujours à pleine largeur.
			if (ChordUm > AllowedUm)
			{
				S.To = Add(FollowFrom, Scale(Chord, static_cast<double>(AllowedUm) / static_cast<double>(ChordUm)));
				S.LengthUm = AllowedUm;
			}
			// Jonction : recul de (largeur / 2) × |sin θ| sur le sens du passage
			// précédent, pour couvrir le coin extérieur du virage. Le recul
			// repasse surtout sur du propre (compté une seule fois par E0-1) ; il
			// peut donc prendre jusqu'à 15 % de la longueur permise en plus, sous
			// la tolérance de 25 % du contrôle de l'hôte (kSpeedTolerancePermil).
			const int64_t JoinAllowedUm = AllowedUm + AllowedUm * kJoinAllowancePermil / 1000;
			if (bJoin && S.LengthUm < JoinAllowedUm)
			{
				const Vec3d Dir = Scale(Chord, 1.0 / ChordM);
				const Vec3d C = Cross(JoinDir, Dir);
				const double SinTheta = PanGround::DetMath::Sqrt(Dot(C, C));
				int64_t BackUm = static_cast<int64_t>(static_cast<double>(FollowWidthMm) * 500.0 * SinTheta);
				if (BackUm > JoinAllowedUm - S.LengthUm) BackUm = JoinAllowedUm - S.LengthUm;
				if (BackUm > 0)
				{
					S.From = Sub(FollowFrom, Scale(Dir, static_cast<double>(BackUm) * 1e-6));
					S.LengthUm += BackUm;
				}
			}
			S.DurationMs = ChunkMs;
			return S.LengthUm > 0;
		}
		if (ChordUm > AllowedUm)
		{
			// Geste plus rapide que l'outil : trait plus fin, même aire par seconde.
			const int64_t Narrow = int64_t(FollowWidthMm) * AllowedUm / ChordUm;
			const LengthMm MinW = FollowMinWidthMm > 0 && FollowMinWidthMm < FollowWidthMm ? FollowMinWidthMm : FollowWidthMm;
			if (Narrow >= int64_t(MinW))
			{
				S.WidthMm = static_cast<LengthMm>(Narrow);
			}
			else
			{
				// Plus fin que le minimum : trait minimal, raccourci (pointillé).
				const int64_t KeepUm = int64_t(FollowWidthMm) * AllowedUm / int64_t(MinW);
				S.WidthMm = MinW;
				S.To = Add(FollowFrom, Scale(Chord, static_cast<double>(KeepUm) / static_cast<double>(ChordUm)));
				S.LengthUm = KeepUm;
			}
		}
		S.DurationMs = ChunkMs;
		return S.LengthUm > 0;
	}

	void ToolHead::EmitFollowChunk(uint32_t EndOffsetMs, std::vector<HeadStroke>& Out)
	{
		HeadStroke S;
		if (MakeFollowStroke(S))
		{
			S.EndOffsetMs = EndOffsetMs;
			Out.push_back(S);
			// Sens du passage parti, pour la jonction du suivant (sans le recul).
			Vec3d Dir;
			bJoin = Normalize(Sub(FollowPos, FollowFrom), Dir);
			if (bJoin) JoinDir = Dir;
		}
		FollowFrom = FollowPos;
		ChunkMs = 0;
	}

	Vec3d ToolHead::HeadDirection() const
	{
		if (bFollowing) return FollowDir;
		return Scale(Right, static_cast<double>(RowDir));
	}

	bool ToolHead::PendingStroke(HeadStroke& Out) const
	{
		if (bFollowing) return bHeadDown && MakeFollowStroke(Out);
		if (!bWasAction || !bHasRow || ChunkMs == 0 || ProgressUm <= ChunkStartUm) return false;
		Out = HeadStroke{};
		Out.From = RowPoint(ChunkStartUm);
		Out.To = RowPoint(ProgressUm);
		Out.Up = Up;
		Out.WidthMm = RowWidthMm;
		Out.DurationMs = ChunkMs;
		Out.LengthUm = ProgressUm - ChunkStartUm;
		return true;
	}

	void ToolHead::TickFollow(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params, uint32_t DtMs, std::vector<HeadStroke>& Out)
	{
		if (!bFollowing)
		{
			// Passage du motif au suivi du curseur : le motif est oublié.
			EmitChunk(0, Out);
			bHasPattern = false;
			bHasRow = false;
			bFollowing = true;
			bHeadDown = false;
		}
		auto Lift = [&](uint32_t At)
		{
			EmitFollowChunk(At, Out);
			bHeadDown = false;
			bJoin = false;
		};
		if (!Input.bAction || Spec.WidthMm <= 0 || Spec.HeadSpeedMmPerS <= 0 || Params.MaxStrokeMs == 0)
		{
			Lift(0);
			// Tête levée : elle survole quand même le curseur (HeadPosition), pour
			// que l'outil en 3D montre où il frottera avant le clic.
			if (Input.bHasAim) Anchor = Input.Aim;
			bWasAction = false;
			return;
		}
		bWasAction = true;

		Vec3d UpNow;
		if (!(Input.bHasGroundUp && Normalize(Input.GroundUp, UpNow)))
		{
			if (!Normalize(Input.Feet, UpNow)) UpNow = Vec3d{ 0.0, 0.0, 1.0 };
		}
		Vec3d FwdNow;
		if (!Normalize(Flatten(Input.Facing, UpNow), FwdNow)) FwdNow = Vec3d{ 0.0, 0.0, 0.0 };
		const Vec3d Target = Input.bHasAim ? Input.Aim : Add(Input.Feet, Scale(FwdNow, static_cast<double>(Params.AimDistanceMm) * 1e-3));
		Anchor = Target;

		// Hors de portée (curseur trop loin des pieds) : la tête se lève.
		const Vec3d FromFeet = Flatten(Sub(Target, Input.Feet), UpNow);
		const double MaxReachM = static_cast<double>(Params.FollowReachMm) * 1e-3;
		if (Dot(FromFeet, FromFeet) > MaxReachM * MaxReachM)
		{
			Lift(0);
			return;
		}
		// Même plafond que le motif : HeadSpeed × PassesPerRow (ToolHost::LimitsFor).
		const bool bFull = Params.Fast == FollowFast::FullWidth;
		const int64_t SpeedUmPerMs = int64_t(Spec.HeadSpeedMmPerS) * int64_t(Params.PassesPerRow > 0 ? Params.PassesPerRow : 1);
		if (!bHeadDown || Spec.WidthMm != FollowWidthMm || SpeedUmPerMs != FollowSpeedUmPerMs || bFull != bFollowFull)
		{
			EmitFollowChunk(0, Out);
			FollowPos = Target;
			FollowFrom = Target;
			FollowUp = UpNow;
			FollowWidthMm = Spec.WidthMm;
			FollowSpeedUmPerMs = SpeedUmPerMs;
			bFollowFull = bFull;
			bHeadDown = true;
			bJoin = false;
			FollowAimPrev = Target;
		}
		FollowMinWidthMm = Params.MinWidthMm;

		const Vec3d CursorStep = Sub(Target, FollowAimPrev);
		FollowAimPrev = Target;
		const double JumpM = static_cast<double>(Params.JumpLiftMm) * 1e-3;
		if (Dot(CursorStep, CursorStep) > JumpM * JumpM)
		{
			// Saut du curseur : la tête se repose au curseur sans tracer la ligne.
			EmitFollowChunk(0, Out);
			FollowPos = Target;
			FollowFrom = Target;
			FollowUp = UpNow;
			bJoin = false;
			return;
		}
		Vec3d Step = Sub(Target, FollowPos);
		bool bTrailing = false;  // la tête n'atteint pas le curseur à cette trame
		if (bFull)
		{
			// Pleine largeur : la tête va vers le curseur sans dépasser la vitesse
			// de l'outil (1 µm de marge pour les arrondis : la corde d'un passage
			// ne dépasse jamais vitesse × durée, le contrôle de l'hôte passe).
			double DistM = PanGround::DetMath::Sqrt(Dot(Step, Step));
			const double LeashM = static_cast<double>(Params.LeashMm) * 1e-3;
			if (LeashM > 0.0 && DistM > LeashM)
			{
				// Trop loin derrière (sprint, coup de caméra ample) : la tête est
				// tirée sans frotter jusqu'à la laisse.
				EmitFollowChunk(0, Out);
				FollowPos = Sub(Target, Scale(Step, LeashM / DistM));
				FollowFrom = FollowPos;
				bJoin = false;
				Step = Sub(Target, FollowPos);
				DistM = LeashM;
			}
			const int64_t MaxStepUm = SpeedUmPerMs * int64_t(DtMs) - 1;
			const double MaxStepM = static_cast<double>(MaxStepUm > 0 ? MaxStepUm : 0) * 1e-6;
			if (DistM > MaxStepM)
			{
				Step = Scale(Step, MaxStepM / DistM);
				bTrailing = true;
			}
		}
		const double StepM2 = Dot(Step, Step);
		// Le passage en cours part avant cette trame s'il durerait trop, ou si le
		// geste tourne : un passage est un segment droit, le trait suit la courbe.
		if (ChunkMs > 0)
		{
			bool bCut = ChunkMs + DtMs > Params.MaxStrokeMs;
			const Vec3d Chord = Sub(FollowPos, FollowFrom);
			const double ChordM2 = Dot(Chord, Chord);
			if (!bCut && ChordM2 > 1e-6 && StepM2 > 2.5e-7)
			{
				const double CosBend = PanGround::DetMath::Cos(static_cast<double>(Params.BendDeg) * 3.14159265358979323846 / 180.0);
				const double C = Dot(Chord, Step);
				bCut = C <= 0.0 || C * C < CosBend * CosBend * ChordM2 * StepM2;
			}
			if (bCut) EmitFollowChunk(0, Out);
		}
		if (StepM2 > 1e-8)
		{
			Vec3d Dir;
			if (Normalize(Flatten(Step, UpNow), Dir)) FollowDir = Dir;
		}
		FollowPos = bTrailing ? Add(FollowPos, Step) : Target;
		FollowUp = UpNow;
		ChunkMs += DtMs;
		if (FollowPos.X == FollowFrom.X && FollowPos.Y == FollowFrom.Y && FollowPos.Z == FollowFrom.Z)
		{
			// Curseur immobile : rien à envoyer, la durée repart de zéro.
			ChunkMs = 0;
			return;
		}
		if (ChunkMs >= Params.MaxStrokeMs) EmitFollowChunk(DtMs, Out);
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
		if (Params.Mode == HeadMode::FollowAim)
		{
			TickFollow(Input, Spec, Params, DtMs, Out);
			return;
		}
		if (bFollowing)
		{
			EmitFollowChunk(0, Out);
			bFollowing = false;
			bHeadDown = false;
		}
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
