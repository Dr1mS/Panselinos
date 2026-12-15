// Pansélinos - Économie de l'ère 0 (lot E0-4)
// Catalogue de l'économie : ce que l'économie lit dans Data/Balance/ere0.json
// (prix, Points de Certification, Dossiers par scan, outils de départ, Matrice).
//
// Le fichier est écrit par E0-5 seul ; sa forme est fixée par
// docs/contrats/schemas/balance_ere0.schema.json (contrats E0-0 v1). Aucune
// valeur d'équilibrage n'est écrite dans le code : tout vient d'ici.
//
// C++17 pur, aucun en-tête Unreal, aucune exception, aucun flottant.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Economy
{
	using namespace Pan::Contracts;

	/** Produit vendable au dépôt (ère 0 : la poussière brute seulement). */
	struct ProductDef
	{
		std::string Key;
		ProductId Id = ProductId::None;
		Amount PriceCreditsPerKg = 0;  // Crédits Albédo par kg (1 000 g)
	};

	/** Outil tel que Data/Balance/ le décrit (spécification de base, avant la Matrice). */
	struct ToolDef
	{
		ToolSpec Base;
		bool bUnlockedAtStart = false;
	};

	/** Nœud de la Matrice de Productivité. */
	struct MatrixNodeDef
	{
		std::string Key;
		MatrixNodeId Id = 0;                 // KeyToId(Key)
		CurrencyAmounts Cost;                // coût positif dans les trois monnaies
		std::vector<MatrixNodeId> Requires;  // prérequis, dans l'ordre du fichier
		std::vector<MatrixEffect> Effects;
	};

	/** Bâtiment du hub, achat répétable (TxKind::Build, contrats v1.2, lot
	 *  E0-22). Coût lu dans Data/Balance/hub_ere0.json par LoadBuildCostsFromJson. */
	struct BuildDef
	{
		std::string Key;                     // clé de kEra0BuildKeys (« depot_avance »)
		BuildId Id = 0;                      // KeyToId(Key)
		CurrencyAmounts Cost;                // coût positif, débité à chaque achat
	};

	/** Tout ce que l'économie lit dans Data/Balance/. */
	struct EconomyCatalog
	{
		MassG DustDensityGPerM2 = 0;             // lu pour vérification ; c'est E0-1 qui s'en sert
		ToolDef Tools[kNumEra0Tools];            // dans l'ordre de kEra0Tools
		std::vector<ProductDef> Products;
		AreaCm2 CertificationCm2PerPoint = 0;    // 0 : pas de Points de Certification (section absente)
		Amount DossiersPerScan = 0;              // 0 si la section heritage est absente
		std::vector<MatrixNodeDef> Nodes;        // dans l'ordre du fichier (ordre d'affichage et de composition)
		/** Bâtiments du hub (vide tant que hub_ere0.json n'est pas lu : tout
		 *  TxKind::Build est alors refusé en UnknownTarget). Ordre de kEra0BuildKeys. */
		std::vector<BuildDef> Builds;

		/** Empreinte de tout ce qui précède (FNV-1a 64 bits sur des entiers) :
		 *  deux catalogues de même empreinte donnent la même économie. */
		uint64_t Fingerprint = 0;

		/** Remarques non bloquantes (règles du GDD §3.5, Proposition E0-4). */
		std::vector<std::string> Warnings;

		const ProductDef* FindProduct(ProductId Id) const;
		const MatrixNodeDef* FindNode(MatrixNodeId Id) const;
		const MatrixNodeDef* FindNode(const std::string& Key) const;
		const ToolDef* FindTool(ToolId Tool) const;
		const BuildDef* FindBuild(BuildId Id) const;
		/** Indice du nœud dans Nodes, -1 si inconnu. */
		int NodeIndex(MatrixNodeId Id) const;
	};

	/** Lit le texte JSON de Data/Balance/ere0.json. Renvoie false et remplit
	 *  OutErrors si le fichier est invalide : JSON mal formé, champ manquant ou
	 *  inconnu, valeur non entière ou hors bornes, version des contrats
	 *  différente, clé d'outil inconnue, clé en double ou collision de
	 *  KeyToId, prérequis inconnu ou cycle, aucun nœud qui débloque
	 *  l'autolaveuse. Les mêmes règles que tools/contracts/check_balance.py,
	 *  plus le schéma. */
	bool LoadCatalogFromJson(const std::string& JsonText, EconomyCatalog& Out, std::vector<std::string>& OutErrors);

	/** Lit les coûts des bâtiments du hub dans le texte de
	 *  Data/Balance/hub_ere0.json (lot E0-17) et les ajoute à un catalogue déjà
	 *  chargé par LoadCatalogFromJson (ajout du lot E0-22). Pour chaque clé de
	 *  kEra0BuildKeys : objet « <clé> » avec « cout » { credits, certification,
	 *  heritage } (entiers >= 0, au moins un non nul). Vérifie aussi
	 *  contracts_version et qu'aucune clé de bâtiment ne prend le KeyToId d'un
	 *  nœud ou d'un produit. Les autres champs du fichier (nettoyage des
	 *  emplacements...) ne sont pas à l'économie : ignorés. Recalcule
	 *  l'empreinte du catalogue. En cas d'erreur, InOut n'est pas modifié. */
	bool LoadBuildCostsFromJson(const std::string& HubJsonText, EconomyCatalog& InOut, std::vector<std::string>& OutErrors);
}
