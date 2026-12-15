// Pansélinos - Coop du gameplay (lot E0-10) : format des messages et canal.
// Voir Public/Coop/PanCoopProtocol.h.
#include "Coop/PanCoopProtocol.h"

#include <algorithm>
#include <cstring>

namespace Pan::Coop
{
	using namespace Pan::Contracts;

	const char* MsgTypeName(MsgType Type)
	{
		switch (Type)
		{
		case MsgType::None: return "aucun";
		case MsgType::Hello: return "bonjour";
		case MsgType::Stroke: return "passage";
		case MsgType::Tx: return "transaction";
		case MsgType::Unload: return "depot";
		case MsgType::TileRequest: return "demande_tuiles";
		case MsgType::TileRelease: return "rend_tuiles";
		case MsgType::EconomyResync: return "resync_economie";
		case MsgType::Bye: return "au_revoir";
		case MsgType::Build: return "construction";
		case MsgType::BuildResult: return "resultat_construction";
		case MsgType::HqSnapshot: return "instantane_qg";
		case MsgType::Welcome: return "bienvenue";
		case MsgType::Refused: return "refus";
		case MsgType::EconomySnapshot: return "instantane_economie";
		case MsgType::CellTable: return "cellules";
		case MsgType::ReplStroke: return "passage_diffuse";
		case MsgType::Footprint: return "empreinte";
		case MsgType::FootprintTile: return "empreintes_tuile";
		case MsgType::MapCoverage: return "carte";
		case MsgType::StrokeResult: return "resultat_passage";
		case MsgType::LedgerRecord: return "registre";
		case MsgType::TxResult: return "resultat_transaction";
		case MsgType::UnloadResult: return "resultat_depot";
		case MsgType::TileData: return "tuile";
		case MsgType::TileCheck: return "controle_tuile";
		case MsgType::Event: return "evenement";
		case MsgType::Reserve: return "reserve";
		case MsgType::Ready: return "pret";
		case MsgType::Fragment: return "fragment";
		}
		return "inconnu";
	}

	// ------------------------------------------------------------------------
	// Octets.
	// ------------------------------------------------------------------------

	void ByteWriter::U32(uint32_t V)
	{
		for (int I = 0; I < 4; ++I) Out.push_back(static_cast<uint8_t>(V >> (8 * I)));
	}

	void ByteWriter::U64(uint64_t V)
	{
		for (int I = 0; I < 8; ++I) Out.push_back(static_cast<uint8_t>(V >> (8 * I)));
	}

	void ByteWriter::VarU(uint64_t V)
	{
		while (V >= 0x80)
		{
			Out.push_back(static_cast<uint8_t>(V | 0x80));
			V >>= 7;
		}
		Out.push_back(static_cast<uint8_t>(V));
	}

	void ByteWriter::VarI(int64_t V)
	{
		const uint64_t U = static_cast<uint64_t>(V);
		VarU((U << 1) ^ (V < 0 ? ~uint64_t(0) : uint64_t(0)));
	}

	void ByteWriter::F64(double V)
	{
		uint64_t Bits = 0;
		static_assert(sizeof(Bits) == sizeof(V), "double sur 64 bits");
		std::memcpy(&Bits, &V, sizeof(Bits));
		U64(Bits);
	}

	void ByteWriter::Vec(const Vec3d& V)
	{
		F64(V.X);
		F64(V.Y);
		F64(V.Z);
	}

	void ByteWriter::Bytes(const uint8_t* Data, size_t Size)
	{
		VarU(Size);
		Raw(Data, Size);
	}

	void ByteWriter::Raw(const uint8_t* Data, size_t Size)
	{
		if (Size) Out.insert(Out.end(), Data, Data + Size);
	}

	uint8_t ByteReader::U8()
	{
		if (Pos >= Size)
		{
			Fail();
			return 0;
		}
		return Data[Pos++];
	}

	uint32_t ByteReader::U32()
	{
		if (Size - Pos < 4)
		{
			Fail();
			return 0;
		}
		uint32_t V = 0;
		for (int I = 0; I < 4; ++I) V |= uint32_t(Data[Pos++]) << (8 * I);
		return V;
	}

	uint64_t ByteReader::U64()
	{
		if (Size - Pos < 8)
		{
			Fail();
			return 0;
		}
		uint64_t V = 0;
		for (int I = 0; I < 8; ++I) V |= uint64_t(Data[Pos++]) << (8 * I);
		return V;
	}

	uint64_t ByteReader::VarU()
	{
		uint64_t V = 0;
		for (int Shift = 0; Shift < 64; Shift += 7)
		{
			const uint8_t B = U8();
			if (!bOk) return 0;
			if (Shift == 63 && B > 1)
			{
				Fail();
				return 0;
			}
			V |= uint64_t(B & 0x7F) << Shift;
			if ((B & 0x80) == 0) return V;
		}
		Fail();
		return 0;
	}

	int64_t ByteReader::VarI()
	{
		const uint64_t U = VarU();
		const uint64_t Mag = U >> 1;
		return static_cast<int64_t>((U & 1) ? ~Mag : Mag);
	}

	double ByteReader::F64()
	{
		const uint64_t Bits = U64();
		double V = 0.0;
		std::memcpy(&V, &Bits, sizeof(V));
		return V;
	}

	Vec3d ByteReader::Vec()
	{
		Vec3d V;
		V.X = F64();
		V.Y = F64();
		V.Z = F64();
		return V;
	}

	bool ByteReader::Bytes(std::vector<uint8_t>& Out, size_t MaxSize)
	{
		const uint64_t N = VarU();
		if (!bOk || N > MaxSize || N > Remaining())
		{
			Fail();
			Out.clear();
			return false;
		}
		Out.assign(Data + Pos, Data + Pos + N);
		Pos += static_cast<size_t>(N);
		return true;
	}

	uint64_t ByteReader::VarUMax(uint64_t Max)
	{
		const uint64_t V = VarU();
		if (V > Max)
		{
			Fail();
			return 0;
		}
		return V;
	}

	void ByteReader::Skip(size_t N)
	{
		if (N > Remaining())
		{
			Fail();
			return;
		}
		Pos += N;
	}

	// ------------------------------------------------------------------------
	// Messages.
	// ------------------------------------------------------------------------

	namespace
	{
		void PutId(ByteWriter& W, const CommandId& Id)
		{
			W.VarU(Id.Player);
			W.VarU(Id.Seq);
		}

		CommandId GetId(ByteReader& R)
		{
			CommandId Id;
			Id.Player = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
			Id.Seq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			return Id;
		}

		void PutLimits(ByteWriter& W, const StrokeLimits& L)
		{
			W.VarI(L.MaxDustG);
			W.VarI(L.MaxWidthMm);
			W.VarI(L.MaxHeadSpeedMmPerS);
		}

		int32_t GetI32(ByteReader& R)
		{
			const int64_t V = R.VarI();
			if (V < INT32_MIN || V > INT32_MAX)
			{
				R.Fail();
				return 0;
			}
			return static_cast<int32_t>(V);
		}

		StrokeLimits GetLimits(ByteReader& R)
		{
			StrokeLimits L;
			L.MaxDustG = R.VarI();
			L.MaxWidthMm = GetI32(R);
			L.MaxHeadSpeedMmPerS = GetI32(R);
			return L;
		}

		void PutRequest(ByteWriter& W, const TxRequest& M)
		{
			PutId(W, M.Id);
			W.U8(static_cast<uint8_t>(M.Kind));
			W.VarU(M.Target);
			W.VarI(M.Quantity);
			W.VarI(M.TimeMs);
		}

		TxRequest GetRequest(ByteReader& R)
		{
			TxRequest M;
			M.Id = GetId(R);
			M.Kind = static_cast<TxKind>(R.U8());
			M.Target = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			M.Quantity = R.VarI();
			M.TimeMs = R.VarI();
			return M;
		}
	}

	void Encode(ByteWriter& W, const HelloMsg& M)
	{
		W.VarU(M.Protocol);
		W.VarU(M.Contracts);
		W.U64(M.PlayerKey);
	}

	bool Decode(ByteReader& R, HelloMsg& M)
	{
		M.Protocol = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.Contracts = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.PlayerKey = R.U64();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const WelcomeMsg& M)
	{
		W.VarU(M.Protocol);
		W.VarU(M.Player);
		W.VarU(M.NextStrokeSeq);
		W.VarU(M.NextTxSeq);
		W.VarI(M.HostTimeMs);
	}

	bool Decode(ByteReader& R, WelcomeMsg& M)
	{
		M.Protocol = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.Player = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
		M.NextStrokeSeq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.NextTxSeq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.HostTimeMs = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const RefusedMsg& M)
	{
		W.U8(static_cast<uint8_t>(M.Reason));
		W.VarU(M.HostProtocol);
		W.VarU(M.HostContracts);
	}

	bool Decode(ByteReader& R, RefusedMsg& M)
	{
		M.Reason = static_cast<RefuseReason>(R.U8());
		M.HostProtocol = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.HostContracts = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		return R.Ok();
	}

	void Encode(ByteWriter& W, const BlobMsg& M)
	{
		W.Bytes(M.Bytes.data(), M.Bytes.size());
	}

	bool Decode(ByteReader& R, BlobMsg& M)
	{
		return R.Bytes(M.Bytes) && R.Ok();
	}

	void Encode(ByteWriter& W, const CellTableMsg& M)
	{
		W.U8(M.bFull ? 1 : 0);
		W.VarI(M.TeamCleanedCm2);
		W.VarU(M.Cells.size());
		for (const CellValue& C : M.Cells)
		{
			W.U64(C.Cell);
			W.VarI(C.CleanedCm2);
		}
	}

	bool Decode(ByteReader& R, CellTableMsg& M)
	{
		const uint8_t Full = R.U8();
		if (Full > 1) R.Fail();
		M.bFull = Full == 1;
		M.TeamCleanedCm2 = R.VarI();
		const uint64_t N = R.VarUMax(kMaxListEntries);
		M.Cells.clear();
		if (!R.Ok() || N * 9 > R.Remaining()) return false;
		M.Cells.resize(static_cast<size_t>(N));
		for (CellValue& C : M.Cells)
		{
			C.Cell = R.U64();
			C.CleanedCm2 = R.VarI();
		}
		return R.Ok();
	}

	void Encode(ByteWriter& W, const CleanStroke& M)
	{
		PutId(W, M.Id);
		W.VarU(static_cast<uint16_t>(M.Tool));
		W.Vec(M.From);
		W.Vec(M.To);
		W.Vec(M.Up);
		W.VarI(M.WidthMm);
		W.VarI(M.TimeMs);
		W.VarU(M.DurationMs);
	}

	bool Decode(ByteReader& R, CleanStroke& M)
	{
		M.Id = GetId(R);
		M.Tool = static_cast<ToolId>(R.VarUMax(UINT16_MAX));
		M.From = R.Vec();
		M.To = R.Vec();
		M.Up = R.Vec();
		M.WidthMm = GetI32(R);
		M.TimeMs = R.VarI();
		M.DurationMs = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		return R.Ok();
	}

	void Encode(ByteWriter& W, const ReplicatedStroke& M)
	{
		W.VarU(M.HostOrder);
		Encode(W, M.Stroke);
		PutLimits(W, M.Limits);
	}

	bool Decode(ByteReader& R, ReplicatedStroke& M)
	{
		M.HostOrder = R.VarU();
		Decode(R, M.Stroke);
		M.Limits = GetLimits(R);
		return R.Ok();
	}

	void Encode(ByteWriter& W, const StrokeResultMsg& M)
	{
		const CleanResult& C = M.Result;
		PutId(W, C.Stroke);
		W.U8(static_cast<uint8_t>(C.Refusal));
		W.U8(C.Flags);
		W.VarI(C.CleanedCm2);
		W.VarI(C.DustG);
		const uint8_t N = C.NumTouchedCells <= kMaxTouchedCells ? C.NumTouchedCells : uint8_t(kMaxTouchedCells);
		W.U8(N);
		for (uint8_t I = 0; I < N; ++I) W.U64(C.TouchedCells[I]);
		W.VarI(M.ReserveG);
	}

	bool Decode(ByteReader& R, StrokeResultMsg& M)
	{
		CleanResult& C = M.Result;
		C = CleanResult();
		C.Stroke = GetId(R);
		C.Refusal = static_cast<CleanRefusal>(R.U8());
		C.Flags = R.U8();
		C.CleanedCm2 = R.VarI();
		C.DustG = R.VarI();
		const uint8_t N = R.U8();
		if (N > kMaxTouchedCells) R.Fail();
		C.NumTouchedCells = R.Ok() ? N : 0;
		for (uint8_t I = 0; I < C.NumTouchedCells; ++I) C.TouchedCells[I] = R.U64();
		M.ReserveG = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const TxRequest& M)
	{
		PutRequest(W, M);
	}

	bool Decode(ByteReader& R, TxRequest& M)
	{
		M = GetRequest(R);
		return R.Ok();
	}

	void Encode(ByteWriter& W, const TxRecord& M)
	{
		PutRequest(W, M.Request);
		W.U8(static_cast<uint8_t>(M.Status));
		W.VarU(M.LedgerIndex);
		for (int I = 0; I < kNumCurrencies; ++I) W.VarI(M.Delta.Values[I]);
	}

	bool Decode(ByteReader& R, TxRecord& M)
	{
		M.Request = GetRequest(R);
		M.Status = static_cast<TxStatus>(R.U8());
		M.LedgerIndex = R.VarU();
		for (int I = 0; I < kNumCurrencies; ++I) M.Delta.Values[I] = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const UnloadMsg& M)
	{
		PutId(W, M.Id);
		W.VarU(M.Depot);
		W.VarI(M.TimeMs);
	}

	bool Decode(ByteReader& R, UnloadMsg& M)
	{
		M.Id = GetId(R);
		M.Depot = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.TimeMs = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const UnloadResultMsg& M)
	{
		PutId(W, M.Id);
		W.VarU(M.Depot);
		W.U8(static_cast<uint8_t>(M.Status));
		W.U8(M.bReplayed ? 1 : 0);
		W.VarI(M.DepositedG);
		W.VarI(M.SoldG);
		W.VarI(M.ExpectedCredits);
		W.VarU(M.SaleLedgerIndex);
		W.VarI(M.StockAfterG);
		W.VarI(M.ReserveG);
	}

	bool Decode(ByteReader& R, UnloadResultMsg& M)
	{
		M.Id = GetId(R);
		M.Depot = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.Status = static_cast<UnloadStatusWire>(R.U8());
		const uint8_t Replayed = R.U8();
		if (Replayed > 1) R.Fail();
		M.bReplayed = Replayed == 1;
		M.DepositedG = R.VarI();
		M.SoldG = R.VarI();
		M.ExpectedCredits = R.VarI();
		M.SaleLedgerIndex = R.VarU();
		M.StockAfterG = R.VarI();
		M.ReserveG = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const BuildMsg& M)
	{
		PutId(W, M.Id);
		W.U8(M.Kind);
		W.Vec(M.Where);
		W.VarU(M.Hq);
		W.VarI(M.TimeMs);
	}

	bool Decode(ByteReader& R, BuildMsg& M)
	{
		M.Id = GetId(R);
		M.Kind = R.U8();
		M.Where = R.Vec();
		M.Hq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.TimeMs = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const BuildResultMsg& M)
	{
		PutId(W, M.Id);
		W.U8(M.Kind);
		W.U8(static_cast<uint8_t>(M.Status));
		W.U8(M.Tx);
		W.U8(M.bReplayed ? 1 : 0);
		W.VarU(M.Capsule);
		W.VarU(M.DepotRank);
		W.VarU(M.Depot);
		W.VarI(M.MeasuredPermil);
		W.F64(M.NearestM);
		W.VarU(M.LedgerIndex);
	}

	bool Decode(ByteReader& R, BuildResultMsg& M)
	{
		M.Id = GetId(R);
		M.Kind = R.U8();
		M.Status = static_cast<BuildStatusWire>(R.U8());
		M.Tx = R.U8();
		const uint8_t Replayed = R.U8();
		if (Replayed > 1) R.Fail();
		M.bReplayed = Replayed == 1;
		M.Capsule = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.DepotRank = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.Depot = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		const int64_t Permil = R.VarI();
		if (Permil < INT32_MIN || Permil > INT32_MAX) R.Fail();
		M.MeasuredPermil = static_cast<int32_t>(Permil);
		M.NearestM = R.F64();
		M.LedgerIndex = R.VarU();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const TileListMsg& M)
	{
		W.VarU(M.Tiles.size());
		for (const MaskTileId T : M.Tiles) W.U64(T);
	}

	bool Decode(ByteReader& R, TileListMsg& M)
	{
		const uint64_t N = R.VarUMax(kMaxListEntries);
		M.Tiles.clear();
		if (!R.Ok() || N * 8 > R.Remaining())
		{
			R.Fail();
			return false;
		}
		M.Tiles.resize(static_cast<size_t>(N));
		for (MaskTileId& T : M.Tiles) T = R.U64();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const TileDataMsg& M)
	{
		W.U64(M.Tile);
		W.VarU(M.HostOrder);
		W.U64(M.Cell);
		W.VarI(M.CellCleanedCm2);
		W.Bytes(M.Blob.data(), M.Blob.size());
	}

	bool Decode(ByteReader& R, TileDataMsg& M)
	{
		M.Tile = R.U64();
		M.HostOrder = R.VarU();
		M.Cell = R.U64();
		M.CellCleanedCm2 = R.VarI();
		R.Bytes(M.Blob);
		return R.Ok();
	}

	void Encode(ByteWriter& W, const TileCheckMsg& M)
	{
		W.U64(M.Tile);
		W.U64(M.Hash);
	}

	bool Decode(ByteReader& R, TileCheckMsg& M)
	{
		M.Tile = R.U64();
		M.Hash = R.U64();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const GameEvent& M)
	{
		W.VarU(static_cast<uint16_t>(M.Type));
		W.VarU(M.Player);
		W.VarI(M.TimeMs);
		W.VarI(M.Value);
		W.U64(M.Ref);
		W.U8(M.bHasWhere ? 1 : 0);
		if (M.bHasWhere) W.Vec(M.Where);
	}

	bool Decode(ByteReader& R, GameEvent& M)
	{
		M = GameEvent();
		M.Type = static_cast<GameEventType>(R.VarUMax(UINT16_MAX));
		M.Player = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
		M.TimeMs = R.VarI();
		M.Value = R.VarI();
		M.Ref = R.U64();
		const uint8_t Where = R.U8();
		if (Where > 1) R.Fail();
		M.bHasWhere = Where == 1;
		if (M.bHasWhere) M.Where = R.Vec();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const ReserveMsg& M)
	{
		W.VarI(M.ReserveG);
	}

	bool Decode(ByteReader& R, ReserveMsg& M)
	{
		M.ReserveG = R.VarI();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const ReadyMsg& M)
	{
		W.VarU(M.HostOrder);
		W.VarU(M.LedgerSize);
		W.VarI(M.TeamCleanedCm2);
		W.VarU(M.NumPlayers);
	}

	bool Decode(ByteReader& R, ReadyMsg& M)
	{
		M.HostOrder = R.VarU();
		M.LedgerSize = R.VarU();
		M.TeamCleanedCm2 = R.VarI();
		M.NumPlayers = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		return R.Ok();
	}

	void Encode(ByteWriter& W, const ResyncMsg& M)
	{
		W.VarU(M.LedgerSize);
	}

	bool Decode(ByteReader& R, ResyncMsg& M)
	{
		M.LedgerSize = R.VarU();
		return R.Ok();
	}

	// ------------------------------------------------------------------------
	// Canal.
	// ------------------------------------------------------------------------

	namespace
	{
		/** Taille d'un entier variable. */
		size_t VarSize(uint64_t V)
		{
			size_t N = 1;
			while (V >= 0x80)
			{
				V >>= 7;
				++N;
			}
			return N;
		}

		/** Plus petit morceau de fragment qui vaille la peine d'entamer un paquet. */
		constexpr size_t kMinFragmentBytes = 256;
	}

	Channel::Channel(size_t InMaxPacketBytes)
		: MaxPacket(std::min<size_t>(std::max<size_t>(InMaxPacketBytes, kMinFragmentBytes * 2), size_t(1) << 20))
	{
	}

	void Channel::Push(MsgType Type, const std::vector<uint8_t>& Payload)
	{
		std::vector<uint8_t> Message;
		Message.reserve(Payload.size() + 1 + VarSize(Payload.size()));
		ByteWriter W(Message);
		W.U8(static_cast<uint8_t>(Type));
		W.Bytes(Payload.data(), Payload.size());
		OutgoingBytes += Message.size();
		Outgoing.push_back(std::move(Message));
		++Counters.MessagesOut;
	}

	bool Channel::TakePacket(std::vector<uint8_t>& Out)
	{
		Out.clear();
		if (Outgoing.empty()) return false;
		Out.push_back(kPacketMagic0);
		Out.push_back(kPacketMagic1);
		Out.push_back(static_cast<uint8_t>(kProtocolVersion));
		ByteWriter W(Out);
		while (!Outgoing.empty())
		{
			const std::vector<uint8_t>& Front = Outgoing.front();
			const size_t Room = MaxPacket - Out.size();
			if (FrontOffset == 0 && Front.size() <= Room)
			{
				W.Raw(Front.data(), Front.size());
				OutgoingBytes -= Front.size();
				Outgoing.pop_front();
				continue;
			}
			// Le message ne tient pas dans la place qui reste. S'il tiendrait dans
			// un paquet vide, on ferme celui-ci ; sinon on l'envoie en fragments.
			const bool bFitsAlone = FrontOffset == 0 && Front.size() <= MaxPacket - kPacketHeaderBytes;
			if (bFitsAlone || Room < kMinFragmentBytes) break;
			// Fragment : [type][longueur][taille totale][décalage][octets].
			const size_t Total = Front.size();
			const size_t Header = 1 + 3 + VarSize(Total) + VarSize(FrontOffset);  // longueur sur 3 octets au plus (< 2 Mio)
			if (Room <= Header + 16) break;
			const size_t Chunk = std::min(Total - FrontOffset, Room - Header);
			std::vector<uint8_t> Payload;
			ByteWriter P(Payload);
			P.VarU(Total);
			P.VarU(FrontOffset);
			P.Raw(Front.data() + FrontOffset, Chunk);
			W.U8(static_cast<uint8_t>(MsgType::Fragment));
			W.Bytes(Payload.data(), Payload.size());
			FrontOffset += Chunk;
			OutgoingBytes -= Chunk;
			if (FrontOffset == Total)
			{
				Outgoing.pop_front();
				FrontOffset = 0;
			}
			else
			{
				break;  // paquet plein
			}
		}
		++Counters.PacketsOut;
		Counters.BytesOut += Out.size();
		return true;
	}

	bool Channel::Feed(const uint8_t* Data, size_t Size)
	{
		++Counters.PacketsIn;
		Counters.BytesIn += Size;
		if (!Data || Size < kPacketHeaderBytes || Data[0] != kPacketMagic0 || Data[1] != kPacketMagic1
			|| Data[2] != static_cast<uint8_t>(kProtocolVersion))
		{
			++Counters.BadPackets;
			return false;
		}
		if (!ParseMessages(Data + kPacketHeaderBytes, Size - kPacketHeaderBytes, true))
		{
			++Counters.BadPackets;
			Reassembly.clear();
			ReassemblyTotal = 0;
			return false;
		}
		return true;
	}

	bool Channel::ParseMessages(const uint8_t* Data, size_t Size, bool bAllowFragments)
	{
		ByteReader R(Data, Size);
		std::vector<std::pair<MsgType, std::vector<uint8_t>>> Parsed;
		while (R.Ok() && !R.AtEnd())
		{
			const MsgType Type = static_cast<MsgType>(R.U8());
			std::vector<uint8_t> Payload;
			if (!R.Bytes(Payload)) return false;
			if (Type == MsgType::Fragment)
			{
				if (!bAllowFragments) return false;
				ByteReader F(Payload.data(), Payload.size());
				const uint64_t Total = F.VarU();
				const uint64_t Offset = F.VarU();
				if (!F.Ok() || Total == 0 || Total > kMaxMessageBytes + 16) return false;
				if (Offset == 0)
				{
					if (!Reassembly.empty()) return false;
					ReassemblyTotal = Total;
					Reassembly.reserve(static_cast<size_t>(Total));
				}
				if (Total != ReassemblyTotal || Offset != Reassembly.size() || F.Remaining() > Total - Offset) return false;
				Reassembly.insert(Reassembly.end(), F.Cursor(), F.Cursor() + F.Remaining());
				if (Reassembly.size() == Total)
				{
					// Les messages déjà lus de ce paquet passent avant le message recollé.
					for (auto& Entry : Parsed) Incoming.push_back(std::move(Entry));
					Parsed.clear();
					std::vector<uint8_t> Whole;
					Whole.swap(Reassembly);
					ReassemblyTotal = 0;
					if (!ParseMessages(Whole.data(), Whole.size(), false)) return false;
				}
				continue;
			}
			if (!Reassembly.empty()) return false;  // un fragment était en cours
			Parsed.emplace_back(Type, std::move(Payload));
		}
		if (!R.Ok()) return false;
		for (auto& Entry : Parsed)
		{
			Incoming.push_back(std::move(Entry));
		}
		return true;
	}

	bool Channel::Pop(MsgType& Type, std::vector<uint8_t>& Payload)
	{
		if (Incoming.empty()) return false;
		Type = Incoming.front().first;
		Payload = std::move(Incoming.front().second);
		Incoming.pop_front();
		++Counters.MessagesIn;
		return true;
	}
}
