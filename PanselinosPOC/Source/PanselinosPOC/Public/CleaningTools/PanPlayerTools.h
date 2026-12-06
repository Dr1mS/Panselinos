// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Les outils côté joueur et côté hôte.
//
// Chemin d'un geste (contrats E0-0, PanCleaning.h) :
//   machine du joueur : PlayerTools::Tick découpe le geste en CleanStroke
//   -> en coop, E0-10 transporte le passage jusqu'à l'hôte
//   hôte : ToolHost::ProcessStroke vérifie l'outil, calcule les limites
//          (réserve, largeur, vitesse), appelle ICleanAuthority::ApplyStroke
//          (E0-1), crédite la réserve et renvoie le CleanResult
//   -> machine du joueur : PlayerTools::OnStrokeResult met à jour le miroir de
//      la réserve et émet « reserve_pleine » une seule fois par remplissage.
//
// Événements émis (contrat 6) : outil_equipe, outil_debut, outil_fin,
// reserve_pleine (tous « local », sur la machine du joueur).
//
// Changer d'outil n'ajoute aucune touche (Proposition) : un outil acheté
// s'équipe tout seul, et la visière (E0-7) permet de reprendre un ancien outil
// en appelant Equip. Voir PanInputScheme.h.
#pragma once

#include "CleaningTools/PanReserve.h"
#include "CleaningTools/PanToolCatalog.h"
#include "CleaningTools/PanToolHead.h"

#include <utility>
#include <vector>

namespace Pan::CleaningTools
{
	/** Outils, tête et réserve du joueur local. */
	class PlayerTools
	{
	public:
		PlayerTools(PlayerId InPlayer, const ToolBalance& Balance);

		/** Relit l'économie (après un achat). Si un outil vient d'être débloqué
		 *  et bAutoEquipNewTools, équipe le meilleur outil disponible. */
		void SyncEconomy(const IEconomyAuthority* Economy, GameTimeMs Now, IGameEventSink* Events);

		/** Équipe un outil débloqué. Renvoie false s'il ne l'est pas. Émet outil_equipe. */
		bool Equip(ToolId Tool, GameTimeMs Now, IGameEventSink* Events);

		/** Avance d'une trame de DtMs, NowMs étant l'horloge de partie à la fin de
		 *  la trame. Ajoute les passages prêts à Out, numérotés sur le canal
		 *  « passages » du joueur. Réserve pleine : la tête s'arrête (aucun
		 *  passage) tant que l'action reste tenue. */
		void Tick(const ToolHeadInput& Input, uint32_t DtMs, GameTimeMs NowMs, IGameEventSink* Events, std::vector<CleanStroke>& Out);

		/** Résultat de l'hôte pour un passage de ce joueur. */
		void OnStrokeResult(const CleanResult& Result, GameTimeMs Now, IGameEventSink* Events);

		/** Recale la réserve sur la valeur de l'hôte (après un dépôt, à l'arrivée). */
		void SetReserveFromHost(MassG AmountG);

		PlayerToolView View() const;
		ToolId Equipped() const { return EquippedTool; }
		const Reserve& GetReserve() const { return PlayerReserve; }
		const ToolCatalog& Catalog() const { return Tools; }
		ToolCatalog& MutableCatalog() { return Tools; }
		const ToolHead& Head() const { return HeadState; }
		/** Passage en cours de la tête, pas encore envoyé, en CleanStroke
		 *  (Id.Seq = 0 : jamais envoyé, seulement pour creuser le rendu à chaque
		 *  trame, voir Pan::CleanFeel::TraceLayer::SetDraft). */
		bool PendingStroke(CleanStroke& Out) const;
		PlayerId Player() const { return Owner; }

		/** Proposition : un outil acheté s'équipe tout seul. */
		bool bAutoEquipNewTools = true;
		/** Conduite de la tête (la colle du jeu met FollowAim : la brosse suit le curseur). */
		HeadMode Mode = HeadMode::Pattern;

	private:
		void Emit(IGameEventSink* Events, GameEventType Type, GameTimeMs Now, int64_t Value, uint64_t Ref) const;
		void EmitReserveFullIfNeeded(GameTimeMs Now, IGameEventSink* Events);

		PlayerId Owner;
		ToolCatalog Tools;
		ToolHead HeadState;
		Reserve PlayerReserve;
		ToolId EquippedTool = ToolId::None;
		uint32_t NextStrokeSeq = 1;
		bool bActionHeld = false;
		AreaCm2 CleanedCm2 = 0;
		std::vector<HeadStroke> Scratch;
	};

	/** Côté hôte : réserves qui font foi et validation des passages. */
	class ToolHost
	{
	public:
		explicit ToolHost(const ToolBalance& Balance);

		/** L'hôte relit l'économie (E0-4) après chaque achat. */
		void SyncEconomy(const IEconomyAuthority* Economy) { Tools.Sync(Economy); }
		ToolCatalog& MutableCatalog() { return Tools; }
		const ToolCatalog& Catalog() const { return Tools; }

		/** Limites d'un passage de ce joueur avec cet outil. La capacité de sa
		 *  réserve devient celle de l'outil. */
		StrokeLimits LimitsFor(PlayerId Player, ToolId Tool);

		/** Valide l'outil (débloqué), appelle l'autorité de propreté avec les
		 *  limites du joueur, crédite sa réserve. Si le passage est accepté et
		 *  OutReplicated non nul, le remplit pour la diffusion (E0-10). */
		CleanResult ProcessStroke(const CleanStroke& Stroke, ICleanAuthority& Authority, ReplicatedStroke* OutReplicated = nullptr);

		/** Réserve qui fait foi (créée vide au premier appel). */
		Reserve& ReserveOf(PlayerId Player);
		const Reserve* FindReserve(PlayerId Player) const;

		/** Empreinte des réserves, du catalogue et de l'ordre de diffusion. */
		uint64_t StateHash() const;

	private:
		ToolCatalog Tools;
		std::vector<std::pair<PlayerId, Reserve>> Reserves;  // triées par joueur
		uint64_t NextHostOrder = 1;
	};
}
