// Pansélinos - Coop à 8 joueurs sur 2 hôtes : messages entre hôtes. Voir Public/Zones/PanZoneProtocol.h.
#include "Zones/PanZoneProtocol.h"

#include <climits>

namespace Pan::Zones
{
	using Pan::Coop::kMaxListEntries;
	using Pan::Coop::kMaxMessageBytes;

	const char* ZoneMsgName(MsgType Type)
	{
		switch (uint8_t(Type))
		{
		case 128: return "HostHello";
		case 129: return "ArrivalRequest";
		case 130: return "Departure";
		case 131: return "ForwardTx";
		case 132: return "CellDeltas";
		case 133: return "LateDust";
		case 134: return "EconomyResync";
		case 140: return "PeerHello";
		case 141: return "Subscribe";
		case 142: return "PeerTile";
		case 143: return "PeerStroke";
		case 144: return "PeerStrokeResult";
		case 145: return "PeerTileCheck";
		case 146: return "PeerPose";
		case 147: return "PeerStrokeQ";
		case 160: return "TruthWelcome";
		case 161: return "ArrivalGrant";
		case 162: return "TxOutcome";
		case 163: return "Ledger";
		case 164: return "GlobalCells";
		case 165: return "TruthEvent";
		case 166: return "PlayerDust";
		case 167: return "EconomySnapshot";
		default: return Pan::Coop::MsgTypeName(Type);
		}
	}

	namespace
	{
		uint32_t U32Max(ByteReader& R) { return static_cast<uint32_t>(R.VarUMax(UINT32_MAX)); }
	}

	void Encode(ByteWriter& W, const HostHelloMsg& M)
	{
		W.VarU(M.Protocol);
		W.VarU(M.Host);
	}

	bool Decode(ByteReader& R, HostHelloMsg& M)
	{
		M.Protocol = U32Max(R);
		M.Host = U32Max(R);
		return R.Ok();
	}

	void Encode(ByteWriter& W, const PeerHelloMsg& M)
	{
		W.VarU(M.Protocol);
		W.VarU(M.Host);
	}

	bool Decode(ByteReader& R, PeerHelloMsg& M)
	{
		M.Protocol = U32Max(R);
		M.Host = U32Max(R);
		return R.Ok();
	}

	void Encode(ByteWriter& W, const ArrivalRequestMsg& M)
	{
		W.U64(M.PlayerKey);
	}

	bool Decode(ByteReader& R, ArrivalRequestMsg& M)
	{
		M.PlayerKey = R.U64();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const DepartureMsg& M)
	{
		W.U64(M.PlayerKey);
		W.VarU(M.Player);
		W.VarU(M.MaxStrokeSeq);
		W.VarU(M.MaxTxSeq);
		W.VarI(M.ReserveG);
		W.VarI(M.ReserveCapacityG);
		W.U8(M.bRedirected ? 1 : 0);
		W.VarU(M.PeerMarks.size());
		for (const auto& Mark : M.PeerMarks)
		{
			W.VarU(Mark.first);
			W.VarU(Mark.second);
		}
	}

	bool Decode(ByteReader& R, DepartureMsg& M)
	{
		M = DepartureMsg();
		M.PlayerKey = R.U64();
		M.Player = U32Max(R);
		M.MaxStrokeSeq = U32Max(R);
		M.MaxTxSeq = U32Max(R);
		M.ReserveG = R.VarI();
		M.ReserveCapacityG = R.VarI();
		M.bRedirected = R.U8() != 0;
		const uint64_t N = R.VarUMax(1024);
		for (uint64_t I = 0; I < N && R.Ok(); ++I)
		{
			const HostId Host = U32Max(R);
			M.PeerMarks.emplace_back(Host, R.VarU());
		}
		return R.Ok() && M.ReserveG >= 0 && M.ReserveCapacityG >= 0;
	}

	void Encode(ByteWriter& W, const ArrivalGrantMsg& M)
	{
		W.U64(M.PlayerKey);
		W.VarU(M.Player);
		W.VarU(M.MaxStrokeSeq);
		W.VarU(M.MaxTxSeq);
		W.VarI(M.ReserveG);
		W.VarI(M.ReserveCapacityG);
		W.VarU(M.FromHost);
		W.VarU(M.PeerMark);
	}

	bool Decode(ByteReader& R, ArrivalGrantMsg& M)
	{
		M.PlayerKey = R.U64();
		M.Player = U32Max(R);
		M.MaxStrokeSeq = U32Max(R);
		M.MaxTxSeq = U32Max(R);
		M.ReserveG = R.VarI();
		M.ReserveCapacityG = R.VarI();
		M.FromHost = U32Max(R);
		M.PeerMark = R.VarU();
		return R.Ok() && M.Player != Pan::Contracts::kNoPlayer && M.ReserveG >= 0 && M.ReserveCapacityG >= 0;
	}

	void Encode(ByteWriter& W, const TxOutcomeMsg& M)
	{
		Pan::Coop::Encode(W, M.Record);
		W.U8(M.bNew ? 1 : 0);
	}

	bool Decode(ByteReader& R, TxOutcomeMsg& M)
	{
		if (!Pan::Coop::Decode(R, M.Record)) return false;
		M.bNew = R.U8() != 0;
		return R.Ok();
	}

	void Encode(ByteWriter& W, const CellListMsg& M)
	{
		W.VarI(M.TeamCleanedCm2);
		W.VarU(M.Cells.size());
		for (const CellValue& V : M.Cells)
		{
			W.U64(V.Cell);
			W.VarI(V.CleanedCm2);
		}
	}

	bool Decode(ByteReader& R, CellListMsg& M)
	{
		M = CellListMsg();
		M.TeamCleanedCm2 = R.VarI();
		const uint64_t N = R.VarUMax(kMaxListEntries);
		M.Cells.reserve(size_t(N));
		for (uint64_t I = 0; I < N && R.Ok(); ++I)
		{
			CellValue V;
			V.Cell = R.U64();
			V.CleanedCm2 = R.VarI();
			M.Cells.push_back(V);
		}
		return R.Ok();
	}

	void Encode(ByteWriter& W, const DustMsg& M)
	{
		W.VarU(M.Player);
		W.VarI(M.DustG);
	}

	bool Decode(ByteReader& R, DustMsg& M)
	{
		M.Player = U32Max(R);
		M.DustG = R.VarI();
		return R.Ok() && M.DustG >= 0;
	}

	void Encode(ByteWriter& W, const TruthWelcomeMsg& M)
	{
		W.Bytes(M.ZoneMapBytes.data(), M.ZoneMapBytes.size());
		W.Bytes(M.EconomyBytes.data(), M.EconomyBytes.size());
		Encode(W, M.Cells);
	}

	bool Decode(ByteReader& R, TruthWelcomeMsg& M)
	{
		return R.Bytes(M.ZoneMapBytes, kMaxMessageBytes) && R.Bytes(M.EconomyBytes, kMaxMessageBytes) && Decode(R, M.Cells);
	}

	void Encode(ByteWriter& W, const SubscribeMsg& M)
	{
		W.U8(static_cast<uint8_t>(M.Op));
		W.VarU(M.Tiles.size());
		for (const auto& T : M.Tiles)
		{
			W.U64(T.first);
			W.VarU(T.second);
		}
	}

	bool Decode(ByteReader& R, SubscribeMsg& M)
	{
		M = SubscribeMsg();
		const uint8_t Op = R.U8();
		if (Op > uint8_t(SubscribeOp::Remove)) return false;
		M.Op = static_cast<SubscribeOp>(Op);
		const uint64_t N = R.VarUMax(kMaxListEntries);
		M.Tiles.reserve(size_t(N));
		for (uint64_t I = 0; I < N && R.Ok(); ++I)
		{
			const MaskTileId Tile = R.U64();
			M.Tiles.emplace_back(Tile, U32Max(R));
		}
		return R.Ok();
	}

	void Encode(ByteWriter& W, const PeerTileMsg& M)
	{
		W.U64(M.Tile);
		W.VarU(M.Request);
		W.U64(M.Cell);
		W.VarI(M.CellCleanedCm2);
		W.Bytes(M.Blob.data(), M.Blob.size());
	}

	bool Decode(ByteReader& R, PeerTileMsg& M)
	{
		M.Tile = R.U64();
		M.Request = U32Max(R);
		M.Cell = R.U64();
		M.CellCleanedCm2 = R.VarI();
		return R.Bytes(M.Blob, kMaxMessageBytes) && R.Ok();
	}

	void Encode(ByteWriter& W, const PeerStrokeResultMsg& M)
	{
		W.VarU(M.Player);
		W.VarU(M.Seq);
		W.VarI(M.CleanedCm2);
		W.VarI(M.DustG);
	}

	bool Decode(ByteReader& R, PeerStrokeResultMsg& M)
	{
		M.Player = U32Max(R);
		M.Seq = U32Max(R);
		M.CleanedCm2 = R.VarI();
		M.DustG = R.VarI();
		return R.Ok() && M.DustG >= 0;
	}

	void Encode(ByteWriter& W, const PeerTileCheckMsg& M)
	{
		W.U64(M.Tile);
		W.U64(M.Hash);
		W.VarU(M.StrokesIn);
	}

	bool Decode(ByteReader& R, PeerTileCheckMsg& M)
	{
		M.Tile = R.U64();
		M.Hash = R.U64();
		M.StrokesIn = R.VarU();
		return R.Ok();
	}

	void Encode(ByteWriter& W, const PeerPoseMsg& M)
	{
		W.VarU(M.Players.size());
		for (const auto& P : M.Players)
		{
			W.VarU(P.first);
			W.Vec(P.second);
		}
	}

	bool Decode(ByteReader& R, PeerPoseMsg& M)
	{
		M = PeerPoseMsg();
		const uint64_t N = R.VarUMax(4096);
		for (uint64_t I = 0; I < N && R.Ok(); ++I)
		{
			const PlayerId Player = U32Max(R);
			M.Players.emplace_back(Player, R.Vec());
		}
		return R.Ok();
	}
}
