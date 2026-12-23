#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "PTTypes.h"
#include "PTPerson.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UAnimSequence;
class UGroomAsset;
class UGroomComponent;

/** One MetaHuman-built individual (face + body) with its tribe outfit pieces per climate tier. */
USTRUCT(BlueprintType)
struct FPTPersonLook
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETribe Tribe = ETribe::Sapiens;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bFemale = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> Body;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> Face;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> HotTorso;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> HotLegs;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> MildTorso;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> MildLegs;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> ColdTorso;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> ColdLegs;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> Feet;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> Accessory;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<USkeletalMesh> Accessory2;
	/** Hair styles to pick from per individual (MetaHuman grooms). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TSoftObjectPtr<UGroomAsset>> Hairs;
	/** Beards (men); a share of men stay clean-shaven. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TSoftObjectPtr<UGroomAsset>> Beards;
	/** Hair/beard assembled by MetaHuman for this face (groom + binding to its own face mesh). Preferred over Hairs/Beards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UGroomAsset> HairGroom;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<class UGroomBindingAsset> HairBinding;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UGroomAsset> BeardGroom;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<class UGroomBindingAsset> BeardBinding;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UGroomAsset> BrowGroom;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<class UGroomBindingAsset> BrowBinding;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UAnimSequence> RunAnim;
	/** Ground speed (cm/s) the walk/run clips cover at play rate 1, so feet don't slide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float WalkSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RunSpeed = 380.f;
};

UCLASS(BlueprintType)
class PRIMALTRIBES_API UPTPeopleLooks : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "People") TArray<FPTPersonLook> Looks;
	/** Pick a look for a villager; deterministic per seed. Falls back to another tribe of the same sex if the tribe has none yet. */
	const FPTPersonLook* Pick(ETribe Tribe, bool bFemale, uint32 Seed) const;
};

/** Pooled villager visual: MetaHuman body + face + modular outfit slots following the body pose. */
UCLASS()
class PRIMALTRIBES_API APTPerson : public AActor
{
	GENERATED_BODY()
public:
	float KPreg = 0.f; int32 KStump = 0; void SetCondition(float Preg, int32 Stump); // demo: visible pregnancy / lost forearm

	APTPerson();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Face;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Torso;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Legs;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Feet;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Acc;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Acc2;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UGroomComponent> Hair;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UGroomComponent> Beard;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UGroomComponent> Brows;
	int32 AgentIndex = INDEX_NONE;
	FName LookId;
	EOutfitTier Tier = EOutfitTier::Mild;
	/** Apply a look + climate outfit; Seed varies garment tint/wear and accessories per individual. */
	void Apply(const FPTPersonLook& L, EOutfitTier InTier, uint32 Seed, bool bChild);
	void SetMoving(bool bMoving);
	void SetSpeed(float Speed); void SetRank(int32 R); int32 Rank = 0, RankGen = -1; UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> RankProp; /* 17 Dec: regalia - 1 chief, 2 healer, 3 shaman, 4 witch */ void SetWarPaint(bool bOn); void ScalpCover(float Mel, float Red); void ScalpCoverNow(); float ScalpWait = 1.f; bool bScalpDone = true; UPROPERTY(Transient) TObjectPtr<class UDecalComponent> ScalpDecal; bool bWarPaint = false; UPROPERTY(Transient) TArray<TObjectPtr<class UDecalComponent>> PaintDecals;
	/** S8: procedural action layer (chop, knap, sit, sleep, dance ...), see PTPersonAnim. */
	void SetAction(int32 Action, float Rate = 1.f);
	/** Dec 19: drive live MetaHuman facial emotion (0..6) and talking animation (0..1) on adults and children */
	void SetFaceState(uint8 Emotion, float Strength, float Talk);
	bool bAdultFemale = false;
	int32 CurAction = 0; double ActionSince = 0.0; /* S32: when CurAction last changed (prop census) */
	/** step 7: sound cues read off the live pose - bit 1 a foot lands, 2 an axe strike, 4 a knapping blow, 8 a hammer blow (building) */
	int32 SoundEvents(float Dt);
	float StepMinH[2] = { 1e9f, 1e9f }; bool bFootUp[2] = { false, false }; float LastActX = -1.f; int32 LastSndAct = -1;
	/** S9: corpse (death clip held on the last frame) and hit reactions (mannequin clips, same skeleton) */
	void SetDead(bool bDead, int32 Variant = 0);
	/** demo croc scene: play a full-body clip (loop, or hold the last frame) / go back to normal */
	void ScenePlay(class UAnimSequence* A, bool bHold, float Rate = 1.f); void SceneStop();
	void PlayHit(int32 Variant = 0);
	bool bDeadPose = false; float LastHealth = -1.f;
	/** S9: tools and props in hand per action */
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Tool;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Tool2;
	void UpdateProps(int32 Action);
	/** what a carrier holds on the shoulder: 0 nothing, 1 poles/wood, 2 grass bundle, 3 hides, 4 stone, 5 food basket, 6 meat, 7 bones/tusks */
	int32 CarryKind = 0;
	void SetCarryKind(int32 K) { if (K == CarryKind) return; CarryKind = K; if (CurAction == 6) UpdateProps(6); }
	/** demo combat (helpers\combat v1): Mode 0 off, 1 spear, 2 stone club, 3 wooden club, 4 bow + quiver. Returns 1 on an arrow release, 2 on a melee swing. */
	int32 CombatTick(int32 Mode, float Dt, float Speed, int32 Var);
	void CombatOneShot(const TCHAR* Clip);
	/** demo birth pack: pregnancy morph body + garments (PT_Preg_Early/Mid/Late), newborn bundle in the mother's arms */
	void ApplyPregMesh(float G); UPROPERTY(Transient) TObjectPtr<USkeletalMesh> PregOrig[3]; bool bPregMesh = false;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Bundle; void SetBundle(bool bOn); bool bBundleOn = false; bool bNoProps = false;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class USkeletalMeshComponent> BundleSK; void BundleClip(class UAnimSequence* A, bool bLoop); void BundleInArms(const FVector& Fwd); // S30: static bundle carried between the hands, face up and out // S30: animated newborn in the mother's arms (same component space as Body)
	int32 CombatMode = 0; int32 CombatPhase = -1; int32 CombatSwing = 0; float CombatT = 0.f, CombatNext = 1.f;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Weapon;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Quiver;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> BowMesh;
	void ResetHairSim(); // after a teleport (pose, pool reuse): restart strand sim so strands are not flung from the old spot
	void EnsureHair(bool bForce = false);
	/** Child body proportions from age fraction (1 = adult); returns the overall scale to apply on top of the adult stature. */
	float SetKidShape(float F);
	void SetElder(bool bOn); // S28: grey/white hair, thinner limbs
	void SetCrowdLOD(int32 L); int32 CrowdLOD = -1; // S30 perf: face/body/clothes LOD by camera distance (face and body stay matched at the collar)
	void SetWear(float W); float BaseWear = 0.f, KWear = 0.f, KWearApplied = -1.f; // demo: clothing wear/dirt
	bool bBabyHint = false; bool bSummerOn = false; bool bStockyKid = false; // S31: baby (always wrapped), summer outfit applied, Neanderthal/Denisovan kid
	const FPTPersonLook* GetLook() const { return Cur; } void ReScalp() { ScalpCover(HairMel, HairRed); }
private:
	float HairMel = 0.6f; float HairRed = 0.25f; bool bNoBeard = false; bool bKid = false;
	const FPTPersonLook* Cur = nullptr;
	TSoftObjectPtr<UGroomAsset> BrowG; TSoftObjectPtr<class UGroomBindingAsset> BrowB; ETribe FaceTribe = ETribe::Sapiens; // S24: effective brows / face source (Denisovan kids wear a Sapiens child face)
	TSoftObjectPtr<UGroomAsset> HairG; TSoftObjectPtr<class UGroomBindingAsset> HairB; // S18: effective hair (child style or the look's own)
	bool bMovingNow = false;
	int32 LocoMode = 0;
	USkeletalMeshComponent* MakeSlot(const TCHAR* Name);
	void PTPlay(class UAnimSequence* A); void PTRate(float R); void PushShape(); void EnsureAnim();
	UPROPERTY(Transient) TObjectPtr<class UAnimSequence> PendingSeq; float PendingRate = 1.f;
	float KHead = 1.f, KSpine = 1.f, KArm = 1.f, KLeg = 1.f, KGirth = 1.f, KShoulder = 1.f, KKidSlim = 1.f, KSoft = 0.f, KSoftApplied = -1.f;
	float TNeck = 1.f; /* S31b */ float KTorsoW = 1.f, KNeckW = 1.f, KHand = 1.f, KHip = 1.f, KBelly = 1.f, KLimb = 1.f, KNeck = 1.f, KFoot = 1.f, KElderSlim = 1.f; bool bElderLook = false; bool bFaceAged = false; float YoungMel = 0.6f, YoungRed = 0.25f; // S28
	float THead = 1.f, TArm = 1.f, TLeg = 1.f, TFoot = 1.f; // per-tribe proportions (Floresiensis: small head, long arms, short legs, big feet)
};
