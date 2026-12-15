// Pansélinos - Visière du hub (lot E0-20)
// Petits calculs partagés par la visière, le mur d'équipement et l'écran de l'Indice.
#include "UI/PanVisorHub.h"

#include "Map/PanMapText.h"

#include <cmath>

namespace Pan::Visor
{
	VisorText RocketName(const std::string& RocketKey)
	{
		if (RocketKey.empty()) return Ui("fusee.inconnue");
		return FromTable(TextTable::Ui, "fusee." + RocketKey);
	}

	VisorText DurationText(Ct::GameTimeMs Ms)
	{
		const int64_t S = Ms <= 0 ? 0 : (Ms + 999) / 1000;
		const int64_t Min = S / 60;
		const int64_t Sec = S % 60;
		return Ui(Sec < 10 ? "fmt.duree_0" : "fmt.duree", { Num(Min, 0), Num(Sec, 0) });
	}

	VisorText CreditsForPayload(Ct::MassG PayloadG, Ct::Amount PricePerKg)
	{
		// g × CA/kg = millièmes de Crédit : « 2,5 CA » pour 25 g à 100 CA/kg.
		const int64_t Milli = (PayloadG > 0 ? PayloadG : 0) * (PricePerKg > 0 ? PricePerKg : 0);
		return Ui("fmt.ca", { NumTrim(Milli, 3) });
	}

	VisorText MoonShareText(Ct::AreaCm2 Area)
	{
		// Mêmes chiffres que la carte et le globe (E0-19) : 12 décimales, tronquées, groupées par 3.
		return Literal(Pan::Map::FormatMoonPercent(Area));
	}

	double WrapDeg(double Deg)
	{
		double D = std::fmod(Deg, 360.0);
		if (D <= -180.0) D += 360.0;
		else if (D > 180.0) D -= 360.0;
		return D;
	}

	double BearingDeg(const Ct::Vec3d& From, const Ct::Vec3d& To)
	{
		const Ct::LocalXY L = Ct::ToLocalXY(From, To);
		if (L.EastM == 0.0 && L.NorthM == 0.0) return 0.0;
		double B = std::atan2(L.EastM, L.NorthM) * (180.0 / 3.14159265358979323846);
		if (B < 0.0) B += 360.0;
		return B;
	}
}
