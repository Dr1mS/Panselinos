// Pansélinos - Propreté (lot E0-1)
// Outils internes : géométrie des tuiles (flottant strict, PanCleanlinessGeometry.cpp),
// tracé entier par lignes de sous-échantillons, codage des instantanés.
#pragma once

#include "Cleanliness/PanCleanliness.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace Pan::Cleanliness::Detail
{
	using Pan::Contracts::CellId;
	using Pan::Contracts::ForbiddenZone;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::Vec3d;
	using Pan::Contracts::ZoneId;
	using Pan::Contracts::ZoneShape;

	constexpr int64_t kTileUnits = int64_t(kTexelsPerSide) * kSubUnitsPerTexel;  // côté de la tuile en unités
	constexpr double kTileHalfM = double(kTexelsPerSide) * double(kTexelSizeMm) / 2000.0;  // 15,36 m
	constexpr double kTileHalfDiagM = kTileHalfM * 1.4142135623730951;

	/** Sous-échantillons : motif « tour » sur une grille 8 × 8 du texel. */
	constexpr int64_t kSampleStep = kSubUnitsPerTexel / kSamplesPerTexel;  // 32
	constexpr int64_t SampleOffsetX(int K) { return kSampleStep / 2 + kSampleStep * K; }
	constexpr int64_t SampleOffsetY(int K) { return kSampleStep / 2 + kSampleStep * ((3 * K) % kSamplesPerTexel); }

	/** Quarts de couche déjà retirés du sous-échantillon K (couche entamée). */
	constexpr int PartialQuarters(uint16_t Partial, int K) { return int((Partial >> (2 * K)) & 3u); }

	/** Version d'instantané de tuile qui porte une couche entamée. */
	constexpr uint8_t kTileVersionPartial = 2;

	/** Couverture (0..255) d'un texel selon le nombre de sous-échantillons propres. */
	uint8_t CoverageOfBits(uint8_t Bits);

	/** Nombre de bits à 1. */
	int PopCount8(uint8_t Bits);

	struct IPoint
	{
		int64_t X = 0;
		int64_t Y = 0;
	};

	/** Intervalle entier fermé [Lo, Hi] ; vide si Lo > Hi. */
	struct IRange
	{
		int64_t Lo = 0;
		int64_t Hi = -1;
		bool IsEmpty() const { return Lo > Hi; }
		bool Contains(int64_t X) const { return X >= Lo && X <= Hi; }
	};

	constexpr int64_t kUnbounded = int64_t(1) << 60;

	inline int64_t FloorDiv(int64_t A, int64_t B)
	{
		int64_t Q = A / B;
		const int64_t R = A % B;
		if (R != 0 && ((R < 0) != (B < 0))) --Q;
		return Q;
	}

	inline int64_t CeilDiv(int64_t A, int64_t B)
	{
		int64_t Q = A / B;
		const int64_t R = A % B;
		if (R != 0 && ((R < 0) == (B < 0))) ++Q;
		return Q;
	}

	/** Racine carrée entière : plus grand R tel que R² <= V. */
	uint64_t ISqrt(uint64_t V);

	/** Restreint Range aux x entiers tels que A·x + C >= 0 (> 0 si bStrict). */
	void Constrain(IRange& Range, int64_t A, int64_t C, bool bStrict);

	// ------------------------------------------------------------------------
	// Géométrie d'une tuile (PanCleanlinessGeometry.cpp, flottant strict).
	// ------------------------------------------------------------------------

	struct TileGeom
	{
		MaskTileFrame Frame;
		CellId Cell = Pan::Contracts::kNoCell;  // cellule de propreté (niveau 11)
		double PlaneDistM = 0.0;                // Origin·Up : distance du plan au centre de la Lune
		Vec3d CenterM;                          // centre de la cellule de la tuile, sur la sphère de référence
		IPoint Quad[4];                         // cellule propriétaire, en unités, sens direct (s0t0, s1t0, s1t1, s0t1)
	};

	bool BuildTileGeom(MaskTileId Tile, TileGeom& Out);

	/** Projection centrale de P sur le plan de la tuile, en unités (plancher). */
	bool ProjectToTile(const TileGeom& Geom, const Vec3d& P, IPoint& Out);

	/** Point ramené sur la sphère de référence (même direction). */
	Vec3d OnReferenceSphere(const Vec3d& P);

	/** Distance (m) entre deux points lune-fixes. */
	double Distance(const Vec3d& A, const Vec3d& B);

	/** Valeurs finies (test sur les bits, insensible au mode /fp). */
	bool IsFiniteVec(const Vec3d& V);

	/** Implémentation de CleanlinessAuthority::WorldToTexel. */
	bool WorldToTexelImpl(const MaskTileFrame& Frame, const Vec3d& Where, double& OutX, double& OutY);

	/** Vrai si Where (ramené sur la sphère) est à moins de RadiusM du centre d'une tuile. */
	bool PointInLoadRange(const Vec3d& Where, const Vec3d& TileCenterM, double RadiusM);

	/** Grille de points (pas StepM) dans le disque de rayon RadiusM autour de Focus, sur la sphère. */
	void ResidencyScanPoints(const Vec3d& Focus, double RadiusM, double StepM, std::vector<Vec3d>& Out);

	/** Coins 3D de l'empreinte d'un passage. */
	void StrokeCorners(const Vec3d& From, const Vec3d& To, double HalfWidthM, Vec3d (&Out)[4]);

	/** Les 8 tuiles voisines (y compris sur une face voisine du cube). */
	void NeighborTiles(MaskTileId Tile, MaskTileId (&Out)[8]);

	/** Contrôles en double d'un passage : 0 = bon, 1 = mal formé, 2 = trop rapide. */
	int ClassifyStrokeGeometry(const Pan::Contracts::CleanStroke& Stroke, int32_t MaxHeadSpeedMmPerS, int32_t MaxWidthMm, double& OutLengthM);

	/** x de la ligne Y à l'intérieur de la cellule propriétaire. Bords bas et
	 *  gauche compris, bords haut et droit exclus. */
	IRange QuadRowRange(const IPoint (&Quad)[4], int64_t Y);

	// ------------------------------------------------------------------------
	// Zones interdites ramenées dans le plan d'une tuile.
	// ------------------------------------------------------------------------

	struct TileZone
	{
		ZoneId Zone = 0;
		ZoneShape Shape = ZoneShape::Circle;
		IPoint Center;
		uint64_t Radius2 = 0;   // cercle
		int64_t MinY = 0;
		int64_t MaxY = 0;
		int NumVertices = 0;    // polygone
		IPoint Vertices[Pan::Contracts::kMaxZoneVertices];
	};

	/** Faux si la zone ne touche pas le carré de la tuile. */
	bool MakeTileZone(const TileGeom& Geom, const ForbiddenZone& Zone, TileZone& Out);

	/** Ajoute à Out les intervalles de x de la ligne Y dans la zone. */
	void ZoneRowRanges(const TileZone& Zone, int64_t Y, std::vector<IRange>& Out);

	// ------------------------------------------------------------------------
	// Empreinte d'un passage : rectangle balayé par une tête de largeur W,
	// perpendiculaire au déplacement, de P0 à P1. Avec u = direction du passage
	// (vecteur entier de norme kDirScale, calculé en double puis arrondi), un
	// point Q est dedans si 0 <= (Q-P0)·u < (P1-P0)·u et |(Q-P0) × u| <= hw·kDirScale.
	// Deux passages enchaînés sur une même droite ont le même u : la ligne qui
	// les sépare est la même, sans trou ni recouvrement, même pour des passages
	// très courts et très larges (aspirateur à 60 Hz : 1,3 cm × 1 m).
	// ------------------------------------------------------------------------

	constexpr int64_t kDirScale = int64_t(1) << 16;

	struct Footprint
	{
		IPoint P0;
		IPoint P1;
		int64_t Ux = 0;
		int64_t Uy = 0;
		int64_t AlongEnd = 0;   // (P1 - P0)·u
		int64_t HalfWidth = 0;  // unités
		int64_t PerpMax = 0;    // HalfWidth × kDirScale
	};

	/** Direction du passage dans le plan de la tuile, norme kDirScale (flottant strict). */
	bool StrokeDirection(const TileGeom& Geom, const Vec3d& From, const Vec3d& To, int64_t& OutUx, int64_t& OutUy);

	/** Faux si l'empreinte est vide (longueur ou largeur nulle). */
	bool MakeFootprint(const IPoint& P0, const IPoint& P1, int64_t Ux, int64_t Uy, int64_t HalfWidthUnits, Footprint& Out);
	IRange FootprintRowRange(const Footprint& F, int64_t Y);

	// ------------------------------------------------------------------------
	// Octets petit-boutistes et instantanés de tuile.
	// ------------------------------------------------------------------------

	class ByteWriter
	{
	public:
		explicit ByteWriter(std::vector<uint8_t>& InOut) : Out(InOut) {}
		void U8(uint8_t V) { Out.push_back(V); }
		void U16(uint16_t V) { U32Bytes(uint32_t(V), 2); }
		void U32(uint32_t V) { U32Bytes(V, 4); }
		void U64(uint64_t V) { for (int I = 0; I < 8; ++I) Out.push_back(uint8_t((V >> (8 * I)) & 0xFFu)); }
		void I64(int64_t V) { U64(uint64_t(V)); }
		void VarU(uint64_t V)
		{
			while (V >= 0x80u)
			{
				Out.push_back(uint8_t((V & 0x7Fu) | 0x80u));
				V >>= 7;
			}
			Out.push_back(uint8_t(V));
		}
		void Bytes(const uint8_t* Data, size_t Size) { Out.insert(Out.end(), Data, Data + Size); }

	private:
		void U32Bytes(uint32_t V, int N) { for (int I = 0; I < N; ++I) Out.push_back(uint8_t((V >> (8u * unsigned(I))) & 0xFFu)); }

		std::vector<uint8_t>& Out;
	};

	class ByteReader
	{
	public:
		ByteReader(const uint8_t* InData, size_t InSize) : Data(InData), Size(InSize) {}
		bool Ok() const { return bOk; }
		size_t Pos() const { return At; }
		bool AtEnd() const { return At == Size; }
		/** Octets déjà lus, de Start à la position courante. */
		const uint8_t* Base() const { return Data; }
		uint8_t U8() { if (!Need(1)) return 0; return Data[At++]; }
		uint16_t U16() { return uint16_t(Fixed(2)); }
		uint32_t U32() { return uint32_t(Fixed(4)); }
		uint64_t U64() { return Fixed(8); }
		int64_t I64() { return int64_t(U64()); }
		uint64_t VarU()
		{
			uint64_t V = 0;
			for (int Shift = 0; Shift < 64; Shift += 7)
			{
				const uint8_t B = U8();
				if (!bOk) return 0;
				V |= uint64_t(B & 0x7Fu) << Shift;
				if ((B & 0x80u) == 0) return V;
			}
			bOk = false;
			return 0;
		}
		const uint8_t* Bytes(size_t N)
		{
			if (!Need(N)) return nullptr;
			const uint8_t* R = Data + At;
			At += N;
			return R;
		}

	private:
		bool Need(size_t N)
		{
			if (!bOk || Size - At < N) { bOk = false; return false; }
			return true;
		}
		uint64_t Fixed(int N)
		{
			if (!Need(size_t(N))) return 0;
			uint64_t V = 0;
			for (int I = 0; I < N; ++I) V |= uint64_t(Data[At + size_t(I)]) << (8 * I);
			At += size_t(N);
			return V;
		}

		const uint8_t* Data;
		size_t Size;
		size_t At = 0;
		bool bOk = true;
	};

	/** Contenu d'une tuile, sous l'une de trois formes :
	 *  - brut : Samples (un octet de 8 sous-échantillons par texel) ;
	 *  - compressé : Packed (plages « longueur, octet », jamais uniforme) ;
	 *  - uniforme : Samples et Packed vides, tous les octets valent Uniform. */
	struct TileContent
	{
		std::vector<uint8_t> Samples;
		std::vector<uint8_t> Packed;
		uint8_t Uniform = 0;
		/** Couche entamée (passages répétés, voir CleanlinessConfig::QuartersPerPass) :
		 *  texel -> 2 bits par sous-échantillon (bits 2K et 2K+1), quarts de couche
		 *  déjà retirés (1 à 3) d'un sous-échantillon pas encore propre. Absent = 0.
		 *  Vide pour tous les outils qui retirent la couche d'un coup : les octets,
		 *  instantanés et empreintes sont alors ceux de la version 1. */
		std::map<uint32_t, uint16_t> Partial;

		bool IsRaw() const { return !Samples.empty(); }
		bool IsPacked() const { return Samples.empty() && !Packed.empty(); }
		bool IsUniform() const { return Samples.empty() && Packed.empty(); }
	};

	/** Instantané : « PCMT », version, géométrie du masque, tuile, révision,
	 *  plages (longueur, octet), [version 2 : couche entamée], empreinte FNV-1a
	 *  des octets bruts. Version 1 quand la couche entamée est vide. */
	void EncodeTile(MaskTileId Tile, uint32_t Revision, const TileContent& Content, std::vector<uint8_t>& Out);
	/** Le contenu décodé est compressé (ou uniforme). */
	bool DecodeTile(ByteReader& In, MaskTileId& OutTile, uint32_t& OutRevision, TileContent& OutContent);

	/** Empreinte canonique d'un contenu : même résultat pour les mêmes octets, quelle que soit la forme. */
	uint64_t ContentHash(const TileContent& Content);

	/** Forme brute (pour écrire). */
	void MakeRaw(TileContent& Content);
	/** Forme compressée, ou uniforme si tous les octets sont égaux. */
	void Pack(TileContent& Content);
	/** Ramène un contenu brut dont tous les octets sont égaux à sa forme uniforme. */
	void Compact(TileContent& Content);
	/** Octets bruts d'un contenu, quelle que soit sa forme (kTileBytes octets). */
	void Unpack(const TileContent& Content, std::vector<uint8_t>& Out);
	/** Vrai si au moins un sous-échantillon est propre ou entamé. */
	bool HasCleanSample(const TileContent& Content);
	/** Octets occupés en mémoire par le contenu. */
	size_t ContentBytes(const TileContent& Content);
}
