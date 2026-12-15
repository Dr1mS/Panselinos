// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Lecture et validation de Data/Narrative/ere0.json (voir PanNarrativeData.h).
#include "Narrative/PanNarrativeData.h"

#include "PanNarrativeJson.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

namespace Pan::Narrative
{
	using Json::Value;

	const LineDef* NarrativeData::FindLine(Ct::LineId Id) const
	{
		for (const LineDef& Line : Lines)
		{
			if (Line.Id == Id) return &Line;
		}
		return nullptr;
	}

	const LineDef* NarrativeData::FindLine(const std::string& Key) const
	{
		for (const LineDef& Line : Lines)
		{
			if (Line.Key == Key) return &Line;
		}
		return nullptr;
	}

	int NarrativeData::FindObjectiveIndex(Ct::ObjectiveId Id) const
	{
		for (size_t I = 0; I < Objectives.size(); ++I)
		{
			if (Objectives[I].Id == Id) return static_cast<int>(I);
		}
		return -1;
	}

	const char* EventName(Ct::GameEventType Type)
	{
		const Ct::GameEventInfo* Info = Ct::FindGameEventInfo(Type);
		return Info ? Info->Name : nullptr;
	}

	uint32_t EstimateLineDurationMs(const LineDef& Line, const NarrativeSettings& Settings)
	{
		const std::string& Said = Line.SpokenText.empty() ? Line.Text : Line.SpokenText;
		// Caractères, pas octets : on ne compte pas les octets de continuation UTF-8.
		int64_t Chars = 0;
		for (char Ch : Said)
		{
			if ((static_cast<unsigned char>(Ch) & 0xC0u) != 0x80u) ++Chars;
		}
		int64_t Ms = Chars * Settings.MsPerChar;
		if (Ms < Settings.MinLineMs) Ms = Settings.MinLineMs;
		Ms += Settings.RadioMs;
		return static_cast<uint32_t>(Ms);
	}

	namespace
	{
		/** Ce que désigne le champ Ref d'un type d'événement (kGameEventInfos). */
		enum class RefKind : uint8_t
		{
			Integer,
			Tool,
			Machine,
			Product,
			KeyHash,  // SiteId, HeritageObjectId, MatrixNodeId, ObjectiveId : KeyToId(clé)
		};

		RefKind RefKindOf(Ct::GameEventType Type)
		{
			using T = Ct::GameEventType;
			switch (Type)
			{
			case T::ReserveFull:
			case T::ToolEquipped:
			case T::ToolActionStarted:
			case T::ToolActionStopped:
			case T::StrokeRefused:
			case T::ToolUnlocked:
				return RefKind::Tool;
			case T::MachineUnlocked:
				return RefKind::Machine;
			case T::SaleCompleted:
				return RefKind::Product;
			case T::PurchaseCompleted:
			case T::PurchaseRefused:
			case T::SiteApproached:
			case T::SiteLeft:
			case T::HeritageScanned:
			case T::ObjectiveStarted:
			case T::ObjectiveCompleted:
				return RefKind::KeyHash;
			default:
				return RefKind::Integer;
			}
		}

		struct NamedValue
		{
			const char* Name;
			int64_t Value;
		};

		// Noms lisibles des valeurs de passage_refuse (CleanRefusal) et achat_refuse (TxStatus).
		constexpr NamedValue kRefusalNames[] = {
			{ "doublon", 1 }, { "malforme", 2 }, { "outil_inconnu", 3 }, { "trop_large", 4 }, { "trop_rapide", 5 },
			{ "reserve_pleine", 6 }, { "zone_interdite", 7 }, { "hors_portee", 8 }, { "non_charge", 9 },
		};
		constexpr NamedValue kTxStatusNames[] = {
			{ "sequence_perimee", 1 }, { "fonds_insuffisants", 2 }, { "verrouille", 3 }, { "deja_achete", 4 },
			{ "deja_scanne", 5 }, { "cible_inconnue", 6 }, { "quantite_invalide", 7 }, { "pas_autorite", 8 },
		};

		class Loader
		{
		public:
			Loader(NarrativeData& InOut, std::string& InError) : Out(InOut), Error(InError) {}

			bool Load(const Value& Root)
			{
				if (!Root.IsObject()) return Fail("la racine doit être un objet");
				if (!CheckFields(Root, "racine", { "format", "reglages", "objectifs", "lignes" })) return false;

				const Value* Format = Root.Find("format");
				if (!Format || !Format->IsInteger()) return Fail("« format » (entier) manquant");
				Out.FormatVersion = static_cast<int>(Format->Integer);
				if (Out.FormatVersion != kNarrativeFormatVersion)
				{
					return Fail("format " + std::to_string(Out.FormatVersion) + " non pris en charge (attendu "
						+ std::to_string(kNarrativeFormatVersion) + ")");
				}

				if (const Value* Settings = Root.Find("reglages"))
				{
					if (!LoadSettings(*Settings)) return false;
				}

				const Value* Objectives = Root.Find("objectifs");
				if (!Objectives || !Objectives->IsArray() || Objectives->Items.empty()) return Fail("« objectifs » (tableau non vide) manquant");
				for (const Value& Item : Objectives->Items)
				{
					if (!LoadObjective(Item)) return false;
				}

				const Value* Lines = Root.Find("lignes");
				if (!Lines || !Lines->IsArray() || Lines->Items.empty()) return Fail("« lignes » (tableau non vide) manquant");
				for (const Value& Item : Lines->Items)
				{
					if (!LoadLine(Item)) return false;
				}
				return CheckWhole();
			}

		private:
			NarrativeData& Out;
			std::string& Error;
			std::vector<std::string> AllKeys;  // pour les collisions de KeyToId
			std::vector<std::vector<std::string>> PendingReminderKeys;  // par ligne, résolus à la fin

			bool Fail(const std::string& What)
			{
				Error = "Data/Narrative : " + What;
				return false;
			}

			/** Refuse les champs inconnus (fautes de frappe), sauf ceux qui commencent par « _ ». */
			bool CheckFields(const Value& Obj, const std::string& Where, std::initializer_list<const char*> Allowed)
			{
				for (const std::string& Key : Obj.MemberKeys)
				{
					if (!Key.empty() && Key[0] == '_') continue;
					bool bKnown = false;
					for (const char* A : Allowed)
					{
						if (Key == A) bKnown = true;
					}
					if (!bKnown) return Fail(Where + " : champ inconnu « " + Key + " »");
				}
				return true;
			}

			bool GetString(const Value& Obj, const char* Field, std::string& OutStr, bool bRequired, const std::string& Where)
			{
				const Value* V = Obj.Find(Field);
				if (!V)
				{
					if (bRequired) return Fail(Where + " : champ « " + Field + " » manquant");
					return true;
				}
				if (!V->IsString()) return Fail(Where + " : « " + Field + " » doit être une chaîne");
				OutStr = V->String;
				return true;
			}

			bool GetInt(const Value& Obj, const char* Field, int64_t& OutInt, const std::string& Where)
			{
				const Value* V = Obj.Find(Field);
				if (!V) return true;
				if (!V->IsInteger()) return Fail(Where + " : « " + Field + " » doit être un entier");
				OutInt = V->Integer;
				return true;
			}

			bool AddKey(const std::string& Key, const char* Prefix, const std::string& Where)
			{
				if (Key.rfind(Prefix, 0) != 0) return Fail(Where + " : la clé « " + Key + " » doit commencer par « " + Prefix + " »");
				for (char Ch : Key)
				{
					const bool bOk = (Ch >= 'a' && Ch <= 'z') || (Ch >= '0' && Ch <= '9') || Ch == '_';
					if (!bOk) return Fail(Where + " : la clé « " + Key + " » ne doit contenir que a-z, 0-9 et _");
				}
				const uint32_t Id = Ct::KeyToId(Key.c_str());
				for (const std::string& Other : AllKeys)
				{
					if (Other == Key) return Fail(Where + " : clé « " + Key + " » en double");
					if (Ct::KeyToId(Other.c_str()) == Id) return Fail(Where + " : collision de KeyToId entre « " + Key + " » et « " + Other + " »");
				}
				AllKeys.push_back(Key);
				return true;
			}

			bool LoadSettings(const Value& S)
			{
				const std::string W = "reglages";
				if (!S.IsObject()) return Fail(W + " doit être un objet");
				if (!CheckFields(S, W, { "ecart_min_ms", "pause_min_ms", "silence_ms", "duree_file_objectif_ms", "duree_file_aide_ms",
						"duree_file_commentaire_ms", "duree_file_ambiance_ms", "marge_humour_m", "ms_par_caractere", "duree_min_ms", "radio_ms" }))
				{
					return false;
				}
				NarrativeSettings& St = Out.Settings;
				int64_t Buffer = static_cast<int64_t>(St.HumorBufferM);
				int64_t MsPerChar = St.MsPerChar;
				if (!GetInt(S, "ecart_min_ms", St.MinGapMs, W) || !GetInt(S, "pause_min_ms", St.MinPauseMs, W) || !GetInt(S, "silence_ms", St.SilenceMs, W)
					|| !GetInt(S, "duree_file_objectif_ms", St.TtlObjectiveMs, W) || !GetInt(S, "duree_file_aide_ms", St.TtlHelpMs, W)
					|| !GetInt(S, "duree_file_commentaire_ms", St.TtlCommentMs, W) || !GetInt(S, "duree_file_ambiance_ms", St.TtlAmbientMs, W)
					|| !GetInt(S, "marge_humour_m", Buffer, W) || !GetInt(S, "ms_par_caractere", MsPerChar, W)
					|| !GetInt(S, "duree_min_ms", St.MinLineMs, W) || !GetInt(S, "radio_ms", St.RadioMs, W))
				{
					return false;
				}
				if (St.MinGapMs < 20000) return Fail(W + " : ecart_min_ms ne peut pas descendre sous 20 000 (critère du lot E0-6)");
				if (Buffer < 0 || MsPerChar <= 0 || MsPerChar > 1000) return Fail(W + " : marge_humour_m ou ms_par_caractere hors bornes");
				St.HumorBufferM = static_cast<double>(Buffer);
				St.MsPerChar = static_cast<int>(MsPerChar);
				return true;
			}

			bool ResolveEvent(const std::string& Name, Ct::GameEventType& OutType, const std::string& Where)
			{
				const Ct::GameEventInfo* Info = Ct::FindGameEventInfo(Name.c_str());
				if (!Info) return Fail(Where + " : événement inconnu « " + Name + " » (voir kGameEventInfos, contrat 6)");
				OutType = Info->Type;
				return true;
			}

			bool ResolveRef(Ct::GameEventType Type, const Value& V, uint64_t& OutRef, const std::string& Where)
			{
				const RefKind Kind = RefKindOf(Type);
				if (V.IsInteger())
				{
					if (Kind != RefKind::Integer) return Fail(Where + " : « ref » doit être une clé pour cet événement");
					if (V.Integer < 0) return Fail(Where + " : « ref » négatif");
					OutRef = static_cast<uint64_t>(V.Integer);
					return true;
				}
				if (!V.IsString() || V.String.empty()) return Fail(Where + " : « ref » doit être une clé ou un entier");
				const std::string& Key = V.String;
				switch (Kind)
				{
				case RefKind::Tool:
					for (Ct::ToolId Tool : Ct::kEra0Tools)
					{
						if (Key == Ct::ToolKey(Tool))
						{
							OutRef = static_cast<uint64_t>(Tool);
							return true;
						}
					}
					return Fail(Where + " : outil inconnu « " + Key + " » (voir ToolKey)");
				case RefKind::Machine:
					for (Ct::MachineId Machine : Ct::kAllMachines)
					{
						if (Key == Ct::MachineKey(Machine))
						{
							OutRef = static_cast<uint64_t>(Machine);
							return true;
						}
					}
					return Fail(Where + " : machine inconnue « " + Key + " » (voir MachineKey)");
				case RefKind::Product:
					if (Key == "poussiere_brute")
					{
						OutRef = static_cast<uint64_t>(Ct::ProductId::RawDust);
						return true;
					}
					return Fail(Where + " : produit inconnu « " + Key + " »");
				case RefKind::KeyHash:
					OutRef = Ct::KeyToId(Key.c_str());
					return true;
				default:
					return Fail(Where + " : « ref » doit être un entier pour cet événement");
				}
			}

			bool ResolveValue(Ct::GameEventType Type, const Value& V, int64_t& OutValue, const std::string& Where)
			{
				if (V.IsInteger())
				{
					OutValue = V.Integer;
					return true;
				}
				if (V.IsString())
				{
					if (Type == Ct::GameEventType::StrokeRefused)
					{
						for (const NamedValue& N : kRefusalNames)
						{
							if (V.String == N.Name)
							{
								OutValue = N.Value;
								return true;
							}
						}
					}
					if (Type == Ct::GameEventType::PurchaseRefused)
					{
						for (const NamedValue& N : kTxStatusNames)
						{
							if (V.String == N.Name)
							{
								OutValue = N.Value;
								return true;
							}
						}
					}
				}
				return Fail(Where + " : « valeur » inconnue pour cet événement");
			}

			bool LoadObjective(const Value& O)
			{
				std::string Where = "objectif n° " + std::to_string(Out.Objectives.size() + 1);
				if (!O.IsObject()) return Fail(Where + " doit être un objet");
				if (!CheckFields(O, Where, { "cle", "statut", "titre", "condition", "marqueur", "relance" })) return false;

				ObjectiveDef Def;
				if (!GetString(O, "cle", Def.Key, true, Where)) return false;
				Where = "objectif « " + Def.Key + " »";
				if (!AddKey(Def.Key, "obj_", Where)) return false;
				Def.Id = Ct::KeyToId(Def.Key.c_str());
				if (!GetString(O, "titre", Def.Title, true, Where)) return false;
				if (Def.Title.empty()) return Fail(Where + " : titre vide");
				if (!CheckStatus(O, Where)) return false;

				const Value* Cond = O.Find("condition");
				if (!Cond || !Cond->IsObject()) return Fail(Where + " : « condition » manquante (critère : condition de fin vérifiable)");
				if (!CheckFields(*Cond, Where + ", condition", { "type", "m2", "evenement", "ref", "nombre" })) return false;
				std::string Type;
				if (!GetString(*Cond, "type", Type, true, Where)) return false;
				if (Type == "surface_equipe")
				{
					int64_t M2 = 0;
					if (!GetInt(*Cond, "m2", M2, Where)) return false;
					if (M2 <= 0) return Fail(Where + " : « m2 » doit être un entier positif");
					Def.Condition = ConditionKind::TeamArea;
					Def.Target = M2 * Ct::kCm2PerM2;
					Def.Unit = ObjectiveUnit::Cm2;
				}
				else if (Type == "evenement")
				{
					std::string EventKey;
					if (!GetString(*Cond, "evenement", EventKey, true, Where)) return false;
					if (!ResolveEvent(EventKey, Def.Event, Where)) return false;
					const Ct::GameEventInfo* Info = Ct::FindGameEventInfo(Def.Event);
					if (Info->Scope != Ct::EventScope::Host)
					{
						return Fail(Where + " : « " + EventKey + " » est émis en local ; une condition d'objectif ne lit que des événements de l'hôte");
					}
					if (Def.Event == Ct::GameEventType::ObjectiveStarted || Def.Event == Ct::GameEventType::ObjectiveCompleted)
					{
						return Fail(Where + " : un objectif ne peut pas dépendre des événements d'objectif");
					}
					if (const Value* Ref = Cond->Find("ref"))
					{
						if (!ResolveRef(Def.Event, *Ref, Def.Ref, Where)) return false;
						Def.bHasRef = true;
					}
					Def.Target = 1;
					if (!GetInt(*Cond, "nombre", Def.Target, Where)) return false;
					if (Def.Target <= 0) return Fail(Where + " : « nombre » doit être positif");
					Def.Condition = ConditionKind::EventCount;
					Def.Unit = ObjectiveUnit::Count;
				}
				else
				{
					return Fail(Where + " : type de condition inconnu « " + Type + " »");
				}

				const Value* Marker = O.Find("marqueur");
				if (!Marker || !Marker->IsObject()) return Fail(Where + " : « marqueur » manquant (critère : chaque objectif a un marqueur)");
				if (!CheckFields(*Marker, Where + ", marqueur", { "ancre", "ecran" })) return false;
				std::string Screen;
				if (!GetString(*Marker, "ancre", Def.AnchorKey, false, Where) || !GetString(*Marker, "ecran", Screen, false, Where)) return false;
				if (!Def.AnchorKey.empty() && Screen.empty())
				{
					Def.Marker = MarkerKind::Anchor;
				}
				else if (Def.AnchorKey.empty() && Screen == "matrice")
				{
					Def.Marker = MarkerKind::MatrixScreen;
				}
				else
				{
					return Fail(Where + " : le marqueur doit avoir soit « ancre », soit « ecran »: \"matrice\"");
				}

				if (const Value* Reminder = O.Find("relance"))
				{
					if (!Reminder->IsObject()) return Fail(Where + " : « relance » doit être un objet");
					if (!CheckFields(*Reminder, Where + ", relance", { "delai_s", "max" })) return false;
					int64_t DelayS = 0;
					int64_t Max = 1;
					if (!GetInt(*Reminder, "delai_s", DelayS, Where) || !GetInt(*Reminder, "max", Max, Where)) return false;
					if (DelayS < 30 || Max < 0 || Max > 10) return Fail(Where + " : relance hors bornes (delai_s >= 30, max <= 10)");
					Def.ReminderDelayMs = DelayS * 1000;
					Def.MaxReminders = static_cast<int>(Max);
				}

				Out.Objectives.push_back(std::move(Def));
				return true;
			}

			bool CheckStatus(const Value& Obj, const std::string& Where)
			{
				std::string Status;
				if (!GetString(Obj, "statut", Status, true, Where)) return false;
				if (Status != "gdd" && Status != "proposition") return Fail(Where + " : « statut » doit valoir \"gdd\" ou \"proposition\"");
				return true;
			}

			bool LoadTrigger(const Value& T, LineDef& Def, std::vector<std::string>& ReminderKeys, const std::string& Where)
			{
				if (!T.IsObject()) return Fail(Where + " : chaque déclencheur doit être un objet");
				LineTrigger Trig;
				if (const Value* Ev = T.Find("evenement"))
				{
					if (!CheckFields(T, Where, { "evenement", "ref", "valeur", "valeur_min", "qui" })) return false;
					if (!Ev->IsString() || !ResolveEvent(Ev->String, Trig.Event, Where)) return Error.empty() ? Fail(Where + " : « evenement » doit être une chaîne") : false;
					if (Trig.Event == Ct::GameEventType::PenelopeLine || Trig.Event == Ct::GameEventType::RadioBeep)
					{
						return Fail(Where + " : une ligne ne peut pas réagir à penelope ou bip_radio");
					}
					Trig.Kind = TriggerKind::Event;
					if (const Value* Ref = T.Find("ref"))
					{
						if (!ResolveRef(Trig.Event, *Ref, Trig.Ref, Where)) return false;
						Trig.bHasRef = true;
					}
					if (const Value* Val = T.Find("valeur"))
					{
						if (!ResolveValue(Trig.Event, *Val, Trig.Value, Where)) return false;
						Trig.bHasValue = true;
					}
					if (const Value* Min = T.Find("valeur_min"))
					{
						if (!Min->IsInteger()) return Fail(Where + " : « valeur_min » doit être un entier");
						Trig.MinValue = Min->Integer;
						Trig.bHasMinValue = true;
					}
					std::string Who = "equipe";
					if (!GetString(T, "qui", Who, false, Where)) return false;
					if (Who == "equipe") Trig.Who = Audience::Anyone;
					else if (Who == "moi") Trig.Who = Audience::Me;
					else if (Who == "autres") Trig.Who = Audience::Others;
					else return Fail(Where + " : « qui » doit valoir \"equipe\", \"moi\" ou \"autres\"");
				}
				else if (const Value* Rel = T.Find("relance"))
				{
					if (!CheckFields(T, Where, { "relance" })) return false;
					if (!Rel->IsArray() || Rel->Items.empty()) return Fail(Where + " : « relance » doit lister des objectifs");
					for (const Value& K : Rel->Items)
					{
						if (!K.IsString()) return Fail(Where + " : « relance » doit lister des clés d'objectifs");
						ReminderKeys.push_back(K.String);
						Trig.Objectives.push_back(Ct::KeyToId(K.String.c_str()));
					}
					Trig.Kind = TriggerKind::Reminder;
				}
				else if (const Value* Site = T.Find("approche_site"))
				{
					if (!CheckFields(T, Where, { "approche_site", "rayon_m" })) return false;
					if (!Site->IsString() || Site->String.empty()) return Fail(Where + " : « approche_site » doit être une clé de site");
					int64_t Radius = 0;
					if (!GetInt(T, "rayon_m", Radius, Where)) return false;
					if (Radius <= 0) return Fail(Where + " : « rayon_m » doit être positif");
					Trig.Kind = TriggerKind::SiteApproach;
					Trig.SiteKey = Site->String;
					Trig.Site = Ct::KeyToId(Site->String.c_str());
					Trig.RadiusM = static_cast<double>(Radius);
				}
				else if (const Value* Silence = T.Find("silence"))
				{
					if (!CheckFields(T, Where, { "silence" })) return false;
					if (!Silence->IsBool() || !Silence->Bool) return Fail(Where + " : « silence » doit valoir true");
					Trig.Kind = TriggerKind::Silence;
				}
				else
				{
					return Fail(Where + " : déclencheur sans « evenement », « relance », « approche_site » ni « silence »");
				}
				Def.Triggers.push_back(std::move(Trig));
				return true;
			}

			/** « si » / « sauf » : une clé de drapeau ou une liste de clés (lot E0-23). */
			bool LoadFlags(const Value& L, const char* Field, std::vector<uint64_t>& OutIds, std::vector<std::string>& OutKeys, const std::string& Where)
			{
				const Value* F = L.Find(Field);
				if (!F) return true;
				std::vector<const Value*> Items;
				if (F->IsString()) Items.push_back(F);
				else if (F->IsArray() && !F->Items.empty())
				{
					for (const Value& K : F->Items) Items.push_back(&K);
				}
				else return Fail(Where + " : « " + Field + " » doit être une clé de drapeau ou une liste de clés");
				for (const Value* K : Items)
				{
					if (!K->IsString() || K->String.empty()) return Fail(Where + " : « " + Field + " » doit lister des clés de drapeau");
					for (const char C : K->String)
					{
						if (!((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_'))
						{
							return Fail(Where + " : clé de drapeau « " + K->String + " » invalide (a-z, 0-9, _)");
						}
					}
					OutKeys.push_back(K->String);
					OutIds.push_back(Ct::KeyToId(K->String.c_str()));
				}
				std::sort(OutIds.begin(), OutIds.end());
				return true;
			}

			bool LoadLine(const Value& L)
			{
				std::string Where = "ligne n° " + std::to_string(Out.Lines.size() + 1);
				if (!L.IsObject()) return Fail(Where + " doit être un objet");
				if (!CheckFields(L, Where, { "cle", "statut", "ton", "priorite", "une_fois", "rearmement_s", "duree_file_s", "groupe", "quand", "texte", "texte_dit", "si", "sauf", "apres" }))
				{
					return false;
				}
				LineDef Def;
				if (!GetString(L, "cle", Def.Key, true, Where)) return false;
				Where = "ligne « " + Def.Key + " »";
				if (!AddKey(Def.Key, "pen_", Where)) return false;
				Def.Id = Ct::KeyToId(Def.Key.c_str());
				if (!GetString(L, "texte", Def.Text, true, Where) || !GetString(L, "texte_dit", Def.SpokenText, false, Where)
					|| !GetString(L, "groupe", Def.Group, false, Where))
				{
					return false;
				}
				if (Def.Text.empty()) return Fail(Where + " : texte vide");
				if (!CheckStatus(L, Where)) return false;
				std::string Status;
				GetString(L, "statut", Status, true, Where);
				Def.bFromGdd = Status == "gdd";

				std::string Tone;
				if (!GetString(L, "ton", Tone, true, Where)) return false;
				if (Tone == "sobre") Def.Tone = LineTone::Sober;
				else if (Tone == "humour") Def.Tone = LineTone::Humorous;
				else return Fail(Where + " : « ton » doit valoir \"sobre\" ou \"humour\"");

				std::string Priority;
				if (!GetString(L, "priorite", Priority, true, Where)) return false;
				if (Priority == "objectif") Def.Priority = LinePriority::Objective;
				else if (Priority == "aide") Def.Priority = LinePriority::Help;
				else if (Priority == "commentaire") Def.Priority = LinePriority::Comment;
				else if (Priority == "ambiance") Def.Priority = LinePriority::Ambient;
				else return Fail(Where + " : « priorite » doit valoir objectif, aide, commentaire ou ambiance");

				if (const Value* Once = L.Find("une_fois"))
				{
					if (!Once->IsBool()) return Fail(Where + " : « une_fois » doit être un booléen");
					Def.bOnce = Once->Bool;
				}
				int64_t CooldownS = 0;
				int64_t TtlS = 0;
				if (!GetInt(L, "rearmement_s", CooldownS, Where) || !GetInt(L, "duree_file_s", TtlS, Where)) return false;
				if (CooldownS < 0 || TtlS < 0) return Fail(Where + " : durées négatives");
				Def.CooldownMs = CooldownS * 1000;
				Def.TtlMs = TtlS * 1000;

				if (!LoadFlags(L, "si", Def.RequiredFlags, Def.RequiredFlagKeys, Where)
					|| !LoadFlags(L, "sauf", Def.ExcludedFlags, Def.ExcludedFlagKeys, Where))
				{
					return false;
				}
				for (const uint64_t Id : Def.RequiredFlags)
				{
					if (std::binary_search(Def.ExcludedFlags.begin(), Def.ExcludedFlags.end(), Id))
					{
						return Fail(Where + " : un même drapeau dans « si » et « sauf »");
					}
				}
				if (const Value* After = L.Find("apres"))
				{
					if (!After->IsObject()) return Fail(Where + " : « apres » doit être un objet");
					if (!CheckFields(*After, Where + ", apres", { "evenement", "nombre" })) return false;
					const Value* Ev = After->Find("evenement");
					if (!Ev || !Ev->IsString()) return Fail(Where + " : « apres » sans « evenement »");
					if (!ResolveEvent(Ev->String, Def.AfterEvent, Where)) return false;
					Def.AfterCount = 1;
					if (!GetInt(*After, "nombre", Def.AfterCount, Where)) return false;
					if (Def.AfterCount <= 0) return Fail(Where + " : « nombre » de « apres » doit être positif");
					Def.bHasAfter = true;
				}

				const Value* When = L.Find("quand");
				if (!When || !When->IsArray() || When->Items.empty()) return Fail(Where + " : « quand » (liste de déclencheurs) manquant");
				std::vector<std::string> ReminderKeys;
				for (const Value& T : When->Items)
				{
					if (!LoadTrigger(T, Def, ReminderKeys, Where)) return false;
				}
				PendingReminderKeys.push_back(std::move(ReminderKeys));
				Out.Lines.push_back(std::move(Def));
				return true;
			}

			/** Une ligne dont un déclencheur se produit par nature près d'un site doit être sobre (GDD §6). */
			bool TriggerIsNearHeritage(const LineTrigger& T) const
			{
				using GT = Ct::GameEventType;
				if (T.Kind == TriggerKind::SiteApproach)
				{
					return T.RadiusM <= 50.0 + Out.Settings.HumorBufferM;
				}
				if (T.Kind != TriggerKind::Event) return false;
				if (T.Event == GT::SiteApproached || T.Event == GT::HeritageScanned) return true;
				if (T.Event == GT::StrokeRefused && T.bHasValue && T.Value == static_cast<int64_t>(Ct::CleanRefusal::ForbiddenZone)) return true;
				return false;
			}

			bool CheckWhole()
			{
				// Relances : objectifs existants.
				for (size_t I = 0; I < Out.Lines.size(); ++I)
				{
					for (const std::string& Key : PendingReminderKeys[I])
					{
						if (Out.FindObjectiveIndex(Ct::KeyToId(Key.c_str())) < 0)
						{
							return Fail("ligne « " + Out.Lines[I].Key + " » : relance d'un objectif inconnu « " + Key + " »");
						}
					}
				}
				// Lignes liées au patrimoine : sobres.
				for (const LineDef& Line : Out.Lines)
				{
					for (const LineTrigger& T : Line.Triggers)
					{
						if (TriggerIsNearHeritage(T) && Line.Tone != LineTone::Sober)
						{
							return Fail("ligne « " + Line.Key + " » : déclenchée près d'un site historique, elle doit être sobre (GDD §6)");
						}
						if (T.Kind == TriggerKind::Event && T.Event == Ct::GameEventType::ObjectiveStarted && T.bHasRef)
						{
							bool bFound = false;
							for (const ObjectiveDef& O : Out.Objectives) bFound = bFound || O.Id == T.Ref;
							if (!bFound) return Fail("ligne « " + Line.Key + " » : objectif inconnu dans « ref »");
						}
					}
				}
				// Chaque objectif est annoncé par au moins une ligne (le joueur sait quoi faire).
				for (const ObjectiveDef& O : Out.Objectives)
				{
					bool bAnnounced = false;
					for (const LineDef& Line : Out.Lines)
					{
						for (const LineTrigger& T : Line.Triggers)
						{
							bAnnounced = bAnnounced
								|| (T.Kind == TriggerKind::Event && T.Event == Ct::GameEventType::ObjectiveStarted && T.bHasRef && T.Ref == O.Id);
						}
					}
					if (!bAnnounced) return Fail("objectif « " + O.Key + " » : aucune ligne ne l'annonce (objectif_debut)");
				}
				return true;
			}
		};
	}

	bool LoadNarrativeData(const std::string& JsonText, NarrativeData& Out, std::string& OutError)
	{
		Out = NarrativeData();
		OutError.clear();
		Value Root;
		if (!Json::Parse(JsonText, Root, OutError))
		{
			OutError = "Data/Narrative : " + OutError;
			return false;
		}
		Loader L(Out, OutError);
		if (!L.Load(Root))
		{
			Out = NarrativeData();
			return false;
		}
		return true;
	}

	bool LoadVoiceDurations(const std::string& JsonText, std::vector<VoiceDuration>& Out, std::string& OutError)
	{
		OutError.clear();
		Value Root;
		if (!Json::Parse(JsonText, Root, OutError))
		{
			OutError = "voix_penelope.json : " + OutError;
			return false;
		}
		const Value* Lines = Root.Find("lignes");
		if (!Lines || !Lines->IsObject())
		{
			OutError = "voix_penelope.json : objet « lignes » manquant";
			return false;
		}
		for (size_t I = 0; I < Lines->MemberKeys.size(); ++I)
		{
			const Value* Duration = Lines->MemberValues[I].Find("duree_ms");
			if (!Duration || !Duration->IsInteger() || Duration->Integer <= 0 || Duration->Integer > 600000)
			{
				OutError = "voix_penelope.json : « duree_ms » invalide pour « " + Lines->MemberKeys[I] + " »";
				return false;
			}
			Out.push_back(VoiceDuration{ Ct::KeyToId(Lines->MemberKeys[I].c_str()), static_cast<uint32_t>(Duration->Integer) });
		}
		return true;
	}
}
