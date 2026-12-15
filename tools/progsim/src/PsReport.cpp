// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#include "PsReport.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace Pan::ProgSim
{
	namespace
	{
		constexpr int64_t kMinuteMs = 60000;

		std::string Fmt(const char* F, double V)
		{
			char Buf[64];
			std::snprintf(Buf, sizeof(Buf), F, V);
			return Buf;
		}

		/** Nombre entier avec espaces de milliers (à la française). */
		std::string Thousands(int64_t V)
		{
			std::string S = std::to_string(V < 0 ? -V : V);
			std::string Out;
			int N = 0;
			for (size_t I = S.size(); I-- > 0;)
			{
				Out.insert(Out.begin(), S[I]);
				if (++N % 3 == 0 && I > 0)
					Out.insert(0, "\xC2\xA0"); // espace insécable
			}
			return V < 0 ? "-" + Out : Out;
		}

		std::string M2(int64_t Cm2) { return Thousands(Cm2 / 10000) + " m²"; }
		std::string M2PerS(int64_t Mm2PerS) { return Fmt("%.2f", double(Mm2PerS) / 1e6) + " m²/s"; }
		std::string Permil(C::Permil P) { return "×" + Fmt("%.2f", double(P) / 1000.0); }

		std::string StatText(const Stat& S)
		{
			if (!S.bAllReached)
				return "pas toujours atteint";
			return FormatMinutes(S.Median) + " (" + FormatMinutes(S.Min) + " à " + FormatMinutes(S.Max) + ")";
		}

		std::string CostText(const C::CurrencyAmounts& Cost)
		{
			std::string S;
			auto Add = [&](int64_t V, const char* Unit) {
				if (V == 0)
					return;
				if (!S.empty())
					S += " + ";
				S += Thousands(V) + " " + Unit;
			};
			Add(Cost[C::Currency::Credits], "CA");
			Add(Cost[C::Currency::Certification], "PC");
			Add(Cost[C::Currency::Heritage], "DP");
			return S.empty() ? "gratuit" : S;
		}

		std::string ToolName(C::ToolId T)
		{
			switch (T)
			{
			case C::ToolId::Toothbrush: return "brosse à dents";
			case C::ToolId::HandBroom: return "balayette";
			case C::ToolId::PushBroom: return "balai-brosse";
			case C::ToolId::BackpackVacuum: return "aspirateur dorsal";
			default: return "?";
			}
		}

		std::string EffectText(const MatrixNodeBalance& N)
		{
			std::string S;
			for (const C::MatrixEffect& E : N.Effects)
			{
				if (!S.empty())
					S += " ; ";
				if (E.Kind == C::MatrixEffectKind::UnlockTool)
					S += "débloque " + ToolName(E.Tool);
				else if (E.Kind == C::MatrixEffectKind::UnlockMachine && E.Machine == C::MachineId::RideOnScrubber)
					S += "débloque l'autolaveuse (fin de la slice)";
				else if (E.Kind == C::MatrixEffectKind::UnlockMachine)
					S += std::string("débloque la fusée ") + C::MachineKey(E.Machine) + " (hub)";
				else
				{
					const char* Stat = E.Stat == C::ToolStat::Width ? "largeur" : E.Stat == C::ToolStat::HeadSpeed ? "vitesse de tête" : "réserve";
					S += ToolName(E.Tool) + " : " + Stat + " " + Permil(E.Factor);
				}
			}
			return S;
		}

		template <typename F>
		Stat StatOf(const ScenarioResult& S, F Get)
		{
			std::vector<int64_t> V;
			for (const RunResult& R : S.Runs)
				V.push_back(Get(R));
			return ComputeStat(V);
		}

		int64_t WalkPermil(const RunResult& R)
		{
			return R.ActiveMs > 0 ? R.WalkMs * 1000 / R.ActiveMs : 0;
		}
	}

	std::string DescribeRun(const Balance& Bal, const RunResult& R)
	{
		std::ostringstream O;
		O << "graine " << R.Seed << " : premier m² " << FormatMinutes(R.FirstM2Ms) << ", parking " << FormatMinutes(R.ParkingMs)
		  << ", autolaveuse " << FormatMinutes(R.FinalMs) << ", plus long intervalle " << FormatMinutes(R.MaxGapMs) << "\n";
		if (R.FirstPaidMs >= 0 || R.RocketsLaunched > 0)
			O << "  hub : premier vidage " << FormatMinutes(R.FirstDepositMs) << ", premiers Crédits " << FormatMinutes(R.FirstPaidMs) << ", " << R.RocketsLaunched
			  << " fusées, silo engorgé " << FormatMinutes(R.BacklogMs) << " au total, silo au plus " << R.MaxSiloG / 1000 << " kg, plus long intervalle entre deux paiements "
			  << FormatMinutes(R.MaxPayGapMs) << ", pas encore payé à la fin " << R.SiloAtEndG / 1000 << " kg\n";
		if (std::getenv("PROGSIM_COURBE"))
			for (const Sample& S : R.Samples)
				if ((S.TimeMs / kMinuteMs) % 2 == 0)
					O << "    min " << S.TimeMs / kMinuteMs << " : " << S.TeamCm2 / 10000 << " m², " << S.Credits << " CA, nominal " << S.NominalTeamMm2PerS / 1000 << " mm²/ms, silo " << S.SiloG / 1000 << " kg\n";
		for (const UnlockEvent& U : R.Unlocks)
			O << "  " << FormatMinutes(U.TimeMs) << "  " << Bal.Matrix[size_t(U.NodeIndex)].Key << " (joueur " << U.Buyer << ")\n";
		return O.str();
	}

	std::string MakeReport(const Balance& Bal, const SimConfig& Cfg, const Study& St, const std::string& BalancePath, const std::string& ConfigPath, const std::string& LaunchPath)
	{
		std::ostringstream O;
		char HashBuf[32];
		std::snprintf(HashBuf, sizeof(HashBuf), "%016llx", static_cast<unsigned long long>(St.Hash));

		O << "# Équilibrage de l'ère 0 : rapport du simulateur\n\n";
		O << "*Fichier généré par `tools/progsim` (lot E0-5). Ne pas le modifier à la main : changer `" << BalancePath << "` ou `" << ConfigPath
		  << "`, puis lancer `python3 -I tools/progsim/regenerer_rapport.py`. Les choix et leurs raisons sont dans [README.md](README.md).*\n\n";
		O << "- Données : `" << BalancePath << "` ; bots et scénarios : `" << ConfigPath << "`"
		  << (Cfg.bRockets ? " ; fusées (lot E0-16) : `" + LaunchPath + "`" : std::string(" ; vente au dépôt, sans fusée")) << ".\n";
		O << "- " << Cfg.World.Seeds << " parties par scénario (graines 1 à " << Cfg.World.Seeds << "), pas de " << Cfg.World.StepMs
		  << " ms, entiers seulement. Empreinte de l'étude : `" << HashBuf << "` (identique sur toute machine pour les mêmes données).\n";
		O << "- Durées : médiane, puis plus courte et plus longue des " << Cfg.World.Seeds << " parties.\n\n";

		O << "## Verdict\n\n";
		O << (St.AllOk() ? "**Tous les critères du lot sont tenus.**" : "**Des critères ne sont pas tenus** : voir les lignes marquées ÉCHEC.") << "\n\n";
		O << "| Critère | Seuil | Mesure | |\n|---|---|---|---|\n";
		for (const Criterion& C : St.Criteria)
			O << "| " << C.Label << " | " << C.Threshold << " | " << C.Measured << " | " << (C.bOk ? "OK" : "**ÉCHEC**") << " |\n";
		O << "\n";

		O << "## Tous les scénarios\n\n";
		O << "Les scénarios à 1, 2 et 8 joueurs sont rapportés sans seuil (découpage). « Marche » : part du temps actif passée à marcher entre le front et le dépôt (seuil du document de gameplay : moins de 20 %).\n\n";
		O << "| Scénario | Premier m² | Parking 10³ m² | Autolaveuse | Plus long intervalle (pire) | Marche | Débit nominal final | Surface à la fin |\n|---|---|---|---|---|---|---|---|\n";
		for (const ScenarioResult& S : St.Scenarios)
		{
			Stat First = StatOf(S, [](const RunResult& R) { return R.FirstM2Ms; });
			Stat Park = StatOf(S, [](const RunResult& R) { return R.ParkingMs; });
			Stat Fin = StatOf(S, [](const RunResult& R) { return R.FinalMs; });
			Stat Gap = StatOf(S, [](const RunResult& R) { return R.MaxGapMs; });
			Stat Walk = StatOf(S, [](const RunResult& R) { return WalkPermil(R); });
			Stat Nom = StatOf(S, [](const RunResult& R) { return R.NominalTeamMm2PerSAtEnd; });
			Stat Area = StatOf(S, [](const RunResult& R) { return R.TeamCm2; });
			O << "| " << S.Scen->Label << " | " << StatText(First) << " | " << StatText(Park) << " | " << StatText(Fin) << " | " << FormatMinutes(Gap.Max)
			  << " | " << Fmt("%.0f", double(Walk.Median) / 10.0) << " % | " << M2PerS(Nom.Median) << " | " << M2(Area.Median) << " |\n";
		}
		O << "\n";

		if (Cfg.bRockets)
		{
			const Pan::Launch::LaunchBalance& L = Cfg.Launch;
			O << "## Hub : fusées et silo\n\n";
			O << "Depuis le 15 décembre 2026 (décision d'Adrien), vider au dépôt ne vend plus : la poussière va au silo, une fusée part quand elle est pleine et l'équipe est payée à son arrivée sur Terre. "
			  << "Le simulateur joue le vrai pas de tir du lot E0-16 et le vrai dépôt du lot E0-3 en mode silo, avec `" << LaunchPath << "` : cycle de "
			  << Fmt("%.0f", double(L.MinCycleMs()) / 1000.0) << " s au plus court (préparation " << Fmt("%.0f", double(L.PrepareMs) / 1000.0) << " s, remplissage " << Fmt("%.0f", double(L.FillMinMs) / 1000.0)
			  << " s, compte à rebours " << Fmt("%.0f", double(L.CountdownMs) / 1000.0) << " s), vol de " << Fmt("%.0f", double(L.FlightMs) / 1000.0) << " s.\n\n";
			O << "| Fusée | Charge | Valeur | Débit maximal du pas de tir | Nœud de la Matrice |\n|---|---|---|---|---|\n";
			for (const Pan::Launch::RocketDef& R : L.Rockets)
			{
				std::string Node = "au départ";
				for (const MatrixNodeBalance& N : Bal.Matrix)
					for (const C::MatrixEffect& E : N.Effects)
						if (E.Kind == C::MatrixEffectKind::UnlockMachine && E.Machine == R.Machine && R.Machine != C::MachineId::None)
							Node = "`" + N.Key + "`, " + CostText(N.Cost);
				O << "| `" << R.Key << "` | " << Thousands(R.PayloadG) << " g | " << Fmt("%.0f", double(R.PayloadG * Bal.RawDustPriceCreditsPerKg) / 1000.0) << " CA | "
				  << Fmt("%.0f", double(L.MaxThroughputGPerHour(R)) / 3600.0) << " g/s | " << Node << " |\n";
			}
			O << "\nFusée en service : la plus grosse débloquée que le silo remplit déjà, sinon le Colis. « Silo engorgé » : au moins " << L.BacklogRockets
			  << " fois la plus grosse fusée débloquée en attente (P.É.N.É.L.O.P.E. invite alors à acheter la suivante, et les bots le font). "
			  << "Un bot dont l'achat voulu vient d'être payé rentre au QG s'il a rempli la moitié de sa réserve (Proposition).\n\n";
			O << "| Scénario | Premier vidage | Premiers Crédits | Fusées par minute | Silo engorgé (total) | Silo au plus haut | Plus long intervalle entre deux paiements (pire) | Pas encore payé à la fin |\n|---|---|---|---|---|---|---|---|\n";
			for (const ScenarioResult& S : St.Scenarios)
			{
				Stat Dep = StatOf(S, [](const RunResult& R) { return R.FirstDepositMs; });
				Stat Paid = StatOf(S, [](const RunResult& R) { return R.FirstPaidMs; });
				Stat Rate = StatOf(S, [](const RunResult& R) { return R.FirstDepositMs >= 0 && R.EndMs > R.FirstDepositMs ? R.RocketsLaunched * 60000 * 10 / (R.EndMs - R.FirstDepositMs) : 0; });
				Stat Back = StatOf(S, [](const RunResult& R) { return R.BacklogMs; });
				Stat Max = StatOf(S, [](const RunResult& R) { return R.MaxSiloG; });
				Stat Gap = StatOf(S, [](const RunResult& R) { return R.MaxPayGapMs; });
				Stat End = StatOf(S, [](const RunResult& R) { return R.SiloAtEndG; });
				O << "| " << S.Scen->Label << " | " << StatText(Dep) << " | " << StatText(Paid) << " | " << Fmt("%.1f", double(Rate.Median) / 10.0) << " | " << FormatMinutes(Back.Median)
				  << " | " << Thousands(Max.Median / 1000) << " kg | " << FormatMinutes(Gap.Max) << " | " << Thousands(End.Median / 1000) << " kg |\n";
			}
			O << "\nMédianes des " << Cfg.World.Seeds << " parties, sauf mention. « Pas encore payé à la fin » : silo, fusée sur le pas de tir et fusées en vol au moment de l'achat de l'autolaveuse (ou de la limite de durée).\n\n";
		}

		const ScenarioResult* Ref = St.Find("appliques_4");
		if (Ref && !Ref->Runs.empty())
		{
			const RunResult& R = Ref->Runs.front();
			O << "## Partie de référence : 4 joueurs appliqués, graine 1\n\n";
			O << "Premier m² à " << FormatMinutes(R.FirstM2Ms) << ", parking à " << FormatMinutes(R.ParkingMs) << ", autolaveuse à " << FormatMinutes(R.FinalMs)
			  << ". Courbe minute par minute : [ere0_reference.csv](ere0_reference.csv).\n\n";
			O << "| Heure | Achat | Effet | Coût | Écart avec l'achat précédent |\n|---|---|---|---|---|\n";
			int64_t Prev = 0;
			for (const UnlockEvent& U : R.Unlocks)
			{
				const MatrixNodeBalance& N = Bal.Matrix[size_t(U.NodeIndex)];
				O << "| " << FormatMinutes(U.TimeMs) << " | `" << N.Key << "` | " << EffectText(N) << " | " << CostText(N.Cost) << " | " << FormatMinutes(U.TimeMs - Prev) << " |\n";
				Prev = U.TimeMs;
			}
			O << "\n| Minute | Surface d'équipe | Débit nominal d'équipe | Distance front-dépôt | Crédits en caisse | Points de Certification |\n|---|---|---|---|---|---|\n";
			for (const Sample& S : R.Samples)
				if ((S.TimeMs / kMinuteMs) % 10 == 0)
					O << "| " << S.TimeMs / kMinuteMs << " | " << M2(S.TeamCm2) << " | " << M2PerS(S.NominalTeamMm2PerS) << " | " << S.FrontDistanceMm / 1000 << " m | "
					  << Thousands(S.Credits) << " | " << Thousands(S.Certification) << " |\n";
			O << "\n";

			// Écart 10 m²/s du GDD.
			Stat Nom = StatOf(*Ref, [](const RunResult& X) { return X.NominalTeamMm2PerSAtEnd; });
			Stat Eff = StatOf(*Ref, [](const RunResult& X) { return X.EffectiveTeamMm2PerSLast10Min; });
			Stat Area = StatOf(*Ref, [](const RunResult& X) { return X.TeamCm2; });
			Stat Fin = StatOf(*Ref, [](const RunResult& X) { return X.FinalMs; });
			int64_t Gdd = 10 * 1000000;
			O << "## Débit de l'équipe en fin d'ère 0 et cible de 10 m²/s du GDD\n\n";
			{
				const C::ToolSpec& Vac = Bal.Tool(C::ToolId::BackpackVacuum).Base;
				O << "Le GDD (§3.4.2) vise ~10 m²/s pour l'équipe en ère 0 ; 4 aspirateurs sans amélioration font "
				  << Fmt("%.1f", 4.0 * double(Vac.ThroughputMm2PerS()) / 1e6)
				  << " m²/s à leur vitesse de tête (au GDD §3.4.1 : 3,2 m²/s ; depuis le 15 décembre 2026, la tête nettoie en pleine largeur jusqu'à la marche).\n\n";
			}
			O << "- Débit nominal (largeur × vitesse des outils tenus, Matrice comprise) au moment de l'achat de l'autolaveuse : **" << M2PerS(Nom.Median) << "** (médiane), soit "
			  << Fmt("%.0f", 100.0 * double(Nom.Median) / double(Gdd)) << " % de la cible.\n";
			O << "- Débit réellement tenu sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : **" << M2PerS(Eff.Median) << "**.\n";
			O << "- Surface nettoyée par l'équipe à l'achat de l'autolaveuse : **" << M2(Area.Median) << "** à " << FormatMinutes(Fin.Median)
			  << ". Le GDD (§3.5) place le stade de 10⁴ m² à 3 h, en ère 1 : voir la section « Écart avec le jalon du stade » du README.\n\n";
		}

		O << "## Matrice de l'ère 0\n\n";
		std::vector<bool> Req = RequiredForFinal(Bal);
		O << "| Nœud | Coût | Prérequis | Effet | Chemin de l'autolaveuse |\n|---|---|---|---|---|\n";
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
		{
			const MatrixNodeBalance& N = Bal.Matrix[I];
			std::string Rq;
			for (const std::string& R : N.Requires)
				Rq += (Rq.empty() ? "`" : ", `") + R + "`";
			O << "| `" << N.Key << "` | " << CostText(N.Cost) << " | " << (Rq.empty() ? "aucun" : Rq) << " | " << EffectText(N) << " | " << (Req[I] ? "oui" : "facultatif") << " |\n";
		}
		O << "\nCA : Crédits Albédo ; PC : Points de Certification (1 point pour " << Thousands(Bal.Cm2PerCertificationPoint / 10000)
		  << " m² nettoyés) ; DP : Dossiers Patrimoine (" << Bal.DossiersPerScan << " par scan).\n\n";

		O << "## Outils de base\n\n| Outil | Largeur | Vitesse de tête | Débit | Réserve | Surface pour la remplir |\n|---|---|---|---|---|---|\n";
		for (C::ToolId T : C::kEra0Tools)
		{
			const C::ToolSpec& S = Bal.Tool(T).Base;
			O << "| " << ToolName(T) << " | " << S.WidthMm / 10 << " cm | " << S.HeadSpeedMmPerS / 10 << " cm/s | " << Fmt("%.3f", double(S.ThroughputMm2PerS()) / 1e6)
			  << " m²/s | " << Thousands(S.ReserveCapacityG) << " g | " << Fmt("%.1f", double(S.ReserveCapacityG) / double(Bal.DustDensityGPerM2)) << " m² |\n";
		}
		O << "\nPoussière : " << Bal.DustDensityGPerM2 << " g/m² ; prix de la poussière brute : " << Bal.RawDustPriceCreditsPerKg << " CA/kg, soit "
		  << Fmt("%.1f", double(Bal.DustDensityGPerM2 * Bal.RawDustPriceCreditsPerKg) / 1000.0) << " CA par m² nettoyé.\n\n";

		O << "## Bots\n\n| Profil | Accueil | Efficacité | Marche | Allure en nettoyant | Flânerie | Scan d'Apollo 11 | Achats |\n|---|---|---|---|---|---|---|---|\n";
		for (const BotProfile& P : Cfg.Profiles)
		{
			const char* Pol = P.Policy == PurchasePolicy::Cheapest ? "le moins cher d'abord" : P.Policy == PurchasePolicy::BestRatio ? "meilleur gain par Crédit, épargne" : P.Policy == PurchasePolicy::RequiredOnly ? "prérequis de l'autolaveuse seulement" : "aucun";
			std::string Pause = P.PauseEveryMs > 0 ? FormatMinutes(P.PauseMs) + " toutes les " + FormatMinutes(P.PauseEveryMs) : "non";
			if (P.bIdle)
				O << "| " << P.Label << " | ne joue pas | | | | | | |\n";
			else
				O << "| " << P.Label << " | " << FormatMinutes(P.OnboardingMs) << " | " << Fmt("%.0f", double(P.Efficiency) / 10.0) << " % | " << Fmt("%.1f", double(P.WalkSpeedMmPerS) / 1000.0)
				  << " m/s | " << (P.CleanSpeedMaxMmPerS > 0 ? Fmt("%.1f", double(P.CleanSpeedMaxMmPerS) / 1000.0) + " m/s au plus" : std::string("vitesse de tête"))
				  << " | " << Pause << " | " << (P.ScanAtMs >= 0 ? "après " + FormatMinutes(P.ScanAtMs) : "non") << " | " << Pol << " |\n";
		}
		O << "\nMonde : premier coin nettoyé à " << Cfg.World.FrontStartMm / 1000 << " m du dépôt, " << Cfg.World.DepotInteractionMs / 1000 << " s au dépôt, Apollo 11 à "
		  << Cfg.World.ScanDistanceMm / 1000 << " m du dépôt, certification toutes les " << Cfg.World.CertificationPeriodMs / 1000 << " s ; aléa par graine : efficacité ± "
		  << Fmt("%.0f", double(Cfg.World.EfficiencyJitterPermil) / 10.0) << " %, accueil + 0 à " << Cfg.World.OnboardingJitterMs / 1000 << " s.\n";
		return O.str();
	}

	std::string MakeReferenceCsv(const Study& St)
	{
		std::ostringstream O;
		O << "minute,surface_equipe_m2,debit_nominal_equipe_mm2_s,distance_front_depot_m,credits,points_certification\n";
		const ScenarioResult* Ref = St.Find("appliques_4");
		if (!Ref || Ref->Runs.empty())
			return O.str();
		for (const Sample& S : Ref->Runs.front().Samples)
			O << S.TimeMs / kMinuteMs << "," << S.TeamCm2 / 10000 << "," << S.NominalTeamMm2PerS << "," << S.FrontDistanceMm / 1000 << "," << S.Credits << "," << S.Certification << "\n";
		return O.str();
	}
}
