// Pansélinos - Son de l'ère 0 (lot E0-9)
// Banque des sons : identifiants, clés de fichiers, canaux.
//
// Silence lunaire (GDD §6) : aucun son aérien. Il n'existe que trois canaux,
// tous joués « dans la combinaison » (en 2D, jamais à une position du monde) :
//   Contact : ce qui passe par le corps (pas, outils, caisse du dépôt), filtré
//             en basses fréquences ;
//   Helmet  : l'intérieur du casque (respiration, ventilation, bips) ;
//   Radio   : bips Quindar et voix de P.É.N.É.L.O.P.E.
// Il n'y a pas de canal « air » : un son qui n'entre dans aucun des trois n'a
// pas sa place dans le jeu.
//
// Cette table doit correspondre à CUES de tools/audio/make_sfx.py
// (tools/audio/check_audio.py le vérifie). C++17 pur, sans Unreal.
#pragma once

#include "Contracts/PanTools.h"

#include <cstdint>

namespace Pan::Audio
{
	enum class SoundChannel : uint8_t
	{
		Contact = 0,
		Helmet = 1,
		Radio = 2,
	};

	/** Identifiants des sons. Valeurs stables (journaux) : on en ajoute, on n'en renumérote jamais. */
	enum class CueId : uint16_t
	{
		None = 0,
		StepRegolith = 1,
		StepMetal = 2,
		LandingRegolith = 3,
		ToolToothbrush = 4,
		ToolHandBroom = 5,
		ToolPushBroom = 6,
		ToolBackpackVacuum = 7,
		DepotUnload = 8,
		HelmetBreathing = 9,
		HelmetVentilation = 10,
		BeepToolEquipped = 11,
		BeepReserveFull = 12,
		BeepPurchase = 13,
		BeepSale = 14,
		BeepRefused = 15,
		BeepObjective = 16,
		BeepMilestone = 17,
		BeepScan = 18,
		QuindarOpen = 19,
		QuindarClose = 20,
		Voice = 21,  // un fichier par ligne de P.É.N.É.L.O.P.E. (Data/Audio/voix_penelope.json)

		// Hub de l'ère 0 (lot E0-21, Proposition). Joués par Pan::HubArt::HubAudio.
		LaunchRumble = 22,      // décollage senti par les pieds, arrivé par le sol (onde sismique)
		DebrisPatter = 23,      // grenaille d'éjectas sur la combinaison
		BeepCountdown = 24,     // compte à rebours du pas de tir (3 bips courts, 1 long)
		BeepDelivery = 25,      // la Terre a reçu la livraison : Crédits versés
		CapsuleTouchdown = 26,  // capsule de la station posée, sentie par le sol
		BeepSiloFull = 27,      // silo engorgé
		ConveyorHum = 28,       // convoyeur de la trémie, senti par la plateforme
	};

	struct SoundCueInfo
	{
		CueId Id;
		const char* Key;      // nom du fichier (sans _NN ni .wav) et de l'asset Unreal
		SoundChannel Channel;
		uint8_t NumVariants;  // fichiers <Key>_01 .. <Key>_NN ; 1 = un seul fichier <Key>
		bool bLoop;
	};

	inline constexpr SoundCueInfo kSoundCues[] = {
		{ CueId::StepRegolith, "pas_regolithe", SoundChannel::Contact, 6, false },
		{ CueId::StepMetal, "pas_metal", SoundChannel::Contact, 4, false },
		{ CueId::LandingRegolith, "atterrissage_regolithe", SoundChannel::Contact, 2, false },
		{ CueId::ToolToothbrush, "outil_brosse_a_dents", SoundChannel::Contact, 1, true },
		{ CueId::ToolHandBroom, "outil_balayette", SoundChannel::Contact, 1, true },
		{ CueId::ToolPushBroom, "outil_balai_brosse", SoundChannel::Contact, 1, true },
		{ CueId::ToolBackpackVacuum, "outil_aspirateur_dorsal", SoundChannel::Contact, 1, true },
		{ CueId::DepotUnload, "depot_caisse", SoundChannel::Contact, 1, false },
		{ CueId::HelmetBreathing, "casque_respiration", SoundChannel::Helmet, 1, true },
		{ CueId::HelmetVentilation, "casque_ventilation", SoundChannel::Helmet, 1, true },
		{ CueId::BeepToolEquipped, "bip_outil_equipe", SoundChannel::Helmet, 1, false },
		{ CueId::BeepReserveFull, "bip_reserve_pleine", SoundChannel::Helmet, 1, false },
		{ CueId::BeepPurchase, "bip_achat", SoundChannel::Helmet, 1, false },
		{ CueId::BeepSale, "bip_vente", SoundChannel::Helmet, 1, false },
		{ CueId::BeepRefused, "bip_refus", SoundChannel::Helmet, 1, false },
		{ CueId::BeepObjective, "bip_objectif", SoundChannel::Helmet, 1, false },
		{ CueId::BeepMilestone, "bip_jalon", SoundChannel::Helmet, 1, false },
		{ CueId::BeepScan, "bip_scan", SoundChannel::Helmet, 1, false },
		{ CueId::QuindarOpen, "radio_quindar_debut", SoundChannel::Radio, 1, false },
		{ CueId::QuindarClose, "radio_quindar_fin", SoundChannel::Radio, 1, false },
		{ CueId::Voice, "voix", SoundChannel::Radio, 0, false },
		{ CueId::LaunchRumble, "fusee_grondement", SoundChannel::Contact, 1, false },
		{ CueId::DebrisPatter, "fusee_grenaille", SoundChannel::Contact, 1, false },
		{ CueId::BeepCountdown, "bip_compte_a_rebours", SoundChannel::Helmet, 1, false },
		{ CueId::BeepDelivery, "bip_livraison", SoundChannel::Helmet, 1, false },
		{ CueId::CapsuleTouchdown, "capsule_contact", SoundChannel::Contact, 1, false },
		{ CueId::BeepSiloFull, "bip_silo_plein", SoundChannel::Helmet, 1, false },
		{ CueId::ConveyorHum, "convoyeur", SoundChannel::Contact, 1, true },
	};

	constexpr size_t kNumSoundCues = sizeof(kSoundCues) / sizeof(kSoundCues[0]);

	/** Fréquence de coupure que la colle applique en plus à tout le canal Contact
	 *  (les fichiers sont déjà coupés à 1,2 kHz ; filet de sécurité pour un son
	 *  importé plus tard). Proposition. */
	constexpr uint32_t kContactLowPassHz = 1500;

	inline const SoundCueInfo* FindCue(CueId Id)
	{
		for (const SoundCueInfo& Info : kSoundCues)
		{
			if (Info.Id == Id) return &Info;
		}
		return nullptr;
	}

	/** Son de contact d'un outil en action ; CueId::None si l'outil est inconnu. */
	constexpr CueId ToolCue(Contracts::ToolId Tool)
	{
		switch (Tool)
		{
		case Contracts::ToolId::Toothbrush: return CueId::ToolToothbrush;
		case Contracts::ToolId::HandBroom: return CueId::ToolHandBroom;
		case Contracts::ToolId::PushBroom: return CueId::ToolPushBroom;
		case Contracts::ToolId::BackpackVacuum: return CueId::ToolBackpackVacuum;
		default: return CueId::None;
		}
	}

	/** Surface sous les pieds (Proposition : régolithe partout, métal sur la plateforme du dépôt). */
	enum class SurfaceKind : uint8_t
	{
		Regolith = 0,
		Metal = 1,
	};
}
