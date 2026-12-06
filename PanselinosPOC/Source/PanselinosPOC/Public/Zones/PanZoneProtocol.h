// Pansélinos - Coop à 8 joueurs sur 2 hôtes (Proposition, voir tools/zones/README.md)
// Messages entre hôtes de zone, et entre un hôte et la Vérité.
//
// Même canal que la coop E0-10 (Pan::Coop::Channel : fiable, ordonné, paquets
// et fragments), types 128..191 réservés par PanCoopProtocol.h. La colle les
// porte comme elle veut (socket entre les deux PC, boucle locale entre l'hôte
// créateur et la Vérité qui tourne dans le même processus) : il suffit que
// chaque sens d'un lien livre les paquets dans l'ordre, sans perte.
//
// GDD §4.1 : la Vérité tient la sauvegarde, l'économie et la carte globale de
// propreté ; les hôtes de zone lui envoient leurs deltas toutes les 1 à 5 s.
// GDD §4.3 : bascule par ticket, bande d'hystérésis. GDD §4.4 : transactions
// idempotentes journalisées.
#pragma once

#include "Coop/PanCoopProtocol.h"
#include "Zones/PanZoneMap.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace Pan::Zones
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::CleanResult;
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::IEconomyAuthority;
	using Pan::Contracts::GameEvent;
	using Pan::Contracts::GameTimeMs;
	using Pan::Contracts::MassG;
	using Pan::Contracts::PlayerId;
	using Pan::Contracts::ReplicatedStroke;
	using Pan::Contracts::TxRecord;
	using Pan::Contracts::TxRequest;
	using Pan::Coop::ByteReader;
	using Pan::Coop::ByteWriter;
	using Pan::Coop::CellValue;
	using Pan::Coop::MsgType;

	constexpr uint32_t kZoneProtocolVersion = 1;

	/** Types (valeurs stables, dans la plage 128..191 de MsgType). */
	namespace ZoneMsg
	{
		// Hôte -> Vérité
		constexpr MsgType HostHello = MsgType(128);       // HostHelloMsg
		constexpr MsgType ArrivalRequest = MsgType(129);  // ArrivalRequestMsg : un joueur se présente ici
		constexpr MsgType Departure = MsgType(130);       // DepartureMsg : un joueur quitte cet hôte (ticket)
		constexpr MsgType ForwardTx = MsgType(131);       // TxRequest d'un joueur d'ici
		constexpr MsgType CellDeltas = MsgType(132);      // CellListMsg : cumuls des cellules possédées qui ont changé
		constexpr MsgType LateDust = MsgType(133);        // DustMsg : poussière d'un joueur parti d'ici
		constexpr MsgType EconomyResync = MsgType(134);   // (vide) le miroir a décroché

		// Entre hôtes de zone
		constexpr MsgType PeerHello = MsgType(140);       // PeerHelloMsg
		constexpr MsgType Subscribe = MsgType(141);       // SubscribeMsg : copies de tuiles voulues ou rendues
		constexpr MsgType PeerTile = MsgType(142);        // PeerTileMsg : tuile du propriétaire
		constexpr MsgType PeerStroke = MsgType(143);      // ReplicatedStroke, format de base
		constexpr MsgType PeerStrokeResult = MsgType(144);// PeerStrokeResultMsg : part du propriétaire
		constexpr MsgType PeerTileCheck = MsgType(145);   // PeerTileCheckMsg
		constexpr MsgType PeerPose = MsgType(146);        // PeerPoseMsg : joueurs d'ici (résidence, bascule)
		constexpr MsgType PeerStrokeQ = MsgType(147);     // ReplicatedStroke, format compact (StrokeCodec du lien)

		// Vérité -> hôte
		constexpr MsgType TruthWelcome = MsgType(160);    // TruthWelcomeMsg
		constexpr MsgType ArrivalGrant = MsgType(161);    // ArrivalGrantMsg
		constexpr MsgType TxOutcome = MsgType(162);       // TxOutcomeMsg
		constexpr MsgType Ledger = MsgType(163);          // TxRecord accepté, dans l'ordre du registre
		constexpr MsgType GlobalCells = MsgType(164);     // CellListMsg : cumuls des cellules des autres hôtes
		constexpr MsgType TruthEvent = MsgType(165);      // GameEvent d'équipe (premier m², paliers)
		constexpr MsgType PlayerDust = MsgType(166);      // DustMsg : poussière à rendre à un joueur d'ici
		constexpr MsgType EconomySnapshot = MsgType(167); // Coop::BlobMsg : EconomyAuthority::Save()
	}

	const char* ZoneMsgName(MsgType Type);

	struct HostHelloMsg
	{
		uint32_t Protocol = kZoneProtocolVersion;
		HostId Host = kNoHost;
	};

	struct PeerHelloMsg
	{
		uint32_t Protocol = kZoneProtocolVersion;
		HostId Host = kNoHost;
	};

	struct ArrivalRequestMsg
	{
		uint64_t PlayerKey = 0;
	};

	/** Ticket de bascule (Proposition) : ce que le joueur emporte. */
	struct DepartureMsg
	{
		uint64_t PlayerKey = 0;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t MaxStrokeSeq = 0;
		uint32_t MaxTxSeq = 0;
		MassG ReserveG = 0;
		MassG ReserveCapacityG = 0;
		bool bRedirected = false;
		/** Messages envoyés à chaque autre hôte au moment du départ : l'hôte
		 *  d'arrivée attend de les avoir reçus avant d'accueillir le joueur
		 *  (ses derniers passages, relayés, passent avant les suivants). */
		std::vector<std::pair<HostId, uint64_t>> PeerMarks;
	};

	struct ArrivalGrantMsg
	{
		uint64_t PlayerKey = 0;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t MaxStrokeSeq = 0;
		uint32_t MaxTxSeq = 0;
		MassG ReserveG = 0;
		MassG ReserveCapacityG = 0;
		HostId FromHost = kNoHost;   // hôte quitté (0 : nouveau joueur, ou parti depuis longtemps)
		uint64_t PeerMark = 0;       // messages de FromHost à avoir reçus avant d'accueillir
	};

	struct TxOutcomeMsg
	{
		TxRecord Record;
		bool bNew = false;
	};

	struct CellListMsg
	{
		AreaCm2 TeamCleanedCm2 = 0;  // GlobalCells : cumul d'équipe à la Vérité
		std::vector<CellValue> Cells;
	};

	struct DustMsg
	{
		PlayerId Player = Pan::Contracts::kNoPlayer;
		MassG DustG = 0;
	};

	struct TruthWelcomeMsg
	{
		std::vector<uint8_t> ZoneMapBytes;   // ZoneMap::Save
		std::vector<uint8_t> EconomyBytes;   // EconomyAuthority::Save
		CellListMsg Cells;                   // toutes les cellules connues
	};

	enum class SubscribeOp : uint8_t
	{
		Add = 0,       // copie voulue (première fois, ou de nouveau)
		Remove = 1,    // copie rendue
	};

	struct SubscribeMsg
	{
		SubscribeOp Op = SubscribeOp::Add;
		/** Tuile et numéro de demande (l'abonné ne garde que la réponse à sa dernière demande). */
		std::vector<std::pair<MaskTileId, uint32_t>> Tiles;
	};

	struct PeerTileMsg
	{
		MaskTileId Tile = 0;
		uint32_t Request = 0;
		CellId Cell = Pan::Contracts::kNoCell;
		AreaCm2 CellCleanedCm2 = 0;
		std::vector<uint8_t> Blob;   // vide : refus (cet hôte n'en est pas, ou plus, propriétaire)
	};

	struct PeerStrokeResultMsg
	{
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t Seq = 0;
		AreaCm2 CleanedCm2 = 0;
		MassG DustG = 0;
	};

	struct PeerTileCheckMsg
	{
		MaskTileId Tile = 0;
		uint64_t Hash = 0;
		uint64_t StrokesIn = 0;   // passages reçus de l'abonné quand l'empreinte a été prise
	};

	struct PeerPoseMsg
	{
		std::vector<std::pair<PlayerId, Vec3d>> Players;
	};

	// Messages de la coop E0-10 réutilisés (TxRecord, TxRequest, GameEvent, BlobMsg...).
	using Pan::Coop::Decode;
	using Pan::Coop::Encode;

	void Encode(ByteWriter& W, const HostHelloMsg& M);
	void Encode(ByteWriter& W, const PeerHelloMsg& M);
	void Encode(ByteWriter& W, const ArrivalRequestMsg& M);
	void Encode(ByteWriter& W, const DepartureMsg& M);
	void Encode(ByteWriter& W, const ArrivalGrantMsg& M);
	void Encode(ByteWriter& W, const TxOutcomeMsg& M);
	void Encode(ByteWriter& W, const CellListMsg& M);
	void Encode(ByteWriter& W, const DustMsg& M);
	void Encode(ByteWriter& W, const TruthWelcomeMsg& M);
	void Encode(ByteWriter& W, const SubscribeMsg& M);
	void Encode(ByteWriter& W, const PeerTileMsg& M);
	void Encode(ByteWriter& W, const PeerStrokeResultMsg& M);
	void Encode(ByteWriter& W, const PeerTileCheckMsg& M);
	void Encode(ByteWriter& W, const PeerPoseMsg& M);

	bool Decode(ByteReader& R, HostHelloMsg& M);
	bool Decode(ByteReader& R, PeerHelloMsg& M);
	bool Decode(ByteReader& R, ArrivalRequestMsg& M);
	bool Decode(ByteReader& R, DepartureMsg& M);
	bool Decode(ByteReader& R, ArrivalGrantMsg& M);
	bool Decode(ByteReader& R, TxOutcomeMsg& M);
	bool Decode(ByteReader& R, CellListMsg& M);
	bool Decode(ByteReader& R, DustMsg& M);
	bool Decode(ByteReader& R, TruthWelcomeMsg& M);
	bool Decode(ByteReader& R, SubscribeMsg& M);
	bool Decode(ByteReader& R, PeerTileMsg& M);
	bool Decode(ByteReader& R, PeerStrokeResultMsg& M);
	bool Decode(ByteReader& R, PeerTileCheckMsg& M);
	bool Decode(ByteReader& R, PeerPoseMsg& M);

	/** Décode un contenu entier (rien ne doit rester après). */
	template <class T>
	bool DecodeZone(const std::vector<uint8_t>& Payload, T& Out)
	{
		ByteReader R(Payload.data(), Payload.size());
		return Decode(R, Out) && R.Ok() && R.AtEnd();
	}

	/** Encode un message dans un contenu. */
	template <class T>
	std::vector<uint8_t> EncodeZone(const T& Message)
	{
		std::vector<uint8_t> Payload;
		ByteWriter W(Payload);
		Encode(W, Message);
		return Payload;
	}
}
