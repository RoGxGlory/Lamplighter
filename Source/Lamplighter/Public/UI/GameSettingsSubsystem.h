// LAMPLIGHTER — game settings subsystem: the single writer of [Lamplighter.GameSettings].
//
// WorldGenerator used to call GConfig->Set* + Flush directly against
// GGameUserSettingsIni, racing with UGameUserSettings::SaveSettings. This
// subsystem is now the only code path that touches that file for game settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameSettingsSubsystem.generated.h"

/**
 * Player-facing graphics preset. Quality keeps the authored native-resolution look; Performance
 * reconstructs from a lower internal resolution with TSR. Custom is selected automatically when
 * the player moves the internal-resolution slider off a preset value.
 */
UENUM(BlueprintType)
enum class ELamplighterGraphicsPreset : uint8
{
	Quality UMETA(DisplayName = "Quality (native)"),
	Performance UMETA(DisplayName = "Performance (TSR)"),
	Custom UMETA(DisplayName = "Custom")
};

/** All game settings persisted in [Lamplighter.GameSettings]. */
USTRUCT(BlueprintType)
struct FGameSettings
{
	GENERATED_BODY()

	// --- Graphics ---
	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	int32 RenderDistance = 8;

	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	bool bFastLeaves = true;

	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	float WindStrength = 1.0f;

	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	bool bLeafParticles = true;

	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	int32 FOV = 90;

	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	bool bMotionBlur = false;

	/** Quality = native 100 %, Performance = TSR 67 %, Custom = player-selected scale. */
	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	ELamplighterGraphicsPreset GraphicsPreset = ELamplighterGraphicsPreset::Quality;

	/** Internal render percentage before temporal upscaling (50..100). */
	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	int32 ResolutionScale = 100;

	/** 0 = TSR (built in), 1 = NVIDIA DLSS, 2 = AMD FSR, 3 = TAA (native, cheaper AA). */
	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	int32 Upscaler = 0;

	/** DLSS Frame Generation. Requires DLSS Super Resolution; doubles presented frames on RTX 40. */
	UPROPERTY(BlueprintReadWrite, Category = "Graphics")
	bool bFrameGeneration = false;

	// --- Gameplay ---
	UPROPERTY(BlueprintReadWrite, Category = "Gameplay")
	float MouseSensitivity = 1.0f;

	UPROPERTY(BlueprintReadWrite, Category = "Gameplay")
	bool bSubtitles = true;

	UPROPERTY(BlueprintReadWrite, Category = "Gameplay")
	float SubtitleSize = 1.0f;

	UPROPERTY(BlueprintReadWrite, Category = "Gameplay")
	float CameraShake = 1.0f;

	// --- Accessibility ---
	UPROPERTY(BlueprintReadWrite, Category = "Accessibility")
	int32 ColourblindMode = 0; // 0=Off, 1=Deuteranopia, 2=Protanopia, 3=Tritanopia

	UPROPERTY(BlueprintReadWrite, Category = "Accessibility")
	bool bPauseInventory = false; // assist toggle

	UPROPERTY(BlueprintReadWrite, Category = "Accessibility")
	bool bBulbFlickerMenus = true;

	UPROPERTY(BlueprintReadWrite, Category = "Accessibility")
	bool bHUDBreathing = true;

	// --- UI ---
	UPROPERTY(BlueprintReadWrite, Category = "UI")
	float UITextScale = 1.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGameSettingsChanged);

UCLASS()
class LAMPLIGHTER_API UGameSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Load settings from ini (called on init). */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void Load();

	/** Persist settings to ini. The ONLY writer of [Lamplighter.GameSettings]. */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void Save();

	/** The live settings struct. Mutate then call Save() (or use the typed setters). */
	UFUNCTION(BlueprintPure, Category = "Settings")
	const FGameSettings& GetSettings() const { return Settings; }

	UFUNCTION(BlueprintPure, Category = "Settings")
	FGameSettings& GetMutableSettings() { return Settings; }

	// --- Typed accessors (used by WorldGenerator and other consumers) ---

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetRenderDistance() const { return Settings.RenderDistance; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetRenderDistance(int32 Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	bool GetFastLeaves() const { return Settings.bFastLeaves; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetFastLeaves(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	float GetWindStrength() const { return Settings.WindStrength; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetWindStrength(float Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	bool GetLeafParticles() const { return Settings.bLeafParticles; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetLeafParticles(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetFOV() const { return Settings.FOV; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetFOV(int32 Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	bool GetMotionBlur() const { return Settings.bMotionBlur; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetMotionBlur(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	ELamplighterGraphicsPreset GetGraphicsPreset() const { return Settings.GraphicsPreset; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetGraphicsPreset(ELamplighterGraphicsPreset Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetResolutionScale() const { return Settings.ResolutionScale; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetResolutionScale(int32 Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetUpscaler() const { return Settings.Upscaler; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetUpscaler(int32 Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	bool GetFrameGeneration() const { return Settings.bFrameGeneration; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetFrameGeneration(bool Value);

	/** DLSS Frame Generation requires an RTX 40/50 GPU, the Streamline plugin and DLSS SR. */
	static bool IsFrameGenerationAvailable();

	/** Presented FPS and frames presented, including generated frames; false when unavailable. */
	static bool GetFrameGenerationTiming(float& OutFramesPerSecond, int32& OutFramesPresented);

	/** Push the graphics fields to the renderer (TSR/DLSS/FSR + screen percentage). */
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void ApplyGraphicsSettings();

	/** True when the upscaler plugin is loaded and supported on this machine (0 = TSR always true). */
	static bool IsUpscalerAvailable(int32 InUpscaler);

	/** FSR quality mode (0 Native AA, 1 Quality, 2 Balanced, 3 Performance, 4 Ultra Performance). */
	static int32 FSRQualityModeForScale(int32 Scale);

	/** Pure mapping used by the settings UI and by automation tests. */
	static int32 ResolutionScaleForPreset(ELamplighterGraphicsPreset Preset);
	static ELamplighterGraphicsPreset PresetForResolutionScale(int32 Scale);

	/** First-run default: Performance at 1440p and above, Quality below. */
	static ELamplighterGraphicsPreset DefaultPresetForHeight(int32 ScreenHeight);

	UFUNCTION(BlueprintPure, Category = "Settings|Gameplay")
	float GetMouseSensitivity() const { return Settings.MouseSensitivity; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Gameplay")
	void SetMouseSensitivity(float Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Gameplay")
	bool GetSubtitles() const { return Settings.bSubtitles; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Gameplay")
	void SetSubtitles(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Gameplay")
	float GetSubtitleSize() const { return Settings.SubtitleSize; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Gameplay")
	void SetSubtitleSize(float Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Gameplay")
	float GetCameraShake() const { return Settings.CameraShake; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Gameplay")
	void SetCameraShake(float Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Accessibility")
	int32 GetColourblindMode() const { return Settings.ColourblindMode; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Accessibility")
	void SetColourblindMode(int32 Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Accessibility")
	bool GetPauseInventory() const { return Settings.bPauseInventory; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Accessibility")
	void SetPauseInventory(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Accessibility")
	bool GetBulbFlickerMenus() const { return Settings.bBulbFlickerMenus; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Accessibility")
	void SetBulbFlickerMenus(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|Accessibility")
	bool GetHUDBreathing() const { return Settings.bHUDBreathing; }
	UFUNCTION(BlueprintCallable, Category = "Settings|Accessibility")
	void SetHUDBreathing(bool Value);

	UFUNCTION(BlueprintPure, Category = "Settings|UI")
	float GetUITextScale() const { return Settings.UITextScale; }
	UFUNCTION(BlueprintCallable, Category = "Settings|UI")
	void SetUITextScale(float Value);

	/** Apply the live accessibility fields (UI scale, text scale). */
	void ApplyAccessibilitySettings();

	/** Convenience accessor. */
	static UGameSettingsSubsystem* Get(const UObject* WorldContextObject);

	/** Fired whenever a setting changes (after Save). */
	UPROPERTY(BlueprintAssignable, Category = "Settings")
	FOnGameSettingsChanged OnSettingsChanged;

private:
	UPROPERTY()
	FGameSettings Settings;

	void ApplyClamps();

	/** Enable/disable Reflex and DLSS Frame Generation to match the current settings. */
	void ApplyFrameGeneration();

	/** Retry after the Streamline RHI/library has finished initializing (first frames). */
	void RetryFrameGeneration();

	FTimerHandle FrameGenerationRetryTimer;
	int32 FrameGenerationRetryCount = 0;
};
