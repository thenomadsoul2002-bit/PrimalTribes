// Map fixes: find and drop scattered plants/rocks that float above (or sink below) the ground.
// PCG / foliage instances keep the height they were generated at; when the terrain is later reshaped (river carving,
// camp levelling, landscape edits) they are left hanging in the air. This snaps every instance to the real surface.
#include "CoreMinimal.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Landscape.h"
#include "LandscapeProxy.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"

static float GPTSnapTol = 12.f; static FAutoConsoleVariableRef CVSnapTol(TEXT("pt.map.snaptol"), GPTSnapTol, TEXT("instances further than this (cm) from the ground get snapped"));
static int32 GPTSnapAuto = 1; static FAutoConsoleVariableRef CVSnapAuto(TEXT("pt.map.autosnap"), GPTSnapAuto, TEXT("1 = snap floating scattered plants/rocks to the ground when a game starts"));

static bool PTGroundZ(UWorld* W, const TArray<ALandscapeProxy*>& Ls, const FVector& P, float& OutZ)
{
	for (ALandscapeProxy* L : Ls) if (L) { const TOptional<float> H = L->GetHeightAtLocation(P, EHeightfieldSource::Complex); if (H.IsSet()) { OutZ = H.GetValue(); return true; } }
	// fallback: trace straight down and take the first landscape hit
	TArray<FHitResult> Hits; FCollisionQueryParams Q(SCENE_QUERY_STAT(PTSnap), true);
	if (W->LineTraceMultiByChannel(Hits, P + FVector(0, 0, 20000.f), P - FVector(0, 0, 20000.f), ECC_Visibility, Q) || Hits.Num())
		for (const FHitResult& Hh : Hits) if (Hh.GetActor() && Hh.GetActor()->IsA<ALandscapeProxy>()) { OutZ = Hh.ImpactPoint.Z; return true; }
	FHitResult H1; if (W->LineTraceSingleByObjectType(H1, P + FVector(0, 0, 20000.f), P - FVector(0, 0, 20000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && H1.GetActor() && H1.GetActor()->IsA<ALandscapeProxy>()) { OutZ = H1.ImpactPoint.Z; return true; }
	return false;
}
// is this ISM ours (huts, props, forest the game spawns itself and places with its own traces)? only fix scattered vegetation/rocks
static bool PTIsScatter(UInstancedStaticMeshComponent* C)
{
	const AActor* O = C->GetOwner(); if (!O) return false;
	const FString Cls = O->GetClass()->GetName();
	return Cls == TEXT("Actor") || Cls.Contains(TEXT("PCG")) || Cls.Contains(TEXT("Foliage")) || C->GetName().Contains(TEXT("PCG")) || C->ComponentTags.Contains(FName(TEXT("PCG Generated Component")));
}
int32 PTSnapScatter(UWorld* W, bool bFix, bool bLog)
{
	if (!W) return 0;
	TArray<ALandscapeProxy*> Ls; for (TActorIterator<ALandscapeProxy> It(W); It; ++It) Ls.Add(*It);
	if (bLog)
	{
		TMap<FString, int32> Own; for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It) if (It->GetWorld() == W && It->GetOwner()) Own.FindOrAdd(It->GetOwner()->GetClass()->GetName() + TEXT(" / ") + (It->GetStaticMesh() ? It->GetStaticMesh()->GetName() : TEXT("-"))) += It->GetInstanceCount();
		UE_LOG(LogTemp, Log, TEXT("[PTMapSnap] landscapes %d, instanced groups %d"), Ls.Num(), Own.Num());
		if (false) for (const auto& KV : Own) if (KV.Value > 50) UE_LOG(LogTemp, Log, TEXT("[PTMapSnap]   group %s : %d"), *KV.Key, KV.Value);
	}
	if (!Ls.Num()) return 0;
	struct FSt { int32 N = 0, Up = 0, Down = 0; float Max = 0.f; FVector At = FVector::ZeroVector; };
	TMap<FString, FSt> Stats; int32 Fixed = 0, Total = 0, Miss = 0; int32 Hist[8] = { 0 };
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		UInstancedStaticMeshComponent* C = *It; if (!C || C->GetWorld() != W || !PTIsScatter(C) || !C->GetStaticMesh()) continue;
		const int32 N = C->GetInstanceCount(); if (!N) continue;
		FSt& S = Stats.FindOrAdd(C->GetStaticMesh()->GetName());
		bool bDirty = false;
		for (int32 i = 0; i < N; ++i)
		{
			FTransform T; if (!C->GetInstanceTransform(i, T, true)) continue; ++S.N; ++Total;
			const FVector P = T.GetLocation(); float GZ;
			if (!PTGroundZ(W, Ls, P, GZ)) { ++Miss; continue; }
			// the pivot of a plant/rock should sit at (or slightly into) the ground
			const float D = (float)P.Z - GZ; { const float AD = FMath::Abs(D); ++Hist[AD < 2 ? 0 : AD < 5 ? 1 : AD < 12 ? 2 : AD < 30 ? 3 : AD < 100 ? 4 : AD < 300 ? 5 : AD < 1000 ? 6 : 7]; }
			if (D > GPTSnapTol) // floating only: sunk rocks/grass roots are intentional
			{
				if (D > 0) ++S.Up; else ++S.Down; if (FMath::Abs(D) > FMath::Abs(S.Max)) { S.Max = D; S.At = P; }
				if (bFix) { T.SetLocation(FVector(P.X, P.Y, GZ - 2.f)); C->UpdateInstanceTransform(i, T, true, false, true); bDirty = true; ++Fixed; }
			}
		}
		if (bDirty) C->MarkRenderStateDirty();
	}
	if (bLog)
	{
		UE_LOG(LogTemp, Log, TEXT("[PTMapSnap] %d scattered instances checked, %d %s, %d without ground. |dz| <2:%d <5:%d <12:%d <30:%d <100:%d <300:%d <1000:%d more:%d"), Total, Fixed, bFix ? TEXT("snapped to the ground") : TEXT("(audit only)"), Miss, Hist[0], Hist[1], Hist[2], Hist[3], Hist[4], Hist[5], Hist[6], Hist[7]);
		for (const auto& KV : Stats) if (KV.Value.Up + KV.Value.Down > 0)
			UE_LOG(LogTemp, Log, TEXT("[PTMapSnap]   %-40s %6d inst  floating %5d  buried %5d  worst %+.0f cm at %s"), *KV.Key, KV.Value.N, KV.Value.Up, KV.Value.Down, KV.Value.Max, *KV.Value.At.ToCompactString());
	}
	return Fixed;
}
static FAutoConsoleCommandWithWorldAndArgs GPTMapAudit(TEXT("pt.map.audit"), TEXT("pt.map.audit: list scattered plants/rocks that float or are buried"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { PTSnapScatter(W, false, true); }));
static FAutoConsoleCommandWithWorldAndArgs GPTMapSnap(TEXT("pt.map.snap"), TEXT("pt.map.snap: put every floating scattered plant/rock back on the ground"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { PTSnapScatter(W, true, true); }));

// run the snap automatically a few seconds after a game world starts (landscape collision is streamed in by then)
static FDelegateHandle GPTSnapHook = FWorldDelegates::OnPostWorldInitialization.AddLambda([](UWorld* W, const UWorld::InitializationValues)
{
	if (!W || !W->IsGameWorld()) return;
	TWeakObjectPtr<UWorld> WW(W);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WW](float) { if (UWorld* X = WW.Get()) if (GPTSnapAuto) PTSnapScatter(X, true, true); return false; }), 8.f);
});