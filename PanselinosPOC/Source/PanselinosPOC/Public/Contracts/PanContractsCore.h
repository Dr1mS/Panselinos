// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Socle commun : version, unités, repère, identifiants, hachage.
//
// C++17 pur, aucune dépendance Unreal. Tous les lots de l'ère 0 incluent ces
// en-têtes ; seul le lot E0-0 les modifie (voir docs/contrats/ere0.md).
//
// Règles de ces contrats :
// - Les cœurs échangent des structures simples, jamais des objets Unreal.
// - Toute action qui modifie l'état partagé (passage d'outil, vente, achat,
//   scan) est une commande identifiée par CommandId, que l'hôte valide.
// - Tout ce qui doit être identique sur chaque PC est en entiers (aires, masses,
//   montants, multiplicateurs). Les seuls flottants sont les positions, et les
//   calculs géométriques partagés vivent dans Private/Contracts/, compilés en
//   mode flottant strict (voir PanFloatModel.h du lot B).
#pragma once

#include <cstddef>
#include <cstdint>

namespace Pan::Contracts
{
	/** Version des contrats. Tout changement incompatible l'incrémente ; un ajout
	 *  compatible (nouvelle valeur d'énumération, nouveau type) aussi, pour que
	 *  chaque lot sache contre quelle version il a été écrit. */
	constexpr uint32_t kVersion = 2;

	// ------------------------------------------------------------------------
	// Unités. Les alias ne servent qu'à documenter : ce sont des entiers.
	// ------------------------------------------------------------------------

	using AreaCm2 = int64_t;      // aire en cm² (9,2e14 m² max : la Lune entière tient, 3,79e13 m²)
	using MassG = int64_t;        // masse en grammes
	using LengthMm = int32_t;     // longueur en mm (largeur d'outil)
	using SpeedMmPerS = int32_t;  // vitesse en mm/s (tête d'outil)
	using Permil = int32_t;       // multiplicateur en millièmes : 1000 = ×1, 1500 = ×1,5
	using Amount = int64_t;       // montant d'une monnaie, en unités entières (1 = 1 Crédit Albédo)
	using GameTimeMs = int64_t;   // ms depuis le début de la partie, horloge de l'hôte

	constexpr Permil kPermilOne = 1000;
	constexpr AreaCm2 kCm2PerM2 = 10000;

	/** Value × Factor / 1000, arrondi vers zéro, sans débordement intermédiaire
	 *  tant que le résultat tient dans un int64. Value et Factor >= 0. */
	constexpr int64_t MulPermil(int64_t Value, Permil Factor)
	{
		return (Value / 1000) * Factor + ((Value % 1000) * Factor) / 1000;
	}

	/** Composition de deux multiplicateurs (GDD §3.5 règle 4 : multiplicateurs composés). */
	constexpr Permil ComposePermil(Permil A, Permil B)
	{
		return static_cast<Permil>(MulPermil(A, B));
	}

	// ------------------------------------------------------------------------
	// Repère.
	// ------------------------------------------------------------------------

	/** Rayon de la sphère de référence (LOLA / SLDEM), le même que le lot B et le ciel. */
	constexpr double kMoonRadiusM = 1737400.0;

	/** Position ou direction dans le repère lune-fixe, en mètres :
	 *  origine au centre de la Lune, X vers lat 0 / lon 0, Y vers lon 90° E,
	 *  Z vers le pôle Nord (repère droit). C'est le repère de
	 *  PanGround::DetMath::LatLonToUnit et le repère « ECEF » de la georeference
	 *  Cesium lunaire du POC : la colle Unreal convertit avec
	 *  ACesiumGeoreference::TransformUnrealPositionToEarthCenteredEarthFixed et
	 *  son inverse. Le repère commun d'Unreal (origine fixe, GDD §2.4) n'est
	 *  qu'une transformation fixe de celui-ci ; les cœurs n'en dépendent pas. */
	struct Vec3d
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
	};

	/** Couple de coordonnées dans le plan tangent local d'un point (m). */
	struct LocalXY
	{
		double EastM = 0.0;
		double NorthM = 0.0;
	};

	// ------------------------------------------------------------------------
	// Cellules de la cube-sphère (PanGround::CubeSphere, lot B).
	// ------------------------------------------------------------------------

	/** Identifiant 64 bits de PanGround::CubeSphere::MakeCellId :
	 *  face (3 bits) | niveau (5 bits) | i (24 bits) | j (24 bits). */
	using CellId = uint64_t;
	constexpr CellId kNoCell = 0;

	/** Niveau des cellules de propreté (GDD §2.4 : niveau 11, ~25 millions de
	 *  cellules de ~1,5 km², un octet de propreté chacune). */
	constexpr int kCleanlinessCellLevel = 11;

	// ------------------------------------------------------------------------
	// Identifiants.
	// ------------------------------------------------------------------------

	/** Joueur, stable pour toute la partie (attribué par l'hôte créateur à la
	 *  première connexion et sauvegardé), pas l'identifiant de PlayerState
	 *  d'Unreal. 0 = aucun joueur (action de l'hôte lui-même). */
	using PlayerId = uint32_t;
	constexpr PlayerId kNoPlayer = 0;

	using SiteId = uint32_t;             // site patrimonial = KeyToId(clé dans Data/Heritage/) ; 0 = aucun
	using HeritageObjectId = uint32_t;   // objet patrimonial scannable = KeyToId(clé dans Data/Heritage/) ; 0 = aucun
	using ZoneId = uint32_t;             // zone interdite au nettoyage = KeyToId(clé dans Data/Heritage/) ; 0 = aucune
	using MatrixNodeId = uint32_t;       // nœud de la Matrice = KeyToId(clé du nœud dans Data/Balance/) ; 0 = aucun
	using ObjectiveId = uint32_t;        // objectif = KeyToId(clé dans Data/Narrative/) ; 0 = aucun
	using LineId = uint32_t;             // ligne de P.É.N.É.L.O.P.E. = KeyToId(clé dans Data/Narrative/) ; 0 = aucune
	using BuildId = uint32_t;            // bâtiment du hub = KeyToId(clé de kEra0BuildKeys) ; 0 = aucun (ajout v1.2, lot E0-22)

	/** Identifiant d'une commande : (joueur, numéro de séquence). Chaque joueur
	 *  numérote ses commandes à partir de 1, avec une séquence par canal
	 *  (passages d'outil d'un côté, transactions de l'autre). L'hôte reconnaît
	 *  ainsi un doublon (GDD §4.4 : transactions idempotentes journalisées). */
	struct CommandId
	{
		PlayerId Player = kNoPlayer;
		uint32_t Seq = 0;

		constexpr uint64_t Key() const { return (uint64_t(Player) << 32) | uint64_t(Seq); }
		constexpr bool IsValid() const { return Seq != 0; }
	};

	/** Canaux de commande des machines de l'hôte (ajout v1.1, lot E0-16,
	 *  Proposition). Une machine tenue par l'hôte qui soumet ses propres
	 *  transactions (le pas de tir vend chaque fusée à son arrivée) numérote
	 *  ses commandes sur un canal à elle, sous un joueur fictif pris dans cette
	 *  plage : ses CommandId ne croisent jamais ceux des joueurs ni ceux de
	 *  l'hôte (kNoPlayer), et rejouer une vente après une reprise garde son
	 *  idempotence. L'hôte n'attribue jamais ces identifiants à un joueur. Un
	 *  événement émis pour une telle commande (vente) est un événement d'équipe. */
	constexpr PlayerId kFirstMachineChannel = 0xFF000000u;

	constexpr PlayerId MachineChannel(uint32_t Index) { return kFirstMachineChannel + (Index & 0x00FFFFFFu); }
	constexpr bool IsMachineChannel(PlayerId Player) { return Player >= kFirstMachineChannel; }

	constexpr bool operator==(const CommandId& A, const CommandId& B) { return A.Key() == B.Key(); }
	constexpr bool operator!=(const CommandId& A, const CommandId& B) { return A.Key() != B.Key(); }
	constexpr bool operator<(const CommandId& A, const CommandId& B) { return A.Key() < B.Key(); }

	// ------------------------------------------------------------------------
	// Hachage déterministe (entiers seulement), pour les tests « même hash
	// partout » et les vérifications de synchronisation.
	// ------------------------------------------------------------------------

	constexpr uint64_t kFnvOffset = 0xCBF29CE484222325ull;
	constexpr uint64_t kFnvPrime = 0x100000001B3ull;

	/** FNV-1a 64 bits sur des octets. */
	inline uint64_t HashBytes(const void* Data, size_t Size, uint64_t Hash = kFnvOffset)
	{
		const unsigned char* P = static_cast<const unsigned char*>(Data);
		for (size_t I = 0; I < Size; ++I)
		{
			Hash ^= uint64_t(P[I]);
			Hash *= kFnvPrime;
		}
		return Hash;
	}

	/** Ajoute un entier au hash, octet par octet en petit-boutiste (indépendant
	 *  de la machine et du remplissage des structures). */
	constexpr uint64_t HashU64(uint64_t Hash, uint64_t Value)
	{
		for (int I = 0; I < 8; ++I)
		{
			Hash ^= (Value >> (8 * I)) & 0xFFu;
			Hash *= kFnvPrime;
		}
		return Hash;
	}

	/** Clé texte vers identifiant 32 bits stable (FNV-1a 32 bits). Les fichiers
	 *  de Data/ nomment nœuds, objectifs et lignes par des clés lisibles
	 *  (« balayette », « obj_premier_m2 ») ; le code les manipule par
	 *  KeyToId(clé). Un chargeur qui trouve deux clés de même identifiant échoue.
	 *  0 est réservé : jamais renvoyé. */
	constexpr uint32_t KeyToId(const char* Key)
	{
		uint32_t Hash = 0x811C9DC5u;
		for (const char* P = Key; *P; ++P)
		{
			Hash ^= uint32_t(static_cast<unsigned char>(*P));
			Hash *= 0x01000193u;
		}
		return Hash == 0 ? 1u : Hash;
	}
}
