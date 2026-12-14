#include "UI/GameSettingsSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "TimerManager.h"
#include "UObject/Class.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogGameSettings, Log, All);

namespace
{
	static const TCHAR* Section = TEXT("Lamplighter.GameSettings");
	static const TCHAR* IniFile = *GGameUserSettingsIni;

	/** Internal render percentage used by the Performance preset (TSR reconstructs to native). */
	constexpr int32 PerformanceResolutionScale = 67;

	/** Minimum internal percentage offered by the custom slider. */
	constexpr int32 MinResolutionScale = 50;

	void SetIntCVar(const TCHAR* Name, const int32 Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			// GameSetting priority: a player's console value still wins, but the menu applies
			// over scalability defaults and over the previous preset.
			CVar->Set(Value, ECVF_SetByGameSetting);
		}
	}

	/** Load the DLSS Blueprint library without linking the project against the optional plugin. */
	UClass* FindDLSSLibraryClass()
	{
		static TWeakObjectPtr<UClass> Cached;
		if (Cached.IsValid())
		{
			return Cached.Get();
		}

		UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/DLSSBlueprint.DLSSLibrary"));
		if (!Class)
		{
			Class = LoadObject<UClass>(
				nullptr,
				TEXT("/Script/DLSSBlueprint.DLSSLibrary"),
				nullptr,
				LOAD_Quiet | LOAD_NoWarn);
		}
		Cached = Class;
		return Class;
	}

	bool QueryDLSSSupported()
	{
		UClass* Class = FindDLSSLibraryClass();
		if (!Class)
		{
			return false;
		}

		UFunction* Function = Class->FindFunctionByName(TEXT("IsDLSSSupported"));
		if (!Function)
		{
			return false;
		}

		struct FParameters
		{
			bool ReturnValue = false;
		} Parameters;

		Class->GetDefaultObject()->ProcessEvent(Function, &Parameters);
		return Parameters.ReturnValue;
	}

	void SetDLSSEnabled(const bool bEnabled)
	{
		if (UClass* Class = FindDLSSLibraryClass())
		{
			if (UFunction* Function = Class->FindFunctionByName(TEXT("EnableDLSS")))
			{
				struct FParameters
				{
					bool bEnabled = false;
				} Parameters;
				Parameters.bEnabled = bEnabled;
				Class->GetDefaultObject()->ProcessEvent(Function, &Parameters);
				return;
			}
		}

		// Fallback for a stripped build: the plugin's enable CVar performs the same switch.
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")))
		{
			CVar->Set(bEnabled ? 1 : 0, ECVF_SetByGameSetting);
		}
	}

	UClass* FindScriptClass(const TCHAR* Path)
	{
		UClass* Class = FindObject<UClass>(nullptr, Path);
		if (!Class)
		{
			Class = LoadObject<UClass>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn);
		}
		return Class;
	}

	UClass* FindStreamlineDLSSGClass()
	{
		static TWeakObjectPtr<UClass> Cached;
		if (!Cached.IsValid())
		{
			Cached = FindScriptClass(TEXT("/Script/StreamlineDLSSGBlueprint.StreamlineLibraryDLSSG"));
		}
		return Cached.Get();
	}

	UClass* FindStreamlineReflexClass()
	{
		static TWeakObjectPtr<UClass> Cached;
		if (!Cached.IsValid())
		{
			Cached = FindScriptClass(TEXT("/Script/StreamlineReflexBlueprint.StreamlineLibraryReflex"));
		}
		return Cached.Get();
	}

	bool QueryDLSSGSupported()
	{
		UClass* Class = FindStreamlineDLSSGClass();
		UFunction* Function = Class ? Class->FindFunctionByName(TEXT("IsDLSSGSupported")) : nullptr;
		if (!Function)
		{
			return false;
		}

		struct FParameters
		{
			bool ReturnValue = false;
		} Parameters;
		Class->GetDefaultObject()->ProcessEvent(Function, &Parameters);
		return Parameters.ReturnValue;
	}

	bool SetStreamlineMode(const TCHAR* ClassPath, const TCHAR* FunctionName, const uint8 Mode)
	{
		UClass* Class = FindScriptClass(ClassPath);
		UFunction* Function = Class ? Class->FindFunctionByName(FunctionName) : nullptr;
		if (!Function)
		{
			return false;
		}

		struct FParameters
		{
			uint8 Mode = 0;
		} Parameters;
		Parameters.Mode = Mode;
		Class->GetDefaultObject()->ProcessEvent(Function, &Parameters);
		return true;
	}

	bool GetDLSSGTiming(float& OutFramesPerSecond, int32& OutFramesPresented)
	{
		UClass* Class = FindStreamlineDLSSGClass();
		UFunction* Function = Class ? Class->FindFunctionByName(TEXT("GetDLSSGFrameTiming")) : nullptr;
		if (!Function)
		{
			return false;
		}

		struct FParameters
		{
			float FrameRateInHertz = 0.0f;
			int32 FramesPresented = 0;
		} Parameters;
		Class->GetDefaultObject()->ProcessEvent(Function, &Parameters);
		OutFramesPerSecond = Parameters.FrameRateInHertz;
		OutFramesPresented = Parameters.FramesPresented;
		return true;
	}
}

UGameSettingsSubsystem* UGameSettingsSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject) { return nullptr; }
	const UWorld* World = WorldContextObject->GetWorld();
	if (!World) { return nullptr; }
	UGameInstance* GI = World->GetGameInstance();
	return GI ? GI->GetSubsystem<UGameSettingsSubsystem>() : nullptr;
}

void UGameSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();

	// Streamline's DLSS-G support state can be unavailable during GameInstance initialization.
	// Retry after the RHI/swapchain and the plugin library are fully up.
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().SetTimer(
			FrameGenerationRetryTimer,
			FTimerDelegate::CreateUObject(this, &UGameSettingsSubsystem::RetryFrameGeneration),
			2.0f,
			true);
	}
}

void UGameSettingsSubsystem::Deinitialize()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(FrameGenerationRetryTimer);
	}
	Save();
	Super::Deinitialize();
}

void UGameSettingsSubsystem::RetryFrameGeneration()
{
	bool bSaved = false;
	GConfig->GetBool(Section, TEXT("FrameGeneration"), bSaved, IniFile);
	const bool bAvailable = IsFrameGenerationAvailable();

	UE_LOG(LogGameSettings, Log,
		TEXT("FrameGeneration retry %d: saved=%d available=%d"),
		FrameGenerationRetryCount + 1,
		bSaved ? 1 : 0,
		bAvailable ? 1 : 0);

	if (bSaved && bAvailable)
	{
		Settings.bFrameGeneration = true;
		Settings.Upscaler = 1;
		ApplyGraphicsSettings();
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			GameInstance->GetTimerManager().ClearTimer(FrameGenerationRetryTimer);
		}
		return;
	}

	if (++FrameGenerationRetryCount >= 5)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			GameInstance->GetTimerManager().ClearTimer(FrameGenerationRetryTimer);
		}
	}
}

void UGameSettingsSubsystem::Load()
{
	if (!GConfig) { return; }

	int32 IntVal = 0;
	bool BoolVal = false;
	float FloatVal = 0.f;

	if (GConfig->GetInt(Section, TEXT("RenderDistance"), IntVal, IniFile)) { Settings.RenderDistance = IntVal; }
	if (GConfig->GetBool(Section, TEXT("FastLeaves"), BoolVal, IniFile)) { Settings.bFastLeaves = BoolVal; }
	if (GConfig->GetFloat(Section, TEXT("WindStrength"), FloatVal, IniFile)) { Settings.WindStrength = FloatVal; }
	if (GConfig->GetBool(Section, TEXT("LeafParticles"), BoolVal, IniFile)) { Settings.bLeafParticles = BoolVal; }
	if (GConfig->GetInt(Section, TEXT("FOV"), IntVal, IniFile)) { Settings.FOV = IntVal; }
	if (GConfig->GetBool(Section, TEXT("MotionBlur"), BoolVal, IniFile)) { Settings.bMotionBlur = BoolVal; }

	if (GConfig->GetInt(Section, TEXT("GraphicsPreset"), IntVal, IniFile))
	{
		Settings.GraphicsPreset = static_cast<ELamplighterGraphicsPreset>(FMath::Clamp(IntVal, 0, 2));
	}
	else
	{
		// First run: pick the preset from the output resolution. 1440p and above default to
		// Performance so a fresh install is playable without opening the settings screen.
		FIntPoint ScreenResolution(0, 0);
		if (GEngine)
		{
			if (UGameUserSettings* UserSettings = GEngine->GetGameUserSettings())
			{
				ScreenResolution = UserSettings->GetScreenResolution();
			}
		}
		Settings.GraphicsPreset = DefaultPresetForHeight(ScreenResolution.Y);
		Settings.ResolutionScale = ResolutionScaleForPreset(Settings.GraphicsPreset);
	}
	if (GConfig->GetInt(Section, TEXT("ResolutionScale"), IntVal, IniFile)) { Settings.ResolutionScale = IntVal; }
	if (GConfig->GetInt(Section, TEXT("Upscaler"), IntVal, IniFile)) { Settings.Upscaler = IntVal; }
	if (GConfig->GetBool(Section, TEXT("FrameGeneration"), BoolVal, IniFile)) { Settings.bFrameGeneration = BoolVal; }

	if (GConfig->GetFloat(Section, TEXT("MouseSensitivity"), FloatVal, IniFile)) { Settings.MouseSensitivity = FloatVal; }
	if (GConfig->GetBool(Section, TEXT("Subtitles"), BoolVal, IniFile)) { Settings.bSubtitles = BoolVal; }
	if (GConfig->GetFloat(Section, TEXT("SubtitleSize"), FloatVal, IniFile)) { Settings.SubtitleSize = FloatVal; }
	if (GConfig->GetFloat(Section, TEXT("CameraShake"), FloatVal, IniFile)) { Settings.CameraShake = FloatVal; }

	if (GConfig->GetInt(Section, TEXT("ColourblindMode"), IntVal, IniFile)) { Settings.ColourblindMode = IntVal; }
	if (GConfig->GetBool(Section, TEXT("PauseInventory"), BoolVal, IniFile)) { Settings.bPauseInventory = BoolVal; }
	if (GConfig->GetBool(Section, TEXT("BulbFlickerMenus"), BoolVal, IniFile)) { Settings.bBulbFlickerMenus = BoolVal; }
	if (GConfig->GetBool(Section, TEXT("HUDBreathing"), BoolVal, IniFile)) { Settings.bHUDBreathing = BoolVal; }

	if (GConfig->GetFloat(Section, TEXT("UITextScale"), FloatVal, IniFile)) { Settings.UITextScale = FloatVal; }

	ApplyClamps();
	ApplyGraphicsSettings();
	ApplyAccessibilitySettings();
}

void UGameSettingsSubsystem::Save()
{
	if (!GConfig) { return; }

	GConfig->SetInt(Section, TEXT("RenderDistance"), Settings.RenderDistance, IniFile);
	GConfig->SetBool(Section, TEXT("FastLeaves"), Settings.bFastLeaves, IniFile);
	GConfig->SetFloat(Section, TEXT("WindStrength"), Settings.WindStrength, IniFile);
	GConfig->SetBool(Section, TEXT("LeafParticles"), Settings.bLeafParticles, IniFile);
	GConfig->SetInt(Section, TEXT("FOV"), Settings.FOV, IniFile);
	GConfig->SetBool(Section, TEXT("MotionBlur"), Settings.bMotionBlur, IniFile);

	GConfig->SetInt(Section, TEXT("GraphicsPreset"), static_cast<int32>(Settings.GraphicsPreset), IniFile);
	GConfig->SetInt(Section, TEXT("ResolutionScale"), Settings.ResolutionScale, IniFile);
	GConfig->SetInt(Section, TEXT("Upscaler"), Settings.Upscaler, IniFile);
	GConfig->SetBool(Section, TEXT("FrameGeneration"), Settings.bFrameGeneration, IniFile);

	GConfig->SetFloat(Section, TEXT("MouseSensitivity"), Settings.MouseSensitivity, IniFile);
	GConfig->SetBool(Section, TEXT("Subtitles"), Settings.bSubtitles, IniFile);
	GConfig->SetFloat(Section, TEXT("SubtitleSize"), Settings.SubtitleSize, IniFile);
	GConfig->SetFloat(Section, TEXT("CameraShake"), Settings.CameraShake, IniFile);

	GConfig->SetInt(Section, TEXT("ColourblindMode"), Settings.ColourblindMode, IniFile);
	GConfig->SetBool(Section, TEXT("PauseInventory"), Settings.bPauseInventory, IniFile);
	GConfig->SetBool(Section, TEXT("BulbFlickerMenus"), Settings.bBulbFlickerMenus, IniFile);
	GConfig->SetBool(Section, TEXT("HUDBreathing"), Settings.bHUDBreathing, IniFile);

	GConfig->SetFloat(Section, TEXT("UITextScale"), Settings.UITextScale, IniFile);

	GConfig->Flush(false, IniFile);

	OnSettingsChanged.Broadcast();
}

void UGameSettingsSubsystem::ApplyClamps()
{
	Settings.RenderDistance = FMath::Clamp(Settings.RenderDistance, 2, 64);
	Settings.WindStrength = FMath::Clamp(Settings.WindStrength, 0.0f, 2.0f);
	Settings.FOV = FMath::Clamp(Settings.FOV, 70, 110);
	Settings.MouseSensitivity = FMath::Clamp(Settings.MouseSensitivity, 0.2f, 3.0f);
	Settings.SubtitleSize = FMath::Clamp(Settings.SubtitleSize, 0.85f, 1.30f);
	Settings.CameraShake = FMath::Clamp(Settings.CameraShake, 0.0f, 1.0f);
	Settings.ColourblindMode = FMath::Clamp(Settings.ColourblindMode, 0, 3);
	Settings.UITextScale = FMath::Clamp(Settings.UITextScale, 0.85f, 1.30f);

	Settings.GraphicsPreset = static_cast<ELamplighterGraphicsPreset>(
		FMath::Clamp(static_cast<int32>(Settings.GraphicsPreset), 0, 2));
	Settings.ResolutionScale = FMath::Clamp(Settings.ResolutionScale, MinResolutionScale, 100);
	Settings.Upscaler = FMath::Clamp(Settings.Upscaler, 0, 3);
	if (!IsUpscalerAvailable(Settings.Upscaler))
	{
		UE_LOG(LogGameSettings, Warning,
			TEXT("Saved upscaler %d is not available; falling back to TSR."), Settings.Upscaler);
		Settings.Upscaler = 0;
	}

	Settings.bFrameGeneration = Settings.bFrameGeneration && IsFrameGenerationAvailable();
	if (Settings.bFrameGeneration)
	{
		// Frame Generation requires DLSS Super Resolution.
		Settings.Upscaler = 1;
	}

	if (Settings.GraphicsPreset == ELamplighterGraphicsPreset::Quality)
	{
		Settings.ResolutionScale = 100;
	}
	else if (Settings.GraphicsPreset == ELamplighterGraphicsPreset::Performance)
	{
		Settings.ResolutionScale = PerformanceResolutionScale;
	}
	else
	{
		Settings.GraphicsPreset = PresetForResolutionScale(Settings.ResolutionScale);
	}
}

// --- Typed setters (clamp + save + notify) ---

void UGameSettingsSubsystem::SetRenderDistance(int32 Value)
{
	Settings.RenderDistance = FMath::Clamp(Value, 2, 64);
	Save();
}

void UGameSettingsSubsystem::SetFastLeaves(bool Value)
{
	Settings.bFastLeaves = Value;
	Save();
}

void UGameSettingsSubsystem::SetWindStrength(float Value)
{
	Settings.WindStrength = FMath::Clamp(Value, 0.0f, 2.0f);
	Save();
}

void UGameSettingsSubsystem::SetLeafParticles(bool Value)
{
	Settings.bLeafParticles = Value;
	Save();
}

void UGameSettingsSubsystem::SetFOV(int32 Value)
{
	Settings.FOV = FMath::Clamp(Value, 70, 110);
	Save();
}

void UGameSettingsSubsystem::SetMotionBlur(bool Value)
{
	Settings.bMotionBlur = Value;
	Save();
}

int32 UGameSettingsSubsystem::ResolutionScaleForPreset(const ELamplighterGraphicsPreset Preset)
{
	switch (Preset)
	{
	case ELamplighterGraphicsPreset::Performance:
		return PerformanceResolutionScale;
	case ELamplighterGraphicsPreset::Quality:
	default:
		return 100;
	}
}

ELamplighterGraphicsPreset UGameSettingsSubsystem::PresetForResolutionScale(const int32 Scale)
{
	if (Scale >= 100)
	{
		return ELamplighterGraphicsPreset::Quality;
	}
	if (Scale == PerformanceResolutionScale)
	{
		return ELamplighterGraphicsPreset::Performance;
	}
	return ELamplighterGraphicsPreset::Custom;
}

ELamplighterGraphicsPreset UGameSettingsSubsystem::DefaultPresetForHeight(const int32 ScreenHeight)
{
	return ScreenHeight >= 1440
		? ELamplighterGraphicsPreset::Performance
		: ELamplighterGraphicsPreset::Quality;
}

void UGameSettingsSubsystem::SetGraphicsPreset(const ELamplighterGraphicsPreset Value)
{
	Settings.GraphicsPreset = Value;
	if (Value != ELamplighterGraphicsPreset::Custom)
	{
		Settings.ResolutionScale = ResolutionScaleForPreset(Value);
	}
	Save();
	ApplyGraphicsSettings();
}

void UGameSettingsSubsystem::SetResolutionScale(const int32 Value)
{
	Settings.ResolutionScale = FMath::Clamp(Value, MinResolutionScale, 100);
	Settings.GraphicsPreset = PresetForResolutionScale(Settings.ResolutionScale);
	Save();
	ApplyGraphicsSettings();
}

void UGameSettingsSubsystem::SetUpscaler(const int32 Value)
{
	const int32 Requested = FMath::Clamp(Value, 0, 3);
	if (!IsUpscalerAvailable(Requested))
	{
		UE_LOG(LogGameSettings, Warning,
			TEXT("Upscaler %d is not available in this build; keeping TSR (0)."), Requested);
		Settings.Upscaler = 0;
	}
	else
	{
		Settings.Upscaler = Requested;
	}

	if (Settings.Upscaler != 1 && Settings.bFrameGeneration)
	{
		UE_LOG(LogGameSettings, Log,
			TEXT("Frame Generation requires DLSS SR; disabling Frame Generation."));
		Settings.bFrameGeneration = false;
	}

	Save();
	ApplyGraphicsSettings();
}

void UGameSettingsSubsystem::SetFrameGeneration(const bool Value)
{
	const bool bEnable = Value && IsFrameGenerationAvailable();
	if (Value && !bEnable)
	{
		UE_LOG(LogGameSettings, Warning,
			TEXT("DLSS Frame Generation is not available on this machine."));
	}

	Settings.bFrameGeneration = bEnable;
	if (bEnable)
	{
		Settings.Upscaler = 1;
	}
	Save();
	ApplyGraphicsSettings();
}

bool UGameSettingsSubsystem::IsFrameGenerationAvailable()
{
	return QueryDLSSGSupported() && QueryDLSSSupported();
}

bool UGameSettingsSubsystem::GetFrameGenerationTiming(float& OutFramesPerSecond, int32& OutFramesPresented)
{
	return GetDLSSGTiming(OutFramesPerSecond, OutFramesPresented);
}

void UGameSettingsSubsystem::ApplyFrameGeneration()
{
	const bool bEnable =
		Settings.bFrameGeneration
		&& IsFrameGenerationAvailable()
		&& Settings.Upscaler == 1;

	UE_LOG(LogGameSettings, Log,
		TEXT("FrameGeneration: setting=%d available=%d upscaler=%d -> %d"),
		Settings.bFrameGeneration ? 1 : 0,
		IsFrameGenerationAvailable() ? 1 : 0,
		Settings.Upscaler,
		bEnable ? 1 : 0);

	// Reflex first so the latency marker is registered before DLSS-G starts presenting.
	SetStreamlineMode(
		TEXT("/Script/StreamlineReflexBlueprint.StreamlineLibraryReflex"),
		TEXT("SetReflexMode"),
		bEnable ? 1 : 0);

	// On2X = 17 in EStreamlineDLSSGMode; Off = 0. RTX 40 supports 2X, RTX 50 can go higher.
	SetStreamlineMode(
		TEXT("/Script/StreamlineDLSSGBlueprint.StreamlineLibraryDLSSG"),
		TEXT("SetDLSSGMode"),
		bEnable ? 17 : 0);

	// Direct fallback: these two CVars are what the library writes, and the Streamline plugin
	// reads them on the present path. Setting them here also covers a library init race.
	SetIntCVar(TEXT("r.Streamline.DLSSG.Enable"), bEnable ? 1 : 0);
	SetIntCVar(TEXT("r.Streamline.DLSSG.FramesToGenerate"), bEnable ? 1 : 0);
}

bool UGameSettingsSubsystem::IsUpscalerAvailable(const int32 InUpscaler)
{
	switch (InUpscaler)
	{
	case 1:
		// The plugin query also covers driver/OS/GPU support; the CVar is a stripped-build fallback.
		if (QueryDLSSSupported())
		{
			return true;
		}
		return IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")) != nullptr;

	case 2:
		return IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FSR.Enabled")) != nullptr;

	case 0:
	default:
		return true;
	}
}

int32 UGameSettingsSubsystem::FSRQualityModeForScale(const int32 Scale)
{
	if (Scale >= 100)
	{
		return 0; // Native AA
	}
	if (Scale >= 63)
	{
		return 1; // Quality (1.5x)
	}
	if (Scale >= 54)
	{
		return 2; // Balanced (1.7x)
	}
	if (Scale >= 40)
	{
		return 3; // Performance (2.0x)
	}
	return 4; // Ultra Performance (3.0x)
}

void UGameSettingsSubsystem::ApplyGraphicsSettings()
{
	// All three upscalers are temporal: keep the engine in TSR mode so the plugin can replace
	// the temporal upscale pass. The internal percentage drives TSR and DLSS; FSR maps it to a
	// quality mode and ignores the screen percentage.
	SetIntCVar(TEXT("r.TemporalAA.Upsampling"), 1);

	const int32 Scale = FMath::Clamp(Settings.ResolutionScale, MinResolutionScale, 100);
	const int32 EffectiveUpscaler = IsUpscalerAvailable(Settings.Upscaler) ? Settings.Upscaler : 0;

	// Only one external temporal upscaler may be active at a time.
	SetIntCVar(TEXT("r.FidelityFX.FSR.Enabled"), 0);
	SetDLSSEnabled(false);
	SetIntCVar(TEXT("r.NGX.DLSS.Enable"), 0);

	switch (EffectiveUpscaler)
	{
	case 1:
		SetIntCVar(TEXT("r.AntiAliasingMethod"), 4);
		SetIntCVar(TEXT("r.ScreenPercentage"), Scale);
		SetDLSSEnabled(true);
		SetIntCVar(TEXT("r.NGX.DLSS.Enable"), 1);
		break;

	case 2:
		SetIntCVar(TEXT("r.AntiAliasingMethod"), 4);
		SetIntCVar(TEXT("r.ScreenPercentage"), Scale);
		SetIntCVar(TEXT("r.FidelityFX.FSR.QualityMode"), FSRQualityModeForScale(Scale));
		SetIntCVar(TEXT("r.FidelityFX.FSR.Enabled"), 1);
		break;

	case 3:
		// Native TAA: ~1.6 ms cheaper than TSR at 1440p, at the cost of more aliasing/ghosting.
		SetIntCVar(TEXT("r.AntiAliasingMethod"), 2);
		SetIntCVar(TEXT("r.ScreenPercentage"), Scale);
		break;

	default:
		SetIntCVar(TEXT("r.AntiAliasingMethod"), 4);
		SetIntCVar(TEXT("r.ScreenPercentage"), Scale);
		break;
	}

	ApplyFrameGeneration();
}

void UGameSettingsSubsystem::SetMouseSensitivity(float Value)
{
	Settings.MouseSensitivity = FMath::Clamp(Value, 0.2f, 3.0f);
	Save();
}

void UGameSettingsSubsystem::SetSubtitles(bool Value)
{
	Settings.bSubtitles = Value;
	Save();
}

void UGameSettingsSubsystem::SetSubtitleSize(float Value)
{
	Settings.SubtitleSize = FMath::Clamp(Value, 0.85f, 1.30f);
	Save();
}

void UGameSettingsSubsystem::SetCameraShake(float Value)
{
	Settings.CameraShake = FMath::Clamp(Value, 0.0f, 1.0f);
	Save();
}

void UGameSettingsSubsystem::SetColourblindMode(int32 Value)
{
	Settings.ColourblindMode = FMath::Clamp(Value, 0, 3);
	Save();
}

void UGameSettingsSubsystem::SetPauseInventory(bool Value)
{
	Settings.bPauseInventory = Value;
	Save();
}

void UGameSettingsSubsystem::SetBulbFlickerMenus(bool Value)
{
	Settings.bBulbFlickerMenus = Value;
	Save();
}

void UGameSettingsSubsystem::SetHUDBreathing(bool Value)
{
	Settings.bHUDBreathing = Value;
	Save();
}

void UGameSettingsSubsystem::SetUITextScale(float Value)
{
	Settings.UITextScale = FMath::Clamp(Value, 0.85f, 1.30f);
	ApplyAccessibilitySettings();
	Save();
}

void UGameSettingsSubsystem::ApplyAccessibilitySettings()
{
	// Slate's application scale is the runtime DPI/text scale; UMG inherits it immediately.
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetApplicationScale(Settings.UITextScale);
	}
}
