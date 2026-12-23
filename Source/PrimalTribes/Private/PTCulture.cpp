// PrimalTribes S2 - building placement, healers & medicine, religion & culture, dogs, smarter AI, sound & voices.
#include "PTEcosystemSubsystem.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "PTSpeciesData.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PointLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
// 17 Dec: dark rites - blood-red fire light, a dim red world round the camera, blood that stays, skulls that pile up
static int32 GPTDarkFX = 1; static FAutoConsoleVariableRef CVPTDarkFX(TEXT("pt.dark.fx"), GPTDarkFX, TEXT("17 Dec: 1 = dark-faith rites get the red fire, the dark red screen near the camera, blood and skulls"));
static float GPTDarkLight = 90.f; static FAutoConsoleVariableRef CVPTDarkLight(TEXT("pt.dark.light"), GPTDarkLight, TEXT("17 Dec: candelas of the blood-red rite fire"));
static TWeakObjectPtr<UPointLightComponent> GPTDarkL[4]; static bool GPTDarkWasOn[4] = { false, false, false, false };
static TWeakObjectPtr<APostProcessVolume> GPTDarkPP; static float GPTDarkW = 0.f; static int32 GPTDarkDecals = 0, GPTDarkSkulls = 0;
static void PTDarkBlood(UWorld* W, AActor* Vis, const FVector& At, const FVector& Altar, bool bSacrifice)
{
	if (!W) return; static UMaterialInterface* M = nullptr; if (!M) { M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_BloodDecal.M_PT_BloodDecal")); if (M) M->AddToRoot(); } // rooted: a plain static pointer is freed by GC
	FRandomStream R((int32)(At.X * 7.f + At.Y * 13.f) ^ (GPTDarkDecals * 7919));
	auto Pool = [&](const FVector& P, float Sz) { if (!M || GPTDarkDecals >= 80) return; if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(W, M, FVector(70.f, Sz, Sz * R.FRandRange(0.6f, 1.f)), P + FVector(0, 0, 20.f), FRotator(-90.f, R.FRandRange(0.f, 360.f), 0.f), 0.f)) { D->SetFadeScreenSize(0.f); ++GPTDarkDecals; } };
	Pool(At, bSacrifice ? 120.f : 70.f); if (bSacrifice) for (int32 k = 0; k < 3; ++k) Pool(At + FVector(R.FRandRange(-90.f, 90.f), R.FRandRange(-90.f, 90.f), 0.f), R.FRandRange(30.f, 60.f));
	const bool bAltar = Altar.X < 1e8f;
	if (bAltar) { Pool(Altar, bSacrifice ? 110.f : 80.f); for (int32 k = 0; k < 2; ++k) Pool(Altar + FVector(R.FRandRange(-120.f, 120.f), R.FRandRange(-120.f, 120.f), 0.f), R.FRandRange(25.f, 55.f)); }
	if (bSacrifice && Vis && GPTDarkSkulls < 24) // a skull on a stake for each life taken, in a widening ring round the altar
	{
		static UStaticMesh* SK = nullptr; if (!SK) { SK = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake")); if (SK) SK->AddToRoot(); }
		if (SK)
		{
			const FVector C = bAltar ? Altar : At; const float A = GPTDarkSkulls * 0.83f, Rr = 380.f + 35.f * (GPTDarkSkulls / 8);
			FVector P = C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Rr; FHitResult H;
			if (W->LineTraceSingleByChannel(H, P + FVector(0, 0, 2000.f), P - FVector(0, 0, 4000.f), ECC_WorldStatic)) P.Z = H.ImpactPoint.Z;
			UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(Vis); S->SetStaticMesh(SK); S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->SetupAttachment(Vis->GetRootComponent());
			S->RegisterComponent(); S->SetWorldLocationAndRotation(P - FVector(0, 0, 8.f), FRotator(0.f, (C - P).Rotation().Yaw + R.FRandRange(-20.f, 20.f), R.FRandRange(-6.f, 6.f))); S->SetWorldScale3D(FVector(R.FRandRange(0.85f, 1.05f)));
			++GPTDarkSkulls;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[PTDark] %s at %s: blood decals %d, skulls %d"), bSacrifice ? TEXT("sacrifice") : TEXT("blood rite"), *At.ToCompactString(), GPTDarkDecals, GPTDarkSkulls);
}
// S23: Neanderthal mammoth-bone huts (era 3+) cost mammoth bone and tusks on top of the normal hut cost
static void PTBoneHutCost(ETribe Tr, int32 Type, int32 Era, int32& Bone, int32& Tusk) { Bone = 0; Tusk = 0; if (Tr == ETribe::Neanderthal && Type == PTB_Hut && Era >= 3) { Bone = 40; Tusk = 2; } }

// ForNear is defined inline in PTEcosystemSubsystem.h (was duplicated here; collided in unity builds)


const TArray<FPTBuildDef>& PTBuildDefs()
{
	static TArray<FPTBuildDef> B = {
		{ TEXT("Hide hut"), 1, 10, 0, 6, 1.0f, 0, 10 }, { TEXT("Fire pit"), 1, 3, 4, 0, 0.14f }, { TEXT("Drying rack"), 1, 12, 0, 1, 0.5f },
		{ TEXT("Hide frame"), 1, 10, 0, 1, 0.5f }, { TEXT("Spirit totem / shrine"), 1, 25, 6, 0, 1.0f }, { TEXT("Dog kennel"), 2, 15, 0, 2, 0.6f },
		{ TEXT("Healer's Hut"), 1, 15, 4, 2, 0.8f, 6, 4 },
		{ TEXT("Grass hut"), 1, 0, 0, 0, 1.0f, 30, 14 }, // S14: a family dome of poles thatched with grass bundles
		// storage by type (each becomes a real store the haulers fill): Name, Era, Wood, Stone, Hides, Work, Grass, Poles
		{ TEXT("Meat rack"), 1, 8, 0, 1, 0.4f, 0, 6 }, { TEXT("Wood pile"), 1, 4, 0, 0, 0.3f, 0, 4 }, { TEXT("Stone cairn"), 1, 0, 10, 0, 0.3f }, { TEXT("Hide store"), 1, 6, 0, 2, 0.4f, 0, 6 },
		{ TEXT("Fish rack"), 1, 6, 0, 0, 0.4f, 0, 6 }, { TEXT("Bone pile"), 1, 0, 8, 0, 0.3f }, { TEXT("Grass rick"), 1, 4, 0, 0, 0.3f, 10, 4 }, { TEXT("Tool store"), 1, 8, 0, 3, 0.5f, 0, 6 },
		{ TEXT("Ritual ground"), 1, 10, 30, 0, 1.2f }, { TEXT("Burial Cairn / Pyre"), 1, 6, 24, 0, 0.8f }, { TEXT("Palisade wall"), 1, 30, 0, 0, 0.9f, 0, 10 }, { TEXT("Palisade gate"), 2, 26, 0, 1, 0.8f, 0, 8 },
		{ TEXT("Workshop"), 1, 15, 6, 4, 0.9f, 0, 8 }, { TEXT("Story circle"), 1, 12, 8, 0, 0.6f }, { TEXT("Cave-art rock"), 2, 0, 12, 0, 1.0f },
				{ TEXT("Dark altar"), 1, 20, 40, 4, 1.4f, 0, 6 },
		{ TEXT("Wolf kennel"), 1, 16, 4, 3, 0.7f, 0, 8 },
		{ TEXT("Captive stockade"), 1, 24, 6, 0, 1.0f, 0, 12 },
		{ TEXT("Root cellar"), 1, 14, 18, 2, 0.9f, 0, 6 },
		{ TEXT("Tannery"), 1, 18, 10, 4, 0.9f, 0, 8 },
		{ TEXT("Sacred megalith"), 1, 8, 36, 0, 1.3f, 0, 4 },
		{ TEXT("Watchtower"), 1, 28, 8, 2, 1.1f, 0, 14 },
		{ TEXT("Fishing camp"), 1, 12, 4, 4, 0.7f, 6, 10 },
		{ TEXT("Grain plot"), 1, 10, 4, 0, 0.7f, 12, 8 },
		{ TEXT("Livestock pen"), 1, 20, 4, 2, 0.9f, 10, 12 },
		{ TEXT("Pottery kiln"), 1, 12, 22, 0, 0.9f, 0, 4 },
		{ TEXT("Ochre rock art"), 1, 4, 20, 0, 0.9f, 0, 4 } }; // 16 Dec: only for a dark faith - its altar of blood (each dark religion builds its own)
	return B;
}
const TCHAR* UPTEcosystemSubsystem::InjuryName(uint8 I)
{
	static const TCHAR* N[] = { TEXT("healthy"), TEXT("bleeding wound"), TEXT("broken leg (limping)"), TEXT("infected wound"), TEXT("winter fever") };
	return N[FMath::Min<int32>(I, 4)];
}
const TCHAR* UPTEcosystemSubsystem::DisabilityName(uint8 D)
{
	static const TCHAR* N[] = { TEXT("None"), TEXT("Bad Leg (Limp)"), TEXT("Scarred Eye"), TEXT("Maimed Hand") };
	return N[FMath::Min<int32>(D, 3)];
}
float UPTEcosystemSubsystem::CombatBonus(int32 i) const
{
	if (!Agents.IsValidIndex(i) || !Species.IsValidIndex(Agents[i].Species) || !Species[Agents[i].Species]->bIsHuman) return 1.f;
	const FPTAgent& A = Agents[i];
	float Mul = 1.f;
	if (Tribes.IsValidIndex(A.Tribe))
	{
		switch (Tribes[A.Tribe].Tribe)
		{
			case ETribe::Neanderthal: Mul *= 1.18f; break;
			case ETribe::Sapiens:     Mul *= 1.12f; break;
			case ETribe::Denisovan:   Mul *= 1.10f; break;
			case ETribe::Floresiensis:Mul *= 1.08f; break;
		}
		const int32 Era = TSoc.IsValidIndex(A.Tribe) ? FMath::Clamp(TSoc[A.Tribe].Era, 1, 4) : 1;
		Mul *= (1.f + 0.16f * (float)(Era - 1));
		Mul *= CampDefenseBonus(A.Tribe, A.Pos);
		Mul *= (1.f + StarMetalCombatBonus(A.Tribe));
		Mul *= (1.f + PalisadeDefenseBonus(A.Tribe));
		Mul *= (1.f + AncestralHuntBonus(A.Tribe));
	}
	if (Soc.IsValidIndex(i) && Soc[i].bInit)
	{
		if (Soc[i].Trait == 1) Mul *= 1.12f; if (Soc[i].Trait2 == 4) Mul *= 1.18f; if (HasTenet(A.Tribe, 2)) Mul *= 1.20f; if (CountBuildings(A.Tribe, PTB_Watchtower) > 0 && Tribes.IsValidIndex(A.Tribe) && FVector::Dist2D(A.Pos, Tribes[A.Tribe].Village) < 4500.f) Mul *= 1.15f;
		if (Soc[i].Disability == 1) Mul *= 0.80f;
		else if (Soc[i].Disability == 2) Mul *= 0.85f;
		else if (Soc[i].Disability == 3) Mul *= 0.78f;
	}
	return Mul;
}
float UPTEcosystemSubsystem::CampDefenseBonus(int32 Tribe, const FVector& At) const
{
	if (!Tribes.IsValidIndex(Tribe)) return 1.f;
	for (const FPTSite& S : Sites)
		if (S.Tribe == Tribe && S.bDone && (S.Type == PTB_Palisade || S.Type == PTB_Gate) && S.Condition > 25.f && FVector::DistSquared2D(S.Pos, At) < 1800.f * 1800.f)
			return 1.25f;
	return 1.f;
}
static const TCHAR* GS2Spirit[4] = { TEXT("the Great Bear"), TEXT("the Sun Stag"), TEXT("the Snow Leopard"), TEXT("the Forest Dragon (Komodo)") };
static const TCHAR* GS2Voice[4] = { TEXT("neand"), TEXT("sapiens"), TEXT("deni"), TEXT("flores") };
static const TCHAR* GS2TribeN[4] = { TEXT("Neanderthals"), TEXT("Sapiens"), TEXT("Denisovans"), TEXT("Floresiensis") };
static const TCHAR* GS2Goods[6] = { TEXT("a flint blade"), TEXT("red ochre"), TEXT("a carved bone"), TEXT("shell beads"), TEXT("a spear"), TEXT("antler") };

bool UPTEcosystemSubsystem::HasTech(int32 Tribe, const TCHAR* Name) const
{
	if (!TSoc.IsValidIndex(Tribe)) return false;
	const TArray<FPTTech>& T = PTTechs();
	for (int32 k = 0; k < T.Num(); ++k) if (FCString::Strcmp(T[k].Name, Name) == 0) return TSoc[Tribe].Tech > k;
	return false;
}

UStaticMesh* PTRepMesh(int32 Type); // PTBuildings.cpp
static UStaticMesh* S2Mesh(const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/S2/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); }
static UMaterialInterface* S2Mat(const TCHAR* P) { return LoadObject<UMaterialInterface>(nullptr, P, nullptr, LOAD_NoWarn | LOAD_Quiet); }

void UPTEcosystemSubsystem::S2Init()
{
	if (bS2Init || !Visuals || !HutISM) return;
	bS2Init = true;
	auto Mk = [&](UStaticMesh* M) -> UInstancedStaticMeshComponent*
	{
		if (!M) return nullptr;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
		C->SetupAttachment(Visuals->GetRootComponent()); C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetCullDistances(0, 120000);
		C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); return C;
	};
	UStaticMesh* HutM = HutISM->GetStaticMesh();
	UStaticMesh* Ms[PTB_Num] = { HutM, S2Mesh(TEXT("SM_PT_FirePit")), S2Mesh(TEXT("SM_PT_DryRack")), S2Mesh(TEXT("SM_PT_HideFrame")), S2Mesh(TEXT("SM_PT_Totem")), S2Mesh(TEXT("SM_PT_Kennel")), HutM, HutM };
	UStaticMesh* ThatchM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Buildings/S15/SM_ThatchHut.SM_ThatchHut")); // S15: real layered thatch (Blender)
	if (ThatchM) Ms[PTB_GrassHut] = ThatchM;
	for (int32 k = PTB_Store0; k < PTB_Num; ++k) Ms[k] = PTRepMesh(k); // 16 Dec: the new buildings (their ISM only gives the button picture; the parts are drawn by PartISM)
	for (int32 k = 0; k < PTB_Num; ++k) BuildISM[k] = Mk(Ms[k]);
	S2PartsInit();
	if (BuildISM[PTB_GrassHut] && HutM && !ThatchM) if (UMaterialInterface* GM = S2Mat(TEXT("/Game/PrimalTribes/People/Garments/O5/MI_PT_grass.MI_PT_grass"))) for (int32 s = 0; s < HutM->GetStaticMaterials().Num(); ++s) BuildISM[PTB_GrassHut]->SetMaterial(s, GM);
	if (BuildISM[0] && HutM) for (int32 s = 0; s < HutM->GetStaticMaterials().Num(); ++s) BuildISM[0]->SetMaterial(s, HutISM->GetMaterial(s));
	if (BuildISM[6] && HutM) for (int32 s = 0; s < HutM->GetStaticMaterials().Num(); ++s) BuildISM[6]->SetMaterial(s, HutISM->GetMaterial(s));
	HerbISM = Mk(S2Mesh(TEXT("SM_PT_HerbRack")));
	BerryISM = Mk(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Plants/SM_PT_BerryBush.SM_PT_BerryBush"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	HerbPlantISM = Mk(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Plants/SM_PT_HerbClump.SM_PT_HerbClump"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	for (UInstancedStaticMeshComponent* PC : { BerryISM.Get(), HerbPlantISM.Get() }) if (PC) { PC->SetCullDistances(0, 15000); PC->SetCastShadow(true); }
	UStaticMesh* ArtM = S2Mesh(TEXT("SM_PT_ArtRock"));
	for (int32 t = 0; t < 4; ++t)
	{
		ArtISM[t] = Mk(ArtM);
		if (ArtISM[t] && Tribes.IsValidIndex(t)) { const int32 Te = (int32)Tribes[t].Tribe; if (UMaterialInterface* AM = S2Mat(*FString::Printf(TEXT("/Game/PrimalTribes/S2/MI_RockArt%d.MI_RockArt%d"), Te, Te))) ArtISM[t]->SetMaterial(1, AM); }
	}
	for (int32 k = 0; k < 24; ++k) { static const TCHAR* CN[24] = { TEXT("Totem_Neanderthal_GreatBear"), TEXT("Totem_Sapiens_SunStag"), TEXT("Totem_Denisovan_SnowLeopard"), TEXT("Totem_Floresiensis_ForestDragon"), TEXT("Totem2_Neanderthal_TuskPillar"), TEXT("Totem2_Sapiens_AncestorPole"), TEXT("Totem2_Denisovan_StandingStone"), TEXT("Totem2_Floresiensis_DragonSpiral"), TEXT("Shrine_Neanderthal_BearMother"), TEXT("Shrine_Neanderthal_StoneFathers"), TEXT("Shrine_Neanderthal_HungryCave"), TEXT("Shrine_Sapiens_SunStag"), TEXT("Shrine_Sapiens_StarWeavers"), TEXT("Shrine_Sapiens_RedHorn"), TEXT("Shrine_Denisovan_MountainBreath"), TEXT("Shrine_Denisovan_FrozenAncestors"), TEXT("Shrine_Denisovan_PaleLeopard"), TEXT("Shrine_Floresiensis_WhisperingGrove"), TEXT("Shrine_Floresiensis_DragonsPatience"), TEXT("Shrine_Floresiensis_SwallowingMouth"), TEXT("Trophy_HideRack"), TEXT("Trophy_MammothSkull"), TEXT("Trophy_BearSkull_Stake"), TEXT("Trophy_AntlerRack") }; // 0-3 totems, 4-7 second totems, 8-19 religion shrines [tribe*3+good/neutral/dark], 20-23 trophies
		CultISM[k] = Mk(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Culture/Pack1/SM_%s.SM_%s"), CN[k], CN[k]), nullptr, LOAD_NoWarn | LOAD_Quiet)); } // demo: culture pack v2 (helpers\culture: scanned skulls, 12 religion buildings, 2 totems per tribe)
	Ghost = NewObject<UStaticMeshComponent>(Visuals);
	Ghost->SetupAttachment(Visuals->GetRootComponent()); Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision); Ghost->SetMobility(EComponentMobility::Movable);
	Ghost->RegisterComponent(); Ghost->SetVisibility(false);
	// sound
	Atten = NewObject<USoundAttenuation>(this);
	Atten->Attenuation.bAttenuate = true; Atten->Attenuation.bSpatialize = true;
	Atten->Attenuation.AttenuationShape = EAttenuationShape::Sphere; Atten->Attenuation.AttenuationShapeExtents = FVector(400.f); Atten->Attenuation.FalloffDistance = 4500.f;
		FireAtten = NewObject<USoundAttenuation>(this); FireAtten->Attenuation = Atten->Attenuation; FireAtten->Attenuation.AttenuationShapeExtents = FVector(250.f); FireAtten->Attenuation.FalloffDistance = 2200.f; // a campfire is heard close by, not across the valley
	static const TCHAR* AmbN[5] = { TEXT("SW_PT_WindLoop"), TEXT("SW_PT_RainLoop"), TEXT("amb_river"), TEXT("amb_birds"), TEXT("amb_night") };
	for (int32 k = 0; k < 5; ++k) if (USoundBase* Sn = S2Snd(AmbN[k])) { Amb[k] = UGameplayStatics::CreateSound2D(GetWorld(), Sn, 0.01f, 1.f, 0.f, nullptr, true, false); if (Amb[k]) Amb[k]->Play(); }
	// step 7: fire crackle sits on every lit fire, placed by S2SoundTick from FirePos
	for (int32 t = 0; t < TSoc.Num(); ++t) if (Tribes.IsValidIndex(t)) TSoc[t].Spirit = GS2Spirit[(int32)Tribes[t].Tribe];
	S2RebuildSites();
}

USoundBase* UPTEcosystemSubsystem::S2Snd(const TCHAR* N)
{
	const FName K(N);
	if (TObjectPtr<USoundBase>* F = Sounds.Find(K)) return F->Get();
	USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Audio/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Sounds.Add(K, S); return S;
}
int32 UPTEcosystemSubsystem::FireLoopCount() const { int32 n = 0; for (const auto& C : Fires) if (C && C->IsPlaying()) ++n; return n; }
// step 7: pt.snd.audit - what has been played near the camera since the last audit (by cue), and the fire loops
static TMap<FString, int32> GPTSndCount; static double GPTSndSince = 0.0;
TMap<FString, int32> GPTAudioPlays;
static float GPTAudioLastThunder = -100.f, GPTAudioLastWork = -100.f, GPTAudioLastCombat = -100.f, GPTAudioLastDog = -100.f;
void PTTrackAudio(const TCHAR* Key) { GPTAudioPlays.FindOrAdd(FString(Key))++; }
static FAutoConsoleCommandWithWorld CPTSndAudit(TEXT("pt.snd.audit"), TEXT("step 7: count the sound cues played since the last audit"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	const double Now = FPlatformTime::Seconds(); FString S; for (const auto& KV : GPTSndCount) S += FString::Printf(TEXT(" %s=%d"), *KV.Key, KV.Value);
	int32 NF = 0, NP = 0; if (W) if (UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>()) { NF = E->FireLoopCount(); NP = E->FirePosCount(); }
	UE_LOG(LogTemp, Log, TEXT("[PTSnd] %.1f s:%s | fire loops %d playing for %d lit fires"), GPTSndSince > 0.0 ? Now - GPTSndSince : 0.0, *S, NF, NP);
	GPTSndCount.Reset(); GPTSndSince = Now;
}));void UPTEcosystemSubsystem::S2Sound(const TCHAR* N, const FVector& P, float Vol)
{
	if (FVector::DistSquared(P, CamPos) > 9000.f * 9000.f) return;
	{ FString K(N); while (K.Len() && FChar::IsDigit(K[K.Len() - 1])) K.LeftChopInline(1); GPTSndCount.FindOrAdd(K)++; }
	// S7: real recordings with variants (name, name1, name2) picked at random, slight pitch spread so repeats don't sound identical
	USoundBase* S = nullptr;
	const int32 V = Rng.RandRange(0, 2);
	if (V > 0) S = S2Snd(*FString::Printf(TEXT("%s%d"), N, V));
	if (!S) S = S2Snd(N);
	if (S) UGameplayStatics::PlaySoundAtLocation(GetWorld(), S, P, Vol, Rng.FRandRange(0.94f, 1.06f), 0.f, Atten);
}
void UPTEcosystemSubsystem::S2Voice(int32 I, const TCHAR* Kind)
{
	if (!Agents.IsValidIndex(I) || !Tribes.IsValidIndex(Agents[I].Tribe) || S2VoiceCd > 0.f) return;
	const FPTAgent& A = Agents[I];
	if (FVector::DistSquared(A.Pos, CamPos) > 6000.f * 6000.f) return;
	S2VoiceCd = 0.5f;
	// S7: real recorded voices, separate men's and women's recordings, per-person pitch from their genes-free id so a person keeps one voice
	const FString N = FString::Printf(TEXT("vo_%s_%s%s%d"), GS2Voice[(int32)Tribes[A.Tribe].Tribe], Kind, A.bFemale ? TEXT("_f") : TEXT(""), Rng.RandRange(0, 2));
	USoundBase* S = S2Snd(*N);
	if (!S) S = S2Snd(*FString::Printf(TEXT("vo_%s_%s0"), GS2Voice[(int32)Tribes[A.Tribe].Tribe], Kind));
	const float Pp = 0.94f + 0.12f * ((I * 2654435761u) % 1000) / 1000.f;
	if (S) UGameplayStatics::PlaySoundAtLocation(GetWorld(), S, A.Pos + FVector(0, 0, 150.f), 1.f, Pp, 0.f, Atten);
}

bool UPTEcosystemSubsystem::CanAfford(int32 Tribe, int32 Type) const
{
	if (!Res || !Tribes.IsValidIndex(Tribe) || !PTBuildDefs().IsValidIndex(Type)) return false;
	const FPTBuildDef& D = PTBuildDefs()[Type]; const ETribe Tr = Tribes[Tribe].Tribe;
	{ int32 XB = 0, XT = 0; PTBoneHutCost(Tr, Type, TSoc.IsValidIndex(Tribe) ? TSoc[Tribe].Era : 1, XB, XT); if (Res->GetAmount(Tr, EResourceType::Bone) < XB || Res->GetAmount(Tr, EResourceType::Tusk) < XT) return false; } // S23
	return Res->GetAmount(Tr, EResourceType::Wood) >= D.Wood && Res->GetAmount(Tr, EResourceType::Stone) >= D.Stone && Res->GetAmount(Tr, EResourceType::Hides) >= D.Hides && Res->GetAmount(Tr, EResourceType::Grass) >= D.Grass && Res->GetAmount(Tr, EResourceType::Poles) >= D.Poles;
}

bool UPTEcosystemSubsystem::PlaceSite(int32 Tribe, int32 Type, const FVector& P, float Yaw, bool bFree, float Progress)
{
	if (!Tribes.IsValidIndex(Tribe) || !PTBuildDefs().IsValidIndex(Type) || !TSoc.IsValidIndex(Tribe)) return false;
	const FPTBuildDef& D = PTBuildDefs()[Type]; const ETribe Tr = Tribes[Tribe].Tribe;
	if (!bFree)
	{
		if (TSoc[Tribe].Era < D.Era) { SocLog(Tribe, FString::Printf(TEXT("Cannot build a %s yet (needs era %d)."), D.Name, D.Era)); return false; }
		// S14: nothing is paid up front; builders carry each unit from the stores to the site and work only on what has been delivered
		if (!CanAfford(Tribe, Type)) SocLog(Tribe, FString::Printf(TEXT("The %s is marked out, but the stores lack materials: it will wait for deliveries."), D.Name));
	}
	if (Type >= PTB_Store0 && Type <= PTB_StoreLast) Yaw = 0.f; // the store contents are stacked square to the world
	if (Type == PTB_DarkAltar && !bFree && Tribe >= 0 && Tribe < 4 && Religion[Tribe] != 2) { SocLog(Tribe, TEXT("Only a dark faith raises an altar of blood.")); return false; }
	FPTSite S; S.Tribe = Tribe; S.Type = Type; S.Pos = P; S.Pos.Z = GroundZ(P.X, P.Y); S.Yaw = Yaw; S.Progress = FMath::Clamp(Progress, 0.f, 1.f); S.bDone = S.Progress >= 1.f; if (bFree || S.bDone) S.Got = D.Wood + D.Stone + D.Hides + D.Grass + D.Poles;
	Sites.Add(S);
	SocLog(Tribe, S.bDone ? FString::Printf(TEXT("A %s stands in the camp."), D.Name) : FString::Printf(TEXT("The chief marks out a %s; builders get to work."), D.Name));
	S2RebuildSites();
	return true;
}

// demo: 3 religions per tribe (good, neutral, dark), from helpers\culture\HANDOFF.md
const TCHAR* PTReligionName(int32 Te, int32 R)
{
	static const TCHAR* N[4][3] = { { TEXT("Hearth of the Bear Mother"), TEXT("Way of the Stone Fathers"), TEXT("Cult of the Hungry Cave") }, { TEXT("Path of the Sun Stag"), TEXT("The Star Weavers"), TEXT("Red Horn Brotherhood") },
		{ TEXT("Breath of the Mountain"), TEXT("The Frozen Ancestors"), TEXT("Pale Leopard Cult") }, { TEXT("Grove of Whispering Leaves"), TEXT("The Dragon's Patience"), TEXT("The Swallowing Mouth") } };
	return N[FMath::Clamp(Te, 0, 3)][FMath::Clamp(R, 0, 2)];
}
static int32 PTShrineMesh(int32 Te, int32 R) { return 8 + FMath::Clamp(Te, 0, 3) * 3 + FMath::Clamp(R, 0, 2); }
void UPTEcosystemSubsystem::SetReligion(int32 t, int32 R)
{
	if (t < 0 || t > 3) return; R = FMath::Clamp(R, 0, 2);
	if (Religion[t] != R && TSoc.IsValidIndex(t)) TSoc[t].Faith = FMath::Max(0.f, TSoc[t].Faith - 20.f); // switching faith: unrest
	Religion[t] = R;
	if (Tribes.IsValidIndex(t)) SocLog(t, FString::Printf(TEXT("The tribe turns to the %s. Some grumble at the change."), PTReligionName((int32)Tribes[t].Tribe, R)));
	S2RebuildSites();
}
static FAutoConsoleCommandWithWorldAndArgs GPTReligion(TEXT("pt.religion"), TEXT("pt.religion <tribe slot 0-3> <0 good|1 neutral|2 dark>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (!W || A.Num() < 2) return; if (UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->SetReligion(FCString::Atoi(*A[0]), FCString::Atoi(*A[1])); }));
static bool GPTSitesMiss = false; static int32 GPTSitesMissN = 0;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTFirePitFlames;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTFirePitLights;
static void PTSyncFirePitFlames(AActor* Visuals, const TArray<FPTSite>& Sites, TFunctionRef<float(const FVector&, float)> RZ, TFunctionRef<float(int32)> ScaleOf)
{
	for (auto& W : GPTFirePitFlames) if (W.IsValid()) W->DestroyComponent();
	GPTFirePitFlames.Reset();
	for (auto& W : GPTFirePitLights) if (W.IsValid()) W->DestroyComponent();
	GPTFirePitLights.Reset();
	if (!Visuals) return;
	UStaticMesh* PlaneM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* FlipM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/S10/M_PT_FireFlip.M_PT_FireFlip"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!PlaneM || !FlipM) return;
	for (const FPTSite& S : Sites)
	{
		if (S.Type != PTB_FirePit && S.Type != PTB_Burial) continue;
		const float P = S.bDone ? 1.f : S.Progress;
		if (S.Type == PTB_FirePit && P < 0.85f) continue; // 0-40% stones, 40-85% logs, 85-100% ignition!
		if (S.Type == PTB_Burial && !S.bDone) continue;
		const float BK = ScaleOf(S.Tribe);
		const float Ig = S.Type == PTB_Burial ? 1.f : FMath::Clamp((P - 0.85f) / 0.15f, 0.25f, 1.f);
		const float FlameW = FMath::Lerp(48.f, S.Type == PTB_Burial ? 128.f : 112.f, Ig) * BK;
		const float FlameH = FMath::Lerp(68.f, S.Type == PTB_Burial ? 178.f : 152.f, Ig) * BK;
		FVector FP = S.Pos; FP.Z = RZ(FP, (S.Type == PTB_Burial ? 36.f : 14.f) * BK);
		for (int32 k = 0; k < 2; ++k)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Visuals);
			C->SetupAttachment(Visuals->GetRootComponent()); C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(PlaneM); C->SetMaterial(0, FlipM);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false);
			C->SetWorldLocationAndRotation(FP + FVector(0.f, 0.f, FlameH * 0.45f), FRotator(90.f, S.Yaw + k * 90.f, 0.f));
			C->SetWorldScale3D(FVector(FlameW / 100.f, FlameH / 100.f, 1.f));
			C->RegisterComponent();
			GPTFirePitFlames.Add(C);
		}
		UPointLightComponent* L = NewObject<UPointLightComponent>(Visuals);
		L->SetupAttachment(Visuals->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
		L->SetLightColor(FLinearColor(1.0f, 0.56f, 0.18f));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(FMath::Lerp(55.f, 148.f, Ig));
		L->SetAttenuationRadius(780.f * BK);
		L->SetCastShadows(false);
		L->SetWorldLocation(FP + FVector(0.f, 0.f, 65.f * BK));
		L->RegisterComponent();
		GPTFirePitLights.Add(L);
	}
}
extern int32 GPTStartFresh;
void UPTEcosystemSubsystem::S2RebuildSites()
{
	if (!bS2Init) return;
	bool bMiss = false; // S19: place on the real streamed landscape; the coarse height grid floated racks, logs and boards
	auto RZ = [this, &bMiss](const FVector& Q, float Off) { bool bOk = false; const float Z = TraceGround(Q.X, Q.Y, bOk); if (!bOk) bMiss = true; return (bOk ? Z : GroundZ(Q.X, Q.Y)) + Off; };
	TArray<FTransform> X[PTB_Num]; TArray<FTransform> Herb; TArray<FTransform> PX[PT_PARTS]; TArray<FTransform> ArtX[4]; SiteSolids.Reset();
	TArray<TPair<int32, FTransform>> ChiefDeco;
	for (const FPTSite& S : Sites)
	{
		const float BK = TribeBuildScale(S.Tribe); // Floresiensis build to their own size
		const float Sc = (S.Type == PTB_Healer ? 0.9f : S.Type == PTB_Hut ? 1.3f * HutK(S) : S.Type == PTB_GrassHut ? 1.0f * HutK(S) : 1.f) * BK; // 17 Dec: the chief's lodge is bigger; S14 (S15 thatch mesh is already 6.6 m wide): family-size huts
		const FVector V = S.bDone ? FVector(Sc) : FVector(Sc, Sc, Sc * FMath::Max(0.12f, S.Progress));
		static IConsoleVariable* CVStage = IConsoleManager::Get().FindConsoleVariable(TEXT("pt.stage"));
		const bool bStagedDome = !S.bDone && (!CVStage || CVStage->GetInt() != 0) && (S.Type == PTB_Hut || S.Type == PTB_GrassHut || S.Type == PTB_Healer); // staged construction draws it (StageVisuals)
		if (S2IsComposite(S.Type)) { S2SiteParts(S, PX, &SiteSolids, false); if (S.Type == PTB_ArtRock && S.Progress > 0.25f && S.Tribe >= 0 && S.Tribe < 4) { FVector AP = S.Pos; AP.Z = RZ(AP, -20.f); ArtX[S.Tribe].Add(FTransform(FRotator(0, S.Yaw, 0), AP, FVector(1.15f * BK * FMath::Clamp(S.Progress * 1.3f, 0.3f, 1.f)))); } continue; } // 16 Dec: built from parts
		if (!bStagedDome) { FVector SP = S.Pos; SP.Z = RZ(SP, 0.f); X[S.Type].Add(FTransform(FRotator(0, S.Yaw, 0), SP, V)); }
		if ((S.Type == PTB_Hut || S.Type == PTB_GrassHut) && S.bDone && HutK(S) > 1.f) // 17 Dec: the chief's lodge - bear skulls on stakes either side of the door, the totem and an antler rack beside it
		{ const FRotator R(0, S.Yaw, 0); const int32 Te = Tribes.IsValidIndex(S.Tribe) ? FMath::Clamp((int32)Tribes[S.Tribe].Tribe, 0, 3) : 0; auto Deco = [&](int32 k, float x, float y, float yaw, float sc) { FVector Q = S.Pos + R.RotateVector(FVector(x, y, 0.f) * BK); Q.Z = RZ(Q, 0.f); ChiefDeco.Add(TPair<int32, FTransform>(k, FTransform(FRotator(0, S.Yaw + yaw, 0), Q, FVector(BK * sc)))); };
		  Deco(22, 470.f, 210.f, 0.f, 1.f); Deco(22, 470.f, -210.f, 0.f, 1.f); Deco(Te, 330.f, 470.f, 180.f, 0.8f); Deco(23, -80.f, -520.f, 90.f, 1.f); }
		if (S.Type == PTB_Healer && S.bDone) { FVector HP = S.Pos + FRotator(0, S.Yaw, 0).RotateVector(FVector(0, 420.f * BK, 0)); HP.Z = RZ(HP, 0.f); Herb.Add(FTransform(FRotator(0, S.Yaw, 0), HP, FVector(BK))); }
	}
	TArray<FTransform> CX[24];
	{ TArray<FTransform> Keep; for (int32 i = 0, n = 0; i < Sites.Num(); ++i) if (Sites[i].Type == PTB_Shrine) { const FPTSite& S = Sites[i]; const int32 M = PTShrineMesh(Tribes.IsValidIndex(S.Tribe) ? (int32)Tribes[S.Tribe].Tribe : 0, S.Tribe >= 0 && S.Tribe < 4 ? Religion[S.Tribe] : 0);
		if (CultISM[M]) CX[M].Add(X[PTB_Shrine][n]); else Keep.Add(X[PTB_Shrine][n]); ++n; }
	  X[PTB_Shrine] = Keep; }
	for (int32 t = 0; t < 4 && t < Tribes.Num(); ++t) // demo: each camp has its tribe's totem by the fire and a hide-working rack
	{
		const int32 Te = FMath::Clamp((int32)Tribes[t].Tribe, 0, 3); const FVector V = Tribes[t].Village; const float BK = TribeBuildScale(t);
		const int32 NH = GPTStartFresh && TSoc.IsValidIndex(t) ? TSoc[t].Huts : 99; // fresh start: culture props come as the camp grows
		const FVector Fc = V + FVector(150.f, -250.f, 0.f); // camp layout scales around the fire
		auto At = [&](float x, float y) { return Fc + (V + FVector(x, y, 0.f) - Fc) * BK; };
		FVector P = At(520.f, 380.f); P.Z = RZ(P, 0.f); if (NH >= 1) CX[Te].Add(FTransform(FRotator(0, 200.f, 0), P, FVector(BK))); // the totem and hide rack stand from the first hut: the shaman and tailors work at them
		auto Put = [&](int32 k, float x, float y, float yaw) { const int32 Need = k == 20 ? 1 : (k == 22 || k == 23) ? 3 : 4; if (NH < Need) return; FVector Q = At(x, y); Q.Z = RZ(Q, 0.f); CX[k].Add(FTransform(FRotator(0, yaw, 0), Q, FVector(BK))); };
		Put(20, -650.f, 820.f, 35.f);   // hide rack (hide-working spot)
		Put(4 + Te, -480.f, -560.f, 60.f); // second totem
		Put(22, 300.f, -850.f, 150.f);  // cave bear skull on a stake (hunters)
		Put(23, -900.f, -150.f, 80.f);  // antler rack (hunters' lodge)
		if (Te == 0) Put(21, 950.f, -320.f, 210.f); // mammoth skull trophy by the Neanderthal bone huts
		{ extern int32 GPTChiefLodge; if (GPTChiefLodge && SocHutCount(t) >= 2) // 17 Dec: the chief's lodge (the first family hut, drawn a quarter bigger): bear skulls on stakes either side of the door, the totem beside it, an antler rack at its side
		  { float LA = 0.f, LS = 1.3f; const FVector LP = HutSpot(t, 0, &LA, &LS); const FVector Dr = (V - LP).GetSafeNormal2D(), Sd(-Dr.Y, Dr.X, 0.f); const float Rr = 330.f * BK * 1.25f, Yw = Dr.Rotation().Yaw;
		    auto Dk = [&](int32 k, const FVector& Q0, float yaw, float sc) { FVector Q = Q0; Q.Z = RZ(Q, 0.f); CX[k].Add(FTransform(FRotator(0, yaw, 0), Q, FVector(BK * sc))); };
		    Dk(22, LP + Dr * (Rr + 110.f * BK) + Sd * 200.f * BK, Yw, 1.1f); Dk(22, LP + Dr * (Rr + 110.f * BK) - Sd * 200.f * BK, Yw, 1.1f); Dk(Te, LP + Dr * Rr * 0.55f + Sd * (Rr + 140.f * BK), Yw + 180.f, 0.85f); Dk(23, LP - Sd * (Rr + 170.f * BK), Yw + 90.f, 1.f); } }
	}
	for (const TPair<int32, FTransform>& D : ChiefDeco) if (D.Key >= 0 && D.Key < 24) CX[D.Key].Add(D.Value);
	for (int32 k = 0; k < 24; ++k) if (CultISM[k]) { CultISM[k]->ClearInstances(); if (CX[k].Num()) CultISM[k]->AddInstances(CX[k], false, true); }
	for (int32 k = 0; k < PTB_Num; ++k) if (BuildISM[k]) { BuildISM[k]->ClearInstances(); if (X[k].Num()) BuildISM[k]->AddInstances(X[k], false, true); }
	if (HerbISM) { HerbISM->ClearInstances(); if (Herb.Num()) HerbISM->AddInstances(Herb, false, true); }
	for (int32 k = 0; k < PT_PARTS; ++k) if (PartISM[k]) { PartISM[k]->ClearInstances(); if (PX[k].Num()) PartISM[k]->AddInstances(PX[k], false, true); }
	PTSyncFirePitFlames(Visuals, Sites, RZ, [this](int32 Tr){ return TribeBuildScale(Tr); });
	for (int32 t = 0; t < 4 && t < TSoc.Num(); ++t) if (ArtISM[t])
	{
		ArtISM[t]->ClearInstances(); TArray<FTransform> A;
		for (int32 k = 0; k < TSoc[t].Art; ++k)
		{
			const float Ang = 2.4f + k * 0.55f; FVector P = Tribes[t].Village + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * (2300.f + k * 150.f); P.Z = RZ(P, -20.f);
			const FVector ToV = (Tribes[t].Village - P).GetSafeNormal2D();
			A.Add(FTransform(FRotator(0, ToV.Rotation().Yaw + 90.f, 0), P, FVector((1.f + 0.15f * k) * TribeBuildScale(t))));
		}
		A.Append(ArtX[t]); // built cave-art rocks
		if (A.Num()) ArtISM[t]->AddInstances(A, false, true);
	}
	StageVisuals();
	PlaceGatherPlants();
	GPTSitesMiss = (bMiss || !bPlantsPlaced) && ++GPTSitesMissN < 400; // keep re-placing while cells stream in
}

// ---- staged construction (GIDEON: "you see the building take shape") ----
// A dome being built shows: the materials carried to it lying on a pile beside it (poles, grass bundles, hide rolls, stones),
// the frame poles going up one by one (each a curved 3-piece pole meeting at the top, then a lashed hoop),
// then the cover going on in bands from the ground up (hide panels at the bottom, thatch above, a gap left for the door).
// The finished building mesh only appears when the last band is on.
static int32 GPTStageOn = 1; static FAutoConsoleVariableRef CVPTStageOn(TEXT("pt.stage"), GPTStageOn, TEXT("staged construction visuals (poles, cover bands, material piles) 1 on / 0 old stretched mesh"));
int32 GPTOldHutStage = 0;
static int32 GPTThatchBundles = 1; static FAutoConsoleVariableRef CVThatchBundles(TEXT("pt.build.bundles"), GPTThatchBundles, TEXT("huts being built: thatch as tied grass bundles (0 = old flat panels)"));
static const int32 GPTStageBands[4] = { 12, 10, 8, 5 };
static float GPTRealFrameR = 0.84f; static FAutoConsoleVariableRef CVRealFrameR(TEXT("pt.build.framer"), GPTRealFrameR, TEXT("frame radius inside the rising real hut"));
static int32 GPTRealRise = 1; static FAutoConsoleVariableRef CVRealRise(TEXT("pt.build.realrise"), GPTRealRise, TEXT("huts being built: the real hut grows over the frame from the ground up (0 = old cover panels)"));
const TArray<FTransform>& PTStyleHutX(int32 k, float& OutR); UStaticMesh* PTStyleHutMesh(int32 k);
static TMap<UStaticMesh*, TWeakObjectPtr<UInstancedStaticMeshComponent>> GPTClipISMs; static TMap<UStaticMesh*, TArray<TPair<FTransform, float>>> GClipX;
static UInstancedStaticMeshComponent* PTClipISM(UStaticMesh* M, AActor* Owner)
{ // an instanced copy of a hut mesh with the BuildClip materials (custom data 0 = local height shown so far)
	if (!M || !Owner) return nullptr;
	if (TWeakObjectPtr<UInstancedStaticMeshComponent>* W = GPTClipISMs.Find(M)) if (W->IsValid()) return W->Get();
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner); C->SetupAttachment(Owner->GetRootComponent()); C->SetStaticMesh(M); C->NumCustomDataFloats = 1;
	for (int32 i = 0; i < M->GetStaticMaterials().Num(); ++i) if (UMaterialInterface* Src = M->GetMaterial(i))
	{
		const FString N = Src->GetName() + TEXT("_Build"); const FString P = FString::Printf(TEXT("/Game/PrimalTribes/Buildings/BuildClip/%s.%s"), *N, *N);
		if (UMaterialInterface* B = LoadObject<UMaterialInterface>(nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet)) C->SetMaterial(i, B);
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetCullDistances(0, 120000); C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity);
	GPTClipISMs.Add(M, C); return C;
}
void UPTEcosystemSubsystem::StageVisuals()
{
	if (!Visuals) return;
	enum { KPole, KGrass, KHide, KStone, KPanelT, KPanelH, KNum };
	static TWeakObjectPtr<UInstancedStaticMeshComponent> GC[KNum];
	static const TCHAR* MeshP[KNum] = { TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Game/PrimalTribes/S8/SM_PT_HideRoll.SM_PT_HideRoll"),
		TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"), TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cube.Cube") };
	static const TCHAR* MatP[KNum] = { nullptr, TEXT("/Game/PrimalTribes/Buildings/S15/M_PT_Thatch.M_PT_Thatch"), nullptr, nullptr, TEXT("/Game/PrimalTribes/Buildings/S15/M_PT_Thatch.M_PT_Thatch"), TEXT("/Game/PrimalTribes/S8/M_PT_HideLeather.M_PT_HideLeather") };
	for (int32 k = 0; k < KNum; ++k) if (!GC[k].IsValid())
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshP[k], nullptr, LOAD_NoWarn | LOAD_Quiet); if (!M) continue;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals); C->SetupAttachment(Visuals->GetRootComponent()); C->SetStaticMesh(M);
		if (MatP[k]) if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, MatP[k], nullptr, LOAD_NoWarn | LOAD_Quiet)) C->SetMaterial(0, MI);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetCullDistances(0, 60000); C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); GC[k] = C;
	}
	TArray<FTransform> X[KNum];
	auto Put = [&](int32 k, const FVector& Loc, const FQuat& Q, const FVector& Size)
	{ // Size in cm along the mesh's own axes, centred on Loc whatever the mesh pivot
		if (!GC[k].IsValid()) return; const FBoxSphereBounds B = GC[k]->GetStaticMesh()->GetBounds(); const FVector E = B.BoxExtent * 2.f;
		const FVector S(Size.X / FMath::Max(0.1f, E.X), Size.Y / FMath::Max(0.1f, E.Y), Size.Z / FMath::Max(0.1f, E.Z));
		X[k].Add(FTransform(Q, Loc - Q.RotateVector(B.Origin * S), S));
	};
	auto Stick = [&](int32 k, const FVector& A, const FVector& B, float Thick) { const FVector D = B - A; Put(k, (A + B) * 0.5f, FRotationMatrix::MakeFromX(D.GetSafeNormal()).ToQuat(), FVector(D.Size() * 1.06f, Thick, Thick)); };
	// one dome under construction
	auto Dome = [&](const FVector& C, float Yaw, float R0, float H0, float FrameF, float CoverF, const int32 Pile[5], UStaticMesh* RealM = nullptr, const FTransform& RealT = FTransform::Identity)
	{
		const bool bReal = RealM && GPTRealRise && PTClipISM(RealM, Visuals);
		const float R = R0 * (bReal ? GPTRealFrameR : 1.f), H = H0 * (bReal ? 0.94f : 1.f); // the frame stands inside the real hut's shell
		auto Surf = [&](float a, float f, float Out) { const float r = R * FMath::Cos(f * HALF_PI) + R * 0.06f; return C + FVector(FMath::Cos(a) * (r + Out), FMath::Sin(a) * (r + Out), H * FMath::Sin(f * HALF_PI) * 0.97f); };
		const float Y0 = FMath::DegreesToRadians(Yaw);
		if (bReal && CoverF > 0.f)
		{ // 16 Dec: the real hut (its own thatch / hides / bones) grows course by course from the ground over the pole frame, with a ragged top edge
			const FBoxSphereBounds B = RealM->GetBounds(); const float Z0 = B.Origin.Z - B.BoxExtent.Z, Z1 = B.Origin.Z + B.BoxExtent.Z;
			GClipX.FindOrAdd(RealM).Add(TPair<FTransform, float>(RealT, CoverF >= 1.f ? 100000.f : Z0 + (Z1 - Z0) * FMath::Lerp(0.04f, 1.02f, CoverF)));
		}
		static const int32 Order[12] = { 0, 6, 3, 9, 1, 7, 4, 10, 2, 8, 5, 11 }; // opposite pairs first, as the frame is really raised
		const int32 NP = FrameF > 0.f ? FMath::Clamp(FMath::CeilToInt(FrameF * 12.f - 0.01f), 1, 12) : 0;
		for (int32 n = 0; n < NP; ++n)
		{
			const float a = Y0 + Order[n] * (2.f * PI / 12.f); const float Fs[6] = { 0.f, 0.22f, 0.44f, 0.65f, 0.84f, 1.f }; // a bent sapling: 5 short pieces that meet the others at the crown
			for (int32 s = 0; s < 5; ++s) Stick(KPole, Surf(a, Fs[s], 0.f) - FVector(0, 0, s == 0 ? 25.f : 0.f), s == 4 ? C + FVector(0, 0, H * 0.97f) : Surf(a, Fs[s + 1], 0.f), 9.f - s * 0.8f);
		}
		if (FrameF >= 1.f) for (int32 n = 0; n < 12; ++n) { const float a0 = Y0 + n * (2.f * PI / 12.f), a1 = a0 + 2.f * PI / 12.f; Stick(KPole, Surf(a0, 0.42f, 4.f), Surf(a1, 0.42f, 4.f), 6.f); } // the lashed hoop
		// cover bands from the ground up
		const float Fb[5] = { 0.f, 0.3f, 0.54f, 0.76f, 0.94f }; int32 Tot = 0; for (int32 b = 0; b < 4; ++b) Tot += GPTStageBands[b];
		int32 Show = bReal ? 0 : FMath::RoundToInt(CoverF * Tot);
		for (int32 b = 0; b < 4 && Show > 0; ++b)
		{
			const int32 N = GPTStageBands[b]; const float fc = 0.5f * (Fb[b] + Fb[b + 1]);
			for (int32 j = 0; j < N && Show > 0; ++j, --Show)
			{
				const float a = Y0 + (j + 0.5f * b) * (2.f * PI / N);
				if (b == 0 && FMath::Abs(FMath::FindDeltaAngleRadians(a, Y0)) < PI / N) continue; // the doorway stays open
				const FVector P = Surf(a, fc, 7.f), Lo = Surf(a, Fb[b], 7.f), Hi = Surf(a, Fb[b + 1], 7.f);
				const FVector T(-FMath::Sin(a), FMath::Cos(a), 0.f); const FVector Up = (Hi - Lo).GetSafeNormal();
				const float r = R * FMath::Cos(fc * HALF_PI) + R * 0.06f;
				const float W = 2.f * PI * (r + 7.f) / N * 1.3f;
				if (b == 0 || !GPTThatchBundles) Put(b == 0 ? KPanelH : KPanelT, P, FRotationMatrix::MakeFromXZ(T, Up).ToQuat(), FVector(W, b == 0 ? 5.f : 9.f, (Hi - Lo).Size() * 1.2f));
				else
				{ // 16 Dec: real thatch: a course of tied grass bundles laid side by side down the slope, each course overlapping the one below (no flat panels)
					const FVector OutN = FVector::CrossProduct(Up, T).GetSafeNormal() * (FVector::DotProduct(FVector::CrossProduct(Up, T), P - C) < 0.f ? -1.f : 1.f);
					const int32 M = FMath::Max(2, FMath::CeilToInt(W / 15.f)); const float L = (Hi - Lo).Size() * 1.35f;
					for (int32 m = 0; m < M; ++m)
					{
						const uint32 Hs = (uint32)(j * 7919 + m * 104729 + b * 31); const float Jit = ((Hs % 97u) / 97.f - 0.5f);
						const FVector Q = P + T * ((m + 0.5f) / M - 0.5f) * W + OutN * (2.f + (m % 2) * 4.f) - Up * (L * 0.12f + Jit * 8.f);
						Put(KGrass, Q, FRotationMatrix::MakeFromZX(Up, T).ToQuat() * FQuat(FVector(0, 0, 1), Jit), FVector(17.f + Jit * 4.f, 13.f, L * (1.f + Jit * 0.1f)));
					}
				}
			}
		}
		// the material pile beside it (what has been carried here and not used yet)
		const float pa = Y0 + FMath::DegreesToRadians(70.f); const FVector Pc = C + FVector(FMath::Cos(pa), FMath::Sin(pa), 0.f) * (R + 170.f);
		const FQuat Along = FRotator(0.f, FMath::RadiansToDegrees(pa) + 90.f, 0.f).Quaternion(); const FVector Ax = Along.RotateVector(FVector(0, 1, 0)), Fw = Along.GetForwardVector();
		for (int32 n = 0; n < FMath::Min(Pile[0], 24); ++n) { const int32 L = n / 5, k = n % 5; Put(KPole, Pc + Ax * ((k - 2) * 11.f + (L % 2) * 5.f) + FVector(0, 0, 6.f + L * 10.f), Along, FVector(330.f, 10.f, 10.f)); } // poles stacked in layers
		for (int32 n = 0; n < FMath::Min(Pile[1], 16); ++n) { const int32 L = n / 4, k = n % 4; Put(KGrass, Pc + Ax * (-90.f - k * 30.f) + Fw * (L % 2 ? 20.f : -20.f) + FVector(0, 0, 15.f + L * 22.f), Along * FQuat(FVector(0, 1, 0), HALF_PI), FVector(30.f, 30.f, 110.f)); } // grass bundles
		for (int32 n = 0; n < FMath::Min(Pile[2], 10); ++n) Put(KHide, Pc + Ax * (95.f + (n % 2) * 26.f) + FVector(0, 0, 11.f + (n / 2) * 20.f), Along, FVector(75.f, 24.f, 24.f)); // rolled hides
		for (int32 n = 0; n < FMath::Min(Pile[3], 12); ++n) Put(KStone, Pc + Fw * (60.f + (n % 3) * 30.f) + Ax * ((n / 3) * 30.f - 30.f) + FVector(0, 0, 12.f), FRotator(0.f, n * 47.f, 0.f).Quaternion(), FVector(30.f, 26.f, 22.f));
	};
	auto Ground = [&](FVector P) { bool bOk = false; const float Z = TraceGround(P.X, P.Y, bOk); P.Z = bOk ? Z : GroundZ(P.X, P.Y); return P; };
	if (GPTStageOn)
	{
		// the fresh-start hut being raised
		static TWeakObjectPtr<UStaticMesh> GFrameM; if (!GFrameM.IsValid()) GFrameM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Buildings/S27/SM_HutFrame.SM_HutFrame"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t) if (GPTStartFresh && TSoc[t].bHutPaid)
		{
			const FPTTribeSoc& TS = TSoc[t]; float Ang = 0.f, HSz = 1.3f; const FVector P = Ground(HutSpot(t, TS.Huts, &Ang, &HSz));
			const int32 TI = FMath::Clamp((int32)Tribes[t].Tribe, 0, 3); static const float StyleS[4] = { 1.0f, 1.0f, 0.8f, 1.0f }; const float s = HSz * StyleS[TI];
			float R = 265.f * s, H = 280.f * s;
			if (GFrameM.IsValid()) { const FBoxSphereBounds B = GFrameM->GetBounds(); R = FMath::Max(B.BoxExtent.X, B.BoxExtent.Y) * s * 0.95f; H = (B.Origin.Z + B.BoxExtent.Z) * s; }
			const float Pg = TS.HutProg, FrameF = FMath::Clamp(Pg / 0.4f, 0.f, 1.f), CoverF = FMath::Clamp((Pg - 0.4f) / 0.6f, 0.f, 1.f);
			const int32 UsedCover = FMath::RoundToInt(CoverF * 14.f), UsedG = FMath::Min(TS.HutGrass, FMath::RoundToInt(UsedCover * 10.f / 14.f));
			const int32 Pile[5] = { FMath::Max(0, TS.HutPoles - FMath::FloorToInt(FrameF * 10.f + 0.01f)), FMath::Max(0, TS.HutGrass - UsedG), FMath::Max(0, TS.HutHides - (UsedCover - UsedG)), 0, 0 };
			{ static float GLast = -1.f; if (FMath::Abs(GLast - Pg) > 0.001f || Pile[0] + Pile[1] + Pile[2] > 0) { GLast = Pg; UE_LOG(LogTemp, Log, TEXT("[PTBuild] stage tribe %d at %s R %.0f H %.0f frame %.2f cover %.2f pile poles %d grass %d hides %d"), t, *P.ToCompactString(), R, H, FrameF, CoverF, Pile[0], Pile[1], Pile[2]); } }
			UStaticMesh* RM = PTStyleHutMesh(TI);
			Dome(P, FMath::RadiansToDegrees(Ang) + 180.f, R, H, FrameF, CoverF, Pile, RM, FTransform(FRotator(0.f, FMath::RadiansToDegrees(Ang) + 180.f, 0.f), P - FVector(0, 0, 6.f), FVector(s)));
		}
		// marked-out buildings (sites): domes are staged, the others keep their rising mesh; every site shows its delivered pile
		for (const FPTSite& S : Sites) if (!S.bDone && Tribes.IsValidIndex(S.Tribe) && PTBuildDefs().IsValidIndex(S.Type))
		{
			const FPTBuildDef& BD = PTBuildDefs()[S.Type]; int32 XB = 0, XT = 0; PTBoneHutCost(Tribes[S.Tribe].Tribe, S.Type, TSoc.IsValidIndex(S.Tribe) ? TSoc[S.Tribe].Era : 1, XB, XT);
			const int32 NeedQ[7] = { XB, BD.Poles, BD.Wood, XT, BD.Grass, BD.Hides, BD.Stone }; static const int32 PK[7] = { 0, 0, 0, 0, 1, 2, 3 };
			int32 Need = 0; for (int32 q = 0; q < 7; ++q) Need += NeedQ[q];
			const int32 Used = FMath::RoundToInt(Need * S.Progress); int32 Pile[5] = { 0, 0, 0, 0, 0 }; int32 Cum = 0;
			for (int32 q = 0; q < 7; ++q) { const int32 Got = FMath::Clamp(S.Got - Cum, 0, NeedQ[q]), Us = FMath::Clamp(Used - Cum, 0, NeedQ[q]); Pile[PK[q]] += FMath::Max(0, Got - Us); Cum += NeedQ[q]; }
			const bool bDome = S.Type == PTB_Hut || S.Type == PTB_GrassHut || S.Type == PTB_Healer;
			const float BK = TribeBuildScale(S.Tribe); float R = 300.f * BK, H = 300.f * BK;
			if (BuildISM[S.Type] && BuildISM[S.Type]->GetStaticMesh()) { const float Sc = (S.Type == PTB_Healer ? 0.9f : S.Type == PTB_Hut ? 1.3f * HutK(S) : 1.f) * BK; const FBoxSphereBounds B = BuildISM[S.Type]->GetStaticMesh()->GetBounds(); R = FMath::Max(B.BoxExtent.X, B.BoxExtent.Y) * Sc * 0.9f; H = (B.Origin.Z + B.BoxExtent.Z) * Sc; }
			const float FrameF = bDome ? FMath::Clamp(S.Progress / 0.4f, 0.f, 1.f) : 0.f, CoverF = bDome ? FMath::Clamp((S.Progress - 0.4f) / 0.6f, 0.f, 1.f) : 0.f;
			const float SSc = (S.Type == PTB_Healer ? 0.9f : S.Type == PTB_Hut ? 1.3f * HutK(S) : 1.f) * BK;
			Dome(Ground(S.Pos), S.Yaw, R, H, FrameF, CoverF, Pile, bDome && BuildISM[S.Type] ? BuildISM[S.Type]->GetStaticMesh() : nullptr, FTransform(FRotator(0, S.Yaw, 0), Ground(S.Pos), FVector(SSc)));
		}
	}
	for (int32 k = 0; k < KNum; ++k) if (GC[k].IsValid()) { GC[k]->ClearInstances(); if (X[k].Num()) GC[k]->AddInstances(X[k], false, true); }
	for (auto& KV : GPTClipISMs) if (KV.Value.IsValid())
	{
		UInstancedStaticMeshComponent* C = KV.Value.Get(); C->ClearInstances(); const TArray<TPair<FTransform, float>>* L = GClipX.Find(KV.Key);
		if (L) for (const TPair<FTransform, float>& E : *L) { const int32 n = C->AddInstance(E.Key, true); C->SetCustomDataValue(n, 0, E.Value, true); }
	}
	GClipX.Reset();
}

FVector UPTEcosystemSubsystem::S2SitePos(int32 Tribe, int32 Type, const FVector& Fallback) const
{
	for (const FPTSite& S : Sites) if (S.Tribe == Tribe && S.Type == Type && S.bDone) return S.Pos;
	return Fallback;
}

static const int32 GPTHutNeed[3] = { 10, 10, 4 }; // a family hut: poles (frame), grass (thatch), hides (door / lining)
bool UPTEcosystemSubsystem::HutNeed(int32 t, EResourceType& OutRes, int32& OutLeft) const
{
	if (!TSoc.IsValidIndex(t) || !TSoc[t].bHutPaid) return false;
	const FPTTribeSoc& TS = TSoc[t]; int32 Way[3] = { 0, 0, 0 };
	for (const auto& KV : HutFetch) if (Agents.IsValidIndex(KV.Key) && Agents[KV.Key].Tribe == t) Way[KV.Value.Res == EResourceType::Poles ? 0 : KV.Value.Res == EResourceType::Grass ? 1 : 2] += FMath::Max(KV.Value.Amt, 2); // a carrier still on the way to the store counts as a load
	const int32 Have[3] = { TS.HutPoles + Way[0], TS.HutGrass + Way[1], TS.HutHides + Way[2] };
	static const EResourceType RT[3] = { EResourceType::Poles, EResourceType::Grass, EResourceType::Hides };
	for (int32 k = 0; k < 3; ++k) if (Have[k] < GPTHutNeed[k]) { OutRes = RT[k]; OutLeft = GPTHutNeed[k] - Have[k]; return true; }
	return false;
}
float UPTEcosystemSubsystem::HutAllowed(int32 t) const
{ // poles raise the frame (0-40 %), grass and hides cover it (40-100 %)
	if (!TSoc.IsValidIndex(t)) return 0.f; const FPTTribeSoc& TS = TSoc[t];
	const float Frame = FMath::Clamp((float)TS.HutPoles / GPTHutNeed[0], 0.f, 1.f) * 0.4f;
	if (TS.HutPoles < GPTHutNeed[0]) return Frame;
	return 0.4f + 0.6f * FMath::Clamp((float)(TS.HutGrass + TS.HutHides) / (GPTHutNeed[1] + GPTHutNeed[2]), 0.f, 1.f);
}
int32 UPTEcosystemSubsystem::CarryVisual(int32 I) const
{
	auto ResK = [](EResourceType R) { return R == EResourceType::Grass ? 2 : R == EResourceType::Hides ? 3 : (R == EResourceType::Stone || R == EResourceType::Flint) ? 4 : R == EResourceType::Food ? 5 : (R == EResourceType::Bone || R == EResourceType::Tusk) ? 7 : 1; };
	if (const FPTFetch* F = HutFetch.Find(I)) if (F->Amt > 0) return ResK(F->Res);
	if (const FPTFetch* F = Fetch.Find(I)) if (F->Amt > 0) return ResK(F->Res);
	if (const FPTOrder* O = Orders.Find(I)) if (O->CarryAmt > 0) return O->CarryKind == 0 ? 5 : O->CarryKind == 1 ? 1 : O->CarryKind == 2 ? 4 : 3;
	if (!Agents.IsValidIndex(I)) return 0;
	if (Agents[I].CarrySpecies != INDEX_NONE) return 6;
	if (Agents[I].Carry > 0 || MealHeld.Contains(I)) return 5;
	return 0;
}

bool UPTEcosystemSubsystem::SiteNeed(int32 Si, EResourceType& OutRes, int32& OutLeft) const
{ // the next material a site still waits for (poles first for the frame, then cover), counting loads already on their way
	if (!Sites.IsValidIndex(Si) || Sites[Si].bDone || !Tribes.IsValidIndex(Sites[Si].Tribe)) return false;
	const FPTSite& St = Sites[Si]; const FPTBuildDef& BD = PTBuildDefs()[St.Type];
	int32 XB = 0, XT = 0; PTBoneHutCost(Tribes[St.Tribe].Tribe, St.Type, TSoc.IsValidIndex(St.Tribe) ? TSoc[St.Tribe].Era : 1, XB, XT);
	const int32 NeedQ[7] = { XB, BD.Poles, BD.Wood, XT, BD.Grass, BD.Hides, BD.Stone };
	static const EResourceType NeedT[7] = { EResourceType::Bone, EResourceType::Poles, EResourceType::Wood, EResourceType::Tusk, EResourceType::Grass, EResourceType::Hides, EResourceType::Stone };
	int32 OnWay = 0; for (const auto& KV : Fetch) if (KV.Value.Site == Si) OnWay += KV.Value.Amt;
	const int32 Have = St.Got + OnWay; int32 Cum = 0;
	for (int32 k = 0; k < 7; ++k) { Cum += NeedQ[k]; if (Have < Cum) { OutRes = NeedT[k]; OutLeft = Cum - Have; return true; } }
	return false;
}
// ---- job places (step 2: every worker at the thing they work on) ----
FVector UPTEcosystemSubsystem::CampAt(int32 t, float X, float Y) const
{
	if (!Tribes.IsValidIndex(t)) return FVector::ZeroVector;
	const FVector V = Tribes[t].Village; const FVector Fc = V + FVector(150.f, -250.f, 0.f);
	return Fc + (V + FVector(X, Y, 0.f) - Fc) * TribeBuildScale(t);
}
FVector UPTEcosystemSubsystem::HutWallSpot(int32 t, int32 I, FVector* OutFace) const
{ // a builder with nothing to raise mends a standing hut: beside its wall, facing it (each builder their own hut and side)
	const int32 N = SocHutCount(t);
	if (N <= 0) return CampAt(t, 150.f, -250.f) + FVector(300.f, 0, 0);
	float Ang = 0.f, Sz = 1.3f; const FVector Hc = HutSpot(t, (I / 3) % N, &Ang, &Sz);
	const int32 Era = FMath::Clamp(SocHutEra(t), 1, 4);
	const float Rad = 265.f * Sz * (Era >= 3 ? 1.45f : 1.35f) + 70.f; // outside the wall line (a bowing worker reaches ~60 cm)
	const float A2 = Ang + PI + ((I % 3) - 1) * 0.9f; // door side faces the fire; work around the front and flanks
	const FVector Dir(FMath::Cos(A2), FMath::Sin(A2), 0.f);
	if (OutFace) *OutFace = -Dir;
	return Hc + Dir * Rad;
}
int32 UPTEcosystemSubsystem::NearestPlant(const TArray<FVector>& P, const TArray<int32>& Tr, int32 Tribe, const FVector& From, int32 Pick) const
{ // the tribe's plants; Pick spreads workers over them (person id -> plant), nearest first among a few
	TArray<int32> Own; for (int32 k = 0; k < P.Num(); ++k) if (Tr.IsValidIndex(k) && Tr[k] == Tribe) Own.Add(k);
	if (!Own.Num()) return INDEX_NONE;
	Own.Sort([&](int32 a, int32 b) { return FVector::DistSquared2D(P[a], From) < FVector::DistSquared2D(P[b], From); });
	return Own[FMath::Abs(Pick) % FMath::Min(Own.Num(), 6)];
}
static float MinDist2D(const TArray<FVector>& L, const FVector& P) { float B = 1e9f; for (const FVector& X : L) B = FMath::Min(B, (float)FVector::Dist2D(X, P)); return B; }
void UPTEcosystemSubsystem::PlaceGatherPlants()
{ // berry bushes and herb patches around each camp, beyond the hut ring, on dry ground; placed once the landscape under them has streamed in
	if (bPlantsPlaced) return;
	TArray<FVector> BP, HP; TArray<int32> BT, HT; TArray<FTransform> BX, HX; bool bMiss = false;
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		const FVector Fc = CampAt(t, 150.f, -250.f); const float K = TribeBuildScale(t);
		const float Rb = FMath::Max(FVector::Dist2D(HutSpot(t, 0), Fc) + 1100.f * K, 3000.f * K);
		FRandomStream R((int32)(Tribes[t].Village.X * 0.37f + Tribes[t].Village.Y * 0.11f) + t * 977);
		auto Patch = [&](float Ang, float Rad, int32 Count, float Spread, bool bBerry)
		{
			const FVector C = Fc + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * Rad;
			for (int32 k = 0, tries = 0; k < Count && tries < Count * 6; ++tries)
			{
				const float a = R.FRandRange(0.f, 2.f * PI), r = Spread * FMath::Sqrt(R.FRand());
				FVector Q = C + FVector(FMath::Cos(a), FMath::Sin(a), 0.f) * r;
				float RD = 1e9f; NearestRiver(Q, &RD); if (RD < 600.f) continue; // dry ground, not in the river
				bool bOk = false; const float Z = TraceGround(Q.X, Q.Y, bOk); if (!bOk) { bMiss = true; Q.Z = GroundZ(Q.X, Q.Y); } else Q.Z = Z;
				bool bClose = false; for (const FVector& O : (bBerry ? BP : HP)) if (FVector::DistSquared2D(O, Q) < (bBerry ? 260.f * 260.f : 90.f * 90.f)) bClose = true; if (bClose) continue;
				const float S = bBerry ? R.FRandRange(0.85f, 1.25f) : R.FRandRange(0.8f, 1.3f);
				(bBerry ? BX : HX).Add(FTransform(FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), Q - FVector(0, 0, 3.f), FVector(S)));
				(bBerry ? BP : HP).Add(Q); (bBerry ? BT : HT).Add(t); ++k;
			}
		};
		const float Base = R.FRandRange(0.f, 2.f * PI);
		for (int32 c = 0; c < 3; ++c) Patch(Base + c * 2.1f, Rb + R.FRandRange(0.f, 700.f) * K, 5, 550.f * K, true);   // three berry thickets
		for (int32 c = 0; c < 2; ++c) Patch(Base + 1.05f + c * 2.9f, Rb + 250.f * K, 9, 260.f * K, false);            // two herb patches between them
	}
	BerryPos = BP; BerryTribe = BT; HerbPos = HP; HerbTribe = HT;
	if (BerryISM) { BerryISM->ClearInstances(); if (BX.Num()) BerryISM->AddInstances(BX, false, true); }
	if (HerbPlantISM) { HerbPlantISM->ClearInstances(); if (HX.Num()) HerbPlantISM->AddInstances(HX, false, true); }
	bPlantsPlaced = !bMiss;
	if (BP.Num()) for (int32 i = 0; i < Agents.Num(); ++i) // gatherers who set out before the bushes existed choose again (they go to the berry thickets)
	{
		FPTAgent& A = Agents[i];
		if (A.bAlive && A.Role == 0 && A.State == EPTCreatureState::Work && A.Carry <= 0 && Species.IsValidIndex(A.Species) && Species[A.Species]->bIsHuman && !(Soc.IsValidIndex(i) && Soc[i].Site != INDEX_NONE) && MinDist2D(BP, A.Target) > 300.f && (!Soc.IsValidIndex(i) || Soc[i].Job == EPTJob::Gatherer))
		{ A.State = EPTCreatureState::Wander; A.StateTime = 0.f; }
	}
	UE_LOG(LogTemp, Log, TEXT("[PTJobs] placed %d berry bushes, %d herb plants (%s)"), BP.Num(), HP.Num(), bMiss ? TEXT("landscape still streaming, will re-place") : TEXT("final"));
}

extern FVector GPTWorkPos[16];
static int32 GPTVGrass = 1; static FAutoConsoleVariableRef CVPTVGrass(TEXT("pt.vgrass"), GPTVGrass, TEXT("step 4: 1 = grass scattered in and around the villages (0 = off)"));
static int32 GPTFenceHuts = 3; static FAutoConsoleVariableRef CVPTFenceHuts(TEXT("pt.fence.huts"), GPTFenceHuts, TEXT("step 6: a village is fenced once it has this many huts"));
static int32 GPTPathDecals = 1; static FAutoConsoleVariableRef CVPTPathDecals(TEXT("pt.paths"), GPTPathDecals, TEXT("step 6: trodden path decals in the villages"));
static float GPTVGrassDens = 1.f; static FAutoConsoleVariableRef CVPTVGrassDens(TEXT("pt.vgrass.dens"), GPTVGrassDens, TEXT("village grass density multiplier"));
static FAutoConsoleCommandWithWorldAndArgs GPTVGrassRe(TEXT("pt.vgrass.rebuild"), TEXT("re-scatter the village grass now"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->PlaceVillageGrass(true); }));

void UPTEcosystemSubsystem::PlaceVillageGrass(bool bForce)
{
	if (!Visuals || Tribes.Num() == 0) return;
	static const TCHAR* GN[] = {
		TEXT("grass_medium_01/Plane_051.Plane_051"), TEXT("grass_medium_01/Plane_038.Plane_038"), TEXT("grass_medium_01/Plane_053.Plane_053"), TEXT("grass_medium_01/Plane_050.Plane_050"),
		TEXT("grass_medium_02/Plane_003.Plane_003"), TEXT("grass_medium_02/Plane_004.Plane_004"),                       // 0-5 tall meadow clumps
		TEXT("grass_bermuda_01/Plane_007.Plane_007"), TEXT("grass_bermuda_01/Plane_010.Plane_010"), TEXT("grass_bermuda_01/Plane_012.Plane_012"), TEXT("grass_bermuda_01/Plane_021.Plane_021"), // 6-9 short worn turf
		TEXT("dandelion_01/Plane_023.Plane_023"), TEXT("celandine_01/Plane_006.Plane_006") };                          // 10-11 a few flowers
	constexpr int32 NG = UE_ARRAY_COUNT(GN);
	if (VGrassISM.Num() == 0)
	{
		for (int32 m = 0; m < NG; ++m)
		{
			UStaticMesh* Ms = LoadObject<UStaticMesh>(nullptr, *(FString(TEXT("/Game/PrimalTribes/Environment/PolyHaven/")) + GN[m]), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UHierarchicalInstancedStaticMeshComponent* C = nullptr;
			if (Ms)
			{
				C = NewObject<UHierarchicalInstancedStaticMeshComponent>(Visuals);
				C->SetupAttachment(Visuals->GetRootComponent()); C->SetStaticMesh(Ms); C->SetMobility(EComponentMobility::Movable);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCullDistances(0, m >= 6 ? 7000 : 9000); C->SetCastShadow(m < 6); C->bAffectDistanceFieldLighting = false;
				C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity);
			}
			else UE_LOG(LogTemp, Warning, TEXT("[PTGrass] missing grass mesh %s"), GN[m]);
			VGrassISM.Add(C);
		}
		VGrassSig.Init(-1, 8);
		if (UStaticMesh* FM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Village/SM_PT_WattleFence.SM_PT_WattleFence"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{ VFenceISM = NewObject<UInstancedStaticMeshComponent>(Visuals); VFenceISM->SetupAttachment(Visuals->GetRootComponent()); VFenceISM->SetStaticMesh(FM); VFenceISM->SetMobility(EComponentMobility::Movable); VFenceISM->SetCollisionEnabled(ECollisionEnabled::NoCollision); VFenceISM->SetCullDistances(0, 40000); VFenceISM->RegisterComponent(); VFenceISM->SetWorldTransform(FTransform::Identity); }
		else UE_LOG(LogTemp, Warning, TEXT("[PTVillage] fence mesh missing"));
	}
	UMaterialInterface* PathMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Village/M_PT_PathDecal.M_PT_PathDecal"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!GPTVGrass) { for (auto& C : VGrassISM) if (C) C->ClearInstances(); VGrassSig.Init(-1, 8); return; }
	bool bChanged = false; int32 Total = 0, Misses = 0;
	for (int32 t = 0; t < Tribes.Num() && t < 8; ++t)
	{
		const int32 NH = SocHutCount(t);
		int32 Sig = NH * 7 + (TSoc.IsValidIndex(t) && GPTStartFresh ? TSoc[t].Huts * 131 : 0);
		for (const FPTSite& S : Sites) if (S.Tribe == t) Sig = Sig * 31 + 17 + (S.bDone ? 5 : 0) + (int32)(S.Pos.X * 0.01f);
		for (int32 k = 0; k < 2; ++k) Sig = Sig * 7 + (GPTWorkPos[t * 2 + k].IsNearlyZero() ? 0 : 3);
		Sig = Sig * 13 + BerryPos.Num() + (GPTFenceHuts * 3 + GPTPathDecals) * 1000; // trails to the berry thickets once they exist
		if (!bForce && Sig == VGrassSig[t]) continue;
		bChanged = true;
		const float K = TribeBuildScale(t); const FVector Fc = CampAt(t, 150.f, -250.f);
		// what the grass keeps clear of: hut floors (with the hut being raised), the hearth, stores, building sites, work sheds, totem / hide rack
		TArray<FVector4> Holes; TArray<FVector> Huts; float RMax = 900.f * K;
		for (int32 h = 0; h <= NH; ++h) { float HA = 0.f, HSz = 1.3f; const FVector Hc = HutSpot(t, h, &HA, &HSz); if (h == NH && !(GPTStartFresh && TSoc.IsValidIndex(t) && TSoc[t].bHutPaid)) break; Holes.Add(FVector4(Hc.X, Hc.Y, 0.f, 265.f * HSz * 1.15f)); Huts.Add(Hc); RMax = FMath::Max(RMax, FVector::Dist2D(Hc, Fc)); }
		for (int32 f = 0; f < FirePos.Num(); ++f) if (FVector::Dist2D(FirePos[f], Tribes[t].Village) < 2500.f) Holes.Add(FVector4(FirePos[f].X, FirePos[f].Y, 0.f, 170.f * K));
		for (const FPTStore& S : Stores) if (S.Tribe == t && !S.bGround) Holes.Add(FVector4(S.Pos.X, S.Pos.Y, 0.f, 190.f * K));
		for (const FPTSite& S : Sites) if (S.Tribe == t) Holes.Add(FVector4(S.Pos.X, S.Pos.Y, 0.f, (S.Type == PTB_Hut || S.Type == PTB_GrassHut || S.Type == PTB_Healer ? 330.f : 200.f) * K));
		for (int32 k = 0; k < 2; ++k) if (!GPTWorkPos[t * 2 + k].IsNearlyZero()) Holes.Add(FVector4(GPTWorkPos[t * 2 + k].X, GPTWorkPos[t * 2 + k].Y, 0.f, 650.f * K));
		{ const FVector Hr = HideRackPos(t), To = TotemPos(t); Holes.Add(FVector4(Hr.X, Hr.Y, 0.f, 140.f * K)); Holes.Add(FVector4(To.X, To.Y, 0.f, 110.f * K)); }
		const float ROut = FMath::Max(RMax + 1000.f * K, 2600.f * K);
		// step 6: the trodden paths - hearth to every hut door, store and work shed, and trails out of camp to the river and the berry thickets
		TArray<FVector> PA, PB; TArray<float> PW; TArray<float> ExitYaw;
		const int32 NHuts = Huts.Num();
		for (int32 h = 0; h < NHuts; ++h) { float HA = 0.f, HSz = 1.3f; HutSpot(t, h, &HA, &HSz); const FVector Dir = (Fc - Huts[h]).GetSafeNormal2D(); PA.Add(Fc + (Huts[h] - Fc).GetSafeNormal2D() * 190.f * K); PB.Add(Huts[h] + Dir * 265.f * HSz * 1.05f); PW.Add(105.f * K); }
		float RStore = 0.f;
		const float MaxLocalPath = 2100.f * K;
		RMax = FMath::Min(RMax, MaxLocalPath);
		for (const FPTStore& S : Stores) if (S.Tribe == t && !S.bGround) { const float SD = (float)FVector::Dist2D(S.Pos, Fc); if (SD > MaxLocalPath || SD < 240.f * K) continue; PA.Add(Fc + (S.Pos - Fc).GetSafeNormal2D() * 190.f * K); PB.Add(S.Pos + (Fc - S.Pos).GetSafeNormal2D() * 150.f * K); PW.Add(95.f * K); RStore = FMath::Max(RStore, SD); }
		const float RF = FMath::Clamp(FMath::Max3(RMax + 550.f * K, RStore + 340.f * K, 1400.f * K), 1400.f * K, 2350.f * K); // local village perimeter only (never stretches across the map)
		auto Trail = [&](const FVector& To, float W)
		{ // short natural gate stub only when the target is right beside the village (never long map-spanning beams)
			const float Dist = (float)FVector::Dist2D(To, Fc); if (Dist > 2600.f * K) return;
			const FVector D = (To - Fc).GetSafeNormal2D(); if (D.IsNearlyZero()) return;
			const float Len = FMath::Min(Dist - 150.f, RF + 320.f * K); if (Len < RF * 0.6f) return;
			PA.Add(Fc + D * 190.f * K); PB.Add(Fc + D * Len); PW.Add(W); ExitYaw.Add(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
		};
		if (RiverPts.Num()) { float RD = 0.f; const FVector Rv = NearestRiver(Fc, &RD); if (RD < 2600.f * K) Trail(Rv, 120.f * K); }
		{ TArray<FVector> Own; for (int32 b = 0; b < BerryPos.Num(); ++b) if (BerryTribe.IsValidIndex(b) && BerryTribe[b] == t) Own.Add(BerryPos[b]);
		  for (int32 g = 0; g + 4 < Own.Num(); g += 5) { FVector C = FVector::ZeroVector; for (int32 q = 0; q < 5; ++q) C += Own[g + q]; C /= 5.f; if (FVector::Dist2D(C, Fc) > 2500.f * K) continue; bool bNear = false; const float Yw = FMath::RadiansToDegrees(FMath::Atan2(C.Y - Fc.Y, C.X - Fc.X)); for (float E2 : ExitYaw) if (FMath::Abs(FMath::FindDeltaAngleDegrees(E2, Yw)) < 35.f) bNear = true; if (!bNear) Trail(C, 100.f * K); } }
		TArray<FVector> PM; for (int32 s = 0; s < PA.Num(); ++s) { FRandomStream PR(s * 7919 + t * 104729 + 1); const FVector Dn = (PB[s] - PA[s]).GetSafeNormal2D(), Sd(-Dn.Y, Dn.X, 0.f); PM.Add(PA[s] + (PB[s] - PA[s]) * PR.FRandRange(0.35f, 0.65f) + Sd * FVector::Dist2D(PA[s], PB[s]) * PR.FRandRange(-0.09f, 0.09f)); } // each path bends once
		// ground height from a coarse trace grid (bilinear), not one trace per clump
		const float GStep = 200.f; const int32 GN2 = FMath::CeilToInt(2.f * ROut / GStep) + 2; TArray<float> GZ; GZ.SetNumUninitialized(GN2 * GN2); int32 Miss = 0;
		const FVector O = Fc - FVector(ROut, ROut, 0.f);
		for (int32 y = 0; y < GN2; ++y) for (int32 x = 0; x < GN2; ++x) { bool bOk = false; const float X = O.X + x * GStep, Y = O.Y + y * GStep; const float Z = TraceGround(X, Y, bOk); if (!bOk) ++Miss; GZ[y * GN2 + x] = bOk ? Z : GroundZ(X, Y); }
		auto ZAt = [&](float X, float Y) { const float fx = FMath::Clamp((X - O.X) / GStep, 0.f, GN2 - 1.001f), fy = FMath::Clamp((Y - O.Y) / GStep, 0.f, GN2 - 1.001f); const int32 ix = (int32)fx, iy = (int32)fy; const float ax = fx - ix, ay = fy - iy;
			return FMath::Lerp(FMath::Lerp(GZ[iy * GN2 + ix], GZ[iy * GN2 + ix + 1], ax), FMath::Lerp(GZ[(iy + 1) * GN2 + ix], GZ[(iy + 1) * GN2 + ix + 1], ax), ay); };
		Misses += Miss;
		for (int32 m = 0; m < NG; ++m) VGrassX.FindOrAdd(t * 32 + m).Reset();
		FRandomStream R((int32)(Fc.X * 0.13f + Fc.Y * 0.07f) + t * 4241);
		const float Cell = 30.f; const int32 NC = FMath::CeilToInt(2.f * ROut / Cell);
		auto SegD = [](const FVector& P, const FVector& A, const FVector& B) { const FVector2D a(A), b(B), p(P); const FVector2D ab = b - a; const float L = ab.SizeSquared(); const float u = L > 1.f ? FMath::Clamp(FVector2D::DotProduct(p - a, ab) / L, 0.f, 1.f) : 0.f; return FVector2D::Distance(p, a + ab * u); };
		for (int32 y = 0; y < NC; ++y) for (int32 x = 0; x < NC; ++x)
		{
			FVector Q(O.X + (x + R.FRand()) * Cell, O.Y + (y + R.FRand()) * Cell, 0.f);
			const float r = FVector::Dist2D(Q, Fc); if (r > ROut) continue;
			bool bHole = false; for (const FVector4& H : Holes) if (FMath::Square(Q.X - H.X) + FMath::Square(Q.Y - H.Y) < H.W * H.W) { bHole = true; break; } if (bHole) continue;
			float RD = 1e9f; if (RiverPts.Num()) { NearestRiver(Q, &RD); if (RD < 260.f) continue; }
			// wear: trampled round the hearth, on the paths from the fire to each hut door, a little everywhere inside the hut ring
			float Wear = 1.f - FMath::SmoothStep(260.f * K, 950.f * K, r);
			for (int32 s = 0; s < PA.Num(); ++s) { const float d = FMath::Min(SegD(Q, PA[s], PM[s]), SegD(Q, PM[s], PB[s])); Wear = FMath::Max(Wear, 0.9f * (1.f - FMath::SmoothStep(PW[s] * 0.35f, PW[s] * 1.1f, d))); }
			if (NH >= GPTFenceHuts && FMath::Abs(r - RF) < 70.f * K) Wear = FMath::Max(Wear, 0.5f); // the fence line
			if (r < RMax + 250.f * K) Wear = FMath::Max(Wear, 0.12f);
			const float Edge = 1.f - FMath::SmoothStep(ROut - 700.f * K, ROut, r); // blends into the landscape meadow
			const float Patch = 0.65f + 0.7f * FMath::PerlinNoise2D(FVector2D(Q.X, Q.Y) * 0.0011f + FVector2D(t * 3.1f, 0.f)); // clumpy, not a lawn
			const float PT = FMath::Clamp(0.95f * (1.f - Wear) * Edge * Patch * GPTVGrassDens, 0.f, 1.f), PS = FMath::Clamp(0.5f * (1.f - Wear * 0.75f) * Edge * GPTVGrassDens, 0.f, 1.f);
			const float Z = ZAt(Q.X, Q.Y) - 2.f;
			if (R.FRand() < PT) { const int32 m = R.RandRange(0, 5); VGrassX.FindOrAdd(t * 32 + m).Add(FTransform(FRotator(R.FRandRange(-4.f, 4.f), R.FRandRange(0.f, 360.f), R.FRandRange(-4.f, 4.f)), FVector(Q.X, Q.Y, Z), FVector(R.FRandRange(1.4f, 2.3f) * (0.7f + 0.3f * (1.f - Wear))))); ++Total; }
			if (R.FRand() < PS) { const int32 m = R.RandRange(6, 9); VGrassX.FindOrAdd(t * 32 + m).Add(FTransform(FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), FVector(Q.X + R.FRandRange(-15.f, 15.f), Q.Y + R.FRandRange(-15.f, 15.f), Z), FVector(R.FRandRange(0.9f, 1.5f)))); ++Total; }
			if (Wear < 0.3f && R.FRand() < 0.006f * Edge) { const int32 m = R.RandRange(10, 11); VGrassX.FindOrAdd(t * 32 + m).Add(FTransform(FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), FVector(Q.X, Q.Y, Z), FVector(R.FRandRange(1.f, 1.4f)))); ++Total; }
		}
		VGrassSig[t] = Miss > GN2 * GN2 / 5 ? -1 : Sig; // landscape not streamed in yet: place again later
		// the path decals: each path cut into ~4 m pieces that overlap, laid flat on the ground
		for (int32 d = VPathDecals.Num() - 1; d >= 0; --d) if (VPathTribe.IsValidIndex(d) && VPathTribe[d] == t) { if (VPathDecals[d]) VPathDecals[d]->DestroyComponent(); VPathDecals.RemoveAt(d); VPathTribe.RemoveAt(d); }
		if (GPTPathDecals && PathMat) for (int32 s = 0; s < PA.Num(); ++s)
		{
			const float L0 = FVector::Dist2D(PA[s], PB[s]); if (L0 < 60.f || L0 > 2400.f * K) continue;
			// trodden paths wander a little: two legs bent sideways at a random point, never a ruler line
			FRandomStream PR(s * 7919 + t * 104729); const FVector Mid = PM[s];
			for (int32 leg = 0; leg < 2; ++leg) {
			const FVector LA = leg ? Mid : PA[s], LB = leg ? PB[s] : Mid; const float Wd = PW[s] * PR.FRandRange(0.8f, 1.1f);
			const float L = FVector::Dist2D(LA, LB); if (L < 40.f) continue;
			const int32 NP = FMath::Max(1, FMath::CeilToInt(L / 420.f)); const FVector D = (LB - LA).GetSafeNormal2D(); const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			for (int32 q = 0; q < NP; ++q)
			{
				const float Seg = L / NP; FVector C = LA + D * (Seg * (q + 0.5f)); C.Z = ZAt(C.X, C.Y);
				if (FVector::Dist2D(C, Fc) > ROut + 1200.f * K) { bool bOk = false; const float Z = TraceGround(C.X, C.Y, bOk); C.Z = bOk ? Z : GroundZ(C.X, C.Y); }
				UDecalComponent* Dc = NewObject<UDecalComponent>(Visuals); Dc->SetupAttachment(Visuals->GetRootComponent()); Dc->SetDecalMaterial(PathMat);
				Dc->DecalSize = FVector(160.f, Wd * 0.75f, Seg * 0.5f + 90.f); Dc->SetFadeScreenSize(0.0005f); Dc->SortOrder = 1;
				Dc->RegisterComponent(); Dc->SetWorldLocationAndRotation(C, FRotator(-90.f, Yaw, 0.f)); // decal X down, its Z along the path
				VPathDecals.Add(Dc); VPathTribe.Add(t);
			}
			}
		}
		// the fence: wattle segments round the camp once it is a settled village, gaps where the trails go out
		TArray<FTransform>& FX = VFenceX.FindOrAdd(t); FX.Reset();
		if (NH >= GPTFenceHuts && VFenceISM)
		{
			const float SegL = 300.f * K; const int32 NS = FMath::Max(8, FMath::RoundToInt(2.f * PI * RF / SegL)); const float Step = 2.f * PI / NS;
			const float GapHalf = FMath::RadiansToDegrees((230.f * K) / RF); VFenceRing.Add(t, FVector4(Fc.X, Fc.Y, RF, GapHalf)); VFenceGap.Add(t, ExitYaw);
			for (int32 i = 0; i < NS; ++i)
			{
				const float A0 = i * Step, A1 = (i + 1) * Step, Am = (A0 + A1) * 0.5f;
				bool bGap = false; for (float E2 : ExitYaw) if (FMath::Abs(FMath::FindDeltaAngleDegrees(E2, FMath::RadiansToDegrees(Am))) < GapHalf + FMath::RadiansToDegrees(Step) * 0.5f) bGap = true;
				if (bGap) continue;
				const FVector P0 = Fc + FVector(FMath::Cos(A0), FMath::Sin(A0), 0.f) * RF, P1 = Fc + FVector(FMath::Cos(A1), FMath::Sin(A1), 0.f) * RF;
				FVector M = (P0 + P1) * 0.5f;
				float RD = 1e9f; if (RiverPts.Num()) { NearestRiver(M, &RD); if (RD < 350.f) continue; }
				bool bHit = false; for (const FVector4& H : Holes) if (FMath::Square(M.X - H.X) + FMath::Square(M.Y - H.Y) < FMath::Square(H.W + 120.f)) bHit = true; if (bHit) continue;
				bool b0 = false, b1 = false, bm = false; const float Z0 = TraceGround(P0.X, P0.Y, b0), Z1 = TraceGround(P1.X, P1.Y, b1), Zm = TraceGround(M.X, M.Y, bm);
				const float z0 = b0 ? Z0 : ZAt(P0.X, P0.Y), z1 = b1 ? Z1 : ZAt(P1.X, P1.Y); M.Z = (bm ? Zm : ZAt(M.X, M.Y)) - 4.f;
				const float Len = FVector::Dist2D(P0, P1); const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(z1 - z0, Len));
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P1.Y - P0.Y, P1.X - P0.X));
				FX.Add(FTransform(FRotator(Pitch, Yaw, 0.f), M, FVector(Len / 300.f, K, K)));
			}
		}
	}
	if (!bChanged) return;
	if (VFenceISM) { TArray<FTransform> All; for (auto& KV : VFenceX) All.Append(KV.Value); VFenceISM->ClearInstances(); if (All.Num()) VFenceISM->AddInstances(All, false, true); UE_LOG(LogTemp, Log, TEXT("[PTVillage] fences %d segments, paths %d decal pieces"), All.Num(), VPathDecals.Num()); }
	for (int32 m = 0; m < NG; ++m) if (VGrassISM.IsValidIndex(m) && VGrassISM[m])
	{
		TArray<FTransform> All; for (int32 t = 0; t < Tribes.Num() && t < 8; ++t) if (const TArray<FTransform>* X = VGrassX.Find(t * 32 + m)) All.Append(*X);
		VGrassISM[m]->ClearInstances(); if (All.Num()) VGrassISM[m]->AddInstances(All, false, true);
	}
	int32 N = 0; for (auto& KV : VGrassX) N += KV.Value.Num();
	UE_LOG(LogTemp, Log, TEXT("[PTGrass] village grass: %d clumps in total (%d new, %d ground misses)"), N, Total, Misses);
}

int32 GPTRitesOff = 0;
static FAutoConsoleVariableRef CVPTRitesOff(TEXT("pt.rites.off"), GPTRitesOff, TEXT("1 = no new rites start (test flag)"));
void UPTEcosystemSubsystem::S2StartRitual(int32 t, uint8 Kind, const FVector& P, float Hours, int32 Victim)
{
	if (GPTRitesOff) return;
	if (!TSoc.IsValidIndex(t) || HumanSpecies == INDEX_NONE) return;
	FPTTribeSoc& TS = TSoc[t];
	for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Ritual && Agents.IsValidIndex(i) && Agents[i].Tribe == t) Soc[i].Ritual = 0;
	TS.Ritual = Kind; TS.RitualPos = P; TS.RitualLeft = Hours; TS.RitualClock = 0.f; TS.RitualVictim = Victim; TS.bVictimDone = false;
	int32 N = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HumanSpecies || A.Tribe != t || !Soc.IsValidIndex(i) || !Soc[i].bInit || A.State == EPTCreatureState::Raid) continue;
		if (i == Victim) { if ((Kind == 9 || Kind == 2) && FamChild(i)) { TS.RitualVictim = INDEX_NONE; continue; } Soc[i].Ritual = Kind; continue; } // 19 Dec: adults only - a child is never a sacrifice victim
		if (A.bCaptive) continue;
		const bool bAdult = !FamChild(i); const EPTJob J = Soc[i].Job; // adults only for burial, healing, dark rites
		bool bIn = false;
		if (Kind == 1) bIn = bAdult && (J == EPTJob::Hunter || J == EPTJob::Shaman || i == TS.Chief || (Soc[i].Job == EPTJob::Apprentice && Soc[i].MentorJob == EPTJob::Hunter));
			else if (Kind == 2) bIn = !(Victim != INDEX_NONE && Religion[FMath::Clamp(t, 0, 3)] == 2) || (bAdult && !FamChild(i)); // 19 Dec: a dark sacrifice festival: adults only
		else if (Kind == 3) bIn = bAdult && (N < 12 || J == EPTJob::Shaman);
		else if (Kind == 4 || Kind == 5) bIn = FVector::Dist2D(A.Pos, P) < 6000.f; // S32 weddings and coming-of-age: everyone in camp
		else if (Kind == 6 || Kind == 8) bIn = bAdult && !FamChild(i) && (N < 14 || J == EPTJob::Shaman); // adults only
			else if (Kind == 9) bIn = false; // 19 Dec: the altar sacrifice picks its own adult cult ring (DarkStartSacrifice)
		else if (Kind == 7) bIn = bAdult && (J == EPTJob::Shaman || J == EPTJob::Healer || N < 6);
		if (!bIn) continue;
		Soc[i].Ritual = Kind; ++N;
		A.State = Kind == 2 && (i % 3) ? EPTCreatureState::Wander : EPTCreatureState::Work; A.StateTime = 0.f;
	}
	static const TCHAR* KN[] = { TEXT(""), TEXT("hunt blessing"), TEXT("festival"), TEXT("burial rite"), TEXT("wedding"), TEXT("coming-of-age"), TEXT("blood rite"), TEXT("healing rite"), TEXT("ancestor vigil") };
	const FString Sp = TS.Spirit.IsEmpty() ? FString(TEXT("the spirits")) : TS.Spirit;
	if (Kind == 1) SocLog(t, FString::Printf(TEXT("The shaman blesses the hunters before %s (%d gather)."), *Sp, N));
	else if (Kind == 2) SocLog(t, FString::Printf(TEXT("Festival for %s: drums and dancing around the fire (%d gather)."), *Sp, N));
	else if (Kind == 3) { const int32 G1 = Rng.RandRange(0, 5), G2 = (G1 + 1 + Rng.RandRange(0, 4)) % 6; const int32 RlB = Religion[FMath::Clamp(t, 0, 3)]; extern int32 GPTFaithDead; // 16 Dec: each faith treats its dead its own way
		if (GPTFaithDead && RlB == 1) SocLog(t, FString::Printf(TEXT("A pyre is raised for the dead. The body burns through the night, and the ashes are buried under a cairn with %s."), GS2Goods[G1]));
		else if (GPTFaithDead && RlB == 2) SocLog(t, S2SitePos(t, PTB_DarkAltar, FVector(1e9f)).X < 1e8f ? FString::Printf(TEXT("The dead is not buried. It is laid out before the altar of blood for the birds and beasts of %s; when the flesh is gone the skull will join the others."), *Sp) : FString(TEXT("The dead is not buried but left out on the open ground for the birds and beasts; the skull will be kept.")));
		else SocLog(t, FString::Printf(TEXT("A burial rite: the dead is laid in a mound with %s and %s."), GS2Goods[G1], GS2Goods[G2])); } // S32: two different grave goods
	if (Kind == 2 && Victim != INDEX_NONE && Soc.IsValidIndex(Victim)) SocLog(t, FString::Printf(TEXT("A captive, %s, is dragged to the fire as an offering to %s."), *Soc[Victim].Name, *Sp));
	UE_LOG(LogTemp, Log, TEXT("[PTS2] ritual %s tribe %d with %d"), KN[FMath::Min<int32>(Kind, 8)], t, N);
}

bool UPTEcosystemSubsystem::S2Rite(int32 t, uint8 Kind, int32 A, int32 B)
{
	if (!TSoc.IsValidIndex(t) || !Tribes.IsValidIndex(t) || TSoc[t].Ritual) return false;
	const FVector V = Tribes[t].Village;
	const FVector Fire = S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0)); const FVector Shrine = S2SitePos(t, PTB_Shrine, V + FVector(-300.f, -1100.f, 0));
	const FVector RG = S2SitePos(t, PTB_RitualGround, Shrine); // 16 Dec: night rites move to the ritual ground once there is one
	extern int32 GPTFaithDead; const int32 RlR = Religion[FMath::Clamp(t, 0, 3)];
	const FVector P = Kind == 6 ? S2AltarFire(t, RG) : Kind == 8 ? RG : (Kind == 7 && RlR == 2 && GPTFaithDead) ? S2AltarFire(t, Fire) : Fire; // 16 Dec: blood rites at the dark altar; a dark faith bleeds its sick there too
	const float Hours = Kind == 4 ? 2.f : Kind == 5 ? 1.2f : Kind == 6 ? 1.5f : Kind == 7 ? 1.f : 1.2f;
	S2StartRitual(t, Kind, P, Hours, A);
	FPTTribeSoc& TS = TSoc[t]; if (TS.Ritual != Kind) return false;
	TS.RitualB = B; if (Soc.IsValidIndex(B) && Agents.IsValidIndex(B)) { Soc[B].Ritual = Kind; Agents[B].State = EPTCreatureState::Work; }
	auto Nm = [&](int32 i) { return Soc.IsValidIndex(i) && Soc[i].bInit ? Soc[i].Name : FString(TEXT("someone")); };
	const FString Rel = PTReligionName((int32)Tribes[t].Tribe, Religion[FMath::Clamp(t, 0, 3)]);
	if (Kind == 4) SocLogAt(t, FString::Printf(TEXT("A wedding: %s and %s stand together at the fire before the %s."), *Nm(A), *Nm(B), *Rel), P, A);
	else if (Kind == 5) SocLogAt(t, FString::Printf(TEXT("Coming of age: %s is led to the fire to be marked as an adult."), *Nm(A)), P, A);
	else if (Kind == 6) SocLogAt(t, S2SitePos(t, PTB_DarkAltar, FVector(1e9f)).X < 1e8f ? FString::Printf(TEXT("Night falls. The %s gather before the altar of blood; the fire is fed and the drums begin."), *Rel) : FString::Printf(TEXT("Night falls and the %s gather at the shrine for the blood rite."), *Rel), P);
	else if (Kind == 7) SocLogAt(t, !GPTFaithDead || RlR == 0 ? FString::Printf(TEXT("The healers of the %s sing over %s at the fire."), *Rel, *Nm(A)) : RlR == 1 ? FString::Printf(TEXT("The healers of the %s smoke %s with burning herbs and drive the sickness out with drums."), *Rel, *Nm(A)) : FString::Printf(TEXT("The shaman of the %s cuts %s before the altar and lets the bad blood run into the fire, to buy back a life."), *Rel, *Nm(A)), P, A);
	else if (Kind == 8) SocLogAt(t, TEXT("The tribe gathers at the shrine to keep vigil for the ancestors."), P);
	return true;
}
// 16 Dec: what each person does in a rite (Gideon: "real ritual animations") - by rite and by their part in it.
// PTAct ids: 12 sit, 13 lie, 15 hug, 16 dance, 17 drum, 18 pray, 19 heal, 24 hurt (bound captive), 33 mourn, 34 call the spirits, 35 ochre marking, 36 clap, 37 kneel bowed, 38 stamp dance
int32 UPTEcosystemSubsystem::RitualAction(int32 I)
{
	if (Soc.IsValidIndex(I) && Soc[I].Ritual == 9) return DarkSacAction(I); // 19 Dec: animated altar sacrifice phases
	if (!Soc.IsValidIndex(I) || !Agents.IsValidIndex(I) || !Soc[I].Ritual) return 0;
	const FPTAgent& A = Agents[I]; if (!TSoc.IsValidIndex(A.Tribe)) return 0; const FPTTribeSoc& TS = TSoc[A.Tribe];
	if (Soc[I].Ritual != TS.Ritual) return 0;
	const bool bMoving = A.Speed > 25.f, bShaman = Soc[I].Job == EPTJob::Shaman, bVic = I == TS.RitualVictim, bB = I == TS.RitualB;
	const bool bNear = FVector::DistSquared2D(A.Pos, A.Target) < 220.f * 220.f;
	const int32 V = (I * 7) % 5;
	if (bMoving && FVector::DistSquared2D(A.Pos, TS.RitualPos) > 1100.f * 1100.f) return 0; // still walking there: walk, don't dance across the camp
	switch (TS.Ritual)
	{
	case 2: // festival: dancers circle the fire, the ring drums and claps; a captive kneels bound
		if (bVic) return bMoving ? 0 : 37; // the captive kneels bound, head bowed
		if (bShaman && Agents.IsValidIndex(TS.RitualVictim) && !TS.bVictimDone && TS.RitualLeft < 1.8f) return bMoving ? 0 : 22; // 16 Dec: the dark faith's sacrifice - the shaman stands over the captive with the spear
		if (bShaman && Agents.IsValidIndex(TS.RitualVictim) && !TS.bVictimDone) return bMoving ? 0 : 34; // calling the spirit over the captive
		if (bShaman || (I % 3) == 0) return bMoving ? 0 : (bShaman || V < 3 ? 17 : 36);
		return (I & 1) ? 38 : 16;
	case 4: case 5: // wedding / coming of age: the ring dances, those standing clap
		if (TS.Ritual == 4 && (bVic || bB)) return bMoving ? 0 : 15;
		if (TS.Ritual == 5 && bVic) return bMoving ? 0 : 37;
		if (bShaman && TS.Ritual == 5) return bMoving ? 0 : 35;
		if (A.State == EPTCreatureState::Wander) return (I & 1) ? 16 : 38;
		return bMoving ? 0 : 36;
	}
	if (bMoving || !bNear) return 0; // walking there
	switch (TS.Ritual)
	{
	case 1: return bShaman ? 34 : (A.Role == 1 || Soc[I].Job == EPTJob::Hunter) ? 37 : 18; // hunt blessing: the shaman calls the spirits, the hunters kneel
	case 3: return bShaman ? 34 : (V < 3 ? 33 : 18); // burial: mourning at the grave
	case 6: return bShaman ? 34 : (V < 2 ? 17 : 18); // blood rite: a tight ring praying, drums in the dark
	case 7: return bVic ? 13 : bShaman || Soc[I].Job == EPTJob::Healer ? 19 : (V < 2 ? 17 : 18); // healing rite: the sick lies down, healers tend, the rest sing and drum
	case 8: return bShaman ? 17 : (V < 3 ? 12 : (V == 3 ? 18 : 34)); // ancestor vigil: sitting, praying, names called to the sky
	default: return 0;
	}
}
int32 GPTFaithDead = 1; static FAutoConsoleVariableRef CVFaithDead(TEXT("pt.faith.dead"), GPTFaithDead, TEXT("each faith treats its dead and sick its own way (good: mound burial; neutral: pyre; dark: exposure at the altar, bleeding)"));
TArray<FVector4> GPTPyres; // burning pyres: position + world time they burn out
void UPTEcosystemSubsystem::S2OnBurial(int32 Tribe, const FVector& G)
{
	if (!TSoc.IsValidIndex(Tribe)) return;
	TSoc[Tribe].HonoredDead++;
	const bool bHasBurial = S2SitePos(Tribe, PTB_Burial, FVector(1e9f)).X < 1e8f;
	TSoc[Tribe].Morale = FMath::Min(100.f, TSoc[Tribe].Morale + (bHasBurial ? 10.f : 4.f));
	if (TSoc[Tribe].Ritual) return;
	S2StartRitual(Tribe, 3, G, 1.5f);
	TSoc[Tribe].Faith = FMath::Min(100.f, TSoc[Tribe].Faith + 6.f);
}

bool UPTEcosystemSubsystem::S2Work(int32 I, float Hour)
{
	if (!Soc.IsValidIndex(I) || !Soc[I].bInit || !Agents.IsValidIndex(I)) return false;
	FPTAgent& A = Agents[I]; FPTSoc& S = Soc[I];
	if (!TSoc.IsValidIndex(A.Tribe) || !Tribes.IsValidIndex(A.Tribe)) return false;
	const FVector V = Tribes[A.Tribe].Village;
	if (S.Ritual) { if (TSoc[A.Tribe].Ritual == S.Ritual) return true; S.Ritual = 0; }
	if (A.bCaptive) return false;
	// the injured rest at the healer hut
	if (S.Injury > 0)
	{
		const FVector HH = S2SitePos(A.Tribe, PTB_Healer, V + FVector(500.f, 650.f, 0));
		A.State = FVector::Dist2D(A.Pos, HH) < 450.f ? EPTCreatureState::Rest : EPTCreatureState::Wander;
		A.Target = HH + FVector(FMath::Cos(I * 1.7f), FMath::Sin(I * 1.7f), 0) * 260.f; return true;
	}
	if (S.Job == EPTJob::Healer && !HutCrew.Contains(I))
	{
		bool bHasHut = false; for (const FPTSite& Si : Sites) if (Si.Tribe == A.Tribe && Si.Type == PTB_Healer && Si.bDone) bHasHut = true;
		bool bPatient = false; for (int32 k = 0; k < Soc.Num() && !bPatient; ++k) if (Soc[k].Injury > 0 && Agents.IsValidIndex(k) && Agents[k].bAlive && Agents[k].Tribe == A.Tribe) bPatient = true;
		if ((Hour >= 6.f && Hour < 9.5f && TSoc[A.Tribe].Herbs < 30.f) || (!bHasHut && !bPatient)) // no healer hut yet: the healer works at the herb patch
		{ // gather herbs at the camp's herb patch (kneeling at a real plant)
			const int32 Hb = NearestPlant(HerbPos, HerbTribe, A.Tribe, A.Pos, I);
			const float Ang = I * 2.3f; A.State = EPTCreatureState::Work;
			A.Target = Hb != INDEX_NONE ? HerbPos[Hb] + (V - HerbPos[Hb]).GetSafeNormal2D() * 55.f : V + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 3200.f; return true;
		}
		int32 Pat = INDEX_NONE;
		for (int32 k = 0; k < Soc.Num() && Pat == INDEX_NONE; ++k) if (Soc[k].Injury > 0 && Agents.IsValidIndex(k) && Agents[k].bAlive && Agents[k].Tribe == A.Tribe) Pat = k;
		const FVector HH = S2SitePos(A.Tribe, PTB_Healer, V + FVector(500.f, 650.f, 0));
		A.State = EPTCreatureState::Work; A.Target = Pat != INDEX_NONE ? Agents[Pat].Target + FVector(110.f, 60.f, 0) : HH + FVector(-200.f, 150.f, 0); return true;
	}
	const bool bFreshHand = FreshNeedsHands(A.Tribe) && A.AgeDays >= Species[A.Species]->MaturityDays * 0.6f &&!(A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.9f) && (I % 3) != 0 && !BabyMothers.Contains(I) || HutCrew.Contains(I); // fresh start: most adults help raise the first huts and the fire (the hut crew always)
	if (bFreshHand || S.Job == EPTJob::Builder || (S.Job == EPTJob::Apprentice && S.MentorJob == EPTJob::Builder))
	{
		int32 Best = INDEX_NONE; float BD = 1e12f;
		for (int32 k = 0; k < Sites.Num(); ++k) if (Sites[k].Tribe == A.Tribe && !Sites[k].bDone) { const float D = FVector::DistSquared2D(Sites[k].Pos, A.Pos); if (D < BD) { BD = D; Best = k; } }
		bool bFireCrew = false; // the hearth comes first: the odd half of the hands, and always at least one, lay the fire pit
		if (Best != INDEX_NONE && Sites[Best].Type == PTB_FirePit)
		{
			bFireCrew = (I % 2) == 1 || S.Site == Best;
			if (!bFireCrew) { bool bAny = false; for (int32 k = 0; k < Soc.Num() && !bAny; ++k) if (k != I && Soc[k].Site == Best && Agents.IsValidIndex(k) && Agents[k].bAlive) bAny = true; bFireCrew = !bAny; }
		}
		const bool bHutFirst = GPTStartFresh && TSoc.IsValidIndex(A.Tribe) && TSoc[A.Tribe].bHutPaid && (Best == INDEX_NONE || !bFireCrew);
		if (bHutFirst) // fresh start: work on the hut being raised (around its frame)
		{
			float HA = 0.f, HSz = 1.3f; const FVector Hc = HutSpot(A.Tribe, TSoc[A.Tribe].Huts, &HA, &HSz);
			const FVector Ring = Hc + FVector(FMath::Cos(I * 1.3f), FMath::Sin(I * 1.3f), 0) * (265.f * HSz * 1.35f + 70.f); // just outside the frame (bowing workers no longer lean into the poles)
			FPTTribeSoc& TS = TSoc[A.Tribe]; const ETribe Tr = Tribes[A.Tribe].Tribe; S.Site = INDEX_NONE;
			// staged building: the materials are carried from the stores to the hut, a load at a time, and dropped on its pile
			if (FPTFetch* F = HutFetch.Find(I))
			{
				if (F->Amt > 0)
				{
					if (FVector::Dist2D(A.Pos, Hc) < 265.f * HSz * 1.35f + 260.f)
					{
						(F->Res == EResourceType::Poles ? TS.HutPoles : F->Res == EResourceType::Grass ? TS.HutGrass : TS.HutHides) += F->Amt; ++StatHauled;
						S2Sound(TEXT("drop"), A.Pos, 0.6f); HutFetch.Remove(I); TS.HutStep = -1; // the pile changes: redraw
					}
					else { A.State = EPTCreatureState::Work; A.Target = Ring; return true; }
				}
				else
				{
					const FVector SP = StorePos(A.Tribe, StoreKindOf(F->Res));
					if (FVector::Dist2D(A.Pos, SP) < 230.f)
					{
						const EResourceType FR = F->Res; HutFetch.Remove(I); // (this carrier's own trip must not count as already on its way)
						EResourceType R2 = FR; int32 Left = 0; const bool bNeed = HutNeed(A.Tribe, R2, Left) && R2 == FR;
						const int32 Take = bNeed && Res ? FMath::Min3(Left, FR == EResourceType::Hides ? 2 : 3, Res->GetAmount(Tr, FR)) : 0;
						if (Take > 0 && Res->RemoveResource(Tr, FR, Take)) { FPTFetch NF; NF.Res = FR; NF.Amt = Take; HutFetch.Add(I, NF); A.State = EPTCreatureState::Work; A.Target = Ring; return true; }
					}
					else { A.State = EPTCreatureState::Work; A.Target = FreeSpot(SP + FVector(FMath::Cos(I * 2.1f), FMath::Sin(I * 2.1f), 0) * 110.f); return true; }
				}
			}
			{ // go for a load while the hut still lacks material (up to 4 carriers at once; the rest build with what is there)
				EResourceType NR = EResourceType::Poles; int32 Left = 0; int32 NHaul = 0;
				for (const auto& KV : HutFetch) if (Agents.IsValidIndex(KV.Key) && Agents[KV.Key].Tribe == A.Tribe) ++NHaul;
				const bool bStarved = HutAllowed(A.Tribe) <= TS.HutProg + 0.02f; // nothing left to build with: everyone fetches
				if ((NHaul < 4 || bStarved) && ((I % 2) == 0 || bStarved || NHaul == 0) && HutNeed(A.Tribe, NR, Left) && Res && Res->GetAmount(Tr, NR) > 0)
				{
					FPTFetch F; F.Res = NR; F.Amt = 0; HutFetch.Add(I, F);
					A.State = EPTCreatureState::Work; A.Target = StorePos(A.Tribe, StoreKindOf(NR)); return true;
				}
			}
			A.State = EPTCreatureState::Work; A.Target = Ring; return true;
		}
		if (Best != INDEX_NONE)
		{
			const FVector SiteP = Sites[Best].Pos + FVector(FMath::Cos(I * 1.3f), FMath::Sin(I * 1.3f), 0) * 260.f;
			// storage: materials come from the store piles. A builder with a load walks it to the site; part of the crew hauls while the site still lacks material.
			if (FPTFetch* F = Fetch.Find(I))
			{
				if (!Sites.IsValidIndex(F->Site) || Sites[F->Site].bDone) { if (F->Amt > 0 && Res) Res->AddResource(Tribes[A.Tribe].Tribe, F->Res, F->Amt); Fetch.Remove(I); }
				else if (F->Amt > 0)
				{
					if (FVector::Dist2D(A.Pos, Sites[F->Site].Pos) < 420.f) { Sites[F->Site].Got += F->Amt; Sites[F->Site].bWaiting = false; ++StatHauled; S2Sound(TEXT("drop"), A.Pos, 0.6f); Fetch.Remove(I); }
					else { A.State = EPTCreatureState::Work; A.Target = FreeSpot(Sites[F->Site].Pos + FVector(FMath::Cos(I * 1.3f), FMath::Sin(I * 1.3f), 0) * 260.f); S.Site = F->Site; return true; }
				}
				else
				{ // on the way to the store
					const FVector SP = StorePos(A.Tribe, StoreKindOf(F->Res));
					if (FVector::Dist2D(A.Pos, SP) < 230.f)
					{
						EResourceType R2 = F->Res; int32 Left = 0; const bool bNeed = SiteNeed(F->Site, R2, Left) && R2 == F->Res;
						const int32 Take = bNeed && Res ? FMath::Min3(Left, F->Res == EResourceType::Stone ? 2 : 4, Res->GetAmount(Tribes[A.Tribe].Tribe, F->Res)) : 0;
						if (Take > 0 && Res->RemoveResource(Tribes[A.Tribe].Tribe, F->Res, Take)) { F->Amt = Take; A.State = EPTCreatureState::Work; A.Target = FreeSpot(Sites[F->Site].Pos + FVector(FMath::Cos(I * 1.3f), FMath::Sin(I * 1.3f), 0) * 260.f); S.Site = F->Site; return true; }
						Fetch.Remove(I);
					}
					else { A.State = EPTCreatureState::Work; A.Target = FreeSpot(SP + FVector(FMath::Cos(I * 2.1f), FMath::Sin(I * 2.1f), 0) * 110.f); S.Site = F->Site; return true; }
				}
			}
			EResourceType NR = EResourceType::Wood; int32 Left = 0;
			bool bOtherHauls = false; for (const auto& KV : Fetch) if (KV.Key != I && KV.Value.Site == Best) { bOtherHauls = true; break; }
			if (((I % 2) == 0 || !bOtherHauls) && SiteNeed(Best, NR, Left) && Res && Res->GetAmount(Tribes[A.Tribe].Tribe, NR) > 0)
			{
				FPTFetch F; F.Site = Best; F.Res = NR; F.Amt = 0; Fetch.Add(I, F);
				A.State = EPTCreatureState::Work; A.Target = StorePos(A.Tribe, StoreKindOf(NR)); S.Site = Best; return true;
			}
			A.State = EPTCreatureState::Work; A.Target = SiteP; S.Site = Best; return true;
		}
		S.Site = INDEX_NONE;
	}
	return false;
}

void UPTEcosystemSubsystem::S2Tick(float Dt)
{
	VGrassT += Dt; if (VGrassT > 4.f) { VGrassT = 0.f; PlaceVillageGrass(); } // step 4: village grass follows new huts / sites
	if (!bSocInit || HumanSpecies == INDEX_NONE) return;
	S2Init(); if (!bS2Init) return;
	if (TSoc.Num() < Tribes.Num()) return;
	S2VoiceCd -= Dt; S2BuiltStores(Dt); FaceWork(Dt);
	if (!bOldBuilt && bTreeObs && !GPTStartFresh) { bOldBuilt = true; for (int32 t = 0; t < Tribes.Num(); ++t) S2AutoBuild(t, true); RebuildObstacles(); } // established camps already have their workshop, story circle, burial and ritual grounds
	const float Hour = Time ? Time->GetTimeOfDay() : 12.f;
	float GH = Hour - S2LastHour; if (GH < 0.f) GH += 24.f; if (GH > 2.f) GH = 0.f; S2LastHour = Hour;
	const int32 Day = Time ? Time->GetDayIndex() : 0;
	WindDir = FRotator(0, Day * 47.f + Hour * 6.f, 0).Vector();
	const UPTSpeciesData* HD = Species[HumanSpecies];
	// --- Milestone W: live sick count & stamina drain on sick adults
	for (int32 t = 0; t < TSoc.Num(); ++t) TSoc[t].SickCount = 0;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		if (!Agents[i].bAlive || !Soc[i].bInit || Soc[i].Injury == 0) continue;
		if (FamChild(i)) { Soc[i].Injury = 0; Soc[i].InjuryDays = 0.f; continue; }
		if (TSoc.IsValidIndex(Agents[i].Tribe)) TSoc[Agents[i].Tribe].SickCount++;
		Agents[i].Energy = FMath::Max(8.f, Agents[i].Energy - Dt * 0.65f);
	}
	// --- ghost for placement (green = valid, red = blocked)
	static TWeakObjectPtr<UStaticMeshComponent> GPTBlockedGhost;
	if (Ghost)
	{
		S2GhostParts(); // 16 Dec: the new buildings show their whole layout as the ghost
		if (PlaceType >= 0 && BuildISM[PlaceType] && !S2IsComposite(PlaceType))
		{
			Ghost->SetStaticMesh(BuildISM[PlaceType]->GetStaticMesh());
			const bool bOk = IsPlacementValid(UITribe, PlaceType, GhostPos, nullptr);
			UMaterialInterface* GM = S2Mat(bOk ? TEXT("/Game/PrimalTribes/S2/MI_Herb.MI_Herb") : TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat"));
			for (int32 s = 0; s < Ghost->GetNumMaterials(); ++s) Ghost->SetMaterial(s, GM);
			FVector P = GhostPos; P.Z = GroundZ(P.X, P.Y);
			Ghost->SetWorldLocationAndRotation(P, FRotator(0, GhostYaw, 0)); Ghost->SetWorldScale3D(FVector((PlaceType == PTB_Healer ? 0.9f : PlaceType == PTB_Hut ? 1.3f : 1.f) * TribeBuildScale(UITribe))); // same size the finished building gets (S2RebuildSites)
			Ghost->SetVisibility(true);
			if (bPlacementDemoDual && Visuals)
			{
				if (!GPTBlockedGhost.IsValid() || GPTBlockedGhost->GetOwner() != Visuals)
				{
					UStaticMeshComponent* BG = NewObject<UStaticMeshComponent>(Visuals);
					BG->SetupAttachment(Visuals->GetRootComponent()); BG->SetCollisionEnabled(ECollisionEnabled::NoCollision); BG->SetMobility(EComponentMobility::Movable); BG->RegisterComponent();
					GPTBlockedGhost = BG;
				}
				if (UStaticMeshComponent* BG = GPTBlockedGhost.Get())
				{
					BG->SetStaticMesh(BuildISM[PlaceType]->GetStaticMesh());
					UMaterialInterface* RM = S2Mat(TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat"));
					for (int32 s = 0; s < BG->GetNumMaterials(); ++s) BG->SetMaterial(s, RM);
					FVector BP = BlockedGhostPos; BP.Z = GroundZ(BP.X, BP.Y);
					BG->SetWorldLocationAndRotation(BP, FRotator(0, GhostYaw + 25.f, 0)); BG->SetWorldScale3D(FVector((PlaceType == PTB_Healer ? 0.9f : PlaceType == PTB_Hut ? 1.3f : 1.f) * TribeBuildScale(UITribe)));
					BG->SetVisibility(true);
				}
			}
			else if (GPTBlockedGhost.IsValid()) GPTBlockedGhost->SetVisibility(false);
		}
		else { Ghost->SetVisibility(false); if (GPTBlockedGhost.IsValid()) GPTBlockedGhost->SetVisibility(false); }
	}
	// --- rituals
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t]; const FVector V = Tribes[t].Village;
		const FVector Fire = S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0)); const FVector Shrine = S2SitePos(t, PTB_Shrine, V + FVector(-300.f, -1100.f, 0));
		if (!TS.Ritual)
		{
			const int32 Rl = Religion[FMath::Clamp(t, 0, 3)];
			if (!bReligionInit && t == Tribes.Num() - 1) // S32 living world: AI tribes choose their own faith (the player's tribe keeps what the player chose)
			{
				bReligionInit = true;
				for (int32 q = 0; q < Tribes.Num() && q < 4; ++q) if (q != UITribe) { const ETribe Tq = Tribes[q].Tribe; const float r = Rng.FRand(); Religion[q] = FMath::Min(2, (int32)(r * 3.f)); /* Gideon: the other tribes get a random one of the good, the bad and the ugly */ SocLog(q, FString::Printf(TEXT("The tribe follows the %s."), PTReligionName((int32)Tq, Religion[q]))); UE_LOG(LogTemp, Log, TEXT("[PTFaith] tribe %d chose religion %d"), q, Religion[q]); }
			}
			if (Hour >= 5.5f && Hour < 6.2f && TS.LastBlessDay != Day) { TS.LastBlessDay = Day; S2StartRitual(t, 1, Shrine, 0.9f); }
			else if (Rl == 2 && Hour >= 22.f && Hour < 22.6f && TS.LastDarkDay != Day && (Day % 3) == (t % 3)) { TS.LastDarkDay = Day; S2Rite(t, 6, INDEX_NONE); } // dark faith: blood rite at night
			else if (Rl == 0 && Hour >= 10.f && Hour < 10.6f && TS.LastHealDay != Day) { TS.LastHealDay = Day; int32 Sick = INDEX_NONE; for (int32 i = 0; i < Agents.Num() && Sick == INDEX_NONE; ++i) if (Agents[i].bAlive && Agents[i].Tribe == t && Soc.IsValidIndex(i) && Soc[i].bInit && (Soc[i].Injury || Agents[i].Wounds > 25.f)) Sick = i; if (Sick != INDEX_NONE) S2Rite(t, 7, Sick); } // good faith: healing rite
			else if (Rl == 1 && Hour >= 17.f && Hour < 17.6f && TS.LastAncDay != Day && (Day % 5) == (t % 5)) { TS.LastAncDay = Day; S2Rite(t, 8, INDEX_NONE); } // neutral: ancestor vigil
			else if (Hour >= 12.f && Hour < 12.6f && HumanSpecies != INDEX_NONE) // coming of age: a youth who has just grown up
			{
				const float Mat = Species[HumanSpecies]->MaturityDays;
				for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Tribe == t && Agents[i].Species == HumanSpecies && !Agents[i].bCaptive && Agents[i].AgeDays >= Mat && Agents[i].AgeDays < Mat + 30.f && Soc.IsValidIndex(i) && Soc[i].bInit && !ComeOfAge.Contains(i)) { ComeOfAge.Add(i); S2Rite(t, 5, i); break; }
			}
			else if (Hour >= 18.f && Hour < 18.6f && TS.LastFestDay != Day && (Day % 4) == (t % 4))
			{
				TS.LastFestDay = Day; int32 Vic = INDEX_NONE;
				const ETribe Tr = Tribes[t].Tribe;
				if (bAllowRitualKilling && (Religion[FMath::Clamp(t, 0, 3)] == 2 || (Religion[FMath::Clamp(t, 0, 3)] == 1 && (Tr == ETribe::Denisovan || Tr == ETribe::Neanderthal)))) // S32: dark faiths sacrifice; good faiths forbid it
					for (int32 i = 0; i < Agents.Num() && Vic == INDEX_NONE; ++i) if (Agents[i].bAlive && Agents[i].bCaptive && Agents[i].Tribe == t && Soc.IsValidIndex(i) && Soc[i].bInit && !FamChild(i)) Vic = i; // adults only
				if (Vic != INDEX_NONE && Religion[FMath::Clamp(t, 0, 3)] == 2 && S2SitePos(t, PTB_DarkAltar, FVector(1e9f)).X < 1e8f) { FString DOut; DarkStartSacrifice(t, Vic, false, DOut); } // 19 Dec: dark faith: animated three-phase sacrifice on the altar
				else S2StartRitual(t, 2, Vic != INDEX_NONE ? S2AltarFire(t, S2SitePos(t, PTB_RitualGround, Fire)) : S2SitePos(t, PTB_RitualGround, Fire), 2.5f, Vic); // festivals at the ritual ground once built; a sacrifice at the dark altar
			}
			continue;
		}
		TS.RitualLeft -= GH; TS.RitualClock += Dt;
		const FVector C = TS.RitualPos;
		int32 k = 0;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Soc.IsValidIndex(i) || Soc[i].Ritual != TS.Ritual || !Agents[i].bAlive || Agents[i].Tribe != t) continue;
			FPTAgent& A = Agents[i]; ++k;
			const bool bShaman = Soc[i].Job == EPTJob::Shaman;
			FVector T;
			if (i == TS.RitualVictim) { T = C + (TS.Ritual == 2 ? FVector(60.f, 190.f, 0) : FVector(70.f, 210.f, 0)); A.State = EPTCreatureState::Work; } // S32: rites other than the sacrifice keep their centre people beside the fire, not in it
			else if (i == TS.RitualB) { T = C + FVector(-70.f, 210.f, 0); A.State = EPTCreatureState::Work; } // S32: the second at the centre (bride / groom)
			else if (TS.Ritual == 4 || TS.Ritual == 5) { const float a = i * 0.61f + TS.RitualClock * 0.2f * ((i & 1) ? 1.f : -1.f); T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * ((i & 1) ? 300.f : 420.f); A.State = (i % 3) ? EPTCreatureState::Wander : EPTCreatureState::Work; } // S32: dancing round the couple / the youth
			else if (TS.Ritual == 6) { const float a = i * 0.9f + TS.RitualClock * 0.05f; T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * (bShaman ? 90.f : 240.f); A.State = EPTCreatureState::Work; } // S32: the blood rite, a tight ring in the dark
			else if (TS.Ritual == 2)
			{
				if (bShaman || (i % 3) == 0) { const float a = i * 0.77f; T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * 900.f; A.State = EPTCreatureState::Work; } // drummers / watchers
				else { const float a = i * 0.61f + TS.RitualClock * 0.16f * ((i & 1) ? 1.f : -1.f); T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * ((i & 1) ? 450.f : 640.f); A.State = EPTCreatureState::Wander; } // dancers circle the fire
			}
			else
			{
				const float R = bShaman ? 120.f : TS.Ritual == 3 ? 330.f : 380.f; const float a = i * 0.9f;
				T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * R; A.State = EPTCreatureState::Work;
				if (TS.Ritual == 3 && Rng.FRand() < Dt * 0.08f) S2Voice(i, TEXT("grief"));
			}
			if (TS.Ritual == 7 && bShaman && i != TS.RitualVictim) T = C + FVector(70.f, 110.f, 0.f); // the healer kneels beside the patient
			if (TS.Ritual == 2 && bShaman && Agents.IsValidIndex(TS.RitualVictim) && !TS.bVictimDone) T = C + FVector(60.f, 95.f, 0.f); // the shaman stands over the kneeling captive (between the fire and the captive)
			{ const FVector Alt = S2SitePos(t, PTB_DarkAltar, FVector(1e9f)); if (Alt.X < 1e8f && FVector::DistSquared2D(Alt, C) < 600.f * 600.f && (TS.Ritual == 2 || TS.Ritual == 6)) { const FVector Dir = (Alt - C).GetSafeNormal2D(), Pp(-Dir.Y, Dir.X, 0.f); // at the dark altar: the captive kneels between the fire and the altar stone, the shaman beside them; the ring stands round the fire
				if (i == TS.RitualVictim) T = C + Dir * 160.f; else if (bShaman) T = C + Dir * 150.f + Pp * 110.f; else if (TS.Ritual == 2 && (bShaman || (i % 3) == 0)) { const float a = i * 0.77f; T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * 520.f; } } }
			if (TS.Ritual == 9) { FVector DP; float FY = 0.f; if (DarkSacStage(i, DP, FY)) T = DP; } // 19 Dec: altar sacrifice staging
			A.Target = T; A.StateTime = 0.f;
			if (A.Speed < 15.f && FVector::DistSquared2D(A.Pos, T) < 160.f * 160.f) // 16 Dec: arrived - face the heart of the rite (the couple, the youth, the patient, the grave, the fire)
			{
				const FVector Focus = (i != TS.RitualVictim && Agents.IsValidIndex(TS.RitualVictim) && (TS.Ritual != 2 || bShaman)) ? Agents[TS.RitualVictim].Pos : (i == TS.RitualVictim && Agents.IsValidIndex(TS.RitualB)) ? Agents[TS.RitualB].Pos : C;
				if (FVector::DistSquared2D(Focus, A.Pos) > 400.f) A.Yaw = FMath::FixedTurn(A.Yaw, (Focus - A.Pos).Rotation().Yaw, 200.f * Dt);
			}
		}
		if (TS.Ritual == 2 && TS.RitualVictim != INDEX_NONE && !TS.bVictimDone && TS.RitualLeft < 1.3f && Agents.IsValidIndex(TS.RitualVictim))
		{
			TS.bVictimDone = true; const int32 Vic = TS.RitualVictim;
			if (Agents[Vic].bAlive)
			{
				int32 Sh = INDEX_NONE; for (int32 i = 0; i < Soc.Num() && Sh == INDEX_NONE; ++i) if (Agents.IsValidIndex(i) && Agents[i].bAlive && Agents[i].Tribe == t && Soc[i].Job == EPTJob::Shaman) Sh = i;
				SocLog(t, FString::Printf(TEXT("%s is sacrificed to %s. The fire hisses with blood."), *Soc[Vic].Name, *TS.Spirit));
				S2Sound(TEXT("pain_m"), Agents[Vic].Pos, 1.f); S2Sound(TEXT("hit0"), Agents[Vic].Pos, 1.f);
				const FVector VP = Agents[Vic].Pos;
				Tribes[t].Executions++; KillAgent(Vic, true, Sh);
				TS.Faith = FMath::Min(100.f, TS.Faith + 15.f);
				PTDarkBlood(GetWorld(), Visuals, VP, S2SitePos(t, PTB_DarkAltar, FVector(1e9f)), true); // 17 Dec: blood on the ground and the altar stone, and a skull for the altar
			}
		}
		if (TS.RitualLeft <= 0.f || k == 0)
		{
			if (TS.Ritual == 2) { TS.Faith = FMath::Min(100.f, TS.Faith + 12.f); SocLog(t, TEXT("The festival ends; spirits are high.")); }
			if (TS.Ritual == 1) TS.Faith = FMath::Min(100.f, TS.Faith + 4.f);
			{ // S32 rites by religion: what each one leaves behind
				const FString Rel = PTReligionName((int32)Tribes[t].Tribe, Religion[FMath::Clamp(t, 0, 3)]);
				auto Nm = [&](int32 i) { return Soc.IsValidIndex(i) && Soc[i].bInit ? Soc[i].Name : FString(TEXT("someone")); };
				auto Lift = [&](float M) { for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Ritual == TS.Ritual && Agents.IsValidIndex(i) && Agents[i].Tribe == t) Soc[i].Morale = FMath::Clamp(Soc[i].Morale + M, 0.f, 100.f); };
				if (TS.Ritual == 4) { TS.Faith = FMath::Min(100.f, TS.Faith + 6.f); Lift(8.f); SocLogAt(t, FString::Printf(TEXT("%s and %s are joined before the %s. The camp feasts late into the night."), *Nm(TS.RitualVictim), *Nm(TS.RitualB), *Rel), TS.RitualPos, TS.RitualVictim); SocStory(TS.RitualVictim, FString::Printf(TEXT("Wed %s."), *Nm(TS.RitualB))); SocStory(TS.RitualB, FString::Printf(TEXT("Wed %s."), *Nm(TS.RitualVictim))); }
				if (TS.Ritual == 5) { TS.Faith = FMath::Min(100.f, TS.Faith + 4.f); Lift(5.f); SocLogAt(t, FString::Printf(TEXT("%s is marked with ochre and counted among the adults."), *Nm(TS.RitualVictim)), TS.RitualPos, TS.RitualVictim); SocStory(TS.RitualVictim, TEXT("Came of age before the whole tribe.")); }
				if (TS.Ritual == 6) { TS.Faith = FMath::Min(100.f, TS.Faith + 10.f); for (int32 i = 0; i < Soc.Num(); ++i) if (Agents.IsValidIndex(i) && Agents[i].bAlive && Agents[i].Tribe == t && Soc[i].bInit) Soc[i].Morale = FMath::Clamp(Soc[i].Morale - 3.f, 0.f, 100.f); SocLogAt(t, FString::Printf(TEXT("The blood rite of the %s ends at dawn. The camp is quiet and afraid."), *Rel), TS.RitualPos); }
				if (TS.Ritual == 7 && Agents.IsValidIndex(TS.RitualVictim)) { FPTAgent& VA = Agents[TS.RitualVictim]; if (VA.bAlive) { VA.Wounds = FMath::Max(0.f, VA.Wounds - 35.f); VA.Health = FMath::Min(Species[VA.Species]->MaxHealth, VA.Health + 30.f); if (Soc.IsValidIndex(TS.RitualVictim)) Soc[TS.RitualVictim].Injury = 0; } TS.Faith = FMath::Min(100.f, TS.Faith + 5.f); SocLogAt(t, FString::Printf(TEXT("The healing rite for %s ends: herbs, smoke and song. The wounds are closing."), *Nm(TS.RitualVictim)), TS.RitualPos, TS.RitualVictim); }
				if (TS.Ritual == 8) { TS.Faith = FMath::Min(100.f, TS.Faith + 6.f); Lift(3.f); SocLogAt(t, TEXT("The tribe keeps vigil for the ancestors; their names are spoken one by one."), TS.RitualPos); }
			}
			for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Ritual && Agents.IsValidIndex(i) && Agents[i].Tribe == t) { Soc[i].Ritual = 0; Agents[i].State = EPTCreatureState::Wander; }
			TS.Ritual = 0; TS.RitualVictim = INDEX_NONE; TS.RitualB = INDEX_NONE;
		}
	}
	// 17 Dec: dark rites look dark. While a dark faith holds a blood rite or a sacrifice: the fire burns blood red and pulses with the drums,
	// and when the camera is near, the world goes dim, cold and red at the edges. Each blood rite leaves more blood on the altar stone.
	if (GPTDarkFX)
	{
		float Best = 0.f; const APlayerController* PC = GetWorld()->GetFirstPlayerController(); const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		for (int32 t = 0; t < 4; ++t)
		{
			const bool bDark = TSoc.IsValidIndex(t) && Religion[t] == 2 && (TSoc[t].Ritual == 6 || TSoc[t].Ritual == 9 || (TSoc[t].Ritual == 2 && TSoc[t].RitualVictim != INDEX_NONE));
			UPointLightComponent* L = GPTDarkL[t].Get();
			if (bDark && !L && Visuals) { L = NewObject<UPointLightComponent>(Visuals); L->SetupAttachment(Visuals->GetRootComponent()); L->SetMobility(EComponentMobility::Movable); L->SetIntensityUnits(ELightUnits::Candelas); L->SetLightColor(FLinearColor(1.f, 0.07f, 0.02f)); L->SetAttenuationRadius(1700.f); L->SetCastShadows(true); L->SetSourceRadius(40.f); L->RegisterComponent(); GPTDarkL[t] = L; }
			if (L) L->SetVisibility(bDark);
			if (!bDark) { GPTDarkWasOn[t] = false; continue; }
			const FPTTribeSoc& TS = TSoc[t]; const float Ck = TS.RitualClock;
			const float Beat = FMath::Pow(FMath::Abs(FMath::Sin(Ck * 3.1f)), 6.f); // the drum beat
			L->SetWorldLocation(TS.RitualPos + FVector(0.f, 0.f, 110.f + 15.f * FMath::Sin(Ck * 11.f)));
			extern float PTDarkSurgeOf(int32 t); const float Surge = TSoc[t].Ritual == 9 ? PTDarkSurgeOf(t) : 0.f; // 19 Dec: the strike phase surges blood red
			L->SetIntensity(GPTDarkLight * (0.6f + 0.55f * Beat + 0.12f * FMath::Sin(Ck * 23.f)) * (1.f + 2.2f * Surge));
			if (TSoc[t].Ritual == 9) { const FVector AltP = S2SitePos(t, PTB_DarkAltar, TS.RitualPos); L->SetWorldLocation(AltP + FVector(0.f, 0.f, 150.f + 15.f * FMath::Sin(Ck * 11.f))); L->SetAttenuationRadius(1700.f + 900.f * Surge); }
			if (!GPTDarkWasOn[t]) { GPTDarkWasOn[t] = true; if (TS.Ritual == 6) { PTDarkBlood(GetWorld(), Visuals, TS.RitualPos, S2SitePos(t, PTB_DarkAltar, FVector(1e9f)), false); extern void PTTrackAudio(const TCHAR* Key); if (USoundBase* DC = S2Snd(TEXT("SW_PT_DarkChant"))) { UGameplayStatics::PlaySoundAtLocation(GetWorld(), DC, TS.RitualPos, 1.f); PTTrackAudio(TEXT("dark_chant")); } if (USoundBase* SD = S2Snd(TEXT("SW_PT_SacrificeDrum"))) { UGameplayStatics::PlaySoundAtLocation(GetWorld(), SD, TS.RitualPos, 0.8f); PTTrackAudio(TEXT("sacrifice_drum")); } } } // 19 Dec: blood rites chant and drum
			const float D = FVector::Dist(Cam, TS.RitualPos); Best = FMath::Max(Best, FMath::Clamp(1.f - (D - 2500.f) / 6000.f, 0.f, 1.f)); if (TSoc[t].Ritual == 9) Best = FMath::Max(Best, 0.45f + 0.55f * PTDarkSurgeOf(t));
		}
		APostProcessVolume* V = GPTDarkPP.Get();
		if (!V && Best > 0.f) { FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; V = GetWorld()->SpawnActor<APostProcessVolume>(SP); if (V) { V->bUnbound = true; V->Priority = 8.f;
			FPostProcessSettings& S = V->Settings; S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(0.55f, 0.55f, 0.55f, 0.55f); S.bOverride_ColorGain = true; S.ColorGain = FVector4(1.25f, 0.72f, 0.66f, 1.f);
			S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.18f, 1.18f, 1.18f, 1.f); S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 1.1f; S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.35f;
			S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.4f; /* night is dark already: lift it a little so the ring of people shows against the red */ GPTDarkPP = V; } }
		if (V) { GPTDarkW = FMath::FInterpTo(GPTDarkW, Best, Dt, 0.8f); V->BlendWeight = GPTDarkW; }
	}
	// --- builders, healers gathering, injury detection, limping
	bool bSitesDirty = false;
	if (LimpPrev.Num() != Agents.Num()) { LimpPrev.SetNum(Agents.Num()); for (int32 i = 0; i < Agents.Num(); ++i) LimpPrev[i] = Agents[i].Pos; }
	S2Acc += Dt; const bool bSlow = S2Acc > 0.5f; if (bSlow) S2Acc = 0.f;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		FPTAgent& A = Agents[i]; FPTSoc& S = Soc[i];
		if (!A.bAlive || A.Species != HumanSpecies || !S.bInit) continue;
		if (S.Injury == 2 || (!FamChild(i) && S.Disability == 1)) { const float Tm = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f; A.Pos = LimpPrev[i] + (A.Pos - LimpPrev[i]) * (S.Injury == 2 ? (0.45f + 0.2f * FMath::Abs(FMath::Sin(Tm * 6.f))) : (0.68f + 0.12f * FMath::Abs(FMath::Sin(Tm * 5.f)))); }
		else if (FamElder(i)) { A.Pos = LimpPrev[i] + (A.Pos - LimpPrev[i]) * 0.86f; }
		LimpPrev[i] = A.Pos;
		if (S.Site != INDEX_NONE && Sites.IsValidIndex(S.Site) && !Sites[S.Site].bDone && FVector::Dist2D(A.Pos, Sites[S.Site].Pos) < 450.f)
		{
			FPTSite& St = Sites[S.Site];
			const FPTBuildDef& BD = PTBuildDefs()[St.Type];
			int32 XB = 0, XT = 0; PTBoneHutCost(Tribes[St.Tribe].Tribe, St.Type, TSoc.IsValidIndex(St.Tribe) ? TSoc[St.Tribe].Era : 1, XB, XT); // S23: mammoth bone + tusk for Neanderthal bone huts
			const int32 NeedQ[7] = { XB, BD.Poles, BD.Wood, XT, BD.Grass, BD.Hides, BD.Stone };
			static const EResourceType NeedT[7] = { EResourceType::Bone, EResourceType::Poles, EResourceType::Wood, EResourceType::Tusk, EResourceType::Grass, EResourceType::Hides, EResourceType::Stone };
			int32 Need = 0; for (int32 q = 0; q < 7; ++q) Need += NeedQ[q];
			if (St.Got < Need && bSlow && Res && Tribes.IsValidIndex(St.Tribe))
			{ // storage: materials no longer jump from the stores; builders haul them (S2Work). Note when the store piles are empty.
				int32 Cum = 0, k = 0; for (; k < 7; ++k) { Cum += NeedQ[k]; if (St.Got < Cum) break; }
				bool bOnWay = false; for (const auto& KV : Fetch) if (KV.Value.Site == S.Site) { bOnWay = true; break; }
				if (k < 7 && !bOnWay && Res->GetAmount(Tribes[St.Tribe].Tribe, NeedT[k]) <= 0 && !St.bWaiting) { St.bWaiting = true; SocLog(St.Tribe, FString::Printf(TEXT("The %s waits for materials."), BD.Name)); }
			}
			const float Allowed = Need > 0 ? (float)St.Got / Need : 1.f;
			if (!St.bPaused) { const float OldP = St.Progress; St.Progress = FMath::Min(Allowed, OldP + Dt * (0.012f + 0.02f * S.Skill[(int32)EPTJob::Builder]) * (St.Type == PTB_FirePit ? 2.5f : 1.f) / BD.Work); if (St.Type == PTB_FirePit && (int32)(OldP * 18.f) != (int32)(St.Progress * 18.f)) S2RebuildSites(); }
			const int32 Stage = St.Progress < 0.3f ? 0 : St.Progress < 0.65f ? 1 : St.Progress < 1.f ? 2 : 3; // site, frame, cover/thatch, done
			if (Stage != St.Stage && Stage < 3) { St.Stage = Stage; static const TCHAR* SN[3] = { TEXT("site cleared"), TEXT("pole frame up"), TEXT("thatching / covering") }; SocLog(St.Tribe, FString::Printf(TEXT("%s: %s."), BD.Name, SN[Stage])); }
			if (Rng.FRand() < Dt * 0.7f) S2Sound(TEXT("knap1"), A.Pos, 0.5f);
			if (St.Progress >= 1.f) { St.Progress = 1.f; St.bDone = true; SocLog(St.Tribe, FString::Printf(TEXT("The builders finish the %s."), PTBuildDefs()[St.Type].Name)); if (St.Type == PTB_Hut) TSoc[St.Tribe].Huts += 0; }
			bSitesDirty = true;
		}
		if (S.Job == EPTJob::Healer && A.State == EPTCreatureState::Work && FVector::Dist2D(A.Pos, A.Target) < 300.f && FVector::Dist2D(A.Pos, Tribes[A.Tribe].Village) > 2500.f)
			TSoc[A.Tribe].Herbs += Dt * 0.04f * (1.f + S.Skill[(int32)EPTJob::Healer]);
		if (bSlow)
		{
			if (A.Wounds > S.LastWounds + 4.f)
			{
				int32 Att = INDEX_NONE;
				ForNear(A.Pos, 700.f, [&](int32 j, float) { if (j != i && Agents[j].bAlive && (Agents[j].State == EPTCreatureState::Attack || Agents[j].State == EPTCreatureState::Raid) && (Agents[j].TargetAgent == i || Att == INDEX_NONE)) Att = j; });
				const bool bAdultHere = !FamChild(i) && A.AgeDays >= Species[A.Species]->MaturityDays;
				if (bAdultHere && S.Injury == 0)
				{
					S.Injury = Rng.FRand() < 0.6f ? 1 : 2; S.InjuryDays = 0.f;
					const bool bHum = Att != INDEX_NONE && Species[Agents[Att].Species]->bIsHuman;
					const FString Cause = Att == INDEX_NONE ? FString(TEXT("an accident")) : bHum ? (Soc.IsValidIndex(Att) && Soc[Att].bInit ? FString::Printf(TEXT("a fight with %s"), *Soc[Att].Name) : FString(TEXT("a fight"))) : Species[Agents[Att].Species]->DisplayName.ToString();
					SocLog(A.Tribe, FString::Printf(TEXT("%s suffers a %s from %s."), *S.Name, InjuryName(S.Injury), *Cause));
					SocStory(i, FString::Printf(TEXT("Hurt: %s (%s)."), InjuryName(S.Injury), *Cause));
					S2Voice(i, TEXT("alarm")); S2Sound(A.bFemale ? TEXT("pain_f") : TEXT("pain_m"), A.Pos, 1.f);
					if (bHum && Agents[Att].Tribe != A.Tribe) { S.Grudge = Att; } else if (bHum) S.Grudge = Att;
				}
				if (bAdultHere && A.Wounds >= 22.f)
				{
					S.bVeteran = true;
					if (S.Disability == 0 && Rng.FRand() < (A.Wounds >= 45.f ? 0.55f : 0.32f))
					{
						S.Disability = (uint8)(1 + Rng.RandHelper(3));
						S.Respect = FMath::Min(100.f, S.Respect + 10.f);
						SpawnBlood(A.Pos, 65.f, A.Yaw);
						SocLogAt(A.Tribe, FString::Printf(TEXT("%s survives heavy wounds with a lasting %s."), *S.Name, DisabilityName(S.Disability)), A.Pos, i);
						SocStory(i, FString::Printf(TEXT("Battle veteran: lasting %s."), DisabilityName(S.Disability)));
						if ((S.Disability == 1 || S.Disability == 3) && (S.Job == EPTJob::Hunter || S.Job == EPTJob::Guard))
							S.Job = (i % 2 == 0) ? EPTJob::Toolmaker : EPTJob::Tailor;
					}
				}
			}
			S.LastWounds = A.Wounds;
		}
	}
	if ((bSitesDirty || GPTSitesMiss) && bSlow) S2RebuildSites();
	if (bSlow)
	{
		const bool bWinter = Time && Time->GetSeason() == ESeason::Winter;
		const bool bStorm = Weather && (Weather->IsStorm() || Weather->IsRaining() || Weather->IsSnowing());
		const float WearStep = 0.008f * (bWinter ? 2.0f : 1.0f) * (bStorm ? 2.4f : 1.0f);
		for (int32 si = 0; si < Sites.Num(); ++si)
		{
			FPTSite& St = Sites[si];
			if (!St.bDone) continue;
			St.Condition = FMath::Max(15.f, St.Condition - WearStep);
			St.bRepairing = false;
			if (St.Condition < 78.f && Tribes.IsValidIndex(St.Tribe))
			{
				for (int32 bi = 0; bi < Agents.Num(); ++bi)
				{
					FPTAgent& BA = Agents[bi];
					if (!BA.bAlive || BA.Tribe != St.Tribe || !Soc.IsValidIndex(bi) || Soc[bi].Job != EPTJob::Builder || Orders.Contains(bi)) continue;
					if (FVector::DistSquared2D(BA.Pos, St.Pos) < 420.f * 420.f)
					{
						St.bRepairing = true;
						St.Condition = FMath::Min(100.f, St.Condition + 1.8f);
						if (St.Condition >= 99.f && Res) { Res->RemoveResource(Tribes[St.Tribe].Tribe, EResourceType::Wood, 1); }
						break;
					}
					else if (BA.State == EPTCreatureState::Wander && FVector::DistSquared2D(BA.Pos, St.Pos) < 2800.f * 2800.f)
					{
						BA.Target = St.Pos; BA.State = EPTCreatureState::Work; St.bRepairing = true; break;
					}
				}
			}
			if ((St.Type == PTB_Palisade || St.Type == PTB_Gate) && St.Condition > 25.f)
			{
				ForNear(St.Pos, 450.f, [&](int32 j, float) {
					FPTAgent& E = Agents[j]; if (!E.bAlive) return;
					const UPTSpeciesData* ED = Species[E.Species];
					const bool bHostilePred = !ED->bIsHuman && ED->Diet == EPTDiet::Carnivore && (E.State == EPTCreatureState::Attack || E.State == EPTCreatureState::Hunt);
					const bool bAdultRaider = ED->bIsHuman && !FamChild(j) && E.Tribe != St.Tribe && (E.State == EPTCreatureState::Raid || E.State == EPTCreatureState::Attack);
					if (bHostilePred || bAdultRaider) { E.Health = FMath::Max(1.f, E.Health - 2.5f); E.Fear = FMath::Min(100.f, E.Fear + 6.f); }
				});
			}
		}
		for (int32 ei = 0; ei < Agents.Num(); ++ei)
		{
			if (!IsPerson(ei) || !FamElder(ei)) continue;
			const int32 ET = Agents[ei].Tribe;
			ForNear(Agents[ei].Pos, 900.f, [&](int32 j, float) {
				if (j == ei || !IsPerson(j) || Agents[j].Tribe != ET || !Soc.IsValidIndex(j) || !Soc[j].bInit) return;
				Soc[j].Morale = FMath::Min(100.f, Soc[j].Morale + 0.08f);
				Soc[j].MoodScore = FMath::Min(100.f, Soc[j].MoodScore + 0.08f);
				if (Soc[j].Job == EPTJob::Apprentice || FamChild(j))
				{
					const int32 sk = FMath::Clamp((int32)(Soc[j].Job == EPTJob::Apprentice ? Soc[j].MentorJob : Soc[j].Job), 0, 11);
					Soc[j].Skill[sk] = FMath::Min(1.f, Soc[j].Skill[sk] + 0.002f);
				}
			});
		}
	}
	// --- smarter AI (every 0.5 s)
	if (bSlow)
	{
		const int32 WolfS = SpeciesIndex(TEXT("Wolf"));
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			FPTAgent& A = Agents[i]; if (!A.bAlive || !A.bNear) continue;
			const UPTSpeciesData* D = Species[A.Species];
			// prey smell hunters upwind of them
			if (D->bIsHuman && A.State == EPTCreatureState::Hunt && Agents.IsValidIndex(A.TargetAgent))
			{
				FPTAgent& Pr = Agents[A.TargetAgent]; const FVector To = Pr.Pos - A.Pos; const float Dd = To.Size2D();
				if (Pr.bAlive && Dd < 4500.f && Dd > 600.f && FVector::DotProduct(To.GetSafeNormal2D(), WindDir) > 0.6f && Pr.State != EPTCreatureState::Flee && Rng.FRand() < 0.25f)
				{ Pr.State = EPTCreatureState::Flee; Pr.Fear = 100.f; Pr.Target = Pr.Pos + WindDir * 3500.f; }
			}
			// Milestone D: wolf-to-dog domestication chain — bold/curious wolves lingering near camp scraps gain TameProgress
			if (A.Species == WolfS && A.HumanKills == 0 && (i % 3) != 0 && A.State != EPTCreatureState::Attack && A.State != EPTCreatureState::Flee)
			{
				for (int32 t = 0; t < Tribes.Num(); ++t)
				{
					const float D2Camp = FVector::DistSquared2D(A.Pos, Tribes[t].Village);
					if (D2Camp < 3800.f * 3800.f)
					{
						A.TameProgress += Dt * (D2Camp < 2000.f * 2000.f ? 0.032f : 0.015f);
						if (A.TameProgress >= 1.f)
						{
							int32 ND = 0; for (const FPTDog& Dg : Dogs) if (Dg.bAlive && Dg.Tribe == t) ++ND;
							const bool bKn = S2SitePos(t, PTB_Kennel, FVector(1e9f)) != FVector(1e9f);
							if (ND < (bKn ? 8 : 5))
							{
								FPTDog G; G.Tribe = t; G.Pos = A.Pos; G.Age = 10.f; G.bAlive = true; Dogs.Add(G);
								if (TSoc.IsValidIndex(t)) { TSoc[t].Dogs = ND + 1; SocLogAt(t, TEXT("A curious wolf stays by the camp food scraps and becomes a loyal Camp Dog!"), A.Pos, INDEX_NONE); }
								A.bAlive = false; A.TameProgress = 0.f;
							}
						}
						break;
					}
				}
			}
			// wolves hunt as a pack: packmates join and flank
			if (A.Species == WolfS && A.State == EPTCreatureState::Hunt && Agents.IsValidIndex(A.TargetAgent))
			{
				const FPTAgent& Pr = Agents[A.TargetAgent]; int32 n = 0;
				ForNear(A.Pos, 3000.f, [&](int32 j, float) { FPTAgent& O = Agents[j]; if (j != i && O.bAlive && O.Species == WolfS && O.Group == A.Group && O.State != EPTCreatureState::Attack) { O.State = EPTCreatureState::Hunt; O.TargetAgent = A.TargetAgent; const FVector Side = FVector::CrossProduct((Pr.Pos - O.Pos).GetSafeNormal2D(), FVector::UpVector); O.Target = Pr.Pos + Side * (++n % 2 ? 700.f : -700.f); } });
			}
			// herd lookout: the group leader spots danger at long range and the herd bolts
			if (!D->bIsHuman && D->Diet == EPTDiet::Herbivore && Groups.IsValidIndex(A.Group) && Groups[A.Group].Leader == i && A.State != EPTCreatureState::Flee)
			{
				int32 Th = INDEX_NONE;
				ForNear(A.Pos, D->FearRange * 1.8f, [&](int32 j, float) { const FPTAgent& O = Agents[j]; if (Th == INDEX_NONE && O.bAlive && (O.State == EPTCreatureState::Hunt || O.State == EPTCreatureState::Ambush) && Hunts(O.Species, A.Species)) Th = j; });
				if (Th != INDEX_NONE) ForNear(A.Pos, 3000.f, [&](int32 j, float) { FPTAgent& O = Agents[j]; if (O.bAlive && O.Group == A.Group) { O.State = EPTCreatureState::Flee; O.Fear = 100.f; O.Target = O.Pos + (O.Pos - Agents[Th].Pos).GetSafeNormal2D() * 4000.f; } });
			}
			// raiders: guards and hunters of the attacked camp defend it
			if (A.State == EPTCreatureState::Raid && Tribes.IsValidIndex(A.Tribe) && Tribes.IsValidIndex(Tribes[A.Tribe].RaidTarget))
			{
				const int32 E = Tribes[A.Tribe].RaidTarget;
				if (FVector::Dist2D(A.Pos, Tribes[E].Village) < 4500.f)
					ForNear(A.Pos, 4000.f, [&](int32 j, float) { FPTAgent& O = Agents[j]; if (O.bAlive && O.Tribe == E && !FamChild(j) && O.State != EPTCreatureState::Attack && Soc.IsValidIndex(j) && (Soc[j].Job == EPTJob::Guard || Soc[j].Job == EPTJob::Hunter || Soc[j].Job == EPTJob::Builder)) { O.State = EPTCreatureState::Attack; O.TargetAgent = i; O.Target = A.Pos; if (Rng.FRand() < 0.2f) S2Voice(j, TEXT("alarm")); } });
			}
			// predators after a child: the mother runs in to defend it
			if (!D->bIsHuman && A.State == EPTCreatureState::Attack && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].Species == HumanSpecies && Agents[A.TargetAgent].AgeDays < HD->MaturityDays * 0.6f)
			{
				const int32 Mo = Agents[A.TargetAgent].Mother;
				if (Agents.IsValidIndex(Mo) && Agents[Mo].bAlive && FVector::Dist2D(Agents[Mo].Pos, A.Pos) < 4000.f) { Agents[Mo].State = EPTCreatureState::Attack; Agents[Mo].TargetAgent = i; Agents[Mo].Target = A.Pos; S2Voice(Mo, TEXT("alarm")); }
			}
		}
	}
	S2Dogs(Dt, Hour);
	S2Audio(Dt, Hour); AdvRiverHerdTick(Dt); DarkFaithTick(Dt); AdvCaravanDisasterMeteorTick(Dt);
}

void UPTEcosystemSubsystem::S2Dogs(float Dt, float Hour)
{
	const int32 WolfS = SpeciesIndex(TEXT("Wolf"));
	const UPTSpeciesData* WD = Species.IsValidIndex(WolfS) ? Species[WolfS].Get() : nullptr;
	const bool bNight = Hour < 6.f || Hour > 20.f;
	for (int32 d = 0; d < Dogs.Num(); ++d)
	{
		FPTDog& G = Dogs[d]; if (!G.bAlive || !Tribes.IsValidIndex(G.Tribe)) continue;
		const FVector V = Tribes[G.Tribe].Village;
		G.BarkCd -= Dt; G.WarnCd = FMath::Max(0.f, G.WarnCd - Dt); G.Think -= Dt;
		if (G.Think <= 0.f)
		{
			G.Think = 1.f;
			if (G.Age < 8.f) { G.Target = V + FVector(FMath::Cos(d * 2.1f + GetWorld()->GetTimeSeconds() * 0.2f), FMath::Sin(d * 2.1f), 0) * 520.f; }
			else if (G.Role == 2) // Hearth Companion: stays cozy near camp fire/huts
			{
				const float Ang = d * 1.9f + GetWorld()->GetTimeSeconds() * 0.14f;
				G.Target = V + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * 380.f;
			}
			else if (G.Role == 1 || bNight) // Camp Watchdog: actively patrols camp perimeter
			{
				const float Ang = d * 1.4f + GetWorld()->GetTimeSeconds() * 0.18f;
				G.Target = V + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * 1450.f;
			}
			else // Hunting Dog: follows hunters
			{
				if (!Agents.IsValidIndex(G.Follow) || !Agents[G.Follow].bAlive || Agents[G.Follow].Tribe != G.Tribe || Agents[G.Follow].Role != 1)
				{ G.Follow = INDEX_NONE; int32 c = 0; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Tribe == G.Tribe && Agents[i].Species == HumanSpecies && Agents[i].Role == 1 && (c++ == d)) { G.Follow = i; break; } }
				G.Target = Agents.IsValidIndex(G.Follow) ? Agents[G.Follow].Pos + FVector(FMath::Cos(d * 2.f), FMath::Sin(d * 2.f), 0) * 220.f : V + FVector(450.f, 450.f, 0);
			}
			// bark at predators, warn camp, and drive them off
			G.bWarning = false;
			int32 Pr = INDEX_NONE;
			ForNear(G.Pos, 3500.f, [&](int32 j, float) { const FPTAgent& O = Agents[j]; if (Pr == INDEX_NONE && O.bAlive && !Species[O.Species]->bIsHuman && Species[O.Species]->AttackDamage > 0.f && Species[O.Species]->Diet != EPTDiet::Herbivore) Pr = j; });
			if (Pr != INDEX_NONE && G.Age >= 6.f)
			{
				G.bWarning = true;
				FPTAgent& P = Agents[Pr];
				if (G.BarkCd <= 0.f) { G.BarkCd = 2.5f; S2Sound(TEXT("dog_bark"), G.Pos, 1.f); }
				G.Target = P.Pos; P.State = EPTCreatureState::Flee; P.Fear = 100.f; P.Target = P.Pos + (P.Pos - G.Pos).GetSafeNormal2D() * 4000.f;
				if (G.WarnCd <= 0.f) { G.WarnCd = 35.f; SocLogAt(G.Tribe, FString::Printf(TEXT("Camp dog barks a warning — a %s approaches camp!"), *Species[P.Species]->DisplayName.ToString()), P.Pos, Pr); }
			}
		}
		FVector To = G.Target - G.Pos; To.Z = 0; const float Dd = To.Size();
		const float Sp = Dd > 1500.f ? 750.f : Dd > 150.f ? 320.f : 0.f;
		G.Speed = FMath::FInterpTo(G.Speed, Sp, Dt, 3.f);
		if (Dd > 1.f) { G.Pos += To / Dd * FMath::Min(Dd, G.Speed * Dt); G.Yaw = FMath::FixedTurn(G.Yaw, To.Rotation().Yaw, 360.f * Dt); }
		G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y);
	}
	// visuals: pooled skeletal wolves, tinted as dogs
	if (!WD || !Visuals) return;
	USkeletalMesh* SM = WD->SkeletalMesh.LoadSynchronous();
	if (!SM) return;
	UAnimSequence* Walk = WD->WalkAnim.LoadSynchronous(); UAnimSequence* Idle = WD->IdleAnim.LoadSynchronous(); UAnimSequence* Run = WD->RunAnim.LoadSynchronous();
	while (DogComps.Num() < Dogs.Num())
	{
		USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(Visuals);
		C->SetupAttachment(Visuals->GetRootComponent()); C->SetSkeletalMesh(SM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		{ UMaterialInterface* DM = S2Mat(TEXT("/Game/PrimalTribes/S2/M_Dog.M_Dog")); UMaterialInterface* DF = S2Mat(TEXT("/Game/PrimalTribes/S2/M_DogFur.M_DogFur")); if (DM) C->SetMaterial(0, DM); if (DF && C->GetNumMaterials() > 1) C->SetMaterial(1, DF); }
		for (int32 s = 0; s < C->GetNumMaterials(); ++s) if (UMaterialInstanceDynamic* MID = C->CreateDynamicMaterialInstance(s))
		{ MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.85f, 0.62f, 0.4f)); MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.62f, 0.4f)); MID->SetVectorParameterValue(TEXT("BaseColorTint"), FLinearColor(0.85f, 0.62f, 0.4f)); }
		DogComps.Add(C); DogAnim.Add(-1);
	}
	for (int32 d = 0; d < DogComps.Num(); ++d)
	{
		USkeletalMeshComponent* C = DogComps[d]; if (!C) continue;
		const bool bShow = Dogs.IsValidIndex(d) && Dogs[d].bAlive && FVector::DistSquared2D(Dogs[d].Pos, CamPos) < 20000.f * 20000.f;
		C->SetVisibility(bShow); if (!bShow) continue;
		const FPTDog& G = Dogs[d];
		const float Sc = FMath::Lerp(0.45f, 0.85f, FMath::Clamp(G.Age / 8.f, 0.f, 1.f));
		C->SetWorldLocationAndRotation(G.Pos, FRotator(0, G.Yaw + WD->MeshYawOffset, 0)); C->SetWorldScale3D(WD->MeshScale * Sc);
		const int32 Want = G.Speed > 500.f ? 2 : G.Speed > 40.f ? 1 : 0;
		if (DogAnim[d] != Want) { DogAnim[d] = Want; UAnimSequence* An = Want == 2 ? (Run ? Run : Walk) : Want == 1 ? Walk : Idle; if (An) C->PlayAnimation(An, true); }
	}
}

void UPTEcosystemSubsystem::S2Audio(float Dt, float Hour)
{
	const bool bDay = Hour > 5.5f && Hour < 19.5f;
	float RD = 1e9f; if (RiverPts.Num()) NearestRiver(CamPos, &RD);
	const float NowSec = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float WindWant = 0.16f + (Weather ? (Weather->IsStorm() ? 0.68f : Weather->IsSnowing() ? 0.42f : Weather->GetWeather() == EPTWeather::Wind ? 0.52f : 0.f) : 0.f);
	const float RainWant = Weather ? (Weather->GetWeather() == EPTWeather::Thunderstorm ? 0.85f : Weather->IsRaining() ? 0.65f : Weather->GetWetness() * 0.12f) : 0.f;
	const float Want[5] = {
		WindWant,
		RainWant,
		FMath::GetMappedRangeValueClamped(FVector2D(1500.f, 9000.f), FVector2D(0.55f, 0.f), RD),
		bDay && !(Weather && Weather->IsRaining()) ? 0.45f : 0.f,
		!bDay ? 0.5f : 0.f };
	for (int32 k = 0; k < 5; ++k) if (Amb[k]) { AmbVol[k] = FMath::FInterpTo(AmbVol[k], Want[k], Dt, 0.8f); Amb[k]->SetVolumeMultiplier(FMath::Max(0.001f, AmbVol[k])); }
	if (Weather && Weather->IsStorm() && (NowSec - GPTAudioLastThunder) > 12.f && (GPTAudioLastThunder < 0.f || Rng.FRand() < Dt / 10.f))
	{
		if (USoundBase* Th = S2Snd(TEXT("SW_PT_Thunder")) ? S2Snd(TEXT("SW_PT_Thunder")) : S2Snd(TEXT("thunder")))
		{
			UGameplayStatics::PlaySound2D(GetWorld(), Th, 0.88f);
			GPTAudioLastThunder = NowSec; PTTrackAudio(TEXT("thunder"));
		}
	}
	// drums at any festival near the camera
	int32 FestT = INDEX_NONE;
	for (int32 t = 0; t < TSoc.Num(); ++t) if (TSoc[t].Ritual == 2 && FVector::DistSquared2D(TSoc[t].RitualPos, CamPos) < 12000.f * 12000.f) FestT = t;
	if (FestT != INDEX_NONE && !Drums) { if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum")) ? S2Snd(TEXT("SW_PT_RitualDrum")) : S2Snd(TEXT("drums"))) { FVector P = TSoc[FestT].RitualPos; P.Z = GroundZ(P.X, P.Y) + 100.f; Drums = UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Dr, P, FRotator::ZeroRotator, 0.9f, 1.f, 0.f, Atten, nullptr, false); PTTrackAudio(TEXT("drum")); } }
	if (FestT == INDEX_NONE && Drums) { Drums->Stop(); Drums->DestroyComponent(); Drums = nullptr; }
	{ // spatial campfire crackle on every lit hearth/firepit with smooth camera distance attenuation
		USoundBase* F = S2Snd(TEXT("SW_PT_CampfireLoop")); if (!F) F = S2Snd(TEXT("fire_crackle"));
		while (Fires.Num() > FirePos.Num()) { if (Fires.Last()) { Fires.Last()->Stop(); Fires.Last()->DestroyComponent(); } Fires.Pop(); }
		for (int32 f = 0; F && f < FirePos.Num(); ++f)
		{
			if (!Fires.IsValidIndex(f)) Fires.Add(UGameplayStatics::SpawnSoundAtLocation(GetWorld(), F, FirePos[f] + FVector(0, 0, 30.f), FRotator::ZeroRotator, 0.85f, 1.f, 0.f, FireAtten ? FireAtten.Get() : Atten.Get(), nullptr, false));
			if (UAudioComponent* C = Fires[f]) { if (FVector::DistSquared(C->GetComponentLocation(), FirePos[f]) > 100.f * 100.f) C->SetWorldLocation(FirePos[f] + FVector(0, 0, 30.f)); const float Dist = FVector::Dist(CamPos, FirePos[f]); const float DistGain = FMath::GetMappedRangeValueClamped(FVector2D(400.f, 2600.f), FVector2D(1.0f, 0.08f), Dist); C->SetVolumeMultiplier((bDay ? 0.78f : 1.15f) * DistGain); }
		}
	}
	// Rate-limited camp dog ambient bark near camera
	if ((NowSec - GPTAudioLastDog) > 16.f && Dogs.Num() > 0 && Rng.FRand() < Dt * 0.25f)
	{
		for (const FPTDog& Dg : Dogs) if (Dg.bAlive && FVector::DistSquared(Dg.Pos, CamPos) < 5500.f * 5500.f) { S2Sound(TEXT("SW_PT_DogBark"), Dg.Pos, 0.75f); GPTAudioLastDog = NowSec; PTTrackAudio(TEXT("dog")); break; }
	}
	// spot sounds around the camera
	S2SndAcc += Dt; if (S2SndAcc < 0.15f) return; S2SndAcc = 0.f;
	const int32 WolfS = SpeciesIndex(TEXT("Wolf")), DeerS = SpeciesIndex(TEXT("Deer"));
	for (int32 n = 0; n < 60 && Agents.Num(); ++n)
	{
		S2Cursor = (S2Cursor + 1) % Agents.Num(); const int32 i = S2Cursor; const FPTAgent& A = Agents[i];
		if (!A.bAlive || !A.bNear) continue;
		const float D2 = FVector::DistSquared(A.Pos, CamPos); if (D2 > 7000.f * 7000.f) continue;
		if (A.Species == HumanSpecies && Soc.IsValidIndex(i) && Soc[i].bInit)
		{
			const FPTSoc& S = Soc[i]; const bool bAt = FVector::Dist2D(A.Pos, A.Target) < 250.f;
			// step 7: footsteps, knapping, chopping and hammering are timed off the pose (APTPerson::SoundEvents); only those not drawn as a person get a random cue
			if (A.Person == INDEX_NONE && A.State == EPTCreatureState::Work && bAt && S.Job == EPTJob::Toolmaker && Rng.FRand() < 0.25f) S2Sound(*FString::Printf(TEXT("knap%d"), Rng.RandRange(0, 2)), A.Pos, 0.8f);
			else if (A.State == EPTCreatureState::Work && bAt && S.Job == EPTJob::Tailor && Rng.FRand() < 0.08f) S2Sound(TEXT("scrape"), A.Pos, 0.6f);
						if (A.State == EPTCreatureState::Work && bAt && (S.Job == EPTJob::Builder || S.Job == EPTJob::Gatherer || S.Job == EPTJob::Toolmaker) && (NowSec - GPTAudioLastWork) > 2.2f) { S2Sound(TEXT("SW_PT_WorkChop"), A.Pos, 0.72f); GPTAudioLastWork = NowSec; PTTrackAudio(TEXT("work")); }
			if (A.State == EPTCreatureState::Attack && (NowSec - GPTAudioLastCombat) > 0.65f && Rng.FRand() < 0.4f) { S2Sound(TEXT("SW_PT_CombatHit"), A.Pos, 0.92f); GPTAudioLastCombat = NowSec; PTTrackAudio(TEXT("combat")); if (Rng.FRand() < 0.3f) S2Voice(i, TEXT("alarm")); }
			else if (A.State == EPTCreatureState::Flee && Rng.FRand() < 0.1f) S2Voice(i, TEXT("alarm"));
			else if (Rng.FRand() < 0.012f) S2Voice(i, A.State == EPTCreatureState::Work ? TEXT("work") : TEXT("greet"));
		}
		else if (A.Species == WolfS && (Hour < 5.5f || Hour > 20.f) && Rng.FRand() < 0.004f) S2Sound(TEXT("wolf_howl"), A.Pos, 1.f);
		else if (A.Species == DeerS && Rng.FRand() < 0.003f) S2Sound(TEXT("deer_call"), A.Pos, 0.8f);
		else if (Species[A.Species]->Movement != EPTMovement::Ground && bDay && Rng.FRand() < 0.004f) S2Sound(TEXT("bird_call"), A.Pos, 0.6f);
	}
}

void UPTEcosystemSubsystem::S2Daily()
{
	if (HumanSpecies == INDEX_NONE || TSoc.Num() < Tribes.Num()) return;
	const float TempC = Time ? Time->GetTemperatureC() : 15.f; const int32 Day = Time ? Time->GetDayIndex() : 0;
	++S2DayCount;
	const UPTSpeciesData* HD = Species[HumanSpecies];
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t]; const ETribe Tr = Tribes[t].Tribe;
		if (TS.Spirit.IsEmpty()) TS.Spirit = GS2Spirit[(int32)Tr];
		int32 Healer = INDEX_NONE, Shaman = INDEX_NONE, Gath = 0, Guards = 0; float HealSk = 0.f;
		for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
		{
			const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Tribe != t || A.Species != HumanSpecies || !Soc[i].bInit) continue;
			if (Soc[i].Job == EPTJob::Healer && Soc[i].Injury == 0 && Soc[i].Skill[(int32)EPTJob::Healer] >= HealSk) { Healer = i; HealSk = Soc[i].Skill[(int32)EPTJob::Healer]; }
			if (Soc[i].Job == EPTJob::Shaman) Shaman = i;
			if (Soc[i].Job == EPTJob::Gatherer) ++Gath;
			if (Soc[i].Job == EPTJob::Guard) ++Guards;
		}
		TS.Herbs += Gath * 0.6f;
		const bool bHealerHut = S2SitePos(t, PTB_Healer, FVector(1e9f)) != FVector(1e9f);
		for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
		{
			FPTAgent& A = Agents[i]; FPTSoc& S = Soc[i];
			if (!A.bAlive || A.Tribe != t || A.Species != HumanSpecies || !S.bInit || A.bCaptive) continue;
			const bool bAdult = !FamChild(i) && A.AgeDays >= HD->MaturityDays * 0.6f;
			if (!bAdult && S.Injury > 0) { S.Injury = 0; S.InjuryDays = 0.f; }
			// new injuries and illness (strictly adults only — !FamChild(i), zero child violations)
			if (S.Injury == 0 && bAdult)
			{
				const UPTWeatherSubsystem* WxD = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
				const bool bWetCold = (TempC < 8.f && WxD && (WxD->IsRaining() || WxD->IsSnowing() || WxD->GetWetness() > 0.35f));
				if ((S.Job == EPTJob::Hunter || S.Job == EPTJob::Gatherer) && Rng.FRand() < 0.02f) { S.Injury = 2; SocLog(t, FString::Printf(TEXT("%s fell on the rocks and broke a leg."), *S.Name)); SocStory(i, TEXT("Broke a leg in a fall.")); }
				else if ((TempC < 5.f || bWetCold) && Rng.FRand() < (bWetCold ? 0.06f : 0.04f)) { S.Injury = 4; SocLogAt(t, FString::Printf(TEXT("%s is shivering with winter fever."), *S.Name), A.Pos, i); }
				S.InjuryDays = 0.f;
			}
			if (S.Injury > 0)
			{
				S.InjuryDays += 1.f;
				const int32 Caretaker = (Healer != INDEX_NONE && Healer != i) ? Healer : ((Shaman != INDEX_NONE && Shaman != i) ? Shaman : INDEX_NONE);
				const bool bTreat = Caretaker != INDEX_NONE && TS.Herbs >= 1.f;
				if (bTreat)
				{
					TS.Herbs -= 1.f;
					const bool bGoodFaith = (Religion[FMath::Clamp(t, 0, 3)] == 0 && TS.Faith > 60.f);
					const float WiseBonus = (Soc.IsValidIndex(Caretaker) && Soc[Caretaker].Trait == 5) ? 0.12f : 0.f;
					if (bHealerHut) TS.RemediesBrewed++;
					const float P = 0.3f + 0.5f * HealSk + (bHealerHut ? 0.30f : 0.f) + (bGoodFaith ? 0.18f : 0.f) + WiseBonus;
					Soc[Caretaker].Skill[(int32)EPTJob::Healer] = FMath::Min(1.f, Soc[Caretaker].Skill[(int32)EPTJob::Healer] + 0.02f);
					if (Rng.FRand() < P && !(S.Injury == 2 && S.InjuryDays < 3.f))
					{ TS.CuredCount++; SocLog(t, FString::Printf(TEXT("%s cures %s's %s with herbal remedy%s."), *Soc[Caretaker].Name, *S.Name, InjuryName(S.Injury), bHealerHut ? TEXT(" at the Healer's Hut") : TEXT(""))); SocStory(i, FString::Printf(TEXT("Healed by %s."), *Soc[Caretaker].Name)); S.Injury = 0; A.Wounds = 0.f; A.Health = FMath::Max(A.Health, 72.f); A.Energy = FMath::Min(100.f, A.Energy + 30.f); continue; }
				}
				if (S.Injury == 1 && Rng.FRand() < (bTreat ? 0.08f : 0.3f)) { S.Injury = 3; SocLog(t, FString::Printf(TEXT("%s's wound turns bad: infection."), *S.Name)); }
				if (S.Injury == 3 || S.Injury == 4)
				{
					A.Health -= bTreat ? 5.f : 14.f;
					if (bAdult && (A.Health <= 0.f || Rng.FRand() < (bTreat ? 0.025f : 0.11f))) { SocLog(t, FString::Printf(TEXT("%s died of %s%s."), *S.Name, S.Injury == 3 ? TEXT("infection") : TEXT("fever"), bTreat ? TEXT(" despite the healer") : TEXT(" with no healer to help"))); KillAgent(i, false); continue; }
				}
				if (!bTreat && ((S.Injury == 1 && Rng.FRand() < 0.35f) || (S.Injury == 2 && S.InjuryDays > 8.f) || (S.Injury == 4 && Rng.FRand() < 0.2f))) { S.Injury = 0; SocStory(i, TEXT("Recovered without help.")); }
			}
			// feuds and revenge
			if (Agents.IsValidIndex(S.Grudge) && Agents[S.Grudge].bAlive && Soc.IsValidIndex(S.Grudge) && Soc[S.Grudge].bInit)
			{
				FPTAgent& O = Agents[S.Grudge];
				if (O.Tribe == t && Rng.FRand() < 0.15f && S.Injury == 0)
				{
					const bool bKill = Rng.FRand() < 0.15f;
					SocLog(t, FString::Printf(TEXT("Feud: %s takes revenge on %s%s."), *S.Name, *Soc[S.Grudge].Name, bKill ? TEXT(" and kills them") : TEXT("; both are bloodied")));
					SocStory(i, FString::Printf(TEXT("Took revenge on %s."), *Soc[S.Grudge].Name));
					if (bKill) { SpawnBlood(O.Pos, 1.f, 0.f); KillAgent(S.Grudge, true, i); } else { O.Wounds += 20.f; A.Wounds += 12.f; }
					S.Grudge = INDEX_NONE;
				}
				else if (O.Tribe != t && Tribes.IsValidIndex(O.Tribe) && !S.bSworn) { S.bSworn = true; Tribes[t].Relation[O.Tribe] -= 10.f; SocLog(t, FString::Printf(TEXT("%s swears revenge on the %s."), *S.Name, GS2TribeN[(int32)Tribes[O.Tribe].Tribe])); }
			}
			// the hungry steal
			if (bAdult && A.Hunger > 65.f && Res && Res->GetAmount(Tr, EResourceType::Food) > 6 && Rng.FRand() < 0.2f)
			{
				Res->RemoveResource(Tr, EResourceType::Food, 6); A.Hunger = FMath::Max(0.f, A.Hunger - 40.f);
				if (Guards > 0 && Rng.FRand() < 0.5f) { A.Wounds += 15.f; SocLog(t, FString::Printf(TEXT("%s is caught stealing food by the guards and beaten."), *S.Name)); SocStory(i, TEXT("Caught stealing food.")); S.Respect -= 5.f; }
				else SocLog(t, FString::Printf(TEXT("Food goes missing from the stores. (%s, hungry, says nothing.)"), *S.Name));
			}
		}
		// rock art
		if (Shaman != INDEX_NONE && TS.Art < 4 && S2DayCount - TS.LastArtDay >= 4) { TS.LastArtDay = S2DayCount; TS.Art++; SocLog(t, FString::Printf(TEXT("%s paints %s on the rocks near camp with ochre and charcoal."), *Soc[Shaman].Name, *TS.Spirit)); S2RebuildSites(); }
		// dogs: wolf pups after the taming tech
		int32 NDogs = 0; for (FPTDog& G : Dogs) if (G.bAlive && G.Tribe == t) { ++NDogs; G.Age += 1.f; }
		const bool bKennel = S2SitePos(t, PTB_Kennel, FVector(1e9f)) != FVector(1e9f);
		if (HasTech(t, TEXT("Wolf taming")) && NDogs < (bKennel ? 8 : 4) && Rng.FRand() < 0.3f)
		{ FPTDog G; G.Tribe = t; G.Pos = Tribes[t].Village; G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y); Dogs.Add(G); ++NDogs; SocLog(t, TEXT("The hunters bring home a wolf pup. The children feed it scraps.")); }
		int32 Adult = 0; for (const FPTDog& G : Dogs) if (G.bAlive && G.Tribe == t && G.Age >= 8.f) ++Adult;
		TS.Dogs = NDogs;
		if (Adult > 0 && Res) { Res->AddResource(Tr, EResourceType::Food, Adult * 4); if (Rng.FRand() < 0.25f) SocLog(t, FString::Printf(TEXT("The dogs run down game for the hunters (+%d food)."), Adult * 4)); }
		// faith and morale
		TS.Faith = FMath::Clamp(TS.Faith - 3.f + (S2SitePos(t, PTB_Shrine, FVector(1e9f)) != FVector(1e9f) ? 2.f : 0.f), 0.f, 100.f);
		const float Buff = (TS.Faith - 50.f) * 0.2f + TS.Art * 1.f;
		TS.Morale = FMath::Clamp(TS.Morale + Buff, 0.f, 100.f);
		for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i) if (Agents[i].bAlive && Agents[i].Tribe == t && Soc[i].bInit) Soc[i].Morale = TS.Morale;
		// raids into the chronicle
		const int32 RT = Tribes[t].RaidTarget;
		if (RT != TS.LastRaidTarget) { TS.LastRaidTarget = RT; if (Tribes.IsValidIndex(RT)) { SocLog(t, FString::Printf(TEXT("Our warriors raid the %s."), GS2TribeN[(int32)Tribes[RT].Tribe])); if (TSoc.IsValidIndex(RT)) SocLog(RT, FString::Printf(TEXT("Raiders from the %s attack the camp! The guards take up spears."), GS2TribeN[(int32)Tr])); } }
	}
}

// ---------------- debug / screenshot commands
void UPTEcosystemSubsystem::DebugRitual(int32 t, int32 Kind)
{
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;
	S2Init();
	const FVector V = Tribes[t].Village;
	if (Kind == 1) S2StartRitual(t, 1, S2SitePos(t, PTB_Shrine, V + FVector(-300.f, -1100.f, 0)), 3.f);
	else if (Kind == 3)
	{
		FVector G = S2GraveSpot(t, S2SitePos(t, PTB_Shrine, V) + FVector(-700.f, -500.f, 0)); G.Z = GroundZ(G.X, G.Y); Graves.Add(G); Tribes[t].Burials++;
		if (GraveISM) GraveISM->AddInstance(bGraveMesh ? FTransform(FRotator(0, 30.f, 0), G) : FTransform(FRotator::ZeroRotator, G, FVector(2.f, 1.f, 0.35f)), true);
		S2StartRitual(t, 3, G, 3.f);
	}
	else
	{
		int32 Vic = INDEX_NONE;
		if (Kind == 4)
		{
			for (int32 i = 0; i < Agents.Num() && Vic == INDEX_NONE; ++i) if (Agents[i].bAlive && Agents[i].bCaptive && Agents[i].Tribe == t && !FamChild(i)) Vic = i;
			for (int32 i = 0; i < Agents.Num() && Vic == INDEX_NONE; ++i)
			{
				FPTAgent& C = Agents[i];
				if (C.Tribe != t && IsEligibleAdultForCapture(i))
				{ const int32 FromT = C.Tribe; C.Tribe = t; C.bCaptive = true; C.Mate = INDEX_NONE; C.Pos = V + FVector(300.f, 300.f, 0); C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y); C.Target = C.Pos; Vic = i; CaptiveFrom.Add(i, FromT); if (Soc.IsValidIndex(i)) { Soc[i].CaptiveStatus = EPTCaptiveStatus::Captive; Soc[i].OriginTribe = (int8)FromT; } SocLog(t, FString::Printf(TEXT("Raiders drag home a captive: %s."), *Soc[i].Name)); }
			}
		}
		S2StartRitual(t, 2, Vic != INDEX_NONE ? S2AltarFire(t, S2SitePos(t, PTB_RitualGround, S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0)))) : S2SitePos(t, PTB_RitualGround, S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0))), 3.f, Vic);
	}
}
void UPTEcosystemSubsystem::DebugInjure(int32 t, int32 N)
{
	int32 n = 0;
	for (int32 i = 0; i < Agents.Num() && n < N; ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Tribe != t || A.Species != HumanSpecies || !Soc.IsValidIndex(i) || !Soc[i].bInit || FamChild(i) || Soc[i].Job == EPTJob::Healer || Soc[i].Job == EPTJob::Child || Soc[i].Injury) continue;
		Soc[i].Injury = (uint8)(1 + (n % 4)); Soc[i].InjuryDays = 0.f; A.Wounds = 30.f; Soc[i].LastWounds = 30.f; A.Health = 70.f; ++n;
		SocLog(t, FString::Printf(TEXT("%s is brought to the healer: %s."), *Soc[i].Name, InjuryName(Soc[i].Injury)));
	}
	TSoc[t].Herbs = FMath::Max(TSoc[t].Herbs, 8.f);
}
void UPTEcosystemSubsystem::DebugDogs(int32 t, int32 N)
{
	if (!Tribes.IsValidIndex(t)) return;
	for (int32 k = 0; k < N; ++k) { FPTDog G; G.Tribe = t; G.Age = k == N - 1 ? 2.f : 12.f; G.Pos = Tribes[t].Village + FVector(Rng.FRandRange(-500.f, 500.f), Rng.FRandRange(-500.f, 500.f), 0); G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y); Dogs.Add(G); }
	if (TSoc.IsValidIndex(t)) { TSoc[t].Dogs += N; SocLog(t, FString::Printf(TEXT("%d tamed wolves now live with the tribe as camp dogs."), N)); }
}
void UPTEcosystemSubsystem::DebugRaid(int32 a, int32 b)
{
	if (!Tribes.IsValidIndex(a) || !Tribes.IsValidIndex(b) || a == b) return;
	int32 Sent = 0;
	for (int32 i = 0; i < Agents.Num() && Sent < 7; ++i)
	{
		FPTAgent& R = Agents[i];
		if (!R.bAlive || R.Tribe != a || R.Species != HumanSpecies || R.bFemale || R.AgeDays < Species[R.Species]->MaturityDays) continue;
		R.State = EPTCreatureState::Raid; R.Target = Tribes[b].Village; R.StateTime = 0; R.TargetAgent = INDEX_NONE; ++Sent;
		if (FVector::Dist2D(R.Pos, Tribes[b].Village) > 5000.f) { R.Pos = Tribes[b].Village + (Tribes[a].Village - Tribes[b].Village).GetSafeNormal2D() * 3200.f + FVector(Rng.FRandRange(-400.f, 400.f), Rng.FRandRange(-400.f, 400.f), 0); R.Pos.Z = GroundZ(R.Pos.X, R.Pos.Y); }
	}
	{ extern int32 GPTRaidCount; ++GPTRaidCount; }
	Tribes[a].RaidTarget = b; Tribes[b].Relation[a] -= 20.f;
	if (TSoc.IsValidIndex(b)) SocLog(b, FString::Printf(TEXT("Raiders from the %s attack the camp! The guards take up spears."), GS2TribeN[(int32)Tribes[a].Tribe]));
	if (TSoc.IsValidIndex(a)) { SocLog(a, FString::Printf(TEXT("Our warriors raid the %s."), GS2TribeN[(int32)Tribes[b].Tribe])); TSoc[a].LastRaidTarget = b; }
}
void UPTEcosystemSubsystem::DebugBuild(int32 t, int32 Type, float Dist, float AngDeg, float Progress)
{
	if (!Tribes.IsValidIndex(t)) return; S2Init();
	const float A = FMath::DegreesToRadians(AngDeg);
	PlaceSite(t, Type, Tribes[t].Village + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Dist, AngDeg + 90.f, Progress > 0.f, Progress);
}
void UPTEcosystemSubsystem::DebugGhost(int32 Type, float Dist, float AngDeg)
{
	if (!Tribes.IsValidIndex(UITribe)) return; S2Init();
	PlaceType = Type; bGhostLock = Type >= 0;
	const float A = FMath::DegreesToRadians(AngDeg);
	GhostPos = Tribes[UITribe].Village + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Dist; GhostYaw = AngDeg + 90.f;
	if (Type >= 0) UIPanel = 2;
}

static UPTEcosystemSubsystem* S2Eco(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
static float S2Arg(const TArray<FString>& A, int32 i, float D) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : D; }
static FAutoConsoleCommandWithWorldAndArgs GS2Ritual(TEXT("pt.ritual"), TEXT("pt.ritual <tribe> <1 hunt blessing|2 festival|3 burial|4 festival with captive sacrifice>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugRitual((int32)S2Arg(A, 0, 1), (int32)S2Arg(A, 1, 2)); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Injure(TEXT("pt.injure"), TEXT("pt.injure <tribe> <n>: injure n villagers (bleeding, broken leg, infection, fever)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugInjure((int32)S2Arg(A, 0, 1), (int32)S2Arg(A, 1, 3)); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Dogs(TEXT("pt.dogs"), TEXT("pt.dogs <tribe> <n>: give a tribe n tamed dogs"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugDogs((int32)S2Arg(A, 0, 1), (int32)S2Arg(A, 1, 4)); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Raid(TEXT("pt.raid"), TEXT("pt.raid <attacker> <defender>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugRaid((int32)S2Arg(A, 0, 0), (int32)S2Arg(A, 1, 1)); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Build(TEXT("pt.build"), TEXT("pt.build <tribe> <type 0 hut|1 fire pit|2 drying rack|3 hide frame|4 shrine|5 kennel|6 healer hut> <dist> <angle> [progress 0..1, 0 = pay and let builders build]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugBuild((int32)S2Arg(A, 0, 1), (int32)S2Arg(A, 1, 0), S2Arg(A, 2, 2000.f), S2Arg(A, 3, 0.f), S2Arg(A, 4, 0.f)); }));
bool UPTEcosystemSubsystem::IsPlacementValid(int32 Tribe, int32 Type, const FVector& P, FString* OutReason)
{
	auto Fail = [&](const TCHAR* Why) { if (OutReason) *OutReason = Why; return false; };
	if (!Tribes.IsValidIndex(Tribe) || !PTBuildDefs().IsValidIndex(Type) || !TSoc.IsValidIndex(Tribe)) return Fail(TEXT("Invalid building"));
	const FPTBuildDef& D = PTBuildDefs()[Type];
	if (TSoc[Tribe].Era < D.Era) return Fail(TEXT("Requires higher Era"));
	const FVector V = Tribes[Tribe].Village;
	if (FVector::Dist2D(P, V) > 34000.f) return Fail(TEXT("Out of territory bounds"));
	const float GZ = GroundZ(P.X, P.Y);
	if (Type != PTB_FishingCamp)
	{
		float RD = 1e9f; if (RiverPts.Num()) { const FVector R = NearestRiver(P, &RD); if (RD < 260.f || (RD < 700.f && GZ < R.Z + 15.f)) return Fail(TEXT("Blocked by water")); }
	}
	const float Hx1 = GroundZ(P.X + 160.f, P.Y), Hx2 = GroundZ(P.X - 160.f, P.Y);
	const float Hy1 = GroundZ(P.X, P.Y + 160.f), Hy2 = GroundZ(P.X, P.Y - 160.f);
	const float Slope = FMath::Max(FMath::Abs(Hx1 - Hx2), FMath::Abs(Hy1 - Hy2)) / 320.f;
	if (Slope > 0.44f) return Fail(TEXT("Terrain too steep"));
	const float MinClear = (Type == PTB_Burial || Type == PTB_RitualGround) ? 420.f : 310.f;
	for (const FPTSite& S : Sites) if (FVector::Dist2D(S.Pos, P) < MinClear) return Fail(TEXT("Overlaps existing structure"));
	for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 55.f && FVector::Dist2D(FVector(TreeObs[k].X, TreeObs[k].Y, 0.f), P) < TreeObs[k].Z + 110.f) return Fail(TEXT("Blocked by rock or tree"));
	if (OutReason) OutReason->Reset();
	return true;
}

void UPTEcosystemSubsystem::SetupSicknessDemo()
{
	const int32 t = Tribes.IsValidIndex(UITribe) ? UITribe : 0;
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;
	const FVector V = Tribes[t].Village;
	UIPanel = 0; PlaceType = -1; bPlacementDemoDual = false; HoverDemoSite = INDEX_NONE;
	FVector HHPos = S2SitePos(t, PTB_Healer, FVector(1e9f));
	if (HHPos.X > 1e8f) { HHPos = V + FVector(520.f, 420.f, 0.f); PlaceSite(t, PTB_Healer, HHPos, 145.f, true, 1.f); }
	else { for (FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_Healer) { S.Progress = 1.f; S.bDone = true; HHPos = S.Pos; break; } }
	FVector BPos = S2SitePos(t, PTB_Burial, FVector(1e9f));
	if (BPos.X > 1e8f || FVector::Dist2D(BPos, HHPos) > 1600.f) { BPos = HHPos + FVector(780.f, -260.f, 0.f); PlaceSite(t, PTB_Burial, BPos, 210.f, true, 1.f); }
	else { for (FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_Burial) { S.Progress = 1.f; S.bDone = true; BPos = S.Pos; break; } }
	S2RebuildSites();
	TSoc[t].Herbs = FMath::Max(TSoc[t].Herbs, 24.f);
	TSoc[t].RemediesBrewed = FMath::Max(TSoc[t].RemediesBrewed, 3);
	TSoc[t].HonoredDead = FMath::Max(TSoc[t].HonoredDead, 2);
	int32 Pat = INDEX_NONE, Heal = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != t || !Soc[i].bInit || FamChild(i) || Agents[i].bCaptive) continue;
		if (Soc[i].Job == EPTJob::Healer && Heal == INDEX_NONE) { Heal = i; continue; }
		if (Pat == INDEX_NONE) Pat = i;
		else if (Heal == INDEX_NONE) Heal = i;
	}
	if (Pat != INDEX_NONE)
	{
		Soc[Pat].Injury = 4; Soc[Pat].InjuryDays = 1.f;
		Agents[Pat].Health = 68.f; Agents[Pat].Energy = 38.f;
		Agents[Pat].Pos = HHPos + FVector(-170.f, -150.f, 0.f); Agents[Pat].Pos.Z = GroundZ(Agents[Pat].Pos.X, Agents[Pat].Pos.Y);
		Agents[Pat].Target = Agents[Pat].Pos; Agents[Pat].State = EPTCreatureState::Rest;
		Selected = Pat; SelSet.Reset(); SelSet.Add(Pat); InspectorTab = 0;
		SocLogAt(t, FString::Printf(TEXT("%s is shivering with winter fever and rests at the Healer's Hut."), *Soc[Pat].Name), Agents[Pat].Pos, Pat);
	}
	if (Heal != INDEX_NONE)
	{
		Soc[Heal].Job = EPTJob::Healer; Soc[Heal].Injury = 0;
		Agents[Heal].Pos = HHPos + FVector(-60.f, -210.f, 0.f); Agents[Heal].Pos.Z = GroundZ(Agents[Heal].Pos.X, Agents[Heal].Pos.Y);
		Agents[Heal].Target = Agents[Heal].Pos; Agents[Heal].State = EPTCreatureState::Work;
	}
	const FVector Mid = (HHPos + BPos) * 0.5f;
	ViewPointAt(Mid + FVector(0.f, 0.f, 60.f), 1950.f, 920.f, 38.f, 60.f);
	UE_LOG(LogTemp, Log, TEXT("[PTSickness] demo ready: HealerHut=%s BurialPyre=%s patient=%d healer=%d herbs=%.0f"), *HHPos.ToCompactString(), *BPos.ToCompactString(), Pat, Heal, TSoc[t].Herbs);
}

void UPTEcosystemSubsystem::SetupPlacementDemo(const FString& Mode)
{
	const int32 t = Tribes.IsValidIndex(UITribe) ? UITribe : 0;
	if (!Tribes.IsValidIndex(t)) return;
	const FVector V = Tribes[t].Village;
	UIPanel = 0; Selected = INDEX_NONE; SelSet.Reset(); ClearInspectObj();
	PlaceType = PTB_Hut; bGhostLock = true; GhostYaw = 35.f;
	FVector GoodP = V + FVector(650.f, 650.f, 0.f);
	for (int32 r = 0; r < 16; ++r)
	{
		const float A = r * (2.f * PI / 16.f);
		const FVector Cand = V + FVector(FMath::Cos(A) * 1150.f, FMath::Sin(A) * 1150.f, 0.f);
		if (IsPlacementValid(t, PlaceType, Cand, nullptr)) { GoodP = Cand; break; }
	}
	int32 HovIdx = INDEX_NONE; FVector BadP = GoodP + FVector(460.f, -220.f, 0.f);
	for (int32 si = 0; si < Sites.Num(); ++si) if (Sites[si].Tribe == t && Sites[si].bDone && FVector::Dist2D(Sites[si].Pos, GoodP) < 1900.f) { HovIdx = si; BadP = Sites[si].Pos + FVector(90.f, -70.f, 0.f); break; }
	GhostPos = GoodP; GhostPos.Z = GroundZ(GoodP.X, GoodP.Y);
	BlockedGhostPos = BadP; BlockedGhostPos.Z = GroundZ(BadP.X, BadP.Y);
	FString Why; IsPlacementValid(t, PlaceType, BlockedGhostPos, &Why);
	BlockedGhostReason = Why.IsEmpty() ? FString(TEXT("Overlaps existing structure")) : Why;
	bPlacementDemoDual = true;
	HoverDemoSite = HovIdx;
	const FVector Mid = (GhostPos + BlockedGhostPos) * 0.5f;
	ViewPointAt(Mid + FVector(0.f, 0.f, 40.f), 1900.f, 980.f, 32.f, 60.f);
	UE_LOG(LogTemp, Log, TEXT("[PTPlace] demo ready: valid=%s blocked=%s (%s) hoverSite=%d"), *GhostPos.ToCompactString(), *BlockedGhostPos.ToCompactString(), *BlockedGhostReason, HoverDemoSite);
}

static FAutoConsoleCommand GPTSicknessDemo(TEXT("pt.sickness.demo"), TEXT("Showcase winter fever, Healer's Hut, and Burial Cairn / Funeral Pyre"),
	FConsoleCommandDelegate::CreateLambda([]() { for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.World()) if (auto* E = C.World()->GetSubsystem<UPTEcosystemSubsystem>()) { E->SetupSicknessDemo(); break; } }));
static FAutoConsoleCommandWithWorldAndArgs GPTPlacementDemo(TEXT("pt.placement.demo"), TEXT("Showcase hover highlight and green/red placement ghost tint"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->SetupPlacementDemo(A.Num() ? A[0] : FString()); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Ghost(TEXT("pt.build.ghost"), TEXT("pt.build.ghost <type|-1> <dist> <angle>: show the placement ghost (screenshots)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugGhost((int32)S2Arg(A, 0, 0), S2Arg(A, 1, 1500.f), S2Arg(A, 2, 0.f)); }));
static FAutoConsoleCommandWithWorldAndArgs GS2Res(TEXT("pt.res"), TEXT("pt.res <tribe> <amount>: add wood/stone/hides"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) if (E->GetRes() && E->GetTribes().IsValidIndex((int32)S2Arg(A, 0, 1))) { const ETribe T = E->GetTribes()[(int32)S2Arg(A, 0, 1)].Tribe; const int32 N = (int32)S2Arg(A, 1, 100); E->GetRes()->AddResource(T, EResourceType::Wood, N); E->GetRes()->AddResource(T, EResourceType::Stone, N); E->GetRes()->AddResource(T, EResourceType::Hides, N / 4); } }));

static FAutoConsoleCommandWithWorldAndArgs GS2View(TEXT("pt.s2.view"), TEXT("pt.s2.view <tribe> <0 ritual|1 healer hut|2 dogs|3 latest grave|4 raiders|5 fire pit> <dist> <height> <yaw>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->DebugView((int32)S2Arg(A, 0, 1), (int32)S2Arg(A, 1, 0), S2Arg(A, 2, 1500.f), S2Arg(A, 3, 800.f), S2Arg(A, 4, 0.f)); }));
void UPTEcosystemSubsystem::DebugView(int32 t, int32 What, float Dist, float Height, float Yaw)
{
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;
	const FVector V = Tribes[t].Village; FVector P = V;
	if (What == 0) P = TSoc[t].RitualPos.IsZero() ? V : TSoc[t].RitualPos;
	else if (What == 1) P = S2SitePos(t, PTB_Healer, V);
	else if (What == 2) { for (const FPTDog& G : Dogs) if (G.bAlive && G.Tribe == t) { P = G.Pos; break; } }
	else if (What == 3) { if (Graves.Num()) P = Graves.Last(); }
	else if (What == 4) { for (const FPTAgent& R : Agents) if (R.bAlive && R.State == EPTCreatureState::Raid) { P = R.Pos; break; } }
	else if (What == 5) P = S2SitePos(t, PTB_FirePit, V);
	P.Z = GroundZ(P.X, P.Y);
	ViewPointAt(P, Dist, Height, Yaw, 60.f);
}
static FAutoConsoleCommandWithWorldAndArgs GS2SiteView(TEXT("pt.siteview"), TEXT("pt.siteview <site index, -1 = last> [dist] [height] [yaw offset]: camera on a building site"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) { int32 i = (int32)S2Arg(A, 0, -1.f); if (i < 0) i = E->Sites.Num() - 1; if (E->Sites.IsValidIndex(i)) { const FPTSite& S = E->Sites[i]; E->ViewPointAt(S.Pos, S2Arg(A, 1, 1400.f), S2Arg(A, 2, 250.f), S.Yaw + 180.f + S2Arg(A, 3, 0.f), 150.f); UE_LOG(LogTemp, Log, TEXT("[PTSite] view %d type %d"), i, S.Type); } } }));


// S21: thatch close-up with a person at the door for scale
bool UPTEcosystemSubsystem::PoseAtSite(int32 Si, float DoorAng, float CamDist, float CamYawOff)
{
	if (Si < 0) Si = Sites.Num() - 1; if (!Sites.IsValidIndex(Si)) return false;
	const FPTSite& S = Sites[Si]; const FVector Out = FRotator(0, S.Yaw + DoorAng, 0).Vector();
	const float Rad = S.Type == PTB_GrassHut ? 262.f : 280.f; // S22: grass hut -> stand inside the porch doorway
	FVector Door = S.Pos + Out * (Rad + 35.f); bool bOk = false; const float Z = TraceGround(Door.X, Door.Y, bOk); Door.Z = bOk ? Z : GroundZ(Door.X, Door.Y);
	const int32 HS = SpeciesIndex("Human"); int32 Pick = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (A.bAlive && A.Species == HS && A.Tribe == S.Tribe && A.AgeDays >= Species[HS]->MaturityDays) { Pick = i; break; } }
	if (Pick == INDEX_NONE) return false;
	Posed.Reset(); FPTAgent& A = Agents[Pick];
	A.Pos = Door + FRotator(0, Out.Rotation().Yaw + 90.f, 0).Vector() * (S.Type == PTB_GrassHut ? 0.f : 60.f); A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
	const float CamYaw = Out.Rotation().Yaw + CamYawOff; A.Yaw = CamYaw; Posed.Add(Pick);
	UE_LOG(LogTemp, Log, TEXT("[PTSiteDoor] site %d type %d door %s agent %d"), Si, S.Type, *Door.ToCompactString(), Pick);
	return ViewPointAt(Door, CamDist, 150.f, CamYaw + 180.f, 130.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTSiteDoor(TEXT("pt.sitedoor"), TEXT("pt.sitedoor <site|-1 last> <door angle> [camdist] [cam yaw off]: an adult at a building's door, camera on it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->PoseAtSite((int32)S2Arg(A, 0, -1.f), S2Arg(A, 1, 0.f), S2Arg(A, 2, 700.f), S2Arg(A, 3, 20.f)); }));


// S23: scripted mammoth hunt and butchery (shots + yields). Phase 0: hunters gather around a mammoth near camp; 1: close in and attack;
// 2: the mammoth falls (gore: blood pool); 3: butchery -> meat, fat, bone, tusks, hides into the tribe's stores.
static int32 GPTMamAgent = INDEX_NONE; static FVector GPTMamPos = FVector::ZeroVector; static float GPTMamYaw = 0.f; static bool GPTMamPaid = false;
static TWeakObjectPtr<AStaticMeshActor> GPTMamBody, GPTMamBlood;
static float GPTMamLieZ = 120.f, GPTMamLiePitch = 0.f, GPTMamLieRoll = 88.f; static FAutoConsoleVariableRef CVMamLieR(TEXT("pt.mammoth.lieroll"), GPTMamLieRoll, TEXT("S24: fallen mammoth roll (deg)")); static FAutoConsoleVariableRef CVMamLieZ(TEXT("pt.mammoth.liez"), GPTMamLieZ, TEXT("S24: fallen mammoth height")); static FAutoConsoleVariableRef CVMamLieP(TEXT("pt.mammoth.liepitch"), GPTMamLiePitch, TEXT("S24: fallen mammoth roll onto its side (deg)"));
bool UPTEcosystemSubsystem::MammothHunt(int32 t, int32 Phase, float CamDist, float CamYawOff)
{
	if (!Tribes.IsValidIndex(t) || !GetWorld()) return false;
	const int32 MS = SpeciesIndex("Mammoth"), HS = SpeciesIndex("Human"); if (MS == INDEX_NONE || HS == INDEX_NONE) return false;
	const FVector V = Tribes[t].Village;
	if (Phase == 0 || !Agents.IsValidIndex(GPTMamAgent))
	{
		int32 Best = INDEX_NONE; float BD = 1e30f;
		for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == MS) { const float D2 = FVector::DistSquared2D(Agents[i].Pos, V); if (D2 < BD) { BD = D2; Best = i; } }
		if (Best == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[PTMamHunt] no mammoth")); return false; }
		GPTMamAgent = Best; GPTMamPaid = false;
		FVector P = V + FVector(2600.f, 900.f, 0.f); bool bOk = false; const float Z = TraceGround(P.X, P.Y, bOk); P.Z = bOk ? Z : GroundZ(P.X, P.Y);
		FPTAgent& A = Agents[Best]; A.Pos = P; A.Target = P; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f; A.Yaw = 200.f;
		GPTMamPos = P; GPTMamYaw = A.Yaw;
	}
	const FVector C = GPTMamPos;
	TArray<int32> H;
	for (int32 i = 0; i < Agents.Num() && H.Num() < 7; ++i) { const FPTAgent& A = Agents[i]; if (A.bAlive && A.Species == HS && A.Tribe == t && A.AgeDays >= Species[HS]->MaturityDays) H.Add(i); }
	for (int32 i : Posed) AnimForce.Remove(i);
	Posed.Reset();
	const float Rr = Phase == 0 ? 1250.f : Phase == 1 ? 430.f : Phase == 2 ? 520.f : 330.f;
	const FVector MF = FRotator(0, GPTMamYaw, 0).Vector(), MS2 = FRotator(0, GPTMamYaw + 90.f, 0).Vector();
	for (int32 k = 0; k < H.Num(); ++k)
	{
		const float Ang = GPTMamYaw + CamYawOff + 180.f + 60.f + 240.f * (H.Num() > 1 ? (float)k / (H.Num() - 1) : 0.5f); // leave the camera side open
		FVector P = C + FRotator(0, Ang, 0).Vector() * Rr;
		if (Phase == 3) { static const float Al[7] = { -170.f, -60.f, 50.f, 160.f, -110.f, 10.f, 120.f }; const bool bBelly = k < 4; P = C + MF * Al[k % 7] + MS2 * (bBelly ? 215.f : -255.f); } // S24: butchers kneel along the belly, helpers on the back side
		bool bOk = false; const float Z = TraceGround(P.X, P.Y, bOk); P.Z = bOk ? Z : GroundZ(P.X, P.Y);
		FPTAgent& A = Agents[H[k]]; A.Pos = P; A.Target = P; A.Speed = 0.f; A.StateTime = 0.f;
		A.State = Phase == 1 ? EPTCreatureState::Attack : Phase == 3 ? EPTCreatureState::Work : EPTCreatureState::Rest;
		A.Yaw = (Phase == 3 ? (C + MF * (P - C).Dot(MF) - P) : (C - P)).Rotation().Yaw; Posed.Add(H[k]);
		if (Phase == 1) AnimForce.Add(H[k], (k % 3 == 1) ? 21 /*SpearThrow*/ : 22 /*SpearStab*/); // S24: hunters thrust and throw spears
		else if (Phase == 3) AnimForce.Add(H[k], k < 4 ? 20 /*Butcher: kneel and cut*/ : (k == 4 ? 3 /*Scrape hide*/ : 6 /*Carry meat*/));
		else if (Phase == 2) AnimForce.Add(H[k], k % 2 ? 22 : 0);
	}
	if (Phase == 1 && Agents.IsValidIndex(GPTMamAgent) && Agents[GPTMamAgent].bAlive) { FPTAgent& M = Agents[GPTMamAgent]; M.State = EPTCreatureState::Attack; M.Pos = C; M.Target = C; M.Speed = 0.f; }
	if (Phase >= 2 && Agents.IsValidIndex(GPTMamAgent) && Agents[GPTMamAgent].bAlive && Agents[GPTMamAgent].Species == MS)
	{
		KillAgent(GPTMamAgent, true, H.Num() ? H[0] : INDEX_NONE);
		if (Carcasses.IsValidIndex(LastCarcass) && Carcasses[LastCarcass].Species == MS) Carcasses[LastCarcass].bAlive = false; // drawn by the fallen body below, not the carcass box
		UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Animals/Mammoth/S22/SM_Mammoth.SM_Mammoth"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const float YOff = Species[MS]->MeshYawOffset;
		if (SM) if (AStaticMeshActor* B = GetWorld()->SpawnActor<AStaticMeshActor>(C + FVector(0, 0, GPTMamLieZ), FRotator(GPTMamLiePitch, GPTMamYaw + YOff, 0.f)))
		{ B->SetMobility(EComponentMobility::Movable); B->GetStaticMeshComponent()->SetStaticMesh(SM); B->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); GPTMamBody = B; }
		if (UStaticMesh* PM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
			if (AStaticMeshActor* Bl = GetWorld()->SpawnActor<AStaticMeshActor>(C + FVector(0, 0, 3.f), FRotator(0.f, GPTMamYaw + 20.f, 0.f)))
			{
				Bl->SetMobility(EComponentMobility::Movable); UStaticMeshComponent* SC = Bl->GetStaticMeshComponent(); SC->SetStaticMesh(PM); SC->SetCollisionEnabled(ECollisionEnabled::NoCollision); Bl->SetActorScale3D(FVector(6.5f, 4.2f, 1.f));
				if (UMaterialInterface* BM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))) { UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(BM, Bl); MI->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.028f, 0.0015f, 0.0012f)); MI->SetScalarParameterValue(TEXT("Roughness"), 0.35f); MI->SetScalarParameterValue(TEXT("Specular"), 0.3f); SC->SetMaterial(0, MI); }
				GPTMamBlood = Bl;
			}
		SocLog(t, TEXT("The hunters bring down a woolly mammoth."));
	}
	if (GPTMamBody.IsValid() && Agents.IsValidIndex(GPTMamAgent)) GPTMamBody->SetActorLocationAndRotation(C + FVector(0, 0, GPTMamLieZ), FRotator(GPTMamLiePitch, GPTMamYaw + Species[MS]->MeshYawOffset, GPTMamLieRoll)); // S24: re-apply (tuning)
	if (Phase == 3 && !GPTMamPaid && Res)
	{
		GPTMamPaid = true; const ETribe Tr = Tribes[t].Tribe;
		Res->AddResource(Tr, EResourceType::Food, 600); Res->AddResource(Tr, EResourceType::Fat, 80); Res->AddResource(Tr, EResourceType::Bone, 60); Res->AddResource(Tr, EResourceType::Tusk, 2); Res->AddResource(Tr, EResourceType::Hides, 12);
		SocLog(t, TEXT("Butchery: meat 600, fat 80, bone 60, 2 tusks, 12 hides go to the stores."));
		UE_LOG(LogTemp, Log, TEXT("[PTMamHunt] butchered: food %d fat %d bone %d tusk %d hides %d"), Res->GetAmount(Tr, EResourceType::Food), Res->GetAmount(Tr, EResourceType::Fat), Res->GetAmount(Tr, EResourceType::Bone), Res->GetAmount(Tr, EResourceType::Tusk), Res->GetAmount(Tr, EResourceType::Hides));
	}
	UE_LOG(LogTemp, Log, TEXT("[PTMamHunt] phase %d mammoth %d at %s hunters %d"), Phase, GPTMamAgent, *C.ToCompactString(), H.Num());
	return ViewPointAt(C, CamDist, Phase == 3 ? 380.f : 300.f, GPTMamYaw + CamYawOff, 150.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTMamHunt(TEXT("pt.mammoth.hunt"), TEXT("pt.mammoth.hunt <tribe> <phase 0 gather|1 attack|2 fall|3 butcher> [camdist] [cam yaw off]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = S2Eco(W)) E->MammothHunt((int32)S2Arg(A, 0, 0.f), (int32)S2Arg(A, 1, 0.f), S2Arg(A, 2, 2600.f), S2Arg(A, 3, 30.f)); }));


// S24: find floating meshes (bottom > 3 m above the ground) near a tribe camp: logs [PTFloat] owner / mesh / location
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
static FAutoConsoleCommandWithWorldAndArgs GPTFindFloat(TEXT("pt.findfloat"), TEXT("pt.findfloat <tribe> [radius cm] [min gap cm]: log meshes floating above the ground near a camp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		auto* E = S2Eco(W); if (!E || !W) return;
		const FVector V = E->GetVillage((int32)S2Arg(A, 0, 3.f)); const float R = S2Arg(A, 1, 15000.f), Gap = S2Arg(A, 2, 300.f); int32 N = 0;
		auto Check = [&](const FString& Who, const UStaticMesh* SM, const FTransform& T)
		{
			if (!SM || N > 60) return; const FVector L = T.GetLocation(); if (FVector::DistSquared2D(L, V) > R * R) return;
			const FBox B = SM->GetBoundingBox().TransformBy(T); bool bOk = false; const float G = E->TraceGroundPub(L.X, L.Y, bOk); if (!bOk) return;
			if (B.Min.Z - G > Gap && B.Max.Z - B.Min.Z < 3000.f) { ++N; UE_LOG(LogTemp, Log, TEXT("[PTFloat] %s mesh %s at %s bottom %.0f above ground (height %.0f)"), *Who, *SM->GetName(), *L.ToCompactString(), B.Min.Z - G, B.Max.Z - B.Min.Z); }
		};
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* C = *It; if (!C || C->GetWorld() != W || !C->IsVisible() || !C->GetStaticMesh()) continue;
			const FString Who = (C->GetOwner() ? C->GetOwner()->GetName() : FString(TEXT("-"))) + TEXT(".") + C->GetName();
			if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C)) { const int32 Cn = I->GetInstanceCount(); for (int32 k = 0; k < Cn; ++k) { FTransform T; if (I->GetInstanceTransform(k, T, true)) Check(Who + FString::Printf(TEXT("[%d]"), k), I->GetStaticMesh(), T); } }
			else Check(Who, C->GetStaticMesh(), C->GetComponentTransform());
		}
		UE_LOG(LogTemp, Log, TEXT("[PTFloat] done: %d floating near %s"), N, *V.ToCompactString());
	}));

// S33 demolish: remove a site (done or not), refund half of what was delivered, puff of dust; indices that point past it are fixed up
extern FVector GPTPuffPos; extern float GPTPuffT;
bool UPTEcosystemSubsystem::PTDemolishSite(int32 Si)
{
	if (!Sites.IsValidIndex(Si) || !PTBuildDefs().IsValidIndex(Sites[Si].Type)) return false;
	const FPTSite S = Sites[Si]; const FPTBuildDef& D = PTBuildDefs()[S.Type];
	if (S.Type == PTB_FirePit && CountBuildings(S.Tribe, PTB_FirePit) <= 1) { SocLog(S.Tribe, TEXT("Cannot demolish the tribe's main hearth fire!")); return false; }
	const int32 Tot = FMath::Max(1, D.Wood + D.Stone + D.Hides + D.Grass + D.Poles); const float F = S.bDone ? 0.5f : 0.5f * FMath::Clamp((float)S.Got / Tot, 0.f, 1.f);
	int32 RW = 0, RS = 0, RH = 0, RG = 0, RP = 0;
	if (Res && Tribes.IsValidIndex(S.Tribe)) { const ETribe Tr = Tribes[S.Tribe].Tribe; RW = FMath::FloorToInt(D.Wood * F); RS = FMath::FloorToInt(D.Stone * F); RH = FMath::FloorToInt(D.Hides * F); RG = FMath::FloorToInt(D.Grass * F); RP = FMath::FloorToInt(D.Poles * F);
		if (RW) Res->AddResource(Tr, EResourceType::Wood, RW); if (RS) Res->AddResource(Tr, EResourceType::Stone, RS); if (RH) Res->AddResource(Tr, EResourceType::Hides, RH); if (RG) Res->AddResource(Tr, EResourceType::Grass, RG); if (RP) Res->AddResource(Tr, EResourceType::Poles, RP); }
	if (S.Type >= PTB_Store0 && S.Type <= PTB_StoreLast) // 16 Dec: a pulled-down store spills its contents on the ground; the haulers carry them to another store
		for (FPTStore& St : Stores) if (St.Tribe == S.Tribe && St.Kind == S.Type - PTB_Store0 && !St.bGround && FVector::DistSquared2D(St.Pos, S.Pos) < 80.f * 80.f) { St.bGround = true; St.Cap = FMath::Max(60.f, St.Amount); bStoreDirty = true; }
	Sites.RemoveAt(Si);
	for (FPTSoc& So : Soc) { if (So.Site == Si) So.Site = INDEX_NONE; else if (So.Site > Si) --So.Site; }
	for (auto& O : Orders) if (O.Value.Type == 9) { if (O.Value.Aux == Si) O.Value.Aux = INDEX_NONE; else if (O.Value.Aux > Si) --O.Value.Aux; }
	GPTPuffPos = S.Pos; GPTPuffT = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f; S2Sound(TEXT("SW_PT_Demolish"), S.Pos, 0.9f); PTTrackAudio(TEXT("demolish"));
	SocLog(S.Tribe, FString::Printf(TEXT("The %s is pulled down (back to stores: %d wood, %d stone, %d hides, %d grass, %d poles)."), D.Name, RW, RS, RH, RG, RP));
	if (SelSite == Si) SelSite = INDEX_NONE; else if (SelSite > Si) --SelSite;
	bHutsDirty = true; S2RebuildSites(); RebuildObstacles(); AdvDogsDaily(); AdvBuildingsDaily();
	return true;
}

UStaticMesh* UPTEcosystemSubsystem::PTBuildMesh(int32 k) const { return (k >= 0 && k < PTB_Num && BuildISM[k]) ? BuildISM[k]->GetStaticMesh() : nullptr; }
static FAutoConsoleCommandWithWorldAndArgs GS32Rite(TEXT("pt.rite"), TEXT("pt.rite <tribe> <4 wedding|5 coming of age|6 blood rite|7 healing|8 ancestor vigil> (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = S2Eco(W); if (!E) return; const int32 t = (int32)S2Arg(A, 0, 1), K = (int32)S2Arg(A, 1, 4);
		int32 P1 = INDEX_NONE, P2 = INDEX_NONE; const auto& Ag = E->GetAgents();
		for (int32 i = 0; i < Ag.Num(); ++i) if (Ag[i].bAlive && Ag[i].Tribe == t && E->FamHuman(i) && !E->FamChild(i)) { if (P1 == INDEX_NONE && (K != 4 || !Ag[i].bFemale)) P1 = i; else if (P2 == INDEX_NONE && K == 4 && Ag[i].bFemale) P2 = i; }
		if (E->TSoc.IsValidIndex(t)) E->TSoc[t].Ritual = 0;
		E->S2Rite(t, (uint8)K, P1, K == 4 ? P2 : INDEX_NONE); }));


// Audio & Atmosphere diagnostic command: pt.audio.status
static FAutoConsoleCommandWithWorld GPTAudioStatusCmd(
	TEXT("pt.audio.status"),
	TEXT("Log loaded SW_PT_* sound waves, master volume, ambient loops, spatial campfire distance, and channel play counts"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr;
		if (!E) { UE_LOG(LogTemp, Warning, TEXT("[PTAudio] No ecosystem subsystem")); return; }
		static const TCHAR* Waves[] = {
			TEXT("SW_PT_CampfireLoop"), TEXT("SW_PT_RainLoop"), TEXT("SW_PT_WindLoop"), TEXT("SW_PT_Thunder"),
			TEXT("SW_PT_DogBark"), TEXT("SW_PT_WorkChop"), TEXT("SW_PT_BuildPlace"), TEXT("SW_PT_Demolish"),
			TEXT("SW_PT_CombatHit"), TEXT("SW_PT_RitualDrum"), TEXT("SW_PT_UIClick"), TEXT("SW_PT_UIToast"),
			TEXT("SW_PT_DarkChant"), TEXT("SW_PT_SacrificeDrum")
		};
		int32 Loaded = 0; FString Missing;
		for (int32 k = 0; k < (int32)UE_ARRAY_COUNT(Waves); ++k)
		{
			if (LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Audio/%s.%s"), Waves[k], Waves[k]), nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr) ++Loaded;
			else { if (!Missing.IsEmpty()) Missing += TEXT(","); Missing += Waves[k]; }
		}
		extern int32 GPTOptVol;
		float NearFire = -1.f;
		const FVector Cam = E->GetCamPos();
		for (const FVector& FP : E->GetFirePositions()) { const float D = FVector::Dist(Cam, FP); if (NearFire < 0.f || D < NearFire) NearFire = D; }
		const TCHAR* WName = TEXT("Clear");
		if (UPTWeatherSubsystem* WS = W->GetSubsystem<UPTWeatherSubsystem>())
		{
			static const TCHAR* WN[8] = { TEXT("Clear"), TEXT("Cloudy"), TEXT("Rain"), TEXT("Thunderstorm"), TEXT("Fog"), TEXT("Wind"), TEXT("Snow"), TEXT("Blizzard") };
			WName = WN[FMath::Clamp((int32)WS->GetWeather(), 0, 7)];
		}
		auto Cnt = [](const TCHAR* K) { const int32* V = GPTAudioPlays.Find(FString(K)); return V ? *V : 0; };
		UE_LOG(LogTemp, Log, TEXT("[PTAudio] waves=%d/12%s master_vol=%d%% weather=%s amb(wind=%.2f rain=%.2f river=%.2f birds=%.2f night=%.2f) fires=%d/%d nearest_fire=%.0fcm plays(thunder=%d dog=%d drum=%d work=%d combat=%d build=%d demolish=%d ui_click=%d ui_toast=%d)"),
			Loaded, Missing.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" missing=[%s]"), *Missing),
			GPTOptVol, WName,
			E->GetAmbVol(0), E->GetAmbVol(1), E->GetAmbVol(2), E->GetAmbVol(3), E->GetAmbVol(4),
			E->FireLoopCount(), E->FirePosCount(), NearFire,
			Cnt(TEXT("thunder")), Cnt(TEXT("dog")), Cnt(TEXT("drum")), Cnt(TEXT("work")), Cnt(TEXT("combat")),
			Cnt(TEXT("build")), Cnt(TEXT("demolish")), Cnt(TEXT("ui_click")), Cnt(TEXT("ui_toast")));
	}));