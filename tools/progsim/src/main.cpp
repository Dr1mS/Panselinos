// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
//
//   progsim                      étude complète, résumé dans la console
//   progsim --verifier           idem, code de sortie 1 si un critère n'est pas tenu
//   progsim --ecrire             réécrit docs/equilibrage/ere0.md et ere0_reference.csv
//   progsim --a-jour             code 1 si le rapport du dépôt n'est plus celui des données
//   progsim --partie <scénario> <graine>   déroulé d'une partie
//   progsim --economie e04       parties jouées avec le cœur de E0-4 (binaire progsim_e04)
//   progsim --comparer-economies code 1 si le bouchon et le cœur de E0-4 jouent différemment
//   --sans-fusee                 vente au dépôt, comme avant le hub (comparaison)
//   PROGSIM_COURBE=1 progsim --partie ...   ajoute la courbe (surface, Crédits, silo) toutes les 2 min
//   --equilibrage <json>  --profils <json>  --fusees <json>  --racine <dossier du dépôt>
#include "PsReport.h"
#include "PsJson.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#ifndef PAN_REPO_ROOT
#define PAN_REPO_ROOT "."
#endif

using namespace Pan::ProgSim;

namespace
{
	bool WriteFile(const std::string& Path, const std::string& Text)
	{
		std::ofstream F(Path, std::ios::binary);
		if (!F)
			return false;
		F << Text;
		return bool(F);
	}
}

int main(int Argc, char** Argv)
{
	std::string Root = PAN_REPO_ROOT;
	std::string BalanceRel = "PanselinosPOC/Data/Balance/ere0.json";
	std::string ConfigRel = "tools/progsim/profils.json";
	std::string LaunchRel = "PanselinosPOC/Data/Launch/ere0.json";
	bool bNoRocket = false;
	bool bCheck = false, bWrite = false, bUpToDate = false, bCompare = false;
	EconomyBackend Backend = EconomyBackend::Stub;
	std::string OneScenario;
	int OneSeed = 1;
	for (int I = 1; I < Argc; ++I)
	{
		std::string A = Argv[I];
		auto Next = [&]() -> std::string {
			if (I + 1 >= Argc)
			{
				std::fprintf(stderr, "argument manquant après %s\n", A.c_str());
				std::exit(2);
			}
			return Argv[++I];
		};
		if (A == "--verifier") bCheck = true;
		else if (A == "--ecrire") bWrite = true;
		else if (A == "--a-jour") bUpToDate = true;
		else if (A == "--comparer-economies") bCompare = true;
		else if (A == "--economie")
		{
			std::string B = Next();
			if (B == "e04") Backend = EconomyBackend::E04;
			else if (B != "bouchon")
			{
				std::fprintf(stderr, "économie inconnue : %s (bouchon ou e04)\n", B.c_str());
				return 2;
			}
		}
		else if (A == "--equilibrage") BalanceRel = Next();
		else if (A == "--profils") ConfigRel = Next();
		else if (A == "--fusees") LaunchRel = Next();
		else if (A == "--sans-fusee") bNoRocket = true;
		else if (A == "--racine") Root = Next();
		else if (A == "--partie")
		{
			OneScenario = Next();
			OneSeed = std::atoi(Next().c_str());
		}
		else
		{
			std::fprintf(stderr, "option inconnue : %s (voir l'en-tête de tools/progsim/src/main.cpp)\n", A.c_str());
			return 2;
		}
	}
	auto Abs = [&](const std::string& Rel) { return (!Rel.empty() && (Rel[0] == '/' || (Rel.size() > 1 && Rel[1] == ':'))) ? Rel : Root + "/" + Rel; };

	Balance Bal;
	SimConfig Cfg;
	std::string Err;
	if (!LoadBalance(Abs(BalanceRel), Bal, Err) || !LoadSimConfig(Abs(ConfigRel), Cfg, Err)
		|| (!bNoRocket && !LoadLaunchConfig(Abs(LaunchRel), Cfg, Err)))
	{
		std::fprintf(stderr, "ERREUR %s\n", Err.c_str());
		return 2;
	}

	if ((Backend == EconomyBackend::E04 || bCompare) && !HasE04Economy())
	{
		std::fprintf(stderr, "ce binaire ne contient pas le cœur de E0-4 : utiliser progsim_e04 (compilé quand Private/Economy/ existe)\n");
		return 2;
	}
	Cfg.Economy = Backend;

	if (bCompare)
	{
		Cfg.Economy = EconomyBackend::Stub;
		Study A = RunStudy(Bal, Cfg);
		Cfg.Economy = EconomyBackend::E04;
		Study B = RunStudy(Bal, Cfg);
		bool bSame = A.Hash == B.Hash;
		std::printf("%s bouchon %016llx, cœur de E0-4 %016llx\n", bSame ? "OK    " : "ECHEC ", static_cast<unsigned long long>(A.Hash), static_cast<unsigned long long>(B.Hash));
		return bSame ? 0 : 1;
	}

	if (!OneScenario.empty())
	{
		const Scenario* S = Cfg.FindScenario(OneScenario);
		if (!S)
		{
			std::fprintf(stderr, "scénario inconnu : %s\n", OneScenario.c_str());
			return 2;
		}
		std::vector<const BotProfile*> Players;
		for (const std::string& P : S->Profiles)
			Players.push_back(Cfg.FindProfile(P));
		auto T0 = std::chrono::steady_clock::now();
		RunResult R = RunOnce(Bal, Cfg, Players, uint64_t(OneSeed));
		auto Ms = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count();
		std::printf("%s, %s", S->Label.c_str(), DescribeRun(Bal, R).c_str());
		std::printf("simulée en %.1f ms, empreinte %016llx\n", double(Ms) / 1000.0, static_cast<unsigned long long>(R.Hash));
		return 0;
	}

	auto T0 = std::chrono::steady_clock::now();
	Study St = RunStudy(Bal, Cfg);
	auto Us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count();
	size_t Runs = 0;
	for (const ScenarioResult& S : St.Scenarios)
		Runs += S.Runs.size();
	std::printf("%zu parties simulées en %.0f ms ; empreinte de l'étude %016llx\n", Runs, double(Us) / 1000.0, static_cast<unsigned long long>(St.Hash));
	for (const Criterion& C : St.Criteria)
		std::printf("%-6s %s : %s (seuil : %s)\n", C.bOk ? "OK" : "ECHEC", C.Label.c_str(), C.Measured.c_str(), C.Threshold.c_str());

	std::string Report = MakeReport(Bal, Cfg, St, BalanceRel, ConfigRel, bNoRocket ? std::string() : LaunchRel);
	std::string Csv = MakeReferenceCsv(St);
	const std::string ReportPath = Abs("docs/equilibrage/ere0.md");
	const std::string CsvPath = Abs("docs/equilibrage/ere0_reference.csv");
	if (bWrite)
	{
		if (!WriteFile(ReportPath, Report) || !WriteFile(CsvPath, Csv))
		{
			std::fprintf(stderr, "ERREUR écriture de %s\n", ReportPath.c_str());
			return 2;
		}
		std::printf("rapport écrit : %s\n", ReportPath.c_str());
	}
	int Code = 0;
	if (bUpToDate)
	{
		std::string Old, OldCsv;
		if (!ReadTextFile(ReportPath, Old) || Old != Report || !ReadTextFile(CsvPath, OldCsv) || OldCsv != Csv)
		{
			std::printf("ECHEC docs/equilibrage/ere0.md n'est plus à jour : lancer python3 -I tools/progsim/regenerer_rapport.py\n");
			Code = 1;
		}
		else
			std::printf("OK     rapport à jour\n");
	}
	if (bCheck && !St.AllOk())
		Code = 1;
	return Code;
}
