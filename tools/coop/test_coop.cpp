// Pansélinos - tests du lot E0-10 : format des messages, canal, et règles de
// l'hôte (arrivée, refus, portée, retour d'un joueur, sauvegarde).
#include "coop_world.h"

#include <cmath>
#include <cstring>
#include <limits>

using namespace CoopWorld;

namespace
{
	template <class T>
	T RoundTrip(const T& In, bool& bOk)
	{
		std::vector<uint8_t> Bytes;
		ByteWriter W(Bytes);
		Encode(W, In);
		T Out{};
		bOk = DecodePayload(Bytes, Out);
		// Tronquer d'un octet doit toujours échouer (sauf contenu vide).
		if (!Bytes.empty())
		{
			std::vector<uint8_t> Cut(Bytes.begin(), Bytes.end() - 1);
			T Bad{};
			if (DecodePayload(Cut, Bad)) bOk = false;
		}
		return Out;
	}

	bool SameVec(const Vec3d& A, const Vec3d& B)
	{
		return std::memcmp(&A.X, &B.X, sizeof(double)) == 0 && std::memcmp(&A.Y, &B.Y, sizeof(double)) == 0
			&& std::memcmp(&A.Z, &B.Z, sizeof(double)) == 0;
	}

	void TestBytes()
	{
		std::vector<uint8_t> Buf;
		ByteWriter W(Buf);
		const int64_t Signed[] = { 0, 1, -1, 63, -64, 64, -65, INT32_MAX, INT32_MIN, INT64_MAX, INT64_MIN };
		const uint64_t Unsigned[] = { 0, 1, 127, 128, 16383, 16384, UINT32_MAX, UINT64_MAX };
		for (const int64_t V : Signed) W.VarI(V);
		for (const uint64_t V : Unsigned) W.VarU(V);
		W.F64(-0.0);
		W.F64(std::numeric_limits<double>::denorm_min());
		W.F64(1737400.123456789);
		ByteReader R(Buf.data(), Buf.size());
		bool bOk = true;
		for (const int64_t V : Signed) bOk = bOk && R.VarI() == V;
		for (const uint64_t V : Unsigned) bOk = bOk && R.VarU() == V;
		const double Z = R.F64();
		bOk = bOk && Z == 0.0 && std::signbit(Z);
		bOk = bOk && R.F64() == std::numeric_limits<double>::denorm_min();
		bOk = bOk && R.F64() == 1737400.123456789;
		Check(bOk && R.Ok() && R.AtEnd(), "entiers variables et doubles exacts");

		// Entier variable trop long : échec, pas de boucle infinie.
		std::vector<uint8_t> Long(12, 0xFF);
		ByteReader L(Long.data(), Long.size());
		L.VarU();
		Check(!L.Ok(), "entier variable trop long refusé");
	}

	void TestMessages()
	{
		bool bOk = false;
		CleanStroke S;
		S.Id = CommandId{ 7, 123456 };
		S.Tool = ToolId::PushBroom;
		S.From = CoopScenario::Ground(1.25, -3.5);
		S.To = CoopScenario::Ground(1.75, -3.25);
		S.Up = Vec3d{ 0.1, 0.2, 0.97 };
		S.WidthMm = 600;
		S.TimeMs = 9876543210;
		S.DurationMs = 100;
		const CleanStroke S2 = RoundTrip(S, bOk);
		Check(bOk && S2.Id == S.Id && S2.Tool == S.Tool && SameVec(S2.From, S.From) && SameVec(S2.To, S.To) && SameVec(S2.Up, S.Up)
			&& S2.WidthMm == S.WidthMm && S2.TimeMs == S.TimeMs && S2.DurationMs == S.DurationMs, "CleanStroke à l'identique");

		ReplicatedStroke RS;
		RS.HostOrder = 42;
		RS.Stroke = S;
		RS.Limits = StrokeLimits{ 1234, 600, 500 };
		const ReplicatedStroke RS2 = RoundTrip(RS, bOk);
		Check(bOk && RS2.HostOrder == 42 && RS2.Limits.MaxDustG == 1234 && RS2.Limits.MaxWidthMm == 600
			&& RS2.Limits.MaxHeadSpeedMmPerS == 500 && SameVec(RS2.Stroke.To, S.To), "ReplicatedStroke à l'identique");

		StrokeResultMsg SR;
		SR.Result.Stroke = S.Id;
		SR.Result.Refusal = CleanRefusal::None;
		SR.Result.Flags = CleanFlag_ClippedByReserve;
		SR.Result.CleanedCm2 = 600;
		SR.Result.DustG = 6;
		SR.Result.NumTouchedCells = 2;
		SR.Result.TouchedCells[0] = 0x1234567890ull;
		SR.Result.TouchedCells[1] = 0xFEDCBA987654ull;
		SR.ReserveG = 7999;
		const StrokeResultMsg SR2 = RoundTrip(SR, bOk);
		Check(bOk && SR2.Result.Stroke == S.Id && SR2.Result.Flags == SR.Result.Flags && SR2.Result.CleanedCm2 == 600
			&& SR2.Result.NumTouchedCells == 2 && SR2.Result.TouchedCells[1] == SR.Result.TouchedCells[1] && SR2.ReserveG == 7999,
			"StrokeResult à l'identique");

		TxRecord TR;
		TR.Request.Id = CommandId{ 3, 17 };
		TR.Request.Kind = TxKind::Purchase;
		TR.Request.Target = KeyToId("balayette");
		TR.Request.Quantity = 1;
		TR.Request.TimeMs = 5000;
		TR.Status = TxStatus::Accepted;
		TR.LedgerIndex = 9;
		TR.Delta[Currency::Credits] = -15;
		TR.Delta[Currency::Heritage] = 2;
		const TxRecord TR2 = RoundTrip(TR, bOk);
		Check(bOk && TR2.Request.Id == TR.Request.Id && TR2.Request.Kind == TxKind::Purchase && TR2.Request.Target == TR.Request.Target
			&& TR2.LedgerIndex == 9 && TR2.Delta[Currency::Credits] == -15 && TR2.Delta[Currency::Heritage] == 2, "TxRecord à l'identique");

		GameEvent E;
		E.Type = GameEventType::CleanedAreaMilestone;
		E.Player = 0;
		E.TimeMs = 3600000;
		E.Value = 10000000;
		E.Ref = 1000;
		E.bHasWhere = true;
		E.Where = S.To;
		const GameEvent E2 = RoundTrip(E, bOk);
		Check(bOk && E2.Type == E.Type && E2.Value == E.Value && E2.Ref == E.Ref && E2.bHasWhere && SameVec(E2.Where, E.Where), "GameEvent à l'identique");

		TileDataMsg TD;
		TD.Tile = 0xABCDEF0123ull;
		TD.HostOrder = 77;
		TD.Cell = 0x55ull;
		TD.CellCleanedCm2 = 123456789;
		TD.Blob.assign(5000, 0x5A);
		const TileDataMsg TD2 = RoundTrip(TD, bOk);
		Check(bOk && TD2.Tile == TD.Tile && TD2.HostOrder == 77 && TD2.Cell == TD.Cell && TD2.CellCleanedCm2 == TD.CellCleanedCm2
			&& TD2.Blob == TD.Blob, "TileData à l'identique");

		CellTableMsg CT;
		CT.bFull = true;
		CT.TeamCleanedCm2 = 98765;
		CT.Cells = { CellValue{ 1, 2 }, CellValue{ 3, 4 } };
		const CellTableMsg CT2 = RoundTrip(CT, bOk);
		Check(bOk && CT2.bFull && CT2.TeamCleanedCm2 == 98765 && CT2.Cells.size() == 2 && CT2.Cells[1].CleanedCm2 == 4, "CellTable à l'identique");

		UnloadResultMsg UR;
		UR.Id = CommandId{ 2, 5 };
		UR.Depot = 99;
		UR.Status = UnloadStatusWire::TooFar;
		UR.bReplayed = true;
		UR.DepositedG = 10;
		UR.ReserveG = 20;
		const UnloadResultMsg UR2 = RoundTrip(UR, bOk);
		Check(bOk && UR2.Id == UR.Id && UR2.Status == UnloadStatusWire::TooFar && UR2.bReplayed && UR2.ReserveG == 20, "UnloadResult à l'identique");

		// Liste annoncée plus longue que le contenu : refus sans allocation géante.
		std::vector<uint8_t> Lie;
		ByteWriter LW(Lie);
		LW.VarU(1000000);
		TileListMsg TL;
		Check(!DecodePayload(Lie, TL), "liste mensongère refusée");
	}

	void TestChannel()
	{
		Channel A(1024), B(1024);
		Rng R(7);
		std::vector<std::vector<uint8_t>> Sent;
		for (int I = 0; I < 200; ++I)
		{
			// Mélange de petits messages et de gros (fragmentés), dont un de 300 Kio.
			const size_t Size = I == 50 ? 300000 : (I % 17 == 0 ? 5000 + R.Below(3000) : R.Below(200));
			std::vector<uint8_t> M(Size);
			for (uint8_t& Byte : M) Byte = static_cast<uint8_t>(R.Next());
			A.Push(MsgType::TileData, M);
			Sent.push_back(std::move(M));
		}
		std::vector<uint8_t> Packet;
		size_t MaxSeen = 0, Packets = 0;
		while (A.TakePacket(Packet))
		{
			MaxSeen = std::max(MaxSeen, Packet.size());
			++Packets;
			Check(B.Feed(Packet.data(), Packet.size()), "paquet accepté");
		}
		Check(MaxSeen <= 1024, "aucun paquet ne dépasse la taille fixée");
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		size_t Got = 0;
		bool bSame = true;
		while (B.Pop(Type, Payload))
		{
			bSame = bSame && Got < Sent.size() && Type == MsgType::TileData && Payload == Sent[Got];
			++Got;
		}
		Check(bSame && Got == Sent.size(), "messages reçus dans l'ordre, à l'identique (fragments recollés)");
		std::printf("canal : %zu messages en %zu paquets de 1 Kio au plus\n", Got, Packets);

		// Paquets abîmés : refusés, jamais de plantage.
		Channel C(4096);
		size_t Refused = 0;
		for (int I = 0; I < 20000; ++I)
		{
			std::vector<uint8_t> Junk(1 + R.Below(64));
			for (uint8_t& Byte : Junk) Byte = static_cast<uint8_t>(R.Next());
			if (I % 2 == 0 && Junk.size() >= 3)
			{
				Junk[0] = kPacketMagic0;
				Junk[1] = kPacketMagic1;
				Junk[2] = static_cast<uint8_t>(kProtocolVersion);
			}
			if (!C.Feed(Junk.data(), Junk.size())) ++Refused;
			while (C.Pop(Type, Payload))
			{
			}
		}
		Check(Refused > 10000, "paquets au hasard refusés");
	}

	/** Pousse les paquets dans les deux sens sans latence. */
	void Pump(World& W, int Steps = 20)
	{
		for (int I = 0; I < Steps; ++I) W.Step();
	}

	void TestHello(const Balance& B)
	{
		NetParams Net;
		Net.OneWayMs = 0;
		Net.JitterMs = 0;
		World W(B, Net, 1);
		W.AddLocalPlayer(1000, CoopScenario::Ground(0.0, 0.0));
		Client& A = W.AddClient(2000, CoopScenario::Ground(5.0, 0.0));
		Pump(W);
		Check(A.Session->IsReady(), "le joueur est prêt après l'instantané");
		Check(A.Session->Player() != kNoPlayer && A.Session->Player() != W.LocalId, "identifiant distinct de celui de l'hôte");
		Check(A.Session->TilesHeld() > 50 && A.Session->TilesAwaited() == 0, "tuiles autour du joueur reçues");
		bool bJoined = false;
		for (const GameEvent& E : A.Events) bJoined = bJoined || (E.Type == GameEventType::PlayerJoined && E.Value == 2);
		Check(bJoined, "joueur_arrive relayé (2 joueurs)");

		// Même clé une deuxième fois : refus.
		Client& Dup = W.AddClient(2000, CoopScenario::Ground(5.0, 0.0));
		Pump(W);
		Check(Dup.Refusal == RefuseReason::AlreadyConnected && !Dup.Session->IsReady(), "clé déjà connectée refusée");

		// Mauvaise version : refus. On forge le Hello à la main.
		const ConnectionId Bad = W.Host->OpenConnection();
		Channel Forge;
		HelloMsg H;
		H.Protocol = kProtocolVersion + 1;
		H.PlayerKey = 3000;
		Forge.Send(MsgType::Hello, H);
		std::vector<uint8_t> Packet;
		while (Forge.TakePacket(Packet)) W.Host->Receive(Bad, Packet.data(), Packet.size(), W.Now);
		Check(W.Host->ShouldClose(Bad) && W.Host->PlayerOf(Bad) == kNoPlayer, "version différente refusée");
		Channel Back;
		while (W.Host->TakePacket(Bad, Packet)) Back.Feed(Packet.data(), Packet.size());
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		RefusedMsg Refused;
		Check(Back.Pop(Type, Payload) && Type == MsgType::Refused && DecodePayload(Payload, Refused)
			&& Refused.Reason == RefuseReason::ProtocolMismatch, "refus motivé");
		W.Host->CloseConnection(Bad, W.Now);
	}

	void TestReachAndRejoin(const Balance& B)
	{
		NetParams Net;
		Net.OneWayMs = 0;
		Net.JitterMs = 0;
		World W(B, Net, 2);
		W.AddLocalPlayer(1000, CoopScenario::Ground(0.0, 0.0));
		Client& A = W.AddClient(2000, CoopScenario::Ground(5.0, 0.0));
		Pump(W);

		// Passage forgé à 30 m des pieds : OutOfReach, passage_refuse au seul joueur concerné.
		Client& Other = W.AddClient(2001, CoopScenario::Ground(-5.0, 0.0));
		Pump(W);
		CleanStroke S;
		S.Id = CommandId{ 0, 1 };
		S.Tool = ToolId::Toothbrush;
		S.From = CoopScenario::Ground(35.0, 0.0);
		S.To = CoopScenario::Ground(35.05, 0.0);
		S.Up = CoopScenario::Heading(S.From, 0.0, 1.0);  // remplacé ci-dessous
		{
			// Verticale locale du point.
			const double L = std::sqrt(S.From.X * S.From.X + S.From.Y * S.From.Y + S.From.Z * S.From.Z);
			S.Up = Vec3d{ S.From.X / L, S.From.Y / L, S.From.Z / L };
		}
		S.WidthMm = 20;
		S.TimeMs = W.Now;
		S.DurationMs = 100;
		A.Session->SendStroke(S);
		const size_t OtherEvents = Other.Events.size();
		Pump(W);
		Check(A.OutOfReach == 1, "passage hors de portée refusé (OutOfReach)");
		bool bEvent = false;
		for (const GameEvent& E : A.Events)
		{
			bEvent = bEvent || (E.Type == GameEventType::StrokeRefused && E.Value == int64_t(CleanRefusal::OutOfReach));
		}
		bool bLeak = false;
		for (size_t I = OtherEvents; I < Other.Events.size(); ++I) bLeak = bLeak || Other.Events[I].Type == GameEventType::StrokeRefused;
		Check(bEvent && !bLeak, "passage_refuse envoyé au seul joueur concerné");

		// Le joueur nettoie un peu, part, revient : il reprend après ses séquences.
		A.Do.bClean = true;
		W.RunUntil(W.Now + 3000);
		A.Do.bClean = false;
		Pump(W);
		const PlayerId Id = A.Session->Player();
		const uint32_t SeqBefore = W.Host->NextStrokeSeq(Id);
		Check(SeqBefore > 20, "le joueur a envoyé des passages");
		W.Disconnect(A);
		bool bLeft = false;
		for (const GameEvent& E : W.HostEvents) bLeft = bLeft || (E.Type == GameEventType::PlayerLeft && E.Player == Id);
		Check(bLeft, "joueur_part émis");

		// Sauvegarde et reprise de la session de l'hôte (identifiants et séquences).
		std::vector<uint8_t> Save;
		W.Host->SaveState(Save);
		const uint64_t HashBefore = W.Host->StateHash();
		HostCores Cores;
		Cores.Mask = &W.HostMask;
		Cores.Tools = &W.HostTools;
		Cores.Economy = &W.Economy;
		HostSession Reloaded(Cores);
		Check(Reloaded.LoadState(Save), "sauvegarde de la session relue");
		Check(Reloaded.NextStrokeSeq(Id) == SeqBefore, "séquence retrouvée après reprise");
		std::vector<uint8_t> Corrupt = Save;
		Corrupt[Corrupt.size() / 2] ^= 0x40;
		Check(!Reloaded.LoadState(Corrupt), "sauvegarde abîmée refusée");
		Check(W.Host->StateHash() == HashBefore, "empreinte inchangée par la sauvegarde");

		Client& Back = W.AddClient(2000, CoopScenario::Ground(5.0, 6.0));  // sol encore sale
		Pump(W);
		Check(Back.Session->Player() == Id, "même identifiant au retour");
		Check(Back.Session->StrokeSeqOffset() + 1 == SeqBefore, "séquences reprises après les anciennes");
		Back.Do.bClean = true;
		// 4 s : la brosse finit un rang en 4 passages (3 s) avant que les m² comptent (PR #15).
		W.RunUntil(W.Now + 4000);
		Back.Do.bClean = false;
		Pump(W);
		std::printf("retour d'un joueur : %llu refus, %llu envoyés, %lld cm2, prêt %d, outil %d\n", static_cast<unsigned long long>(Back.StrokeRefusals),
			static_cast<unsigned long long>(Back.Session->Stats().StrokesSent), static_cast<long long>(Back.Tools ? Back.Tools->View().PlayerCleanedCm2 : -1),
			int(Back.Session->IsReady()), Back.Tools ? int(Back.Tools->Equipped()) : -1);
		Check(Back.StrokeRefusals == 0 && Back.StrokesAccepted > 10 && Back.Tools && Back.Tools->View().PlayerCleanedCm2 > 0, "passages acceptés au retour (aucun doublon)");
	}

	/** Une copie locale qui décroche (ici abîmée exprès) est réparée par le contrôle d'empreinte. */
	void TestTileRepair(const Balance& B)
	{
		NetParams Net;
		Net.OneWayMs = 20;
		Net.JitterMs = 0;
		World W(B, Net, 3);
		W.AddLocalPlayer(1000, CoopScenario::Ground(0.0, 0.0));
		Client& A = W.AddClient(2000, CoopScenario::Ground(3.0, 0.0));
		W.RunUntil(2000);
		// Un passage que l'hôte n'a jamais vu, appliqué au seul masque du joueur.
		CleanStroke S;
		S.Id = CommandId{ 999, 1 };
		S.Tool = ToolId::HandBroom;
		S.From = CoopScenario::Ground(0.5, 1.0);
		S.To = CoopScenario::Ground(0.5, 1.2);
		const double L = std::sqrt(S.From.X * S.From.X + S.From.Y * S.From.Y + S.From.Z * S.From.Z);
		S.Up = Vec3d{ S.From.X / L, S.From.Y / L, S.From.Z / L };
		S.WidthMm = 250;
		S.TimeMs = W.Now;
		S.DurationMs = 100;
		const CleanResult Fake = A.Mask.ApplyStroke(S, StrokeLimits{ 1000, 250, 2000 });
		Check(Fake.IsAccepted() && Fake.CleanedCm2 > 0, "masque du joueur abîmé exprès");
		Check(W.TileMismatches(A) > 0, "copie différente de l'hôte");
		// L'hôte nettoie à côté : la tuile est touchée, son empreinte part au joueur.
		W.LocalDo.bClean = true;
		W.RunUntil(5000);
		W.LocalDo.bClean = false;
		W.RunUntil(8000);
		Check(A.Session->Stats().TileResyncs > 0, "contrôle d'empreinte raté : tuile redemandée");
		Check(W.TileMismatches(A) == 0, "tuile réparée : copie identique à l'hôte");
	}
}

int main()
{
	TestBytes();
	TestMessages();
	TestChannel();
	const Balance B(PAN_BALANCE_DATA);
	Check(B.bOk, "Data/Balance/ere0.json lu");
	if (B.bOk)
	{
		TestHello(B);
		TestReachAndRejoin(B);
		TestTileRepair(B);
	}
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
