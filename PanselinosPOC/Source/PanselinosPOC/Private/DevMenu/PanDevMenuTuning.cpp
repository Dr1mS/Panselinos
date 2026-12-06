// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuTuning.h.
#include "DevMenu/PanDevMenuTuning.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Pan::DevMenu
{
	namespace
	{
		bool IsFiniteTuning(double V)
		{
			uint64_t Bits = 0;
			std::memcpy(&Bits, &V, sizeof(Bits));
			return ((Bits >> 52) & 0x7FFu) != 0x7FFu;
		}

		constexpr TuningScope TsLocal = TuningScope::Local;
		constexpr TuningScope TsGame = TuningScope::Game;
		constexpr TuningTarget TtCVar = TuningTarget::ConsoleVar;
		constexpr TuningTarget TtProp = TuningTarget::Property;
		constexpr TuningTarget TtMpc = TuningTarget::MaterialParam;
		constexpr TuningTarget TtSpecial = TuningTarget::Special;

		std::string TuningTrim(const std::string& S)
		{
			size_t B = 0, E = S.size();
			while (B < E && (S[B] == ' ' || S[B] == '\t' || S[B] == '\r')) ++B;
			while (E > B && (S[E - 1] == ' ' || S[E - 1] == '\t' || S[E - 1] == '\r')) --E;
			return S.substr(B, E - B);
		}

		bool ParseTuningNumber(std::string S, double& Out)
		{
			for (char& C : S)
			{
				if (C == ',') C = '.';
			}
			if (S.empty()) return false;
			char* End = nullptr;
			const double V = std::strtod(S.c_str(), &End);
			if (End == S.c_str() || *End != '\0' || !IsFiniteTuning(V)) return false;
			Out = V;
			return true;
		}
	}

	const std::vector<TuningGroup>& TuningGroups()
	{
		static const std::vector<TuningGroup> Groups = {
			{ "nettoyage", "Réglages : sol nettoyé (ta machine)" },
			{ "brosse", "Réglages : geste de la brosse (la partie, par l'hôte)" },
			{ "ecarts", "Réglages : écarts au réel, 0 = réel (la partie, par l'hôte)" },
			{ "lumiere", "Réglages : lumière (ta machine)" },
			{ "confort", "Réglages : commandes et affichage (ta machine)" },
		};
		return Groups;
	}

	const std::vector<TuningDef>& TuningDefs()
	{
		// Valeurs de repli = défauts connus du code au 6 décembre ; la colle les remplace par
		// la valeur lue sur la cible. Cibles absentes de main : « Owner » dit qui doit les fournir.
		static const std::vector<TuningDef> Defs = {
			// --- Sol nettoyé (CleanFeel, PR 15) ---
			{ "nettoyage.profondeur", "nettoyage", "Profondeur du creusé",
			  "Purement visuel : débit, m² et poussière n'en dépendent pas. Décidé le 6 décembre : 1 cm.",
			  TsLocal, TtCVar, "pan.Nettoyage.ProfondeurCm", 1.0, 0.0, 10.0, 0.5, "%.1f cm", "le lot du creusé (PR 15)" },
			{ "nettoyage.relief", "nettoyage", "Relief du creusé",
			  "Non : seulement le bord et la couleur (comme -PanFeelNoRelief).",
			  TsLocal, TtMpc, "CleanFeelRelief", 1.0, 0.0, 1.0, 1.0, nullptr, "le lot du creusé (PR 15)" },
			{ "nettoyage.clarte", "nettoyage", "Clarté du fond nettoyé",
			  "Albédo du « blanc-gris » demandé après l'essai (0,22 au 6 décembre).",
			  TsLocal, TtMpc, "CleanFeelFloorAlbedo", 0.22, 0.05, 0.6, 0.01, "%.2f", "le lot du creusé : paramètre MPC à ajouter" },
			{ "nettoyage.texture", "nettoyage", "Texture sale gardée sur le fond",
			  "0 : fond uni ; 1 : on voit encore toute la texture du sol sale.",
			  TsLocal, TtMpc, "CleanFeelFloorTexture", 0.15, 0.0, 1.0, 0.05, "%.2f", "le lot du creusé : paramètre MPC à ajouter" },
			{ "nettoyage.teinte", "nettoyage", "Teinte du fond (froid ↔ chaud)",
			  "0 : gris neutre ; négatif : bleuté ; positif : beige.",
			  TsLocal, TtMpc, "CleanFeelFloorTint", 0.0, -1.0, 1.0, 0.1, "%+.1f", "le lot du creusé : paramètre MPC à ajouter" },
			{ "nettoyage.contraste_loin", "nettoyage", "Sol nettoyé vu de loin",
			  "Regolith_CleanDarken : négatif = plus clair que le sale (au-delà de la fenêtre du creusé).",
			  TsLocal, TtMpc, "Regolith_CleanDarken", 0.0, -1.0, 1.0, 0.05, "%+.2f", "le POC (MPC_Lune)" },
			// --- Geste de la brosse (mode curseur, PR 15) : la partie ---
			{ "brosse.largeur_min", "brosse", "Largeur minimale du trait",
			  "Geste plus rapide que l'outil : le trait s'amincit jusqu'à cette largeur, puis devient pointillé (MinWidthMm).",
			  TsGame, TtCVar, "pan.Brosse.LargeurMinMm", 2.0, 1.0, 50.0, 1.0, "%.0f mm", "le lot du creusé : variable à déclarer" },
			{ "brosse.angle", "brosse", "Angle qui coupe le trait",
			  "Le passage part dès que le geste tourne de plus que cet angle (BendDeg) : petit = courbes plus fidèles, plus de passages.",
			  TsGame, TtCVar, "pan.Brosse.AngleCoupureDeg", 12.0, 2.0, 45.0, 1.0, "%.0f\xC2\xB0", "le lot du creusé : variable à déclarer" },
			// --- Écarts au réel du GDD §6 : curseurs du créateur, 0 = réel ---
			{ "ecarts.terre", "ecarts", "Terre plus grande",
			  "0 : taille réelle (1,9°) ; 1 : quatre fois plus grande.",
			  TsGame, TtProp, "PanSky.EarthSizeBoost", 0.0, 0.0, 1.0, 0.05, "%.2f", "le POC (ciel)" },
			{ "ecarts.etoiles", "ecarts", "Étoiles plus visibles",
			  "0 : réel ; 1 : quatre magnitudes de mieux.",
			  TsGame, TtProp, "PanSky.StarVisibilityBoost", 0.0, 0.0, 1.0, 0.05, "%.2f", "le POC (ciel)" },
			{ "ecarts.couleurs", "ecarts", "Couleurs du sol accentuées",
			  "0 : réel ; 1 : teintes ×5 et contraste mers / hautes terres ×2.",
			  TsGame, TtMpc, "Regolith_ColorAccent", 0.0, 0.0, 1.0, 0.05, "%.2f", "le POC (MPC_Lune)" },
			{ "ecarts.poussiere", "ecarts", "Poussière soulevée plus visible",
			  "0 : réel.",
			  TsGame, TtCVar, "pan.Poussiere.Visibilite", 0.0, 0.0, 1.0, 0.05, "%.2f", "le lot du creusé : variable à déclarer" },
			// --- Lumière ---
			{ "lumiere.exposition", "lumiere", "Exposition",
			  "En indices de lumination (IL) : +1 = deux fois plus clair.",
			  TsLocal, TtProp, "PanWorldSetup.ExposureBias", 0.0, -4.0, 4.0, 0.25, "%+.2f IL", "le POC" },
			{ "lumiere.exposition_nuit", "lumiere", "Exposition de nuit (en plus)",
			  "S'ajoute la nuit, sous le clair de Terre.",
			  TsLocal, TtProp, "PanWorldSetup.NightExposureOffset", -1.0, -4.0, 2.0, 0.25, "%+.2f IL", "le POC" },
			{ "lumiere.debouchage", "lumiere", "Ombres débouchées",
			  "Part du Soleil rendue dans les ombres (écart au réel adopté, GDD §6).",
			  TsLocal, TtProp, "PanWorldSetup.FillFraction", 0.04, 0.0, 0.2, 0.01, "%.2f", "le POC" },
			// --- Commandes et affichage ---
			{ "confort.souris", "confort", "Sensibilité de la souris",
			  "Comme -PanMouse= (15 par défaut).",
			  TsLocal, TtProp, "PanPlayerController.MouseScale", 15.0, 1.0, 60.0, 1.0, "%.0f", "le POC : MouseScale doit être un UPROPERTY" },
			{ "confort.cesium", "confort", "Finesse du relief lointain",
			  "Erreur d'écran max des tuiles Cesium en pixels : plus petit = plus fin et plus lourd (16 par défaut).",
			  TsLocal, TtSpecial, "cesium_sse", 16.0, 2.0, 64.0, 2.0, "%.0f px", "le POC (Cesium)" },
		};
		return Defs;
	}

	const TuningDef* FindTuning(const std::string& Id)
	{
		for (const TuningDef& D : TuningDefs())
		{
			if (Id == D.Id) return &D;
		}
		return nullptr;
	}

	bool ClampTuning(const TuningDef& D, double In, double& Out)
	{
		if (!IsFiniteTuning(In)) return false;
		if (IsToggle(D))
		{
			Out = In >= 0.5 ? 1.0 : 0.0;
			return true;
		}
		Out = In < D.Min ? D.Min : (In > D.Max ? D.Max : In);
		return true;
	}

	TuningState::TuningState()
	{
		Slots.resize(TuningDefs().size());
		for (size_t I = 0; I < Slots.size(); ++I) Slots[I].Default = TuningDefs()[I].Fallback;
	}

	int TuningState::IndexOf(const std::string& Id) const
	{
		const std::vector<TuningDef>& Defs = TuningDefs();
		for (size_t I = 0; I < Defs.size(); ++I)
		{
			if (Id == Defs[I].Id) return int(I);
		}
		return -1;
	}

	void TuningState::CaptureDefault(const std::string& Id, double V)
	{
		const int I = IndexOf(Id);
		if (I < 0 || Slots[size_t(I)].bCaptured || !IsFiniteTuning(V)) return;
		Slots[size_t(I)].Default = V;   // pas borné : c'est la vérité du jeu, même hors des bornes du curseur
		Slots[size_t(I)].bCaptured = true;
		++Rev;
	}

	bool TuningState::HasCapturedDefault(const std::string& Id) const
	{
		const int I = IndexOf(Id);
		return I >= 0 && Slots[size_t(I)].bCaptured;
	}

	double TuningState::Default(const std::string& Id) const
	{
		const int I = IndexOf(Id);
		return I < 0 ? 0.0 : Slots[size_t(I)].Default;
	}

	double TuningState::Value(const std::string& Id) const
	{
		const int I = IndexOf(Id);
		if (I < 0) return 0.0;
		const Slot& S = Slots[size_t(I)];
		return S.bOverridden ? S.User : S.Default;
	}

	bool TuningState::IsOverridden(const std::string& Id) const
	{
		const int I = IndexOf(Id);
		return I >= 0 && Slots[size_t(I)].bOverridden;
	}

	bool TuningState::Set(const std::string& Id, double In)
	{
		const int I = IndexOf(Id);
		if (I < 0) return false;
		double V = 0.0;
		if (!ClampTuning(TuningDefs()[size_t(I)], In, V)) return false;
		Slot& S = Slots[size_t(I)];
		if (S.bOverridden && S.User == V) return true;
		S.User = V;
		S.bOverridden = true;
		++Rev;
		return true;
	}

	bool TuningState::Reset(const std::string& Id)
	{
		const int I = IndexOf(Id);
		if (I < 0 || !Slots[size_t(I)].bOverridden) return false;
		Slots[size_t(I)].bOverridden = false;
		++Rev;
		return true;
	}

	int TuningState::ResetScope(TuningScope Scope)
	{
		int N = 0;
		for (size_t I = 0; I < Slots.size(); ++I)
		{
			if (TuningDefs()[I].Scope == Scope && Slots[I].bOverridden)
			{
				Slots[I].bOverridden = false;
				++N;
			}
		}
		if (N > 0) ++Rev;
		return N;
	}

	int TuningState::CountOverridden(TuningScope Scope) const
	{
		int N = 0;
		for (size_t I = 0; I < Slots.size(); ++I)
		{
			if (TuningDefs()[I].Scope == Scope && Slots[I].bOverridden) ++N;
		}
		return N;
	}

	std::string TuningState::Serialize(TuningScope Scope, bool bWithHeader) const
	{
		std::string Out;
		if (bWithHeader)
		{
			Out += "# Pans\xC3\xA9linos : r\xC3\xA9glages personnels (menu F7 > R\xC3\xA9glages).\n";
			Out += "# Une ligne par r\xC3\xA9glage chang\xC3\xA9 : id=valeur. Effacer une ligne = revenir au d\xC3\xA9" "faut du jeu.\n";
		}
		for (size_t I = 0; I < Slots.size(); ++I)
		{
			const TuningDef& D = TuningDefs()[I];
			if (D.Scope != Scope || !Slots[I].bOverridden) continue;
			char Buf[96];
			std::snprintf(Buf, sizeof(Buf), "%s=%.9g\n", D.Id, Slots[I].User);
			Out += Buf;
		}
		return Out;
	}

	TuningParseReport TuningState::Parse(const std::string& Text, TuningScope Scope, bool bReplace)
	{
		TuningParseReport R;
		std::vector<bool> Seen(Slots.size(), false);
		size_t Pos = 0;
		while (Pos <= Text.size())
		{
			size_t End = Text.find('\n', Pos);
			if (End == std::string::npos) End = Text.size();
			const std::string Line = TuningTrim(Text.substr(Pos, End - Pos));
			Pos = End + 1;
			if (Line.empty() || Line[0] == '#') continue;
			const size_t Eq = Line.find('=');
			if (Eq == std::string::npos)
			{
				++R.Malformed;
				continue;
			}
			const std::string Key = TuningTrim(Line.substr(0, Eq));
			const int I = IndexOf(Key);
			if (I < 0)
			{
				++R.Unknown;
				continue;
			}
			const TuningDef& D = TuningDefs()[size_t(I)];
			if (D.Scope != Scope)
			{
				++R.OtherScope;
				continue;
			}
			double Raw = 0.0, V = 0.0;
			if (!ParseTuningNumber(TuningTrim(Line.substr(Eq + 1)), Raw) || !ClampTuning(D, Raw, V))
			{
				++R.Malformed;
				continue;
			}
			if (V != Raw) ++R.Clamped;
			Slot& S = Slots[size_t(I)];
			if (!S.bOverridden || S.User != V)
			{
				S.User = V;
				S.bOverridden = true;
				++Rev;
			}
			Seen[size_t(I)] = true;
			++R.Applied;
		}
		if (bReplace)
		{
			for (size_t I = 0; I < Slots.size(); ++I)
			{
				if (TuningDefs()[I].Scope == Scope && !Seen[I] && Slots[I].bOverridden)
				{
					Slots[I].bOverridden = false;
					++Rev;
				}
			}
		}
		return R;
	}

	uint64_t TuningState::Hash() const
	{
		uint64_t H = 1469598103934665603ull;
		auto Mix = [&H](uint64_t V)
		{
			for (int B = 0; B < 8; ++B)
			{
				H ^= (V >> (8 * B)) & 0xFFu;
				H *= 1099511628211ull;
			}
		};
		for (size_t I = 0; I < Slots.size(); ++I)
		{
			const double V = Slots[I].bOverridden ? Slots[I].User : Slots[I].Default;
			uint64_t Bits = 0;
			std::memcpy(&Bits, &V, sizeof(Bits));
			Mix(Bits);
			Mix(Slots[I].bOverridden ? 1u : 0u);
		}
		return H;
	}
}
