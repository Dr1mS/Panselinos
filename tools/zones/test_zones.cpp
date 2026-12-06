// Pansélinos - coop à 8 joueurs sur 2 hôtes : tests unitaires (carte des
// zones, messages, format compact, copie redessinée).
#include "Zones/PanTruth.h"
#include "Zones/PanZoneClient.h"
#include "Zones/PanZoneHost.h"

#include "Cleanliness/PanCleanliness.h"
#include "GroundPatch/PanCubeSphere.h"

#include "zones_scenario.h"

#include <cstdio>

using namespace Pan::Contracts;
using namespace Pan::Coop;
using namespace Pan::Zones;

namespace
{
	int GFailures = 0;

	void Check(bool bOk, const char* What)
	{
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC : %s\n", What);
		}
	}

	template <class T>
	bool RoundTrip(const T& In, T& Out)
	{
		const std::vector<uint8_t> Bytes = EncodeZone(In);
		return DecodeZone(Bytes, Out);
	}

	void TestZoneMap()
	{
		const Vec3d Site = ZoneScenario::GroundMm(0, 0);
		ZoneMap M;
		M.SetDefaultHost(1);
		M.SetSplit(ZoneMap::SplitThrough(ZoneScenario::GroundMm(700000, 0), true, 1, 2));
		const CellId Cell = CellIdAt(ZoneScenario::GroundMm(700000, 0), kCleanlinessCellLevel);
		Check(M.OwnerOfCell(Cell) == 2, "carte : la cellule de la coupe va au côté haut");
		const MaskTileId Tile = Pan::Cleanliness::CleanlinessAuthority::TileIdAt(Site);
		Check(M.OwnerOfTile(Tile) == M.OwnerAt(Site), "carte : tuile et point d'accord");
		const CellId Other = CellIdAt(ZoneScenario::GroundMm(0, 0), kCleanlinessCellLevel);
		const HostId Before = M.OwnerOfCell(Other);
		M.Assign(Other, 7);
		Check(M.OwnerOfCell(Other) == 7 && M.LeaseOf(Other) == 1, "carte : réattribution, bail 1");
		M.Assign(Other, Before);
		Check(M.LeaseOf(Other) == 2, "carte : bail suivant");
		std::vector<uint8_t> Bytes;
		M.Save(Bytes);
		ZoneMap N;
		Check(N.Load(Bytes) && N.Hash() == M.Hash(), "carte : sauvegarde relue à l'identique");
		Bytes.back() ^= 1;
		Bytes.push_back(0);
		ZoneMap Bad;
		Check(!Bad.Load(Bytes), "carte : octets en trop refusés");
	}

	void TestMessages()
	{
		DepartureMsg D;
		D.PlayerKey = 77;
		D.Player = 5;
		D.MaxStrokeSeq = 1234;
		D.MaxTxSeq = 9;
		D.ReserveG = 31;
		D.ReserveCapacityG = 40;
		D.bRedirected = true;
		D.PeerMarks = { { 2, 999 } };
		DepartureMsg D2;
		Check(RoundTrip(D, D2) && D2.PlayerKey == 77 && D2.MaxStrokeSeq == 1234 && D2.ReserveG == 31 && D2.bRedirected && D2.PeerMarks.size() == 1 && D2.PeerMarks[0].second == 999, "message : départ");

		ArrivalGrantMsg G;
		G.PlayerKey = 77;
		G.Player = 5;
		G.FromHost = 1;
		G.PeerMark = 999;
		ArrivalGrantMsg G2;
		Check(RoundTrip(G, G2) && G2.FromHost == 1 && G2.PeerMark == 999, "message : accueil");
		G.Player = kNoPlayer;
		Check(!RoundTrip(G, G2), "message : accueil sans joueur refusé");

		SubscribeMsg S;
		S.Op = SubscribeOp::Remove;
		S.Tiles = { { 11, 1 }, { 12, 2 } };
		SubscribeMsg S2;
		Check(RoundTrip(S, S2) && S2.Op == SubscribeOp::Remove && S2.Tiles.size() == 2 && S2.Tiles[1].second == 2, "message : abonnement");

		PeerTileCheckMsg C;
		C.Tile = 42;
		C.Hash = 0x1234;
		C.StrokesIn = 17;
		PeerTileCheckMsg C2;
		Check(RoundTrip(C, C2) && C2.StrokesIn == 17, "message : contrôle de copie");

		PeerPoseMsg P;
		P.Players = { { 3, ZoneScenario::GroundMm(1000, 2000) } };
		PeerPoseMsg P2;
		Check(RoundTrip(P, P2) && P2.Players.size() == 1 && P2.Players[0].second.X == P.Players[0].second.X, "message : positions");

		std::vector<uint8_t> Truncated = EncodeZone(D);
		Truncated.pop_back();
		Check(!DecodeZone(Truncated, D2), "message tronqué refusé");
		Check(std::string(ZoneMsgName(ZoneMsg::PeerStrokeQ)) == "PeerStrokeQ", "nom stable d'un type");
	}

	CleanStroke Brush(int64_t E0, int64_t N0, int64_t E1, int64_t N1, uint32_t Seq)
	{
		CleanStroke S;
		S.Id = CommandId{ 3, Seq };
		S.Tool = ToolId::Toothbrush;
		S.WidthMm = 20;
		S.DurationMs = 24;
		S.TimeMs = GameTimeMs(Seq) * 24;
		ZoneScenario::StrokeGeometry(E0, N0, E1, N1, S);
		return QuantizeStroke(S);
	}

	void TestCompactCodec()
	{
		StrokeCodec Enc, Dec;
		std::vector<uint8_t> Bytes;
		size_t Total = 0;
		bool bSame = true;
		for (uint32_t I = 1; I <= 100; ++I)
		{
			ReplicatedStroke R;
			R.Stroke = Brush(int64_t(I) * 2, 0, int64_t(I) * 2 + 2, 0, I);
			R.Limits.MaxDustG = 40;
			R.Limits.MaxWidthMm = 20;
			R.Limits.MaxHeadSpeedMmPerS = 100;
			Bytes.clear();
			ByteWriter W(Bytes);
			EncodeCompact(W, R, Enc);
			Total += Bytes.size();
			ByteReader Rd(Bytes.data(), Bytes.size());
			ReplicatedStroke Out;
			bSame = bSame && DecodeCompact(Rd, Out, Dec) && Rd.AtEnd()
				&& Out.Stroke.From.X == R.Stroke.From.X && Out.Stroke.To.Z == R.Stroke.To.Z && Out.Stroke.Up.Y == R.Stroke.Up.Y
				&& Out.Stroke.Id.Seq == I && Out.Limits.MaxDustG == 40;
		}
		Check(bSame, "format compact : 100 passages relus à l'identique");
		std::printf("format compact : %.1f octets par passage de brosse (format de base : 95)\n", double(Total) / 100.0);
		Check(Total < 100 * 30, "format compact : moins de 30 octets par passage enchaîné");
		const CleanStroke Q = Brush(0, 0, 2, 0, 1);
		const CleanStroke Q2 = QuantizeStroke(Q);
		Check(Q.From.X == Q2.From.X && Q.To.Y == Q2.To.Y && Q.Up.Z == Q2.Up.Z, "format compact : l'arrondi est idempotent");
	}

	struct OwnAll : Pan::Cleanliness::ITileOwnership
	{
		MaskTileId NotMine = 0;
		bool OwnsTile(MaskTileId Tile) const override { return Tile != NotMine; }
	};

	void TestRedrawOnCopy()
	{
		// Propriétaire et copie : un passage appliqué au propriétaire puis redessiné sur la copie
		// donne la même tuile ; la copie ne compte rien.
		Pan::Cleanliness::CleanlinessAuthority Owner;
		OwnAll Rule;
		const Vec3d Site = ZoneScenario::GroundMm(0, 0);
		Rule.NotMine = Pan::Cleanliness::CleanlinessAuthority::TileIdAt(Site);
		Pan::Cleanliness::CleanlinessConfig CC;
		CC.Ownership = &Rule;
		Pan::Cleanliness::CleanlinessAuthority Copy(CC);
		StrokeLimits L;
		L.MaxDustG = 1000;
		L.MaxWidthMm = 20;
		L.MaxHeadSpeedMmPerS = 100;
		const CleanStroke A = Brush(0, 0, 2, 0, 1);
		Check(Owner.ApplyStroke(A, L).IsAccepted(), "propriétaire : passage accepté");
		std::vector<uint8_t> Blank;
		Check(Owner.ExportTile(Rule.NotMine, Blank), "propriétaire : export");
		const CleanStroke B2 = Brush(2, 0, 4, 0, 2);
		Check(Owner.ApplyStroke(B2, L).IsAccepted(), "propriétaire : second passage");
		Check(!Copy.IsTileLoaded(Rule.NotMine), "copie : jamais créée vierge");
		const CleanResult NotLoaded = Copy.ApplyStroke(A, L);
		Check(NotLoaded.Refusal == CleanRefusal::NotLoaded, "copie : rien sous le passage sans la tuile");
		Check(Copy.ImportTile(Blank), "copie : import");
		Check(Copy.RedrawOnCopy(Rule.NotMine, B2), "copie : passage redessiné");
		Check(Copy.TileHash(Rule.NotMine) == Owner.TileHash(Rule.NotMine), "copie : identique au propriétaire");
		Check(Copy.TeamCleanedCm2() == 0, "copie : aucune aire comptée");
		Check(!Owner.RedrawOnCopy(Rule.NotMine, B2), "redessin refusé sur une tuile possédée (pas de propriété)");
		const CleanResult Again = Copy.ApplyStroke(Brush(4, 0, 6, 0, 3), L);
		Check(Again.IsAccepted() && Again.CleanedCm2 == 0, "copie : passage dessiné, aire non comptée");
	}
}

int main()
{
	TestZoneMap();
	TestMessages();
	TestCompactCodec();
	TestRedrawOnCopy();
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
