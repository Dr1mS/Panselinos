// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuTuningTargets.h.
#include "PanDevMenuTuningTargets.h"

#include "DevMenu/PanDevMenuTuning.h"

#include "Cesium3DTileset.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "UObject/UnrealType.h"

namespace PanDevMenuTuningTargetsLocal
{
	using Pan::DevMenu::TuningDef;
	using Pan::DevMenu::TuningTarget;

	constexpr double kEpsilon = 1e-6;
	const TCHAR* const kMoonParameters = TEXT("/Game/Regolith/MPC_Lune.MPC_Lune");

	TMap<FString, double>& CVarDefaults()
	{
		static TMap<FString, double> Map;
		return Map;
	}

	// --- Variables de console ---

	IConsoleVariable* FindCVar(const TuningDef& Def)
	{
		return IConsoleManager::Get().FindConsoleVariable(UTF8_TO_TCHAR(Def.TargetName));
	}

	// --- Propriétés d'acteurs : « Classe.Propriété », classe sans son préfixe A ---

	struct FPropTarget
	{
		UClass* Class = nullptr;
		FProperty* Property = nullptr;
	};

	bool FindProp(const TuningDef& Def, FPropTarget& Out)
	{
		const FString Full = UTF8_TO_TCHAR(Def.TargetName);
		FString ClassName, PropName;
		if (!Full.Split(TEXT("."), &ClassName, &PropName))
		{
			return false;
		}
		Out.Class = FindFirstObject<UClass>(*ClassName, EFindFirstObjectOptions::NativeFirst);
		if (!Out.Class)
		{
			return false;
		}
		Out.Property = FindFProperty<FProperty>(Out.Class, *PropName);
		return Out.Property != nullptr;
	}

	bool ActorWanted(AActor* Actor)
	{
		// Contrôleurs : seulement ceux de cette machine (l'hôte a aussi ceux des clients).
		if (const APlayerController* PC = Cast<APlayerController>(Actor))
		{
			return PC->IsLocalController();
		}
		return IsValid(Actor);
	}

	bool GetProp(const FPropTarget& T, const void* Container, double& Out)
	{
		const void* Ptr = T.Property->ContainerPtrToValuePtr<void>(Container);
		if (const FBoolProperty* B = CastField<FBoolProperty>(T.Property))
		{
			Out = B->GetPropertyValue(Ptr) ? 1.0 : 0.0;
			return true;
		}
		if (const FNumericProperty* N = CastField<FNumericProperty>(T.Property))
		{
			Out = N->IsFloatingPoint() ? N->GetFloatingPointPropertyValue(Ptr) : double(N->GetSignedIntPropertyValue(Ptr));
			return true;
		}
		return false;
	}

	void SetProp(const FPropTarget& T, void* Container, double V)
	{
		void* Ptr = T.Property->ContainerPtrToValuePtr<void>(Container);
		if (const FBoolProperty* B = CastField<FBoolProperty>(T.Property))
		{
			B->SetPropertyValue(Ptr, V >= 0.5);
		}
		else if (const FNumericProperty* N = CastField<FNumericProperty>(T.Property))
		{
			if (N->IsFloatingPoint())
			{
				N->SetFloatingPointPropertyValue(Ptr, V);
			}
			else
			{
				N->SetIntPropertyValue(Ptr, int64(FMath::RoundToDouble(V)));
			}
		}
	}

	// --- Paramètres de MPC_Lune ---

	UMaterialParameterCollectionInstance* FindMpc(UWorld* World, const TuningDef& Def, FName& OutName)
	{
		static TWeakObjectPtr<UMaterialParameterCollection> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UMaterialParameterCollection>(nullptr, kMoonParameters);
		}
		UMaterialParameterCollection* Collection = Cached.Get();
		OutName = FName(UTF8_TO_TCHAR(Def.TargetName));
		if (!Collection || !World || !Collection->GetScalarParameterByName(OutName))
		{
			return nullptr;
		}
		return World->GetParameterCollectionInstance(Collection);
	}
}

bool FPanTuningTargets::Read(UWorld* World, const Pan::DevMenu::TuningDef& Def, double& Out)
{
	using namespace PanDevMenuTuningTargetsLocal;
	if (!World)
	{
		return false;
	}
	switch (Def.Target)
	{
	case TuningTarget::ConsoleVar:
		if (IConsoleVariable* Var = FindCVar(Def))
		{
			Out = Var->GetFloat();
			return true;
		}
		return false;
	case TuningTarget::Property:
	{
		FPropTarget T;
		if (!FindProp(Def, T))
		{
			return false;
		}
		for (TActorIterator<AActor> It(World, T.Class); It; ++It)
		{
			if (ActorWanted(*It) && GetProp(T, *It, Out))
			{
				return true;
			}
		}
		return false;
	}
	case TuningTarget::MaterialParam:
	{
		FName Name;
		UMaterialParameterCollectionInstance* Instance = FindMpc(World, Def, Name);
		float V = 0.f;
		if (Instance && Instance->GetScalarParameterValue(Name, V))
		{
			Out = V;
			return true;
		}
		return false;
	}
	case TuningTarget::Special:
		if (FCStringAnsi::Strcmp(Def.TargetName, "cesium_sse") == 0)
		{
			for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
			{
				Out = It->GetMaximumScreenSpaceError();
				return true;
			}
		}
		return false;
	}
	return false;
}

bool FPanTuningTargets::ReadDefault(UWorld* World, const Pan::DevMenu::TuningDef& Def, double& Out)
{
	using namespace PanDevMenuTuningTargetsLocal;
	if (Def.Target != TuningTarget::ConsoleVar)
	{
		return Read(World, Def, Out);
	}
	const FString Key = UTF8_TO_TCHAR(Def.TargetName);
	if (const double* Known = CVarDefaults().Find(Key))
	{
		Out = *Known;
		return true;
	}
	if (!Read(World, Def, Out))
	{
		return false;
	}
	CVarDefaults().Add(Key, Out);
	return true;
}

bool FPanTuningTargets::Write(UWorld* World, const Pan::DevMenu::TuningDef& Def, double Value)
{
	using namespace PanDevMenuTuningTargetsLocal;
	double Current = 0.0;
	if (!Read(World, Def, Current))
	{
		return false;
	}
	if (FMath::Abs(Current - Value) <= kEpsilon)
	{
		return true;
	}
	switch (Def.Target)
	{
	case TuningTarget::ConsoleVar:
		if (IConsoleVariable* Var = FindCVar(Def))
		{
			Var->Set(*FString::SanitizeFloat(Value), ECVF_SetByConsole);
		}
		return true;
	case TuningTarget::Property:
	{
		FPropTarget T;
		if (FindProp(Def, T))
		{
			for (TActorIterator<AActor> It(World, T.Class); It; ++It)
			{
				if (ActorWanted(*It))
				{
					SetProp(T, *It, Value);
				}
			}
		}
		return true;
	}
	case TuningTarget::MaterialParam:
	{
		FName Name;
		if (UMaterialParameterCollectionInstance* Instance = FindMpc(World, Def, Name))
		{
			Instance->SetScalarParameterValue(Name, float(Value));
		}
		return true;
	}
	case TuningTarget::Special:
		if (FCStringAnsi::Strcmp(Def.TargetName, "cesium_sse") == 0)
		{
			for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
			{
				It->SetMaximumScreenSpaceError(Value);
			}
		}
		return true;
	}
	return false;
}
