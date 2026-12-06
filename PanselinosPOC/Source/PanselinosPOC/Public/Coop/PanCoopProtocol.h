// Pansélinos - Coop du gameplay (lot E0-10)
// Protocole entre l'hôte et ses joueurs : format des messages et canal
// ordonné (paquets, fragments).
//
// C++17 pur, aucune dépendance Unreal. La colle Unreal (fil POC) ne fait que
// porter des paquets d'octets : un RPC Server fiable dans un sens, un RPC
// Client fiable dans l'autre, tous deux sur le même acteur (le contrôleur du
// joueur), pour que l'ordre d'envoi soit l'ordre de réception. Tout ce que
// l'hôte envoie à un joueur passe par ce seul canal : passages, tuiles,
// registre, deltas de cellules et événements arrivent dans l'ordre où l'hôte
// les a produits, sans file d'attente ni numéro à recoller chez le client.
//
// GDD §4.1 : l'hôte fait autorité sur la propreté, la Vérité sur l'économie ;
// le déplacement est décidé par le client. GDD §4.4 : transactions
// idempotentes journalisées. Contrats E0-0 : chaque action partagée est une
// commande (CommandId) que l'hôte valide, et que la coop transporte.
//
// Choix du lot (Proposition, le GDD ne les fixe pas) : voir tools/coop/README.md.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Pan::Coop
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::CellId;
	using Pan::Contracts::CleanResult;
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::CommandId;
	using Pan::Contracts::GameEvent;
	using Pan::Contracts::GameTimeMs;
	using Pan::Contracts::LengthMm;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::MassG;
	using Pan::Contracts::PlayerId;
	using Pan::Contracts::ReplicatedStroke;
	using Pan::Contracts::StrokeLimits;
	using Pan::Contracts::TxRecord;
	using Pan::Contracts::TxRequest;
	using Pan::Contracts::Vec3d;

	/** Version du protocole. Un client d'une autre version est refusé. */
	constexpr uint32_t kProtocolVersion = 1;

	/** En-tête de chaque paquet : « PC » puis la version (sur un octet). */
	constexpr uint8_t kPacketMagic0 = 0x50;  // 'P'
	constexpr uint8_t kPacketMagic1 = 0x43;  // 'C'
	constexpr size_t kPacketHeaderBytes = 3;

	/** Taille d'un paquet (Proposition) : 16 Kio. Un message plus gros (tuile,
	 *  instantané de l'économie) part en fragments. Les RPC d'Unreal portent
	 *  des TArray<uint8> bien plus grands, mais un petit paquet garde le canal
	 *  fiable fluide (pas de gros bloc en tête de file). */
	constexpr size_t kDefaultMaxPacketBytes = 16 * 1024;

	/** Bornes de décodage (un paquet mal formé ne fait jamais allouer plus). */
	constexpr size_t kMaxMessageBytes = size_t(8) * 1024 * 1024;
	constexpr size_t kMaxListEntries = 1u << 20;

	/** Types de messages. Valeurs stables : on en ajoute, on ne renumérote pas.
	 *  1..63 : du joueur vers l'hôte ; 64..126 : de l'hôte vers le joueur. */
	enum class MsgType : uint8_t
	{
		None = 0,

		// Joueur -> hôte
		Hello = 1,           // HelloMsg : version, clé du joueur
		Stroke = 2,          // CleanStroke (canal « passages »)
		Tx = 3,              // TxRequest (canal « transactions »)
		Unload = 4,          // UnloadMsg : vider la réserve au dépôt (canal « transactions »)
		TileRequest = 5,     // TileListMsg : tuiles que le joueur vient de charger
		TileRelease = 6,     // TileListMsg : tuiles que le joueur a déchargées
		EconomyResync = 7,   // ResyncMsg : le miroir de l'économie a décroché
		Bye = 8,             // départ propre (sans contenu)
		StrokeQ = 9,         // CleanStroke au format compact (StrokeCodec), joueur implicite

		// Hôte -> joueur
		Welcome = 64,        // WelcomeMsg : identifiant, séquences de départ
		Refused = 65,        // RefusedMsg : version, partie pleine, clé déjà connectée
		EconomySnapshot = 66,// BlobMsg : EconomyAuthority::Save() de la Vérité
		CellTable = 67,      // CellTableMsg : cumuls de cellules (complet ou variations)
		ReplStroke = 68,     // ReplicatedStroke à rejouer
		StrokeResult = 69,   // StrokeResultMsg : résultat d'un passage du joueur + sa réserve
		LedgerRecord = 70,   // TxRecord accepté, dans l'ordre du registre
		TxResult = 71,       // TxRecord d'une commande du joueur refusée ou rejouée
		UnloadResult = 72,   // UnloadResultMsg
		TileData = 73,       // TileDataMsg : ExportTile de l'hôte
		TileCheck = 74,      // TileCheckMsg : empreinte d'une tuile à comparer
		Event = 75,          // GameEvent d'hôte
		Reserve = 76,        // ReserveMsg : réserve du joueur (fait foi)
		Ready = 77,          // ReadyMsg : fin de l'instantané d'arrivée
		ReplStrokeQ = 78,    // ReplicatedStroke au format compact (StrokeCodec), sans HostOrder
		Redirect = 79,       // RedirectMsg : rejoindre un autre hôte de zone (multi-hôte)

		// 128..191 : entre hôtes (Zones/, multi-hôte) ; jamais vers un joueur.

		// Transport
		Fragment = 127,      // morceau d'un message trop gros pour un paquet
	};

	/** Nom stable d'un type (journaux, tests). */
	const char* MsgTypeName(MsgType Type);

	// ------------------------------------------------------------------------
	// Écriture et lecture d'octets : petit-boutiste, entiers variables (LEB128,
	// zigzag pour les signés), doubles par leurs 64 bits exacts. Le lecteur ne
	// lève jamais d'exception : il passe en échec et renvoie des zéros.
	// ------------------------------------------------------------------------

	class ByteWriter
	{
	public:
		explicit ByteWriter(std::vector<uint8_t>& InOut) : Out(InOut) {}
		void U8(uint8_t V) { Out.push_back(V); }
		void U32(uint32_t V);
		void U64(uint64_t V);
		void VarU(uint64_t V);
		void VarI(int64_t V);
		void F64(double V);
		void Vec(const Vec3d& V);
		void Bytes(const uint8_t* Data, size_t Size);  // longueur variable puis octets
		void Raw(const uint8_t* Data, size_t Size);

	private:
		std::vector<uint8_t>& Out;
	};

	class ByteReader
	{
	public:
		ByteReader(const uint8_t* InData, size_t InSize) : Data(InData), Size(InSize) {}
		uint8_t U8();
		uint32_t U32();
		uint64_t U64();
		uint64_t VarU();
		int64_t VarI();
		double F64();
		Vec3d Vec();
		/** Longueur variable puis octets ; échec au-delà de MaxSize. */
		bool Bytes(std::vector<uint8_t>& Out, size_t MaxSize = kMaxMessageBytes);
		/** Entier variable borné (taille de liste, valeur d'énumération). */
		uint64_t VarUMax(uint64_t Max);
		bool Ok() const { return bOk; }
		bool AtEnd() const { return Pos == Size; }
		size_t Remaining() const { return Size - Pos; }
		const uint8_t* Cursor() const { return Data + Pos; }
		void Skip(size_t N);
		void Fail() { bOk = false; Pos = Size; }

	private:
		const uint8_t* Data;
		size_t Size;
		size_t Pos = 0;
		bool bOk = true;
	};

	// ------------------------------------------------------------------------
	// Messages.
	// ------------------------------------------------------------------------

	struct HelloMsg
	{
		uint32_t Protocol = kProtocolVersion;
		uint32_t Contracts = Pan::Contracts::kVersion;
		uint64_t PlayerKey = 0;  // identité stable du joueur (Steam, EOS...), choisie par la colle
	};

	struct WelcomeMsg
	{
		uint32_t Protocol = kProtocolVersion;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t NextStrokeSeq = 1;  // première séquence libre du canal « passages »
		uint32_t NextTxSeq = 1;      // première séquence libre du canal « transactions »
		GameTimeMs HostTimeMs = 0;   // horloge de partie de l'hôte à l'envoi
	};

	enum class RefuseReason : uint8_t
	{
		None = 0,
		ProtocolMismatch = 1,   // version du protocole ou des contrats différente
		Full = 2,               // plus de place
		AlreadyConnected = 3,   // cette clé de joueur est déjà connectée
		NotHello = 4,           // premier message autre que Hello
	};

	struct RefusedMsg
	{
		RefuseReason Reason = RefuseReason::None;
		uint32_t HostProtocol = kProtocolVersion;
		uint32_t HostContracts = Pan::Contracts::kVersion;
	};

	struct BlobMsg
	{
		std::vector<uint8_t> Bytes;
	};

	struct CellValue
	{
		CellId Cell = Pan::Contracts::kNoCell;
		AreaCm2 CleanedCm2 = 0;
	};

	struct CellTableMsg
	{
		bool bFull = false;          // vrai : table complète (arrivée) ; faux : variations
		AreaCm2 TeamCleanedCm2 = 0;  // cumul de l'équipe chez l'hôte
		std::vector<CellValue> Cells;
	};

	struct StrokeResultMsg
	{
		CleanResult Result;   // Stroke = CommandId tel qu'envoyé (séquence du canal)
		MassG ReserveG = 0;   // réserve du joueur chez l'hôte après le passage
	};

	struct UnloadMsg
	{
		CommandId Id;         // canal « transactions » du joueur
		uint32_t Depot = 0;   // Pan::Depot::DepotId
		GameTimeMs TimeMs = 0;
	};

	/** Valeurs de Pan::Depot::UnloadStatus, plus une valeur du protocole. */
	enum class UnloadStatusWire : uint8_t
	{
		Accepted = 0,
		Malformed = 1,
		WrongDepot = 2,
		TooFar = 3,
		Stale = 4,
		NoDepot = 100,  // aucun dépôt de cet identifiant chez l'hôte
	};

	struct UnloadResultMsg
	{
		CommandId Id;
		uint32_t Depot = 0;
		UnloadStatusWire Status = UnloadStatusWire::Accepted;
		bool bReplayed = false;
		MassG DepositedG = 0;
		MassG SoldG = 0;
		int64_t ExpectedCredits = 0;
		uint64_t SaleLedgerIndex = 0;  // 0 : pas de vente (stock sous un lot, ou vente refusée)
		MassG StockAfterG = 0;
		MassG ReserveG = 0;            // réserve du joueur après le dépôt
	};

	struct TileListMsg
	{
		std::vector<MaskTileId> Tiles;
	};

	struct TileDataMsg
	{
		MaskTileId Tile = 0;
		uint64_t HostOrder = 0;       // passages appliqués par l'hôte quand la tuile est partie
		CellId Cell = Pan::Contracts::kNoCell;
		AreaCm2 CellCleanedCm2 = 0;   // cumul de la cellule de propreté de la tuile
		std::vector<uint8_t> Blob;    // ExportTile ; vide si l'hôte ne connaît pas cette tuile
	};

	struct TileCheckMsg
	{
		MaskTileId Tile = 0;
		uint64_t Hash = 0;  // CleanlinessAuthority::TileHash chez l'hôte, à cet endroit du canal
	};

	struct ReserveMsg
	{
		MassG ReserveG = 0;
	};

	struct ReadyMsg
	{
		uint64_t HostOrder = 0;
		uint64_t LedgerSize = 0;
		AreaCm2 TeamCleanedCm2 = 0;
		uint32_t NumPlayers = 0;
	};

	struct ResyncMsg
	{
		uint64_t LedgerSize = 0;  // taille du registre du miroir
	};

	/** Multi-hôte (Proposition) : le joueur doit quitter cet hôte (Bye) et se
	 *  présenter à l'hôte TargetHost ; la colle sait le joindre. Il garde son
	 *  masque et son miroir d'économie, et redemande ses tuiles. */
	struct RedirectMsg
	{
		uint32_t TargetHost = 0;
		uint64_t Ticket = 0;  // numéro de la bascule (journaux)
	};

	// ------------------------------------------------------------------------
	// Format compact des passages (Proposition, lot « coop à 8 sur 2 hôtes »).
	//
	// La brosse libre peut produire 42 passages par seconde, de ~95 octets
	// chacun au format de base (trois vecteurs en doubles). Le format compact :
	// - arrondit le passage sur une grille fixe AVANT qu'il soit appliqué
	//   (positions au 1/8192 m = 0,12 mm, normale au 1/65536) : l'hôte applique
	//   la valeur arrondie et tout le monde rejoue exactement les mêmes doubles ;
	//   les facteurs sont des puissances de deux, donc l'arrondi et le retour
	//   sont exacts dans tous les modes flottants ;
	// - code chaque passage par écart au précédent du même joueur dans ce canal
	//   (départ = arrivée du précédent, même normale, même outil, séquence
	//   suivante : un bit chacun). Le canal étant fiable et ordonné, l'encodeur
	//   et le décodeur tiennent le même état.
	// ------------------------------------------------------------------------

	constexpr double kStrokePosUnitsPerM = 8192.0;
	constexpr double kStrokeUpUnits = 65536.0;

	/** Passage arrondi sur la grille du format compact (idempotent). */
	CleanStroke QuantizeStroke(const CleanStroke& Stroke);

	/** État d'un sens d'un canal compact : le dernier passage de chaque joueur. */
	class StrokeCodec
	{
	public:
		struct Prev
		{
			int64_t To[3] = { 0, 0, 0 };
			int64_t Up[3] = { 0, 0, 0 };
			GameTimeMs TimeMs = 0;
			uint32_t Seq = 0;
			uint16_t Tool = 0;
			LengthMm WidthMm = 0;
			StrokeLimits Limits;
		};
		std::map<PlayerId, Prev> ByPlayer;
	};

	/** Passage d'un joueur (StrokeQ) : le joueur n'est pas transmis, l'hôte le
	 *  connaît par la connexion. Le passage doit être déjà arrondi. */
	void EncodeCompact(ByteWriter& W, const CleanStroke& M, StrokeCodec& Codec);
	bool DecodeCompact(ByteReader& R, PlayerId Player, CleanStroke& M, StrokeCodec& Codec);
	/** Passage diffusé (ReplStrokeQ) : HostOrder n'est pas transmis (0 à l'arrivée). */
	void EncodeCompact(ByteWriter& W, const ReplicatedStroke& M, StrokeCodec& Codec);
	bool DecodeCompact(ByteReader& R, ReplicatedStroke& M, StrokeCodec& Codec);

	// Encodage (sans le type) et décodage d'un contenu. Decode renvoie false si
	// le contenu est tronqué, trop long ou hors bornes.
	void Encode(ByteWriter& W, const HelloMsg& M);
	void Encode(ByteWriter& W, const WelcomeMsg& M);
	void Encode(ByteWriter& W, const RefusedMsg& M);
	void Encode(ByteWriter& W, const BlobMsg& M);
	void Encode(ByteWriter& W, const CellTableMsg& M);
	void Encode(ByteWriter& W, const CleanStroke& M);
	void Encode(ByteWriter& W, const ReplicatedStroke& M);
	void Encode(ByteWriter& W, const StrokeResultMsg& M);
	void Encode(ByteWriter& W, const TxRequest& M);
	void Encode(ByteWriter& W, const TxRecord& M);
	void Encode(ByteWriter& W, const UnloadMsg& M);
	void Encode(ByteWriter& W, const UnloadResultMsg& M);
	void Encode(ByteWriter& W, const TileListMsg& M);
	void Encode(ByteWriter& W, const TileDataMsg& M);
	void Encode(ByteWriter& W, const TileCheckMsg& M);
	void Encode(ByteWriter& W, const GameEvent& M);
	void Encode(ByteWriter& W, const ReserveMsg& M);
	void Encode(ByteWriter& W, const ReadyMsg& M);
	void Encode(ByteWriter& W, const ResyncMsg& M);
	void Encode(ByteWriter& W, const RedirectMsg& M);

	bool Decode(ByteReader& R, HelloMsg& M);
	bool Decode(ByteReader& R, WelcomeMsg& M);
	bool Decode(ByteReader& R, RefusedMsg& M);
	bool Decode(ByteReader& R, BlobMsg& M);
	bool Decode(ByteReader& R, CellTableMsg& M);
	bool Decode(ByteReader& R, CleanStroke& M);
	bool Decode(ByteReader& R, ReplicatedStroke& M);
	bool Decode(ByteReader& R, StrokeResultMsg& M);
	bool Decode(ByteReader& R, TxRequest& M);
	bool Decode(ByteReader& R, TxRecord& M);
	bool Decode(ByteReader& R, UnloadMsg& M);
	bool Decode(ByteReader& R, UnloadResultMsg& M);
	bool Decode(ByteReader& R, TileListMsg& M);
	bool Decode(ByteReader& R, TileDataMsg& M);
	bool Decode(ByteReader& R, TileCheckMsg& M);
	bool Decode(ByteReader& R, GameEvent& M);
	bool Decode(ByteReader& R, ReserveMsg& M);
	bool Decode(ByteReader& R, ReadyMsg& M);
	bool Decode(ByteReader& R, ResyncMsg& M);
	bool Decode(ByteReader& R, RedirectMsg& M);

	/** Décode un contenu entier (rien ne doit rester après). */
	template <class T>
	bool DecodePayload(const std::vector<uint8_t>& Payload, T& Out)
	{
		ByteReader R(Payload.data(), Payload.size());
		return Decode(R, Out) && R.Ok() && R.AtEnd();
	}

	// ------------------------------------------------------------------------
	// Canal : messages -> paquets d'au plus MaxPacketBytes, et l'inverse.
	// Paquet : 'P' 'C' version, puis des messages [type][longueur][contenu].
	// Un message trop gros part en messages Fragment [taille totale][décalage]
	// [octets], recollés à l'arrivée (le canal est fiable et ordonné). Un type
	// inconnu est sauté grâce à sa longueur.
	// ------------------------------------------------------------------------

	struct ChannelStats
	{
		uint64_t PacketsOut = 0;
		uint64_t BytesOut = 0;
		uint64_t MessagesOut = 0;
		uint64_t PacketsIn = 0;
		uint64_t BytesIn = 0;
		uint64_t MessagesIn = 0;
		uint64_t BadPackets = 0;    // en-tête invalide, message tronqué, fragment incohérent
	};

	class Channel
	{
	public:
		explicit Channel(size_t InMaxPacketBytes = kDefaultMaxPacketBytes);

		/** Ajoute un message à envoyer. */
		void Push(MsgType Type, const std::vector<uint8_t>& Payload);
		template <class T>
		void Send(MsgType Type, const T& Message)
		{
			std::vector<uint8_t> Payload;
			ByteWriter W(Payload);
			Encode(W, Message);
			Push(Type, Payload);
		}
		/** Message sans contenu (Bye). */
		void SendEmpty(MsgType Type) { Push(Type, std::vector<uint8_t>()); }

		/** Prochain paquet à envoyer ; false s'il n'y a rien. */
		bool TakePacket(std::vector<uint8_t>& Out);
		bool HasOutgoing() const { return !Outgoing.empty(); }
		size_t PendingBytes() const { return OutgoingBytes; }

		/** Paquet reçu. false s'il est invalide (le fragment en cours est abandonné ; le canal fiable ne devrait jamais en livrer). */
		bool Feed(const uint8_t* Data, size_t Size);
		/** Message complet suivant ; false s'il n'y en a pas. */
		bool Pop(MsgType& Type, std::vector<uint8_t>& Payload);

		const ChannelStats& Stats() const { return Counters; }
		size_t MaxPacketBytes() const { return MaxPacket; }

	private:
		size_t MaxPacket;
		std::deque<std::vector<uint8_t>> Outgoing;  // messages encodés [type][longueur][contenu]
		size_t FrontOffset = 0;                     // octets du premier message déjà partis en fragments
		size_t OutgoingBytes = 0;
		std::vector<uint8_t> Reassembly;
		uint64_t ReassemblyTotal = 0;
		std::deque<std::pair<MsgType, std::vector<uint8_t>>> Incoming;
		ChannelStats Counters;

		bool ParseMessages(const uint8_t* Data, size_t Size, bool bAllowFragments);
	};
}
