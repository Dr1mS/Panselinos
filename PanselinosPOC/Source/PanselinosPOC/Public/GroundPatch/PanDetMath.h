// Pansélinos - GroundPatch
// Fonctions mathématiques déterministes.
//
// Les fonctions transcendantes de la bibliothèque C (sin, atan2, exp, pow...)
// ne sont pas garanties identiques d'une machine à l'autre : le CRT de MSVC
// choisit par exemple un chemin FMA3 selon le processeur. Tout ce qui influe sur
// la géométrie du patch passe donc par ces fonctions, écrites uniquement avec
// + - * / et sqrt (arrondis exacts IEEE-754), dans un ordre fixe.
//
// Précision visée : quelques ulp, largement assez pour de la géométrie. Ce qui
// compte ici est que le résultat soit le même partout, pas qu'il soit le mieux
// arrondi.
#pragma once

#include <cstdint>

namespace PanGround
{
namespace DetMath
{
	constexpr double kPi = 3.141592653589793238462643383279502884;
	constexpr double kHalfPi = 1.570796326794896619231321691639751442;
	constexpr double kTwoPi = 6.283185307179586476925286766559005768;
	constexpr double kDegToRad = 0.017453292519943295769236907684886127;
	constexpr double kRadToDeg = 57.29577951308232087679815481410517033;

	double Floor(double X);
	double Sqrt(double X);

	void SinCos(double X, double& OutSin, double& OutCos);
	double Sin(double X);
	double Cos(double X);
	double Tan(double X);
	double Atan(double X);
	double Atan2(double Y, double X);
	double Asin(double X);

	double Exp(double X);
	double Log(double X);
	/** X > 0 seulement. */
	double Pow(double X, double Y);
	double Cbrt(double X);

	/** Vecteur unitaire lune-fixe depuis latitude/longitude en degrés
	 *  (X vers lat 0 / lon 0, Y vers lon 90°E, Z vers le pôle Nord). */
	void LatLonToUnit(double LatDeg, double LonDeg, double Out[3]);
	/** Inverse de LatLonToUnit. Le vecteur n'a pas besoin d'être normé. */
	void UnitToLatLon(const double V[3], double& OutLatDeg, double& OutLonDeg);
}

/** Mélangeur 64 bits (finaliseur SplitMix64). */
inline uint64_t PanMix64(uint64_t Z)
{
	Z += 0x9E3779B97F4A7C15ull;
	Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
	Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
	return Z ^ (Z >> 31);
}

/** Générateur pseudo-aléatoire déterministe (SplitMix64). */
struct PanRng
{
	uint64_t State;
	explicit PanRng(uint64_t Seed) : State(Seed) {}
	uint64_t Next()
	{
		State += 0x9E3779B97F4A7C15ull;
		uint64_t Z = State;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		return Z ^ (Z >> 31);
	}
	/** Uniforme dans [0, 1). Conversion entière exacte, pas d'arrondi dépendant de la machine. */
	double Uniform01() { return double(Next() >> 11) * (1.0 / 9007199254740992.0); }
};
}
