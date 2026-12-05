// Pansélinos - PROVISOIRE (fil POC, 2026-12-05) : premier geste de nettoyage jouable.
//
// Implémentation minimale des contrats ICleanAuthority et IMaskTiles (lot E0-0), pour jouer le
// geste en coop avant les cœurs des lots E0-1 (autorité de propreté, masque) et E0-3 (outil,
// réserve), qui la remplaceront derrière les mêmes interfaces. À ne pas étendre : signaler
// plutôt ce qui manque aux lots E0-1 / E0-3.
//
// Choix provisoires (à trancher par E0-1) :
// - tuiles de 32 × 32 m à 4 cm par texel (800 × 800 octets), sur une grille latitude/longitude
//   (pas de 32 m en latitude, pas en longitude selon la latitude de la rangée) : correcte près
//   de l'équateur (Apollo 11), déformée vers les pôles ;
// - rasterisation : un texel est nettoyé si son centre est à moins de WidthMm / 2 du segment ;
// - poussière : kProvisionalDustGPerM2 grammes par m² nettoyé ;
// - zones interdites stockées mais ignorées ; instantanés de tuile non compressés.
#pragma once

#include "Contracts/PanCleaning.h"

#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Pan::Provisional
{
	using namespace Pan::Contracts;

	constexpr double kTileSizeM = 32.0;
	constexpr double kTexelSizeM = 0.04;
	constexpr uint32_t kTexelsPerSide = 800;
	/** Poussière ramassée par m² nettoyé (valeur provisoire, à fixer par l'équilibrage E0-5). */
	constexpr MassG kProvisionalDustGPerM2 = 100;
	/** Capacité de la réserve de poussière, tous outils (provisoire : la valeur viendra de Data/Balance/). */
	constexpr MassG kProvisionalReserveG = 20000;

	class FCleaning final : public ICleanAuthority, public IMaskTiles
	{
	public:
		// ICleanAuthority
		CleanResult ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits) override;
		uint8_t CellCleanliness(CellId Cell) const override;
		bool GetCellView(CellId Cell, CellView& Out) const override;
		void SetForbiddenZones(const std::vector<ForbiddenZone>& Zones) override { ForbiddenZones = Zones; }
		uint64_t StateHash() const override;

		// IMaskTiles
		void TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const override;
		bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const override;
		uint32_t TileRevision(MaskTileId Tile) const override;
		bool CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const override;
		bool ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const override;
		bool ImportTile(const std::vector<uint8_t>& Data) override;

		/** Valeur du masque au point (0 = sale, 255 = propre, 0 hors des tuiles connues). */
		uint8_t MaskAt(const Vec3d& Where) const;
		/** Tuile de la grille qui contient le point (qu'elle existe ou non). */
		static MaskTileId TileAt(const Vec3d& Where);
		static MaskTileFrame FrameOf(MaskTileId Tile);

	private:
		struct FTile
		{
			MaskTileFrame Frame;
			std::vector<uint8_t> Texels;
			uint32_t Revision = 0;
		};
		FTile& GetOrCreate(MaskTileId Tile);

		std::map<MaskTileId, std::unique_ptr<FTile>> Tiles;
		std::unordered_map<uint32_t, uint32_t> LastSeqByPlayer;
		std::unordered_map<CellId, AreaCm2> CleanedByCell;
		std::vector<ForbiddenZone> ForbiddenZones;
	};
}
