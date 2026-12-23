// DEMO croc scene (Gideon point 4, croc first): pt.attack croc villager|deer [tribe] [escape 0|1]
// Nile croc (CC BY Animal Animator) lurks submerged at the water's edge, stalks, lunges and clamps the leg (villager) or neck (deer),
// thrashes (Bite_Hold), drags it back into the water and death-rolls; or, with escape 1, lets go and the villager limps out injured.
// Clips: helpers\croc (CROC V2 + knockdown). Children are never chosen. Camera cue on start and on the strike.
#include "PTEcosystemSubsystem.h"
#include "PTPerson.h"
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/BodyInstance.h"

static float GCrocYaw = -90.f; static FAutoConsoleVariableRef CVCrocYaw(TEXT("pt.croc.yawoff"), GCrocYaw, TEXT("croc mesh yaw so the snout points along the heading"));
static float GCrocDepth = 95.f; static FAutoConsoleVariableRef CVCrocDepth(TEXT("pt.croc.depth"), GCrocDepth, TEXT("lurk depth of the croc root below the water (eyes just above)"));
static float GCrocStart = 650.f; static FAutoConsoleVariableRef CVCrocStart(TEXT("pt.croc.start"), GCrocStart, TEXT("croc start distance from the prey (cm)"));
static float GCrocJaw = 184.f; static FAutoConsoleVariableRef CVCrocJaw(TEXT("pt.croc.jaw"), GCrocJaw, TEXT("root to Prey_Socket distance along the heading (cm)"));
static float GCrocCamD = 680.f, GCrocCamH = 190.f, GCrocCamYaw = 55.f;
static FAutoConsoleVariableRef CVCrocCamD(TEXT("pt.croc.camdist"), GCrocCamD, TEXT("croc scene camera distance"));
static FAutoConsoleVariableRef CVCrocCamH(TEXT("pt.croc.camh"), GCrocCamH, TEXT("croc scene camera height"));
static FAutoConsoleVariableRef CVCrocCamYaw(TEXT("pt.croc.camyaw"), GCrocCamYaw, TEXT("croc scene camera yaw offset"));
static float GCrocEdge = 10.f; static FAutoConsoleVariableRef CVCrocEdge(TEXT("pt.croc.edge"), GCrocEdge, TEXT("prey spot past the first dry ground toward the water (cm)"));
static float GCrocMaxUp = -15.f; static FAutoConsoleVariableRef CVCrocMaxUp(TEXT("pt.croc.maxup"), GCrocMaxUp, TEXT("highest croc root at the strike relative to the water (cm)"));
static FString GCrocDeerBone = TEXT("-Neck1"); static FAutoConsoleVariableRef CVCrocDeerBone(TEXT("pt.croc.deerbone"), GCrocDeerBone, TEXT("deer bone the croc grabs (part of the name)"));
static float GCrocFlipV = 0.f; static FAutoConsoleVariableRef CVCrocFlipV(TEXT("pt.croc.flipv"), GCrocFlipV, TEXT("croc skin UV V flip test (material FlipV)"));
static float GCrocDeerRoll = 80.f; static FAutoConsoleVariableRef CVCrocDeerRoll(TEXT("pt.croc.deerroll"), GCrocDeerRoll, TEXT("deer knocked onto its side (deg)"));
static float GCrocCamScale = 1.f; static FAutoConsoleVariableRef CVCrocCamScale(TEXT("pt.croc.camscale"), GCrocCamScale, TEXT("tight croc camera distance scale"));
static float GCrocCamLow = 55.f; static FAutoConsoleVariableRef CVCrocCamLow(TEXT("pt.croc.camlow"), GCrocCamLow, TEXT("tight croc camera height above the water (cm)"));
static float GCrocCamSide = 62.f; static FAutoConsoleVariableRef CVCrocCamSide(TEXT("pt.croc.camside"), GCrocCamSide, TEXT("croc camera yaw off the shoreline, out over the water (deg)"));
static float GCrocFov = 50.f; static FAutoConsoleVariableRef CVCrocFov(TEXT("pt.croc.fov"), GCrocFov, TEXT("croc scene camera FOV"));
static float GCrocBloodZ = 3.f; static FAutoConsoleVariableRef CVCrocBloodZ(TEXT("pt.croc.bloodz"), GCrocBloodZ, TEXT("blood cloud height above the water surface (cm)"));
static int32 GCrocRagdoll = 1; static FAutoConsoleVariableRef CVCrocRagdoll(TEXT("pt.croc.ragdoll"), GCrocRagdoll, TEXT("deer goes limp (physics) on the clamp, hanging from the jaws"));
static float GCrocTint[4] = { 0.045f, 0.05f, 0.04f, 0.95f }; // S33: near-black static FAutoConsoleCommand GCrocTintCmd(TEXT("pt.croc.tint"), TEXT("pt.croc.tint r g b wet: croc skin tint (applies on the next attack)"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { for (int32 k = 0; k < FMath::Min(4, A.Num()); ++k) GCrocTint[k] = FCString::Atof(*A[k]); }));
static int32 GCrocCam = 1; static FAutoConsoleVariableRef CVCrocCam(TEXT("pt.croc.cam"), GCrocCam, TEXT("croc scene drives the camera (camera cue)"));

struct FPTCrocScene
{
	TWeakObjectPtr<UWorld> W; int32 Tribe = 0, Kind = 0, Victim = INDEX_NONE, CrocAgent = INDEX_NONE; bool bEscape = false, bActive = false, bAttached = false, bPersonReady = false;
	TWeakObjectPtr<APTPerson> VP; TWeakObjectPtr<ASkeletalMeshActor> Croc, Deer;
	FVector Shore, Out, Fwd, CrocStart, CrocHit; float WaterZ = 0.f, T = 0.f, LungeT = -1.f, NextBlood = 0.f; int32 Phase = 0; float Heading = 0.f;
	FTSTicker::FDelegateHandle H;
	struct FFx { TWeakObjectPtr<AStaticMeshActor> A; TWeakObjectPtr<UMaterialInstanceDynamic> M; float Age = 0.f, Life = 1.f, S0 = 1.f, S1 = 2.f, Op = 1.f; bool bSplash = false; };
	TArray<FFx> Fx; bool bCamCut = true, bRagdoll = false, bHijackCam = true; float NextSplash = 0.f, CamUp = 0.f;
};
static FPTCrocScene GCS;

static UAnimSequence* PTCrocClip(const TCHAR* N, bool bHuman)
{
	return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Croc/%s%s.%s"), bHuman ? TEXT("Human/") : TEXT(""), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
}
// water FX: dark-red blood clouds on the water surface around the bite, white splash sheets on the lunge and the rolls
static void PTCrocFx(FPTCrocScene& S, FVector L, bool bSplash, float S0, float S1, float Life, float Yaw)
{
	UWorld* W = S.W.Get(); if (!W) return;
	static UStaticMesh* Plane = nullptr; if (!Plane) Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, bSplash ? TEXT("/Game/PrimalTribes/Animals/Croc/FX/M_PT_Splash.M_PT_Splash") : TEXT("/Game/PrimalTribes/Animals/Croc/FX/M_PT_BloodWater.M_PT_BloodWater"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Plane || !Mat) return;
	if (!bSplash) L.Z = S.WaterZ + GCrocBloodZ + FMath::FRandRange(0.f, 0.6f);
	FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* A = W->SpawnActor<AStaticMeshActor>(L, bSplash ? FRotator(0.f, Yaw, 90.f) : FRotator(0.f, Yaw, 0.f), SP);
	if (!A) return; UStaticMeshComponent* M = A->GetStaticMeshComponent(); M->SetMobility(EComponentMobility::Movable); M->SetStaticMesh(Plane); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->SetCastShadow(false); M->SetReceivesDecals(false);
	UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Mat, A); M->SetMaterial(0, D); D->SetScalarParameterValue(TEXT("Opacity"), 0.f);
	A->SetActorScale3D(FVector(S0));
	FPTCrocScene::FFx F; F.A = A; F.M = D; F.Life = Life; F.S0 = S0; F.S1 = S1; F.bSplash = bSplash; F.Op = bSplash ? 0.95f : FMath::FRandRange(0.75f, 0.92f); S.Fx.Add(F); if (!bSplash) S.Fx.Last().Op = FMath::FRandRange(0.78f, 0.95f);
}
static void PTCrocFxTick(FPTCrocScene& S, float Dt)
{
	for (int32 i = S.Fx.Num() - 1; i >= 0; --i)
	{
		FPTCrocScene::FFx& F = S.Fx[i]; AStaticMeshActor* A = F.A.Get(); F.Age += Dt; const float a = FMath::Clamp(F.Age / F.Life, 0.f, 1.f);
		if (!A || (F.bSplash && a >= 1.f)) { if (A) A->Destroy(); S.Fx.RemoveAt(i); continue; }
		const float Sc = FMath::Lerp(F.S0, F.S1, F.bSplash ? FMath::InterpEaseOut(0.f, 1.f, a, 2.f) : FMath::InterpEaseOut(0.f, 1.f, a, 1.6f));
		if (F.bSplash) A->SetActorScale3D(FVector(Sc, Sc, Sc * 0.9f)); else A->SetActorScale3D(FVector(Sc));
		const float Op = F.bSplash ? F.Op * FMath::Clamp(a * 8.f, 0.f, 1.f) * (1.f - a) : F.Op * FMath::Clamp(F.Age / 0.35f, 0.f, 1.f); // blood stays once spread
		if (UMaterialInstanceDynamic* D = F.M.Get()) D->SetScalarParameterValue(TEXT("Opacity"), Op);
	}
}
static void PTCrocPlay(ASkeletalMeshActor* A, const TCHAR* N, bool bLoop, float Rate = 1.f)
{
	if (!A) return; if (UAnimSequence* S = PTCrocClip(N, false)) { USkeletalMeshComponent* C = A->GetSkeletalMeshComponent(); C->PlayAnimation(S, bLoop); C->SetPlayRate(Rate); }
}
static void PTDeerPlay(ASkeletalMeshActor* A, const TCHAR* N, bool bLoop, float Rate = 1.f)
{
	if (A) UE_LOG(LogTemp, Log, TEXT("[PTCroc] deer clip %s mesh %s"), N, A->GetSkeletalMeshComponent()->GetSkeletalMeshAsset() ? *A->GetSkeletalMeshComponent()->GetSkeletalMeshAsset()->GetPathName() : TEXT("none"));
	if (!A) return; FString NS(N); if (const USkeletalMesh* SM = A->GetSkeletalMeshComponent()->GetSkeletalMeshAsset()) if (SM->GetName().Contains(TEXT("Stag"))) NS.ReplaceInline(TEXT("DeerDoe"), TEXT("DeerStag")); N = *NS; // the species mesh is the stag: use the stag clips
	if (UAnimSequence* S = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/AnimalVarietyPack/DeerStagAndDoe/Animations/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet)) { USkeletalMeshComponent* C = A->GetSkeletalMeshComponent(); C->PlayAnimation(S, bLoop); C->SetPlayRate(Rate); }
}
static void PTHumanPlay(APTPerson* P, const TCHAR* N, bool bHold) { if (P) if (UAnimSequence* S = PTCrocClip(N, true)) P->ScenePlay(S, bHold, 1.f); }
static FName PTFindBone(USkeletalMeshComponent* C, const TCHAR* Part)
{
	if (!C) return NAME_None; for (int32 b = 0; b < C->GetNumBones(); ++b) { const FName N = C->GetBoneName(b); if (N.ToString().Contains(Part)) return N; } return NAME_None;
}

bool UPTEcosystemSubsystem::CrocSceneActive() const { return GCS.bActive; }

void UPTEcosystemSubsystem::CrocEnd()
{
	if (GCS.CrocAgent != INDEX_NONE && Agents.IsValidIndex(GCS.CrocAgent)) { FPTAgent& CA = Agents[GCS.CrocAgent]; if (CA.bAlive && CA.Creature != INDEX_NONE && CreaturePool.IsValidIndex(CA.Creature) && CreaturePool[CA.Creature]) CreaturePool[CA.Creature]->SetActorHiddenInGame(false); if (CA.State == EPTCreatureState::Attack) { CA.State = EPTCreatureState::Wander; CA.TargetAgent = INDEX_NONE; } }
	if (GCS.Victim != INDEX_NONE) { Scripted.Remove(GCS.Victim); Posed.Remove(GCS.Victim); }
	if (APTPerson* P = GCS.VP.Get()) { { TArray<UPrimitiveComponent*> Pr; P->GetComponents<UPrimitiveComponent>(Pr); for (UPrimitiveComponent* Q : Pr) Q->SetReceivesDecals(true); } P->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); P->SceneStop(); }
	if (ASkeletalMeshActor* C = GCS.Croc.Get()) C->Destroy();
	if (ASkeletalMeshActor* D = GCS.Deer.Get()) D->Destroy();
	for (FPTCrocScene::FFx& F : GCS.Fx) if (AStaticMeshActor* A = F.A.Get()) A->Destroy();
	if (GCS.H.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GCS.H);
	GCS = FPTCrocScene();
}

bool UPTEcosystemSubsystem::CrocAttack(int32 t, int32 Kind, bool bEscape)
{
	if (GCS.bActive) CrocEnd();
	if (!Tribes.IsValidIndex(t) || !GetWorld() || RiverPts.Num() == 0) return false;
	const int32 HS = SpeciesIndex("Human"), DS = SpeciesIndex("Deer"), CS = SpeciesIndex("Crocodile");
	FPTCrocScene& S = GCS; S.W = GetWorld(); S.Tribe = t; S.Kind = Kind; S.bEscape = bEscape;
	// water's edge nearest the camp: walk inland from the river point until the ground is above the water
	const FVector V = Tribes[t].Village; const FVector R = NearestRiver(V); S.WaterZ = R.Z;
	S.Out = (R - V).GetSafeNormal2D(); if (S.Out.IsNearlyZero()) S.Out = FVector(1, 0, 0);
	S.Shore = R; for (float d = 0.f; d < 6000.f; d += 40.f) { const FVector P = R - S.Out * d; bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk); if (bOk && G > S.WaterZ + 4.f) { S.Shore = FVector(P.X, P.Y, G); S.Shore += S.Out * GCrocEdge; bool b2 = false; const float G2 = TraceGround(S.Shore.X, S.Shore.Y, b2); if (b2) S.Shore.Z = G2; break; } }
	S.Fwd = FVector(-S.Out.Y, S.Out.X, 0.f); // facing along the shore, the water on the left
	if (Kind == 0)
	{
		int32 Best = INDEX_NONE; float BD = 1e30f;
		for (int32 pass = 0; pass < 2 && Best == INDEX_NONE; ++pass) for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || (pass == 0 && A.Tribe != t) || A.bFemale /* S30: adult men only */ || A.AgeDays < Species[HS]->MaturityDays || BabyMothers.Contains(i) || (A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.8f)) continue; const float D2 = FVector::DistSquared2D(A.Pos, S.Shore); if (D2 < BD) { BD = D2; Best = i; } }
		if (Best == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[PTCroc] no adult villager")); return false; }
		S.Victim = Best; FPTAgent& A = Agents[Best]; A.Pos = S.Shore; A.Target = S.Shore; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f; A.Yaw = S.Fwd.Rotation().Yaw; Posed.Add(Best);
		// croc behind-left, out in the water
		S.CrocStart = S.Shore + (S.Out * 0.8f - S.Fwd * 0.6f).GetSafeNormal2D() * GCrocStart;
	}
	else
	{
		if (DS == INDEX_NONE || Species[DS]->SkeletalMesh.IsNull()) { UE_LOG(LogTemp, Warning, TEXT("[PTCroc] no deer mesh")); return false; }
		USkeletalMesh* DM = Species[DS]->SkeletalMesh.LoadSynchronous();
		FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* D = GetWorld()->SpawnActor<ASkeletalMeshActor>(S.Shore, FRotator(0.f, S.Out.Rotation().Yaw + Species[DS]->MeshYawOffset, 0.f), SP);
		if (!D) return false; D->SetActorScale3D(FVector(Species[DS]->MeshScale)); USkeletalMeshComponent* DC = D->GetSkeletalMeshComponent(); DC->SetMobility(EComponentMobility::Movable); DC->SetSkeletalMesh(DM); DC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DC->SetReceivesDecals(false); PTDeerPlay(D, TEXT("ANIM_DeerDoe_IdleGraze"), true); S.Deer = D;
		S.CrocStart = S.Shore + (S.Out * 0.9f + S.Fwd * 0.3f).GetSafeNormal2D() * GCrocStart; // straight out in front of the drinking deer
	}
	S.CrocStart.Z = S.WaterZ - GCrocDepth;
	{
		USkeletalMesh* CM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/Animals/Croc/SK_Crocodile.SK_Crocodile"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!CM) { UE_LOG(LogTemp, Warning, TEXT("[PTCroc] SK_Crocodile missing")); CrocEnd(); return false; }
		FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		S.Heading = (S.Shore - S.CrocStart).GetSafeNormal2D().Rotation().Yaw;
		ASkeletalMeshActor* C = GetWorld()->SpawnActor<ASkeletalMeshActor>(S.CrocStart, FRotator(0.f, S.Heading + GCrocYaw, 0.f), SP);
		if (!C) { CrocEnd(); return false; }
		USkeletalMeshComponent* CC = C->GetSkeletalMeshComponent(); CC->SetMobility(EComponentMobility::Movable); CC->SetSkeletalMesh(CM); CC->SetCollisionEnabled(ECollisionEnabled::NoCollision); CC->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		{ // the imported slot materials are untextured: use the PBR instances built from the CC BY model's own textures (Animals/Croc/Tex)
			const TArray<FName> Slots = CC->GetMaterialSlotNames();
			for (int32 m = 0; m < Slots.Num(); ++m) { FString N = Slots[m].ToString(); N.RemoveFromStart(TEXT("Nile_Crocodile_"));
				if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Croc/Tex/MI_Croc_%s.MI_Croc_%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet)) CC->SetMaterial(CC->GetMaterialIndex(Slots[m]), MI); }
		}
		for (int32 m = 0; m < CC->GetNumMaterials(); ++m) { const FString PN = GetNameSafe(CC->GetMaterial(m)); if (UMaterialInstanceDynamic* MD = CC->CreateAndSetMaterialInstanceDynamic(m)) { MD->SetScalarParameterValue(TEXT("FlipV"), GCrocFlipV);
			if (!PN.Contains(TEXT("Eye")) || PN.Contains(TEXT("Eyelid"))) { if (!PN.Contains(TEXT("Tongue")) && !PN.Contains(TEXT("Membrane"))) { MD->SetVectorParameterValue(TEXT("Tint"), FLinearColor(GCrocTint[0], GCrocTint[1], GCrocTint[2])); MD->SetScalarParameterValue(TEXT("Wet"), GCrocTint[3]); } } } } // S30: darker, wetter Nile croc
		CC->SetReceivesDecals(false); PTCrocPlay(C, TEXT("A_Croc_Lurk_Submerged"), true); S.Croc = C;
	}
	S.CrocAgent = INDEX_NONE; if (CS != INDEX_NONE) for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == CS) { S.CrocAgent = i; break; }
	for (int32 i = 0; i < Agents.Num(); ++i) { FPTAgent& O = Agents[i]; if (!O.bAlive || Species[O.Species]->bIsHuman || i == S.CrocAgent) continue; // clear the stage: animals nearby move off
		if (FVector::DistSquared2D(O.Pos, S.Shore) < 2500.f * 2500.f) { const FVector Aw = (O.Pos - S.Shore).GetSafeNormal2D(); O.Pos = S.Shore - S.Out * 3200.f + Aw * 600.f; O.Target = O.Pos; O.State = EPTCreatureState::Wander; } }
	if (Kind == 0) for (int32 i = 0; i < Agents.Num(); ++i) if (i != S.Victim && Agents[i].bAlive && Agents[i].Species == HS && FVector::DistSquared2D(Agents[i].Pos, S.Shore) < 900.f * 900.f) { FPTAgent& O = Agents[i]; O.Pos = S.Shore - S.Out * 1400.f; O.Target = O.Pos; }
	S.bActive = true; S.T = 0.f; S.Phase = 0; S.bCamCut = true;
	if (GCrocCam) ViewPointAt(S.Shore + S.Out * 150.f, GCrocCamD * 1.3f, GCrocCamH * 1.3f, S.Out.Rotation().Yaw + 180.f + 35.f + GCrocCamYaw, 60.f); // creates the view camera and streams the spot; CrocTick then drives it tight
	TWeakObjectPtr<UPTEcosystemSubsystem> Self(this);
	S.H = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float Dt) { return Self.IsValid() ? Self->CrocTick(FMath::Min(Dt, 0.1f)) : false; }));
	UE_LOG(LogTemp, Log, TEXT("[PTCroc] start %s tribe %d shore %s water %.0f croc at %s"), Kind ? TEXT("deer") : TEXT("villager"), t, *S.Shore.ToCompactString(), S.WaterZ, *S.CrocStart.ToCompactString());
	if (Kind == 0 && Agents.IsValidIndex(S.Victim)) { const FPTAgent& VA = Agents[S.Victim]; APTPerson* VP = PersonPool.IsValidIndex(VA.Person) ? PersonPool[VA.Person].Get() : nullptr; UE_LOG(LogTemp, Log, TEXT("[PTCroc] victim %d person %d actor %s hidden %d age %.0f"), S.Victim, VA.Person, VP ? *VP->GetActorLocation().ToCompactString() : TEXT("-"), VP ? (int32)VP->IsHidden() : -1, VA.AgeDays); }
	SocLog(t, Kind ? TEXT("A deer drinks at the river's edge. Something stirs under the water.") : TEXT("A villager kneels to drink at the river's edge. Something stirs under the water."));
	return true;
}

void UPTEcosystemSubsystem::CrocCam(FVector Focus, float Dist, float Dt, bool bCut)
{
	FPTCrocScene& S = GCS; UPTEcosystemSubsystem* E = this;
	ACameraActor* CA = Cast<ACameraActor>(ViewCam.Get()); if (!CA || !GCrocCam || !S.bHijackCam) return;
	const float Yaw = S.Out.Rotation().Yaw + 180.f + GCrocCamSide; Dist *= GCrocCamScale; // lens out over the water, clear of the bank grass
	FVector Want = Focus - FRotator(0.f, Yaw, 0.f).Vector() * Dist; S.CamUp = FMath::FInterpTo(S.CamUp, S.Phase == 3 ? 75.f : (S.Phase >= 4 && S.Phase <= 6) ? 60.f : 0.f, Dt, 1.5f); Want.Z = S.WaterZ + GCrocCamLow + S.CamUp; // rises a little for the roll so the blood on the water reads
	bool bOk = false; const float G = E->TraceGround(Want.X, Want.Y, bOk); if (bOk && Want.Z < G + 35.f) Want.Z = G + 35.f;
	const FVector Cur = (bCut || S.bCamCut) ? Want : FMath::VInterpTo(CA->GetActorLocation(), Want, Dt, 3.5f); S.bCamCut = false;
	CA->SetActorLocationAndRotation(Cur, (Focus - Cur).Rotation()); CA->GetCameraComponent()->SetFieldOfView(GCrocFov); E->CamPos = Cur;
}

bool UPTEcosystemSubsystem::CrocTick(float Dt)
{
	FPTCrocScene& S = GCS; ASkeletalMeshActor* C = S.Croc.Get();
	if (!S.bActive || !C || !S.W.IsValid()) { S.bActive = false; return false; }
	USkeletalMeshComponent* CC = C->GetSkeletalMeshComponent();
	S.T += Dt;
	APTPerson* P = nullptr;
	if (S.Kind == 0)
	{
		if (!Agents.IsValidIndex(S.Victim)) { CrocEnd(); return false; }
		FPTAgent& A = Agents[S.Victim];
		if (!S.bPersonReady)
		{
			A.Pos = S.Shore; A.Target = S.Shore; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.Yaw = S.Fwd.Rotation().Yaw;
			if (A.Person != INDEX_NONE && PersonPool.IsValidIndex(A.Person) && PersonPool[A.Person])
			{
				P = PersonPool[A.Person]; S.VP = P; S.bPersonReady = true; Scripted.Add(S.Victim); { TArray<UPrimitiveComponent*> Pr; P->GetComponents<UPrimitiveComponent>(Pr); for (UPrimitiveComponent* Q : Pr) Q->SetReceivesDecals(false); }
				P->SetActorHiddenInGame(false); /* S30: the pooled actor can still be hidden from the last camera spot */ P->SetActorLocationAndRotation(S.Shore, FRotator(0.f, S.Fwd.Rotation().Yaw - 90.f, 0.f)); PTHumanPlay(P, TEXT("A_MH_Human_Drink_Kneel_Idle"), false);
			}
			else if (S.T > 8.f) { UE_LOG(LogTemp, Warning, TEXT("[PTCroc] victim never got a person actor")); CrocEnd(); return false; }
			else return true;
			S.T = 0.f; // the clock starts once the villager is visibly drinking
		}
		P = S.VP.Get(); if (!P) { CrocEnd(); return false; }
	}
	const float LungeAt = 6.0f, StrikeLen = 37.f / 30.f, HoldLen = 2.6f, DragLen = 3.0f, RollLen = 31.f / 30.f * 5.f;
	auto SetCroc = [&](const FVector& L) { C->SetActorLocationAndRotation(L, FRotator(0.f, S.Heading + GCrocYaw, 0.f)); };
	const FVector Prey = S.Kind == 0 ? (P && P->Body ? P->Body->GetSocketLocation(TEXT("calf_l")) : S.Shore) : (S.Deer.IsValid() ? S.Deer->GetSkeletalMeshComponent()->GetSocketLocation(PTFindBone(S.Deer->GetSkeletalMeshComponent(), *GCrocDeerBone)) : S.Shore);
	PTCrocFxTick(S, Dt);
	{ // tight camera: croc head and victim fill the frame, lens just above the waterline
		const FVector Jaw = CC->GetSocketLocation(TEXT("Prey_Socket")); const FVector Body = S.Kind == 0 ? (P ? P->GetActorLocation() + FVector(0, 0, 60.f) : S.Shore) : (S.Deer.IsValid() ? S.Deer->GetSkeletalMeshComponent()->Bounds.Origin : S.Shore);
		const float Sep = FVector::Dist2D(Jaw, Body);
		FVector F = (Jaw + Body) * 0.5f; float D = 420.f;
		if (S.Phase == 0) { F = Body; D = 330.f; }
		else if (S.Phase == 1) { F = FMath::Lerp(Body, C->GetActorLocation(), 0.4f); D = FMath::Max(380.f, Sep * 0.95f + 180.f); }
		else if (S.Phase == 2) D = 300.f; else if (S.Phase == 3) D = 330.f; else if (S.Phase == 4 || S.Phase == 5) D = 400.f; else if (S.Phase == 6) D = 460.f; else if (S.Phase == 10) { F = Body; D = 380.f; }
		F.Z = FMath::Max(F.Z, S.WaterZ + 25.f);
		CrocCam(F, D, Dt, false);
	}
	if (S.Phase == 0 && S.T > 3.0f) { UE_LOG(LogTemp, Log, TEXT("[PTCroc] croc at %s bounds %s ext %s vis %d hid %d mesh %s"), *C->GetActorLocation().ToCompactString(), *CC->Bounds.Origin.ToCompactString(), *CC->Bounds.BoxExtent.ToCompactString(), CC->IsVisible() ? 1 : 0, C->IsHidden() ? 1 : 0, CC->GetSkeletalMeshAsset() ? *CC->GetSkeletalMeshAsset()->GetName() : TEXT("none")); S.Phase = 1; PTCrocPlay(C, TEXT("A_Croc_Stalk_Swim"), true); }
	if (S.Phase == 1)
	{ // stalk: glide in low until about 2.6 m from the prey
		S.Heading = (Prey - C->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw;
		S.CrocHit = Prey - FRotator(0.f, S.Heading, 0.f).Vector() * GCrocJaw; S.CrocHit.Z = FMath::Min(FMath::Max(S.WaterZ - 55.f, Prey.Z - 70.f), S.WaterZ + GCrocMaxUp); // never airborne: the jaws reach up, the body stays in the water
		const FVector Launch = S.CrocHit - FRotator(0.f, S.Heading, 0.f).Vector() * 260.f;
		FVector L = FMath::VInterpConstantTo(C->GetActorLocation(), FVector(Launch.X, Launch.Y, S.WaterZ - GCrocDepth), Dt, 120.f); SetCroc(L);
		if (S.T > LungeAt || FVector::Dist2D(L, Launch) < 20.f)
		{
			S.Phase = 2; S.LungeT = 0.f; S.CrocStart = L; PTCrocPlay(C, TEXT("A_Croc_Lunge_Strike"), false);
			if (S.Kind == 0) PTHumanPlay(P, TEXT("A_MH_Human_Croc_Knockdown"), true);
			S.bCamCut = true; // camera cue: hard cut in close for the strike
			PTCrocFx(S, FVector(L.X, L.Y, S.WaterZ + 40.f) + FRotator(0.f, S.Heading, 0.f).Vector() * 120.f, true, 1.6f, 3.4f, 0.8f, S.Heading + 90.f);
			UE_LOG(LogTemp, Log, TEXT("[PTCroc] lunge"));
		}
		return true;
	}
	if (S.Phase == 2)
	{
		S.LungeT += Dt; const float a = FMath::Clamp(S.LungeT / (13.f / 30.f), 0.f, 1.f);
		SetCroc(FMath::Lerp(S.CrocStart, S.CrocHit, FMath::InterpEaseOut(0.f, 1.f, a, 2.f)));
		if (S.Kind == 1 && S.LungeT > 0.40f && S.LungeT - Dt <= 0.40f) PTDeerPlay(S.Deer.Get(), TEXT("ANIM_DeerDoe_GetHit"), false, 1.2f);
		if (!S.bAttached && S.LungeT >= 13.f / 30.f)
		{ // clamp: snap the leg / neck into the jaws and attach
			S.bAttached = true; const FVector Jaw = CC->GetSocketLocation(TEXT("Prey_Socket"));
			AActor* PA = S.Kind == 0 ? (AActor*)P : (AActor*)S.Deer.Get();
			if (PA) { PA->SetActorLocation(PA->GetActorLocation() + (Jaw - Prey)); PA->AttachToComponent(CC, FAttachmentTransformRules::KeepWorldTransform, TEXT("Prey_Socket")); }
			{ const FVector B = Jaw + S.Out * 50.f; for (int32 k = 0; k < 3; ++k) PTCrocFx(S, B + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 0.f), false, 0.6f, 2.4f + k * 0.5f, 4.f, FMath::FRandRange(0.f, 360.f));
			  PTCrocFx(S, FVector(Jaw.X, Jaw.Y, S.WaterZ + 50.f), true, 1.4f, 3.0f, 0.7f, S.Heading + 90.f); } S.NextBlood = 0.5f;
			if (S.Kind == 1 && GCrocRagdoll && S.Deer.IsValid())
			{ // the deer goes limp: every body simulates except the grabbed leg, which stays locked in the jaws
				USkeletalMeshComponent* DC = S.Deer->GetSkeletalMeshComponent();
				if (DC->GetPhysicsAsset())
				{
					DC->PhysicsTransformUpdateMode = EPhysicsTransformUpdateMode::ComponentTransformIsKinematic;
					DC->SetCollisionProfileName(TEXT("Ragdoll")); DC->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					DC->SetAllBodiesSimulatePhysics(true); DC->SetAllBodiesPhysicsBlendWeight(1.f);
					FName Bn = PTFindBone(DC, *GCrocDeerBone); while (Bn != NAME_None && !DC->GetBodyInstance(Bn, false)) Bn = DC->GetParentBone(Bn); // nearest bone that has a body
					if (FBodyInstance* BI = Bn != NAME_None ? DC->GetBodyInstance(Bn, false) : nullptr) BI->SetInstanceSimulatePhysics(false);
					DC->WakeAllRigidBodies(); S.bRagdoll = true;
					UE_LOG(LogTemp, Log, TEXT("[PTCroc] deer ragdoll on, held by %s (%s)"), *Bn.ToString(), DC->GetBodyInstance(Bn) ? TEXT("body") : TEXT("no body"));
				}
				else UE_LOG(LogTemp, Warning, TEXT("[PTCroc] deer has no physics asset: roll fallback"));
			}
			UE_LOG(LogTemp, Log, TEXT("[PTCroc] clamp jaw %s prey %s"), *Jaw.ToCompactString(), *Prey.ToCompactString());
		}
		if (S.LungeT >= StrikeLen)
		{
			S.Phase = 3; S.LungeT = 0.f; PTCrocPlay(C, TEXT("A_Croc_Bite_Hold"), true);
			if (S.Kind == 0) PTHumanPlay(P, TEXT("A_MH_Human_Grabbed_Leg_Struggle"), false); else PTDeerPlay(S.Deer.Get(), TEXT("ANIM_DeerDoe_GetHit"), false, 1.5f);
		}
		return true;
	}
	S.LungeT += Dt;
	if (S.LungeT > S.NextBlood && S.Phase >= 3 && S.Phase <= 6) { S.NextBlood = S.LungeT + (S.Phase == 3 ? 0.7f : 0.5f); const FVector J = CC->GetSocketLocation(TEXT("Prey_Socket")) + S.Out * 30.f; // blood keeps blooming in the water around the bite
		PTCrocFx(S, J + FVector(FMath::FRandRange(-70.f, 70.f), FMath::FRandRange(-70.f, 70.f), 0.f), false, 0.5f, S.Phase >= 5 ? 5.2f : 3.0f, 5.f, FMath::FRandRange(0.f, 360.f)); }
	if (S.Phase == 5 && S.LungeT > S.NextSplash) { S.NextSplash = S.LungeT + 0.42f; const FVector J = C->GetActorLocation(); PTCrocFx(S, FVector(J.X, J.Y, S.WaterZ + 45.f) + FRotator(0.f, S.Heading, 0.f).Vector() * FMath::FRandRange(40.f, 160.f), true, 1.5f, 3.6f, 0.75f, S.Heading + 90.f + FMath::FRandRange(-30.f, 30.f)); }
	if (S.Phase == 3)
	{
		if (S.Kind == 1 && S.Deer.IsValid() && !S.bRagdoll) { // the deer is knocked off its feet: rolled onto its side in the jaws (its pack clips do not drive this mesh)
			const float Want = FMath::Clamp(S.LungeT / 0.6f, 0.f, 1.f) * GCrocDeerRoll; static float Done = 0.f; if (S.LungeT <= Dt) Done = 0.f;
			S.Deer->AddActorLocalRotation(FRotator(0.f, 0.f, Want - Done)); Done = Want; }
		if (S.Kind == 1 && !S.bRagdoll && FMath::Fmod(S.LungeT, 0.66f) < Dt && S.LungeT < 1.5f) PTDeerPlay(S.Deer.Get(), TEXT("ANIM_DeerDoe_GetHit"), false, 1.5f);
		if (S.Kind == 1 && !S.bRagdoll && S.LungeT > 1.5f && S.LungeT - Dt <= 1.5f) { PTDeerPlay(S.Deer.Get(), TEXT("ANIM_DeerDoe_Death"), false); }
		if (S.bEscape && S.Kind == 0 && S.LungeT > 1.8f)
		{ // the villager kicks free: Release, detach, limp out with a torn leg
			S.Phase = 10; S.LungeT = 0.f; PTCrocPlay(C, TEXT("A_Croc_Release"), false);
			return true;
		}
		if (S.LungeT > HoldLen) { S.Phase = 4; S.LungeT = 0.f; PTCrocPlay(C, TEXT("A_Croc_Drag_Back"), true); if (S.Kind == 0) PTHumanPlay(P, TEXT("A_MH_Human_Dragged"), false); }
		return true;
	}
	if (S.Phase == 4)
	{ // drag back into deeper water
		FVector L = C->GetActorLocation() - FRotator(0.f, S.Heading, 0.f).Vector() * 115.f * Dt; L.Z = FMath::FInterpTo(L.Z, S.WaterZ - 70.f, Dt, 0.8f); SetCroc(L);
		if (S.LungeT > DragLen) { S.Phase = 5; S.LungeT = 0.f; PTCrocPlay(C, TEXT("A_Croc_Death_Roll"), true); S.NextSplash = 0.f; } // the villager keeps the limp dragged pose and turns over with the jaws (the DeathRoll_Victim clip stood them upright)
		return true;
	}
	if (S.Phase == 5)
	{ // death roll, sinking
		FVector L = C->GetActorLocation(); L.Z = FMath::FInterpTo(L.Z, S.WaterZ - 100.f - 60.f * FMath::Max(0.f, S.LungeT - 3.6f), Dt, 1.2f); SetCroc(L);
		if (S.LungeT > RollLen)
		{
			if (S.Kind == 0 && Agents.IsValidIndex(S.Victim))
			{
				if (P) P->SetActorHiddenInGame(true);
				Scripted.Remove(S.Victim); Posed.Remove(S.Victim); KillAgent(S.Victim, true, S.CrocAgent);
				SocLog(S.Tribe, TEXT("A crocodile took a villager at the water's edge and dragged them under."));
			}
			else SocLog(S.Tribe, TEXT("A crocodile took a deer at the water's edge."));
			S.Phase = 6; S.LungeT = 0.f; if (S.Kind == 0) S.VP = nullptr;
		}
		return true;
	}
	if (S.Phase == 6)
	{ // sink out of sight, then clean up
		FVector L = C->GetActorLocation(); L.Z -= 120.f * Dt; SetCroc(L);
		if (S.LungeT > 3.5f) { CrocEnd(); return false; } // the blood lingers on the water
		return true;
	}
	if (S.Phase == 10)
	{
		if (S.bAttached && S.LungeT > 8.f / 30.f && P)
		{
			S.bAttached = false; P->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			FVector PL = S.Shore - S.Out * 60.f; bool bOk = false; const float G = TraceGround(PL.X, PL.Y, bOk); if (bOk) PL.Z = G;
			P->SetActorLocationAndRotation(PL, FRotator(0.f, (-S.Out).Rotation().Yaw - 90.f, 0.f)); PTHumanPlay(P, TEXT("A_MH_Human_Escape_Limp"), false);
			if (Agents.IsValidIndex(S.Victim)) { FPTAgent& A = Agents[S.Victim]; A.Health = FMath::Max(10.f, A.Health - 45.f); A.Wounds += 45.f; }
			SocLog(S.Tribe, TEXT("A villager tore free of a crocodile's jaws and limped away, badly bitten."));
		}
		if (!S.bAttached && P)
		{ // limp inland
			FVector PL = P->GetActorLocation() - S.Out * 55.f * Dt; bool bOk = false; const float G = TraceGround(PL.X, PL.Y, bOk); if (bOk) PL.Z = G; P->SetActorLocation(PL);
			if (Agents.IsValidIndex(S.Victim)) { Agents[S.Victim].Pos = PL; Agents[S.Victim].Target = PL; }
		}
		if (S.LungeT > 31.f / 30.f) { FVector L = C->GetActorLocation() - FRotator(0.f, S.Heading, 0.f).Vector() * 90.f * Dt; L.Z = FMath::FInterpTo(L.Z, S.WaterZ - 160.f, Dt, 0.6f); SetCroc(L); }
		if (S.LungeT > 6.f) { CrocEnd(); return false; }
		return true;
	}
	return true;
}

bool UPTEcosystemSubsystem::CrocAttackLive(int32 CrocIdx, int32 VictimIdx)
{
	if (GCS.bActive || !GetWorld() || RiverPts.Num() == 0) return false;
	if (!Agents.IsValidIndex(CrocIdx) || !Agents.IsValidIndex(VictimIdx)) return false;
	FPTAgent& CA = Agents[CrocIdx]; FPTAgent& VA = Agents[VictimIdx];
	if (!CA.bAlive || !VA.bAlive) return false;
	const UPTSpeciesData* VD = Species[VA.Species];
	// Preserve S30 content rule: never run lethal crocodile ambush on women or children
	if (VD->bIsHuman && (VA.bFemale || VA.AgeDays < VD->MaturityDays || BabyMothers.Contains(VictimIdx))) return false;
	const bool bHuman = VD->bIsHuman;
	if (!bHuman && VD->SpeciesId != FName("Deer")) return false;
	const FVector R = NearestRiver(VA.Pos);
	FPTCrocScene& S = GCS; S = FPTCrocScene();
	S.W = GetWorld(); S.Tribe = bHuman && Tribes.IsValidIndex(VA.Tribe) ? VA.Tribe : 0; S.Kind = bHuman ? 0 : 1;
	S.bEscape = false; S.bHijackCam = false; S.WaterZ = R.Z; S.CrocAgent = CrocIdx;
	S.Out = (R - VA.Pos).GetSafeNormal2D(); if (S.Out.IsNearlyZero()) S.Out = FVector(1, 0, 0);
	S.Shore = VA.Pos; { bool bOk = false; const float G = TraceGround(S.Shore.X, S.Shore.Y, bOk); if (bOk) S.Shore.Z = G; }
	S.Fwd = FVector(-S.Out.Y, S.Out.X, 0.f);
	if (bHuman)
	{
		S.Victim = VictimIdx; VA.Pos = S.Shore; VA.Target = S.Shore; VA.Speed = 0.f; VA.State = EPTCreatureState::Rest; VA.StateTime = 0.f; VA.Yaw = S.Fwd.Rotation().Yaw; Posed.Add(VictimIdx);
		S.CrocStart = S.Shore + (S.Out * 0.85f - S.Fwd * 0.45f).GetSafeNormal2D() * FMath::Min(GCrocStart, 480.f);
	}
	else
	{
		const int32 DS = SpeciesIndex("Deer"); if (DS == INDEX_NONE || Species[DS]->SkeletalMesh.IsNull()) return false;
		USkeletalMesh* DM = Species[DS]->SkeletalMesh.LoadSynchronous();
		FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* D = GetWorld()->SpawnActor<ASkeletalMeshActor>(S.Shore, FRotator(0.f, S.Out.Rotation().Yaw + Species[DS]->MeshYawOffset, 0.f), SP);
		if (!D) return false; D->SetActorScale3D(FVector(Species[DS]->MeshScale)); USkeletalMeshComponent* DC = D->GetSkeletalMeshComponent(); DC->SetMobility(EComponentMobility::Movable); DC->SetSkeletalMesh(DM); DC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DC->SetReceivesDecals(false); PTDeerPlay(D, TEXT("ANIM_DeerDoe_IdleGraze"), true); S.Deer = D;
		KillAgent(VictimIdx, false); // replaced by scene actor for the dramatic lunge/death-roll
		S.CrocStart = S.Shore + (S.Out * 0.9f + S.Fwd * 0.3f).GetSafeNormal2D() * FMath::Min(GCrocStart, 480.f);
	}
	S.CrocStart.Z = S.WaterZ - GCrocDepth;
	USkeletalMesh* CM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/Animals/Croc/SK_Crocodile.SK_Crocodile"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!CM) { CrocEnd(); return false; }
	FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	S.Heading = (S.Shore - S.CrocStart).GetSafeNormal2D().Rotation().Yaw;
	ASkeletalMeshActor* C = GetWorld()->SpawnActor<ASkeletalMeshActor>(S.CrocStart, FRotator(0.f, S.Heading + GCrocYaw, 0.f), SP);
	if (!C) { CrocEnd(); return false; }
	USkeletalMeshComponent* CC = C->GetSkeletalMeshComponent(); CC->SetMobility(EComponentMobility::Movable); CC->SetSkeletalMesh(CM); CC->SetCollisionEnabled(ECollisionEnabled::NoCollision); CC->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	const TArray<FName> Slots = CC->GetMaterialSlotNames();
	for (int32 m = 0; m < Slots.Num(); ++m) { FString N = Slots[m].ToString(); N.RemoveFromStart(TEXT("Nile_Crocodile_"));
		if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Croc/Tex/MI_Croc_%s.MI_Croc_%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet)) CC->SetMaterial(CC->GetMaterialIndex(Slots[m]), MI); }
	for (int32 m = 0; m < CC->GetNumMaterials(); ++m) { const FString PN = GetNameSafe(CC->GetMaterial(m)); if (UMaterialInstanceDynamic* MD = CC->CreateAndSetMaterialInstanceDynamic(m)) { MD->SetScalarParameterValue(TEXT("FlipV"), GCrocFlipV);
		if (!PN.Contains(TEXT("Eye")) || PN.Contains(TEXT("Eyelid"))) { if (!PN.Contains(TEXT("Tongue")) && !PN.Contains(TEXT("Membrane"))) { MD->SetVectorParameterValue(TEXT("Tint"), FLinearColor(GCrocTint[0], GCrocTint[1], GCrocTint[2])); MD->SetScalarParameterValue(TEXT("Wet"), GCrocTint[3]); } } } }
	CC->SetReceivesDecals(false); PTCrocPlay(C, TEXT("A_Croc_Stalk_Swim"), true); S.Croc = C;
	if (CA.Creature != INDEX_NONE && CreaturePool.IsValidIndex(CA.Creature) && CreaturePool[CA.Creature]) CreaturePool[CA.Creature]->SetActorHiddenInGame(true);
	S.bActive = true; S.T = 3.1f; S.Phase = 1; S.bCamCut = false; // start straight in stalk -> lunge -> death-roll!
	TWeakObjectPtr<UPTEcosystemSubsystem> Self(this);
	S.H = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float Dt) { return Self.IsValid() ? Self->CrocTick(FMath::Min(Dt, 0.1f)) : false; }));
	const FString Who = bHuman && Soc.IsValidIndex(VictimIdx) && Soc[VictimIdx].bInit ? Soc[VictimIdx].Name : (bHuman ? TEXT("a villager") : TEXT("a deer"));
	WorldEvent(S.Tribe, 2, S.Shore, bHuman ? VictimIdx : CrocIdx, FString::Printf(TEXT("CROCODILE ATTACK! A crocodile ambushed %s at the river's edge!"), *Who));
	UE_LOG(LogTemp, Log, TEXT("[PTCroc] LIVE ambush %s at %s"), *Who, *S.Shore.ToCompactString());
	return true;
}

static FAutoConsoleCommandWithWorldAndArgs GPTAttack(TEXT("pt.attack"), TEXT("pt.attack croc <villager|deer> [tribe=1] [escape 0|1]: watch a crocodile ambush at the river's edge (camera cue); pt.attack stop ends it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
		if (A.Num() && A[0] == TEXT("stop")) { E->CrocEnd(); return; }
		const FString Who = A.Num() > 1 ? A[1] : FString(TEXT("villager"));
		E->CrocAttack(A.Num() > 2 ? FCString::Atoi(*A[2]) : 1, Who.StartsWith(TEXT("deer")) ? 1 : 0, A.Num() > 3 && FCString::Atoi(*A[3]) != 0);
	}));
