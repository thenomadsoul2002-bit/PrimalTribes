#include "PTCreature.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "PTSpeciesData.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "GroomComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

static int32 GPTMamFur = 1; static FAutoConsoleVariableRef CVMamFur(TEXT("pt.mam.fur"), GPTMamFur, TEXT("1 = woolly strand coat on mammoths (0 = bare scan mesh, cheaper)"));

void APTCreature::UpdateFur()
{
	const bool bWant = GPTMamFur && IsMammoth();
	if (!bWant) { if (Fur) { Fur->SetGroomAsset(nullptr, nullptr); Fur->SetVisibility(false); } return; }
	const TCHAR* K = bCalf ? TEXT("Calf") : TEXT("Adult");
	UGroomAsset* G = LoadObject<UGroomAsset>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Mammoth/Fur/Groom_Mammoth_%s.Groom_Mammoth_%s"), K, K), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!G) return;
	// the binding tool numbers its assets (GB_Mammoth_Adult, ..1, ..2): take the one built for this groom + this skeleton
	static TMap<FString, TWeakObjectPtr<UGroomBindingAsset>> BCache;
	UGroomBindingAsset* B = nullptr;
	if (TWeakObjectPtr<UGroomBindingAsset>* C = BCache.Find(K)) B = C->Get();
	if (!B)
	{
		for (const TCHAR* Suf : { TEXT(""), TEXT("1"), TEXT("2"), TEXT("3") })
		{
			const FString N = FString::Printf(TEXT("GB_Mammoth_%s%s"), K, Suf);
			UGroomBindingAsset* X = LoadObject<UGroomBindingAsset>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Mammoth/Fur/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (X && X->GetGroom() == G && X->GetTargetSkeletalMesh() == Body->GetSkeletalMeshAsset()) { B = X; UE_LOG(LogTemp, Log, TEXT("[PTMamFur] %s binding %s"), K, *N); break; }
		}
		BCache.Add(K, B);
		if (!B) UE_LOG(LogTemp, Warning, TEXT("[PTMamFur] no binding for %s - fur not shown"), K);
	}
	if (!B) { if (Fur) Fur->SetVisibility(false); return; }   // an unbound coat would not follow the walk cycle
	if (!Fur)
	{
		Fur = NewObject<UGroomComponent>(this, TEXT("Fur"));
		Fur->SetupAttachment(Body); Fur->RegisterComponent();
		Fur->SetCastShadow(true);
		// the coat's own physics is off: 55k strands x a herd is too heavy; the fur still swings with the body's skinning
		Fur->SimulationSettings.bOverrideSettings = true; Fur->SimulationSettings.SolverSettings.bEnableSimulation = false;
	}
	if (USkeletalMesh* SM = Body->GetSkeletalMeshAsset()) { Body->SkinCacheUsage.Init(ESkinCacheUsage::Enabled, FMath::Max(1, SM->GetLODNum())); Body->MarkRenderStateDirty(); } // bound strands read the body's GPU skin cache
	Fur->SetGroomAsset(nullptr, nullptr); Fur->SetGroomAsset(G, B);   // drop the old binding first (pooled actor may have been the other size)
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Animals/Mammoth/Fur/MI_MammothFur.MI_MammothFur"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Fur->SetMaterial(0, M);
	Fur->SetVisibility(true);
}

APTCreature::APTCreature()
{
	PrimaryActorTick.bCanEverTick = false;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}


static FVector GPTTuskLoc(-9.f, 3.f, 5.f), GPTTuskRot(0.f, 12.f, 90.f); static float GPTTuskScale = 1.6f; static int32 GPTTuskSow = 1;
static FAutoConsoleCommand GPTTuskCmd(TEXT("pt.boar.tusk"), TEXT("pt.boar.tusk <x y z> <pitch yaw roll> [scale] - 17 Dec: tusk placement on the pig_nose bone (new boars)"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) {
	auto F = [&](int32 i, float D) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : D; };
	GPTTuskLoc = FVector(F(0, GPTTuskLoc.X), F(1, GPTTuskLoc.Y), F(2, GPTTuskLoc.Z)); GPTTuskRot = FVector(F(3, GPTTuskRot.X), F(4, GPTTuskRot.Y), F(5, GPTTuskRot.Z)); GPTTuskScale = F(6, GPTTuskScale); }));
static FAutoConsoleCommandWithWorld GPTTuskDbg(TEXT("pt.boar.dbg"), TEXT("17 Dec: log the pig_nose bone axes of the first boar against its body"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) {
	for (TActorIterator<APTCreature> It(W); It; ++It) { USkeletalMeshComponent* B = It->FindComponentByClass<USkeletalMeshComponent>(); if (!B || !B->GetSkeletalMeshAsset() || B->GetSkeletalMeshAsset()->GetName() != TEXT("SK_Pig") || It->IsHidden()) continue;
		const FTransform N = B->GetSocketTransform(TEXT("pig_nose")), H = B->GetSocketTransform(TEXT("pig_-head")); const FVector Fw = (N.GetLocation() - H.GetLocation()).GetSafeNormal();
		UE_LOG(LogTemp, Log, TEXT("[PTTusk] snout dir %s | nose X %s Y %s Z %s | dot fwd X %.2f Y %.2f Z %.2f, up X %.2f Y %.2f Z %.2f | nose-head %.1f cm, scale %s"), *Fw.ToCompactString(), *N.GetUnitAxis(EAxis::X).ToCompactString(), *N.GetUnitAxis(EAxis::Y).ToCompactString(), *N.GetUnitAxis(EAxis::Z).ToCompactString(),
			FVector::DotProduct(N.GetUnitAxis(EAxis::X), Fw), FVector::DotProduct(N.GetUnitAxis(EAxis::Y), Fw), FVector::DotProduct(N.GetUnitAxis(EAxis::Z), Fw), N.GetUnitAxis(EAxis::X).Z, N.GetUnitAxis(EAxis::Y).Z, N.GetUnitAxis(EAxis::Z).Z, FVector::Dist(N.GetLocation(), H.GetLocation()), *N.GetScale3D().ToCompactString());
		break; } }));
// S8: attack clips from the Animal Variety Pack (bite / tusk / antler attack), found beside the species' walk clip by name
static UAnimSequence* PTAttackAnim(UPTSpeciesData* Sp, bool bF)
{
	static TMap<FString, TWeakObjectPtr<UAnimSequence>> Cache;
	const TSoftObjectPtr<UAnimSequence>& Wk = bF && !Sp->FemaleWalkAnim.IsNull() ? Sp->FemaleWalkAnim : Sp->WalkAnim;
	if (Wk.IsNull()) return nullptr;
	const FString Path = Wk.ToSoftObjectPath().GetLongPackageName();
	if (TWeakObjectPtr<UAnimSequence>* C = Cache.Find(Path)) return C->Get();
	FString Dir, Name; Path.Split(TEXT("/"), &Dir, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	FString Animal = Name; Animal.RemoveFromStart(TEXT("ANIM_")); int32 U; if (Animal.FindChar(TEXT('_'), U)) Animal = Animal.Left(U);
	UAnimSequence* Found = nullptr;
	for (const TCHAR* Suf : { TEXT("Bite"), TEXT("attack"), TEXT("AntlersAttack"), TEXT("Attack"), TEXT("FlyingAttack") })
	{
		const FString P = FString::Printf(TEXT("%s/ANIM_%s_%s.ANIM_%s_%s"), *Dir, *Animal, Suf, *Animal, Suf);
		if ((Found = LoadObject<UAnimSequence>(nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet)) != nullptr) break;
	}
	Cache.Add(Path, Found);
	return Found;
}

static UAnimSequence* PickAnim(bool bF, bool bFMesh, const TSoftObjectPtr<UAnimSequence>& Male, const TSoftObjectPtr<UAnimSequence>& Female)
{
	if (bF && bFMesh) { if (UAnimSequence* A = Female.LoadSynchronous()) return A; return nullptr; } // female skeleton: never play male anims on it
	return Male.LoadSynchronous();
}

void APTCreature::Bind(UPTSpeciesData* InSpecies, int32 InAgent, bool bInFemale)
{
	AgentIndex = InAgent;
	if (Species != InSpecies || bFemale != bInFemale)
	{
		Species = InSpecies;
		bFemale = bInFemale;
		CurrentAnim = nullptr;
		USkeletalMesh* Mesh = nullptr;
		if (InSpecies && bFemale && !InSpecies->FemaleSkeletalMesh.IsNull()) Mesh = InSpecies->FemaleSkeletalMesh.LoadSynchronous();
		if (!Mesh && InSpecies) Mesh = InSpecies->SkeletalMesh.LoadSynchronous();
		bDAScan = InSpecies && InSpecies->SkeletalMesh.ToSoftObjectPath().ToString().Contains(TEXT("/Scan/"));
		if (IsMammoth()) if (USkeletalMesh* SM = LoadObject<USkeletalMesh>(nullptr, bCalf ? TEXT("/Game/PrimalTribes/Animals/Mammoth/Scan/SK_Mammoth_Calf.SK_Mammoth_Calf") : TEXT("/Game/PrimalTribes/Animals/Mammoth/Scan/SK_Mammoth_Adult.SK_Mammoth_Adult"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Mesh = SM;
		Body->SetSkeletalMesh(Mesh);
		Body->EmptyOverrideMaterials();
		if (IsCroc())
		{ // the imported croc slots are untextured: the PBR instances from the model's own textures, darkened and wet (same look as the croc attack scene)
			const TArray<FName> Slots = Body->GetMaterialSlotNames();
			for (int32 m = 0; m < Slots.Num(); ++m) { FString N = Slots[m].ToString(); N.RemoveFromStart(TEXT("Nile_Crocodile_"));
				if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Croc/Tex/MI_Croc_%s.MI_Croc_%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetMaterial(Body->GetMaterialIndex(Slots[m]), MI); }
			for (int32 m = 0; m < Body->GetNumMaterials(); ++m) { const FString PN = GetNameSafe(Body->GetMaterial(m));
				if (PN.Contains(TEXT("Body")) || PN.Contains(TEXT("Eyelid"))) if (UMaterialInstanceDynamic* MD = Body->CreateAndSetMaterialInstanceDynamic(m)) { MD->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.045f, 0.05f, 0.04f)); MD->SetScalarParameterValue(TEXT("Wet"), 0.95f); } }
		}
		{ // 17 Dec: wild boar = the pack pig: matte dirty coat, bristles, and a pair of tusks curling up from the snout
			TArray<USceneComponent*> Kids; Body->GetChildrenComponents(false, Kids); for (USceneComponent* K : Kids) if (K && K->ComponentHasTag(TEXT("PTTusk"))) K->DestroyComponent();
			if (Mesh && Mesh->GetName() == TEXT("SK_Pig"))
			{
				static UMaterialInterface* MB = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AnimalVarietyPack/Pig/Materials/M_PigDirty.M_PigDirty"));
				static UMaterialInterface* MH = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AnimalVarietyPack/Pig/Materials/M_PigHairDirty.M_PigHairDirty"));
				for (int32 m = 0; m < Body->GetNumMaterials(); ++m) { const bool bHair = Body->GetMaterialSlotNames().IsValidIndex(m) && Body->GetMaterialSlotNames()[m].ToString().Contains(TEXT("Hair")); if (UMaterialInterface* X = bHair ? MH : MB) Body->SetMaterial(m, X); }
				static UStaticMesh* TM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Animals/Boar/SM_PT_BoarTusk.SM_PT_BoarTusk")); for (UObject* O : { (UObject*)MB, (UObject*)MH, (UObject*)TM }) if (O && !O->IsRooted()) O->AddToRoot(); // 17 Dec: keep them alive between boars (plain static pointers, GC)
				if (TM && (!bFemale || GPTTuskSow)) for (int32 s = -1; s <= 1; s += 2)
				{
					UStaticMeshComponent* T = NewObject<UStaticMeshComponent>(this); T->ComponentTags.Add(TEXT("PTTusk")); T->SetStaticMesh(TM); T->SetCollisionEnabled(ECollisionEnabled::NoCollision); T->SetCastShadow(true);
					T->SetupAttachment(Body, TEXT("pig_nose")); T->RegisterComponent();
					T->SetRelativeLocationAndRotation(FVector(GPTTuskLoc.X, GPTTuskLoc.Y, GPTTuskLoc.Z * s), FRotator(GPTTuskRot.X, GPTTuskRot.Y * s, GPTTuskRot.Z)); /* pig_nose: X along the snout, -Y the top of the snout, Z sideways (logged with pt.boar.dbg) */ T->SetRelativeScale3D(FVector(bFemale ? 0.6f : 1.f) * GPTTuskScale);
				}
			}
		}
		if (InSpecies && PTIsBlenderAnimal(InSpecies->SpeciesId) && Body->GetNumMaterials() <= 1) // Blender animals: baked coat material (keep multi-slot PBR on sculpted Bear/CaveLion)
		{ const FString S = InSpecies->SpeciesId.ToString();
			if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/%s/M_PT_%sSkin.M_PT_%sSkin"), *S, *S, *S), nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetMaterial(0, M); }
		static bool bLogged = false; if (IsMammoth() && !bLogged) { bLogged = true; UE_LOG(LogTemp, Log, TEXT("[PTMam] DA mesh %s scan %d yawoff %.1f scale %s"), *InSpecies->SkeletalMesh.ToSoftObjectPath().ToString(), bDAScan ? 1 : 0, InSpecies->MeshYawOffset, *InSpecies->MeshScale.ToString()); }
	}
	LastHealth = -1.f; OneShotUntil = 0.0;
	UpdateFur();
	SetActorHiddenInGame(false);
}

bool APTCreature::IsCroc() const { return Species && Species->SpeciesId == FName(TEXT("Crocodile")); }
bool APTCreature::IsMammoth() const { return Species && Species->SpeciesId == FName(TEXT("Mammoth")); }
UAnimSequence* APTCreature::MamAnim(const TCHAR* Clip) const
{
	static TMap<FString, TObjectPtr<UAnimSequence>> Cache;
	const FString K = FString::Printf(TEXT("ANIM_Mammoth%s_%s"), bCalf ? TEXT("Calf") : TEXT(""), Clip);
	if (TObjectPtr<UAnimSequence>* F = Cache.Find(K)) return F->Get();
	UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Mammoth/Scan/%s.%s"), *K, *K), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (A) A->AddToRoot(); Cache.Add(K, A); return A;
}
void APTCreature::SetCalf(bool bOn)
{
	if (bOn == bCalf) return; bCalf = bOn; CurrentAnim = nullptr;
	if (USkeletalMesh* SM = LoadObject<USkeletalMesh>(nullptr, bCalf ? TEXT("/Game/PrimalTribes/Animals/Mammoth/Scan/SK_Mammoth_Calf.SK_Mammoth_Calf") : TEXT("/Game/PrimalTribes/Animals/Mammoth/Scan/SK_Mammoth_Adult.SK_Mammoth_Adult"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetSkeletalMesh(SM);
	UpdateFur();
}
void APTCreature::PlayOneShot(const TCHAR* Clip)
{
	UAnimSequence* A = IsMammoth() ? MamAnim(Clip) : nullptr; if (!A || !GetWorld()) return;
	Body->PlayAnimation(A, false); CurrentAnim = A; OneShotUntil = GetWorld()->GetTimeSeconds() + A->GetPlayLength() * 0.95f;
}
void APTCreature::SetVisualState(EPTCreatureState State, float Speed)
{
	if (!Species) return;
	if (IsMammoth())
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const bool bFright = (State == EPTCreatureState::Flee || State == EPTCreatureState::Attack) && LastState != State;
		LastState = State;
		if (State != EPTCreatureState::Dead && Now < OneShotUntil) return;
		if (bFright && Now > TrumpetCool && State != EPTCreatureState::Dead) { TrumpetCool = Now + 25.0; PlayOneShot(TEXT("Trumpet")); if (Now < OneShotUntil) return; }
		const bool bSlideM = StrideSpeed > 14.f; // really moving over the ground: never eat/idle in place while sliding
		const TCHAR* Clip = State == EPTCreatureState::Dead ? TEXT("Fall") : (!bSlideM && (State == EPTCreatureState::Graze || State == EPTCreatureState::EatCarcass || State == EPTCreatureState::Drink)) ? TEXT("Eat") : (State == EPTCreatureState::Attack && Speed < Species->WalkSpeed * 1.6f) ? TEXT("Attack") : Speed > Species->WalkSpeed * 1.6f ? TEXT("Run") : (Speed > 10.f || bSlideM) ? TEXT("Walk") : TEXT("Idle");
		if (!FCString::Strcmp(Clip, TEXT("Walk")) && StrideSpeed > 1.f) // too fast for a natural walk: trot (run clip), with hysteresis
		{
			extern float PTStrideNative(UAnimSequence* A);
			const float WN = PTStrideNative(MamAnim(TEXT("Walk"))) * FMath::Max(0.05f, (float)Body->GetComponentScale().X);
			if (WN > 1.f) { const float R = StrideSpeed / WN; bStrideTrot = R > (bStrideTrot ? 1.5f : 1.9f); if (bStrideTrot) Clip = TEXT("Run"); }
		}
		else bStrideTrot = false;
		if (UAnimSequence* W = MamAnim(Clip)) { if (W != CurrentAnim) { CurrentAnim = W; Body->PlayAnimation(W, State != EPTCreatureState::Dead && FCString::Strcmp(Clip, TEXT("Attack")) != 0); } SyncStride(!FCString::Strcmp(Clip, TEXT("Walk")) || !FCString::Strcmp(Clip, TEXT("Run"))); return; }
	}
	if (IsCroc())
	{ // crocodile clips by behaviour: lurking eyes-up, stalking swim, a lunge to strike, bite-and-hold on a kill, basking on the bank at rest
		static TMap<FString, TObjectPtr<UAnimSequence>> CC;
		auto Clip = [](const TCHAR* N) -> UAnimSequence* { static TMap<FString, TObjectPtr<UAnimSequence>> K; if (TObjectPtr<UAnimSequence>* F = K.Find(N)) return F->Get(); UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Animals/Croc/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); if (A) A->AddToRoot(); K.Add(N, A); return A; };
		const TCHAR* N = State == EPTCreatureState::Dead ? TEXT("A_Croc_Death") : State == EPTCreatureState::Attack ? (Speed > 60.f ? TEXT("A_Croc_Stalk_Swim") : TEXT("A_Croc_Lunge_Strike"))
			: State == EPTCreatureState::EatCarcass ? TEXT("A_Croc_Bite_Hold") : State == EPTCreatureState::Rest ? TEXT("A_Croc_BaskIdle")
			: Speed > 10.f ? (bCrocOnLand ? TEXT("A_Croc_BankWalk") : TEXT("A_Croc_Stalk_Swim")) : (bCrocOnLand ? TEXT("A_Croc_Idle_Blink") : TEXT("A_Croc_Lurk_Submerged"));
		if (UAnimSequence* W = Clip(N)) if (W != CurrentAnim) { CurrentAnim = W; Body->PlayAnimation(W, State != EPTCreatureState::Dead && State != EPTCreatureState::Attack); }
		return;
	}
	UAnimSequence* Want = nullptr;
	const bool bFM = bFemale && !Species->FemaleSkeletalMesh.IsNull();
	if (State == EPTCreatureState::Dead) Want = PickAnim(bFemale, bFM, Species->DeathAnim, Species->FemaleDeathAnim);
	else if (StrideSpeed <= 14.f && (State == EPTCreatureState::Graze || State == EPTCreatureState::EatCarcass || State == EPTCreatureState::Drink)) Want = PickAnim(bFemale, bFM, Species->EatAnim, Species->FemaleEatAnim);
	if (!Want && (State == EPTCreatureState::Attack) && Speed < Species->WalkSpeed * 2.2f) Want = PTAttackAnim(Species, bFemale && bFM);
	if (!Want)
	{
		if (Speed > Species->WalkSpeed * 1.6f) Want = PickAnim(bFemale, bFM, Species->RunAnim, Species->FemaleRunAnim);
		else if (Speed > 10.f || StrideSpeed > 14.f)
		{
			Want = PickAnim(bFemale, bFM, Species->WalkAnim, Species->FemaleWalkAnim);
			// 17 Dec (deer gliding): a fawn / calf keeping up with the herd walks far faster than its short legs allow (rate hit the 2.6 cap and it slid):
			// past ~1.9x the walk clip's natural speed it trots on the run clip instead, as the mammoths already do
			extern float PTStrideNative(UAnimSequence* A);
			const float WN = PTStrideNative(Want) * FMath::Max(0.05f, (float)Body->GetComponentScale().X);
			if (WN > 1.f && Species->Movement != EPTMovement::Air) { bStrideTrot = StrideSpeed / WN > (bStrideTrot ? 1.5f : 1.9f); if (bStrideTrot) if (UAnimSequence* R = PickAnim(bFemale, bFM, Species->RunAnim, Species->FemaleRunAnim)) Want = R; }
			else bStrideTrot = false;
		}
		else Want = PickAnim(bFemale, bFM, Species->IdleAnim, Species->FemaleIdleAnim);
	}
	if (Want && Want != CurrentAnim)
	{
		CurrentAnim = Want;
		Body->PlayAnimation(Want, State != EPTCreatureState::Dead);
	}
	const bool bLoco = Want && State != EPTCreatureState::Dead && (Want == PickAnim(bFemale, bFM, Species->WalkAnim, Species->FemaleWalkAnim) || Want == PickAnim(bFemale, bFM, Species->RunAnim, Species->FemaleRunAnim));
	SyncStride(bLoco && Species->Movement != EPTMovement::Air);
}

// ---- stride sync --------------------------------------------------------------------------------------------
// Each walk/run clip has a natural ground speed: how fast its planted foot travels backwards in component space.
// It is measured once per clip while the clip plays (lowest foot bone = the one on the ground), then the clip's
// play rate is set to (actual ground speed of the actor) / (natural speed x mesh scale), so feet stay planted.
static float GPTStrideOn = 1.f; static FAutoConsoleVariableRef CVStride(TEXT("pt.anim.stride"), GPTStrideOn, TEXT("1 = sync walk/run play rate to real ground speed (no foot sliding)"));
static int32 GPTStrideLog = 0; static FAutoConsoleVariableRef CVStrideLog(TEXT("pt.anim.stridelog"), GPTStrideLog, TEXT("log measured stride speeds"));
struct FPTStrideCal { double Sum = 0.0; int32 N = 0; float Native = 0.f; };
static TMap<TWeakObjectPtr<UAnimSequence>, FPTStrideCal> GPTStrideCal;
static TMap<TWeakObjectPtr<USkeletalMesh>, TArray<FName>> GPTFeet;
float PTStrideNative(UAnimSequence* A) { const FPTStrideCal* C = A ? GPTStrideCal.Find(A) : nullptr; return C ? C->Native : 0.f; }
static const TArray<FName>& PTFeetOf(USkeletalMeshComponent* Body)
{
	USkeletalMesh* SM = Body->GetSkeletalMeshAsset(); static const TArray<FName> None; if (!SM) return None;
	if (const TArray<FName>* F = GPTFeet.Find(SM)) return *F;
	// feet = bones whose reference pose sits within the bottom 7% of the skeleton's height
	const FReferenceSkeleton& RS = SM->GetRefSkeleton(); const int32 NB = RS.GetNum(); TArray<FVector> CS; CS.SetNum(NB);
	float MinZ = 1e9f, MaxZ = -1e9f;
	for (int32 b = 0; b < NB; ++b) { const int32 P = RS.GetParentIndex(b); const FTransform T = P >= 0 ? RS.GetRefBonePose()[b] * FTransform(CS[P]) : RS.GetRefBonePose()[b]; CS[b] = T.GetLocation(); MinZ = FMath::Min(MinZ, CS[b].Z); MaxZ = FMath::Max(MaxZ, CS[b].Z); }
	// the ref pose rotation chain matters for children: recompute with full transforms
	TArray<FTransform> CT; CT.SetNum(NB); MinZ = 1e9f; MaxZ = -1e9f;
	for (int32 b = 0; b < NB; ++b) { const int32 P = RS.GetParentIndex(b); CT[b] = P >= 0 ? RS.GetRefBonePose()[b] * CT[P] : RS.GetRefBonePose()[b]; MinZ = FMath::Min(MinZ, (float)CT[b].GetLocation().Z); MaxZ = FMath::Max(MaxZ, (float)CT[b].GetLocation().Z); }
	// skip the root and its direct children (they sit at ground level but never step); take bones in the bottom 12%,
	// or failing that the 4 lowest limb bones
	MinZ = 1e9f; for (int32 b = 0; b < NB; ++b) if (RS.GetParentIndex(b) > 0) MinZ = FMath::Min(MinZ, (float)CT[b].GetLocation().Z);
	TArray<FName> Out; const float Lim = MinZ + 0.12f * FMath::Max(1.f, MaxZ - MinZ);
	for (int32 b = 0; b < NB; ++b) if (RS.GetParentIndex(b) > 0 && CT[b].GetLocation().Z <= Lim) Out.Add(RS.GetBoneName(b));
	if (Out.Num() < 2)
	{
		TArray<int32> Idx; for (int32 b = 0; b < NB; ++b) if (RS.GetParentIndex(b) > 0) Idx.Add(b);
		Idx.Sort([&](int32 A, int32 B) { return CT[A].GetLocation().Z < CT[B].GetLocation().Z; });
		Out.Reset(); for (int32 k = 0; k < FMath::Min(4, Idx.Num()); ++k) Out.Add(RS.GetBoneName(Idx[k]));
	}
	if (GPTStrideLog) UE_LOG(LogTemp, Log, TEXT("[PTStride] %s feet %d (height %.0f)"), *SM->GetName(), Out.Num(), MaxZ - MinZ);
	return GPTFeet.Add(SM, Out);
}
void APTCreature::SyncStride(bool bLocoClip)
{
	UWorld* W = GetWorld(); if (!W || !Body) return;
	const float Dt = W->GetDeltaSeconds(); const FVector L = GetActorLocation();
	const float Step = FVector::Dist2D(L, StridePrevLoc); StridePrevLoc = L;
	if (Dt > 1e-4f && Step < 2000.f) StrideSpeed = FMath::Lerp(StrideSpeed, Step / Dt, FMath::Clamp(Dt * 6.f, 0.f, 1.f)); // smoothed real ground speed (includes game speed)
	UAnimSequence* A = CurrentAnim.Get();
	if (!bLocoClip || !A || GPTStrideOn <= 0.f) { if (StrideRate != 1.f) { StrideRate = 1.f; Body->SetPlayRate(1.f); } bStrideHavePrev = false; return; }
	FPTStrideCal& Cal = GPTStrideCal.FindOrAdd(A);
	// measure the clip's natural speed from the planted foot (only while visible: the pose does not update off screen)
	if (Cal.N < 90 && Dt > 1e-4f && Body->WasRecentlyRendered(0.2f))
	{
		const TArray<FName>& Feet = PTFeetOf(Body); int32 Lo = INDEX_NONE; float LoZ = 1e9f; FVector LoP = FVector::ZeroVector;
		for (int32 k = 0; k < Feet.Num(); ++k) { const FVector P = Body->GetBoneLocation(Feet[k], EBoneSpaces::ComponentSpace); if (P.Z < LoZ) { LoZ = P.Z; Lo = k; LoP = P; } }
		if (Lo != INDEX_NONE)
		{
			if (bStrideHavePrev && Lo == StrideFoot && StrideRate > 0.05f) { const float v = FVector::Dist2D(LoP, StrideFootPrev) / Dt / StrideRate; if (v > 1.f && v < 3000.f) { Cal.Sum += v; ++Cal.N; } }
			StrideFoot = Lo; StrideFootPrev = LoP; bStrideHavePrev = true;
			if (Cal.N >= 90) { Cal.Native = (float)(Cal.Sum / Cal.N); if (GPTStrideLog) UE_LOG(LogTemp, Log, TEXT("[PTStride] %s natural ground speed %.1f cm/s"), *A->GetName(), Cal.Native); }
		}
	}
	if (Cal.Native <= 1.f) return; // not calibrated yet: keep the current rate
	const float Sc = FMath::Max(0.05f, (float)Body->GetComponentScale().X);
	const float Want = FMath::Clamp(StrideSpeed / (Cal.Native * Sc), 0.15f, 2.6f);
	if (FMath::Abs(Want - StrideRate) > 0.02f) { StrideRate = Want; Body->SetPlayRate(Want); }
	if (GPTStrideLog > 1 && FMath::FRand() < 0.01f) UE_LOG(LogTemp, Log, TEXT("[PTStride] %s %s speed %.0f natural %.0f scale %.2f rate %.2f"), *GetName(), *A->GetName(), StrideSpeed, Cal.Native, Sc, Want);
}

// pt.dbg.feet [secs=3]: for every rendered animal, how far its lowest foot bone sits above (+) or below (-) the ground, per species (finds animals sunk in the ground or floating)
#include "EngineUtils.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
struct FPTFeetStat { double Sum = 0.0; int32 N = 0; float Lo = 1e9f, Hi = -1e9f; int32 Sunk = 0, Float = 0; };
static TMap<FString, FPTFeetStat> GPTFeetSt; static float GPTFeetEnd = 0.f; static FTSTicker::FDelegateHandle GPTFeetH;
static FAutoConsoleCommandWithWorldAndArgs CPTDbgFeet(TEXT("pt.dbg.feet"), TEXT("pt.dbg.feet [secs]: lowest foot vs ground per species for rendered animals"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
{
	if (!W) return; GPTFeetSt.Reset(); const float Secs = A.Num() ? FCString::Atof(*A[0]) : 3.f; GPTFeetEnd = W->GetTimeSeconds() + Secs;
	if (GPTFeetH.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GPTFeetH);
	TWeakObjectPtr<UWorld> WW(W);
	GPTFeetH = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WW](float) -> bool
	{
		UWorld* W = WW.Get(); if (!W) return false;
		for (TActorIterator<APTCreature> It(W); It; ++It)
		{
			APTCreature* C = *It; if (!C || C->IsHidden() || !C->Body || !C->Species || !C->Body->WasRecentlyRendered(0.2f)) continue;
			const TArray<FName>& Feet = PTFeetOf(C->Body); if (Feet.Num() == 0) continue;
			float Lo = 1e9f; FVector LoP = FVector::ZeroVector; for (const FName& F : Feet) { const FVector P = C->Body->GetBoneLocation(F); if (P.Z < Lo) { Lo = P.Z; LoP = P; } }
			FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(PTFeet), false); Q.AddIgnoredActor(C);
			if (!W->LineTraceSingleByChannel(H, LoP + FVector(0, 0, 400), LoP - FVector(0, 0, 1500), ECC_Visibility, Q)) continue;
			if (H.GetActor() && H.GetActor()->IsA<APTCreature>()) continue;
			const float D = Lo - H.ImpactPoint.Z; FPTFeetStat& S = GPTFeetSt.FindOrAdd(C->Species->GetName());
			S.Sum += D; ++S.N; S.Lo = FMath::Min(S.Lo, D); S.Hi = FMath::Max(S.Hi, D); if (D < -10.f) ++S.Sunk; if (D > 25.f) ++S.Float;
		}
		if (W->GetTimeSeconds() < GPTFeetEnd) return true;
		for (const auto& It : GPTFeetSt) UE_LOG(LogTemp, Display, TEXT("[PTFeet] %-28s samples %5d mean %+6.1f cm  min %+6.1f  max %+6.1f  sunk(<-10) %4.1f%%  float(>25) %4.1f%%"), *It.Key, It.Value.N, It.Value.Sum / FMath::Max(1, It.Value.N), It.Value.Lo, It.Value.Hi, 100.f * It.Value.Sunk / FMath::Max(1, It.Value.N), 100.f * It.Value.Float / FMath::Max(1, It.Value.N));
		UE_LOG(LogTemp, Display, TEXT("[PTFeet] species %d"), GPTFeetSt.Num()); GPTFeetH.Reset(); return false;
	}));
}));
