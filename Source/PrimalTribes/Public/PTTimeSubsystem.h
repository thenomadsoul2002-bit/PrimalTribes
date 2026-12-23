#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PTTypes.h"
#include "PTTimeSubsystem.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPTOnSeasonChanged, ESeason, NewSeason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPTOnOutfitTierChanged, EOutfitTier, NewTier);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPTOnNewDay, int32, DayIndex);

/**
 * Game clock: time of day, 4 seasons, game speed, temperature.
 * Drives the level's DirectionalLight (sun/moon), SkyLight, SkyAtmosphere and ExponentialHeightFog.
 */
UCLASS()
class PRIMALTRIBES_API UPTTimeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Real seconds one in-game day lasts at game speed 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time")
	float RealSecondsPerDay = 720.f;

	/** Set by UPTWeatherSubsystem: scale sun, sky light, fog and overcast mood (1 = clear). */
	float WeatherSunMul = 1.f;
	float WeatherSkyMul = 1.f;
	float WeatherFogMul = 1.f;
	float WeatherOvercast = 0.f;
	FLinearColor WeatherSkyTint = FLinearColor::White;
	FLinearColor WeatherFogTint = FLinearColor(0.45f, 0.55f, 0.70f, 1.f);

	/** Debug: jump to a season (re-applies lighting, temperature and outfit tier). */
	void DebugSetSeason(ESeason NewSeason);

	/** In-game hour the clock starts at when play begins (9 = morning daylight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time", meta = (ClampMin = "0", ClampMax = "23.99"))
	float StartHour = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time", meta = (ClampMin = "1"))
	int32 DaysPerSeason = 12;

	/** Base temperature (C) for each season. Warm world: no ice age. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climate")
	TMap<ESeason, float> SeasonBaseTempC;

	/** Day/night swing (+/- C) around the season base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climate")
	float DiurnalSwingC = 7.f;

	/** At or above this temperature villagers wear the Hot tier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climate")
	float HotThresholdC = 25.f;

	/** Below this temperature villagers wear the Cold tier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climate")
	float ColdThresholdC = 13.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lighting")
	float SunNoonIntensityLux = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lighting")
	float MoonIntensityLux = 0.5f;

	UPROPERTY(BlueprintAssignable, Category = "Time")
	FPTOnSeasonChanged OnSeasonChanged;

	UPROPERTY(BlueprintAssignable, Category = "Time")
	FPTOnOutfitTierChanged OnOutfitTierChanged;

	UPROPERTY(BlueprintAssignable, Category = "Time")
	FPTOnNewDay OnNewDay;

	UFUNCTION(BlueprintCallable, Category = "Time")
	void SetGameSpeed(float NewSpeed);

	UFUNCTION(BlueprintPure, Category = "Time")
	float GetGameSpeed() const { return GameSpeed; }

	UFUNCTION(BlueprintCallable, Category = "Time")
	void TogglePause();

	UFUNCTION(BlueprintCallable, Category = "Time")
	void SetTimeOfDay(float Hours);

	UFUNCTION(BlueprintPure, Category = "Time")
	float GetTimeOfDay() const { return TimeOfDayHours; }

	UFUNCTION(BlueprintPure, Category = "Time")
	ESeason GetSeason() const { return Season; }

	UFUNCTION(BlueprintPure, Category = "Time")
	int32 GetDayIndex() const { return DayIndex; }

	UFUNCTION(BlueprintPure, Category = "Time")
	int32 GetYear() const { return Year; }

	UFUNCTION(BlueprintPure, Category = "Time")
	bool IsNight() const;

	/** Current air temperature in Celsius from season + time of day. */
	UFUNCTION(BlueprintPure, Category = "Climate")
	float GetTemperatureC() const;

	UFUNCTION(BlueprintPure, Category = "Climate")
	EOutfitTier GetOutfitTier() const { return CurrentTier; }

	UFUNCTION(BlueprintPure, Category = "Climate")
	EOutfitTier TierForTemperature(float TempC) const;

	/** Sun elevation above horizon in degrees (negative at night). */
	UFUNCTION(BlueprintPure, Category = "Lighting")
	float GetSunElevationDeg() const;

	/** Re-find the lighting actors in the level. */
	UFUNCTION(BlueprintCallable, Category = "Lighting")
	void RefreshLightingActors();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void AdvanceDay();
	void ApplyLighting();
	void UpdateTier();

	UPROPERTY()
	float TimeOfDayHours = 9.f;

	UPROPERTY()
	ESeason Season = ESeason::Summer;

	UPROPERTY()
	int32 DayIndex = 0;

	UPROPERTY()
	int32 Year = 1;

	UPROPERTY()
	float GameSpeed = 1.f;

	float SpeedBeforePause = 1.f;
	EOutfitTier CurrentTier = EOutfitTier::Mild;

	// Smooth seasonal lighting transition state
	float SmoothedSunElevMax = 76.f;
	float SmoothedDayHalf = 7.f;
	FLinearColor SmoothedSeasonSun = FLinearColor(1.f, 0.95f, 0.88f, 1.f);
	FLinearColor SmoothedSeasonFog = FLinearColor(0.46f, 0.58f, 0.76f, 1.f);
	float SmoothedSeasonFogMul = 0.8f;
	float SmoothedSeasonSat = 1.04f;

	TWeakObjectPtr<UDirectionalLightComponent> Sun;
	TWeakObjectPtr<USkyLightComponent> SkyLight;
	TWeakObjectPtr<USkyAtmosphereComponent> Atmosphere;
	TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
	float BaseFogDensity = 0.02f;
};

