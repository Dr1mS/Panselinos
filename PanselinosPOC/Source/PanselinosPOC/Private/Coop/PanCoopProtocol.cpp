// Pansélinos - Coop du gameplay (lot E0-10) : format des messages et canal.
// Voir Public/Coop/PanCoopProtocol.h.
#include "Coop/PanCoopProtocol.h"

#include <algorithm>
#include <climits>
#include <cmath>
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
		case MsgType::Welcome: return "bienvenue";
		case MsgType::Refused: return "refus";
		case MsgType::EconomySnapshot: return "instantane_economie";
		case MsgType::CellTable: return "cellules";
		case MsgType::ReplStroke: return "passage_diffuse";
		case MsgType::StrokeResult: return "resultat_passage";
		case MsgType::LedgerRecord: return "registre";
		case MsgType::TxResult: return "resultat_transaction";
		case MsgType::UnloadResult: return "resultat_depot";
		case MsgType::TileData: return "tuile";
		case MsgType::TileCheck: return "controle_tuile";
		case MsgType::Event: return "evenement";
		case MsgType::Reserve: return "reserve";
		case MsgType::Ready: return "pret";
		case MsgType::StrokeQ: return "passage_compact";
		case MsgType::ReplStrokeQ: return "passage_diffuse_compact";
		case MsgType::Redirect: return "bascule";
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

	// ------------------------------------------------------------------------
	// Bascule vers un autre hôte (multi-hôte).
	// ------------------------------------------------------------------------

	void Encode(ByteWriter& W, const RedirectMsg& M)
	{
		W.VarU(M.TargetHost);
		W.U64(M.Ticket);
	}

	bool Decode(ByteReader& R, RedirectMsg& M)
	{
		M.TargetHost = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		M.Ticket = R.U64();
		return R.Ok();
	}

	// ------------------------------------------------------------------------
	// Format compact des passages.
	// ------------------------------------------------------------------------

	namespace
	{
		enum CompactFlags : uint8_t
		{
			Compact_FromIsPrevTo = 1 << 0,
			Compact_SameUp = 1 << 1,
			Compact_SameToolWidth = 1 << 2,
			Compact_NextSeq = 1 << 3,
			Compact_SameLimits = 1 << 4,
		};

		// Les facteurs sont des puissances de deux : multiplier et diviser est
		// exact, l'arrondi (llround) ne dépend pas du mode flottant.
		int64_t QPos(double V) { return std::llround(V * kStrokePosUnitsPerM); }
		int64_t QUp(double V) { return std::llround(V * kStrokeUpUnits); }
		double DPos(int64_t Q) { return double(Q) / kStrokePosUnitsPerM; }
		double DUp(int64_t Q) { return double(Q) / kStrokeUpUnits; }

		void QVec(const Vec3d& V, int64_t Out[3], int64_t (*Q)(double))
		{
			Out[0] = Q(V.X);
			Out[1] = Q(V.Y);
			Out[2] = Q(V.Z);
		}

		bool SameLimits(const StrokeLimits& A, const StrokeLimits& B)
		{
			return A.MaxDustG == B.MaxDustG && A.MaxWidthMm == B.MaxWidthMm && A.MaxHeadSpeedMmPerS == B.MaxHeadSpeedMmPerS;
		}

		/** Fini, lu dans les bits (std::isfinite ne tient pas en fast-math). */
		bool FiniteBits(double V)
		{
			uint64_t Bits = 0;
			std::memcpy(&Bits, &V, sizeof(Bits));
			return ((Bits >> 52) & 0x7FFu) != 0x7FFu;
		}

		bool FiniteVec(const Vec3d& V)
		{
			return FiniteBits(V.X) && FiniteBits(V.Y) && FiniteBits(V.Z);
		}

		/** Bornes de la grille : |position| < 2^40 m·unités, normale < 2^20 unités. */
		bool PosInRange(const Vec3d& V)
		{
			const double L = 1.0e8;  // 100 000 km : bien au-delà de la Lune
			return FiniteVec(V) && std::fabs(V.X) < L && std::fabs(V.Y) < L && std::fabs(V.Z) < L;
		}

		bool UpInRange(const Vec3d& V)
		{
			return FiniteVec(V) && std::fabs(V.X) < 16.0 && std::fabs(V.Y) < 16.0 && std::fabs(V.Z) < 16.0;
		}

		void EncodeBody(ByteWriter& W, const CleanStroke& M, StrokeCodec::Prev& P, bool bHas, uint8_t ExtraFlags)
		{
			int64_t From[3], To[3], Up[3];
			QVec(M.From, From, QPos);
			QVec(M.To, To, QPos);
			QVec(M.Up, Up, QUp);
			const uint16_t Tool = static_cast<uint16_t>(M.Tool);
			uint8_t Flags = ExtraFlags;
			if (bHas && From[0] == P.To[0] && From[1] == P.To[1] && From[2] == P.To[2]) Flags |= Compact_FromIsPrevTo;
			if (bHas && Up[0] == P.Up[0] && Up[1] == P.Up[1] && Up[2] == P.Up[2]) Flags |= Compact_SameUp;
			if (bHas && Tool == P.Tool && M.WidthMm == P.WidthMm) Flags |= Compact_SameToolWidth;
			if (bHas && M.Id.Seq == P.Seq + 1) Flags |= Compact_NextSeq;
			W.U8(Flags);
			if (!(Flags & Compact_NextSeq)) W.VarU(M.Id.Seq);
			if (!(Flags & Compact_SameToolWidth))
			{
				W.VarU(Tool);
				W.VarI(M.WidthMm);
			}
			if (!(Flags & Compact_FromIsPrevTo))
			{
				for (int I = 0; I < 3; ++I) W.VarI(From[I] - P.To[I]);
			}
			for (int I = 0; I < 3; ++I) W.VarI(To[I] - From[I]);
			if (!(Flags & Compact_SameUp))
			{
				for (int I = 0; I < 3; ++I) W.VarI(Up[I] - P.Up[I]);
			}
			W.VarI(M.TimeMs - P.TimeMs);
			W.VarU(M.DurationMs);
			for (int I = 0; I < 3; ++I)
			{
				P.To[I] = To[I];
				P.Up[I] = Up[I];
			}
			P.TimeMs = M.TimeMs;
			P.Seq = M.Id.Seq;
			P.Tool = Tool;
			P.WidthMm = M.WidthMm;
		}

		bool DecodeBody(ByteReader& R, uint8_t Flags, CleanStroke& M, StrokeCodec::Prev& P)
		{
			M.Id.Seq = (Flags & Compact_NextSeq) ? P.Seq + 1 : static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			uint16_t Tool = P.Tool;
			LengthMm Width = P.WidthMm;
			if (!(Flags & Compact_SameToolWidth))
			{
				Tool = static_cast<uint16_t>(R.VarUMax(UINT16_MAX));
				const int64_t Wd = R.VarI();
				if (Wd < INT32_MIN || Wd > INT32_MAX) R.Fail();
				Width = static_cast<LengthMm>(Wd);
			}
			// Écarts bornés : jamais de débordement, même sur un paquet malveillant.
			constexpr int64_t kPosLimit = int64_t(1) << 40;
			constexpr int64_t kUpLimit = int64_t(1) << 21;
			auto Delta = [&R](int64_t Limit) {
				const int64_t D = R.VarI();
				if (D <= -2 * Limit || D >= 2 * Limit) R.Fail();
				return R.Ok() ? D : int64_t(0);
			};
			auto Bounded = [&R](int64_t V, int64_t Limit) {
				if (V <= -Limit || V >= Limit) R.Fail();
				return V;
			};
			int64_t From[3], To[3], Up[3];
			for (int I = 0; I < 3; ++I) From[I] = Bounded((Flags & Compact_FromIsPrevTo) ? P.To[I] : P.To[I] + Delta(kPosLimit), kPosLimit);
			for (int I = 0; I < 3; ++I) To[I] = Bounded(From[I] + Delta(kPosLimit), kPosLimit);
			for (int I = 0; I < 3; ++I) Up[I] = Bounded((Flags & Compact_SameUp) ? P.Up[I] : P.Up[I] + Delta(kUpLimit), kUpLimit);
			M.TimeMs = P.TimeMs + R.VarI();
			M.DurationMs = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			if (!R.Ok()) return false;
			M.Tool = static_cast<ToolId>(Tool);
			M.WidthMm = Width;
			M.From = Vec3d{ DPos(From[0]), DPos(From[1]), DPos(From[2]) };
			M.To = Vec3d{ DPos(To[0]), DPos(To[1]), DPos(To[2]) };
			M.Up = Vec3d{ DUp(Up[0]), DUp(Up[1]), DUp(Up[2]) };
			for (int I = 0; I < 3; ++I)
			{
				P.To[I] = To[I];
				P.Up[I] = Up[I];
			}
			P.TimeMs = M.TimeMs;
			P.Seq = M.Id.Seq;
			P.Tool = Tool;
			P.WidthMm = Width;
			return true;
		}
	}

	CleanStroke QuantizeStroke(const CleanStroke& Stroke)
	{
		CleanStroke S = Stroke;
		if (!PosInRange(S.From) || !PosInRange(S.To) || !UpInRange(S.Up)) return S;  // mal formé : l'hôte le refusera
		int64_t Q[3];
		QVec(S.From, Q, QPos);
		S.From = Vec3d{ DPos(Q[0]), DPos(Q[1]), DPos(Q[2]) };
		QVec(S.To, Q, QPos);
		S.To = Vec3d{ DPos(Q[0]), DPos(Q[1]), DPos(Q[2]) };
		QVec(S.Up, Q, QUp);
		S.Up = Vec3d{ DUp(Q[0]), DUp(Q[1]), DUp(Q[2]) };
		return S;
	}

	void EncodeCompact(ByteWriter& W, const CleanStroke& M, StrokeCodec& Codec)
	{
		const bool bHas = Codec.ByPlayer.count(M.Id.Player) != 0;
		StrokeCodec::Prev& P = Codec.ByPlayer[M.Id.Player];
		EncodeBody(W, M, P, bHas, 0);
	}

	bool DecodeCompact(ByteReader& R, PlayerId Player, CleanStroke& M, StrokeCodec& Codec)
	{
		StrokeCodec::Prev& P = Codec.ByPlayer[Player];
		const uint8_t Flags = R.U8();
		M = CleanStroke{};
		M.Id.Player = Player;
		return DecodeBody(R, Flags, M, P) && R.Ok();
	}

	void EncodeCompact(ByteWriter& W, const ReplicatedStroke& M, StrokeCodec& Codec)
	{
		const PlayerId Player = M.Stroke.Id.Player;
		W.VarU(Player);
		const bool bHas = Codec.ByPlayer.count(Player) != 0;
		StrokeCodec::Prev& P = Codec.ByPlayer[Player];
		const bool bSameLimits = bHas && SameLimits(P.Limits, M.Limits);
		EncodeBody(W, M.Stroke, P, bHas, bSameLimits ? uint8_t(Compact_SameLimits) : uint8_t(0));
		if (!bSameLimits) PutLimits(W, M.Limits);
		P.Limits = M.Limits;
	}

	bool DecodeCompact(ByteReader& R, ReplicatedStroke& M, StrokeCodec& Codec)
	{
		M = ReplicatedStroke{};
		const PlayerId Player = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
		const uint8_t Flags = R.U8();
		if (!R.Ok()) return false;
		StrokeCodec::Prev& P = Codec.ByPlayer[Player];
		M.Stroke.Id.Player = Player;
		if (!DecodeBody(R, Flags, M.Stroke, P)) return false;
		M.Limits = (Flags & Compact_SameLimits) ? P.Limits : GetLimits(R);
		P.Limits = M.Limits;
		return R.Ok();
	}
}
