// Pansélinos - Télémétrie de playtest (lot E0-11) : colle Unreal.
// Compilée seulement à l'intégration (fil POC) : la garder courte.
#include "Telemetry/PanTelemetrySubsystem.h"

#include "Telemetry/PanTelemetry.h"

#include "Engine/GameInstance.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** Journal sur disque. IPlatformFile accepte les chemins accentués du dossier du projet. */
	class FPanFileLogWriter final : public Pan::Telemetry::ILogWriter
	{
	public:
		explicit FPanFileLogWriter(IFileHandle* InHandle) : Handle(InHandle) {}

		virtual void WriteLine(const std::string& Line) override
		{
			if (!Handle) return;
			Handle->Write(reinterpret_cast<const uint8*>(Line.data()), static_cast<int64>(Line.size()));
			const uint8 NewLine = '\n';
			Handle->Write(&NewLine, 1);
		}

		virtual void Flush() override
		{
			if (Handle) Handle->Flush();
		}

	private:
		TUniquePtr<IFileHandle> Handle;
	};

	/** Touches et boutons du joueur local. Ne consomme rien : renvoie toujours false. */
	class FPanTelemetryInputProcessor final : public IInputProcessor
	{
	public:
		explicit FPanTelemetryInputProcessor(Pan::Telemetry::SessionRecorder& InRecorder) : Recorder(InRecorder) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			if (!InKeyEvent.IsRepeat()) Record(InKeyEvent.GetKey());
			return false;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			Record(MouseEvent.GetEffectingButton());
			return false;
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("PanTelemetry"); }

	private:
		void Record(const FKey& Key)
		{
			const FTCHARToUTF8 Name(*Key.GetFName().ToString());
			Recorder.OnInput(Name.Get());
		}

		Pan::Telemetry::SessionRecorder& Recorder;
	};
}

void UPanTelemetrySubsystem::StartSession(const FString& SessionKey, const FString& MapName, uint32 LocalPlayerId, bool bIsHost, uint32 PlayersAtStart)
{
	if (Recorder || FParse::Param(FCommandLine::Get(), TEXT("PanNoTelemetry")))
	{
		return;
	}

	const FDateTime Now = FDateTime::UtcNow();
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Telemetry");
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.CreateDirectoryTree(*Dir);
	LogPath = Dir / FString::Printf(TEXT("session_%s_%u.jsonl"), *Now.ToString(TEXT("%Y%m%d-%H%M%S")), FPlatformProcess::GetCurrentProcessId());
	IFileHandle* Handle = PlatformFile.OpenWrite(*LogPath, /*bAppend*/ false, /*bAllowRead*/ true);
	if (!Handle)
	{
		UE_LOG(LogTemp, Warning, TEXT("Télémétrie : impossible d'ouvrir %s"), *LogPath);
		return;
	}

	Writer = MakeUnique<FPanFileLogWriter>(Handle);
	SessionStartSeconds = FPlatformTime::Seconds();
	const double Start = SessionStartSeconds;
	Recorder = MakeUnique<Pan::Telemetry::SessionRecorder>(*Writer, [Start]()
	{
		return static_cast<int64_t>((FPlatformTime::Seconds() - Start) * 1000.0);
	});

	Pan::Telemetry::SessionInfo Info;
	Info.SessionKey = TCHAR_TO_UTF8(*SessionKey);
	Info.StartUtc = TCHAR_TO_UTF8(*Now.ToIso8601());
	Info.Build = TCHAR_TO_UTF8(FApp::GetBuildVersion());
	Info.Map = TCHAR_TO_UTF8(*MapName);
	Info.LocalPlayer = LocalPlayerId;
	Info.bIsHost = bIsHost;
	Info.PlayersAtStart = PlayersAtStart;
	Recorder->Begin(Info);

	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FPanTelemetryInputProcessor>(*Recorder);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
	// Appelé à chaque image : compte les images, échantillonne une fois par seconde.
	LastSampleSeconds = FPlatformTime::Seconds();
	FramesSinceSample = 0;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPanTelemetrySubsystem::TickSample), 0.0f);
	UE_LOG(LogTemp, Log, TEXT("Télémétrie : journal %s"), *LogPath);
}

bool UPanTelemetrySubsystem::TickSample(float DeltaTime)
{
	if (!Recorder || !Recorder->IsRecording())
	{
		return true;
	}
	++FramesSinceSample;
	const double NowSeconds = FPlatformTime::Seconds();
	if (NowSeconds - LastSampleSeconds < 1.0)
	{
		return true;
	}
	LastSampleSeconds = NowSeconds;
	int32 SpeedMmPerS = 0;
	const UGameInstance* GameInstance = GetGameInstance();
	const APlayerController* PC = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
	if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		SpeedMmPerS = static_cast<int32>(Pawn->GetVelocity().Size() * 10.0);  // cm/s -> mm/s
	}
	Recorder->SampleLocalPlayer(SpeedMmPerS, FramesSinceSample);
	FramesSinceSample = 0;
	return true;
}

void UPanTelemetrySubsystem::EndSession()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	if (InputProcessor.IsValid())
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		}
		InputProcessor.Reset();
	}
	if (Recorder)
	{
		Recorder->End();
	}
}

void UPanTelemetrySubsystem::Deinitialize()
{
	EndSession();
	Recorder.Reset();
	Writer.Reset();
	Super::Deinitialize();
}

Pan::Contracts::IGameEventSink* UPanTelemetrySubsystem::GetEventSink() const
{
	return Recorder.Get();
}

bool UPanTelemetrySubsystem::IsRecording() const
{
	return Recorder && Recorder->IsRecording();
}
