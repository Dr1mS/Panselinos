// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Lecture de Data/HubArt/hub_art.json (voir PanHubArtSettings.h).
#include "HubArt/PanHubArtSettings.h"

#include "Contracts/PanContractsCore.h"
#include "PanHubArtJson.h"

#include <cstring>

namespace Pan::HubArt
{
	const RocketLook* HubArtSettings::FindRocket(uint32_t Id) const
	{
		for (const RocketLook& R : Rockets)
		{
			if (R.Id == Id) return &R;
		}
		return nullptr;
	}

	namespace
	{
		RocketLook MakeRocket(const char* Key, const char* Mesh, double H, double D, double A, double Glow, double Blast, uint32_t Grains, double Plume)
		{
			RocketLook R;
			R.Key = Key;
			R.Id = Contracts::KeyToId(Key);
			R.Mesh = Mesh;
			R.HeightM = H;
			R.DiameterM = D;
			R.AccelMs2 = A;
			R.Glow = Glow;
			R.BlastRadiusM = Blast;
			R.Grains = Grains;
			R.Plume = Plume;
			return R;
		}

		/** Un champ entier d'une section : nom, destination, échelle vers l'unité SI, bornes du fichier. */
		struct Field
		{
			const char* Name;
			double* Dest;
			double Scale;
			int64_t Min;
			int64_t Max;
		};

		struct FieldU
		{
			const char* Name;
			uint32_t* Dest;
			int64_t Min;
			int64_t Max;
		};

		class Reader
		{
		public:
			explicit Reader(std::string& InError) : Error(InError) {}

			bool Section(const Json::Value& Root, const char* Name, const Field* Fields, size_t NumFields,
				const FieldU* UFields = nullptr, size_t NumUFields = 0)
			{
				const Json::Value* Obj = Root.Find(Name);
				if (!Obj || !Obj->IsObject()) return Fail(std::string("section « ") + Name + " » absente");
				return Fill(*Obj, Name, Fields, NumFields, UFields, NumUFields);
			}

			bool Fill(const Json::Value& Obj, const std::string& Where, const Field* Fields, size_t NumFields,
				const FieldU* UFields, size_t NumUFields, const char* const* Extra = nullptr, size_t NumExtra = 0)
			{
				for (size_t I = 0; I < Obj.MemberKeys.size(); ++I)
				{
					const std::string& K = Obj.MemberKeys[I];
					if (!K.empty() && K[0] == '_') continue;
					bool bKnown = false;
					for (size_t F = 0; F < NumFields && !bKnown; ++F) bKnown = K == Fields[F].Name;
					for (size_t F = 0; F < NumUFields && !bKnown; ++F) bKnown = K == UFields[F].Name;
					for (size_t F = 0; F < NumExtra && !bKnown; ++F) bKnown = K == Extra[F];
					if (!bKnown) return Fail(Where + " : champ inconnu « " + K + " »");
				}
				for (size_t F = 0; F < NumFields; ++F)
				{
					int64_t V = 0;
					if (!Int(Obj, Where, Fields[F].Name, Fields[F].Min, Fields[F].Max, V)) return false;
					*Fields[F].Dest = static_cast<double>(V) * Fields[F].Scale;
				}
				for (size_t F = 0; F < NumUFields; ++F)
				{
					int64_t V = 0;
					if (!Int(Obj, Where, UFields[F].Name, UFields[F].Min, UFields[F].Max, V)) return false;
					*UFields[F].Dest = static_cast<uint32_t>(V);
				}
				return true;
			}

			bool Int(const Json::Value& Obj, const std::string& Where, const char* Name, int64_t Min, int64_t Max, int64_t& Out)
			{
				const Json::Value* V = Obj.Find(Name);
				if (!V) return Fail(Where + " : champ « " + Name + " » absent");
				if (!V->IsInteger()) return Fail(Where + " : « " + Name + " » doit être un entier");
				if (V->Integer < Min || V->Integer > Max)
				{
					return Fail(Where + " : « " + Name + " » = " + std::to_string(V->Integer) + " hors de [" + std::to_string(Min) + ", " + std::to_string(Max) + "]");
				}
				Out = V->Integer;
				return true;
			}

			bool Fail(const std::string& Message)
			{
				Error = "hub_art.json : " + Message;
				return false;
			}

		private:
			std::string& Error;
		};

		constexpr double kCm = 0.01;
		constexpr double kMm = 0.001;
		constexpr double kMs = 0.001;
		constexpr double kPermil = 0.001;
		constexpr double kUnit = 1.0;
	}

	HubArtSettings HubArtSettings::Defaults()
	{
		HubArtSettings S;
		S.Rockets.push_back(MakeRocket("fusee_colis", "SM_Fusee_Colis", 4.5, 1.1, 9.0, 0.45, 14.0, 500, 0.45));
		S.Rockets.push_back(MakeRocket("fusee_navette_cargo", "SM_Fusee_NavetteCargo", 7.5, 1.6, 7.5, 0.65, 22.0, 1100, 0.65));
		S.Rockets.push_back(MakeRocket("fusee_cargo", "SM_Fusee_Cargo", 11.5, 2.3, 6.0, 0.85, 32.0, 1900, 0.85));
		S.Rockets.push_back(MakeRocket("fusee_gros_porteur", "SM_Fusee_GrosPorteur", 15.5, 3.1, 5.0, 1.0, 42.0, 2800, 1.0));
		return S;
	}

	bool LoadHubArtSettings(const std::string& JsonText, HubArtSettings& Out, std::string& OutError)
	{
		Json::Value Root;
		std::string ParseError;
		if (!Json::Parse(JsonText, Root, ParseError))
		{
			OutError = "hub_art.json : " + ParseError;
			return false;
		}
		Reader R(OutError);
		if (!Root.IsObject()) return R.Fail("la racine doit être un objet");
		static const char* const kSections[] = { "format", "fusees", "pas_de_tir", "vol", "panache", "souffle", "tremie", "terre", "capsule", "son" };
		for (const std::string& K : Root.MemberKeys)
		{
			if (!K.empty() && K[0] == '_') continue;
			bool bKnown = false;
			for (const char* S : kSections) bKnown = bKnown || K == S;
			if (!bKnown) return R.Fail("section inconnue « " + K + " »");
		}
		int64_t Format = 0;
		if (!R.Int(Root, "racine", "format", 1, 1, Format)) return false;

		HubArtSettings S;
		const Json::Value* Rockets = Root.Find("fusees");
		if (!Rockets || !Rockets->IsArray() || Rockets->Items.empty()) return R.Fail("« fusees » doit être une liste non vide");
		for (size_t I = 0; I < Rockets->Items.size(); ++I)
		{
			const Json::Value& E = Rockets->Items[I];
			const std::string Where = "fusees[" + std::to_string(I) + "]";
			if (!E.IsObject()) return R.Fail(Where + " doit être un objet");
			const Json::Value* Key = E.Find("cle");
			const Json::Value* Mesh = E.Find("maillage");
			if (!Key || !Key->IsString() || Key->Text.empty()) return R.Fail(Where + " : « cle » absente");
			if (!Mesh || !Mesh->IsString() || Mesh->Text.empty()) return R.Fail(Where + " : « maillage » absent");
			RocketLook L;
			L.Key = Key->Text;
			L.Id = Contracts::KeyToId(L.Key.c_str());
			L.Mesh = Mesh->Text;
			const Field Fields[] = {
				{ "hauteur_cm", &L.HeightM, kCm, 50, 10000 },
				{ "diametre_cm", &L.DiameterM, kCm, 20, 2000 },
				{ "acceleration_mm_s2", &L.AccelMs2, kMm, 500, 100000 },
				{ "eclat_permil", &L.Glow, kPermil, 0, 1000 },
				{ "rayon_souffle_cm", &L.BlastRadiusM, kCm, 0, 50000 },
				{ "panache_permil", &L.Plume, kPermil, 0, 1000 },
			};
			const FieldU UFields[] = { { "grains", &L.Grains, 0, 20000 } };
			static const char* const kExtra[] = { "cle", "maillage" };
			if (!R.Fill(E, Where + " (" + L.Key + ")", Fields, sizeof(Fields) / sizeof(Fields[0]), UFields, 1, kExtra, 2)) return false;
			if (S.FindRocket(L.Id)) return R.Fail(Where + " : clé « " + L.Key + " » en double");
			S.Rockets.push_back(L);
		}

		{
			const Field F[] = {
				{ "erection_debut_permil", &S.Pad.ErectStart, kPermil, 0, 1000 },
				{ "erection_fin_permil", &S.Pad.ErectEnd, kPermil, 0, 1000 },
				{ "rayon_dalle_cm", &S.Pad.SlabRadiusM, kCm, 0, 10000 },
				{ "clignotement_lent_mhz", &S.Pad.BlinkSlowHz, kMs, 100, 20000 },
				{ "clignotement_rapide_mhz", &S.Pad.BlinkFastHz, kMs, 100, 20000 },
				{ "dernier_temps_ms", &S.Pad.LastSecondS, kMs, 0, 10000 },
			};
			if (!R.Section(Root, "pas_de_tir", F, sizeof(F) / sizeof(F[0]))) return false;
			if (S.Pad.ErectEnd <= S.Pad.ErectStart) return R.Fail("pas_de_tir : l'érection doit finir après avoir commencé");
		}
		{
			const Field F[] = {
				{ "allumage_ms", &S.Flight.IgnitionS, kMs, 0, 5000 },
				{ "maintien_ms", &S.Flight.HoldS, kMs, 0, 5000 },
				{ "verticale_ms", &S.Flight.VerticalS, kMs, 0, 30000 },
				{ "bascule_ms", &S.Flight.PitchS, kMs, 100, 60000 },
				{ "extinction_ms", &S.Flight.CutoffS, kMs, 1000, 600000 },
				{ "pas_table_ms", &S.Flight.TableStepS, kMs, 10, 1000 },
				{ "elevation_min_deg", &S.Flight.MinElevationDeg, kUnit, 0, 89 },
				{ "point_visible_min_permil", &S.Flight.MinPointVisibility, kPermil, 0, 1000 },
			};
			if (!R.Section(Root, "vol", F, sizeof(F) / sizeof(F[0]))) return false;
			if (S.Flight.CutoffS <= S.Flight.HoldS + S.Flight.VerticalS) return R.Fail("vol : l'extinction doit venir après la montée verticale");
		}
		{
			const Field F[] = {
				{ "longueur_coeur_diametres", &S.Plume.CoreLengthDiameters, kUnit, 0, 100 },
				{ "demi_angle_deg", &S.Plume.HalfAngleDeg, kUnit, 1, 89 },
				{ "trainee_pas_ms", &S.Plume.TrailStepS, kMs, 10, 5000 },
				{ "trainee_vie_ms", &S.Plume.TrailLifeS, kMs, 0, 600000 },
				{ "trainee_vie_reelle_ms", &S.Plume.TrailLifeRealS, kMs, 0, 600000 },
				{ "trainee_expansion_mm_s", &S.Plume.TrailExpansionMs, kMm, 0, 1000000 },
				{ "rougeoiement_tuyere_ms", &S.Plume.NozzleGlowS, kMs, 0, 600000 },
			};
			if (!R.Section(Root, "panache", F, sizeof(F) / sizeof(F[0]))) return false;
		}
		{
			const Field F[] = {
				{ "hauteur_impact_diametres", &S.Blast.ImpingeDiameters, kUnit, 0, 1000 },
				{ "vitesse_min_mm_s", &S.Blast.SpeedMinMs, kMm, 1, 3000000 },
				{ "vitesse_max_mm_s", &S.Blast.SpeedMaxMs, kMm, 1, 3000000 },
				{ "angle_min_deg", &S.Blast.AngleMinDeg, kUnit, 0, 89 },
				{ "angle_max_deg", &S.Blast.AngleMaxDeg, kUnit, 0, 89 },
				{ "gravite_mm_s2", &S.Blast.GravityMs2, kMm, 1, 100000 },
				{ "taille_grain_mm", &S.Blast.GrainSizeM, kMm, 1, 10000 },
				{ "etalement_permil", &S.Blast.GrainSpread, kPermil, 0, 1000 },
				{ "aureole_decollages_demi", &S.Blast.HaloHalfLaunches, kUnit, 1, 10000 },
				{ "aureole_force_min_permil", &S.Blast.HaloMinStrength, kPermil, 0, 1000 },
				{ "aureole_rayon_depart_permil", &S.Blast.HaloStartRadius, kPermil, 0, 1000 },
			};
			if (!R.Section(Root, "souffle", F, sizeof(F) / sizeof(F[0]))) return false;
			if (S.Blast.SpeedMaxMs < S.Blast.SpeedMinMs) return R.Fail("souffle : vitesse_max < vitesse_min");
			if (S.Blast.AngleMaxDeg < S.Blast.AngleMinDeg) return R.Fail("souffle : angle_max < angle_min");
		}
		{
			const Field F[] = {
				{ "duree_vidage_ms", &S.Hopper.UnloadS, kMs, 100, 60000 },
				{ "duree_arc_ms", &S.Hopper.ArcS, kMs, 50, 10000 },
				{ "convoyeur_vitesse_mm_s", &S.Hopper.BeltSpeedMs, kMm, 1, 100000 },
				{ "convoyeur_ecart_cm", &S.Hopper.BeltSpacingM, kCm, 1, 10000 },
			};
			const FieldU U[] = {
				{ "grains_min", &S.Hopper.GrainsMin, 0, 100000 },
				{ "grains_max", &S.Hopper.GrainsMax, 0, 100000 },
			};
			if (!R.Section(Root, "tremie", F, sizeof(F) / sizeof(F[0]), U, 2)) return false;
			if (S.Hopper.GrainsMax < S.Hopper.GrainsMin) return R.Fail("tremie : grains_max < grains_min");
		}
		{
			const Field F[] = {
				{ "montee_ms", &S.Earth.RiseS, kMs, 1, 60000 },
				{ "decroissance_ms", &S.Earth.DecayS, kMs, 1, 60000 },
				{ "anneau_ms", &S.Earth.RingS, kMs, 1, 60000 },
				{ "decalage_max_permil", &S.Earth.MaxOffset, kPermil, 0, 1000 },
				{ "taille_permil", &S.Earth.Size, kPermil, 1, 5000 },
			};
			if (!R.Section(Root, "terre", F, sizeof(F) / sizeof(F[0]))) return false;
		}
		{
			const Field F[] = {
				{ "retro_ms", &S.Capsule.RetroS, kMs, 100, 600000 },
				{ "rayon_souffle_cm", &S.Capsule.BlastRadiusM, kCm, 0, 50000 },
			};
			const FieldU U[] = { { "grains", &S.Capsule.Grains, 0, 20000 } };
			if (!R.Section(Root, "capsule", F, sizeof(F) / sizeof(F[0]), U, 1)) return false;
		}
		{
			const Field F[] = {
				{ "vitesse_sismique_mm_s", &S.Sound.SeismicSpeedMs, kMm, 1000, 10000000 },
				{ "distance_reference_cm", &S.Sound.ReferenceDistanceM, kCm, 1, 1000000 },
				{ "distance_max_cm", &S.Sound.MaxDistanceM, kCm, 1, 100000000 },
				{ "compte_a_rebours_rayon_cm", &S.Sound.CountdownRadiusM, kCm, 0, 100000000 },
				{ "grenaille_rayon_max_cm", &S.Sound.DebrisMaxRadiusM, kCm, 0, 100000000 },
				{ "pieds_fondu_ms", &S.Sound.FeetFadeS, kMs, 0, 10000 },
				{ "convoyeur_rayon_cm", &S.Sound.ConveyorRadiusM, kCm, 0, 100000 },
			};
			if (!R.Section(Root, "son", F, sizeof(F) / sizeof(F[0]))) return false;
			if (S.Sound.MaxDistanceM <= S.Sound.ReferenceDistanceM) return R.Fail("son : distance_max doit dépasser distance_reference");
		}
		Out = S;
		return true;
	}
}
