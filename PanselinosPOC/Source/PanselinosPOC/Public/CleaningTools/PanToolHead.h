// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Tête d'outil : découpe le geste en passages (CleanStroke).
//
// Proposition du découpage, reprise ici : le débit du GDD (§3.4.1, largeur ×
// vitesse) vient d'un va-et-vient de la tête d'outil devant le joueur tant que
// l'action principale est tenue, pas de la marche. Une brosse à 10 cm/s
// imposerait sinon de marcher à 10 cm/s.
//
// Motif (Proposition) : la tête balaie des rangs perpendiculaires au regard,
// longs de SpanMm, en aller-retour ; chaque rang est décalé d'une largeur
// d'outil vers l'avant, comme une tondeuse. Les rangs sont fixés au sol (repère
// lune-fixe) : la tête va donc exactement à la vitesse de l'outil, quoi que
// fasse le joueur, et deux rangs voisins se touchent sans se recouvrir. Le
// demi-tour en bout de rang est instantané. Débit tenu = largeur × vitesse.
//
// Le motif repart du point visé (ré-ancrage) quand le rang suivant sortirait
// de la portée, quand le joueur a tourné de plus de 30°, ou quand il vise
// ailleurs. Un joueur qui ne bouge pas finit donc par repasser sur du propre
// (0 cm², drapeau AlreadyClean de E0-1) : c'est voulu, il faut avancer.
//
// Mode « suit le curseur » (retour d'Adrien du 6 décembre 2026, choisi par la
// colle avec ToolHeadInput::bFollowAim) : pas de motif automatique. La tête va
// au point visé (borné à kFollowReachM des pieds), au plus à la vitesse de
// l'outil ; elle ne frotte que si le point visé bouge (souris, ou marche). Le
// joueur frotte donc lui-même, là où il vise, à l'arrêt comme en marchant.
//
// Temps en ms entiers, avancement en µm entiers (1 mm/s = 1 µm/ms) : la durée
// de chaque passage est arrondie au-dessus, donc sa vitesse ne dépasse jamais
// la vitesse de tête de l'outil (contrôle TooFast de E0-1).
#pragma once

#include "Contracts/PanContracts.h"

#include <vector>

namespace Pan::CleaningTools
{
	using namespace Pan::Contracts;

	/** Réglages de la tête d'un outil. Ce sont des réglages de ressenti, pas
	 *  d'équilibrage : ils ne changent pas le débit (largeur × vitesse). */
	struct ToolHeadParams
	{
		LengthMm SpanMm = 1000;          // longueur d'un rang (va-et-vient)
		LengthMm PrecisionSpanMm = 300;  // longueur d'un rang en mode précision (action secondaire)
		LengthMm MinReachMm = 400;       // distance minimale pieds -> centre du rang, le long du regard
		LengthMm MaxReachMm = 2000;      // distance maximale pieds -> centre du rang
		LengthMm AimDistanceMm = 800;    // point visé par défaut quand la colle n'en donne pas
		uint32_t MaxStrokeMs = 100;      // durée maximale d'un passage (latence : effet au sol < 0,2 s)
		/** Passages répétés (décision du 6 décembre 2026) : nombre d'allers ou de
		 *  retours sur le même rang avant de passer au suivant, pour un outil qui
		 *  ne retire qu'une partie de la couche par passage (brosse à dents : 4,
		 *  si E0-1 a QuartersPerPass = 1). La colle le règle d'après Data/Balance/ ;
		 *  1 = comportement d'origine. La tête va alors PassesPerRow fois plus vite
		 *  que ToolSpec::HeadSpeedMmPerS (et ToolHost relève d'autant le plafond de
		 *  vitesse) : le débit largeur × vitesse du GDD reste celui de la surface finie. */
		uint32_t PassesPerRow = 1;
	};

	/** Réglages par défaut de chaque outil de l'ère 0 (Proposition). */
	ToolHeadParams DefaultHeadParams(ToolId Tool);

	/** Ce que la colle donne à la tête à chaque trame (repère lune-fixe, m). */
	struct ToolHeadInput
	{
		bool bAction = false;        // action principale tenue
		bool bPrecision = false;     // action secondaire tenue (rangs courts)
		Vec3d Feet;                  // pieds du joueur
		Vec3d Facing;                // direction du regard (longueur quelconque)
		bool bHasAim = false;
		Vec3d Aim;                   // point visé au sol (tracé de la colle), sinon Feet + Facing × AimDistance
		bool bHasGroundUp = false;
		Vec3d GroundUp;              // normale du sol au point visé, sinon la verticale de la sphère
		bool bFollowAim = false;     // la tête suit le point visé (mode « curseur »), sans motif
	};

	/** Mode « curseur » : distance maximale pieds -> tête (Proposition ; la coop
	 *  refuse au-delà de 4 m, HostConfig::ReachM). */
	constexpr double kFollowReachM = 3.5;

	/** Passage produit par la tête, avant d'être numéroté par PlayerTools. */
	struct HeadStroke
	{
		Vec3d From;
		Vec3d To;
		Vec3d Up;
		LengthMm WidthMm = 0;
		uint32_t DurationMs = 0;
		uint32_t EndOffsetMs = 0;  // instant de fin, compté depuis le début de la trame
		int64_t LengthUm = 0;      // longueur exacte parcourue (µm)
	};

	class ToolHead
	{
	public:
		/** Oublie le motif en cours (changement d'outil). */
		void Reset();

		/** Avance la tête de DtMs. Les passages terminés pendant la trame sont
		 *  ajoutés à Out. Quand l'action est relâchée, le passage entamé est
		 *  envoyé tel quel et la tête s'arrête ; le motif reprend au même rang
		 *  si le joueur n'a pas bougé. Spec : outil effectif (après Matrice). */
		void Tick(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params, uint32_t DtMs, std::vector<HeadStroke>& Out);

		bool HasRow() const { return bHasRow || bFollowing; }
		/** Position de la tête (pour l'animation de la colle). */
		Vec3d HeadPosition() const;
		uint32_t RowIndex() const { return Row; }
		uint32_t RowPassIndex() const { return RowPass; }
		uint32_t NumReanchors() const { return Reanchors; }

	private:
		bool IsPatternStillValid(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params) const;
		void StartRow(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params);
		Vec3d RowPoint(int64_t ProgressUm) const;
		void EmitChunk(uint32_t EndOffsetMs, std::vector<HeadStroke>& Out);
		void TickFollow(const ToolHeadInput& Input, const ToolSpec& Spec, const ToolHeadParams& Params, uint32_t DtMs, std::vector<HeadStroke>& Out);
		void EmitFollowChunk(uint32_t EndOffsetMs, std::vector<HeadStroke>& Out);

		bool bHasPattern = false;  // un motif existe (ancre, axes)
		bool bHasRow = false;      // un rang est en cours
		bool bWasAction = false;   // action tenue à la trame précédente
		Vec3d Anchor;              // centre du rang 0, au sol
		Vec3d Fwd;                 // avancée du motif (unitaire, dans le plan du sol)
		Vec3d Right;               // direction des rangs (unitaire)
		Vec3d Up;                  // normale du plan du motif
		uint32_t Row = 0;
		uint32_t RowPass = 0;      // passage en cours sur le même rang (0 .. PassesPerRow - 1)
		double RowOffsetM = 0.0;   // décalage du centre du rang courant depuis l'ancre, le long de Fwd
		LengthMm RowWidthMm = 0;
		LengthMm RowSpanMm = 0;
		int RowDir = 1;            // +1 : de -Span/2 à +Span/2 le long de Right ; -1 : l'inverse
		int64_t RowLenUm = 0;
		int64_t ProgressUm = 0;
		int64_t ChunkStartUm = 0;
		uint32_t ChunkMs = 0;
		uint32_t Reanchors = 0;

		// Mode « curseur ».
		bool bFollowing = false;   // dernier Tick en mode curseur (HeadPosition donne FollowPos)
		bool bFollowHead = false;  // la tête est posée (action tenue)
		Vec3d FollowPos;           // tête, ou point visé quand l'action est relâchée
		Vec3d FollowFrom;          // début du passage en cours
		Vec3d FollowDir;           // direction du passage en cours (unitaire), si bFollowHasDir
		bool bFollowHasDir = false;
		Vec3d FollowUp;
		uint32_t FollowMs = 0;     // durée du passage en cours
		LengthMm FollowWidthMm = 0;
	};
}
