// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Sons du hub : ce que le joueur local entend des fusées, des capsules, du
// convoyeur et des livraisons, dans le vide.
//
// Silence lunaire (GDD §6) : aucun son aérien. Le décollage ne s'entend pas,
// il se sent :
// - par le sol (canal Contact) : l'onde part du pas de tir et traverse le
//   régolithe à ~100 m/s (réel : expériences sismiques actives d'Apollo 14, 16
//   et 17). À 300 m, on voit la flamme 3 s avant de sentir le grondement. En
//   l'air (saut), on ne sent rien : le gain suit les pieds ;
// - par la combinaison (Contact) : la grenaille des éjectas qui la frappe, si
//   on est sur leur trajet ;
// - dans le casque (Helmet) : bips du compte à rebours près du pas de tir, bip
//   de livraison et de silo engorgé pour toute l'équipe.
// Les répliques de P.É.N.É.L.O.P.E. passent par la radio d'E0-6/E0-9
// (Data/Narrative/ere0.json depuis le lot E0-23), pas par ce module.
//
// Produit des Audio::SoundCommand, exécutés par UPanSoundComponent (E0-9)
// comme ceux du directeur de son. Les poignées de ce module commencent à
// kHubHandleBase pour ne jamais croiser celles du directeur.
//
// C++17 pur, sans Unreal.
#pragma once

#include "Audio/PanSoundDirector.h"
#include "HubArt/PanHubArtFx.h"
#include "HubArt/PanHubArtSettings.h"

#include <vector>

namespace Pan::HubArt
{
	constexpr uint32_t kHubHandleBase = 0x48000000u;

	struct ListenerState
	{
		V3 Pos;                 // repère local du hub (m)
		bool bGrounded = true;  // pieds au sol (ou sur une machine posée)
	};

	class HubAudio
	{
	public:
		explicit HubAudio(const HubArtSettings& InSettings);

		/** fusee_pleine : le compte à rebours commence au pas de tir Pad. */
		void OnCountdown(double NowS, const V3& Pad);
		/** fusee_decolle : allumage. Look : la fusée (taille du grondement) ;
		 *  Dirt : saleté autour de la dalle (force de la grenaille, voir BlastStrength). */
		void OnLaunch(double NowS, const V3& Pad, const RocketLook& Look, double Dirt);
		/** fusee_livree : bip pour toute l'équipe. */
		void OnDelivered(double NowS);
		/** silo_engorge. */
		void OnSiloBacklog(double NowS);
		/** capsule_posee à Where. */
		void OnCapsuleLanded(double NowS, const V3& Where);
		/** Convoyeur de la trémie Hopper actif ou non (phase Remplissage d'E0-16). */
		void SetConveyor(bool bActive, const V3& Hopper);

		/** Avance jusqu'à NowS pour l'auditeur, ajoute les ordres à Out. */
		void Tick(double NowS, const ListenerState& Listener, std::vector<Audio::SoundCommand>& Out);

		/** Gain (0..1) du grondement à DistanceM pour une fusée d'éclat Glow. */
		double RumbleGain(double DistanceM, double Glow) const;
		/** Retard (s) de l'onde dans le sol à DistanceM. */
		double SeismicDelayS(double DistanceM) const;

		size_t NumPending() const { return Pending.size(); }

	private:
		enum class Kind : uint8_t { Countdown, Launch, Delivery, Silo, Capsule };
		struct Scheduled
		{
			Kind What;
			double EventS;
			V3 Where;
			double Glow;
			double Dirt;
			double RangeM;  // portée de la grenaille
			bool bArmed;    // délai calculé (à la position de l'auditeur au premier Tick)
			double StartS;  // grondement : arrivée de l'onde
			double DebrisStartS;
			double DebrisEndS;
			bool bRumbleStarted;
			bool bDebrisStarted;
			uint32_t RumbleHandle;
			uint32_t DebrisHandle;
			double Gain;
		};

		uint32_t NewHandle() { return kHubHandleBase + (++LastHandle); }
		static Contracts::Permil ToPermil(double Gain);

		HubArtSettings Settings;
		std::vector<Scheduled> Pending;
		uint32_t LastHandle = 0;
		bool bGroundedLast = true;
		bool bConveyorActive = false;
		V3 ConveyorAt;
		uint32_t ConveyorHandle = 0;
	};
}
