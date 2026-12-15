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
// Temps en ms entiers, avancement en µm entiers (1 mm/s = 1 µm/ms) : la durée
// de chaque passage est arrondie au-dessus, donc sa vitesse ne dépasse jamais
// la vitesse de tête de l'outil (contrôle TooFast de E0-1).
#pragma once

#include "Contracts/PanContracts.h"

#include <vector>

namespace Pan::CleaningTools
{
	using namespace Pan::Contracts;

	/** Conduite de la tête. */
	enum class HeadMode : uint8_t
	{
		/** Rangs automatiques en va-et-vient autour du point visé (comportement d'origine). */
		Pattern = 0,
		/** La tête est collée au curseur (point visé au sol) : le joueur frotte
		 *  lui-même, y compris en marchant, et peut balayer la caméra aussi vite
		 *  qu'il veut. Au-delà de la vitesse de l'outil, le trait s'amincit
		 *  (largeur × vitesse = débit du GDD). Demandes d'Adrien après les essais
		 *  du 6 décembre 2026 (« pas un truc auto », « pouvoir cliquer et bouger la
		 *  caméra dans tous les sens pour nettoyer plus vite mais pas précisément »). */
		FollowAim = 1,
	};

	/** FollowAim : ce que fait la tête quand le geste (marche, caméra) va plus
	 *  vite que l'outil (ToolSpec::HeadSpeedMmPerS × PassesPerRow, le plafond que
	 *  l'hôte applique aussi, ToolHost::LimitsFor). */
	enum class FollowFast : uint8_t
	{
		/** Décision d'Adrien du 15 décembre 2026 (« le grand balai ne nettoie pas
		 *  toujours à sa taille, surtout quand on se déplace » ; option « pleine
		 *  largeur à toute vitesse ») : le trait garde toujours la largeur de
		 *  l'outil. Plus vite que l'outil, la tête traîne derrière le curseur à
		 *  la vitesse de l'outil ; au-delà de LeashMm, elle est tirée sans frotter.
		 *  Débit = largeur × min(vitesse du geste, vitesse de l'outil). La vitesse
		 *  de l'outil (head_speed_mm_s de Data/Balance/) devient donc la vitesse
		 *  de geste à pleine largeur ; le fil « Raccourcir l'ère 0 » la relève au
		 *  niveau de la marche (3,5 m/s). */
		FullWidth = 0,
		/** Comportement du 6 décembre : la tête colle au curseur et le trait
		 *  s'amincit pour tenir largeur × vitesse de l'outil, MinWidthMm au plus
		 *  fin. En marchant à 3,5 m/s, le balai-brosse de 60 cm à 0,5 m/s ne
		 *  laissait que 8,5 cm. */
		Thin = 1,
	};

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
		HeadMode Mode = HeadMode::Pattern;
		/** FollowAim : un saut du curseur plus long que cela en une trame (curseur
		 *  passé d'un objet au sol lointain, téléportation) lève la tête : rien
		 *  n'est nettoyé entre les deux. Proposition. */
		LengthMm JumpLiftMm = 1500;
		/** FollowAim : portée pieds -> curseur au-delà de laquelle la tête se lève
		 *  (à la place de MaxReachMm). Debout, le curseur touche le sol entre 1 et
		 *  3 m : avec les 0,9 m de la brosse, elle ne se posait presque jamais
		 *  (constat du fil POC à l'essai). Proposition. */
		LengthMm FollowReachMm = 3500;
		/** FollowAim : largeur minimale du trait quand le geste va plus vite que
		 *  l'outil. Plus vite encore, le passage est raccourci (trait pointillé).
		 *  Proposition. */
		LengthMm MinWidthMm = 2;
		/** FollowAim : le passage en cours est envoyé dès que le geste tourne de
		 *  plus que cet angle (degrés), pour que le trait suive la courbe. */
		uint32_t BendDeg = 12;
		/** FollowAim : conduite au-delà de la vitesse de l'outil (voir FollowFast). */
		FollowFast Fast = FollowFast::FullWidth;
		/** FollowFast::FullWidth : la tête ne traîne jamais plus loin que cela
		 *  derrière le curseur ; au-delà, elle est tirée sans frotter (sprint, coup
		 *  de caméra ample). Proposition. */
		LengthMm LeashMm = 1000;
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
	};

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

		bool HasRow() const { return bHasRow; }
		/** Position de la tête (pour l'animation de la colle). FollowAim : sous le
		 *  curseur, même levée (survol avant le clic) ; posée, elle peut traîner
		 *  derrière lui (FollowFast::FullWidth). */
		Vec3d HeadPosition() const;
		/** FollowAim : la tête est posée au sol (action tenue, curseur à portée). */
		bool IsHeadDown() const { return bHeadDown; }
		/** La tête frotte le sol (FollowAim : posée ; motif : action tenue et rang en cours). */
		bool IsWorking() const { return bFollowing ? bHeadDown : (bWasAction && bHasRow); }
		/** Sens du dernier déplacement de la tête (unitaire, dans le plan du sol ; nul au départ). */
		Vec3d HeadDirection() const;
		/** Normale du sol sous la tête. */
		Vec3d HeadUp() const { return bFollowing ? FollowUp : Up; }
		/** Passage en cours, pas encore envoyé (la tête l'envoie au plus tard
		 *  après MaxStrokeMs) : ce que le rendu peut creuser tout de suite, à
		 *  chaque trame, sans attendre. Faux s'il n'y en a pas. */
		bool PendingStroke(HeadStroke& Out) const;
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
		bool MakeFollowStroke(HeadStroke& Out) const;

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
		// FollowAim
		bool bFollowing = false;   // dernière trame en FollowAim
		bool bHeadDown = false;
		Vec3d FollowPos;           // tête, au sol
		Vec3d FollowFrom;          // début du passage en cours
		Vec3d FollowUp;
		Vec3d FollowDir;           // sens du dernier déplacement (unitaire)
		LengthMm FollowWidthMm = 0;     // largeur de l'outil
		LengthMm FollowMinWidthMm = 2;
		int64_t FollowSpeedUmPerMs = 0; // plafond de vitesse à pleine largeur
		// Jonction avec le passage précédent (FullWidth). Deux rectangles
		// enchaînés qui tournent d'un angle θ laissent un coin sale côté
		// extérieur : au total, un disque de la largeur de l'outil par tour
		// complet, soit ~5 % d'un cercle de 1,5 m au balai-brosse (bord en dents
		// de scie). Le passage suivant repart donc en arrière de
		// (largeur / 2) × |sin θ|, ce qui couvre ce coin.
		bool bFollowFull = false;       // FollowFast::FullWidth à la dernière trame
		Vec3d FollowAimPrev;            // curseur à la trame précédente (détection des sauts)
		bool bJoin = false;             // le passage précédent vient de partir, tête posée
		Vec3d JoinDir;                  // sens (unitaire) du passage précédent
	};
}
