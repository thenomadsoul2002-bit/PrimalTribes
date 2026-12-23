#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PTTypes.h"
#include "PTWeatherSubsystem.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialParameterCollection;
class USoundBase;
class UAudioComponent;

UENUM(BlueprintType)
enum class EPTWeather : uint8 { Clear, Cloudy, Rain, Thunderstorm, Fog, Wind, Snow, Blizzard };

/**
 * Daily weather, weighted by season (from UPTTimeSubsystem). Drives sun/sky/fog multipliers on the time
 * subsystem, the MPC_PT_Weather material parameters (Wetness, Snow, AutumnTint, SpringTint, Wind, Rain, WeatherBright),
 * realistic camera-oriented rain streaks & soft snowflakes, lightning flashes and audio hooks.
 */
UCLASS()
class PRIMALTRIBES_API UPTWeatherSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Weather") TSoftObjectPtr<USoundBase> RainLoop;
	UPROPERTY(EditAnywhere, Category = "Weather") TSoftObjectPtr<USoundBase> WindLoop;
	UPROPERTY(EditAnywhere, Category = "Weather") TSoftObjectPtr<USoundBase> ThunderSound;
	UPROPERTY(EditAnywhere, Category = "Weather") int32 MaxDrops = 2600;

	UFUNCTION(BlueprintPure, Category = "Weather") EPTWeather GetWeather() const { return Current; }
	UFUNCTION(BlueprintCallable, Category = "Weather") void SetWeather(EPTWeather W, bool bInstant = true);
	UFUNCTION(BlueprintPure, Category = "Weather") float GetWetness() const { return Wetness; }
	UFUNCTION(BlueprintPure, Category = "Weather") float GetSnow() const { return Snow; }
	UFUNCTION(BlueprintPure, Category = "Weather") bool IsStorm() const { return Current == EPTWeather::Thunderstorm || Current == EPTWeather::Blizzard; }
	UFUNCTION(BlueprintPure, Category = "Weather") bool IsRaining() const { return Current == EPTWeather::Rain || Current == EPTWeather::Thunderstorm; }
	UFUNCTION(BlueprintPure, Category = "Weather") bool IsSnowing() const { return Current == EPTWeather::Snow || Current == EPTWeather::Blizzard; }
	/** 0 clear .. 1 river in flood (after sustained rain). */
	UFUNCTION(BlueprintPure, Category = "Weather") float GetRiverRise() const { return RiverRise; }
	UFUNCTION(BlueprintPure, Category = "Weather") float GetDrought() const { return Drought; }
	UFUNCTION(BlueprintPure, Category = "Weather") bool IsDrought() const { return Drought >= 0.55f; }
	UFUNCTION(BlueprintPure, Category = "Weather") bool IsFlood() const { return RiverRise >= 0.65f; }
	UFUNCTION(BlueprintPure, Category = "Weather") float GetAurora() const { return Aurora; }
	void SetDrought(float V) { Drought = FMath::Clamp(V, 0.f, 1.f); if (Drought >= 0.55f) { RiverRise = FMath::Min(RiverRise, 0.1f); Wetness = 0.f; } }
	void SetFlood(float V) { RiverRise = FMath::Clamp(V, 0.f, 1.f); if (RiverRise >= 0.65f) { Drought = 0.f; Wetness = FMath::Max(Wetness, 0.8f); } }
	void SetAuroraForce(bool bForce) { bAuroraForced = bForce; if (bForce) Aurora = 1.f; }
	void OnSeasonForced(ESeason NewSeason);
	FString Describe() const;

	virtual bool DoesSupportWorldType(const EWorldType::Type T) const override { return T == EWorldType::Game || T == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bStarted; }

private:
	EPTWeather Roll();
	void UpdatePrecip(float Dt, const FVector& Cam);
	void RefreshDripAnchors(const FVector& Cam);
	void UpdateDrips(float Dt, const FVector& Cam);
	void UpdateAurora(float Dt, const FVector& Cam, float Hour, float TempC);
	void ApplyEnvironment(float Dt, bool bSnap = false);
	bool bStarted = false;
	EPTWeather Current = EPTWeather::Clear;
	float Intensity = 0.f;       // 0..1 ramps toward target
	float Wetness = 0.f, Snow = 0.f, Wind = 0.2f, RiverRise = 0.f, Autumn = 0.f, Spring = 0.f, Drought = 0.f, Aurora = 0.f;
	float SmoothedSunMul = 1.f, SmoothedSkyMul = 1.f, SmoothedFogMul = 1.f, SmoothedOvercast = 0.f;
	FLinearColor SmoothedSkyTint = FLinearColor::White;
	FLinearColor SmoothedFogTint = FLinearColor(0.45f, 0.55f, 0.70f, 1.f);
	bool bAuroraForced = false;
	float NextRollHour = 0.f;
	int32 LastDay = -1;
	float Flash = 0.f, NextFlash = 5.f;
	FRandomStream Rng;
	TArray<FVector> Drops;
	TArray<float> DropSeeds;
	struct FPTDrip
	{
		FVector Origin = FVector::ZeroVector;
		float GroundZ = 0.f;
		float Z = 0.f;
		float VelZ = 0.f;
		float Delay = 0.f;
		float Size = 2.f;
		TWeakObjectPtr<AActor> FollowActor;
		FVector LocalOff = FVector::ZeroVector;
	};
	TArray<FPTDrip> Drips;
	float DripRefreshTimer = 0.f;
	FVector LastDripCam = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> DripISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PrecipISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SnowISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AuroraISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AuroraVioletISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AuroraReflectISM;
	UPROPERTY() TObjectPtr<AActor> PrecipActor;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> MPC;
	UPROPERTY() TObjectPtr<UAudioComponent> RainAudio;
	UPROPERTY() TObjectPtr<UAudioComponent> WindAudio;
};

