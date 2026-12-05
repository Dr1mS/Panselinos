// Pansélinos - Télémétrie de playtest (lot E0-11) : journal de session.
// C++17 pur. Voir Public/Telemetry/PanTelemetry.h et docs/playtest/journal.md.
#include "Telemetry/PanTelemetry.h"

#include <cmath>
#include <cstdio>
#include <utility>

namespace Pan::Telemetry
{
	using Contracts::GameEvent;
	using Contracts::GameEventType;

	namespace
	{
		/** Entier en texte, sans dépendre de la locale. */
		std::string Int(int64_t V)
		{
			char Buf[32];
			std::snprintf(Buf, sizeof(Buf), "%lld", static_cast<long long>(V));
			return Buf;
		}

		std::string UInt(uint64_t V)
		{
			char Buf[32];
			std::snprintf(Buf, sizeof(Buf), "%llu", static_cast<unsigned long long>(V));
			return Buf;
		}

		/** Position en mm entiers : pas de virgule, donc pas de souci de locale. */
		std::string Mm(double Meters)
		{
			if (!std::isfinite(Meters)) return "null";
			return Int(static_cast<int64_t>(std::llround(Meters * 1000.0)));
		}

		/** Jalons : le journal est poussé sur le disque juste après. */
		bool IsMilestone(GameEventType Type)
		{
			switch (Type)
			{
			case GameEventType::SessionStarted:
			case GameEventType::PlayerJoined:
			case GameEventType::PlayerLeft:
			case GameEventType::FirstSquareMeter:
			case GameEventType::CleanedAreaMilestone:
			case GameEventType::PurchaseCompleted:
			case GameEventType::ToolUnlocked:
			case GameEventType::MachineUnlocked:
			case GameEventType::ObjectiveCompleted:
				return true;
			default:
				return false;
			}
		}
	}

	SessionRecorder::SessionRecorder(ILogWriter& InWriter, std::function<int64_t()> InNowMs, ActivitySettings InSettings)
		: Writer(InWriter), NowMs(std::move(InNowMs)), Settings(InSettings)
	{
	}

	int64_t SessionRecorder::ElapsedMs() const
	{
		return bBegun ? NowMs() - StartMs : 0;
	}

	std::string SessionRecorder::JsonString(const std::string& Text)
	{
		std::string Out;
		Out.reserve(Text.size() + 2);
		Out += '"';
		for (const char C : Text)
		{
			const unsigned char U = static_cast<unsigned char>(C);
			switch (C)
			{
			case '"': Out += "\\\""; break;
			case '\\': Out += "\\\\"; break;
			case '\n': Out += "\\n"; break;
			case '\r': Out += "\\r"; break;
			case '\t': Out += "\\t"; break;
			default:
				if (U < 0x20)
				{
					char Buf[8];
					std::snprintf(Buf, sizeof(Buf), "\\u%04x", static_cast<unsigned>(U));
					Out += Buf;
				}
				else
				{
					Out += C;  // UTF-8 transmis tel quel
				}
			}
		}
		Out += '"';
		return Out;
	}

	void SessionRecorder::Begin(const SessionInfo& Info)
	{
		if (bBegun) return;
		bBegun = true;
		Session = Info;
		StartMs = NowMs();
		LastSampleMs = -1;
		NextActivityLineMs = Settings.ActivityLinePeriodMs;

		std::string L = "{\"tr\":0,\"ev\":\"entete\",\"format\":" + Int(kLogFormat);
		L += ",\"contrats\":" + Int(Contracts::kVersion);
		L += ",\"session\":" + JsonString(Info.SessionKey);
		L += ",\"debut_utc\":" + JsonString(Info.StartUtc);
		L += ",\"build\":" + JsonString(Info.Build);
		L += ",\"carte\":" + JsonString(Info.Map);
		L += ",\"joueur_local\":" + UInt(Info.LocalPlayer);
		L += std::string(",\"hote\":") + (Info.bIsHost ? "true" : "false");
		L += ",\"joueurs\":" + UInt(Info.PlayersAtStart);
		L += ",\"reglages\":{\"vitesse_deplacement_mm_s\":" + Int(Settings.MovingSpeedMmPerS);
		L += ",\"delai_action_ms\":" + Int(Settings.ActionGraceMs);
		L += ",\"trou_max_ms\":" + Int(Settings.MaxSampleGapMs) + "}}";
		Writer.WriteLine(L);
		Writer.Flush();
	}

	bool SessionRecorder::IsLocalAction(const GameEvent& Event) const
	{
		if (Event.Player != Session.LocalPlayer) return false;
		switch (Event.Type)
		{
		case GameEventType::ToolEquipped:
		case GameEventType::ToolActionStarted:
		case GameEventType::ToolActionStopped:
		case GameEventType::DepotUnloaded:
		case GameEventType::SaleCompleted:
		case GameEventType::PurchaseCompleted:
		case GameEventType::PurchaseRefused:
		case GameEventType::HeritageScanned:
			return true;
		default:
			return false;
		}
	}

	void SessionRecorder::OnGameEvent(const GameEvent& Event)
	{
		if (!IsRecording()) return;
		const int64_t Now = ElapsedMs();

		if (Event.Player == Session.LocalPlayer)
		{
			if (Event.Type == GameEventType::ToolActionStarted) bToolActive = true;
			if (Event.Type == GameEventType::ToolActionStopped) bToolActive = false;
		}
		if (IsLocalAction(Event)) LastActionMs = Now;

		const Contracts::GameEventInfo* Info = Contracts::FindGameEventInfo(Event.Type);
		const std::string Name = Info ? Info->Name : "inconnu_" + Int(static_cast<int64_t>(Event.Type));

		std::string L = "{\"tr\":" + Int(Now) + ",\"ev\":" + JsonString(Name);
		L += ",\"t\":" + Int(Event.TimeMs);
		L += ",\"j\":" + UInt(Event.Player);
		L += ",\"v\":" + Int(Event.Value);
		L += ",\"r\":" + UInt(Event.Ref);
		if (Event.bHasWhere)
		{
			L += ",\"pos_mm\":[" + Mm(Event.Where.X) + "," + Mm(Event.Where.Y) + "," + Mm(Event.Where.Z) + "]";
		}
		L += "}";
		Writer.WriteLine(L);
		if (IsMilestone(Event.Type)) Writer.Flush();
	}

	void SessionRecorder::OnInput(const char* KeyName)
	{
		if (!IsRecording() || !KeyName || !*KeyName) return;
		int64_t& Count = KeyPresses[KeyName];
		if (++Count == 1)
		{
			Writer.WriteLine("{\"tr\":" + Int(ElapsedMs()) + ",\"ev\":\"touche\",\"nom\":" + JsonString(KeyName) +
				",\"distinctes\":" + Int(static_cast<int64_t>(KeyPresses.size())) + "}");
		}
	}

	void SessionRecorder::SampleLocalPlayer(int32_t SpeedMmPerS, int32_t FramesSinceLastSample)
	{
		if (!IsRecording()) return;
		const int64_t Now = ElapsedMs();
		if (LastSampleMs >= 0 && Now > LastSampleMs)
		{
			const int64_t Dt = Now - LastSampleMs;
			if (Dt > Settings.MaxSampleGapMs)
			{
				Totals.AbsentMs += Dt;
			}
			else if (bToolActive || Now - LastActionMs <= Settings.ActionGraceMs)
			{
				Totals.ActionMs += Dt;
			}
			else if (SpeedMmPerS >= Settings.MovingSpeedMmPerS)
			{
				Totals.MovingIdleMs += Dt;
			}
			else
			{
				Totals.StillIdleMs += Dt;
			}

			if (FramesSinceLastSample >= 0 && Dt <= Settings.MaxSampleGapMs)
			{
				const int32_t Fps = static_cast<int32_t>((static_cast<int64_t>(FramesSinceLastSample) * 1000 + Dt / 2) / Dt);
				Totals.Frames += FramesSinceLastSample;
				Totals.FramesMs += Dt;
				if (Totals.MinFps < 0 || Fps < Totals.MinFps) Totals.MinFps = Fps;
				if (Fps < 60) Totals.Below60Ms += Dt;
				if (Fps < 30) Totals.Below30Ms += Dt;
			}
		}
		LastSampleMs = Now;

		if (Settings.ActivityLinePeriodMs > 0 && Now >= NextActivityLineMs)
		{
			WriteActivityLine("activite");
			Writer.Flush();
			while (NextActivityLineMs <= Now) NextActivityLineMs += Settings.ActivityLinePeriodMs;
		}
	}

	std::string SessionRecorder::ActivityJson() const
	{
		return "{\"action_ms\":" + Int(Totals.ActionMs) +
			",\"deplacement_sans_action_ms\":" + Int(Totals.MovingIdleMs) +
			",\"immobile_sans_action_ms\":" + Int(Totals.StillIdleMs) +
			",\"absent_ms\":" + Int(Totals.AbsentMs) +
			",\"images\":" + Int(Totals.Frames) +
			",\"images_ms\":" + Int(Totals.FramesMs) +
			",\"ips_min\":" + Int(Totals.MinFps) +
			",\"sous_60_ips_ms\":" + Int(Totals.Below60Ms) +
			",\"sous_30_ips_ms\":" + Int(Totals.Below30Ms) + "}";
	}

	void SessionRecorder::WriteActivityLine(const char* Kind)
	{
		Writer.WriteLine("{\"tr\":" + Int(ElapsedMs()) + ",\"ev\":\"" + Kind + "\",\"activite\":" + ActivityJson() + "}");
	}

	void SessionRecorder::End()
	{
		if (!IsRecording()) return;
		std::string KeysJson = "{";
		bool bFirst = true;
		for (const auto& [Name, Count] : KeyPresses)
		{
			if (!bFirst) KeysJson += ",";
			bFirst = false;
			KeysJson += JsonString(Name) + ":" + Int(Count);
		}
		KeysJson += "}";
		Writer.WriteLine("{\"tr\":" + Int(ElapsedMs()) + ",\"ev\":\"fin\",\"activite\":" + ActivityJson() + ",\"touches\":" + KeysJson + "}");
		Writer.Flush();
		bEnded = true;
	}
}
