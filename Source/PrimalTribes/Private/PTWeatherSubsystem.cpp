#include "PTWeatherSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTPerson.h"
#include "EngineUtils.h"
#include "PTTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Sound/SoundBase.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPTWeather, Log, All);
static const TCHAR* GWeatherNames[] = { TEXT("Clear"), TEXT("Cloudy"), TEXT("Rain"), TEXT("Thunderstorm"), TEXT("Fog"), TEXT("Wind"), TEXT("Snow"), TEXT("Blizzard") };

TStatId UPTWeatherSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPTWeatherSubsystem, STATGROUP_Tickables); }

FString UPTWeatherSubsystem::Describe() const
{
	return FString::Printf(TEXT("%s int %.2f wet %.2f snow %.2f wind %.2f river %.2f autumn %.2f spring %.2f"), GWeatherNames[(int32)Current], Intensity, Wetness, Snow, Wind, RiverRise, Autumn, Spring);
}

void UPTWeatherSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Rng.Initialize(1212);
	MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/PrimalTribes/Weather/MPC_PT_Weather.MPC_PT_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
	PrecipActor = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	USceneComponent* Root = NewObject<USceneComponent>(PrecipActor); PrecipActor->SetRootComponent(Root); Root->RegisterComponent();

	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

	// Rain streak ISM (camera-facing wind-tilted soft translucent streaks)
	PrecipISM = NewObject<UInstancedStaticMeshComponent>(PrecipActor, TEXT("RainISM"));
	PrecipISM->SetupAttachment(Root);
	PrecipISM->SetStaticMesh(PlaneMesh);
	UMaterialInterface* RainMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Rain.M_PT_Rain"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!RainMat) RainMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Precip.M_PT_Precip"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (RainMat) PrecipISM->SetMaterial(0, RainMat);
	PrecipISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrecipISM->SetCastShadow(false);
    PrecipISM->bAffectDistanceFieldLighting = false;
    PrecipISM->bAffectDynamicIndirectLighting = false;
	PrecipISM->SetMobility(EComponentMobility::Movable);
	PrecipISM->SetNumCustomDataFloats(0);
	PrecipISM->RegisterComponent();

	// Snowflake ISM (camera-facing soft radial snowflakes)
	SnowISM = NewObject<UInstancedStaticMeshComponent>(PrecipActor, TEXT("SnowISM"));
	SnowISM->SetupAttachment(Root);
	SnowISM->SetStaticMesh(PlaneMesh);
	if (UMaterialInterface* SnowMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Snow.M_PT_Snow"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		SnowISM->SetMaterial(0, SnowMat);
	SnowISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SnowISM->SetCastShadow(false);
    SnowISM->bAffectDistanceFieldLighting = false;
    SnowISM->bAffectDynamicIndirectLighting = false;
	SnowISM->SetMobility(EComponentMobility::Movable);
	SnowISM->SetNumCustomDataFloats(0);
	SnowISM->RegisterComponent();

	// Logical water drip ISM (falling droplets from roof eaves, tree canopies, rock ledges & wet people)
	DripISM = NewObject<UInstancedStaticMeshComponent>(PrecipActor, TEXT("DripISM"));
	DripISM->SetupAttachment(Root);
	DripISM->SetStaticMesh(PlaneMesh);
	if (UMaterialInterface* DripMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Drip.M_PT_Drip"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		DripISM->SetMaterial(0, DripMat);
	DripISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DripISM->SetCastShadow(false);
	DripISM->bAffectDistanceFieldLighting = false;
	DripISM->bAffectDynamicIndirectLighting = false;
	DripISM->SetMobility(EComponentMobility::Movable);
	DripISM->SetNumCustomDataFloats(0);
	DripISM->RegisterComponent();

	UMaterialInterface* BaseAurM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Aurora.M_PT_Aurora"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	auto MakeAurISM = [&](const TCHAR* Name, const FLinearColor& Em, float Opacity) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(PrecipActor, Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(PlaneMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
        C->bAffectDistanceFieldLighting = false;
        C->bAffectDynamicIndirectLighting = false;
		C->SetMobility(EComponentMobility::Movable);
		C->SetCullDistances(0, 0);
		if (BaseAurM)
		{
			UMaterialInstanceDynamic* DM = UMaterialInstanceDynamic::Create(BaseAurM, C);
			DM->SetVectorParameterValue(TEXT("EmissiveColor"), Em);
			DM->SetScalarParameterValue(TEXT("Opacity"), Opacity);
			C->SetMaterial(0, DM);
		}
		C->RegisterComponent();
		return C;
	};
	AuroraISM = MakeAurISM(TEXT("AuroraISM"), FLinearColor(0.10f, 2.10f, 1.35f, 1.f), 0.42f);
	AuroraVioletISM = MakeAurISM(TEXT("AuroraVioletISM"), FLinearColor(0.95f, 0.28f, 2.20f, 1.f), 0.34f);
	AuroraReflectISM = nullptr;

	// Sync initial day & season state so Tick does not overwrite startup SetWeather calls
	if (UPTTimeSubsystem* T = InWorld.GetSubsystem<UPTTimeSubsystem>())
	{
		LastDay = T->GetDayIndex() + (int32)T->GetSeason() * 100 + T->GetYear() * 1000;
		NextRollHour = Rng.FRandRange(10.f, 18.f);
		const ESeason S = T->GetSeason();
		Spring = (S == ESeason::Spring) ? 1.f : 0.f;
		Autumn = (S == ESeason::Autumn) ? 1.f : 0.f;
		Snow = (S == ESeason::Winter) ? 0.72f : 0.f;
	}
	Current = Roll();
	bStarted = true;
	ApplyEnvironment(0.f, true);
	UE_LOG(LogPTWeather, Log, TEXT("[Weather] start %s"), *Describe());
}

EPTWeather UPTWeatherSubsystem::Roll()
{
	UPTTimeSubsystem* T = GetWorld()->GetSubsystem<UPTTimeSubsystem>();
	const ESeason S = T ? T->GetSeason() : ESeason::Summer;
	// weights: Clear, Cloudy, Rain, Thunderstorm, Fog, Wind, Snow, Blizzard
	float W[8];
	switch (S)
	{
	case ESeason::Spring: { const float X[8] = { 30, 25, 25, 6, 8, 6, 0, 0 }; FMemory::Memcpy(W, X, sizeof(W)); break; }
	case ESeason::Summer: { const float X[8] = { 50, 18, 10, 12, 3, 7, 0, 0 }; FMemory::Memcpy(W, X, sizeof(W)); break; }
	case ESeason::Autumn: { const float X[8] = { 22, 26, 24, 5, 14, 9, 0, 0 }; FMemory::Memcpy(W, X, sizeof(W)); break; }
	default:              { const float X[8] = { 20, 25, 8, 0, 14, 8, 18, 7 }; FMemory::Memcpy(W, X, sizeof(W)); break; }
	}
	float Sum = 0; for (float v : W) Sum += v;
	float R = Rng.FRandRange(0.f, Sum);
	for (int32 i = 0; i < 8; ++i) { if (R < W[i]) return (EPTWeather)i; R -= W[i]; }
	return EPTWeather::Clear;
}

void UPTWeatherSubsystem::SetWeather(EPTWeather W, bool bInstant)
{
	Current = W;
	if (UPTTimeSubsystem* T = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr)
	{
		LastDay = T->GetDayIndex() + (int32)T->GetSeason() * 100 + T->GetYear() * 1000;
	}
	if (bInstant)
	{
		Intensity = 1.f;
		if (W == EPTWeather::Snow || W == EPTWeather::Blizzard)
		{
			Snow = FMath::Max(Snow, W == EPTWeather::Blizzard ? 1.f : 0.90f);
			Wetness = 0.f;
		}
		else if (W == EPTWeather::Rain || W == EPTWeather::Thunderstorm)
		{
			Wetness = FMath::Max(Wetness, 0.92f);
			Snow = 0.f;
		}
		else if (W == EPTWeather::Clear)
		{
			Wetness = 0.f;
		}
		ApplyEnvironment(0.f, true);
	}
	UE_LOG(LogPTWeather, Log, TEXT("[Weather] set %s"), *Describe());
}

void UPTWeatherSubsystem::OnSeasonForced(ESeason NewSeason)
{
	Spring = (NewSeason == ESeason::Spring) ? 1.f : 0.f;
	Autumn = (NewSeason == ESeason::Autumn) ? 1.f : 0.f;
	if (NewSeason == ESeason::Winter)
	{
		Snow = FMath::Max(Snow, 0.75f);
		Wetness = 0.f;
	}
	else
	{
		Snow = 0.f;
		if (IsSnowing()) Current = EPTWeather::Clear;
	}
	if (UPTTimeSubsystem* T = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr)
	{
		LastDay = T->GetDayIndex() + (int32)T->GetSeason() * 100 + T->GetYear() * 1000;
	}
	ApplyEnvironment(0.f, true);
	UE_LOG(LogPTWeather, Log, TEXT("[Weather] season forced %d -> %s"), (int32)NewSeason, *Describe());
}

void UPTWeatherSubsystem::Tick(float Dt)
{
	if (!bStarted) return;
	UPTTimeSubsystem* T = GetWorld()->GetSubsystem<UPTTimeSubsystem>();
	const float Speed = T ? T->GetGameSpeed() : 1.f;
	const float GH = Dt * Speed * 24.f / (T ? FMath::Max(1.f, T->RealSecondsPerDay) : 720.f);
	const float Hour = T ? T->GetTimeOfDay() : 12.f;
	const int32 Day = T ? T->GetDayIndex() + (int32)T->GetSeason() * 100 + T->GetYear() * 1000 : 0;
	if (Day != LastDay || (Hour >= NextRollHour && Hour < NextRollHour + 1.f && Rng.FRand() < 0.002f))
	{
		if (Day != LastDay) { NextRollHour = Rng.FRandRange(10.f, 18.f); }
		const EPTWeather Old = Current;
		Current = (Rng.FRand() < 0.5f && LastDay != -1) ? Current : Roll();
		if (Old != Current) { Intensity = 0.f; UE_LOG(LogPTWeather, Log, TEXT("[Weather] -> %s"), GWeatherNames[(int32)Current]); }
		LastDay = Day;
	}
	// snow needs cold: turn into rain when warm
	const float Temp = T ? T->GetTemperatureC() : 15.f;
	if ((Current == EPTWeather::Snow || Current == EPTWeather::Blizzard) && Temp > 8.f) Current = Current == EPTWeather::Blizzard ? EPTWeather::Thunderstorm : EPTWeather::Rain;
	Intensity = FMath::FInterpTo(Intensity, 1.f, Dt, 0.18f * FMath::Max(1.f, Speed));
	const bool bRain = IsRaining(), bSnow = IsSnowing();
	const ESeason SeasonNow = T ? T->GetSeason() : ESeason::Summer;

	Wetness = FMath::Clamp(Wetness + (bRain ? 0.35f * Intensity : -0.07f) * GH, 0.f, 1.f);
	// Natural snow cover: accumulates during snow, maintains winter ground cover in cold winter, melts smoothly in warmer seasons
	if (bSnow)
	{
		Snow = FMath::Clamp(Snow + 0.18f * Intensity * GH, 0.f, 1.f);
	}
	else if (SeasonNow == ESeason::Winter && Temp <= 6.f)
	{
		Snow = FMath::FInterpTo(Snow, FMath::Max(Snow, 0.72f), Dt, 0.03f * FMath::Max(1.f, Speed));
	}
	else if (Temp > 4.f)
	{
		Snow = FMath::Clamp(Snow - 0.12f * GH, 0.f, 1.f);
	}

	const float FloodGain = (SeasonNow == ESeason::Spring ? 0.09f : 0.05f);
	RiverRise = FMath::Clamp(RiverRise + (bRain ? FloodGain * Intensity : -0.012f) * GH, 0.f, 1.f);
	const bool bHotDry = (SeasonNow == ESeason::Summer && Current == EPTWeather::Clear && Temp > 22.f);
	Drought = FMath::Clamp(Drought + (bRain ? -0.18f * Intensity : (bHotDry ? 0.025f : -0.01f)) * GH, 0.f, 1.f);
	const float WindTarget = (Current == EPTWeather::Wind ? 0.8f : IsStorm() ? 1.f : (bRain ? 0.45f : Current == EPTWeather::Cloudy ? 0.35f : 0.15f));
	Wind = FMath::FInterpTo(Wind, WindTarget, Dt, 0.35f);
	if (T)
	{
		const float SeasonRate = 0.20f * FMath::Max(1.f, Speed);
		const float SpringTarget = (SeasonNow == ESeason::Spring) ? 1.f : 0.f;
		const float AutumnTarget = (SeasonNow == ESeason::Autumn) ? 1.f : (Drought > 0.5f ? 0.35f : 0.f);
		Spring = FMath::FInterpTo(Spring, SpringTarget, Dt, SeasonRate);
		Autumn = FMath::FInterpTo(Autumn, AutumnTarget, Dt, SeasonRate);
	}

	FVector Cam = FVector::ZeroVector;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	UpdatePrecip(Dt, Cam);
	UpdateDrips(Dt, Cam);
	UpdateAurora(Dt, Cam, Hour, Temp);
	ApplyEnvironment(Dt, false);
}

void UPTWeatherSubsystem::UpdatePrecip(float Dt, const FVector& Cam)
{
	const bool bRain = IsRaining(), bSnow = IsSnowing();
	const int32 Want = (bRain || bSnow) ? FMath::RoundToInt(MaxDrops * FMath::Clamp(Intensity, 0.25f, 1.f) * (IsStorm() ? 1.f : (bSnow ? 0.85f : 0.75f))) : 0;

	if (!bRain && PrecipISM && PrecipISM->GetInstanceCount() > 0) PrecipISM->ClearInstances();
	if (!bSnow && SnowISM && SnowISM->GetInstanceCount() > 0) SnowISM->ClearInstances();
	if (Want == 0) { Drops.Reset(); DropSeeds.Reset(); return; }

	const float R = bSnow ? 1900.f : 1650.f;
	const float Top = 1150.f;
	const float Bot = -750.f;
	const float HSpan = Top - Bot;

	while (Drops.Num() < Want)
	{
		Drops.Add(Cam + FVector(Rng.FRandRange(-R, R), Rng.FRandRange(-R, R), Rng.FRandRange(Bot, Top)));
		DropSeeds.Add(Rng.FRandRange(0.f, 1.f));
	}
	if (Drops.Num() > Want) { Drops.SetNum(Want); DropSeeds.SetNum(Want); }

	const FVector Fall = bSnow
		? FVector(Wind * 140.f, Wind * 55.f, -110.f - (Current == EPTWeather::Blizzard ? 170.f : 0.f))
		: FVector(Wind * 260.f, Wind * 110.f, -1350.f - (Current == EPTWeather::Thunderstorm ? 350.f : 0.f));
	const FVector UpAxisRain = (-Fall).GetSafeNormal();

	TArray<FTransform> Xf; Xf.Reserve(Drops.Num());
	const float Tm = GetWorld()->GetTimeSeconds();

	for (int32 i = 0; i < Drops.Num(); ++i)
	{
		FVector& D = Drops[i];
		const float Seed = DropSeeds[i];
		D += Fall * (Dt * (0.82f + 0.36f * Seed));
		if (bSnow)
		{
			const float Phase = Tm * (1.1f + 0.5f * Seed) + i * 0.73f;
			D += FVector(FMath::Sin(Phase), FMath::Cos(Phase * 0.85f + 1.2f), 0.f) * (35.f + 25.f * Wind) * Dt;
		}
		FVector Rel = D - Cam;
		if (Rel.Z < Bot) Rel.Z += HSpan;
		if (Rel.Z > Top) Rel.Z -= HSpan;
		if (Rel.X < -R) Rel.X += 2.f * R; if (Rel.X > R) Rel.X -= 2.f * R;
		if (Rel.Y < -R) Rel.Y += 2.f * R; if (Rel.Y > R) Rel.Y -= 2.f * R;
		D = Cam + Rel;

		FVector ToCam = (Cam - D).GetSafeNormal();
		if (ToCam.IsNearlyZero()) ToCam = FVector(1.f, 0.f, 0.f);

		if (bSnow)
		{
			// Camera-facing soft circular snowflake with gentle flutter roll
			FVector RefUp = (FMath::Abs(ToCam.Z) < 0.96f) ? FVector::UpVector : FVector::ForwardVector;
			FVector Right = FVector::CrossProduct(RefUp, ToCam).GetSafeNormal();
			FVector Up = FVector::CrossProduct(ToCam, Right).GetSafeNormal();
			const float RollAng = FMath::Sin(Tm * 0.9f + i * 1.37f) * 0.5f;
			const float cs = FMath::Cos(RollAng), sn = FMath::Sin(RollAng);
			FVector RRot = Right * cs + Up * sn;
			FVector URot = -Right * sn + Up * cs;
			const FQuat Q = FMatrix(RRot, URot, ToCam, FVector::ZeroVector).ToQuat();
			const float FlakeScale = FMath::Lerp(0.032f, 0.068f, Seed); // 3.2..6.8 cm soft flakes
			Xf.Add(FTransform(Q, D, FVector(FlakeScale, FlakeScale, 1.f)));
		}
		else
		{
			// Wind-tilted rain streak facing camera horizontally (never edge-on, never blocky cube)
			FVector Right = FVector::CrossProduct(UpAxisRain, ToCam).GetSafeNormal();
			if (Right.IsNearlyZero()) Right = FVector::RightVector;
			FVector Face = FVector::CrossProduct(Right, UpAxisRain).GetSafeNormal();
			const FQuat Q = FMatrix(Right, UpAxisRain, Face, FVector::ZeroVector).ToQuat();
			const float WidthScale = FMath::Lerp(0.015f, 0.025f, Seed);  // 1.5..2.5 cm soft streak width
			const float LenScale = FMath::Lerp(0.60f, 1.15f, Seed);      // 60..115 cm motion streak
			Xf.Add(FTransform(Q, D, FVector(WidthScale, LenScale, 1.f)));
		}
	}

	UInstancedStaticMeshComponent* TargetISM = bSnow ? SnowISM.Get() : PrecipISM.Get();
	if (TargetISM)
	{
		if (TargetISM->GetInstanceCount() != Xf.Num()) { TargetISM->ClearInstances(); if (Xf.Num()) TargetISM->AddInstances(Xf, false, true); }
		else if (Xf.Num()) TargetISM->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
	}
}


void UPTWeatherSubsystem::RefreshDripAnchors(const FVector& Cam)
{
	UWorld* W = GetWorld();
	if (!W) return;
	Drips.Reset();
	Drips.Reserve(280);

	FVector CamFwd = FVector(1.f, 0.f, 0.f);
	if (APlayerController* PC = W->GetFirstPlayerController())
		if (PC->PlayerCameraManager) CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	FVector Fwd2D = FVector(CamFwd.X, CamFwd.Y, 0.f).GetSafeNormal();
	if (Fwd2D.IsNearlyZero()) Fwd2D = FVector(1.f, 0.f, 0.f);
	const FVector Right2D(-Fwd2D.Y, Fwd2D.X, 0.f);

	FCollisionQueryParams QP(SCENE_QUERY_STAT(PTWeatherDrip), false);
	if (PrecipActor) QP.AddIgnoredActor(PrecipActor);

	// 1) Wet people outdoors: water dripping logically from hair, shoulders, and clothing hems
	int32 PeopleAdded = 0;
	for (TActorIterator<APTPerson> It(W); It && PeopleAdded < 20; ++It)
	{
		APTPerson* P = *It;
		if (!P || P->IsHidden()) continue;
		const FVector PLoc = P->GetActorLocation();
		if (FVector::DistSquared(PLoc, Cam) > 2600.f * 2600.f) continue;
		FHitResult RoofHit;
		const bool bUnderRoof = W->LineTraceSingleByChannel(RoofHit, PLoc + FVector(0, 0, 175.f), PLoc + FVector(0, 0, 700.f), ECC_WorldStatic, QP);
		if (bUnderRoof && Wetness < 0.45f) continue;

		const int32 DripsPerPerson = 5;
		for (int32 k = 0; k < DripsPerPerson; ++k)
		{
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Rad = (k < 2) ? Rng.FRandRange(8.f, 15.f) : Rng.FRandRange(16.f, 26.f);
			const float OffZ = (k < 2) ? Rng.FRandRange(142.f, 162.f) : Rng.FRandRange(85.f, 128.f);
			FPTDrip D;
			D.FollowActor = P;
			D.LocalOff = FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, OffZ);
			D.Origin = PLoc + D.LocalOff;
			D.GroundZ = PLoc.Z + 4.f;
			D.Z = FMath::Lerp(D.GroundZ, D.Origin.Z, Rng.FRandRange(0.15f, 1.f));
			D.VelZ = Rng.FRandRange(-40.f, -180.f);
			D.Delay = Rng.FRandRange(0.f, 0.5f);
			D.Size = Rng.FRandRange(1.4f, 2.2f);
			Drips.Add(D);
		}
		++PeopleAdded;
	}

	// 2) Roof eaves, building edges, tree canopies/branches, and rock ledges around the camera view
	const FVector FocusCenter = Cam + Fwd2D * 850.f;
	const int32 TargetEnvDrips = 220;
	int32 EnvAdded = 0;
	for (int32 Sample = 0; Sample < 420 && EnvAdded < TargetEnvDrips; ++Sample)
	{
		const float Ang = Rng.FRandRange(0.f, 2.f * PI);
		const float Dist = FMath::Sqrt(Rng.FRandRange(0.02f, 1.f)) * 2100.f;
		const FVector XY = FocusCenter + Fwd2D * (FMath::Cos(Ang) * Dist) + Right2D * (FMath::Sin(Ang) * Dist);

		FHitResult TopHit;
		const FVector Start(XY.X, XY.Y, Cam.Z + 1800.f);
		const FVector End(XY.X, XY.Y, Cam.Z - 2200.f);
		if (!W->LineTraceSingleByChannel(TopHit, Start, End, ECC_WorldStatic, QP)) continue;

		FHitResult BelowHit;
		const FVector UnderStart = TopHit.Location - FVector(0, 0, 18.f);
		const FVector UnderEnd = TopHit.Location - FVector(0, 0, 1800.f);
		bool bHasDrop = false;
		FVector Anchor = TopHit.Location - FVector(0, 0, 5.f);
		float DropGroundZ = TopHit.Location.Z - 200.f;

		if (W->LineTraceSingleByChannel(BelowHit, UnderStart, UnderEnd, ECC_WorldStatic, QP) && (TopHit.Location.Z - BelowHit.Location.Z) >= 60.f)
		{
			bHasDrop = true;
			DropGroundZ = BelowHit.Location.Z + 4.f;
		}
		else
		{
			const float EaveAng = Rng.FRandRange(0.f, 2.f * PI);
			const FVector EdgeXY = TopHit.Location + FVector(FMath::Cos(EaveAng) * 42.f, FMath::Sin(EaveAng) * 42.f, 0.f);
			FHitResult EdgeHit;
			if (W->LineTraceSingleByChannel(EdgeHit, FVector(EdgeXY.X, EdgeXY.Y, TopHit.Location.Z + 30.f), FVector(EdgeXY.X, EdgeXY.Y, TopHit.Location.Z - 1400.f), ECC_WorldStatic, QP))
			{
				if ((TopHit.Location.Z - EdgeHit.Location.Z) >= 55.f)
				{
					bHasDrop = true;
					Anchor = FVector(EdgeXY.X, EdgeXY.Y, TopHit.Location.Z - 6.f);
					DropGroundZ = EdgeHit.Location.Z + 4.f;
				}
			}
		}
		if (!bHasDrop) continue;

		FPTDrip D;
		D.Origin = Anchor;
		D.GroundZ = DropGroundZ;
		D.Z = FMath::Lerp(DropGroundZ, Anchor.Z, Rng.FRandRange(0.05f, 1.f));
		D.VelZ = Rng.FRandRange(-20.f, -260.f);
		D.Delay = Rng.FRandRange(0.f, 0.75f);
		D.Size = Rng.FRandRange(1.8f, 3.0f);
		Drips.Add(D);
		++EnvAdded;
	}
	LastDripCam = Cam;
}

void UPTWeatherSubsystem::UpdateDrips(float Dt, const FVector& Cam)
{
	if (!DripISM) return;
	const float ActiveWet = FMath::Clamp((Wetness - 0.12f) / 0.88f, 0.f, 1.f);
	if (ActiveWet <= 0.01f || Snow > 0.45f)
	{
		if (DripISM->GetInstanceCount() > 0) DripISM->ClearInstances();
		Drips.Reset();
		return;
	}

	DripRefreshTimer -= Dt;
	if (DripRefreshTimer <= 0.f || Drips.Num() == 0 || FVector::DistSquared(Cam, LastDripCam) > 550.f * 550.f)
	{
		RefreshDripAnchors(Cam);
		DripRefreshTimer = 1.4f;
	}

	const int32 MaxActive = FMath::Clamp(FMath::RoundToInt(Drips.Num() * FMath::Lerp(0.35f, 1.f, ActiveWet)), 0, Drips.Num());
	TArray<FTransform> Xf;
	Xf.Reserve(MaxActive);

	for (int32 i = 0; i < MaxActive; ++i)
	{
		FPTDrip& D = Drips[i];
		if (AActor* FA = D.FollowActor.Get())
		{
			const FVector FLoc = FA->GetActorLocation();
			D.Origin = FLoc + D.LocalOff;
			D.GroundZ = FLoc.Z + 4.f;
		}

		if (D.Delay > 0.f)
		{
			D.Delay -= Dt;
			D.Z = D.Origin.Z;
			D.VelZ = -25.f;
			continue;
		}

		// Fall strictly downward under gravity from eave / branch / ledge / person to ground
		D.VelZ = FMath::Max(D.VelZ - 980.f * Dt, -900.f);
		D.Z += D.VelZ * Dt;
		if (D.Z <= D.GroundZ)
		{
			D.Z = D.Origin.Z;
			D.VelZ = -25.f;
			D.Delay = Rng.FRandRange(0.08f, 0.70f) / FMath::Max(0.35f, ActiveWet);
			continue;
		}

		const FVector Pos(D.Origin.X, D.Origin.Y, D.Z);
		FVector ToCam = (Cam - Pos).GetSafeNormal();
		if (ToCam.IsNearlyZero()) ToCam = FVector(1.f, 0.f, 0.f);
		const FVector UpAxis = FVector::UpVector;
		FVector Right = FVector::CrossProduct(UpAxis, ToCam).GetSafeNormal();
		if (Right.IsNearlyZero()) Right = FVector::RightVector;
		const FVector Face = FVector::CrossProduct(Right, UpAxis).GetSafeNormal();
		const FQuat Q = FMatrix(Right, UpAxis, Face, FVector::ZeroVector).ToQuat();

		const float SpeedFrac = FMath::Clamp(-D.VelZ / 850.f, 0.f, 1.f);
		const float WScale = (D.Size / 100.f);
		const float HScale = FMath::Lerp(0.06f, 0.22f, SpeedFrac);
		Xf.Add(FTransform(Q, Pos, FVector(WScale, HScale, 1.f)));
	}

	if (DripISM->GetInstanceCount() != Xf.Num())
	{
		DripISM->ClearInstances();
		if (Xf.Num()) DripISM->AddInstances(Xf, false, true);
	}
	else if (Xf.Num())
	{
		DripISM->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
	}
}

void UPTWeatherSubsystem::UpdateAurora(float Dt, const FVector& Cam, float Hour, float TempC)
{
	if (!AuroraISM) return;
	const bool bNightSky = (Hour >= 19.5f || Hour <= 5.0f);
	const bool bColdClear = bNightSky && (Current == EPTWeather::Clear) && (TempC <= 12.f);
	const float TargetA = (bAuroraForced && bNightSky) ? 1.f : (bColdClear ? 0.85f : 0.f);
	Aurora = FMath::FInterpTo(Aurora, TargetA, Dt, bAuroraForced ? 2.5f : 0.35f);
	if (Aurora < 0.03f)
	{
		if (AuroraISM->GetInstanceCount() > 0) AuroraISM->ClearInstances();
		if (AuroraVioletISM && AuroraVioletISM->GetInstanceCount() > 0) AuroraVioletISM->ClearInstances();
		if (AuroraReflectISM && AuroraReflectISM->GetInstanceCount() > 0) AuroraReflectISM->ClearInstances();
		return;
	}
	const float Tm = GetWorld()->GetTimeSeconds();
	FVector CamFwd = FVector(1.f, 0.f, 0.f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	FVector CamFwd2D = FVector(CamFwd.X, CamFwd.Y, 0.f).GetSafeNormal();
	if (CamFwd2D.IsNearlyZero()) CamFwd2D = FVector(1.f, 0.f, 0.f);
	const float BaseYaw = FMath::Atan2(CamFwd2D.Y, CamFwd2D.X);

	const int32 NHigh = 36, NLow = 36;
	TArray<FTransform> XfG; XfG.Reserve(NHigh + NLow);
	for (int32 i = 0; i < NHigh; ++i)
	{
		const float u = (float)i / (float)(NHigh - 1);
		const float Ang = FMath::Lerp(-1.15f, 1.15f, u) + 0.08f * FMath::Sin(Tm * 0.22f + u * 4.f);
		const float Dist = 24000.f + 3200.f * FMath::Sin(u * PI * 3.f + Tm * 0.35f);
		const float WaveY = 2000.f * FMath::Sin(u * PI * 5.f + Tm * 0.45f);
		const float BaseZ = 6800.f + 1100.f * FMath::Sin(u * PI * 2.f + Tm * 0.28f);
		const float EdgeFade = FMath::Sin(u * PI);
		const float Pulse = 0.65f + 0.35f * FMath::Sin(Tm * 0.9f + i * 0.37f);
		const float H = FMath::Max(1.f, (20.f + 26.f * EdgeFade * Pulse) * Aurora);
		const FVector P = Cam + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist + WaveY, BaseZ);
		const FRotator Rot(90.f, FMath::RadiansToDegrees(Ang) + 12.f * FMath::Sin(Tm * 0.4f + u * 6.f), 6.f * FMath::Sin(Tm * 0.3f + u * 4.f));
		XfG.Add(FTransform(Rot, P, FVector(H * 1.4f, 22.f, 1.f)));
	}
	for (int32 i = 0; i < NLow; ++i)
	{
		const float u = (float)i / (float)(NLow - 1);
		const float Ang = BaseYaw + FMath::Lerp(-0.95f, 0.95f, u) + 0.06f * FMath::Sin(Tm * 0.28f + u * 5.f);
		const float Dist = 11000.f + 1800.f * FMath::Sin(u * PI * 3.f + Tm * 0.42f);
		const float BaseZ = FMath::Max(600.f, Cam.Z * 0.35f) + 650.f + 420.f * FMath::Sin(u * PI * 2.f + Tm * 0.31f);
		const float EdgeFade = FMath::Sin(u * PI);
		const float Pulse = 0.65f + 0.35f * FMath::Sin(Tm * 1.1f + i * 0.43f);
		const float H = FMath::Max(1.f, (10.f + 16.f * EdgeFade * Pulse) * Aurora);
		const FVector P = FVector(Cam.X + FMath::Cos(Ang) * Dist, Cam.Y + FMath::Sin(Ang) * Dist, BaseZ);
		const FRotator Rot(90.f, FMath::RadiansToDegrees(Ang) + 10.f * FMath::Sin(Tm * 0.35f + u * 5.f), 8.f * FMath::Sin(Tm * 0.25f + u * 3.f));
		XfG.Add(FTransform(Rot, P, FVector(H * 1.4f, 16.f, 1.f)));
	}
	if (AuroraISM->GetInstanceCount() != XfG.Num()) { AuroraISM->ClearInstances(); AuroraISM->AddInstances(XfG, false, true); }
	else AuroraISM->BatchUpdateInstancesTransforms(0, XfG, true, true, true);

	if (AuroraVioletISM)
	{
		const int32 NV = 48;
		TArray<FTransform> XfV; XfV.Reserve(NV);
		for (int32 i = 0; i < NV; ++i)
		{
			const bool bLow = (i >= 24);
			const float u = (float)(bLow ? i - 24 : i) / 23.f;
			const float Ang = (bLow ? BaseYaw : 0.f) + FMath::Lerp(bLow ? -0.88f : -1.08f, bLow ? 0.88f : 1.08f, u) + 0.07f * FMath::Sin(Tm * 0.25f + u * 4.5f + 1.2f);
			const float Dist = (bLow ? 11600.f : 24600.f) + (bLow ? 1500.f : 3000.f) * FMath::Sin(u * PI * 3.f + Tm * 0.38f + 0.8f);
			const float BaseZ = bLow ? (FMath::Max(600.f, Cam.Z * 0.35f) + 1750.f + 380.f * FMath::Sin(u * PI * 2.f + Tm * 0.33f)) : (9200.f + 1000.f * FMath::Sin(u * PI * 2.f + Tm * 0.26f));
			const float EdgeFade = FMath::Sin(u * PI);
			const float Pulse = 0.6f + 0.4f * FMath::Sin(Tm * 0.85f + i * 0.51f);
			const float H = FMath::Max(1.f, ((bLow ? 8.f : 14.f) + (bLow ? 12.f : 18.f) * EdgeFade * Pulse) * Aurora);
			const FVector P = bLow ? FVector(Cam.X + FMath::Cos(Ang) * Dist, Cam.Y + FMath::Sin(Ang) * Dist, BaseZ) : (Cam + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, BaseZ));
			const FRotator Rot(90.f, FMath::RadiansToDegrees(Ang) + 10.f * FMath::Sin(Tm * 0.38f + u * 5.f), -6.f * FMath::Sin(Tm * 0.28f + u * 4.f));
			XfV.Add(FTransform(Rot, P, FVector(H * 1.3f, bLow ? 15.f : 20.f, 1.f)));
		}
		if (AuroraVioletISM->GetInstanceCount() != XfV.Num()) { AuroraVioletISM->ClearInstances(); AuroraVioletISM->AddInstances(XfV, false, true); }
		else AuroraVioletISM->BatchUpdateInstancesTransforms(0, XfV, true, true, true);
	}
}

void UPTWeatherSubsystem::ApplyEnvironment(float Dt, bool bSnap)
{
	UPTTimeSubsystem* T = GetWorld()->GetSubsystem<UPTTimeSubsystem>();
	float Sun = 1.f, Sky = 1.f, Fog = 1.f, Overcast = 0.f;
	FLinearColor SkyTint = FLinearColor::White;
	FLinearColor FogTint(0.45f, 0.55f, 0.70f, 1.f);

	switch (Current)
	{
	case EPTWeather::Cloudy:
		Sun = 0.48f; Sky = 0.85f; Fog = 1.35f; Overcast = 0.45f;
		SkyTint = FLinearColor(0.84f, 0.88f, 0.94f, 1.f);
		FogTint = FLinearColor(0.46f, 0.50f, 0.56f, 1.f);
		break;
	case EPTWeather::Rain:
		Sun = 0.18f; Sky = 0.65f; Fog = 2.8f; Overcast = 0.85f;
		SkyTint = FLinearColor(0.68f, 0.75f, 0.84f, 1.f);
		FogTint = FLinearColor(0.30f, 0.36f, 0.44f, 1.f);
		break;
	case EPTWeather::Thunderstorm:
		Sun = 0.08f; Sky = 0.45f; Fog = 3.8f; Overcast = 1.0f;
		SkyTint = FLinearColor(0.56f, 0.62f, 0.74f, 1.f);
		FogTint = FLinearColor(0.22f, 0.27f, 0.35f, 1.f);
		break;
	case EPTWeather::Fog:
		Sun = 0.45f; Sky = 0.82f; Fog = 8.5f; Overcast = 0.65f;
		SkyTint = FLinearColor(0.82f, 0.85f, 0.88f, 1.f);
		FogTint = FLinearColor(0.62f, 0.66f, 0.72f, 1.f);
		break;
	case EPTWeather::Wind:
		Sun = 0.90f; Sky = 0.95f; Fog = 0.85f; Overcast = 0.10f;
		break;
	case EPTWeather::Snow:
		Sun = 0.35f; Sky = 0.88f; Fog = 3.2f; Overcast = 0.72f;
		SkyTint = FLinearColor(0.84f, 0.90f, 1.00f, 1.f);
		FogTint = FLinearColor(0.70f, 0.76f, 0.86f, 1.f);
		break;
	case EPTWeather::Blizzard:
		Sun = 0.14f; Sky = 0.68f; Fog = 8.5f; Overcast = 0.95f;
		SkyTint = FLinearColor(0.76f, 0.84f, 0.96f, 1.f);
		FogTint = FLinearColor(0.66f, 0.73f, 0.84f, 1.f);
		break;
	default:
		break;
	}

	// lightning
	if (Current == EPTWeather::Thunderstorm)
	{
		NextFlash -= Dt;
		if (NextFlash <= 0.f)
		{
			NextFlash = Rng.FRandRange(4.f, 14.f); Flash = 1.f;
			if (USoundBase* S = ThunderSound.LoadSynchronous()) UGameplayStatics::PlaySound2D(GetWorld(), S, Rng.FRandRange(0.6f, 1.f));
		}
	}
	Flash = FMath::Max(0.f, Flash - Dt * 4.f);

	const float I = FMath::Clamp(Intensity, 0.f, 1.f);
	const float TargetSun = FMath::Lerp(1.f, Sun, I);
	const float TargetSky = FMath::Lerp(1.f, Sky, I);
	const float TargetFog = FMath::Lerp(1.f, Fog, I);
	const float TargetOv  = FMath::Lerp(0.f, Overcast, I);
	const FLinearColor TargetSkyT = FMath::Lerp(FLinearColor::White, SkyTint, I);
	const FLinearColor TargetFogT = FMath::Lerp(FLinearColor(0.45f, 0.55f, 0.70f, 1.f), FogTint, I);

	if (bSnap || Dt <= 0.f)
	{
		SmoothedSunMul = TargetSun;
		SmoothedSkyMul = TargetSky;
		SmoothedFogMul = TargetFog;
		SmoothedOvercast = TargetOv;
		SmoothedSkyTint = TargetSkyT;
		SmoothedFogTint = TargetFogT;
	}
	else
	{
		const float Rate = 0.85f;
		SmoothedSunMul = FMath::FInterpTo(SmoothedSunMul, TargetSun, Dt, Rate);
		SmoothedSkyMul = FMath::FInterpTo(SmoothedSkyMul, TargetSky, Dt, Rate);
		SmoothedFogMul = FMath::FInterpTo(SmoothedFogMul, TargetFog, Dt, Rate);
		SmoothedOvercast = FMath::FInterpTo(SmoothedOvercast, TargetOv, Dt, Rate);
		SmoothedSkyTint = FMath::CInterpTo(SmoothedSkyTint, TargetSkyT, Dt, Rate);
		SmoothedFogTint = FMath::CInterpTo(SmoothedFogTint, TargetFogT, Dt, Rate);
	}

	if (T)
	{
		T->WeatherSunMul = SmoothedSunMul + Flash * 6.f;
		T->WeatherSkyMul = SmoothedSkyMul + Flash * 2.f;
		T->WeatherFogMul = SmoothedFogMul;
		T->WeatherOvercast = SmoothedOvercast;
		T->WeatherSkyTint = SmoothedSkyTint;
		T->WeatherFogTint = SmoothedFogTint;
	}
	if (MPC)
	{
		const float Elev = T ? T->GetSunElevationDeg() : 30.f;
		const float DayFactor = FMath::Clamp((Elev + 6.f) / 28.f, 0.20f, 1.f);
		const float PrecipBright = DayFactor * FMath::Lerp(1.0f, 0.82f, SmoothedOvercast) + Flash * 0.6f;

		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "Wetness", Wetness);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "Snow", Snow);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "AutumnTint", Autumn);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "SpringTint", Spring);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "Wind", Wind);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "Rain", IsRaining() ? Intensity : 0.f);
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), MPC, "WeatherBright", PrecipBright);
	}
	// audio hooks
	auto Loop = [this](TObjectPtr<UAudioComponent>& AC, const TSoftObjectPtr<USoundBase>& Snd, float Vol)
	{
		if (!AC && Vol > 0.01f) if (USoundBase* S = Snd.LoadSynchronous()) AC = UGameplayStatics::SpawnSound2D(GetWorld(), S, Vol, 1.f, 0.f, nullptr, true, false);
		if (AC) AC->SetVolumeMultiplier(FMath::Max(Vol, 0.001f));
	};
	Loop(RainAudio, RainLoop, IsRaining() ? Intensity : 0.f);
	Loop(WindAudio, WindLoop, Wind);
}

static FAutoConsoleCommandWithWorldAndArgs GWeatherSet(TEXT("pt.weather"), TEXT("pt.weather <Clear|Cloudy|Rain|Thunderstorm|Fog|Wind|Snow|Blizzard>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTWeatherSubsystem* S = W ? W->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
		if (!S || !A.Num()) return;
		for (int32 i = 0; i < 8; ++i) if (A[0].Equals(GWeatherNames[i], ESearchCase::IgnoreCase)) S->SetWeather((EPTWeather)i, true);
	}));
static FAutoConsoleCommandWithWorldAndArgs GSeasonSet(TEXT("pt.season"), TEXT("pt.season <0-3> (Spring, Summer, Autumn, Winter)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W || !A.Num()) return;
		const ESeason NewS = (ESeason)FMath::Clamp(FCString::Atoi(*A[0]), 0, 3);
		if (UPTTimeSubsystem* T = W->GetSubsystem<UPTTimeSubsystem>()) T->DebugSetSeason(NewS);
		if (UPTWeatherSubsystem* S = W->GetSubsystem<UPTWeatherSubsystem>()) S->OnSeasonForced(NewS);
	}));


