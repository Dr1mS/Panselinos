// Pansélinos - Ressenti du nettoyage : l'outil en 3D sous le curseur.
// Voir Public/CleanFeel/PanCleanFeel.h. Formes et couleurs : PROPOSITIONS
// (tools/cleanfeel/README.md) ; la largeur est celle de l'outil effectif.
#include "CleanFeel/PanCleanFeel.h"

#include <algorithm>
#include <cmath>

namespace Pan::CleanFeel
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;

		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }
		Vec3d Cross(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
		double Len(const Vec3d& A) { return std::sqrt(Dot(A, A)); }
		Vec3d Norm(const Vec3d& A, const Vec3d& Fallback)
		{
			const double L = Len(A);
			return L > 1e-9 ? Scale(A, 1.0 / L) : Fallback;
		}
		Vec3d Flatten(const Vec3d& V, const Vec3d& N) { return Sub(V, Scale(N, Dot(V, N))); }

		struct Rgb { uint8_t R, G, B; };

		/** Dimensions en mm (Proposition). Bristle = poils (ou lèvre de la buse),
		 *  Stock = bois / plastique qui les tient, Handle = manche (ou tube). */
		struct Shape
		{
			double BristleLen, BristleH;
			double StockLen, StockH, StockExtraW;
			double HandleLen, HandleW, HandleT, HandleTiltDeg;
			double MaxShearDeg;
			Rgb Bristle, Stock, Handle;
		};

		Shape ShapeOf(ToolId Tool)
		{
			switch (Tool)
			{
			case ToolId::Toothbrush:
				return Shape{ 14, 11, 20, 5, 4, 170, 10, 6, 22, 18, { 228, 236, 245 }, { 40, 160, 170 }, { 40, 160, 170 } };
			case ToolId::HandBroom:
				return Shape{ 30, 45, 40, 25, 10, 280, 24, 20, 28, 14, { 196, 160, 98 }, { 120, 82, 46 }, { 120, 82, 46 } };
			case ToolId::PushBroom:
				return Shape{ 50, 70, 60, 40, 0, 1300, 28, 28, 42, 10, { 70, 70, 72 }, { 205, 112, 40 }, { 175, 175, 180 } };
			case ToolId::BackpackVacuum:
				return Shape{ 60, 20, 90, 50, 20, 1100, 45, 45, 40, 0, { 45, 45, 50 }, { 212, 212, 218 }, { 150, 150, 156 } };
			default:
				return Shape{ 14, 11, 20, 5, 4, 170, 10, 6, 22, 18, { 228, 236, 245 }, { 40, 160, 170 }, { 40, 160, 170 } };
			}
		}

		ToolPart Part(ToolPart::Shape Kind, const Vec3d& C, const Vec3d& X, const Vec3d& Y, const Vec3d& Z, double HX, double HY, double HZ, Rgb Col)
		{
			ToolPart P;
			P.Kind = Kind;
			P.Center = C;
			P.AxisX = X; P.AxisY = Y; P.AxisZ = Z;
			P.HalfM = Vec3d{ HX, HY, HZ };
			P.R = Col.R; P.G = Col.G; P.B = Col.B;
			return P;
		}
	}

	void ToolModel::Update(const ToolModelInput& In, double DtS)
	{
		Out.clear();
		if (In.Tool == ToolId::None || In.WidthMm <= 0) { bHasLast = false; return; }
		const Vec3d Up = Norm(In.Up, Vec3d{ 0.0, 0.0, 1.0 });
		const double Dt = std::max(DtS, 1e-4);

		// Vitesse et sens du mouvement de la tête.
		if (bHasLast)
		{
			const Vec3d Step = Flatten(Sub(In.HeadPos, LastPos), Up);
			const double D = Len(Step);
			// Un saut (tête reposée ailleurs) ne compte pas comme une vitesse.
			const double V = D > 1.0 ? 0.0 : D / Dt;
			Speed += (V - Speed) * std::min(1.0, Dt * 20.0);
			if (D > 1e-4 && D <= 1.0) MoveDir = Scale(Step, 1.0 / D);
		}
		LastPos = In.HeadPos;
		bHasLast = true;

		// Axe du mouvement lissé, au signe près (frotter d'avant en arrière ne
		// fait pas tourner la tête de 180°). Au départ : en travers du regard.
		const Vec3d ToPlayer = Norm(Flatten(Sub(In.Feet, In.HeadPos), Up), Vec3d{ 0.0, 0.0, 0.0 });
		if (Len(Fwd) < 0.5) Fwd = Len(ToPlayer) > 0.5 ? ToPlayer : Norm(Flatten(Vec3d{ 1.0, 0.0, 0.0 }, Up), Vec3d{ 0.0, 1.0, 0.0 });
		Fwd = Norm(Flatten(Fwd, Up), Fwd);
		if (In.bWorking && Speed > 0.02 && Len(MoveDir) > 0.5)
		{
			const Vec3d Target = Dot(MoveDir, Fwd) < 0.0 ? Scale(MoveDir, -1.0) : MoveDir;
			Fwd = Norm(Add(Fwd, Scale(Sub(Target, Fwd), std::min(1.0, Dt * 18.0))), Fwd);
		}
		Side = Norm(Cross(Up, Fwd), Vec3d{ 0.0, 1.0, 0.0 });
		const Vec3d Ahead = Norm(Cross(Side, Up), Fwd);  // = Fwd, bien orthogonal

		Lift += ((In.bWorking ? 0.0 : 1.0) - Lift) * std::min(1.0, Dt * 25.0);

		const Shape S = ShapeOf(In.Tool);
		const double W = double(In.WidthMm) * 1e-3;
		const Vec3d Base = Add(In.HeadPos, Scale(Up, 0.03 * Lift));

		// Poils couchés vers l'arrière du mouvement : leur pied traîne, le haut avance.
		const double Ratio = In.MaxSpeedMps > 0.0 ? std::min(1.0, Speed / In.MaxSpeedMps) : 0.0;
		const double Shear = S.MaxShearDeg * kPi / 180.0 * Ratio * (1.0 - Lift);
		const double Sign = Dot(MoveDir, Ahead) >= 0.0 ? 1.0 : -1.0;
		const Vec3d BristleUp = Norm(Add(Scale(Up, std::cos(Shear)), Scale(Ahead, Sign * std::sin(Shear))), Up);
		const Vec3d BristleFwd = Norm(Cross(Side, BristleUp), Ahead);
		const double BH = S.BristleH * 1e-3;
		Out.push_back(Part(ToolPart::Shape::Box, Add(Base, Scale(BristleUp, 0.5 * BH)), BristleFwd, Side, BristleUp,
			0.5 * S.BristleLen * 1e-3, 0.5 * W, 0.5 * BH, S.Bristle));

		// Monture, droite, posée sur le haut des poils.
		const Vec3d Top = Add(Base, Scale(BristleUp, BH));
		const double SH = S.StockH * 1e-3;
		Out.push_back(Part(ToolPart::Shape::Box, Add(Top, Scale(Up, 0.5 * SH)), Ahead, Side, Up,
			0.5 * S.StockLen * 1e-3, 0.5 * (W + S.StockExtraW * 1e-3), 0.5 * SH, S.Stock));

		// Manche : du haut de la monture vers le joueur, relevé.
		const double Tilt = S.HandleTiltDeg * kPi / 180.0;
		const Vec3d Toward = Len(ToPlayer) > 0.5 ? ToPlayer : Scale(Ahead, -1.0);
		const Vec3d HandleDir = Norm(Add(Scale(Toward, std::cos(Tilt)), Scale(Up, std::sin(Tilt))), Up);
		const Vec3d Attach = Add(Top, Scale(Up, SH));
		const Vec3d HX = Norm(Cross(HandleDir, Up), Side);
		const Vec3d HY = Norm(Cross(HandleDir, HX), Up);
		const double HL = S.HandleLen * 1e-3;
		Out.push_back(Part(ToolPart::Shape::Cylinder, Add(Attach, Scale(HandleDir, 0.5 * HL)), HX, HY, HandleDir,
			0.5 * S.HandleW * 1e-3, 0.5 * S.HandleT * 1e-3, 0.5 * HL, S.Handle));
	}
}
