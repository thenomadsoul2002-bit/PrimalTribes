// PrimalTribes S8 - chop-able forest: Quixel Megaplant trees (free with Unreal via Fab) placed around every camp and along the forest edge,
// solid to people/animals (agent obstacle grid), fell with an animation, leave a stump, give logs that are hauled to the woodpile.
#include "PTEcosystemSubsystem.h"
#include "WaterBodyRiverActor.h"
#include "WaterBodyRiverComponent.h"
#include "WaterSplineComponent.h"
#include "WaterZoneActor.h"
#include "EngineUtils.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "Components/BrushComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/UObjectIterator.h"
#include "LandscapeProxy.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "WaterSplineMetadata.h"
#include "Components/SplineComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
// perf: animated (wind) instanced skinned trees are expensive in ray tracing and virtual shadow maps
static int32 GPTForestShadow = 1; static FAutoConsoleVariableRef CVPTForestShadow(TEXT("pt.forest.shadow"), GPTForestShadow, TEXT("trees cast shadows"));
static int32 GPTForestCull = 30000; static FAutoConsoleVariableRef CVPTForestCull(TEXT("pt.forest.cull"), GPTForestCull, TEXT("tree cull distance"));
static FAutoConsoleCommandWithWorldAndArgs GPTForestCmd(TEXT("pt.forest"), TEXT("pt.forest <vis|shadow|rt|cull> <value>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W || A.Num() < 2) return; UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>(); if (!E) return;
		const int32 V = FCString::Atoi(*A[1]);
		for (UInstancedSkinnedMeshComponent* C : E->ForestISK) if (C) {
			if (A[0] == TEXT("vis")) C->SetVisibility(V != 0);
			else if (A[0] == TEXT("shadow")) C->SetCastShadow(V != 0);
			else if (A[0] == TEXT("rt")) { C->bVisibleInRayTracing = V != 0; C->MarkRenderStateDirty(); }
			else if (A[0] == TEXT("cull")) C->SetCullDistances(0, V);
		}
		UE_LOG(LogTemp, Log, TEXT("[PTForest] %s %d"), *A[0], V);
	}));

static const TCHAR* GPTTreeMesh[] = {
	TEXT("/Game/Megaplant_Library/Tree_English_Oak/Tree_English_Oak_Forest_01/Tree_English_Oak_Forest_01_A.Tree_English_Oak_Forest_01_A"),
	TEXT("/Game/Megaplant_Library/Tree_English_Oak/Tree_English_Oak_Forest_01/Tree_English_Oak_Forest_01_B.Tree_English_Oak_Forest_01_B"),
	TEXT("/Game/Megaplant_Library/Tree_European_Beech/Tree_European_Beech_01/Tree_European_Beech_01_A.Tree_European_Beech_01_A"),
	TEXT("/Game/Megaplant_Library/Tree_European_Beech/Tree_European_Beech_01/Tree_European_Beech_01_B.Tree_European_Beech_01_B"),
	TEXT("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_B.Tree_Black_Alder_01_B"),
	TEXT("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_C.Tree_Black_Alder_01_C"),
};

void UPTEcosystemSubsystem::ForestInit()
{
	bForestInit = true;
	if (!Visuals || Tribes.Num() == 0) return;
	for (int32 k = 0; k < UE_ARRAY_COUNT(GPTTreeMesh); ++k)
	{
		USkinnedAsset* SA = LoadObject<USkinnedAsset>(nullptr, GPTTreeMesh[k], nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!SA) { UE_LOG(LogTemp, Warning, TEXT("[PTForest] missing %s"), GPTTreeMesh[k]); ForestISK.Add(nullptr); continue; }
		UInstancedSkinnedMeshComponent* C = NewObject<UInstancedSkinnedMeshComponent>(Visuals);
		C->SetupAttachment(Visuals->GetRootComponent()); C->SetSkinnedAssetAndUpdate(SA); C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(GPTForestShadow != 0); C->bVisibleInRayTracing = false; C->bAffectDistanceFieldLighting = false; C->SetCullDistances(0, GPTForestCull);
		C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); ForestISK.Add(C);
		UE_LOG(LogTemp, Log, TEXT("[PTForest] tree mesh %d %s bounds %s"), k, *SA->GetName(), *SA->GetBounds().BoxExtent.ToCompactString());
	}
	{ // stumps and dropped logs: simple bark-coloured cylinders
		UStaticMesh* Cy = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		StumpMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/tree_stump_01.tree_stump_01"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UStaticMesh* LogM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (StumpMesh) { StumpRealISM = NewObject<UInstancedStaticMeshComponent>(Visuals); StumpRealISM->SetupAttachment(Visuals->GetRootComponent()); StumpRealISM->SetStaticMesh(StumpMesh); StumpRealISM->SetMobility(EComponentMobility::Movable); StumpRealISM->SetCollisionEnabled(ECollisionEnabled::NoCollision); StumpRealISM->RegisterComponent(); StumpRealISM->SetWorldTransform(FTransform::Identity); }
		if (LogM) { LogISM = NewObject<UInstancedStaticMeshComponent>(Visuals); LogISM->SetupAttachment(Visuals->GetRootComponent()); LogISM->SetStaticMesh(LogM); LogISM->SetMobility(EComponentMobility::Movable); LogISM->SetCollisionEnabled(ECollisionEnabled::NoCollision); LogISM->RegisterComponent(); LogISM->SetWorldTransform(FTransform::Identity); }
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		StumpISM = NewObject<UInstancedStaticMeshComponent>(Visuals); StumpISM->SetupAttachment(Visuals->GetRootComponent()); StumpISM->SetStaticMesh(Cy);
		StumpISM->SetMobility(EComponentMobility::Movable); StumpISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Base) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, StumpISM); M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.09f, 0.06f, 0.035f)); StumpISM->SetMaterial(0, M); }
		StumpISM->RegisterComponent(); StumpISM->SetWorldTransform(FTransform::Identity);
	}
	FRandomStream R(4242);
	int32 Placed = 0;
	auto Clear = [&](const FVector& P) {
		for (const FVector& O : Obs) if (FVector::DistSquared2D(FVector(O.X, O.Y, 0), P) < FMath::Square(O.Z + 450.f)) return false;
		for (const FPTStore& S : Stores) if (FVector::DistSquared2D(S.Pos, P) < 700.f * 700.f) return false;
		for (const FPTTree& T : Trees) if (FVector::DistSquared2D(T.Pos, P) < 650.f * 650.f) return false;
		float RD = 1e9f; NearestRiver(P, &RD); if (RD < 2600.f || WaterDepthAt(P, P.Z) > 5.f) return false;
		return true; };
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		const FVector V = Tribes[t].Village;
		// a grove close to camp (chop-able in a short walk) and a forest edge further out, denser on one side
		const float EdgeYaw = R.FRandRange(0.f, 360.f);
		for (int32 n = 0, Tries = 0; n < 90 && Tries < 900; ++Tries)
		{
			const bool bEdge = n >= 30;
			const float Ang = bEdge ? FMath::DegreesToRadians(EdgeYaw + R.FRandRange(-70.f, 70.f)) : R.FRandRange(0.f, 2.f * PI);
			const float Rad = bEdge ? R.FRandRange(5500.f, 11000.f) : R.FRandRange(2600.f, 5200.f);
			FVector P = V + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * Rad; P.Z = GroundZ(P.X, P.Y);
			if (!Clear(P)) continue;
			int32 K = R.RandRange(0, ForestISK.Num() - 1); if (!ForestISK.IsValidIndex(K) || !ForestISK[K]) continue;
			FPTTree T; T.Kind = K; T.Pos = P; T.Scale = R.FRandRange(0.85f, 1.2f); T.Yaw = R.FRandRange(0.f, 360.f);
			T.Base = FTransform(FRotator(0.f, T.Yaw, 0.f), P - FVector(0, 0, 15.f), FVector(T.Scale));
			T.Id = ForestISK[K]->AddInstance(T.Base, 0, true).GetAsIndex();
			T.Obs = TreeObs.Add(FVector(P.X, P.Y, 55.f * T.Scale)); TreeKind.Add(1); TreeRef.Add(TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32>(nullptr, -1));
			TreeForest.Add(T.Obs, Trees.Add(T)); ++n; ++Placed;
		}
	}
	ObsT = 0.f; // rebuild the obstacle grid with the new trunks
	UE_LOG(LogTemp, Log, TEXT("[PTForest] placed %d trees"), Placed);
	PlaceRiverBankProps();
}

void UPTEcosystemSubsystem::PlaceRiverBankProps()
{
	if (!Visuals || RiverPts.Num() < 4 || RiverPropISM.Num() > 0) return;

	struct FBankPropDef { const TCHAR* Path; float MinScale; float MaxScale; float SinkFrac; float CullDist; bool bPlant; };
	static const FBankPropDef Defs[] = {
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_moss_set_01/medium_001.medium_001"), 0.55f, 1.35f, 0.25f, 22000.f, false },
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/stone_01/stone_01.stone_01"), 0.45f, 1.25f, 0.28f, 18000.f, false },
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09"), 0.40f, 1.10f, 0.25f, 22000.f, false },
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/boulder_01/boulder_01.boulder_01"), 0.32f, 0.72f, 0.32f, 32000.f, false },
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/fern_02/Plane_006.Plane_006"), 1.00f, 1.90f, 0.04f, 16000.f, true },
		{ TEXT("/Game/PrimalTribes/Environment/PolyHaven/wild_rooibos_bush/Plane_012.Plane_012"), 0.75f, 1.45f, 0.05f, 20000.f, true },
	};

	TArray<float> HalfZ;
	for (const FBankPropDef& D : Defs)
	{
		UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, D.Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UInstancedStaticMeshComponent* ISM = nullptr;
		float HZ = 25.f;
		if (SM)
		{
			ISM = NewObject<UInstancedStaticMeshComponent>(Visuals);
			ISM->SetStaticMesh(SM);
			ISM->SetMobility(EComponentMobility::Static);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(!D.bPlant);
			ISM->SetCullDistances(0, (int32)D.CullDist);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			HZ = FMath::Max(10.f, (float)SM->GetBounds().BoxExtent.Z);
		}
		RiverPropISM.Add(ISM);
		HalfZ.Add(HZ);
	}

	FRandomStream BankRng(8821);
	int32 RockCount = 0, PlantCount = 0;

	for (int32 i = 1; i < RiverPts.Num() - 1; ++i)
	{
		const FVector C = RiverPts[i];
		const FVector Tan = (RiverPts[i + 1] - RiverPts[i - 1]).GetSafeNormal2D();
		if (Tan.IsNearlyZero()) continue;
		const FVector Right(-Tan.Y, Tan.X, 0.f);

		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector Out = Right * (float)Side;
			float ShoreD = -1.f;
			for (float d = 1300.f; d <= 4400.f; d += 120.f)
			{
				const FVector Pr = C + Out * d;
				bool bOk = false;
				const float GZ = TraceGround(Pr.X, Pr.Y, bOk);
				if (bOk && GZ >= C.Z - 12.f) { ShoreD = d; break; }
			}
			if (ShoreD < 0.f) continue;

			const FVector ShoreCenter = C + Out * ShoreD;
			bool bNearCamp = false;
			for (const FPTTribeState& Tr : Tribes)
				if (FVector::DistSquared2D(Tr.Village, ShoreCenter) < 2600.f * 2600.f) { bNearCamp = true; break; }
			if (bNearCamp) continue;

			const int32 NumRocks = BankRng.RandRange(3, 5);
			for (int32 k = 0; k < NumRocks; ++k)
			{
				const int32 Pick = (k == 0 && BankRng.FRand() < 0.28f) ? 3 : BankRng.RandRange(0, 2);
				if (!RiverPropISM.IsValidIndex(Pick) || !RiverPropISM[Pick]) continue;
				const float Along = BankRng.FRandRange(-480.f, 480.f);
				const float Across = (Pick == 3) ? BankRng.FRandRange(220.f, 520.f) : BankRng.FRandRange(-20.f, 260.f);
				FVector Pos = ShoreCenter + Tan * Along + Out * Across;
				bool bOk = false;
				const float GZ = TraceGround(Pos.X, Pos.Y, bOk);
				if (!bOk) continue;
				if (GZ < C.Z - 28.f || GZ > C.Z + 180.f) continue;
				const float Sc = BankRng.FRandRange(Defs[Pick].MinScale, Defs[Pick].MaxScale);
				const float Sink = HalfZ[Pick] * Sc * Defs[Pick].SinkFrac;
				Pos.Z = GZ - Sink;
				const FRotator Rot(BankRng.FRandRange(-10.f, 10.f), BankRng.FRandRange(0.f, 360.f), BankRng.FRandRange(-10.f, 10.f));
				RiverPropISM[Pick]->AddInstance(FTransform(Rot, Pos, FVector(Sc, Sc * BankRng.FRandRange(0.85f, 1.15f), Sc * BankRng.FRandRange(0.70f, 1.05f))), true);
				++RockCount;
			}

			const int32 NumPlants = BankRng.RandRange(2, 4);
			for (int32 k = 0; k < NumPlants; ++k)
			{
				const int32 Pick = (BankRng.FRand() < 0.70f) ? 4 : 5;
				if (!RiverPropISM.IsValidIndex(Pick) || !RiverPropISM[Pick]) continue;
				const float Along = BankRng.FRandRange(-480.f, 480.f);
				const float Across = BankRng.FRandRange(55.f, 360.f);
				FVector Pos = ShoreCenter + Tan * Along + Out * Across;
				bool bOk = false;
				const float GZ = TraceGround(Pos.X, Pos.Y, bOk);
				if (!bOk || GZ < C.Z + 8.f || GZ > C.Z + 200.f) continue;
				const float Sc = BankRng.FRandRange(Defs[Pick].MinScale, Defs[Pick].MaxScale);
				Pos.Z = GZ - 4.f;
				const FRotator Rot(BankRng.FRandRange(-6.f, 6.f), BankRng.FRandRange(0.f, 360.f), BankRng.FRandRange(-6.f, 6.f));
				RiverPropISM[Pick]->AddInstance(FTransform(Rot, Pos, FVector(Sc)), true);
				++PlantCount;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[PTForest] placed %d riverbank rocks and %d shoreline ferns/shrubs"), RockCount, PlantCount);
}

bool UPTEcosystemSubsystem::FellForestTree(int32 ObsIdx, const FVector& From)
{
	const int32* F = TreeForest.Find(ObsIdx); if (!F || !Trees.IsValidIndex(*F)) return false;
	FPTTree& T = Trees[*F]; if (T.FallT > 0.f) return true;
	T.FallT = 0.001f; T.FallDir = (T.Pos - From).GetSafeNormal2D(); if (T.FallDir.IsNearlyZero()) T.FallDir = FVector(1, 0, 0);
	if (StumpRealISM && StumpMesh) { const float Sc = 70.f * T.Scale / FMath::Max(1.f, StumpMesh->GetBounds().BoxExtent.X * 2.f); StumpRealISM->AddInstance(FTransform(FRotator(0.f, T.Yaw, 0.f), T.Pos - FVector(0, 0, 4.f), FVector(Sc)), true); }
	else StumpISM->AddInstance(FTransform(FRotator(0.f, T.Yaw, 0.f), T.Pos + FVector(0, 0, 12.f), FVector(0.55f * T.Scale, 0.55f * T.Scale, 0.45f)), true);
	return true;
}

void UPTEcosystemSubsystem::ForestTick(float Dt)
{
	if (!bForestInit && bTreeObs && Visuals && Tribes.Num() > 0 && bStoreInit) ForestInit();
	if (bForestInit) VegTick();
	for (FPTTree& T : Trees)
	{
		if (T.FallT <= 0.f || T.bGone || !ForestISK.IsValidIndex(T.Kind) || !ForestISK[T.Kind]) continue;
		T.FallT += Dt;
		// topple about the base: slow start, accelerating, thump at 90 degrees
		const float A = FMath::Clamp(FMath::Pow(T.FallT / 3.2f, 2.2f), 0.f, 1.f) * 86.f;
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, T.FallDir).GetSafeNormal();
		const FQuat Q = FQuat(Axis, FMath::DegreesToRadians(A)) * T.Base.GetRotation();
		FTransform X(Q, T.Base.GetLocation(), T.Base.GetScale3D());
		ForestISK[T.Kind]->SetInstanceTransform(FPrimitiveInstanceId{ T.Id }, X, true);
		if (T.FallT > 3.2f && !T.bThud) { T.bThud = true; S2Sound(TEXT("hit0"), T.Pos + T.FallDir * 600.f, 1.f); }
		if (T.FallT > 14.f) { ForestISK[T.Kind]->RemoveInstance(FPrimitiveInstanceId{ T.Id }); T.bGone = true;
			// leave two cut logs where the trunk lay
			for (int32 q = 0; q < 3; ++q) if (LogISM) LogISM->AddInstance(FTransform(FRotator(0.f, T.FallDir.Rotation().Yaw + (q - 1) * 6.f, q * 70.f), T.Pos + T.FallDir * (240.f + q * 125.f) + FVector(0, 0, 14.f + GroundZ(T.Pos.X, T.Pos.Y) - T.Pos.Z), FVector(1.1f, 1.3f * T.Scale, 1.3f * T.Scale)), true); else StumpISM->AddInstance(FTransform(FRotator(90.f, T.FallDir.Rotation().Yaw, 0.f), T.Pos + T.FallDir * (250.f + q * 230.f) + FVector(0, 0, 20.f + GroundZ(T.Pos.X, T.Pos.Y) - T.Pos.Z), FVector(0.4f, 0.4f, 2.f)), true); }
	}
}

// 16 Dec: the scattered forest (PT_Vegetation: wind-animated oaks, beeches, alders, saplings, hazel, bracken) was placed on 11 Dec,
// before the river banks were reshaped: trees floated, sank or stood in the river, and none of them were solid or could be cut.
// A few thousand instances a frame: snap onto the landscape, take out the ones standing in the river, and make the big trees
// within 200 m of a camp real forest trees (solid, right-click to cut, they fall like the camp forest).
struct FPTVegC { TWeakObjectPtr<UInstancedSkinnedMeshComponent> C; int32 ForestK = -1; bool bTree = false; float TrunkR = 55.f; TBitArray<> Done; int32 Cur = 0, Left = 0; };
// 17 Dec: trees that were not near a camp when first scanned wait here (100 m cells). The scan runs on the start screen, so in a
// new game the trees round the spot where the player founds the camp were never made solid or cuttable. They are adopted when a
// camp is within 200 m of them or the camera comes within 250 m, so collision and right-click cutting work wherever you look.
struct FPTTreeCand { int32 Veg = -1, Id = -1; FTransform T; float Gz = 0.f; };
static TMap<FIntPoint, TArray<FPTTreeCand>> GPTTreeCand; static int32 GPTTreeCandN = 0, GPTTreeAdoptedLate = 0, GPTTreeClearedLate = 0;
static FIntPoint PTCandCell(const FVector& P) { return FIntPoint(FMath::FloorToInt(P.X / 10000.f), FMath::FloorToInt(P.Y / 10000.f)); }
static float GPTCampTreeClear = 1800.f; static int32 GPTCampTreesCut = 0; static FAutoConsoleVariableRef CVPTCampTreeClear(TEXT("pt.veg.campclear"), GPTCampTreeClear, TEXT("17 Dec: map trees closer than this (cm) to a camp centre are removed"));
static int32 GPTVegSnap = 1; static FAutoConsoleVariableRef CVPTVegSnap(TEXT("pt.veg.snap"), GPTVegSnap, TEXT("0 = do not move or remove scattered skinned plants (test)"));
static TArray<FPTVegC> GPTVeg; static bool GPTVegInit = false; static int32 GPTVegStat[5] = { 0, 0, 0, 0, 0 }; static bool GPTVegLogged = false;
// 16 Dec: plants standing in the river. The river is up to ~100 m wide in the marshy stretches; the placed plants (PT_Vegetation) and the
// landscape auto-grass (made round the camera from painted layers) both grew where the reshaped banks now lie under the water.
// A plant is wet when it lies within the river's own width (water spline metadata) and below the water surface + 15 cm.
struct FPTRiverS { TWeakObjectPtr<USplineComponent> S; const UWaterSplineMetadata* M = nullptr; };
static TArray<FPTRiverS> GPTRivers; static TSet<FIntPoint> GPTNearRiver; static bool GPTRiverInit = false;
static TSet<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> GPTGrassDone; static int32 GPTGrassCut = 0, GPTGrassComps = 0, GPTPlacedCut = 0;
static int32 GPTGrassWet = 1; static FAutoConsoleVariableRef CVPTGrassWet(TEXT("pt.veg.grasswet"), GPTGrassWet, TEXT("1 = remove plants and auto-grass that stand in the river"));
static void PTRiverInit(UWorld* W)
{
	GPTRiverInit = true; float MaxHW = 0.f;
	// the landscape keeps grass maps saved from older versions of its material (grass in the river): throw them away once so they are rebuilt from the current material
	if (IConsoleVariable* EV = IConsoleManager::Get().FindConsoleVariable(TEXT("grass.GrassMap.EvictAll"))) EV->Set(1, ECVF_SetByCode);
	if (GEngine) GEngine->Exec(W, TEXT("grass.FlushCache"));
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		if (!It->GetClass()->GetName().Contains(TEXT("WaterBodyRiver"))) continue;
		USplineComponent* S = It->FindComponentByClass<USplineComponent>(); if (!S) continue;
		FPTRiverS R; R.S = S; R.M = Cast<UWaterSplineMetadata>(S->GetSplinePointsMetadata()); GPTRivers.Add(R);
		if (R.M) { FString Out; for (const FInterpCurvePoint<float>& Pt : R.M->RiverWidth.Points) Out += FString::Printf(TEXT("%.3f,%.1f\n"), Pt.InVal, 0.5f * Pt.OutVal); FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("riverwidth.txt"))); }
		const float Len = S->GetSplineLength();
		for (float D = 0; D <= Len; D += 1000.f)
		{
			const float K = S->GetInputKeyValueAtDistanceAlongSpline(D); const float HW = R.M ? 0.5f * R.M->RiverWidth.Eval(K, 2000.f) : 2500.f; MaxHW = FMath::Max(MaxHW, HW);
			const FVector P = S->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World); const int32 Rc = FMath::CeilToInt((HW + 6000.f) / 2000.f);
			const FIntPoint C0(FMath::FloorToInt(P.X / 2000.f), FMath::FloorToInt(P.Y / 2000.f));
			for (int32 x = -Rc; x <= Rc; ++x) for (int32 y = -Rc; y <= Rc; ++y) GPTNearRiver.Add(C0 + FIntPoint(x, y));
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[PTVeg] rivers %d, widest %.0f m, cells near water %d"), GPTRivers.Num(), MaxHW * 0.02f, GPTNearRiver.Num());
}
bool PTInRiver(const FVector& P, float Above)
{
	if (!GPTNearRiver.Contains(FIntPoint(FMath::FloorToInt(P.X / 2000.f), FMath::FloorToInt(P.Y / 2000.f)))) return false;
	for (const FPTRiverS& R : GPTRivers)
	{
		USplineComponent* S = R.S.Get(); if (!S) continue;
		const float K = S->FindInputKeyClosestToWorldLocation(P); const FVector C = S->GetLocationAtSplineInputKey(K, ESplineCoordinateSpace::World);
		const float HW = R.M ? 0.5f * R.M->RiverWidth.Eval(K, 2000.f) : 2500.f;
		if (FVector::Dist2D(P, C) < HW + 4500.f && P.Z < C.Z + Above) return true; // water is drawn ~41 m past the river width where the ground is lower
	}
	return false;
}
void UPTEcosystemSubsystem::GrassWetTick()
{
	if (!GPTGrassWet) return;
	{ // Milestone Y: this scan walks every actor in the world; run it ~3x a second instead of every frame (newly streamed scatter is still cleaned within ~0.35 s)
		static double GPTGrassWetNext = 0.0; const double NowGW = FPlatformTime::Seconds();
		if (NowGW < GPTGrassWetNext) return;
		GPTGrassWetNext = NowGW + 0.35;
	}
	if (!GPTRiverInit) PTRiverInit(GetWorld());
	if (GPTRivers.Num() == 0) return;
	int32 Comps = 2;
	auto Clean = [&](UHierarchicalInstancedStaticMeshComponent* C, bool bPlaced)
	{
		GPTGrassDone.Add(C); ++GPTGrassComps; --Comps;
		TArray<int32> Kill; const int32 N = C->GetInstanceCount();
		for (int32 i = 0; i < N; ++i) { FTransform T; if (!C->GetInstanceTransform(i, T, true)) continue; if (PTInRiver(T.GetLocation(), 15.f)) Kill.Add(i); }
		if (Kill.Num()) { C->RemoveInstances(Kill); (bPlaced ? GPTPlacedCut : GPTGrassCut) += Kill.Num(); UE_LOG(LogTemp, Log, TEXT("[PTVeg] %s in the river removed %d of %d (%s); placed %d, auto-grass %d"), bPlaced ? TEXT("plants") : TEXT("grass"), Kill.Num(), N, *GetNameSafe(C->GetStaticMesh()), GPTPlacedCut, GPTGrassCut); }
	};
	for (TActorIterator<AActor> It(GetWorld()); It && Comps > 0; ++It)
	{
		// every scattered-plant actor (PT_Vegetation and the untagged shore/meadow scatter); not the game's own visuals, not landscape (auto-grass now follows the material mask)
		if (It->IsA<ALandscapeProxy>() || It->GetClass()->GetName().Contains(TEXT("Ecosystem")) || It->GetClass()->GetName().Contains(TEXT("PT"))) continue; const bool bPlaced = true;
		TArray<UHierarchicalInstancedStaticMeshComponent*> Cs; It->GetComponents(Cs);
		for (UHierarchicalInstancedStaticMeshComponent* C : Cs) { if (!C || C->GetInstanceCount() == 0 || GPTGrassDone.Contains(C)) continue; Clean(C, bPlaced); if (Comps <= 0) break; }
	}
	if (GPTGrassDone.Num() > 20000) { TSet<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Keep; for (const auto& W : GPTGrassDone) if (W.IsValid()) Keep.Add(W); GPTGrassDone = MoveTemp(Keep); }
}void UPTEcosystemSubsystem::VegTick()
{
	GrassWetTick();
	if (!GPTVegInit)
	{
		GPTVegInit = true;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->ActorHasTag(TEXT("PT_Vegetation"))) continue;
			TArray<UInstancedSkinnedMeshComponent*> Cs; It->GetComponents(Cs);
			for (UInstancedSkinnedMeshComponent* C : Cs)
			{
				if (!C || !C->GetSkinnedAsset() || C->GetInstanceCount() == 0) continue;
				FPTVegC V; V.C = C; const FString N = C->GetSkinnedAsset()->GetName();
				V.bTree = !N.Contains(TEXT("Sapling")) && (N.Contains(TEXT("Oak")) || N.Contains(TEXT("Beech")) || N.Contains(TEXT("Alder")) || N.Contains(TEXT("Hazel")));
				V.TrunkR = N.Contains(TEXT("Hazel")) ? 38.f : 55.f; // hazel: a clump of thin stems
				V.Left = C->GetInstanceCount(); V.Done.Init(false, V.Left);
				UE_LOG(LogTemp, Log, TEXT("[PTVeg] component %s instances %d tree %d"), *N, V.Left, V.bTree ? 1 : 0);
				if (V.bTree) V.ForestK = ForestISK.Add(C);
				if (N.Contains(TEXT("Fern")) || N.Contains(TEXT("Sapling"))) C->SetCastShadow(false); // their shadows stayed after the plant faded out with distance: star shadows on bare ground
				GPTVeg.Add(V);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[PTVeg] %d scattered plant components"), GPTVeg.Num());
	}
	int32 Budget = 2500, Scan = 30000; bool bAdopted = false, bAll = true;
	for (FPTVegC& V : GPTVeg)
	{
		UInstancedSkinnedMeshComponent* C = V.C.Get(); if (!C || V.Left <= 0) continue; bAll = false;
		const int32 N = V.Done.Num();
		while (V.Left > 0 && Budget > 0 && Scan-- > 0)
		{
			const int32 i = V.Cur; V.Cur = (V.Cur + 1) % N; if (V.Done[i]) continue;
			FTransform T; if (!C->GetInstanceTransform(FPrimitiveInstanceId{ i }, T, true)) { V.Done[i] = true; --V.Left; continue; }
			--Budget; const FVector P = T.GetLocation();
			bool bOk; const float Gz = TraceGround(P.X, P.Y, bOk); if (!bOk) continue; // that part of the landscape is not loaded yet: later
			V.Done[i] = true; --V.Left;
			float RD; const FVector R = NearestRiver(P, &RD);
			if (GPTVegSnap && ((RD < 3000.f && Gz < R.Z - 20.f) || PTInRiver(FVector(P.X, P.Y, Gz), 5.f))) { C->RemoveInstance(FPrimitiveInstanceId{ i }); GPTVegStat[2]++; continue; } // stands in the river
			const float Want = Gz - (V.bTree ? 20.f : 4.f), D = P.Z - Want;
			if (GPTVegSnap && FMath::Abs(D) > 15.f) { T.SetLocation(FVector(P.X, P.Y, Want)); C->SetInstanceTransform(FPrimitiveInstanceId{ i }, T, true); GPTVegStat[FMath::Abs(D) > 100.f ? 1 : 0]++; }
			if (V.bTree)
			{
				bool bNear = false, bInCamp = false; for (const FPTTribeState& Tr : Tribes) { const float D2 = FVector::DistSquared2D(Tr.Village, P); if (D2 < 20000.f * 20000.f) bNear = true; if (D2 < GPTCampTreeClear * GPTCampTreeClear) bInCamp = true; }
				if (bInCamp && GPTVegSnap) { C->RemoveInstance(FPrimitiveInstanceId{ i }); GPTVegStat[2]++; ++GPTCampTreesCut; continue; } // 17 Dec: a map tree stood right over a new camp's fire pit
				if (bNear)
				{
					FPTTree Tt; Tt.Kind = V.ForestK; Tt.Id = i; Tt.Pos = FVector(P.X, P.Y, Gz); Tt.Scale = T.GetScale3D().X; Tt.Yaw = T.Rotator().Yaw; Tt.Base = T;
					Tt.Obs = TreeObs.Add(FVector(P.X, P.Y, V.TrunkR * Tt.Scale)); TreeKind.Add(1); TreeRef.Add(TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32>(nullptr, -1));
					TreeForest.Add(Tt.Obs, Trees.Add(Tt)); GPTVegStat[3]++; bAdopted = true;
				}
				else { FPTTreeCand Cd; Cd.Veg = (int32)(&V - GPTVeg.GetData()); Cd.Id = i; Cd.T = T; Cd.Gz = Gz; GPTTreeCand.FindOrAdd(PTCandCell(P)).Add(Cd); ++GPTTreeCandN; }
			}
			GPTVegStat[4]++;
		}
		if (Budget <= 0 || Scan <= 0) break;
	}
	{ // 17 Dec: late adoption round the camps (wherever they were founded) and the camera; trees inside a newly founded camp are taken away
		static double NextAdopt = 0.0; const double NowA = GetWorld()->GetTimeSeconds();
		if (NowA >= NextAdopt)
		{
			NextAdopt = NowA + 1.5;
			TArray<FVector4> Anchors; // X, Y, adopt radius, clear radius
			for (const FPTTribeState& Tr : Tribes) Anchors.Add(FVector4(Tr.Village.X, Tr.Village.Y, 20000.f, GPTCampTreeClear));
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (PC->PlayerCameraManager) { const FVector Cm = PC->PlayerCameraManager->GetCameraLocation(); Anchors.Add(FVector4(Cm.X, Cm.Y, 25000.f, 0.f)); }
			for (const FVector4& An : Anchors)
			{
				const FVector Ctr(An.X, An.Y, 0.f); const float R = An.Z, Rc = An.W;
				const FIntPoint C0 = PTCandCell(Ctr - FVector(R, R, 0)), C1 = PTCandCell(Ctr + FVector(R, R, 0));
				for (int32 cy = C0.Y; cy <= C1.Y; ++cy) for (int32 cx = C0.X; cx <= C1.X; ++cx)
				{
					TArray<FPTTreeCand>* L = GPTTreeCand.Find(FIntPoint(cx, cy)); if (!L) continue;
					for (int32 k = L->Num() - 1; k >= 0; --k)
					{
						const FPTTreeCand& Cd = (*L)[k]; const FVector P = Cd.T.GetLocation(); const float D2 = FVector::DistSquared2D(P, Ctr);
						if (D2 > R * R || !GPTVeg.IsValidIndex(Cd.Veg)) continue;
						const FPTVegC& V = GPTVeg[Cd.Veg]; UInstancedSkinnedMeshComponent* C = V.C.Get();
						if (C)
						{
							if (Rc > 0.f && D2 < Rc * Rc && GPTVegSnap) { C->RemoveInstance(FPrimitiveInstanceId{ Cd.Id }); ++GPTTreeClearedLate; ++GPTCampTreesCut; }
							else
							{
								FPTTree Tt; Tt.Kind = V.ForestK; Tt.Id = Cd.Id; Tt.Pos = FVector(P.X, P.Y, Cd.Gz); Tt.Scale = Cd.T.GetScale3D().X; Tt.Yaw = Cd.T.Rotator().Yaw; Tt.Base = Cd.T;
								Tt.Obs = TreeObs.Add(FVector(P.X, P.Y, V.TrunkR * Tt.Scale)); TreeKind.Add(1); TreeRef.Add(TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32>(nullptr, -1));
								TreeForest.Add(Tt.Obs, Trees.Add(Tt)); ++GPTTreeAdoptedLate; bAdopted = true;
							}
						}
						L->RemoveAtSwap(k); --GPTTreeCandN;
					}
				}
				if (Rc > 0.f) for (FPTTree& Tt : Trees) // a camp founded on top of an adopted tree or a grove tree
					if (!Tt.bGone && Tt.FallT <= 0.f && FVector::DistSquared2D(Tt.Pos, Ctr) < Rc * Rc && ForestISK.IsValidIndex(Tt.Kind) && ForestISK[Tt.Kind])
					{ ForestISK[Tt.Kind]->RemoveInstance(FPrimitiveInstanceId{ Tt.Id }); Tt.bGone = true; if (TreeObs.IsValidIndex(Tt.Obs)) TreeObs[Tt.Obs].Z = 0.f; ++GPTTreeClearedLate; bAdopted = true; }
			}
			static int32 LastLogged = -1; if (GPTTreeAdoptedLate + GPTTreeClearedLate != LastLogged) { LastLogged = GPTTreeAdoptedLate + GPTTreeClearedLate; UE_LOG(LogTemp, Log, TEXT("[PTVeg] late: adopted %d trees (solid, cuttable), cleared %d from camps, %d still waiting"), GPTTreeAdoptedLate, GPTTreeClearedLate, GPTTreeCandN); }
		}
	}
	if (bAdopted) { ObsT = 0.f; bTreeObs = true; } // rebuild the obstacle grid with the new trunks
	static double LastLog = 0.0; const double Now = GetWorld()->GetTimeSeconds();
	if ((Now - LastLog > 20.0 && GPTVegStat[4] > 0) || (bAll && !GPTVegLogged)) { LastLog = Now; if (bAll) GPTVegLogged = true; UE_LOG(LogTemp, Log, TEXT("[PTVeg] checked %d: moved %d (over 1 m %d), out of the river %d, camp trees made solid/cuttable %d%s"), GPTVegStat[4], GPTVegStat[0] + GPTVegStat[1], GPTVegStat[1], GPTVegStat[2], GPTVegStat[3], bAll ? TEXT(" - all done") : TEXT("")); }
}static FAutoConsoleCommandWithWorldAndArgs GPTVegHide(TEXT("pt.veg.hide"), TEXT("pt.veg.hide <name part> [0|1]: hide/show scattered plant components whose mesh name contains it (fault finding)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W || A.Num() < 1) return; const bool bShow = A.Num() > 1 && A[1] == TEXT("1"); int32 N = 0;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (A.Num() > 2 && !It->GetClass()->GetName().Contains(A[2])) continue;
			TArray<UPrimitiveComponent*> Cs; It->GetComponents(Cs);
			for (UPrimitiveComponent* C : Cs)
			{
				FString Nm; if (UInstancedSkinnedMeshComponent* K = Cast<UInstancedSkinnedMeshComponent>(C)) Nm = GetNameSafe(K->GetSkinnedAsset()); else if (UInstancedStaticMeshComponent* S = Cast<UInstancedStaticMeshComponent>(C)) Nm = GetNameSafe(S->GetStaticMesh()); else continue;
				if (Nm.Contains(A[0])) { C->SetVisibility(bShow); C->SetCastShadow(bShow); ++N; UE_LOG(LogTemp, Log, TEXT("[PTVeg] %s %s on %s shadow %d"), bShow ? TEXT("show") : TEXT("hide"), *Nm, *It->GetName(), (int32)C->CastShadow); }
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[PTVeg] %s '%s': %d components"), bShow ? TEXT("show") : TEXT("hide"), *A[0], N);
	}));static FAutoConsoleCommandWithWorldAndArgs GPTVegNear(TEXT("pt.veg.near"), TEXT("list instanced mesh components whose bounds are within N cm of the camera (fault finding)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return; APlayerController* PC = W->GetFirstPlayerController(); if (!PC || !PC->PlayerCameraManager) return;
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation(); FVector Look = Cam + PC->PlayerCameraManager->GetCameraRotation().Vector() * 800.f; { FHitResult H0; if (W->LineTraceSingleByChannel(H0, Cam, Cam + PC->PlayerCameraManager->GetCameraRotation().Vector() * 20000.f, ECC_Visibility)) Look = H0.ImpactPoint; } const float R = A.Num() ? FCString::Atof(*A[0]) : 1500.f;
		int32 N = 0;
		for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
		{
			UInstancedStaticMeshComponent* C = *It; if (!C || C->GetWorld() != W || C->GetInstanceCount() == 0) continue;
			if (!C->GetClass()->GetName().Contains(TEXT("Grass"))) continue;
			const FBox B = C->Bounds.GetBox(); if (B.ComputeSquaredDistanceToPoint(Look) > 3000.f * 3000.f) continue;
			float Bd = 1e9f; FVector Bp = FVector::ZeroVector; for (int32 i = 0; i < C->GetInstanceCount(); ++i) { FTransform T; if (C->GetInstanceTransform(i, T, true)) { const float D = FVector::Dist2D(T.GetLocation(), Look); if (D < Bd) { Bd = D; Bp = T.GetLocation(); } } }
			if (Bd > R) continue;
			{ int32 Tot = 0, InW = 0, Hist[6] = { 0, 0, 0, 0, 0, 0 }; for (int32 i = 0; i < C->GetInstanceCount(); ++i) { FTransform T; if (!C->GetInstanceTransform(i, T, true)) continue; const FVector P = T.GetLocation(); if (FVector::Dist2D(P, Look) > R) continue; ++Tot;
				for (const FPTRiverS& Rv : GPTRivers) if (USplineComponent* S = Rv.S.Get()) { const float K = S->FindInputKeyClosestToWorldLocation(P); const FVector Cc = S->GetLocationAtSplineInputKey(K, ESplineCoordinateSpace::World); const float HW = Rv.M ? 0.5f * Rv.M->RiverWidth.Eval(K, 2000.f) : 2500.f;
					if (FVector::Dist2D(P, Cc) < HW + 60.f) { ++InW; const float dz = P.Z - Cc.Z; Hist[dz < -100.f ? 0 : dz < -15.f ? 1 : dz < 15.f ? 2 : dz < 60.f ? 3 : dz < 200.f ? 4 : 5]++; } } }
			  UE_LOG(LogTemp, Log, TEXT("[PTVegNear] %s: %d within range, %d inside river width; height vs water <-1m %d, -1m..-15 %d, +-15 %d, 15..60 %d, 60..200 %d, >2m %d"), *GetNameSafe(C->GetStaticMesh()), Tot, InW, Hist[0], Hist[1], Hist[2], Hist[3], Hist[4], Hist[5]); }
			UE_LOG(LogTemp, Log, TEXT("[PTVegNear] nearest instance %.0f cm at %s inriver %d"), Bd, *Bp.ToCompactString(), (int32)PTInRiver(Bp, 15.f));
			UE_LOG(LogTemp, Log, TEXT("[PTVegNear] %s mesh %s owner %s (%s) outer %s inst %d vis %d reg %d"), *C->GetClass()->GetName(), *GetNameSafe(C->GetStaticMesh()), *GetNameSafe(C->GetOwner()), C->GetOwner() ? *C->GetOwner()->GetClass()->GetName() : TEXT("-"), *GetNameSafe(C->GetOuter()), C->GetInstanceCount(), (int32)C->IsVisible(), (int32)C->IsRegistered());
			if (++N > 60) break;
		}
		UE_LOG(LogTemp, Log, TEXT("[PTVegNear] look %s: %d components"), *Look.ToCompactString(), N);
		FHitResult H; const bool bH = W->LineTraceSingleByChannel(H, Cam, Cam + PC->PlayerCameraManager->GetCameraRotation().Vector() * 20000.f, ECC_Visibility);
		const FVector Hp = bH ? H.ImpactPoint : Look;
		UE_LOG(LogTemp, Log, TEXT("[PTVegNear] screen centre hits %s at %s (%s)"), bH ? *GetNameSafe(H.GetActor()) : TEXT("nothing"), *Hp.ToCompactString(), bH ? *GetNameSafe(H.GetComponent()) : TEXT("-"));
		for (const FPTRiverS& Rv : GPTRivers) if (USplineComponent* S = Rv.S.Get())
		{
			const FPTRiverS& R2 = Rv; const float K = S->FindInputKeyClosestToWorldLocation(Hp); const FVector C = S->GetLocationAtSplineInputKey(K, ESplineCoordinateSpace::World);
			UE_LOG(LogTemp, Log, TEXT("[PTVegNear] river key %.2f centre %s dist %.0f half width %.0f depth %.0f water z %.0f, point z %.0f, inriver %d"), K, *C.ToCompactString(), FVector::Dist2D(Hp, C), R2.M ? 0.5f * R2.M->RiverWidth.Eval(K, 0.f) : -1.f, R2.M ? R2.M->Depth.Eval(K, 0.f) : -1.f, C.Z, Hp.Z, (int32)PTInRiver(Hp, 15.f));
		}
	}));static FAutoConsoleCommandWithWorldAndArgs GPTPrimNear(TEXT("pt.prim.near"), TEXT("count primitive components by class within N cm of the screen-centre ground point"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return; APlayerController* PC = W->GetFirstPlayerController(); if (!PC || !PC->PlayerCameraManager) return;
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation(); FVector Look = Cam; FHitResult H0; if (W->LineTraceSingleByChannel(H0, Cam, Cam + PC->PlayerCameraManager->GetCameraRotation().Vector() * 20000.f, ECC_Visibility)) Look = H0.ImpactPoint;
		const float R = A.Num() ? FCString::Atof(*A[0]) : 2000.f; TMap<FString, int32> Cnt;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* C = *It; if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible()) continue;
			if (C->Bounds.GetBox().ComputeSquaredDistanceToPoint(Look) > R * R) continue;
			const FString K = C->GetClass()->GetName() + TEXT(" / ") + (C->GetOwner() ? C->GetOwner()->GetClass()->GetName() : FString(TEXT("-")));
			Cnt.FindOrAdd(K)++;
		}
		for (const auto& P : Cnt) UE_LOG(LogTemp, Log, TEXT("[PTPrimNear] %s x%d"), *P.Key, P.Value);
	}));static FAutoConsoleCommandWithWorld GPTWetGrid(TEXT("pt.veg.wetgrid"), TEXT("log ground vs river water level on a 9x9 grid (4 m) round the camera's ground point"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) {
		if (!W) return; APlayerController* PC = W->GetFirstPlayerController(); if (!PC || !PC->PlayerCameraManager) return;
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation(); FVector Look = Cam; FHitResult H0; if (W->LineTraceSingleByChannel(H0, Cam, Cam + PC->PlayerCameraManager->GetCameraRotation().Vector() * 20000.f, ECC_Visibility)) Look = H0.ImpactPoint;
		UE_LOG(LogTemp, Log, TEXT("[PTWet] camera %s look %s"), *Cam.ToCompactString(), *Look.ToCompactString());
		for (int32 y = -4; y <= 4; ++y)
		{
			FString Row;
			for (int32 x = -4; x <= 4; ++x)
			{
				const FVector P = Look + FVector(x * 400.f, y * 400.f, 0.f); FHitResult H; float Gz = -99999.f;
				if (W->LineTraceSingleByChannel(H, P + FVector(0, 0, 20000.f), P - FVector(0, 0, 20000.f), ECC_Visibility)) Gz = H.ImpactPoint.Z;
				float D = 0.f, Wz = 0.f; for (const FPTRiverS& Rv : GPTRivers) if (USplineComponent* S = Rv.S.Get()) { const float K = S->FindInputKeyClosestToWorldLocation(P); const FVector C = S->GetLocationAtSplineInputKey(K, ESplineCoordinateSpace::World); D = FVector::Dist2D(P, C); Wz = C.Z; }
				Row += FString::Printf(TEXT(" %5.0f/%4.0f"), Gz - Wz, D / 100.f);
			}
			UE_LOG(LogTemp, Log, TEXT("[PTWet] %s"), *Row);
		}
		UE_LOG(LogTemp, Log, TEXT("[PTWet] cells: ground minus water level (cm) / distance to river centre (m)"));
	}));// 16 Dec: which animals (and raiders) are trying to move but are not getting anywhere. Call twice; the second call compares.
static TArray<FVector> GPTAnPrev; static double GPTAnT = 0.0;
void UPTEcosystemSubsystem::DbgAnimalStuck()
{
	const double Now = FPlatformTime::Seconds();
	if (GPTAnPrev.Num() != Agents.Num() || Now - GPTAnT > 600.0) { GPTAnPrev.SetNum(Agents.Num()); for (int32 i = 0; i < Agents.Num(); ++i) GPTAnPrev[i] = Agents[i].Pos; GPTAnT = Now; UE_LOG(LogTemp, Log, TEXT("[PTAnStuck] positions stored (%d agents); call again later"), Agents.Num()); return; }
	TMap<FString, FIntPoint> Tally; int32 Shown = 0, Tot = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || !Species.IsValidIndex(A.Species) || !Species[A.Species]) continue;
		const bool bMoving = A.Speed > 10.f && A.State != EPTCreatureState::Rest && A.State != EPTCreatureState::Dead && A.State != EPTCreatureState::Graze && A.State != EPTCreatureState::Work && A.State != EPTCreatureState::Ambush;
		const FString Sp = Species[A.Species]->GetName().Replace(TEXT("DA_Species_"), TEXT(""));
		FIntPoint& T = Tally.FindOrAdd(Sp); ++T.Y;
		if (!bMoving || FVector::Dist2D(A.Pos, GPTAnPrev[i]) > 150.f) continue;
		if (Sp == TEXT("Human") && A.State != EPTCreatureState::Raid && A.State != EPTCreatureState::Attack && A.State != EPTCreatureState::Flee) continue; // people have their own stuck log
		++T.X; ++Tot;
		if (Shown++ < 25) UE_LOG(LogTemp, Log, TEXT("[PTAnStuck] #%d %s state %d speed %.0f at %s target %s (%.0f m away) in river %d"), i, *Sp, (int32)A.State, A.Speed, *A.Pos.ToCompactString(), *A.Target.ToCompactString(), FVector::Dist2D(A.Pos, A.Target) / 100.f, (int32)PTInRiver(A.Pos, 200.f));
	}
	for (const auto& P : Tally) if (P.Value.X) UE_LOG(LogTemp, Log, TEXT("[PTAnStuck] %s: %d of %d not moving although walking"), *P.Key, P.Value.X, P.Value.Y);
	UE_LOG(LogTemp, Log, TEXT("[PTAnStuck] total %d over %.0f s"), Tot, Now - GPTAnT);
	for (int32 i = 0; i < Agents.Num(); ++i) GPTAnPrev[i] = Agents[i].Pos; GPTAnT = Now;
}
static FAutoConsoleCommandWithWorld GPTAnStuckCmd(TEXT("pt.an.stuck"), TEXT("call twice: animals/raiders that walk but do not get anywhere"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (W) if (UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->DbgAnimalStuck(); }));void UPTEcosystemSubsystem::DbgFloor(int32 Tr)
{
	int32 N = 0;
	for (int32 i = 0; i < Agents.Num() && N < 30; ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Tribe != Tr || A.State != EPTCreatureState::Rest) continue; ++N;
		bool bOk; const float GZ = TraceGround(A.Pos.X, A.Pos.Y, bOk);
		FHitResult FH; bool bH = false; { TArray<FHitResult> Hs; GetWorld()->LineTraceMultiByObjectType(Hs, FVector(A.Pos.X, A.Pos.Y, GZ + 175.f), FVector(A.Pos.X, A.Pos.Y, GZ - 5.f), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllStaticObjects)); for (const FHitResult& X : Hs) if (X.GetComponent() && !X.GetComponent()->IsA<UBrushComponent>()) { FH = X; bH = true; break; } }
		FHitResult FV; const bool bV = GetWorld()->LineTraceSingleByChannel(FV, FVector(A.Pos.X, A.Pos.Y, GZ + 175.f), FVector(A.Pos.X, A.Pos.Y, GZ - 5.f), ECC_Visibility);
		UE_LOG(LogTemp, Log, TEXT("[PTFloorDbg] #%d at %s ground %.0f home %s (%.0f m from village) | static hit %d %+.0f %s | vis hit %d %+.0f %s"), i, *A.Pos.ToCompactString(), GZ, *FamHome(i).ToCompactString(), FVector::Dist2D(A.Pos, Tribes[Tr].Village) / 100.f,
			(int32)bH, bH ? FH.ImpactPoint.Z - GZ : 0.f, bH ? *GetNameSafe(FH.GetComponent()) : TEXT("-"), (int32)bV, bV ? FV.ImpactPoint.Z - GZ : 0.f, bV ? *GetNameSafe(FV.GetComponent()) : TEXT("-"));
	}
}
static FAutoConsoleCommandWithWorldAndArgs GPTFloorDbg(TEXT("pt.floor.dbg"), TEXT("pt.floor.dbg <tribe>: resting people, their ground and what is above it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (W) if (UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->DbgFloor(A.Num() ? FCString::Atoi(*A[0]) : 3); }));
void UPTEcosystemSubsystem::RebuildWaterInfoMeshes(UObject* WorldContextObject, float TargetWidthCm)
{
#if WITH_EDITOR
	UWorld* W = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!W) return;
	for (TActorIterator<AWaterBodyRiver> It(W); It; ++It)
	{
		AWaterBodyRiver* River = *It;
		UWaterBodyRiverComponent* WBC = Cast<UWaterBodyRiverComponent>(River->GetWaterBodyComponent());
		UWaterSplineComponent* Sp = River->GetWaterSpline();
		if (!WBC || !Sp) continue;
		WBC->bAffectsLandscape = false;
		const int32 N = Sp->GetNumberOfSplinePoints();
		for (int32 i = 0; i < N; ++i) WBC->SetRiverWidthAtSplineInputKey(float(i), TargetWidthCm);
		Sp->UpdateSpline();
		FOnWaterBodyChangedParams Params;
		Params.bShapeOrPositionChanged = true;
		Params.bWeightmapSettingsChanged = false;
		Params.bUserTriggered = true;
		WBC->UpdateAll(Params);
		// UpdateAll already rebuilds WaterInfoMeshComponents
		WBC->UpdateWaterBodyRenderData();
		River->Modify();
		WBC->Modify();
		UE_LOG(LogTemp, Warning, TEXT("[PTWaterRebuild] Rebuilt %s width=%.0f across %d pts"), *River->GetName(), TargetWidthCm, N);
	}
	for (TActorIterator<AWaterZone> It(W); It; ++It)
	{
		AWaterZone* WZ = *It;
		WZ->MarkForRebuild(EWaterZoneRebuildFlags::All);
		WZ->Modify();
		UE_LOG(LogTemp, Warning, TEXT("[PTWaterRebuild] Marked WaterZone %s for rebuild"), *WZ->GetName());
	}
#endif
}