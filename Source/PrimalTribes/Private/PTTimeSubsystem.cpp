#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "PrimalTribes.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
static float GPTNightEV = -0.4f; static FAutoConsoleVariableRef CVNightEV(TEXT("pt.night.ev"), GPTNightEV, TEXT("exposure bias at full night (0 = old bright nights)"));
static float GPTNightSky = 0.15f; static FAutoConsoleVariableRef CVNightSky(TEXT("pt.night.sky"), GPTNightSky, TEXT("sky light intensity at full night (old 0.3)"));
static float GPTNightMinB = 0.05f; static FAutoConsoleVariableRef CVNightMinB(TEXT("pt.night.minb"), GPTNightMinB, TEXT("auto exposure min brightness at night: stops the eye adapting moonlight up to day"));
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"

namespace
{
	void GetSeasonLightingTargets(ESeason S, float& OutMaxElev, float& OutDayHalf, FLinearColor& OutSun, FLinearColor& OutFog, float& OutFogMul, float& OutSat)
	{
		switch (S)
		{
		case ESeason::Spring:
			OutMaxElev = 62.f; OutDayHalf = 6.2f;
			OutSun = FLinearColor(1.00f, 0.98f, 0.92f, 1.f);
			OutFog = FLinearColor(0.50f, 0.62f, 0.76f, 1.f);
			OutFogMul = 1.0f; OutSat = 1.06f;
			break;
		case ESeason::Summer:
			OutMaxElev = 76.f; OutDayHalf = 7.0f;
			OutSun = FLinearColor(1.00f, 0.95f, 0.85f, 1.f);
			OutFog = FLinearColor(0.46f, 0.58f, 0.76f, 1.f);
			OutFogMul = 0.78f; OutSat = 1.04f;
			break;
		case ESeason::Autumn:
			OutMaxElev = 50.f; OutDayHalf = 5.6f;
			OutSun = FLinearColor(1.00f, 0.80f, 0.56f, 1.f);
			OutFog = FLinearColor(0.68f, 0.54f, 0.40f, 1.f);
			OutFogMul = 1.35f; OutSat = 1.08f;
			break;
		default: // Winter
			OutMaxElev = 38.f; OutDayHalf = 4.8f;
			OutSun = FLinearColor(0.86f, 0.92f, 1.00f, 1.f);
			OutFog = FLinearColor(0.60f, 0.68f, 0.80f, 1.f);
			OutFogMul = 1.55f; OutSat = 0.90f;
			break;
		}
	}
}

void UPTTimeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (SeasonBaseTempC.Num() == 0)
	{
		SeasonBaseTempC.Add(ESeason::Spring, 20.f);
		SeasonBaseTempC.Add(ESeason::Summer, 29.f);
		SeasonBaseTempC.Add(ESeason::Autumn, 18.f);
		SeasonBaseTempC.Add(ESeason::Winter, 2.f); // S32: cold enough for snow by day
	}
	GetSeasonLightingTargets(Season, SmoothedSunElevMax, SmoothedDayHalf, SmoothedSeasonSun, SmoothedSeasonFog, SmoothedSeasonFogMul, SmoothedSeasonSat);
}

bool UPTTimeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPTTimeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	TimeOfDayHours = FMath::Fmod(FMath::Max(StartHour, 0.f), 24.f);
	GetSeasonLightingTargets(Season, SmoothedSunElevMax, SmoothedDayHalf, SmoothedSeasonSun, SmoothedSeasonFog, SmoothedSeasonFogMul, SmoothedSeasonSat);
	RefreshLightingActors();
	CurrentTier = TierForTemperature(GetTemperatureC());
	ApplyLighting();
	UE_LOG(LogPrimalTribes, Log, TEXT("Time subsystem started: day %d, %.2fh, %.1f C"), DayIndex, TimeOfDayHours, GetTemperatureC());
}

TStatId UPTTimeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPTTimeSubsystem, STATGROUP_Tickables);
}

void UPTTimeSubsystem::DebugSetSeason(ESeason NewSeason)
{
	Season = NewSeason;
	GetSeasonLightingTargets(Season, SmoothedSunElevMax, SmoothedDayHalf, SmoothedSeasonSun, SmoothedSeasonFog, SmoothedSeasonFogMul, SmoothedSeasonSat);
	OnSeasonChanged.Broadcast(Season);
	UpdateTier();
	ApplyLighting();
}

void UPTTimeSubsystem::RefreshLightingActors()
{
	UWorld* World = GetWorld();
	if (!World) return;

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* C = It->FindComponentByClass<UDirectionalLightComponent>())
		{
			Sun = C;
			C->SetMobility(EComponentMobility::Movable);
			C->SetAtmosphereSunLight(true);
			break;
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* C = It->FindComponentByClass<USkyLightComponent>())
		{
			SkyLight = C;
			C->SetMobility(EComponentMobility::Movable);
			C->SetRealTimeCapture(true);
			break;
		}
	}
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		Atmosphere = It->FindComponentByClass<USkyAtmosphereComponent>();
		break;
	}
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (UExponentialHeightFogComponent* C = It->FindComponentByClass<UExponentialHeightFogComponent>())
		{
			Fog = C;
			BaseFogDensity = C->FogDensity;
			break;
		}
	}
	if (!Sun.IsValid())
	{
		UE_LOG(LogPrimalTribes, Warning, TEXT("PTTimeSubsystem: no DirectionalLight in level; day/night lighting disabled."));
	}
}

void UPTTimeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GameSpeed <= 0.f || RealSecondsPerDay <= 0.f) return;

	TimeOfDayHours += DeltaTime * GameSpeed * (24.f / RealSecondsPerDay);
	while (TimeOfDayHours >= 24.f)
	{
		TimeOfDayHours -= 24.f;
		AdvanceDay();
	}

	// Smoothly blend seasonal lighting parameters during natural season changes
	float TMaxElev, TDayHalf, TFogMul, TSat;
	FLinearColor TSun, TFog;
	GetSeasonLightingTargets(Season, TMaxElev, TDayHalf, TSun, TFog, TFogMul, TSat);
	const float BlendRate = 0.25f * FMath::Max(1.f, GameSpeed);
	SmoothedSunElevMax = FMath::FInterpTo(SmoothedSunElevMax, TMaxElev, DeltaTime, BlendRate);
	SmoothedDayHalf = FMath::FInterpTo(SmoothedDayHalf, TDayHalf, DeltaTime, BlendRate);
	SmoothedSeasonSun = FMath::CInterpTo(SmoothedSeasonSun, TSun, DeltaTime, BlendRate);
	SmoothedSeasonFog = FMath::CInterpTo(SmoothedSeasonFog, TFog, DeltaTime, BlendRate);
	SmoothedSeasonFogMul = FMath::FInterpTo(SmoothedSeasonFogMul, TFogMul, DeltaTime, BlendRate);
	SmoothedSeasonSat = FMath::FInterpTo(SmoothedSeasonSat, TSat, DeltaTime, BlendRate);

	ApplyLighting();
	UpdateTier();
}

void UPTTimeSubsystem::AdvanceDay()
{
	++DayIndex;
	if (DayIndex % DaysPerSeason == 0)
	{
		const uint8 Next = (static_cast<uint8>(Season) + 1) % 4;
		Season = static_cast<ESeason>(Next);
		if (Season == ESeason::Spring) ++Year;
		OnSeasonChanged.Broadcast(Season);
	}
	OnNewDay.Broadcast(DayIndex);
}

void UPTTimeSubsystem::SetGameSpeed(float NewSpeed)
{
	GameSpeed = FMath::Clamp(NewSpeed, 0.f, 10.f);
	if (GameSpeed > 0.f) SpeedBeforePause = GameSpeed;
}

void UPTTimeSubsystem::TogglePause()
{
	if (GameSpeed > 0.f)
	{
		SpeedBeforePause = GameSpeed;
		GameSpeed = 0.f;
	}
	else
	{
		GameSpeed = SpeedBeforePause > 0.f ? SpeedBeforePause : 1.f;
	}
}

void UPTTimeSubsystem::SetTimeOfDay(float Hours)
{
	TimeOfDayHours = FMath::Fmod(FMath::Max(Hours, 0.f), 24.f);
	ApplyLighting();
	UpdateTier();
}

bool UPTTimeSubsystem::IsNight() const
{
	return GetSunElevationDeg() < -4.f;
}

float UPTTimeSubsystem::GetSunElevationDeg() const
{
	const float MaxElev = SmoothedSunElevMax;
	const float DayHalfLength = FMath::Max(1.f, SmoothedDayHalf);
	const float FromNoon = TimeOfDayHours - 12.f;
	const float Phase = FromNoon / DayHalfLength * (UE_PI * 0.5f);
	const float Clamped = FMath::Clamp(Phase, -UE_PI, UE_PI);
	const float Scale = FMath::Abs(Phase) <= UE_PI * 0.5f ? 1.f : 0.6f;
	return MaxElev * FMath::Cos(Clamped) * Scale;
}

float UPTTimeSubsystem::GetTemperatureC() const
{
	const float* Base = SeasonBaseTempC.Find(Season);
	const float BaseC = Base ? *Base : 20.f;
	const float Angle = (TimeOfDayHours - 9.f) / 24.f * 2.f * UE_PI; // warmest ~15:00
	return BaseC + DiurnalSwingC * FMath::Sin(Angle);
}

EOutfitTier UPTTimeSubsystem::TierForTemperature(float TempC) const
{
	if (TempC >= HotThresholdC) return EOutfitTier::Hot;
	if (TempC < ColdThresholdC) return EOutfitTier::Cold;
	return EOutfitTier::Mild;
}

void UPTTimeSubsystem::UpdateTier()
{
	const EOutfitTier NewTier = TierForTemperature(GetTemperatureC());
	if (NewTier != CurrentTier)
	{
		CurrentTier = NewTier;
		OnOutfitTierChanged.Broadcast(CurrentTier);
	}
}

void UPTTimeSubsystem::ApplyLighting()
{
	const float Elev = GetSunElevationDeg();
	const float Azimuth = (TimeOfDayHours / 24.f) * 360.f - 90.f;
	const float Day01 = FMath::Clamp((Elev + 4.f) / 30.f, 0.f, 1.f);
	const float Overcast01 = FMath::Clamp(WeatherOvercast, 0.f, 1.f);

	if (UDirectionalLightComponent* SunC = Sun.Get())
	{
		AActor* Owner = SunC->GetOwner();
		if (Elev > -4.f)
		{
			const float Warm = 1.f - FMath::Clamp(Elev / 35.f, 0.f, 1.f);
			FLinearColor Color = FMath::Lerp(SmoothedSeasonSun, FLinearColor(1.f, 0.56f, 0.28f), Warm);
			// Cool & desaturate directional sun under overcast rain/snow clouds
			Color = FMath::Lerp(Color, FLinearColor(0.76f, 0.82f, 0.90f), Overcast01 * 0.65f);
			if (Owner) Owner->SetActorRotation(FRotator(-Elev, Azimuth, 0.f));
			SunC->SetIntensity(SunNoonIntensityLux * FMath::Clamp((Elev + 4.f) / 20.f, 0.f, 1.f) * WeatherSunMul);
			SunC->SetLightColor(Color);
		}
		else
		{
			const float MoonElev = FMath::Clamp(-Elev, 10.f, 55.f);
			if (Owner) Owner->SetActorRotation(FRotator(-MoonElev, Azimuth + 180.f, 0.f));
			const UPTWeatherSubsystem* WS = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
			const float Aur = WS ? WS->GetAurora() : 0.f;
			const float Wave = (Aur > 0.02f && GetWorld()) ? (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 0.55f)) : 0.f;
			const FLinearColor AurCol = FMath::Lerp(FLinearColor(0.20f, 0.96f, 0.74f), FLinearColor(0.46f, 0.72f, 1.f), Wave);
			SunC->SetIntensity(MoonIntensityLux * (1.f + Aur * 1.15f));
			SunC->SetLightColor(FMath::Lerp(FLinearColor(0.55f, 0.65f, 1.f), AurCol, Aur * 0.80f));
		}
	}

	if (USkyLightComponent* Sky = SkyLight.Get())
	{
		const UPTWeatherSubsystem* WS = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
		const float Aur = (Elev <= -4.f && WS) ? WS->GetAurora() : 0.f;
		Sky->SetIntensity(FMath::Lerp(GPTNightSky * (1.f + Aur * 0.55f), 1.f, Day01) * WeatherSkyMul);
		const FLinearColor BaseSkyCol = FMath::Lerp(FLinearColor::White, WeatherSkyTint, Day01);
		Sky->SetLightColor(FMath::Lerp(BaseSkyCol, FLinearColor(0.32f, 0.96f, 0.82f), Aur * 0.65f));
	}

	// Unbound post-process volume: real night exposure + subtle seasonal/weather saturation mood
	if (UWorld* W = GetWorld())
	{
		static TWeakObjectPtr<APostProcessVolume> GNightPP;
		if (!GNightPP.IsValid() && W->IsGameWorld())
		{
			FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
			if (APostProcessVolume* V = W->SpawnActor<APostProcessVolume>(SP)) { V->bUnbound = true; V->Priority = -1.f; V->BlendWeight = 1.f; GNightPP = V; }
		}
		if (APostProcessVolume* V = GNightPP.Get())
		{
			FPostProcessSettings& PS = V->Settings;
			PS.bOverride_AutoExposureBias = true;
			PS.AutoExposureBias = FMath::Lerp(GPTNightEV, -0.15f * Overcast01, FMath::SmoothStep(0.f, 1.f, Day01));
			PS.bOverride_AutoExposureMinBrightness = true;
			PS.AutoExposureMinBrightness = FMath::Lerp(GPTNightMinB, 0.03f, Day01);
			const float SatVal = FMath::Clamp(SmoothedSeasonSat - Overcast01 * 0.16f, 0.72f, 1.15f);
			PS.bOverride_ColorSaturation = true;
			PS.ColorSaturation = FVector4(SatVal, SatVal, SatVal, 1.f);
		}
	}

	if (UExponentialHeightFogComponent* FogC = Fog.Get())
	{
		const float Dawn = FMath::Exp(-FMath::Square((TimeOfDayHours - 6.5f) / 1.5f));
		FogC->SetFogDensity(FMath::Min(0.6f, BaseFogDensity * SmoothedSeasonFogMul * (1.f + 2.f * Dawn + 0.5f * (1.f - Day01)) * WeatherFogMul));
		const UPTWeatherSubsystem* WS = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
		const float Aur = (Elev <= -4.f && WS) ? WS->GetAurora() : 0.f;
		const float WaveF = (Aur > 0.02f && GetWorld()) ? (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 0.4f + 1.1f)) : 0.f;
		const FLinearColor NightFogBase(0.14f, 0.19f, 0.30f, 1.f);
		const FLinearColor AurFogCol = FMath::Lerp(FLinearColor(0.12f, 0.62f, 0.52f, 1.f), FLinearColor(0.32f, 0.24f, 0.65f, 1.f), WaveF);
		const FLinearColor DayFogCol = FMath::Lerp(SmoothedSeasonFog, WeatherFogTint, Overcast01 * 0.85f);
		if (Aur > 0.02f) FogC->SetFogInscatteringColor(FMath::Lerp(NightFogBase, AurFogCol, Aur * 0.72f));
		else FogC->SetFogInscatteringColor(FMath::Lerp(NightFogBase, DayFogCol, Day01));
	}
}

