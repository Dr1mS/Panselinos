// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Scène du hub : tient les effets en cours (fusées en vol, éjectas, vidages
// de réserve, capsules) et donne, à chaque image, ce qu'il faut dessiner.
//
// La colle Unreal (tools/hubart/INTEGRATION.md) appelle les On… quand les
// événements d'E0-16 et d'E0-18 arrivent, puis Evaluate(T) à chaque image.
// Les effets finis sont oubliés seuls. Seul compteur durable : le nombre de
// décollages par pas de tir (auréole de souffle), à sauvegarder avec la partie.
//
// C++17 pur, sans Unreal.
#pragma once

#include "HubArt/PanHubArtFx.h"
#include "HubArt/PanHubArtSettings.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Pan::HubArt
{
	struct RocketDraw
	{
		uint32_t Rocket = 0;
		uint32_t Flight = 0;
		RocketState State;
	};

	struct FlashDraw
	{
		uint32_t Flight = 0;
		EarthFlashState State;
	};

	struct HaloDraw
	{
		V3 Center;
		HaloState State;
	};

	struct HubArtFrame
	{
		double TimeS = 0.0;
		std::vector<RocketDraw> Rockets;
		std::vector<CapsuleState> Capsules;
		std::vector<FlashDraw> Flashes;
		std::vector<HaloDraw> Halos;
		std::vector<Sprite> Sprites;
		void Clear();
	};

	class HubArtScene
	{
	public:
		HubArtScene(const HubArtSettings& InSettings, const RealismSliders& InSliders);

		/** fusee_decolle. Renvoie faux si la fusée est inconnue des réglages. */
		bool OnLaunch(const LaunchInput& In);
		/** Vidage d'une réserve dans la trémie (depot_vide du joueur). */
		void OnUnload(const PourInput& In);
		/** capsule_descend d'E0-18. */
		void OnCapsule(const CapsuleInput& In);

		/** Décollages déjà faits à un pas de tir et plus grosse fusée partie de là
		 *  (reprise de sauvegarde) ; crée le pas s'il manque. */
		void SetLaunchCount(const V3& Pad, uint32_t Launches, uint32_t BiggestRocket);
		uint32_t LaunchCount(const V3& Pad) const;

		/** Tout ce qu'il faut dessiner à T (Out est vidé d'abord). */
		void Evaluate(double T, HubArtFrame& Out);

		const HubArtSettings& GetSettings() const { return Settings; }
		size_t NumActive() const { return Rockets.size() + Blasts.size() + Pours.size() + Capsules.size(); }

	private:
		struct PadRecord
		{
			V3 Center;
			uint32_t Launches = 0;
			uint32_t Biggest = 0;  // KeyToId de la plus grosse fusée partie de là
		};
		struct CapsuleRecord
		{
			CapsuleInput In;
			bool bBlastAdded = false;
		};

		PadRecord& PadAt(const V3& Pad);
		const RocketLook* BiggestLook(const PadRecord& Pad) const;

		HubArtSettings Settings;
		RealismSliders Sliders;
		std::vector<std::unique_ptr<RocketShow>> Rockets;
		std::vector<std::unique_ptr<BlastSpray>> Blasts;
		std::vector<std::unique_ptr<HopperPour>> Pours;
		std::vector<CapsuleRecord> Capsules;
		std::vector<PadRecord> Pads;
	};
}
