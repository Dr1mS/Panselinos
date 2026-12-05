// Pansélinos - Ciel lunaire (lot C)
#include "PanStarCatalog.h"

namespace PanSky
{
	// Définit PanStarCatalogData, PanStarCatalogIsPlaceholder et PanStarCatalogSourceText.
#include "PanStarCatalog.inl"

	const FStarRecord* GetStarCatalog(int32_t& OutCount)
	{
		OutCount = static_cast<int32_t>(sizeof(PanStarCatalogData) / sizeof(PanStarCatalogData[0]));
		return PanStarCatalogData;
	}

	bool IsStarCatalogPlaceholder() { return PanStarCatalogIsPlaceholder; }

	const char* GetStarCatalogSource() { return PanStarCatalogSourceText; }
}
