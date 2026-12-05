// Pansélinos - lot E0-4 : lit un fichier d'équilibrage avec le chargeur du jeu
// et affiche ce que l'économie en comprend (Matrice, prix, remarques).
//
//   economie_catalogue <Data/Balance/ere0.json>
//
// Code de sortie 0 si le fichier est accepté, 1 sinon. Sert à E0-5 pour
// vérifier que le jeu lira bien le fichier qu'il écrit.
#include "Economy/PanEconomyCatalog.h"

#include <cinttypes>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace Pan::Economy;

int main(int Argc, char** Argv)
{
	if (Argc != 2)
	{
		std::printf("usage : economie_catalogue <fichier.json>\n");
		return 2;
	}
	std::ifstream In(Argv[1], std::ios::binary);
	if (!In)
	{
		std::printf("impossible de lire %s\n", Argv[1]);
		return 1;
	}
	std::stringstream Buf;
	Buf << In.rdbuf();

	EconomyCatalog C;
	std::vector<std::string> Errors;
	if (!LoadCatalogFromJson(Buf.str(), C, Errors))
	{
		for (const std::string& E : Errors) std::printf("ERREUR %s\n", E.c_str());
		return 1;
	}
	std::printf("catalogue %s : empreinte %016" PRIx64 "\n", Argv[1], C.Fingerprint);
	for (const ProductDef& P : C.Products)
	{
		std::printf("  produit %-20s id %u : %" PRId64 " Crédits/kg\n", P.Key.c_str(), unsigned(P.Id), P.PriceCreditsPerKg);
	}
	std::printf("  certification : %" PRId64 " cm² par point ; scan : %" PRId64 " Dossier(s)\n",
		C.CertificationCm2PerPoint, C.DossiersPerScan);
	for (const MatrixNodeDef& N : C.Nodes)
	{
		std::printf("  nœud %-22s %08x  coût %" PRId64 " CA, %" PRId64 " PC, %" PRId64 " DP ; %zu prérequis, %zu effet(s)\n",
			N.Key.c_str(), unsigned(N.Id), N.Cost[Currency::Credits], N.Cost[Currency::Certification],
			N.Cost[Currency::Heritage], N.Requires.size(), N.Effects.size());
	}
	for (const std::string& W : C.Warnings) std::printf("  remarque : %s\n", W.c_str());
	std::printf("OK\n");
	return 0;
}
