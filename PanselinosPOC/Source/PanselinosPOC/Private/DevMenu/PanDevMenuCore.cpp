// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuCore.h.
#include "DevMenu/PanDevMenuCore.h"

#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolCatalog.h"
#include "Cleanliness/PanCleanliness.h"
#include "Economy/PanEconomyAuthority.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Pan::DevMenu
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kDeg = kPi / 180.0;

		// --- Octets : entiers signés en zigzag + LEB128, doubles en petit-boutiste ---

		void PutVar(std::vector<uint8_t>& Out, int64_t V)
		{
			uint64_t U = (static_cast<uint64_t>(V) << 1) ^ static_cast<uint64_t>(V >> 63);
			while (U >= 0x80u)
			{
				Out.push_back(static_cast<uint8_t>((U & 0x7Fu) | 0x80u));
				U >>= 7;
			}
			Out.push_back(static_cast<uint8_t>(U));
		}

		void PutDouble(std::vector<uint8_t>& Out, double D)
		{
			uint64_t U = 0;
			std::memcpy(&U, &D, sizeof(U));
			for (int I = 0; I < 8; ++I) Out.push_back(static_cast<uint8_t>((U >> (8 * I)) & 0xFFu));
		}

		struct Reader
		{
			const uint8_t* Data;
			size_t Size;
			size_t Pos = 0;
			bool bOk = true;

			uint8_t Byte()
			{
				if (Pos >= Size) { bOk = false; return 0; }
				return Data[Pos++];
			}
			int64_t Var()
			{
				uint64_t U = 0;
				for (int Shift = 0; Shift < 70; Shift += 7)
				{
					const uint8_t B = Byte();
					if (!bOk) return 0;
					U |= static_cast<uint64_t>(B & 0x7Fu) << Shift;
					if ((B & 0x80u) == 0) return static_cast<int64_t>(U >> 1) ^ -static_cast<int64_t>(U & 1u);
				}
				bOk = false;
				return 0;
			}
			double Double()
			{
				uint64_t U = 0;
				for (int I = 0; I < 8; ++I) U |= static_cast<uint64_t>(Byte()) << (8 * I);
				double D = 0.0;
				std::memcpy(&D, &U, sizeof(D));
				return D;
			}
			bool AtEnd() const { return bOk && Pos == Size; }
		};

		/** Fini au bit près : std::isfinite ne dit rien sous -ffast-math (/fp:fast d'Unreal). */
		bool IsFiniteBits(double D)
		{
			uint64_t U = 0;
			std::memcpy(&U, &D, sizeof(U));
			return ((U >> 52) & 0x7FFu) != 0x7FFu;
		}

		bool IsFinite(const Vec3d& V)
		{
			return IsFiniteBits(V.X) && IsFiniteBits(V.Y) && IsFiniteBits(V.Z);
		}

		std::string Printf(const char* Format, long long A = 0, long long B = 0)
		{
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), Format, A, B);
			return Buf;
		}

		/** Milliers séparés par une espace insécable (comme la visière). */
		std::string Thousands(long long V)
		{
			const bool bNeg = V < 0;
			unsigned long long U = bNeg ? 0ull - static_cast<unsigned long long>(V) : static_cast<unsigned long long>(V);
			std::string Digits = std::to_string(U);
			std::string Out;
			const size_t N = Digits.size();
			for (size_t I = 0; I < N; ++I)
			{
				if (I > 0 && (N - I) % 3 == 0) Out += "\xC2\xA0";
				Out += Digits[I];
			}
			return bNeg ? "-" + Out : Out;
		}

		const Pan::Economy::ProductDef* RawDust(const Pan::Economy::EconomyAuthority& E)
		{
			for (const auto& P : E.GetCatalog().Products)
			{
				if (P.Id == ProductId::RawDust) return &P;
			}
			return nullptr;
		}

		Permil FactorFor(int64_t Target, int64_t Base)
		{
			if (Base <= 0 || Target <= 0) return kPermilOne;
			// Arrondi au plus proche ; MulPermil arrondit vers zéro.
			return static_cast<Permil>((Target * kPermilOne + Base / 2) / Base);
		}
	}

	// ------------------------------------------------------------------------
	// Paquets
	// ------------------------------------------------------------------------

	std::vector<uint8_t> EncodeCommand(const Command& In)
	{
		std::vector<uint8_t> Out;
		Out.push_back(kWireVersion);
		Out.push_back(static_cast<uint8_t>(In.Kind));
		PutVar(Out, In.A);
		PutVar(Out, In.B);
		PutVar(Out, In.C);
		PutDouble(Out, In.Where.X);
		PutDouble(Out, In.Where.Y);
		PutDouble(Out, In.Where.Z);
		return Out;
	}

	bool DecodeCommand(const uint8_t* Data, size_t Size, Command& Out)
	{
		Reader R{ Data, Size };
		if (R.Byte() != kWireVersion || !R.bOk) return false;
		const uint8_t Kind = R.Byte();
		if (Kind == 0 || Kind >= kNumCommandKinds) return false;
		Command C;
		C.Kind = static_cast<CommandKind>(Kind);
		C.A = R.Var();
		C.B = R.Var();
		C.C = R.Var();
		C.Where.X = R.Double();
		C.Where.Y = R.Double();
		C.Where.Z = R.Double();
		if (!R.AtEnd()) return false;
		Out = C;
		return true;
	}

	std::vector<uint8_t> EncodeResult(const Result& In)
	{
		std::vector<uint8_t> Out;
		Out.push_back(kWireVersion);
		Out.push_back(static_cast<uint8_t>(In.Kind));
		Out.push_back(static_cast<uint8_t>(In.Status));
		PutVar(Out, In.Count);
		const size_t Len = std::min<size_t>(In.Message.size(), 1024);
		PutVar(Out, static_cast<int64_t>(Len));
		Out.insert(Out.end(), In.Message.begin(), In.Message.begin() + static_cast<std::ptrdiff_t>(Len));
		return Out;
	}

	bool DecodeResult(const uint8_t* Data, size_t Size, Result& Out)
	{
		Reader R{ Data, Size };
		if (R.Byte() != kWireVersion || !R.bOk) return false;
		Result Res;
		const uint8_t Kind = R.Byte();
		const uint8_t Status = R.Byte();
		if (!R.bOk || Kind >= kNumCommandKinds || Status > static_cast<uint8_t>(ResultStatus::Unavailable)) return false;
		Res.Kind = static_cast<CommandKind>(Kind);
		Res.Status = static_cast<ResultStatus>(Status);
		Res.Count = R.Var();
		const int64_t Len = R.Var();
		if (!R.bOk || Len < 0 || Len > 1024 || static_cast<size_t>(Len) > Size - R.Pos) return false;
		Res.Message.assign(reinterpret_cast<const char*>(Data + R.Pos), static_cast<size_t>(Len));
		R.Pos += static_cast<size_t>(Len);
		if (!R.AtEnd()) return false;
		Out = Res;
		return true;
	}

	const char* CommandName(CommandKind Kind)
	{
		switch (Kind)
		{
		case CommandKind::GrantCredits: return "credits";
		case CommandKind::GrantCertification: return "points";
		case CommandKind::GrantHeritage: return "dossiers";
		case CommandKind::BuyNode: return "achat";
		case CommandKind::BuyAll: return "matrice";
		case CommandKind::UnlockTool: return "outil";
		case CommandKind::FillReserves: return "reserve_pleine";
		case CommandKind::EmptyReserves: return "reserve_vide";
		case CommandKind::SetEndlessReserve: return "reserve_sans_fin";
		case CommandKind::SetKeepFunds: return "fonds_a_volonte";
		case CommandKind::SetToolOverride: return "apercu_outil";
		case CommandKind::ResetMaskNear: return "sol_a_neuf";
		default: return "aucune";
		}
	}

	bool ValidateCommand(const Command& In, std::string& OutWhy)
	{
		auto Fail = [&OutWhy](const char* Why) { OutWhy = Why; return false; };
		switch (In.Kind)
		{
		case CommandKind::GrantCredits:
		case CommandKind::GrantCertification:
		case CommandKind::GrantHeritage:
			if (In.A <= 0 || In.A > kMaxGrant) return Fail("Montant hors bornes (1 à 100 000 000).");
			return true;
		case CommandKind::BuyNode:
			if (In.A <= 0 || In.A > int64_t(UINT32_MAX)) return Fail("Nœud de la Matrice inconnu.");
			return true;
		case CommandKind::BuyAll:
		case CommandKind::SetEndlessReserve:
		case CommandKind::SetKeepFunds:
			if (In.A != 0 && In.A != 1) return Fail("Valeur attendue : 0 ou 1.");
			return true;
		case CommandKind::UnlockTool:
			if (In.A < 1 || In.A > kNumEra0Tools) return Fail("Outil inconnu.");
			return true;
		case CommandKind::FillReserves:
		case CommandKind::EmptyReserves:
			return true;
		case CommandKind::SetToolOverride:
			if (In.A < 1 || In.A > kNumEra0Tools) return Fail("Outil porteur inconnu.");
			if (In.B == 0 && In.C == 0) return true;
			if (In.B < 1 || In.B > kMaxOverrideWidthMm || In.C < 1 || In.C > kMaxOverrideSpeedMmPerS)
				return Fail("Largeur ou vitesse hors bornes (12 m et 8 m/s au plus).");
			return true;
		case CommandKind::ResetMaskNear:
		{
			if (!IsFinite(In.Where)) return Fail("Position invalide.");
			const double R = std::sqrt(In.Where.X * In.Where.X + In.Where.Y * In.Where.Y + In.Where.Z * In.Where.Z);
			if (std::fabs(R - kMoonRadiusM) > 30000.0) return Fail("Position hors de la surface.");
			if (In.A < 0 || static_cast<double>(In.A) > kMaxResetRadiusM) return Fail("Rayon hors bornes (0 à 100 m).");
			return true;
		}
		default:
			return Fail("Commande inconnue.");
		}
	}

	// ------------------------------------------------------------------------
	// Outils
	// ------------------------------------------------------------------------

	ToolModifiers ModifiersFor(const ToolSpec& Base, LengthMm WidthMm, SpeedMmPerS SpeedMmPerSecond, Permil ReserveCapacity)
	{
		ToolModifiers M;
		M.Width = FactorFor(WidthMm, Base.WidthMm);
		M.HeadSpeed = FactorFor(SpeedMmPerSecond, Base.HeadSpeedMmPerS);
		M.ReserveCapacity = ReserveCapacity;
		return M;
	}

	void ApplyOverrides(Pan::CleaningTools::ToolCatalog& Catalog, const std::vector<ToolOverride>& Overrides)
	{
		for (const ToolOverride& O : Overrides)
		{
			if (!Catalog.Balance().IsKnown(O.Tool)) continue;
			const ToolModifiers Current = Catalog.Modifiers(O.Tool);
			ToolModifiers M = ModifiersFor(Catalog.Balance().Base(O.Tool), O.WidthMm, O.HeadSpeedMmPerS, Current.ReserveCapacity);
			M.TransitSpeed = Current.TransitSpeed;  // l'allure outil rangé (Matrice) n'est pas réglée par le menu
			Catalog.SetModifiers(O.Tool, M);
		}
	}

	// ------------------------------------------------------------------------
	// Hôte
	// ------------------------------------------------------------------------

	DevHost::DevHost(const HostCores& InCores) : Cores(InCores) {}

	Amount DevHost::GrantCredits(Amount Wanted, GameTimeMs Now, bool& bOk)
	{
		bOk = false;
		if (!Cores.Economy || Wanted <= 0) return 0;
		const Pan::Economy::ProductDef* P = RawDust(*Cores.Economy);
		if (!P || P->PriceCreditsPerKg <= 0) return 0;
		// Crédits = plancher((reste + g × prix) / 1000) : g = plafond(voulu × 1000 / prix) suffit.
		const int64_t Grams = (Wanted * 1000 + P->PriceCreditsPerKg - 1) / P->PriceCreditsPerKg;
		const TxRecord R = Cores.Economy->SubmitAsHost(TxKind::Sale, static_cast<uint32_t>(ProductId::RawDust), Grams, Now);
		if (!R.IsAccepted()) return 0;
		++TxCount;
		bOk = true;
		return R.Delta[Currency::Credits];
	}

	Amount DevHost::GrantCertification(Amount Wanted, GameTimeMs Now, bool& bOk)
	{
		bOk = false;
		if (!Cores.Economy || Wanted <= 0) return 0;
		const AreaCm2 PerPoint = Cores.Economy->GetCatalog().CertificationCm2PerPoint;
		if (PerPoint <= 0) return 0;
		const TxRecord R = Cores.Economy->CertifyCleanedArea(Wanted * PerPoint, Now);
		if (!R.IsAccepted()) return 0;
		++TxCount;
		bOk = true;
		return R.Delta[Currency::Certification];
	}

	Amount DevHost::GrantHeritage(Amount Wanted, GameTimeMs Now)
	{
		if (!Cores.Economy || Wanted <= 0) return 0;
		Amount Got = 0;
		// Objets réels d'abord (E0-8), dans l'ordre de la liste.
		for (HeritageObjectId Obj : Cores.HeritageObjects)
		{
			if (Got >= Wanted) break;
			if (Obj == 0 || Cores.Economy->IsObjectScanned(Obj)) continue;
			const TxRecord R = Cores.Economy->SubmitAsHost(TxKind::Scan, Obj, 1, Now);
			if (R.IsAccepted())
			{
				++TxCount;
				Got += R.Delta[Currency::Heritage];
			}
		}
		// Sans liste chez E0-4, tout identifiant non nul est accepté : objets fictifs
		// « dev_scan_N ». Avec une liste, ils sont refusés (UnknownTarget) et on s'arrête.
		for (int Guard = 0; Got < Wanted && Guard < 1000; ++Guard)
		{
			char Key[32];
			std::snprintf(Key, sizeof(Key), "dev_scan_%u", ++SyntheticScan);
			const TxRecord R = Cores.Economy->SubmitAsHost(TxKind::Scan, KeyToId(Key), 1, Now);
			if (R.Status == TxStatus::UnknownTarget || R.Status == TxStatus::NotAuthority) break;
			if (R.IsAccepted())
			{
				++TxCount;
				Got += R.Delta[Currency::Heritage];
			}
		}
		return Got;
	}

	bool DevHost::FundFor(MatrixNodeId Node, GameTimeMs Now)
	{
		const CurrencyAmounts Missing = Cores.Economy->MissingFor(Node);
		bool bOk = true;
		if (Missing[Currency::Credits] > 0) GrantCredits(Missing[Currency::Credits], Now, bOk);
		if (Missing[Currency::Certification] > 0) GrantCertification(Missing[Currency::Certification], Now, bOk);
		if (Missing[Currency::Heritage] > 0) GrantHeritage(Missing[Currency::Heritage], Now);
		const CurrencyAmounts After = Cores.Economy->MissingFor(Node);
		return After[Currency::Credits] <= 0 && After[Currency::Certification] <= 0 && After[Currency::Heritage] <= 0;
	}

	int DevHost::BuyWithPrerequisites(MatrixNodeId Node, GameTimeMs Now, std::string& OutWhy, int Depth)
	{
		if (Depth > 32)
		{
			OutWhy = "Prérequis en boucle dans la Matrice.";
			return -1;
		}
		if (Cores.Economy->IsNodePurchased(Node)) return 0;
		const Pan::Economy::MatrixNodeDef* Def = Cores.Economy->GetCatalog().FindNode(Node);
		if (!Def)
		{
			OutWhy = "Nœud de la Matrice inconnu.";
			return -1;
		}
		int Bought = 0;
		for (MatrixNodeId Req : Def->Requires)
		{
			const int N = BuyWithPrerequisites(Req, Now, OutWhy, Depth + 1);
			if (N < 0) return -1;
			Bought += N;
		}
		if (!FundFor(Node, Now))
		{
			OutWhy = "Fonds insuffisants pour « " + Def->Key + " » (plus d'objet patrimonial à scanner ?).";
			return -1;
		}
		const TxRecord R = Cores.Economy->SubmitAsHost(TxKind::Purchase, Node, 1, Now);
		if (!R.IsAccepted())
		{
			OutWhy = std::string("Achat de « ") + Def->Key + " » refusé (" + Pan::Economy::TxStatusName(R.Status) + ").";
			return -1;
		}
		++TxCount;
		return Bought + 1;
	}

	int DevHost::ResetMask(const Vec3d& Where, double RadiusM)
	{
		std::vector<MaskTileId> Tiles;
		Cores.Mask->TilesNear(Where, RadiusM, Tiles);
		// Tuile neuve : celle que crée une autorité vierge (pas de zone interdite
		// dans le contenu d'une tuile ; E0-1 les recalcule à l'import).
		Pan::Cleanliness::CleanlinessConfig Config;
		Config.bAuthority = true;
		Pan::Cleanliness::CleanlinessAuthority Blank(Config);
		int Count = 0;
		std::vector<uint8_t> Bytes;
		for (MaskTileId T : Tiles)
		{
			if (!Blank.LoadTile(T) || !Blank.ExportTile(T, Bytes)) continue;
			if (Cores.Mask->ImportTile(Bytes)) ++Count;
		}
		return Count;
	}

	Result DevHost::Execute(const Command& In, GameTimeMs Now)
	{
		Result Out;
		Out.Kind = In.Kind;
		std::string Why;
		if (!ValidateCommand(In, Why))
		{
			Out.Status = ResultStatus::Refused;
			Out.Message = Why;
			return Out;
		}
		const bool bNeedsEconomy = In.Kind == CommandKind::GrantCredits || In.Kind == CommandKind::GrantCertification
			|| In.Kind == CommandKind::GrantHeritage || In.Kind == CommandKind::BuyNode || In.Kind == CommandKind::BuyAll
			|| In.Kind == CommandKind::UnlockTool || In.Kind == CommandKind::SetKeepFunds;
		const bool bNeedsTools = In.Kind == CommandKind::FillReserves || In.Kind == CommandKind::EmptyReserves
			|| In.Kind == CommandKind::SetEndlessReserve || In.Kind == CommandKind::SetToolOverride;
		if ((bNeedsEconomy && (!Cores.Economy || !Cores.Economy->IsAuthority())) || (bNeedsTools && !Cores.Tools)
			|| (In.Kind == CommandKind::ResetMaskNear && !Cores.Mask))
		{
			Out.Status = ResultStatus::Unavailable;
			Out.Message = "Pas disponible : cette machine ne tient pas cette partie de l'état.";
			return Out;
		}

		const uint64_t TxBefore = TxCount;
		switch (In.Kind)
		{
		case CommandKind::GrantCredits:
		{
			bool bOk = false;
			const Amount Got = GrantCredits(In.A, Now, bOk);
			Out.Status = bOk ? ResultStatus::Ok : ResultStatus::Refused;
			Out.Message = bOk ? "+" + Thousands(Got) + "\xC2\xA0" "Crédits Albédo (vente de poussière de l'hôte)." : std::string("Vente refusée par l'économie.");
			break;
		}
		case CommandKind::GrantCertification:
		{
			bool bOk = false;
			const Amount Got = GrantCertification(In.A, Now, bOk);
			Out.Status = bOk ? ResultStatus::Ok : ResultStatus::Refused;
			Out.Message = bOk ? "+" + Thousands(Got) + "\xC2\xA0" "Points de Certification." : std::string("Certification refusée par l'économie.");
			break;
		}
		case CommandKind::GrantHeritage:
		{
			const Amount Got = GrantHeritage(In.A, Now);
			Out.Status = Got >= In.A ? ResultStatus::Ok : (Got > 0 ? ResultStatus::Partial : ResultStatus::Refused);
			Out.Message = "+" + Thousands(Got) + "\xC2\xA0" "Dossier(s) Patrimoine" + (Got < In.A ? " : plus d'objet à scanner." : ".");
			break;
		}
		case CommandKind::BuyNode:
		{
			const int N = BuyWithPrerequisites(static_cast<MatrixNodeId>(In.A), Now, Why);
			Out.Status = N < 0 ? ResultStatus::Refused : ResultStatus::Ok;
			Out.Message = N < 0 ? Why : (N == 0 ? std::string("Déjà acheté.") : Printf("%lld achat(s) dans la Matrice.", N));
			break;
		}
		case CommandKind::BuyAll:
		{
			int Total = 0;
			int Failed = 0;
			for (const auto& Node : Cores.Economy->GetCatalog().Nodes)
			{
				bool bMachine = false;
				// Seule l'autolaveuse termine la slice ; les fusées du hub (lot E0-17) s'achètent avec le reste.
				for (const MatrixEffect& E : Node.Effects) bMachine = bMachine || (E.Kind == MatrixEffectKind::UnlockMachine && E.Machine == MachineId::RideOnScrubber);
				if (bMachine && In.A == 0) continue;
				const int N = BuyWithPrerequisites(Node.Id, Now, Why);
				if (N < 0) ++Failed; else Total += N;
			}
			Out.Status = Failed == 0 ? ResultStatus::Ok : ResultStatus::Partial;
			Out.Message = Printf("%lld achat(s) dans la Matrice", Total) + (In.A ? " (autolaveuse comprise)." : " (sans l'autolaveuse).");
			if (Failed > 0) Out.Message += " " + Why;
			break;
		}
		case CommandKind::UnlockTool:
		{
			const ToolId Tool = static_cast<ToolId>(In.A);
			if (Cores.Economy->IsToolUnlocked(Tool))
			{
				Out.Message = "Outil déjà débloqué.";
				break;
			}
			MatrixNodeId Node = 0;
			for (const auto& N : Cores.Economy->GetCatalog().Nodes)
			{
				for (const MatrixEffect& E : N.Effects)
				{
					if (E.Kind == MatrixEffectKind::UnlockTool && E.Tool == Tool) Node = N.Id;
				}
				if (Node) break;
			}
			if (!Node)
			{
				Out.Status = ResultStatus::Refused;
				Out.Message = "Aucun nœud de la Matrice ne débloque cet outil.";
				break;
			}
			const int N = BuyWithPrerequisites(Node, Now, Why);
			Out.Status = N < 0 ? ResultStatus::Refused : ResultStatus::Ok;
			Out.Message = N < 0 ? Why : Printf("Outil débloqué (%lld achat(s)).", N);
			break;
		}
		case CommandKind::FillReserves:
		case CommandKind::EmptyReserves:
		{
			int Touched = 0;
			for (PlayerId P = 1; P <= Cores.MaxPlayerId; ++P)
			{
				if (!Cores.Tools->FindReserve(P)) continue;
				Pan::CleaningTools::Reserve& R = Cores.Tools->ReserveOf(P);
				if (In.Kind == CommandKind::EmptyReserves) R.TakeAll();
				else R.SetAmount(R.CapacityG() > 0 ? R.CapacityG() : MassG(1000));
				++Touched;
			}
			Out.Count = Touched;
			Out.Message = Printf(In.Kind == CommandKind::FillReserves ? "%lld réserve(s) remplie(s)." : "%lld réserve(s) vidée(s), rien vendu.", Touched);
			if (Touched == 0) Out.Message += " Aucun joueur n'a encore nettoyé.";
			return Out;
		}
		case CommandKind::SetEndlessReserve:
			bEndlessReserve = In.A != 0;
			Out.Message = bEndlessReserve ? "Réserve sans fin : l'hôte vend la poussière de chacun à mesure." : "Réserve normale.";
			break;
		case CommandKind::SetKeepFunds:
			bKeepFunds = In.A != 0;
			Out.Message = bKeepFunds ? "Crédits et Points à volonté." : "Fonds normaux (le solde reste).";
			Tick(Now);
			break;
		case CommandKind::SetToolOverride:
		{
			const ToolId Tool = static_cast<ToolId>(In.A);
			OverrideList.erase(std::remove_if(OverrideList.begin(), OverrideList.end(),
				[Tool](const ToolOverride& O) { return O.Tool == Tool; }), OverrideList.end());
			if (In.B == 0 && In.C == 0)
			{
				Cores.Tools->SyncEconomy(Cores.Economy);
				Out.Message = "Aperçu retiré : l'outil reprend ses valeurs.";
			}
			else
			{
				ToolOverride O;
				O.Tool = Tool;
				O.WidthMm = static_cast<LengthMm>(In.B);
				O.HeadSpeedMmPerS = static_cast<SpeedMmPerS>(In.C);
				OverrideList.push_back(O);
				ApplyOverrides(Cores.Tools->MutableCatalog(), OverrideList);
				const ToolSpec S = Cores.Tools->Catalog().Effective(Tool);
				Out.Message = Printf("Aperçu : %lld mm × %lld mm/s sur l'hôte.", S.WidthMm, S.HeadSpeedMmPerS);
			}
			break;
		}
		case CommandKind::ResetMaskNear:
		{
			const int N = ResetMask(In.Where, static_cast<double>(In.A));
			Out.Count = N;
			Out.Status = N > 0 ? ResultStatus::Ok : ResultStatus::Partial;
			Out.Message = N > 0 ? Printf("%lld tuile(s) remise(s) à neuf sur l'hôte ; chez les autres joueurs, chacune se met à jour au prochain passage dessus. Les m² déjà comptés restent comptés.", N)
				: std::string("Aucune tuile chargée ici.");
			return Out;
		}
		default:
			Out.Status = ResultStatus::Refused;
			Out.Message = "Commande inconnue.";
			return Out;
		}
		if (Out.Count == 0) Out.Count = static_cast<int64_t>(TxCount - TxBefore);
		return Out;
	}

	int DevHost::Tick(GameTimeMs Now)
	{
		const uint64_t Before = TxCount;
		if (bEndlessReserve && Cores.Tools && Cores.Economy && Cores.Economy->IsAuthority())
		{
			for (PlayerId P = 1; P <= Cores.MaxPlayerId; ++P)
			{
				const Pan::CleaningTools::Reserve* R = Cores.Tools->FindReserve(P);
				if (!R || R->AmountG() <= 0) continue;
				const MassG G = Cores.Tools->ReserveOf(P).TakeAll();
				const TxRecord Rec = Cores.Economy->SubmitAsHost(TxKind::Sale, static_cast<uint32_t>(ProductId::RawDust), G, Now);
				if (Rec.IsAccepted()) ++TxCount;
			}
		}
		if (bKeepFunds && Cores.Economy && Cores.Economy->IsAuthority())
		{
			const WalletView W = Cores.Economy->GetWallet();
			bool bOk = false;
			if (W.Balances[Currency::Credits] < kKeepCreditsFloor) GrantCredits(2 * kKeepCreditsFloor - W.Balances[Currency::Credits], Now, bOk);
			if (W.Balances[Currency::Certification] < kKeepCertificationFloor)
				GrantCertification(2 * kKeepCertificationFloor - W.Balances[Currency::Certification], Now, bOk);
		}
		if (!OverrideList.empty() && Cores.Tools) ApplyOverrides(Cores.Tools->MutableCatalog(), OverrideList);
		return static_cast<int>(TxCount - Before);
	}

	// ------------------------------------------------------------------------
	// Soleil
	// ------------------------------------------------------------------------

	SunAngles SunForLunarHour(double Hour, double LatitudeDeg, double DeclinationDeg)
	{
		const double H = (Hour - 12.0) * 15.0 * kDeg;  // angle horaire, négatif le matin
		const double Phi = LatitudeDeg * kDeg;
		const double Dec = DeclinationDeg * kDeg;
		const double SinEl = std::sin(Phi) * std::sin(Dec) + std::cos(Phi) * std::cos(Dec) * std::cos(H);
		SunAngles Out;
		Out.ElevationDeg = std::asin(std::max(-1.0, std::min(1.0, SinEl))) / kDeg;
		double Az = std::atan2(-std::cos(Dec) * std::sin(H), std::sin(Dec) * std::cos(Phi) - std::cos(Dec) * std::sin(Phi) * std::cos(H)) / kDeg;
		if (Az < 0.0) Az += 360.0;
		Out.AzimuthDeg = Az;
		return Out;
	}

	double MorningHourForElevation(double ElevationDeg, double LatitudeDeg)
	{
		const double C = std::sin(ElevationDeg * kDeg) / std::cos(LatitudeDeg * kDeg);
		const double H = std::acos(std::max(-1.0, std::min(1.0, C))) / kDeg;  // 0..180
		return 12.0 - H / 15.0;
	}

	double AdvanceLunarHour(double Hour, double DtS, double Compression)
	{
		double Out = Hour + DtS * Compression * 24.0 / kSynodicDayS;
		Out = std::fmod(Out, 24.0);
		if (Out < 0.0) Out += 24.0;
		return Out;
	}

	// ------------------------------------------------------------------------
	// Points
	// ------------------------------------------------------------------------

	GeoPoint OffsetEastNorth(const GeoPoint& From, double EastM, double NorthM, double RadiusM)
	{
		// Déplacement sur le grand cercle de cap atan2(est, nord), distance hypot(est, nord).
		const double D = std::sqrt(EastM * EastM + NorthM * NorthM) / RadiusM;
		if (D == 0.0) return From;
		const double Bearing = std::atan2(EastM, NorthM);
		const double Lat1 = From.LatDeg * kDeg, Lon1 = From.LonDeg * kDeg;
		const double Lat2 = std::asin(std::sin(Lat1) * std::cos(D) + std::cos(Lat1) * std::sin(D) * std::cos(Bearing));
		const double Lon2 = Lon1 + std::atan2(std::sin(Bearing) * std::sin(D) * std::cos(Lat1), std::cos(D) - std::sin(Lat1) * std::sin(Lat2));
		GeoPoint Out;
		Out.LatDeg = Lat2 / kDeg;
		Out.LonDeg = Lon2 / kDeg;
		return Out;
	}

	double GroundDistanceM(const GeoPoint& A, const GeoPoint& B, double RadiusM)
	{
		const double P1 = A.LatDeg * kDeg, P2 = B.LatDeg * kDeg;
		const double DP = P2 - P1, DL = (B.LonDeg - A.LonDeg) * kDeg;
		const double S = std::sin(DP / 2) * std::sin(DP / 2) + std::cos(P1) * std::cos(P2) * std::sin(DL / 2) * std::sin(DL / 2);
		return 2.0 * RadiusM * std::asin(std::min(1.0, std::sqrt(S)));
	}

	GeoPoint ToGeo(const Vec3d& V)
	{
		GeoPoint Out;
		const double H = std::sqrt(V.X * V.X + V.Y * V.Y);
		Out.LatDeg = std::atan2(V.Z, H) / kDeg;
		Out.LonDeg = std::atan2(V.Y, V.X) / kDeg;
		return Out;
	}

	std::vector<NamedPoint> FixedTeleportPoints(const GeoPoint& Lm, const GeoPoint& Start)
	{
		std::vector<NamedPoint> Out;
		Out.push_back({ "chantier", "Chantier (départ des joueurs)", Start });
		Out.push_back({ "lm", "Étage de descente d'Apollo 11 (à 8 m, côté est)", OffsetEastNorth(Lm, 8.0, 0.0) });
		Out.push_back({ "rayon_calme", "Bord du rayon calme (50 m à l'ouest du LM)", OffsetEastNorth(Lm, -50.0, 0.0) });
		Out.push_back({ "bandeau", "Limite du bandeau patrimonial (75 m au sud)", OffsetEastNorth(Lm, 0.0, -75.0) });
		Out.push_back({ "little_west", "Bord de Little West (≈ 52 m est, 26 m sud du LM, estimé)", OffsetEastNorth(Lm, 52.0, -26.0) });
		Out.push_back({ "est_1km", "1 km à l'est du chantier", OffsetEastNorth(Start, 1000.0, 0.0) });
		Out.push_back({ "bord_slice", "Bord de la slice (3 km au nord du LM)", OffsetEastNorth(Lm, 0.0, 3000.0) });
		return Out;
	}
}
