// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Contrats 2 et 3 : passage d'outil et résultat de nettoyage ; autorité de
// propreté et lecture du masque fin.
//
// GDD §2.4 : un octet de propreté par cellule de la cube-sphère, un masque fin
// de 2 à 5 cm par texel autour des joueurs. GDD §4.1 : l'hôte de zone fait
// autorité sur la propreté.
//
// Chemin d'un passage : E0-3 découpe le geste en CleanStroke ; en coop, E0-10
// l'envoie à l'hôte ; l'hôte appelle ICleanAuthority::ApplyStroke avec les
// limites du joueur ; le résultat crédite la réserve (E0-3) ; l'hôte diffuse le
// passage accepté (ReplicatedStroke) aux joueurs proches, qui le rejouent sur
// leur copie du masque pour le rendu (E0-2).
#pragma once

#include "Contracts/PanContractsCore.h"
#include "Contracts/PanHeritage.h"
#include "Contracts/PanTools.h"

#include <vector>

namespace Pan::Contracts
{
	/** Un passage de la tête d'outil : segment From -> To parcouru en DurationMs.
	 *  Positions au sol, lune-fixes ; Up = normale du sol vue par le client. */
	struct CleanStroke
	{
		CommandId Id;              // séquence du canal « passages » du joueur
		ToolId Tool = ToolId::None;
		Vec3d From;
		Vec3d To;
		Vec3d Up;
		LengthMm WidthMm = 0;      // largeur effective de la tête (après modificateurs)
		GameTimeMs TimeMs = 0;     // instant de fin du passage
		uint32_t DurationMs = 0;   // durée du passage (> 0)
	};

	/** Limites que l'hôte impose à un passage, tirées de l'outil effectif du joueur
	 *  et de sa réserve. */
	struct StrokeLimits
	{
		MassG MaxDustG = 0;                 // place restante dans la réserve
		LengthMm MaxWidthMm = 0;            // largeur effective de l'outil équipé
		SpeedMmPerS MaxHeadSpeedMmPerS = 0; // plafond de vitesse de tête de l'outil équipé
	};

	/** Raison d'un refus. Valeurs stables (télémétrie, réseau). */
	enum class CleanRefusal : uint8_t
	{
		None = 0,           // accepté (éventuellement rogné, voir CleanFlags)
		Duplicate = 1,      // séquence déjà traitée ou trop ancienne
		Malformed = 2,      // valeur non finie, durée nulle, normale invalide, segment trop long
		UnknownTool = 3,    // outil inconnu ou non débloqué
		TooWide = 4,        // WidthMm > MaxWidthMm
		TooFast = 5,        // largeur × longueur / durée > MaxWidthMm × MaxHeadSpeedMmPerS (avec tolérance)
		ReserveFull = 6,    // MaxDustG == 0
		ForbiddenZone = 7,  // passage entièrement dans une zone interdite
		OutOfReach = 8,     // trop loin du joueur (contrôle de E0-10)
		NotLoaded = 9,      // aucune tuile de masque à cet endroit sur cette machine
	};

	/** Drapeaux d'un passage accepté (combinables). */
	enum CleanFlags : uint8_t
	{
		CleanFlag_None = 0,
		CleanFlag_ClippedByZone = 1 << 0,     // une partie touchait une zone interdite
		CleanFlag_ClippedByReserve = 1 << 1,  // la réserve a plafonné la poussière ramassée
		CleanFlag_AlreadyClean = 1 << 2,      // rien de sale sous le passage : 0 cm²
	};

	constexpr int kMaxTouchedCells = 4;

	/** Résultat d'un passage. Repasser sur du propre rapporte 0 cm² et 0 g. */
	struct CleanResult
	{
		CommandId Stroke;
		CleanRefusal Refusal = CleanRefusal::None;
		uint8_t Flags = CleanFlag_None;
		AreaCm2 CleanedCm2 = 0;   // aire nouvellement nettoyée
		MassG DustG = 0;          // poussière ramassée (<= StrokeLimits::MaxDustG)
		uint8_t NumTouchedCells = 0;
		CellId TouchedCells[kMaxTouchedCells] = {};  // cellules de propreté touchées

		constexpr bool IsAccepted() const { return Refusal == CleanRefusal::None; }
	};

	/** Passage accepté, tel que l'hôte le diffuse : les clients le rejouent dans
	 *  l'ordre HostOrder avec les mêmes limites, et obtiennent le même masque. */
	struct ReplicatedStroke
	{
		uint64_t HostOrder = 0;
		CleanStroke Stroke;
		StrokeLimits Limits;
	};

	/** Vue d'une cellule de propreté (interface, télémétrie). */
	struct CellView
	{
		CellId Cell = kNoCell;
		uint8_t Cleanliness = 0;  // 0 = sale, 255 = propre (GDD §2.4 : un octet)
		AreaCm2 CleanedCm2 = 0;   // cumul exact, l'octet n'en est qu'un arrondi
		AreaCm2 TotalCm2 = 0;     // aire de la cellule
	};

	/** Autorité de propreté, tenue par l'hôte de zone (E0-1). Les clients en
	 *  ont aussi une instance pour rejouer les passages diffusés.
	 *  ApplyStroke est une fonction déterministe de (état du masque, passage,
	 *  limites) : même suite d'appels => mêmes octets sur chaque PC. */
	class ICleanAuthority
	{
	public:
		virtual ~ICleanAuthority() = default;
		virtual CleanResult ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits) = 0;
		virtual uint8_t CellCleanliness(CellId Cell) const = 0;
		virtual bool GetCellView(CellId Cell, CellView& Out) const = 0;
		/** Remplace les zones interdites (données de E0-8). */
		virtual void SetForbiddenZones(const std::vector<ForbiddenZone>& Zones) = 0;
		/** Empreinte de tout l'état (tests de déterminisme, contrôle de synchro). */
		virtual uint64_t StateHash() const = 0;
	};

	// ------------------------------------------------------------------------
	// Masque fin : tuiles tangentes au sol (E0-1), lues par le rendu (E0-2) et
	// transportées par la coop (E0-10). Proposition E0-1 : 32 × 32 m à 4 cm par
	// texel ; la taille réelle se lit toujours dans MaskTileFrame.
	// ------------------------------------------------------------------------

	using MaskTileId = uint64_t;

	/** Repère d'une tuile. Texel (x, y) : centre en
	 *  Origin + (x + 0,5) × TexelSizeM × East + (y + 0,5) × TexelSizeM × North. */
	struct MaskTileFrame
	{
		MaskTileId Tile = 0;
		Vec3d Origin;   // coin (x = 0, y = 0) de la tuile
		Vec3d East;
		Vec3d North;
		Vec3d Up;
		double TexelSizeM = 0.0;
		uint32_t TexelsPerSide = 0;
	};

	/** Tuiles du masque chargées sur cette machine. Texel : 0 = sale, 255 = propre. */
	class IMaskTiles
	{
	public:
		virtual ~IMaskTiles() = default;
		/** Tuiles chargées à moins de RadiusM de Where. */
		virtual void TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const = 0;
		virtual bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const = 0;
		/** Augmente à chaque modification de la tuile (le rendu ne recopie que si elle a changé). */
		virtual uint32_t TileRevision(MaskTileId Tile) const = 0;
		/** Copie le rectangle [X0, X0 + W[ × [Y0, Y0 + H[ ligne par ligne (y croissant) dans Out (W × H octets). */
		virtual bool CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const = 0;
		/** Instantané compressé d'une tuile, pour un joueur qui arrive (E0-10). */
		virtual bool ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const = 0;
		/** Charge un instantané produit par ExportTile sur une autre machine. */
		virtual bool ImportTile(const std::vector<uint8_t>& Data) = 0;
	};
}
