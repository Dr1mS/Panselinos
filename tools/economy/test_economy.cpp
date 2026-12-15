// Pansélinos - tests du lot E0-4 (économie et Matrice)
// Critères du découpage : 10 000 achats depuis 8 joueurs, avec doublons et
// messages en désordre, sans double dépense ; rejouer le même journal donne le
// même état ; un achat refusé ne change rien ; sauvegarde puis chargement à
// l'identique ; aucune valeur d'équilibrage en dur (tout vient du catalogue).
// Sortie : « OK » et l'empreinte du scénario de référence, à comparer entre
// compilateurs (g++, clang, MSVC : elle doit être la même).
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"
#include "PanJsonLite.h"

#include <cinttypes>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Economy;

namespace
{
	int GFailures = 0;

	void Check(bool bOk, const char* What, int Line)
	{
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC ligne %d : %s\n", Line, What);
		}
	}
#define CHECK(Cond) Check((Cond), #Cond, __LINE__)

	/** Empreinte du scénario de référence (g++ 13 et clang 18, Linux x86-64).
	 *  Une modification de la sémantique de l'économie la change : c'est voulu,
	 *  il faut alors la mettre à jour ici et le noter dans le README. */
	constexpr uint64_t kReferenceHash = 0x20ee6d3d10b15038ull;

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		std::stringstream Buf;
		Buf << In.rdbuf();
		return Buf.str();
	}

	/** Générateur déterministe (SplitMix64) : mêmes tirages partout. */
	struct Rng
	{
		uint64_t State;
		uint64_t Next()
		{
			uint64_t Z = (State += 0x9E3779B97F4A7C15ull);
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
		uint32_t Below(uint32_t N) { return static_cast<uint32_t>(Next() % N); }
	};

	struct EventLog final : IGameEventSink
	{
		std::vector<GameEvent> Events;
		void OnGameEvent(const GameEvent& E) override { Events.push_back(E); }
		size_t Count(GameEventType T) const
		{
			size_t N = 0;
			for (const GameEvent& E : Events) N += E.Type == T ? 1u : 0u;
			return N;
		}
	};

	/** Catalogue de test, écrit ici (pas dans Data/Balance/, réservé à E0-5).
	 *  Valeurs factices choisies pour les tests. */
	const char* kTestBalance = R"JSON({
  "_commentaire": "Catalogue de test du lot E0-4 (valeurs factices). \u00e9 \ud83c\udf15",
  "contracts_version": 2,
  "dust": { "surface_density_g_per_m2": 50 },
  "tools": [
    { "key": "brosse_a_dents", "width_mm": 20, "head_speed_mm_s": 100, "reserve_capacity_g": 500, "unlocked_at_start": true },
    { "key": "balayette", "width_mm": 250, "head_speed_mm_s": 200, "reserve_capacity_g": 2000, "unlocked_at_start": false },
    { "key": "balai_brosse", "width_mm": 600, "head_speed_mm_s": 500, "reserve_capacity_g": 8000, "unlocked_at_start": false },
    { "key": "aspirateur_dorsal", "width_mm": 1000, "head_speed_mm_s": 800, "reserve_capacity_g": 20000, "unlocked_at_start": false }
  ],
  "products": [ { "key": "poussiere_brute", "id": 1, "price_credits_per_kg": 10 } ],
  "certification": { "cm2_per_point": 10000 },
  "heritage": { "dossiers_per_scan": 1 },
  "matrix": [
    { "key": "balayette", "cost": { "credits": 5 }, "requires": [], "effects": [ { "kind": "unlock_tool", "tool": "balayette" } ] },
    { "key": "balayette_large", "cost": { "credits": 15 }, "requires": ["balayette"], "effects": [ { "kind": "tool_modifier", "tool": "balayette", "stat": "width", "factor_permil": 2000 } ] },
    { "key": "balayette_rapide", "cost": { "credits": 20 }, "requires": ["balayette"], "effects": [ { "kind": "tool_modifier", "tool": "balayette", "stat": "width", "factor_permil": 3333 } ] },
    { "key": "balai_brosse", "cost": { "credits": 60 }, "requires": ["balayette"], "effects": [ { "kind": "unlock_tool", "tool": "balai_brosse" } ] },
    { "key": "sac_renforce", "cost": { "credits": 90 }, "requires": ["balai_brosse"], "effects": [ { "kind": "tool_modifier", "tool": "balai_brosse", "stat": "reserve_capacity", "factor_permil": 3000 } ] },
    { "key": "aspirateur_dorsal", "cost": { "credits": 400 }, "requires": ["balai_brosse"], "effects": [ { "kind": "unlock_tool", "tool": "aspirateur_dorsal" } ] },
    { "key": "archives_apollo", "cost": { "heritage": 2 }, "requires": [], "effects": [ { "kind": "tool_modifier", "tool": "brosse_a_dents", "stat": "head_speed", "factor_permil": 2000 } ] },
    { "key": "turbine_aspirateur", "cost": { "credits": 900, "certification": 50 }, "requires": ["aspirateur_dorsal"], "effects": [ { "kind": "tool_modifier", "tool": "aspirateur_dorsal", "stat": "head_speed", "factor_permil": 1500 } ] },
    { "key": "autolaveuse", "cost": { "credits": 5000, "certification": 500 }, "requires": ["turbine_aspirateur"], "effects": [ { "kind": "unlock_machine", "machine": "autolaveuse" } ] }
  ]
})JSON";

	EconomyCatalog LoadOk(const std::string& Text)
	{
		EconomyCatalog C;
		std::vector<std::string> Errors;
		const bool bOk = LoadCatalogFromJson(Text, C, Errors);
		CHECK(bOk);
		for (const std::string& E : Errors) std::printf("  erreur : %s\n", E.c_str());
		return C;
	}

	/** Remplace la première occurrence de From par To (pour fabriquer des fichiers invalides). */
	std::string Patch(std::string S, const std::string& From, const std::string& To)
	{
		const size_t P = S.find(From);
		CHECK(P != std::string::npos);
		if (P != std::string::npos) S.replace(P, From.size(), To);
		return S;
	}

	bool LoadFails(const std::string& Text, const char* Expect)
	{
		EconomyCatalog C;
		std::vector<std::string> Errors;
		if (LoadCatalogFromJson(Text, C, Errors)) return false;
		for (const std::string& E : Errors)
		{
			if (E.find(Expect) != std::string::npos) return true;
		}
		for (const std::string& E : Errors) std::printf("  (erreurs reçues : %s)\n", E.c_str());
		return false;
	}

	TxRequest Req(PlayerId P, uint32_t Seq, TxKind K, uint32_t Target, int64_t Qty, GameTimeMs T = 0)
	{
		TxRequest R;
		R.Id.Player = P;
		R.Id.Seq = Seq;
		R.Kind = K;
		R.Target = Target;
		R.Quantity = Qty;
		R.TimeMs = T;
		return R;
	}

	uint32_t Node(const char* Key) { return KeyToId(Key); }
	constexpr uint32_t kDust = static_cast<uint32_t>(ProductId::RawDust);

	bool SameRecord(const TxRecord& A, const TxRecord& B)
	{
		return HashTxRecord(kFnvOffset, A) == HashTxRecord(kFnvOffset, B);
	}

	// ------------------------------------------------------------------

	void TestJson()
	{
		Json::Value V;
		std::string Err;
		CHECK(Json::Parse(R"({"a": [1, -2, 3.5, 1e3, true, null, "\u00e9\n"]})", V, Err));
		const Json::Value* A = V.Find("a");
		CHECK(A && A->IsArray() && A->Items.size() == 7);
		if (A && A->Items.size() == 7)
		{
			int64_t X = 0;
			CHECK(A->Items[0].AsInt64(X) && X == 1);
			CHECK(A->Items[1].AsInt64(X) && X == -2);
			CHECK(!A->Items[2].AsInt64(X));  // 3.5 : pas un entier
			CHECK(!A->Items[3].AsInt64(X));  // 1e3 : refusé (entiers écrits en chiffres seulement)
			CHECK(A->Items[4].IsBool() && A->Items[4].Bool);
			CHECK(A->Items[6].Text == "\xC3\xA9\n");
		}
		Json::Value Big;
		CHECK(Json::Parse("[9223372036854775807, -9223372036854775808, 9223372036854775808]", Big, Err));
		int64_t X = 0;
		CHECK(Big.Items[0].AsInt64(X) && X == INT64_MAX);
		CHECK(Big.Items[1].AsInt64(X) && X == INT64_MIN);
		CHECK(!Big.Items[2].AsInt64(X));
		CHECK(!Json::Parse(R"({"a": 1, "a": 2})", V, Err) && Err.find("double") != std::string::npos);
		CHECK(!Json::Parse("[1, 2", V, Err));
		CHECK(!Json::Parse("[01]", V, Err));
		CHECK(!Json::Parse("{\"a\": 1} x", V, Err));
		CHECK(!Json::Parse("\"\\ud800\"", V, Err));
		std::string Deep(200, '[');
		CHECK(!Json::Parse(Deep, V, Err));
		CHECK(Json::Parse("\xEF\xBB\xBF{}", V, Err) && V.IsObject());  // BOM
	}

	void TestCatalog()
	{
		const EconomyCatalog C = LoadOk(kTestBalance);
		CHECK(C.Nodes.size() == 9);
		CHECK(C.Products.size() == 1 && C.Products[0].PriceCreditsPerKg == 10);
		CHECK(C.CertificationCm2PerPoint == 10000 && C.DossiersPerScan == 1);
		CHECK(C.Tools[0].bUnlockedAtStart && !C.Tools[1].bUnlockedAtStart);
		CHECK(C.Tools[3].Base.WidthMm == 1000 && C.Tools[3].Base.HeadSpeedMmPerS == 800);
		const MatrixNodeDef* Turbine = C.FindNode("turbine_aspirateur");
		CHECK(Turbine && Turbine->Cost[Currency::Certification] == 50 && Turbine->Requires.size() == 1);
		CHECK(Turbine && Turbine->Requires[0] == Node("aspirateur_dorsal"));
		// Remarques : 1500 et 3333 ‰ sont hors de ×2 à ×10 ? 3333 non, 1500 oui.
		size_t FactorWarnings = 0;
		for (const std::string& W : C.Warnings) FactorWarnings += W.find("hors de") != std::string::npos ? 1u : 0u;
		CHECK(FactorWarnings == 1);

		// Même texte, même empreinte ; une valeur changée, autre empreinte.
		CHECK(LoadOk(kTestBalance).Fingerprint == C.Fingerprint);
		CHECK(LoadOk(Patch(kTestBalance, "\"credits\": 900", "\"credits\": 901")).Fingerprint != C.Fingerprint);
		// Les commentaires « _ » ne changent pas l'empreinte.
		CHECK(LoadOk(Patch(kTestBalance, "valeurs factices", "autre commentaire")).Fingerprint == C.Fingerprint);

		// L'exemple des contrats E0-0 se lit.
		const std::string Example = ReadFile(PAN_EXEMPLE_EQUILIBRAGE);
		CHECK(!Example.empty());
		const EconomyCatalog Ex = LoadOk(Example);
		CHECK(Ex.Nodes.size() == 7 && Ex.FindNode("autolaveuse") != nullptr);

		// Fichiers refusés, avec la bonne raison.
		const std::string T = kTestBalance;
		CHECK(LoadFails(Patch(T, "\"contracts_version\": 2", "\"contracts_version\": 1"), "contracts_version"));
		CHECK(LoadFails(Patch(T, "\"price_credits_per_kg\": 10", "\"price_credits_per_kg\": 10.5"), "entier"));
		CHECK(LoadFails(Patch(T, "\"price_credits_per_kg\": 10", "\"price_credits_per_kg\": -1"), "hors bornes"));
		CHECK(LoadFails(Patch(T, "\"key\": \"poussiere_brute\"", "\"key\": \"poussiere_brute\", \"prix\": 3"), "champ inconnu"));
		CHECK(LoadFails(Patch(T, "\"requires\": [\"turbine_aspirateur\"]", "\"requires\": [\"turbine\"]"), "prérequis inconnu"));
		CHECK(LoadFails(Patch(T, "\"key\": \"balayette\", \"cost\": { \"credits\": 5 }, \"requires\": []",
			"\"key\": \"balayette\", \"cost\": { \"credits\": 5 }, \"requires\": [\"sac_renforce\"]"), "cycle"));
		CHECK(LoadFails(Patch(T, "\"kind\": \"unlock_machine\", \"machine\": \"autolaveuse\"",
			"\"kind\": \"unlock_tool\", \"tool\": \"balayette\""), "autolaveuse"));
		CHECK(LoadFails(Patch(T, "\"key\": \"balayette_large\"", "\"key\": \"balayette_rapide\""), "en double"));
		CHECK(LoadFails(Patch(T, "\"key\": \"aspirateur_dorsal\", \"width_mm\"", "\"key\": \"balai_brosse\", \"width_mm\""), "outil"));
		CHECK(LoadFails(Patch(T, "\"factor_permil\": 2000", "\"factor_permil\": 1000"), "hors bornes"));
		CHECK(LoadFails(Patch(T, "\"stat\": \"width\"", "\"stat\": \"poids\""), "caractéristique"));
		CHECK(LoadFails(Patch(T, "\"key\": \"balayette\", \"cost\"", "\"key\": \"Balayette\", \"cost\""), "clé invalide"));
		CHECK(LoadFails("{ pas du json", "JSON"));
	}

	void TestSalesAndCarry()
	{
		EconomyAuthority E(LoadOk(kTestBalance));
		EventLog Log;
		E.SetEventSink(&Log);
		// 10 Crédits/kg : 150 g = 1 500 milli-Crédits = 1 Crédit, reste 500.
		TxRecord R = E.Submit(Req(1, 1, TxKind::Sale, kDust, 150));
		CHECK(R.IsAccepted() && R.Delta[Currency::Credits] == 1 && R.LedgerIndex == 1);
		R = E.Submit(Req(2, 1, TxKind::Sale, kDust, 150));
		CHECK(R.IsAccepted() && R.Delta[Currency::Credits] == 2 && R.LedgerIndex == 2);  // 500 + 1 500 = 2 000
		// Sur beaucoup de ventes, rien ne se perd : total = plancher(g × prix / 1000).
		int64_t Grams = 300;
		Rng G{ 7 };
		for (uint32_t I = 2; I < 500; ++I)
		{
			const int64_t Q = 1 + int64_t(G.Below(997));
			Grams += Q;
			CHECK(E.Submit(Req(1 + I % 4, I, TxKind::Sale, kDust, Q)).IsAccepted());
		}
		CHECK(E.GetWallet().Balances[Currency::Credits] == Grams * 10 / 1000);
		CHECK(Log.Count(GameEventType::SaleCompleted) == 500);
		// Refus.
		CHECK(E.Submit(Req(1, 900, TxKind::Sale, 99, 100)).Status == TxStatus::UnknownTarget);
		CHECK(E.Submit(Req(1, 901, TxKind::Sale, kDust, 0)).Status == TxStatus::InvalidQuantity);
		CHECK(E.Submit(Req(1, 902, TxKind::Sale, kDust, -5)).Status == TxStatus::InvalidQuantity);
		CHECK(E.Submit(Req(1, 903, TxKind::Sale, kDust, INT64_MAX)).Status == TxStatus::InvalidQuantity);
		CHECK(E.Submit(Req(1, 904, TxKind(42), kDust, 1)).Status == TxStatus::UnknownTarget);
		CHECK(E.GetWallet().LedgerSize == 500);
	}

	void TestPurchases()
	{
		EconomyAuthority E(LoadOk(kTestBalance));
		EventLog Log;
		E.SetEventSink(&Log);
		CHECK(E.IsToolUnlocked(ToolId::Toothbrush) && !E.IsToolUnlocked(ToolId::HandBroom));

		std::vector<MatrixNodeView> M;
		E.GetMatrix(M);
		CHECK(M.size() == 9 && M[0].Key == "balayette" && M[0].State == MatrixNodeState::Available);
		CHECK(M[1].State == MatrixNodeState::Locked);

		// Fonds insuffisants : rien ne change, l'événement part.
		const uint64_t H0 = E.StateHash();
		TxRecord R = E.Submit(Req(3, 1, TxKind::Purchase, Node("balayette"), 1));
		CHECK(R.Status == TxStatus::InsufficientFunds && R.LedgerIndex == 0);
		CHECK(E.StateHash() == H0 && E.GetWallet().LedgerSize == 0);
		CHECK(Log.Count(GameEventType::PurchaseRefused) == 1 && Log.Events.back().Value == int64_t(TxStatus::InsufficientFunds));
		CHECK(E.MissingFor(Node("balayette"))[Currency::Credits] == 5);

		CHECK(E.Submit(Req(3, 2, TxKind::Sale, kDust, 3000)).Delta[Currency::Credits] == 30);
		CHECK(E.Submit(Req(3, 3, TxKind::Purchase, Node("balayette_large"), 1)).Status == TxStatus::Locked);
		CHECK(E.Submit(Req(3, 4, TxKind::Purchase, Node("inconnu"), 1)).Status == TxStatus::UnknownTarget);
		CHECK(E.Submit(Req(3, 5, TxKind::Purchase, Node("balayette"), 2)).Status == TxStatus::InvalidQuantity);
		R = E.Submit(Req(3, 6, TxKind::Purchase, Node("balayette"), 1, 1234));
		CHECK(R.IsAccepted() && R.Delta[Currency::Credits] == -5);
		CHECK(E.IsToolUnlocked(ToolId::HandBroom));
		CHECK(Log.Count(GameEventType::PurchaseCompleted) == 1 && Log.Count(GameEventType::ToolUnlocked) == 1);
		CHECK(Log.Events.back().Type == GameEventType::ToolUnlocked && Log.Events.back().Ref == uint64_t(ToolId::HandBroom));
		CHECK(Log.Events.back().Player == 3 && Log.Events.back().TimeMs == 1234);
		CHECK(E.Submit(Req(4, 1, TxKind::Purchase, Node("balayette"), 1)).Status == TxStatus::AlreadyOwned);
		CHECK(E.MissingFor(Node("balayette"))[Currency::Credits] == 0);

		// Modificateurs : ×2 puis ×3,333 sur la largeur de la balayette.
		CHECK(E.Submit(Req(3, 7, TxKind::Purchase, Node("balayette_large"), 1)).IsAccepted());
		CHECK(E.GetToolModifiers(ToolId::HandBroom).Width == 2000);
		CHECK(E.GetEffectiveToolSpec(ToolId::HandBroom).WidthMm == 500);
		CHECK(E.GetEffectiveToolSpec(ToolId::HandBroom).HeadSpeedMmPerS == 200);
		CHECK(E.GetWallet().Balances[Currency::Credits] == 10);

		// Coût en Dossiers Patrimoine : scans d'abord.
		CHECK(E.Submit(Req(3, 8, TxKind::Purchase, Node("archives_apollo"), 1)).Status == TxStatus::InsufficientFunds);
		CHECK(E.Submit(Req(5, 1, TxKind::Scan, 111, 1)).Delta[Currency::Heritage] == 1);
		CHECK(E.Submit(Req(6, 1, TxKind::Scan, 111, 1)).Status == TxStatus::AlreadyScanned);
		CHECK(E.Submit(Req(5, 2, TxKind::Scan, 222, 1)).IsAccepted());
		CHECK(E.Submit(Req(3, 9, TxKind::Purchase, Node("archives_apollo"), 1)).IsAccepted());
		CHECK(E.GetWallet().Balances[Currency::Heritage] == 0);
		CHECK(E.GetEffectiveToolSpec(ToolId::Toothbrush).HeadSpeedMmPerS == 200);

		E.GetMatrix(M);
		CHECK(M[0].State == MatrixNodeState::Purchased && M[2].State == MatrixNodeState::Available);
	}

	void TestScanAndCertification()
	{
		EconomyAuthority E(LoadOk(kTestBalance));
		CHECK(E.Submit(Req(1, 1, TxKind::Scan, 0, 1)).Status == TxStatus::UnknownTarget);
		E.SetHeritageObjects({ 10, 20 });
		CHECK(E.Submit(Req(1, 2, TxKind::Scan, 30, 1)).Status == TxStatus::UnknownTarget);
		CHECK(E.Submit(Req(1, 3, TxKind::Scan, 10, 2)).Status == TxStatus::InvalidQuantity);
		CHECK(E.Submit(Req(1, 4, TxKind::Scan, 10, 1)).IsAccepted());
		CHECK(E.IsObjectScanned(10) && !E.IsObjectScanned(20));

		// Certification : l'hôte seul ; 10 000 cm² (1 m²) par point, reste reporté.
		CHECK(E.Submit(Req(1, 5, TxKind::Certification, 0, 50000)).Status == TxStatus::NotAuthority);
		TxRecord R = E.CertifyCleanedArea(15000, 10);
		CHECK(R.IsAccepted() && R.Delta[Currency::Certification] == 1 && R.Request.Id.Player == kNoPlayer && R.Request.Id.Seq == 1);
		R = E.CertifyCleanedArea(5000, 20);
		CHECK(R.IsAccepted() && R.Delta[Currency::Certification] == 1 && R.Request.Id.Seq == 2);
		R = E.CertifyCleanedArea(9999, 30);
		CHECK(R.IsAccepted() && R.Delta[Currency::Certification] == 0);
		CHECK(E.CertifyCleanedArea(0, 40).Status == TxStatus::InvalidQuantity);
		CHECK(E.GetWallet().Balances[Currency::Certification] == 2);
	}

	void TestIdempotenceAndWindow()
	{
		EconomyOptions Opt;
		Opt.DedupWindow = 4;
		EconomyAuthority E(LoadOk(kTestBalance), Opt);
		EventLog Log;
		E.SetEventSink(&Log);
		const TxRecord A = E.Submit(Req(1, 1, TxKind::Sale, kDust, 1000));
		const uint64_t H = E.StateHash();
		const TxRecord B = E.Submit(Req(1, 1, TxKind::Sale, kDust, 1000));
		CHECK(SameRecord(A, B) && E.StateHash() == H && Log.Count(GameEventType::SaleCompleted) == 1);
		// Un doublon garde l'issue d'origine, même si son contenu diffère.
		CHECK(SameRecord(A, E.Submit(Req(1, 1, TxKind::Sale, kDust, 999999))));
		// Une commande refusée garde aussi son issue : réessayer demande une nouvelle séquence.
		const TxRecord Refused = E.Submit(Req(1, 2, TxKind::Purchase, Node("aspirateur_dorsal"), 1));
		CHECK(Refused.Status == TxStatus::Locked);
		CHECK(E.Submit(Req(1, 2, TxKind::Purchase, Node("balayette"), 1)).Status == TxStatus::Locked);
		CHECK(Log.Count(GameEventType::PurchaseRefused) == 1);
		// Messages en désordre : 6 avant 3, tous traités une fois.
		CHECK(E.Submit(Req(1, 6, TxKind::Sale, kDust, 1000)).IsAccepted());
		CHECK(E.Submit(Req(1, 3, TxKind::Sale, kDust, 1000)).IsAccepted());
		CHECK(E.Submit(Req(1, 3, TxKind::Sale, kDust, 1000)).LedgerIndex == 3);
		// Fenêtre de 4 : après la séquence 9, tout ce qui est <= 5 et oublié est périmé.
		CHECK(E.Submit(Req(1, 9, TxKind::Sale, kDust, 1000)).IsAccepted());
		CHECK(E.Submit(Req(1, 4, TxKind::Sale, kDust, 1000)).Status == TxStatus::StaleSequence);
		CHECK(E.Submit(Req(1, 1, TxKind::Sale, kDust, 1000)).Status == TxStatus::StaleSequence);  // oubliée, jamais rejouée
		CHECK(E.Submit(Req(1, 6, TxKind::Sale, kDust, 1000)).LedgerIndex == 2);                  // encore connue
		CHECK(E.Submit(Req(1, 7, TxKind::Sale, kDust, 1000)).IsAccepted());                       // dans la fenêtre
		CHECK(E.Submit(Req(2, 0, TxKind::Sale, kDust, 1000)).Status == TxStatus::StaleSequence);  // séquence 0
		CHECK(E.GetWallet().LedgerSize == 5 && E.GetWallet().Balances[Currency::Credits] == 50);
	}

	/** Critère du découpage : 10 000 achats depuis 8 joueurs, doublons et
	 *  désordre, 0 double dépense. Les ventes financent les achats. */
	void TestStress8Players()
	{
		const EconomyCatalog C = LoadOk(kTestBalance);
		EconomyAuthority E(C);
		Rng G{ 0x5EED };

		// Chaque joueur prépare ses commandes (séquences 1..n), puis le réseau
		// les livre en désordre, avec 30 % de doublons (renvois).
		std::vector<TxRequest> Sent;
		uint32_t Seq[9] = {};
		uint32_t Purchases = 0;
		while (Purchases < 10000)
		{
			const PlayerId P = 1 + G.Below(8);
			const bool bSale = G.Below(4) == 0;
			const uint32_t Target = bSale ? kDust : C.Nodes[G.Below(uint32_t(C.Nodes.size()))].Id;
			Sent.push_back(Req(P, ++Seq[P], bSale ? TxKind::Sale : TxKind::Purchase, Target, bSale ? int64_t(1 + G.Below(400000)) : 1));
			if (!bSale) ++Purchases;
		}
		std::vector<TxRequest> Wire = Sent;
		for (size_t I = 0; I < Sent.size(); ++I)
		{
			if (G.Below(10) < 3) Wire.push_back(Sent[I]);
		}
		for (size_t I = Wire.size(); I > 1; --I) std::swap(Wire[I - 1], Wire[G.Below(uint32_t(I))]);

		std::map<uint64_t, TxRecord> FirstOutcome;
		std::map<uint32_t, int> AcceptedPerNode;
		bool bNeverNegative = true, bDuplicatesStable = true;
		for (const TxRequest& R : Wire)
		{
			const TxRecord Out = E.Submit(R);
			auto It = FirstOutcome.find(R.Id.Key());
			if (It == FirstOutcome.end())
			{
				FirstOutcome[R.Id.Key()] = Out;
				if (Out.IsAccepted() && R.Kind == TxKind::Purchase) ++AcceptedPerNode[R.Target];
			}
			else if (!SameRecord(It->second, Out))
			{
				bDuplicatesStable = false;
			}
			for (Amount A : E.GetWallet().Balances.Values) bNeverNegative = bNeverNegative && A >= 0;
		}
		CHECK(bDuplicatesStable);
		CHECK(bNeverNegative);
		CHECK(FirstOutcome.size() == Sent.size());
		bool bAtMostOnce = true;
		for (const auto& N : AcceptedPerNode) bAtMostOnce = bAtMostOnce && N.second == 1;
		CHECK(bAtMostOnce);

		// Le registre explique tout le portefeuille, et la dépense est exactement
		// la somme des coûts des nœuds achetés.
		CurrencyAmounts Sum;
		Amount Spent = 0, Earned = 0;
		for (const TxRecord& R : E.GetLedger())
		{
			for (int K = 0; K < kNumCurrencies; ++K) Sum.Values[K] += R.Delta.Values[K];
			if (R.Request.Kind == TxKind::Purchase) Spent -= R.Delta[Currency::Credits];
			if (R.Request.Kind == TxKind::Sale) Earned += R.Delta[Currency::Credits];
		}
		Amount OwnedCost = 0;
		for (const MatrixNodeDef& N : C.Nodes)
		{
			if (E.IsNodePurchased(N.Id)) OwnedCost += N.Cost[Currency::Credits];
		}
		CHECK(Spent == OwnedCost);
		CHECK(Sum[Currency::Credits] == E.GetWallet().Balances[Currency::Credits]);
		CHECK(Earned - Spent == E.GetWallet().Balances[Currency::Credits]);

		// Rejouer le registre redonne le même état.
		EconomyAuthority Replayed(C);
		std::string Err;
		CHECK(EconomyAuthority::ReplayLedger(C, E.GetLedger(), Replayed, Err));
		CHECK(Replayed.StateHash() == E.StateHash());
		std::printf("  stress : %zu commandes livrées (%zu distinctes), %zu au registre, %zu nœuds achetés\n",
			Wire.size(), Sent.size(), E.GetLedger().size(), AcceptedPerNode.size());
	}

	void TestMirrorAndReplay()
	{
		const EconomyCatalog C = LoadOk(kTestBalance);
		EconomyAuthority Host(C);
		EconomyOptions MirrorOpt;
		MirrorOpt.bIsAuthority = false;
		EconomyAuthority Mirror(C, MirrorOpt);
		CHECK(Mirror.Submit(Req(1, 1, TxKind::Sale, kDust, 100)).Status == TxStatus::NotAuthority);

		Rng G{ 99 };
		uint32_t Seq = 0;
		for (int I = 0; I < 2000; ++I)
		{
			const uint32_t K = G.Below(10);
			TxRecord R;
			if (K < 5) R = Host.Submit(Req(1 + G.Below(4), ++Seq, TxKind::Sale, kDust, 1 + G.Below(100000)));
			else if (K < 8) R = Host.Submit(Req(1 + G.Below(4), ++Seq, TxKind::Purchase, C.Nodes[G.Below(uint32_t(C.Nodes.size()))].Id, 1));
			else if (K < 9) R = Host.CertifyCleanedArea(1 + G.Below(40000), I);
			else R = Host.Submit(Req(1 + G.Below(4), ++Seq, TxKind::Scan, 1 + G.Below(20), 1));
			if (R.IsAccepted()) CHECK(Mirror.ApplyReplicated(R));
		}
		CHECK(Mirror.StateHash() == Host.StateHash());
		CHECK(Mirror.GetToolModifiers(ToolId::BackpackVacuum).HeadSpeed == Host.GetToolModifiers(ToolId::BackpackVacuum).HeadSpeed);
		CHECK(Host.IsMachineUnlocked(MachineId::RideOnScrubber) == Mirror.IsMachineUnlocked(MachineId::RideOnScrubber));

		// Hors d'ordre, déjà appliqué ou faussé : refusé sans rien changer.
		const uint64_t H = Mirror.StateHash();
		TxRecord Next = Host.Submit(Req(1, ++Seq, TxKind::Sale, kDust, 5000));
		TxRecord Gap = Next;
		Gap.LedgerIndex += 1;
		CHECK(!Mirror.ApplyReplicated(Gap));
		TxRecord Forged = Next;
		Forged.Delta[Currency::Credits] += 1;
		CHECK(!Mirror.ApplyReplicated(Forged));
		CHECK(!Mirror.ApplyReplicated(Host.GetLedger()[0]));
		CHECK(Mirror.StateHash() == H);
		CHECK(Mirror.ApplyReplicated(Next) && Mirror.StateHash() == Host.StateHash());

		// Un registre rejoué avec un autre catalogue (prix changé) diverge.
		const EconomyCatalog Other = LoadOk(Patch(kTestBalance, "\"price_credits_per_kg\": 10", "\"price_credits_per_kg\": 11"));
		EconomyAuthority Replayed(Other);
		std::string Err;
		CHECK(!EconomyAuthority::ReplayLedger(Other, Host.GetLedger(), Replayed, Err) && !Err.empty());
	}

	void TestModifierOrder()
	{
		// Les deux ordres d'achat donnent les mêmes multiplicateurs (2000 × 3333).
		const EconomyCatalog C = LoadOk(kTestBalance);
		EconomyAuthority A(C), B(C);
		A.Submit(Req(1, 1, TxKind::Sale, kDust, 10000));
		B.Submit(Req(1, 1, TxKind::Sale, kDust, 10000));
		A.Submit(Req(1, 2, TxKind::Purchase, Node("balayette"), 1));
		B.Submit(Req(1, 2, TxKind::Purchase, Node("balayette"), 1));
		A.Submit(Req(1, 3, TxKind::Purchase, Node("balayette_large"), 1));
		A.Submit(Req(1, 4, TxKind::Purchase, Node("balayette_rapide"), 1));
		B.Submit(Req(1, 3, TxKind::Purchase, Node("balayette_rapide"), 1));
		B.Submit(Req(1, 4, TxKind::Purchase, Node("balayette_large"), 1));
		CHECK(A.GetToolModifiers(ToolId::HandBroom).Width == 6666);
		CHECK(B.GetToolModifiers(ToolId::HandBroom).Width == 6666);
		CHECK(A.GetEffectiveToolSpec(ToolId::HandBroom).WidthMm == 1666);
	}

	/** Équipement du joueur (15 décembre 2026) : effets « joueur » composés et plafonnés, fonctions débloquées. */
	void TestPlayerGear()
	{
		const std::string Anchor = "    { \"key\": \"turbine_aspirateur\"";
		const std::string Gear =
			"    { \"key\": \"semelles\", \"cost\": { \"credits\": 4 }, \"requires\": [], \"effects\": [ { \"kind\": \"player_modifier\", \"stat\": \"move_speed\", \"factor_permil\": 1200 } ] },\n"
			"    { \"key\": \"bottes\", \"cost\": { \"credits\": 4 }, \"requires\": [\"semelles\"], \"effects\": [ { \"kind\": \"player_modifier\", \"stat\": \"move_speed\", \"factor_permil\": 1200 } ] },\n"
			"    { \"key\": \"ressorts\", \"cost\": { \"credits\": 4 }, \"requires\": [], \"effects\": [ { \"kind\": \"player_modifier\", \"stat\": \"jump_height\", \"factor_permil\": 1500 } ] },\n"
			"    { \"key\": \"lampe\", \"cost\": { \"credits\": 4 }, \"requires\": [], \"effects\": [ { \"kind\": \"unlock_feature\", \"feature\": \"lampe_frontale\" } ] },\n";
		const std::string T = Patch(kTestBalance, Anchor, Gear + Anchor);
		const EconomyCatalog C = LoadOk(T);
		CHECK(C.Nodes.size() == 13);
		CHECK(C.Fingerprint != LoadOk(kTestBalance).Fingerprint);
		EconomyAuthority E(C);
		CHECK(E.GetPlayerModifiers().MoveSpeed == 1000 && E.GetPlayerModifiers().JumpHeight == 1000);
		CHECK(E.GetPlayerModifiers().DepotReach == 1000);
		CHECK(!E.IsFeatureUnlocked(FeatureId::HeadLamp));
		CHECK(E.Submit(Req(1, 1, TxKind::Sale, kDust, 10000)).IsAccepted());
		CHECK(E.Submit(Req(1, 2, TxKind::Purchase, Node("semelles"), 1)).IsAccepted());
		CHECK(E.GetPlayerModifiers().MoveSpeed == 1200);
		CHECK(E.Submit(Req(1, 3, TxKind::Purchase, Node("bottes"), 1)).IsAccepted());
		CHECK(E.GetPlayerModifiers().MoveSpeed == 1440);
		CHECK(E.Submit(Req(1, 4, TxKind::Purchase, Node("ressorts"), 1)).IsAccepted());
		CHECK(E.GetPlayerModifiers().JumpHeight == 1500);
		CHECK(E.Submit(Req(1, 5, TxKind::Purchase, Node("lampe"), 1)).IsAccepted());
		CHECK(E.IsFeatureUnlocked(FeatureId::HeadLamp) && !E.IsFeatureUnlocked(FeatureId::ShockAbsorbers));
		// Les effets « joueur » ne touchent pas les outils.
		CHECK(E.GetToolModifiers(ToolId::HandBroom).Width == 1000);

		// Le miroir rejoue le journal et retrouve le même équipement.
		EconomyAuthority M(C);
		for (const TxRecord& R : E.GetLedger()) CHECK(M.ApplyReplicated(R));
		CHECK(M.GetPlayerModifiers().MoveSpeed == 1440 && M.IsFeatureUnlocked(FeatureId::HeadLamp));
		CHECK(M.StateHash() == E.StateHash());

		// Plafonds (GDD §3.4.4) et fonctions en double : fichier refusé.
		CHECK(LoadFails(Patch(T, "\"factor_permil\": 1200 } ] },\n    { \"key\": \"ressorts\"", "\"factor_permil\": 1300 } ] },\n    { \"key\": \"ressorts\""), "plafond"));
		CHECK(LoadFails(Patch(T, "\"factor_permil\": 1500 } ] },\n    { \"key\": \"lampe\"", "\"factor_permil\": 1700 } ] },\n    { \"key\": \"lampe\""), "plafond"));
		CHECK(LoadFails(Patch(T, "\"feature\": \"lampe_frontale\" } ] },", "\"feature\": \"lampe_frontale\" }, { \"kind\": \"unlock_feature\", \"feature\": \"lampe_frontale\" } ] },"), "déjà débloquée"));
		CHECK(LoadFails(Patch(T, "\"stat\": \"jump_height\"", "\"stat\": \"vol\""), "caractéristique"));
		CHECK(LoadFails(Patch(T, "\"feature\": \"lampe_frontale\"", "\"feature\": \"teleporteur\""), "fonction"));
		CHECK(LoadFails(Patch(T, "\"factor_permil\": 1500", "\"factor_permil\": 900"), "hors bornes"));
	}

	void TestSaveLoad()
	{
		const EconomyCatalog C = LoadOk(kTestBalance);
		EconomyAuthority E(C);
		Rng G{ 2026 };
		uint32_t Seq = 0;
		for (int I = 0; I < 3000; ++I)
		{
			const uint32_t K = G.Below(6);
			if (K < 3) E.Submit(Req(1 + G.Below(8), ++Seq, TxKind::Sale, kDust, 1 + G.Below(300000)));
			else if (K < 5) E.Submit(Req(1 + G.Below(8), ++Seq, TxKind::Purchase, C.Nodes[G.Below(uint32_t(C.Nodes.size()))].Id, 1));
			else E.CertifyCleanedArea(1 + G.Below(100000), I);
		}
		const std::vector<uint8_t> Bytes = E.Save();
		EconomyAuthority L(C);
		const LoadReport Rep = L.Load(Bytes);
		CHECK(Rep.bOk && !Rep.bCatalogChanged);
		CHECK(L.StateHash() == E.StateHash() && Rep.SavedStateHash == E.StateHash());
		CHECK(L.Save() == Bytes);  // à l'octet près
		CHECK(L.GetToolModifiers(ToolId::HandBroom).Width == E.GetToolModifiers(ToolId::HandBroom).Width);

		// L'idempotence survit au chargement : un renvoi ne dépense pas deux fois.
		const TxRecord& Last = E.GetLedger().back();
		CHECK(SameRecord(L.Submit(Last.Request), Last));
		CHECK(L.StateHash() == E.StateHash());
		// La séquence de l'hôte aussi.
		CHECK(L.CertifyCleanedArea(10000, 0).IsAccepted() && E.CertifyCleanedArea(10000, 0).IsAccepted());
		CHECK(L.StateHash() == E.StateHash());

		// Fichier abîmé ou tronqué : refus, état inchangé.
		const uint64_t Before = L.StateHash();
		std::vector<uint8_t> Bad = Bytes;
		Bad[Bad.size() / 2] ^= 0x10;
		CHECK(!L.Load(Bad).bOk && L.StateHash() == Before);
		std::vector<uint8_t> Short(Bytes.begin(), Bytes.begin() + 40);
		CHECK(!L.Load(Short).bOk && L.StateHash() == Before);
		CHECK(!L.Load({}).bOk);

		// Rééquilibrage : facteur changé dans Data/Balance/. Les soldes restent,
		// les effets des nœuds achetés suivent le nouveau catalogue.
		const EconomyCatalog C2 = LoadOk(Patch(kTestBalance, "\"factor_permil\": 2000", "\"factor_permil\": 2500"));
		EconomyAuthority R(C2);
		const LoadReport Rep2 = R.Load(Bytes);
		CHECK(Rep2.bOk && Rep2.bCatalogChanged);
		CHECK(R.GetWallet().Balances[Currency::Credits] == E.GetWallet().Balances[Currency::Credits]);
		CHECK(E.IsNodePurchased(Node("balayette_large")) && E.IsNodePurchased(Node("balayette_rapide")));
		CHECK(E.GetToolModifiers(ToolId::HandBroom).Width == 6666);  // 2000 × 3333
		CHECK(R.GetToolModifiers(ToolId::HandBroom).Width == 8332);  // 2500 × 3333
		// Un nœud acheté qui disparaît du catalogue fait échouer le chargement.
		const EconomyCatalog C3 = LoadOk(Patch(Patch(kTestBalance, "\"key\": \"balayette_large\"", "\"key\": \"balayette_xl\""),
			"\"factor_permil\": 2000", "\"factor_permil\": 2001"));
		EconomyAuthority S(C3);
		const LoadReport Rep3 = S.Load(Bytes);
		CHECK(!Rep3.bOk && Rep3.Error.find("absent du catalogue") != std::string::npos);
	}

	/** Scénario de référence : son empreinte doit être identique sur tous les
	 *  compilateurs (g++, clang, MSVC). */
	uint64_t ReferenceScenario()
	{
		const EconomyCatalog C = LoadOk(kTestBalance);
		EconomyAuthority E(C);
		E.SetHeritageObjects({ KeyToId("etage_descente"), KeyToId("drapeau") });
		Rng G{ 0xA11011 };
		uint32_t Seq[5] = {};
		for (int I = 0; I < 5000; ++I)
		{
			const PlayerId P = 1 + G.Below(4);
			const uint32_t K = G.Below(20);
			if (K < 9) E.Submit(Req(P, ++Seq[P], TxKind::Sale, kDust, 1 + G.Below(250000), I * 100));
			else if (K < 16) E.Submit(Req(P, ++Seq[P], TxKind::Purchase, C.Nodes[G.Below(uint32_t(C.Nodes.size()))].Id, 1, I * 100));
			else if (K < 19) E.CertifyCleanedArea(1 + G.Below(60000), I * 100);
			else E.Submit(Req(P, ++Seq[P], TxKind::Scan, G.Below(2) ? KeyToId("drapeau") : KeyToId("etage_descente"), 1, I * 100));
		}
		uint64_t H = E.StateHash();
		const std::vector<uint8_t> Bytes = E.Save();
		H = HashBytes(Bytes.data(), Bytes.size(), H);
		CHECK(E.IsMachineUnlocked(MachineId::RideOnScrubber));
		return H;
	}
}

int main()
{
	TestJson();
	TestCatalog();
	TestSalesAndCarry();
	TestPurchases();
	TestScanAndCertification();
	TestIdempotenceAndWindow();
	TestStress8Players();
	TestMirrorAndReplay();
	TestModifierOrder();
	TestPlayerGear();
	TestSaveLoad();
	const uint64_t H = ReferenceScenario();
	std::printf("empreinte économie %016" PRIx64 "\n", H);
	CHECK(H == kReferenceHash);
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
