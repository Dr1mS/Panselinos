// Pansélinos - Ciel lunaire (lot C)
// Calculs du ciel en C++ pur (sans Unreal), testables hors moteur : tools/sky/test_skymath.cpp.
//
// Repère « ME » : repère lunaire fixe Mean Earth / axe polaire, celui des cartes LOLA/SLDEM et de
// la georeference Cesium du POC (droitier, +X = longitude 0 latitude 0, +Z = pôle nord lunaire).
// Toutes les distances sont en mètres, les angles en degrés sauf mention contraire.
//
// Ce qui vient du GDD v0.9 : Terre fixe dans le ciel d'un lieu (§2.6), absente de la face cachée,
// ciel noir, étoiles visibles seulement dans l'ombre profonde et la nuit (§6), compression du
// temps ×60 par défaut (§2.6), albédo géométrique de la Terre 0,434 (§1, fiche NSSDC).
// Tout le reste (modèle de magnitude limite, éblouissement, adaptation) est une PROPOSITION.
#pragma once

namespace PanSky
{
	constexpr double kPi = 3.141592653589793238462643383279502884;
	constexpr double kDegToRad = kPi / 180.0;
	constexpr double kRadToDeg = 180.0 / kPi;

	// Constantes physiques (sources dans le README du lot).
	constexpr double kMoonRadiusM = 1737400.0;        // rayon de référence LOLA/SLDEM
	constexpr double kEarthMoonDistanceM = 384400.0e3; // demi-grand axe de l'orbite lunaire (NSSDC)
	constexpr double kEarthRadiusM = 6371.0e3;         // rayon moyen volumétrique (NSSDC)
	constexpr double kSunAngularRadiusDeg = 0.2666;    // 1 AU
	constexpr double kSunIlluminanceLux = 128000.0;    // éclairement solaire hors atmosphère, ~1 AU
	constexpr double kEarthGeometricAlbedo = 0.434;    // NSSDC, cité au GDD §1
	constexpr double kMoonNormalAlbedo = 0.12;         // ordre de grandeur du sol (GDD §1 : 0,12)
	constexpr double kObliquityDeg = 23.4393;          // obliquité de l'écliptique J2000
	constexpr double kLowestTerrainM = -9200.0;        // point le plus bas de la Lune (~ -9,1 km)

	struct FVec3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		FVec3() = default;
		FVec3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
		FVec3 operator+(const FVec3& B) const { return FVec3(X + B.X, Y + B.Y, Z + B.Z); }
		FVec3 operator-(const FVec3& B) const { return FVec3(X - B.X, Y - B.Y, Z - B.Z); }
		FVec3 operator*(double S) const { return FVec3(X * S, Y * S, Z * S); }
		FVec3 operator-() const { return FVec3(-X, -Y, -Z); }
	};
	double Dot(const FVec3& A, const FVec3& B);
	FVec3 Cross(const FVec3& A, const FVec3& B);
	double Length(const FVec3& A);
	FVec3 Normalize(const FVec3& A);
	/** Angle entre deux directions, degrés. */
	double AngleDeg(const FVec3& A, const FVec3& B);

	/** Matrice 3×3 (lignes). Apply(v) = M·v. */
	struct FMat3
	{
		FVec3 R0, R1, R2;
		FVec3 Apply(const FVec3& V) const { return FVec3(Dot(R0, V), Dot(R1, V), Dot(R2, V)); }
		FMat3 operator*(const FMat3& B) const;
		static FMat3 Identity();
		/** Rotation active d'angle A (degrés) autour de X / Z (sens direct). */
		static FMat3 RotX(double ADeg);
		static FMat3 RotZ(double ADeg);
	};

	// ---------------------------------------------------------------------------------------------
	// Temps et orientation du ciel
	// ---------------------------------------------------------------------------------------------

	/** Jour julien d'une date UTC (calendrier grégorien). */
	double JulianDay(int Year, int Month, int Day, int Hour, int Minute, double Second);
	/** Temps sidéral moyen de Greenwich (degrés, [0, 360)), Meeus éq. 12.4. */
	double GmstDeg(double JulianDayUt);
	/** Longitude écliptique apparente du Soleil (degrés), Meeus chap. 25, précision ~0,01°. */
	double SolarLongitudeDeg(double JulianDay);

	/**
	 * Passage équatorial J2000 → ME. Le pôle lunaire est pris confondu avec le pôle de l'écliptique
	 * (écart réel 1,54°) et la libration est ignorée (Terre fixe, GDD §2.6). L'angle de rotation de la
	 * Lune vient de la cohérence avec le Soleil : longitude écliptique du Soleil (saison) moins sa
	 * longitude dans le repère ME (heure lunaire, donnée par le jeu).
	 */
	FMat3 EquatorialToMoonFixed(const FVec3& SunDirME, double SolarLongitudeDeg);

	/** Équatorial J2000 (ascension droite, déclinaison en degrés) → vecteur unitaire. */
	FVec3 EquatorialUnit(double RaDeg, double DecDeg);

	/** Position du centre de la Terre en ME (m) : fixe sur +X (pas de libration). */
	FVec3 EarthCenterME();

	/** Axes du repère terrestre (X Greenwich, Y 90° E, Z nord) exprimés en ME. */
	void EarthBodyAxesME(const FMat3& EqToME, double GmstDegrees, FVec3& OutX, FVec3& OutY, FVec3& OutZ);

	// ---------------------------------------------------------------------------------------------
	// Géométrie vue d'un observateur
	// ---------------------------------------------------------------------------------------------

	/** Direction et demi-diamètre apparent (degrés) de la Terre vue d'un point ME (m). */
	FVec3 EarthDirectionFrom(const FVec3& ObserverME, double& OutAngularRadiusDeg);

	/** Hauteur au-dessus de l'horizon local (degrés) et azimut (degrés depuis le nord vers l'est). */
	void HorizontalCoords(const FVec3& ObserverME, const FVec3& DirME, double& OutElevationDeg, double& OutAzimuthDeg);

	/** Vrai si le rayon Origine + t·Dir (t > 0) touche la sphère de rayon Radius centrée en 0. */
	bool RayHitsSphere(const FVec3& Origin, const FVec3& Dir, double Radius);

	/** Angle de phase de la Terre vue de la Lune (degrés, 0 = Terre pleine), à partir des directions. */
	double EarthPhaseAngleDeg(const FVec3& DirToEarth, const FVec3& DirToSun);
	/** Fraction éclairée du disque, (1 + cos(phase)) / 2. */
	double IlluminatedFraction(double PhaseAngleDeg);
	/** Fonction de phase d'une sphère lambertienne, 1 à phase nulle. */
	double LambertPhase(double PhaseAngleDeg);
	/** Clair de Terre au sol, éclairement normal (lux) pour un éclairement solaire donné. */
	double EarthshineLux(double PhaseAngleDeg, double SunLux = kSunIlluminanceLux);

	// ---------------------------------------------------------------------------------------------
	// Visibilité des étoiles (PROPOSITION, à régler sur captures)
	// ---------------------------------------------------------------------------------------------

	struct FStarVisibilityInput
	{
		double SunElevationDeg = 0.0;        // hauteur du Soleil vue de la caméra
		bool bCameraInSunlight = true;       // la caméra (le casque) reçoit le Soleil
		double ViewElevationDeg = 0.0;       // hauteur de la direction de visée au-dessus de l'horizon
		double VerticalFovDeg = 60.0;
		double ViewToSunDeg = 90.0;          // angle visée / Soleil
		bool bEarthVisible = false;
		double ViewToEarthDeg = 90.0;
		double EarthshineLux = 0.0;          // éclairement normal du clair de Terre (réel)
		double EarthElevationDeg = 0.0;
	};

	struct FStarVisibilityTuning
	{
		double LimitConstant = 1.5;          // m_lim = C - 1,25 log10(L_fond)
		double PeripheralFraction = 0.02;    // lumière diffuse du sol éclairé même hors du champ
		double DarkSkyLuminance = 2.0e-4;    // cd/m², fond noir (lumière zodiacale, Voie lactée)
		double MaxLimitingMagnitude = 6.5;   // limite de l'œil, et du catalogue BSC5
		double GlareMinAngleDeg = 1.5;
		double GlareMaxAngleDeg = 90.0;      // au-delà, reflets de visière : plafonné
	};

	/** Luminance de fond à laquelle l'œil est adapté (cd/m², valeurs réelles). */
	double AdaptationLuminance(const FStarVisibilityInput& In, const FStarVisibilityTuning& T = FStarVisibilityTuning());
	/** Magnitude limite de l'œil pour une luminance de fond (sans bonus). */
	double LimitingMagnitude(double BackgroundLuminance, const FStarVisibilityTuning& T = FStarVisibilityTuning());

	/**
	 * Adaptation progressive (log de la luminance) : vers le sombre lentement, vers le clair vite.
	 * Renvoie le nouveau log10.
	 */
	double AdaptLog10(double CurrentLog10, double TargetLog10, double DeltaSeconds,
		double DarkeningTimeConstant = 4.0, double BrighteningTimeConstant = 0.4);
}
