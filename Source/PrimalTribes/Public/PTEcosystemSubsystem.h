#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/Actor.h"
#include "PTTypes.h"
#include "PTCreature.h"
#include "PTPerson.h"
#include "PTSpeciesData.h"
#include "PTEcosystemSubsystem.generated.h"

class UPTSpeciesData;
class UInstancedStaticMeshComponent;
class UPTTimeSubsystem;
class UPTSettlementResourceSubsystem;

/** Holds the instanced meshes the ecosystem draws (one component per species plus carcasses, fish, huts). */
UCLASS(NotPlaceable)
class PRIMALTRIBES_API APTEcosystemVisuals : public AActor
{
	GENERATED_BODY()
public:
	APTEcosystemVisuals();
};

/** Heritable traits (1.0 = species average). */
USTRUCT(BlueprintType)
struct FPTGenes
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Genes") float Size = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Genes") float Strength = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Genes") float Speed = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Genes") float Fertility = 1.f;
};

USTRUCT()
struct FPTNest
{
	GENERATED_BODY()
	FVector Pos = FVector::ZeroVector;
	int32 Species = 0;
	int32 Mother = INDEX_NONE;
	int32 Group = INDEX_NONE;
	int32 Eggs = 0;
	float DaysLeft = 0.f;
	FPTGenes Genes;
	bool bAlive = false;
};

USTRUCT()
struct FPTAgent
{
	GENERATED_BODY()
	int32 Species = 0;
	int32 Group = INDEX_NONE;
	int8 Tribe = -1;          // humans: tribe index
	uint8 Role = 0;           // humans: 0 gatherer, 1 hunter, 2 fisher, 3 water carrier
	bool bAlive = false;
	bool bNear = false;
	FVector Pos = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	FVector Offset = FVector::ZeroVector;
	float Yaw = 0.f;
	float Speed = 0.f;
	EPTCreatureState State = EPTCreatureState::Wander;
	float StateTime = 0.f;
	float Hunger = 20.f, Thirst = 20.f, Energy = 80.f, Fear = 0.f, Health = 100.f;
	float AgeDays = 0.f, LifeDays = 400.f;
	float Scale = 1.f;
	float SimAccum = 0.f;
	float ThinkTimer = 0.f;
	int32 TargetAgent = INDEX_NONE;
	int32 TargetCarcass = INDEX_NONE;
	int32 Carry = 0;
	int32 Creature = INDEX_NONE; // pooled APTCreature
	int32 Person = INDEX_NONE;   // pooled APTPerson (humans)
	bool bFemale = false;
	int32 Mate = INDEX_NONE;       // current partner (monogamous) or harem male
	int32 Mother = INDEX_NONE;     // young follow their mother
	float Pregnant = 0.f;          // game days of gestation left (0 = not pregnant)
	FPTGenes Genes;
	FPTGenes SireGenes;            // father's genes for the current pregnancy
	float TribeMix[4] = { 0, 0, 0, 0 };  // humans: ancestry fractions (hybrids blend traits/looks)
	float SireMix[4] = { 0, 0, 0, 0 };
	bool bCaptive = false;
	uint8 LostLimbs = 0;           // dismemberment: each lost limb slows and weakens
	float Wounds = 0.f;            // bleeding wounds (0..100)
	int32 HumanKills = 0;          // >0: man-eater, returns to settlements
	int32 CarrySpecies = INDEX_NONE; // butchered species being carried home
	float TameProgress = 0.f;      // wild wolves lingering near camp scraps (0..1 -> Camp Dog)
};

USTRUCT()
struct FPTGroup
{
	GENERATED_BODY()
	int32 Species = 0;
	int32 Leader = INDEX_NONE;
	FVector Home = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	float GoalTimer = 0.f;
};

USTRUCT()
struct FPTCarcass
{
	GENERATED_BODY()
	FVector Pos = FVector::ZeroVector;
	float Yaw = 0.f;
	int32 Species = 0;
	float Meat = 0.f;
	float AgeHours = 0.f;
	bool bAlive = false;
	int8 Tribe = -1;      // dead villager's tribe
	bool bClaimed = false; // being buried
	bool bUnderwater = false;
	bool bDismembered = false;
	float RotStage() const { return FMath::Clamp(AgeHours / 96.f, 0.f, 1.f); } // 0 fresh .. 1 bones
};

USTRUCT()
struct FPTFish
{
	GENERATED_BODY()
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	int32 School = 0;
};

USTRUCT()
struct FPTTribeState
{
	GENERATED_BODY()
	ETribe Tribe = ETribe::Sapiens;
	FVector Village = FVector::ZeroVector;
	float Relation[4] = { 0, 0, 0, 0 };
	int32 RaidTarget = -1;
	float RaidTimer = 0.f;
	int32 Births = 0, Deaths = 0, Burials = 0, PredatorKills = 0;
	int32 HutsBurned = 0, Executions = 0, CannibalMeals = 0;
	TArray<FVector> Danger;     // fear memory: places villagers died
	TArray<float> DangerUntil;  // game day index until which it is avoided
};


/** Society layer (jobs, research, chiefs). */
enum class EPTJob : uint8 { None, Hunter, Gatherer, Toolmaker, Builder, Tailor, Healer, Guard, Carer, Shaman, Child, Apprentice };
struct FPTTech { int32 Era; const TCHAR* Name; float Cost; };
struct FPTBuildable { int32 Era; const TCHAR* Name; int32 Wood; int32 Bone; };
enum class EPTBondType : uint8 { Acquaintance = 0, Friend, CloseAlly, Courting, Partner, Rival, BloodFeud, Mentor, Kin };
struct FPTBond { int32 Other = INDEX_NONE; float Affinity = 0.f; EPTBondType Type = EPTBondType::Acquaintance; };
PRIMALTRIBES_API const TCHAR* PTBondTypeName(EPTBondType T);
PRIMALTRIBES_API const TCHAR* PTDogRoleName(uint8 R);
PRIMALTRIBES_API const TCHAR* PTDogRoleDesc(uint8 R);
enum class EPTCaptiveStatus : uint8 { Free = 0, Captive = 1, Thrall = 2, Integrated = 3 };
enum class EPTCaptivePolicy : uint8 { Harsh = 0, Balanced = 1, Lenient = 2 };
enum class EPTCaptiveLabor : uint8 { Hauling = 0, Woodcutting = 1, Quarrying = 2, Gathering = 3, Farming = 4, Construction = 5, Crafting = 6, Count = 7 };
PRIMALTRIBES_API const TCHAR* PTCaptiveStatusName(EPTCaptiveStatus S);
PRIMALTRIBES_API const TCHAR* PTCaptivePolicyName(EPTCaptivePolicy P);
PRIMALTRIBES_API const TCHAR* PTCaptiveLaborName(EPTCaptiveLabor L);
PRIMALTRIBES_API const TCHAR* PTSpiritPathName(uint8 Path);
PRIMALTRIBES_API const TCHAR* PTSpiritPathDesc(uint8 Path);
PRIMALTRIBES_API const TCHAR* PTTenetName(int32 Idx);
PRIMALTRIBES_API const TCHAR* PTTenetDesc(int32 Idx);
PRIMALTRIBES_API int32 PTTenetCost(int32 Idx);
PRIMALTRIBES_API const TCHAR* PTRitualName(int32 Idx);
PRIMALTRIBES_API const TCHAR* PTRitualDesc(int32 Idx);
PRIMALTRIBES_API const TCHAR* PTRitualCostText(int32 Idx);
PRIMALTRIBES_API const TCHAR* PTOmenName(uint8 Omen);
PRIMALTRIBES_API const TCHAR* PTOmenDesc(uint8 Omen);
PRIMALTRIBES_API const TCHAR* PTToolTierName(uint8 Tier);
PRIMALTRIBES_API const TCHAR* PTTrait2Name(uint8 T2);
PRIMALTRIBES_API const TCHAR* PTTrait2Desc(uint8 T2);
struct FPTSoc
{
	bool bInit = false, bWasAlive = false, bAnnounced = false;
	FString Name;
	EPTJob Job = EPTJob::None;
	float Skill[12] = {};
	float Respect = 0.f, Morale = 60.f;
	int32 Mentor = INDEX_NONE; EPTJob MentorJob = EPTJob::None;
	TArray<FString> Story;
	uint8 Injury = 0, Ritual = 0; float InjuryDays = 0.f, LastWounds = 0.f; int32 Grudge = INDEX_NONE, Site = INDEX_NONE; bool bSworn = false;
	// S11 family / social life + Milestone D personality, mood & friendships
	int32 Father = INDEX_NONE, SocWith = INDEX_NONE, CourtWith = INDEX_NONE, Court = 0, GSlot = 0; uint8 SocAct = 0, Gath = 0, GRole = 0; float SocLeft = 0.f; bool bMateApart = false, bLearnt = false;
	uint8 Trait = 0; // 0 Balanced, 1 Brave, 2 Gentle, 3 Diligent, 4 Restless, 5 Wise
	int32 Friend = INDEX_NONE;
	float MoodScore = 60.f;
	uint8 Disability = 0; // Milestone E (adult-only): 0 None, 1 Bad Leg (Limp), 2 Scarred Eye, 3 Maimed Hand
	bool bVeteran = false;
	// Advanced Captive / Thrall fields (strictly adult-only)
	EPTCaptiveStatus CaptiveStatus = EPTCaptiveStatus::Free;
	float Obedience = 35.f;
	float Unrest = 40.f;
	int8 OriginTribe = -1;
	int32 DaysCaptive = 0;
	EPTCaptiveLabor AssignedLabor = EPTCaptiveLabor::Hauling;
	bool bUnderGuard = false;
	// Advanced Core Mechanics: tool tier, durability, secondary survival trait
	uint8 ToolTier = 0;        // 0 Flint, 1 Polished Stone, 2 Bone & Antler, 3 Obsidian & Copper
	float ToolDurability = 100.f;
	uint8 Trait2 = 0;          // 0 None, 1 Hardy, 2 Swift, 3 Devout, 4 Fierce, 5 Skilled Crafter, 6 Stoic
	// Deeper Clan Relationships (strictly wholesome; children only ever Kin/Mentor)
	TArray<FPTBond> Bonds;
	float GriefDays = 0.f;
	FString GriefFor;
	float WorkMul() const { return (Trait == 3 ? 1.15f : (Trait == 4 ? 1.06f : 1.f)) * (Trait2 == 5 ? 1.18f : 1.f) * (ToolDurability < 10.f ? 0.72f : 1.f); }
};
enum class EPTPersonality : uint8 { Balanced = 0, Brave, Gentle, Diligent, Restless, Wise, Count };
PRIMALTRIBES_API const TCHAR* PTPersonalityName(uint8 T);
PRIMALTRIBES_API const TCHAR* PTPersonalityDesc(uint8 T);
PRIMALTRIBES_API const TCHAR* PTStoreCategory(int32 Kind);
struct FPTTribeSoc
{
	int32 Era = 1, Tech = 0, Chief = INDEX_NONE, Priority = 0, Huts = 7, Pop = 0, Kids = 0, Guards = 0, LastFood = -1000;
	float Knowledge = 0.f, KnowMul = 1.f, WarmBonus = 0.f, Morale = 60.f, Warmth = 70.f, BuildProgress = 0.f, Tools = 0.f, Clothing = 0.f;
	bool bFamine = false;
	float HutProg = 0.f; bool bHutPaid = false, bHutWait = false; int32 HutStep = 0; int32 HutPoles = 0, HutGrass = 0, HutHides = 0; // materials carried to the hut being raised (it only rises as far as they allow) // demo fresh start: the hut being built now (index = Huts)
	FString PriorityText, Flavour, CustomClanName;
	TArray<FString> Chronicle;
	float Herbs = 10.f, Faith = 50.f, RitualLeft = 0.f, RitualClock = 0.f; FString Spirit; uint8 Ritual = 0; FVector RitualPos = FVector::ZeroVector;
	int32 Dogs = 0, Art = 0, LastArtDay = -10, LastBlessDay = -1, LastFestDay = -1, LastRaidTarget = -1, RitualVictim = INDEX_NONE, LastDogLogDay = -1; uint8 LastNeed = 0; int32 RitualB = INDEX_NONE, LastDarkDay = -1, LastHealDay = -1, LastAncDay = -1; /* S32 rites by religion */ uint8 Gather = 0; FVector GatherPos = FVector::ZeroVector; float GatherLeft = 0.f, GatherClock = 0.f; int32 GatherLead = INDEX_NONE, GatherN = 0, LastGatherDay = -1, LastFeastDay = -1, LastGamesDay = -1, LastContestDay = -1, LastCouncilDay = -1; bool bVictimDone = false;
	// Advanced Captive / Thrall management
	EPTCaptivePolicy CaptivePolicy = EPTCaptivePolicy::Balanced;
	float RevoltRisk = 0.f;
	float GuardCoverage = 0.f;
	int32 CaptiveCount = 0;
	int32 CaptivesFreed = 0, CaptivesIntegrated = 0, CaptivesEscaped = 0, RevoltsQuelled = 0;
	bool bGuardSweepActive = false;
	float GuardSweepDaysLeft = 0.f;
	// Advanced Religion / Faith
	uint8 SpiritPath = 0;      // 0 Sun & Sky, 1 Earth Mother, 2 Blood of the Hunt, 3 Ancestral Spirits, 4 River & Storm
	uint32 TenetsMask = 0;     // 6 unlockable doctrines
	float Devotion = 60.f;     // spendable faith/devotion points
	float Heresy = 8.f;        // 0..100 schism/heresy risk
	uint8 ActiveOmen = 0;      // 0 None, 1 Blood Moon, 2 Abundant Migration, 3 Warm Sun, 4 Harsh Frost, 5 Whispering Spirits
	float OmenDaysLeft = 0.f;
	uint8 ActiveBuff = 0;      // 1..6 active ritual buff
	float ActiveBuffDaysLeft = 0.f;
	float RitualCooldown[6] = { 0, 0, 0, 0, 0, 0 };
	// Advanced Core Mechanics: tool tier, morale breakdown, grievances
	uint8 TribeToolTier = 0; // 0 Flint, 1 Polished Stone, 2 Bone & Antler, 3 Obsidian & Copper, 4 Star-Metal
	int32 StarMetalOre = 0;
	int32 StarMetalWeapons = 0;
	uint8 ActiveAncestralBoon = 0; // 0 None, 1 Winter Warmth, 2 Hunt Luck +20%, 3 Bountiful Harvest +25% Food
	float FestivalDaysLeft = 0.f;
	uint8 LastFestivalKind = 0; // 0 Solstice, 1 Harvest, 2 Blood Eclipse
	float MoraleShelter = 0.f, MoraleFood = 0.f, MoraleWarmth = 0.f, MoraleFaith = 0.f, MoraleSafety = 0.f, MoralePolicy = 0.f;
	int32 ActiveGrievance[4] = { 0, 0, 0, 0 };
	float TributeCooldown[4] = { 0, 0, 0, 0 };
	// Milestone W: sickness, healer hut remedies & burial cairn morale tracking
	int32 SickCount = 0, CuredCount = 0, HonoredDead = 0, RemediesBrewed = 0;
};
struct FPTCaravan
{
	bool bActive = false;
	bool bSlaver = false;
	int32 TargetTribe = 0;
	FVector Pos = FVector::ZeroVector;
	float DaysLeft = 0.f;
	FString Name;
	int32 StockTools = 6;
	int32 StockHerbs = 12;
	int32 StockHides = 18;
	int32 StockSmokedFood = 45;
	int32 StockExotic = 3;
	int32 ThrallsForSale = 2;
	bool bDealtWithSlaver = false;
};

enum EPTGather : uint8 { PTG_None, PTG_Fire, PTG_Feast, PTG_Games, PTG_Contest, PTG_Council, PTG_Welcome, PTG_ComingOfAge, PTG_Dance, PTG_Num };
enum EPTBuild : int32 { PTB_Hut, PTB_FirePit, PTB_DryRack, PTB_HideFrame, PTB_Shrine, PTB_Kennel, PTB_Healer, PTB_GrassHut,
	PTB_Store0, PTB_StoreLast = PTB_Store0 + 7, /* built stores: meat, wood, stone, hides, fish, bone, grass, tools (store kind = Type - PTB_Store0) */
	PTB_RitualGround, PTB_Burial, PTB_Palisade, PTB_Gate, PTB_Workshop, PTB_StoryCircle, PTB_ArtRock, PTB_DarkAltar,
	PTB_WolfKennel, PTB_CaptiveStockade, PTB_RootCellar, PTB_Tannery, PTB_Megalith, PTB_Watchtower, PTB_FishingCamp, PTB_GrainPlot, PTB_LivestockPen, PTB_PotteryKiln, PTB_RockArt, PTB_Num };
constexpr int32 PTB_HealerHut = PTB_Healer;
constexpr int32 PT_PARTS = 19; // meshes the composite buildings are assembled from (PTBuildings.cpp)
struct FPTBuildDef { const TCHAR* Name; int32 Era; int32 Wood, Stone, Hides; float Work; int32 Grass = 0, Poles = 0; };
struct FPTSite { int32 Tribe = 0, Type = 0; FVector Pos = FVector::ZeroVector; float Yaw = 0.f, Progress = 0.f; bool bDone = false; int32 Got = 0; bool bWaiting = false; int32 Stage = 0; float Condition = 100.f; bool bRepairing = false; bool bPaused = false; };
struct FPTDog { int32 Tribe = 0, Follow = INDEX_NONE; FVector Pos = FVector::ZeroVector, Target = FVector::ZeroVector; float Yaw = 0.f, Age = 0.f, BarkCd = 0.f, WarnCd = 0.f, Think = 0.f, Speed = 0.f; bool bAlive = true, bWarning = false; uint8 Role = 0; /* 0 Hunting, 1 Watchdog, 2 Hearth */ float Loyalty = 85.f, Health = 100.f; };
PRIMALTRIBES_API const TArray<FPTBuildDef>& PTBuildDefs();
struct FPTIntroShot { int32 Kind; int32 Tribe; float Dur; const TCHAR* Title; const TCHAR* Line; };
PRIMALTRIBES_API const TArray<FPTIntroShot>& PTIntroShots();
class USkeletalMeshComponent; class UStaticMeshComponent; class USoundBase; class USoundAttenuation; class UAudioComponent;
PRIMALTRIBES_API const TCHAR* PTJobName(EPTJob J);
PRIMALTRIBES_API const TCHAR* PTEraName(int32 E);
PRIMALTRIBES_API const TArray<FPTTech>& PTTechs();
PRIMALTRIBES_API const TArray<FPTBuildable>& PTBuildables();
/** S7 resource logistics: a physical store (or a loose ground pile) of one kind: 0 food, 1 wood, 2 stone/flint, 3 hides. */
struct FPTStore { int32 Tribe = 0, Kind = 0; FVector Pos = FVector::ZeroVector; float Amount = 0.f, Cap = 300.f, Spoiled = 0.f, Preserved = 0.f, SpoilRate = 0.f; bool bGround = false, bClaimed = false; };
/** S7 direct-control order. Type: 0 move,1 chop,2 gather,3 hunt,4 attack,5 mine,6 water,7 butcher,8 fire,9 build,10 heal,11 tame,12 haul. */
struct FPTOrder { int32 Type = 0, Agent = INDEX_NONE, Aux = INDEX_NONE, Phase = 0, Store = INDEX_NONE, CarryKind = -1, CarryAmt = 0, CarrySub = 0; FVector Pos = FVector::ZeroVector; float T = 0.f, Work = 0.f; int32 Mood = 0; bool bDefending = false; };
class UInstancedSkinnedMeshComponent; class UStaticMesh;
struct FPTTree { int32 Kind = 0, Id = -1, Obs = -1; FVector Pos = FVector::ZeroVector, FallDir = FVector::ZeroVector; float Scale = 1.f, Yaw = 0.f, FallT = 0.f; bool bThud = false, bGone = false; FTransform Base; };
PRIMALTRIBES_API const TCHAR* PTOrderName(int32 T);
PRIMALTRIBES_API const TCHAR* PTStoreName(int32 K);

/** 20 Dec: universal click-to-inspect object (world objects, resource nodes, props, terrain & water). Kind: 1 Tree, 2 Rock, 3 Berry, 4 Herb, 5 Stockpile, 6 Crater, 7 Caravan, 8 Raft, 9 Prop, 10 Water, 11 Terrain, 12 Carcass, 13 Plant */
struct FPTInspectObj
{
	bool bActive = false; uint8 Kind = 0; FString Name, Subtitle, StateText, InfoText;
	FVector Pos = FVector::ZeroVector; float Radius = 140.f; TArray<TPair<FString, FString>> Yields;
	bool bHarvestable = false; int32 RefIndex = INDEX_NONE; bool bPinned = false; float DistCamp = 0.f; TArray<FString> Extra;
};

/**
 * Self-running ecosystem: every animal, fish school, bird flock and AI tribe lives here as cheap data.
 * Runs in game worlds regardless of the player; agents far from the camera are simulated at a low rate,
 * near ones every frame and drawn as instances (or pooled skeletal APTCreature actors when rigged meshes exist).
 */
UCLASS()
class PRIMALTRIBES_API UPTEcosystemSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Ecosystem") float NearRadius = 40000.f;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") float RenderRadius = 150000.f;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") float NearSkeletalRadius = 40000.f;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") int32 MaxSkeletalActors = 400;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") float FarStepSeconds = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") int32 FishCount = 700;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") int32 VillagersPerTribe = 22;
	/** Desperate (famine) tribes may eat the dead. */
	UPROPERTY(EditAnywhere, Category = "Ecosystem") bool bAllowFamineCannibalism = true;
	/** Tribes may execute or sacrifice captives at rituals or in famine. */
	UPROPERTY(EditAnywhere, Category = "Ecosystem") bool bAllowRitualKilling = true;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") int32 MaxBloodDecals = 400;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bStarted; }

	UFUNCTION(BlueprintPure, Category = "Ecosystem") int32 GetPopulation(FName SpeciesId) const;
	UFUNCTION(BlueprintCallable, Category = "Ecosystem") FString GetStatsString() const;
	/** Points a temporary camera at the nearest living agent of a species (screenshots / debugging). */
	UFUNCTION(BlueprintCallable, Category = "Ecosystem") bool ViewSpecies(FName SpeciesId, float Distance, float Height, int32 Nth = 0);
	UFUNCTION(BlueprintCallable, Category = "Ecosystem") bool ViewPoint(FVector Location, float Distance, float Height, float YawDeg);
	bool ViewPointAt(FVector Location, float Distance, float Height, float YawDeg, float LookZ);
	void ViewSpecies(FName Id, int32 Nth, float Dist, float H, float YawOff); // animals: pt.view.sp
	TArray<FVector> BerryPos, HerbPos; TArray<int32> BerryTribe, HerbTribe; bool bPlantsPlaced = false; void JobsAudit(); void PlaceVillageGrass(bool bForce = false); // step 2: gathering plants placed around each camp
	/** storage: goods move through the store piles. Builders haul materials store -> site; meals are fetched from the food store and eaten at the fire. */
	struct FPTFetch { int32 Site = INDEX_NONE; EResourceType Res = EResourceType::Wood; int32 Amt = 0; };
	TSet<int32> HutCrew; // fresh start: the adults raising the hut (carrying its materials and lashing the frame) until it stands
	TMap<int32, FPTFetch> HutFetch; // fresh start: carriers bringing poles / grass / hides from the stores to the hut being raised
	int32 CarryVisual(int32 I) const; // what a person visibly carries (APTPerson::CarryKind)
	bool HutNeed(int32 t, EResourceType& OutRes, int32& OutLeft) const; float HutAllowed(int32 t) const;
	void StageVisuals(); void ViewBuild(int32 t, float Dist, float H, float Yaw); void TeensLog(); void WhereLog(int32 i); void StartCheckLog(); AActor* PersonActorOf(int32 i) const { return Agents.IsValidIndex(i) && PersonPool.IsValidIndex(Agents[i].Person) ? (AActor*)PersonPool[Agents[i].Person].Get() : nullptr; } void TeensMake(int32 t, int32 N); // staged construction: delivered material piles, poles going up one by one, covering band by band
	TMap<int32, FPTFetch> Fetch; TMap<int32, float> EatUntil; TSet<int32> MealHeld;
	int32 StatDeliver = 0, StatMeals = 0, StatHauled = 0, StatTakeFood = 0;
	FVector StorePos(int32 Tribe, int32 Kind) const; FVector FireSeat(int32 Tribe, int32 I) const;
	static int32 StoreKindOf(EResourceType R) { return R == EResourceType::Food ? 0 : R == EResourceType::Stone || R == EResourceType::Flint ? 2 : R == EResourceType::Hides || R == EResourceType::CrocSkin ? 3 : R == EResourceType::Fish ? 4 : R == EResourceType::Bone || R == EResourceType::Tusk || R == EResourceType::TeethClaws ? 5 : R == EResourceType::Grass ? 6 : 1; } /* S32: 0 food 1 wood 2 stone 3 hides 4 fish 5 bone 6 grass 7 tools */
	bool SiteNeed(int32 Site, EResourceType& OutRes, int32& OutLeft) const;
	void StoreAudit(); void LifeAudit(); FVector CampFire(int32 t) const; int32 FireLoopCount() const;
	float TotalPreservedFood(int32 Tribe) const; float TotalFreshFood(int32 Tribe) const;
	bool TriggerLivingEvent(const FString& What); int32 FirePosCount() const { return FirePos.Num(); } const TArray<FVector>& GetFirePositions() const { return FirePos; } FVector GetCamPos() const { return CamPos; } float GetAmbVol(int32 k) const { return (k >= 0 && k < 5) ? AmbVol[k] : 0.f; } // step 5: where the villagers are by hour (eating, at the fire, in huts, asleep)
	bool ViewMammothCalf(float Dist, float YawOff); // demo
	bool ViewAmbient(FName Id, float Dist, float H, float YawOff, int32 Count); // demo close-ups
	bool bRealHut = false;
	UFUNCTION(BlueprintCallable, Category = "Ecosystem") void ReleaseView();
	/** Screenshot helper: gather villagers of a tribe into a posed group in the open near the village and frame them. Mode 0 = adults, 1 = family (man, woman, children). */
	UFUNCTION(BlueprintCallable, Category = "Ecosystem") bool PoseGroup(int32 Tribe, int32 Count, int32 Mode, float Yaw);
	int32 FindWalker(int32 Tribe) const;
	TSet<int32> Posed;
	/** demo croc scene (PTCroc.cpp): pt.attack croc villager|deer. Scripted = agents whose person actor the scene animates (visual sync skips them). */
	TSet<int32> Scripted; bool CrocAttack(int32 Tribe, int32 Kind, bool bEscape); bool CrocAttackLive(int32 CrocIdx, int32 VictimIdx); bool CrocSceneActive() const; bool CrocTick(float Dt); void CrocEnd(); void CrocCam(FVector Focus, float Dist, float Dt, bool bCut); bool DemoCondition(int32 Tribe, int32 Kind, float Dist, float Yaw);
	/** S8 action animation: which procedural action a person plays now (PTPersonAnim), forced by pt.anim for close-ups. */
	int32 PersonAction(int32 I); bool WorkFocus(int32 I, int32 Act, FVector& F); int32 RitualAction(int32 I); void FaceWork(float Dt); // 16 Dec: people turn to face what they work on
	/** Work animation that matches the person's job and what is physically next to them (fire, bush, river, site, carcass). */
	int32 WorkAction(int32 I, float Now);
	bool NearFire(const FVector& P, float R) const;
	TMap<int32, int32> AnimForce; TSet<int32> BabyMothers; float BabyT = 0.f;
	TMap<int32, float> SwimSurf; // people / animals in water deeper than they stand: agent -> water surface Z (swim pose)
	float WaterDepthAt(const FVector& P, float GroundZ, float* OutSurf = nullptr) const;
	void SwimTest(FName Id, float Dist, float H);
	/** S9: dead villagers stay as posed bodies (death clip) on their carcass until buried, eaten or rotten. carcass -> person actor */
	TMap<int32, class APTPerson*> CorpsePersons;
	void DebugKill(int32 I) { if (Agents.IsValidIndex(I)) KillAgent(I, true, INDEX_NONE); }
	FPTAgent* DebugAgent(int32 I) { return Agents.IsValidIndex(I) ? &Agents[I] : nullptr; }
	FString SpeciesNameDbg(int32 S) const { return Species.IsValidIndex(S) && Species[S] ? Species[S]->SpeciesId.ToString() : FString(TEXT("?")); }
	int32 NumAgentsDbg() const { return Agents.Num(); } int32 JobOf(int32 I) const { return Soc.IsValidIndex(I) && Soc[I].bInit ? (int32)Soc[I].Job : -1; }
	class APTPerson* DebugPerson(int32 P) const;
	float TraceGroundPub(float X, float Y, bool& bOk) const { return TraceGround(X, Y, bOk); } // S24
	FVector GetVillage(int32 Tribe) const { return Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector; }
	FVector GetLatestKill() const { return LastKillPos; }
	// --- society / UI access
	TArray<FPTSoc> Soc;
	TArray<FPTTribeSoc> TSoc;
	int32 Selected = INDEX_NONE, UITribe = 1, UIPanel = 0;
	bool bShowUI = true;
	void UISelect(int32 Tribe, int32 N);
	void DebugSetEra(int32 Tribe, int32 Era);
	void DebugSocDay();
	void SelectNearestRay(const FVector& O, const FVector& Dir);
	int32 SocHutEra(int32 Tribe) const;
	int32 SocHutCount(int32 Tribe) const;
	int32 FindSpeciesNear(FName Id, int32 Nth, int32 Tribe) const;
	const TArray<FPTAgent>& GetAgents() const { return Agents; }
	const TArray<FPTTribeState>& GetTribes() const { return Tribes; }
	const UPTSpeciesData* GetHumanData() const { return Species.IsValidIndex(HumanSpecies) ? Species[HumanSpecies].Get() : nullptr; }
	UPTSettlementResourceSubsystem* GetRes() const { return Res; }
	UPTTimeSubsystem* GetTime() const { return Time; }
	const UPTSpeciesData* GetSpeciesData(int32 S) const { return Species.IsValidIndex(S) ? Species[S].Get() : nullptr; } float PTGroundZ(float X, float Y) { return GroundZ(X, Y); } // S31
	const TArray<FVector>& GetRiverPts() const { return RiverPts; } FBox2D GetBounds() const { return Bounds; } // S31 minimap
	class UPTWeatherSubsystem* GetWeather() const { return Weather; }
	FVector GetLatestHumanKill() const { return LastHumanKillPos; }
	// --- S2: building placement, medicine, culture, dogs
	TArray<FPTSite> Sites; TArray<FPTDog> Dogs;
	int32 PlaceType = -1; FVector GhostPos = FVector::ZeroVector; float GhostYaw = 0.f; bool bGhostLock = false; TArray<FBox2D> BuildRows;
	bool IsPlacementValid(int32 Tribe, int32 Type, const FVector& P, FString* OutReason = nullptr);
	bool bPlacementDemoDual = false; FVector BlockedGhostPos = FVector::ZeroVector; FString BlockedGhostReason; int32 HoverDemoSite = INDEX_NONE;
	void SetupSicknessDemo(); void SetupPlacementDemo(const FString& Mode);
	bool PlaceSite(int32 Tribe, int32 Type, const FVector& P, float Yaw, bool bFree = false, float Progress = 0.f);
	bool PTDemolishSite(int32 Si); void DebugCaptive(int32 Tribe, int32 N); void DebugRelation(int32 A, int32 B, float V); void DebugTribeEvents(int32 N); void DebugFuneral(int32 Tribe); int32 RankOf(int32 i) const; int32 ChiefHutSite(int32 t) const; float HutK(const FPTSite& S) const; /* 17 Dec: the chief's lodge */ /* 17 Dec: 0 none, 1 chief, 2 healer, 3 shaman, 4 witch (shaman of a dark faith) */ bool PlayerDiplo(int32 B, int32 Kind, int32 OK, int32 ON, int32 AK, int32 AN, FString& Out); /* 16 Dec: trade screen - 0 trade, 1 gift, 2 alliance, 3 feud */ TSet<int64> Allies; class UStaticMesh* PTBuildMesh(int32 k) const; bool PTSaveSlot(const FString& Slot); bool PTLoadSlot(const FString& Slot); // S31 save games
	bool CanAfford(int32 Tribe, int32 Type) const;
	bool HasTech(int32 Tribe, const TCHAR* Name) const;
	static const TCHAR* InjuryName(uint8 I);
	static const TCHAR* DisabilityName(uint8 D);
	// --- S11 family life and tribe gatherings (PTFamily.cpp)
	void FamilyTick(float Dt); void FamGatherMove(float Dt); bool FamilyThink(int32 I, float Hour); int32 SocialAction(int32 I);
	void StartGather(int32 Tribe, uint8 Kind, const FVector& P, float Hours, int32 Lead = INDEX_NONE); void EndGather(int32 Tribe); static const TCHAR* GatherName(uint8 K);
	bool FamHuman(int32 I) const; bool FamChild(int32 I) const; bool FamElder(int32 I) const; int32 FamFather(int32 I) const; FString FamName(int32 I) const; bool FamRelated(int32 A, int32 B) const;
	void FamRelatives(int32 I, TArray<int32>& Out, bool bAlive) const; FVector FamHome(int32 I) const;
	FVector HutSpot(int32 Tribe, int32 h, float* OutAng = nullptr, float* OutSize = nullptr) const;
	/** Size of a tribe's buildings and camp layout relative to full-size people (Floresiensis build to their own ~1 m height; pt.flo.buildscale). */
	float TribeBuildScale(int32 Tribe) const;
	void PickFocus();
	/** Tribe whose village is nearest to P (within MaxDist), or INDEX_NONE. */
	int32 TribeNear(const FVector& P, float MaxDist = 6000.f) const;
	bool PoseAtHut(int32 Tribe, int32 h, float CamDist, float CamYawOff);
	bool PoseStoryRing(int32 Tribe, int32 Count, float Radius, float CamDist, float CamH, float YawOff); // S27
	bool PoseAgeLineup(int32 Tribe, int32 Mode, float Dist, int32 Skip = 0);
	bool ViewFight(int32 Kind, float Dist, float H, float YawOff); // demo combat proof
	bool BattleDemo(int32 A, int32 B, int32 N); bool ViewBattle(int32 Mode, float Sc); bool BattleCamUpdate(bool bPick); bool HuntDemo(int32 T); void BattleTick(float Dt); bool PTFightMan(int32 i, int32 t) const; void PTPlaceAgent(int32 i, const FVector& P, float Yaw); // S30 staged battle/hunt
	bool BirthDemo(int32 Tribe); void BirthDemoTick(float Dt); // demo birth pack: late belly -> labour in the hut (off screen) -> present the newborn at the door, the women cheer // S27 ages
	bool PoseKidShot(int32 Tribe, float AgeFrac, float CamDist, float YawOff); // S26
	bool PoseFamilyInHut(int32 Tribe, int32 h, float CamIn, float CamYawOff, float CamH); // S25: family of 4-5 inside a styled hut, camera inside
	bool MammothHunt(int32 Tribe, int32 Phase, float CamDist, float CamYawOff); // S23: scripted mammoth hunt / butchery (0 gather, 1 attack, 2 fall, 3 butcher)
	bool PoseAtSite(int32 Site, float DoorAng, float CamDist, float CamYawOff); // S21: adult at a building door (grass hut close-up) // S14 test: an adult at the hut door for scale // S14: hut centre on the village ring
	void PlayerGather(int32 Tribe, int32 Kind, float Hours); FVector FamOpenSpot(int32 Tribe, const FVector& Pref) const; void FamInfo(int32 Tribe);
	TSet<int32> FamAlive, FamKids; bool bFamInit = false, bFamAuto = true; float FamAcc = 0.f, FamLastHour = 0.f;
	void DebugRitual(int32 Tribe, int32 Kind); void DebugInjure(int32 Tribe, int32 N); void DebugDogs(int32 Tribe, int32 N); void DebugRaid(int32 A, int32 B);
	void DebugBuild(int32 Tribe, int32 Type, float Dist, float AngDeg, float Progress); void DebugGhost(int32 Type, float Dist, float AngDeg); void DebugView(int32 Tribe, int32 What, float Dist, float Height, float Yaw);
	// --- S3 front end: 0 intro, 1 menu, 2 playing, 3 paused
	int32 UIMode = 0, MenuPage = 0, MenuHover = -1, IntroShot = 0; float IntroT = 0.f, MenuT = 0.f; bool bHowTo = false, bFrontInit = false, bIntroHowl = false;
	TArray<FBox2D> MenuRows;
	// demo fresh start (GPTStartFresh): pick a camp site, 15 people, materials for 2 huts + a fire; the camp grows by itself
	int32 PickKind = 1; FVector PickSpot = FVector::ZeroVector; bool bPickValid = false; FString PickWhy; bool bFreshSites = false; float FreshAcc = 0.f; TArray<FBox2D> FaithRows;
	bool CheckCampSpot(const FVector& P, int32 Self, FString& Why); int32 TribeTe(int32 t) const; FVector CampPos(int32 t) const; void RandomCampSpot(int32 t); void TryPickSpot(const FVector& P); void RelocateTribe(int32 t, const FVector& P); bool FreshNeedsHands(int32 t) const; void FreshTick(float Dt); void FreshGrow(int32 t, int32 Huts); void LogEvents();
	void FrontTick(float Dt); void EnterMenu(); void StartPlay(int32 Kind); void SetPaused(bool bP); bool FrontClick(int32 Button); int32 TribeOfKind(int32 Kind) const;
	UPROPERTY() TObjectPtr<UAudioComponent> FrontMusic;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> FireComps; TArray<FVector> FirePos; float FireT = 0.f, FireScan = 0.f; void FireTick(float Dt);
	TArray<FVector> Obs, TreeObs; TMap<FIntPoint, TArray<int32>> ObsGrid; float ObsT = 0.f; bool bTreeObs = false;
	void RebuildObstacles(); void SteerAgent(FPTAgent& A, FVector& Dir, float BodyR); void ResolveAgent(FPTAgent& A, float BodyR); void SeparateAgents(float Dt); void ColCheck(float Rad);
	int32 FollowAgent = INDEX_NONE;
	int32 SquadFormation = 0; // Milestone E: 0 Line, 1 Wedge, 2 Ring
	int32 SquadMode = 0; // 0 Move, 1 Attack-Move, 2 Guard Camp, 3 Raid Rival
	int32 SelSite = INDEX_NONE; int32 InspectorTab = 0; TSet<int32> FavAgents; TSet<int32> FavSites;
	bool bPhotoMode = false;
	FVector FormationSlot(const FVector& Center, const FVector& Dir, int32 Index, int32 Count, int32 Formation) const;
	void IssueSquadOrder(int32 Mode, const FVector& TargetPos);
	bool PickSiteRay(const FVector& O, const FVector& D);
	float CombatBonus(int32 i) const;
	float CampDefenseBonus(int32 Tribe, const FVector& At) const;
	void SetupSquadDemo(); void SetupVeteranDemo(); void SetupElderDemo(); void SetupBuildingDemo(); void SetupInspectorDemo(const FString& Mode); void SetupFirePitDemo();
	TArray<FBox2D> RelRows; TArray<int32> RelIds; bool bFamTree = false; // S14 family tree: clickable relatives
	void FamJump(int32 Id); FString FamDeathNote(int32 Id) const; FString FamLineage(int32 Id) const;
	// --- S7 direct control
	bool AutoOrderAt(const FVector& P); FVector FreeSpot(const FVector& P, float R = 32.f) const; bool PickTreeRay(const FVector& O, const FVector& D, FVector& Out) const; TArray<int32> SelSet; TMap<int32, FPTOrder> Orders; FVector MarkPos = FVector::ZeroVector; float MarkT = 0.f; int32 LastOrder = -1, TreesFelled = 0, HoverOrder = -1; FVector2D DragA = FVector2D::ZeroVector, DragB = FVector2D::ZeroVector; bool bDragBox = false;
	TArray<uint8> TreeKind; TArray<TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32>> TreeRef; TArray<FVector> BushPos;
	bool IsPerson(int32 I) const; int32 ClassifyAt(const FVector& P, int32& OA, int32& OX); void IssueOrder(const FVector& P); void OrdersTick(float Dt);
	FVector FindNearTarget(int32 K, const FVector& P) const; void SelectBox(const TArray<FVector>& ScreenPts, int32 Tribe, bool bAdd);
	// --- S7 logistics
	TArray<FPTStore> Stores; int32 SelStore = INDEX_NONE; bool bStoreInit = false, bStoreDirty = true; float StoreT = 0.f; float LastSync[4][8] = {};
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> StoreISM; UPROPERTY() TMap<int32, TObjectPtr<UStaticMeshComponent>> CarryComp;
	int32 NearestStore(int32 Tribe, int32 Kind, const FVector& P, bool bAllowGround) const; int32 AddStore(int32 Tribe, int32 Kind, const FVector& P, bool bGround = false);
	void DropLoad(int32 I, FPTOrder& O); void StartHaul(int32 I, FPTOrder& O, int32 Kind, int32 Amount, int32 Sub); void StoresTick(float Dt); void SyncStores(); bool PickStoreRay(const FVector& O, const FVector& D);
	// --- S8 forest
	TArray<FPTTree> Trees; TMap<int32, int32> TreeForest; bool bForestInit = false, bS8Props = false; void ForestInit(); void PlaceRiverBankProps(); void ForestTick(float Dt); void VegTick(); void GrassWetTick(); void DbgAnimalStuck(); void DbgFloor(int32 T); bool FellForestTree(int32 ObsIdx, const FVector& From);
	UPROPERTY() TArray<TObjectPtr<UInstancedSkinnedMeshComponent>> ForestISK; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StumpISM; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StumpRealISM; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> LogISM; UPROPERTY() TObjectPtr<UStaticMesh> StumpMesh;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> RiverPropISM;
public:
	// 20 Dec: universal click-to-inspect
	FPTInspectObj InspectObj;
	void ClearInspectObj();
	void ClearOtherSelectionsForInspect();
	void InspectClick(const FVector& O, const FVector& Dir, bool bShift, bool bHasHit, const FVector& HitPos, class UPrimitiveComponent* HitComp, int32 HitItem);
	void SetupClickDemo(const FString& Mode);
	bool InspectGather();
	void InspectCycle(int32 Dir);
	FString InspectMeshLabel(int32 Obs) const;
	FString InspectBushMesh(int32 b) const;
	void FillInspectTree(int32 k);
	void FillInspectRock(int32 k);
	void FillInspectPlant(uint8 Kind, int32 k, const FVector& P, const FString& Mesh);
	void FillInspectStore(int32 s);
	void FillInspectSimple(uint8 Kind, const FVector& P, int32 Idx);
	void FillInspectProp(const FVector& P, const FString& Mesh, float Rad);
	void FillInspectGround(const FVector& HitP);
	UFUNCTION(BlueprintCallable, Category="PT")
	static void RebuildWaterInfoMeshes(UObject* WorldContextObject, float TargetWidthCm = 7800.f);
	float StoreTotal(int32 Tribe, int32 Kind) const { float S = 0.f; for (const FPTStore& X : Stores) if (X.Tribe == Tribe && X.Kind == Kind && !X.bGround) S += X.Amount; return S; }

	int32 Religion[4] = { 0, 0, 0, 0 }; // demo: per tribe slot, 0 good, 1 neutral, 2 dark (see PTReligionName)
	void SetReligion(int32 Tribe, int32 R);
private:
	// setup
	void LoadSpecies();
	void FindWorldBounds();
	void SampleRiver();
	void BuildVisuals();
	void SeedWorld();
	void SeedTribes();
	void SeedFish();
	// helpers
	void FireArrow(int32 From, int32 To); void ArrowTick(float Dt); FVector AimPoint(int32 To, AActor** Host, class USkeletalMeshComponent** HostMesh); // demo combat arrows
	float GroundZ(float X, float Y);
	float TraceGround(float X, float Y, bool& bOk) const;
	FVector NearestRiver(const FVector& P, float* OutDist = nullptr, int32* OutIdx = nullptr) const;
	FVector BankPoint(const FVector& P, float Extra) const;
	EPTBiome BiomeAt(const FVector& P);
	FVector RandomPointInBiome(EPTBiome B, const FVector* Near = nullptr, float Radius = 0.f);
	int32 SpawnAgent(int32 Species, const FVector& P, int32 Group, float AgeDays, int8 Tribe = -1, uint8 Role = 0);
	int32 SpawnGroup(int32 Species, const FVector& Center, int32 Count);
	void KillAgent(int32 Index, bool bViolent, int32 Killer = INDEX_NONE);
	bool InDanger(int32 Tribe, const FVector& P) const;
	void RaiseAlarm(int32 Victim, int32 Attacker);
	void Butcher(FPTAgent& Hunter, int32 Carcass);
	void RebuildHuts();
	void SpawnBlood(const FVector& P, float Size, float Yaw, bool bDrag = false, const FVector& DragTo = FVector::ZeroVector);
	int32 AddCarcass(const FVector& P, int32 Species, float Meat, float Yaw);
	void RebuildGrid();
	template<typename F> void ForNear(const FVector& P, float Radius, F&& Fn) const
	{
		const int32 R = FMath::CeilToInt(Radius / CellSize);
		const int32 cx = FMath::FloorToInt(P.X / CellSize), cy = FMath::FloorToInt(P.Y / CellSize);
		const float R2 = Radius * Radius;
		for (int32 y = cy - R; y <= cy + R; ++y)
			for (int32 x = cx - R; x <= cx + R; ++x)
				if (const TArray<int32>* L = Cells.Find(FIntPoint(x, y)))
					for (int32 j : *L)
					{
						const float D2 = FVector::DistSquared2D(P, Agents[j].Pos);
						if (D2 <= R2) Fn(j, D2);
					}
	}
	// sim
	void SimAgent(int32 I, float Dt, float GH);
	void Think(int32 I);
	void ThinkHuman(int32 I, float Hour);
	void ThinkCroc(int32 I);
	void ThinkAir(int32 I);
	void ThinkRaid(int32 I);
	void MoveAgent(FPTAgent& A, float Dt);
	void SimFish(float Dt);
	void OnNewDay();
	void Breed();
	void GiveBirth(int32 Mother);
	void HatchNests(float Days);
	float AdultScale(const FPTAgent& A) const;
	static FPTGenes MixGenes(const FPTGenes& A, const FPTGenes& B, FRandomStream& R);
	void TribeEvents();
	void UpdateVisuals();
	void UpdateInsects();
	void PlayCalls(float Dt);
	bool Hunts(int32 Predator, int32 PreySpecies) const;
	int32 SpeciesIndex(FName Id) const;
	FString SocMakeName(int32 I) const;
	void SocEnsure(int32 I);
	void SocLog(int32 Tribe, const FString& Line);
public:
	/* S32 world event feed: everything that happens in any tribe, with a place to go and look (alerts with Go there) */
	struct FPTEvent { FString Text; FVector Pos = FVector::ZeroVector; int32 Tribe = -1; int32 Kind = 0; int32 Agent = INDEX_NONE; int32 Serial = 0; };
	TArray<FPTEvent> Events; int32 EventSerial = 0; FVector EvPos = FVector::ZeroVector; int32 EvAgent = INDEX_NONE; bool bEvSet = false;
	/* Kind: 0 news 1 raid 2 predator 3 birth 4 death 5 fire 6 sickness 7 trade 8 ritual 9 marriage, -1 = classify from the text */
	void WorldEvent(int32 Tribe, int32 Kind, const FVector& Pos, int32 Agent, const FString& Text);
	/* S32 visible trade: traders walk to the other camp with the goods, stay a while, walk home */
	struct FPTTrip { int32 From = -1, To = -1, Phase = 0, Slot = 0; bool bLead = false, bSlave = false; double T0 = 0.0; int32 Food = 0, Wood = 0, Hides = 0; int32 OfferK = -1, OfferN = 0, AskK = -1, AskN = 0; /* 16 Dec: a deal the player struck on the trade screen */ };
	/* S32 captives: where each came from; the daily captive life (work, escape, adoption, freeing, slave trade, uprising) */
	TMap<int32, int32> CaptiveFrom; void CaptiveDay(); void TestTakeCaptives(int32 From, int32 To, int32 N); void DbgPool(); void WeatherNews(); int32 LastNewsSeason = -1, LastNewsWeather = -1;
	TMap<int32, FPTTrip> Trips; void ThinkTrip(int32 I); bool StartTrade(int32 a, int32 b);
	void SocLogAt(int32 Tribe, const FString& Line, const FVector& Pos, int32 Agent = INDEX_NONE) { EvPos = Pos; EvAgent = Agent; bEvSet = true; SocLog(Tribe, Line); bEvSet = false; EvAgent = INDEX_NONE; }
	// Advanced Captive, Religion & Core Mechanics API (PTAdvancedSystems.cpp)
	bool IsEligibleAdultForCapture(int32 i) const;
	int32 VerifyNoChildCaptives() const;
	void AdvInit();
	void AdvDaily();
	void AdvCaptiveDaily();
	void AdvFaithDaily();
	void AdvMechanicsDaily();
	void SetCaptivePolicy(int32 Tribe, EPTCaptivePolicy Policy, FString& Out);
	void AssignCaptiveLabor(int32 AgentIdx, EPTCaptiveLabor Labor);
	void CycleCaptiveLabor(int32 AgentIdx, FString& Out);
	bool FreeCaptive(int32 AgentIdx, FString& Out);
	bool FreeAllCaptives(int32 Tribe, FString& Out);
	bool IntegrateCaptive(int32 AgentIdx, FString& Out);
	bool RansomCaptive(int32 AgentIdx, FString& Out);
	bool DeployGuardSweep(int32 Tribe, FString& Out);
	int32 CountCaptivesFrom(int32 HolderTribe, int32 OriginTribe) const;
	bool SetSpiritPath(int32 Tribe, uint8 Path, FString& Out);
	bool UnlockTenet(int32 Tribe, int32 TenetIdx, FString& Out);
	bool HasTenet(int32 Tribe, int32 TenetIdx) const;
	bool InvokeRitual(int32 Tribe, int32 RitualIdx, FString& Out);
	float GetToolTierMultiplier(int32 AgentIdx) const;
	int32 GetSkillLevel(int32 AgentIdx, int32 JobIdx) const;
	void TestSetupCaptives(int32 Tribe, int32 Count);
	void TestSetupFaith(int32 Tribe);
	// Clan Relationships, Domesticated Dogs & New Buildings API (PTAdvancedSystems.cpp)
	void AdvClanRelDaily();
	void AdvDogsDaily();
	void AdvBuildingsDaily();
	void AdvRiverHerdTick(float Dt);
	void AdvHerdDaily();
	bool CallBigHunt(int32 Tribe, FString& Out);
	bool StartCampMigration(int32 Tribe, const FVector& DestPos, FString& Out, bool bInstantUnpack = false);
	void TriggerHerdMigration(int32 Tribe, bool bFrameCamera = false);
	void TestSetupFishingCamp(int32 Tribe);
	bool bMigratePickMode = false;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> RaftLogISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> RaftBundleISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NomadPackISM;
	void AdjustBond(int32 A, int32 B, float Delta, bool bAllowRomance = true);
	bool MediateDisputes(int32 Tribe, FString& Out);
	bool ArrangeClanFeast(int32 Tribe, FString& Out);
	bool TameCampDog(int32 Tribe, uint8 Role, FString& Out);
	bool CycleDogRole(int32 DogIdx, FString& Out);
	int32 GetDogCap(int32 Tribe) const;
	int32 CountBuildings(int32 Tribe, int32 BuildType) const;
	void CountDogsByRole(int32 Tribe, int32& OutHunt, int32& OutWatch, int32& OutHearth) const;
	void TestSetupClanRelations(int32 Tribe);
	void TestSetupDogs(int32 Tribe, int32 Count);
	void TestSetupBuildings(int32 Tribe);
	bool bAdvInit = false;
private:
	void SocStory(int32 I, const FString& Line);
	void SocInit();
	void SocDaily();
	bool SocWork(int32 I, float Hour);
	bool SocChild(int32 I);
	void EnsureEraHutISMs();
	bool bHutsDirty = false, bSocInit = false;
	void S2Init(); void S2Tick(float Dt); void S2Daily(); bool S2Work(int32 I, float Hour); void S2OnBurial(int32 Tribe, const FVector& G);
	void S2StartRitual(int32 T, uint8 Kind, const FVector& P, float Hours, int32 Victim = INDEX_NONE);
	/* S32: 4 wedding, 5 coming-of-age, 6 dark blood rite, 7 healing rite, 8 ancestor vigil. A/B = the people at the centre. */
public: bool S2Rite(int32 T, uint8 Kind, int32 A, int32 B = INDEX_NONE); private: bool bReligionInit = false; TSet<int32> ComeOfAge;
	USoundBase* S2Snd(const TCHAR* N); void S2Sound(const TCHAR* N, const FVector& P, float Vol = 1.f); void S2Voice(int32 I, const TCHAR* Kind);
	void S2RebuildSites(); void S2Dogs(float Dt, float Hour); void S2Audio(float Dt, float Hour);
	friend bool PTDarkAdult(const UPTEcosystemSubsystem* E, int32 i);
	friend void PTDarkPlay(UPTEcosystemSubsystem* E, const TCHAR* Name, const FVector& P, float Vol, const TCHAR* Key);
	friend bool PTDarkAltarSite(const UPTEcosystemSubsystem* E, int32 t, FVector& Pos, float& Yaw);
	friend void PTDarkProps(UPTEcosystemSubsystem* E, int32 t);
	friend void PTDarkBraziers(UPTEcosystemSubsystem* E, int32 t, float Dt);
	friend int32 PTDarkFindVictim(UPTEcosystemSubsystem* E, int32 t);
	friend void PTDarkLogCheck(UPTEcosystemSubsystem* E, int32 t, const TCHAR* When);
	friend void PTDarkBloodBurst(UPTEcosystemSubsystem* E, int32 t);
public:
	// 19 Dec: deep dark religion - animated adult altar sacrifice (ritual kind 9), dark rites, demo
	bool DarkStartSacrifice(int32 T, int32 Victim, bool bHold, FString& Out); void DarkSetPhase(int32 T, int32 Phase, bool bHold); bool DarkBloodMoonRite(int32 T, FString& Out); bool DarkRaiseSkullStakes(int32 T, FString& Out); float DarkCombatFury(int32 T) const;
	bool DarkSacStage(int32 I, FVector& Out, float& FaceYaw) const; int32 DarkSacAction(int32 I) const; void DarkFaithTick(float Dt); void DarkDemo(int32 Phase);
	// 19 Dec: Wandering Merchant & Adult-Only Slaver Caravans, Wildfires & Earthquakes, Meteor Star-Metal
	FPTCaravan ActiveCaravan;
	bool bMeteorActive = false;
	FVector MeteorCraterPos = FVector::ZeroVector;
	int32 MeteorOreRemaining = 0;
	uint8 ActiveDisaster = 0; // 0 None, 1 Wildfire, 2 Earthquake
	FVector DisasterPos = FVector::ZeroVector;
	float DisasterTimeLeft = 0.f;
	float QuakeShakeLeft = 0.f;
	void SpawnCaravan(int32 Tribe, bool bSlaver, bool bFrameCamera = false);
	bool CaravanTrade(int32 Tribe, int32 ActionId, FString& Out);
	void TriggerWildfire(int32 Tribe, bool bFrameCamera = false);
	void TriggerEarthquake(int32 Tribe, bool bFrameCamera = false);
	void TriggerMeteorImpact(int32 Tribe, bool bFrameCamera = false);
	bool HarvestStarMetal(int32 Tribe, FString& Out);
	bool ForgeStarMetalWeapon(int32 Tribe, FString& Out);
	float StarMetalCombatBonus(int32 Tribe) const;
	void AdvCaravanDisasterMeteorTick(float Dt);
	// 19 Dec: Timber Palisades, Warband Raids & Adult Chieftain Duels, Neolithic Farming/Livestock/Pottery, Solstice Festivals & Ancestral Boons
	bool bDuelActive = false;
	float DuelTimeLeft = 0.f;
	FVector DuelRingPos = FVector::ZeroVector;
	bool bFestivalActive = false;
	float FestivalAnimTimeLeft = 0.f;
	FVector FestivalCenterPos = FVector::ZeroVector;
	bool LaunchChieftainDuel(int32 Tribe, int32 RivalTribe, FString& Out, bool bFrameCamera = false);
	bool LaunchWarbandRaid(int32 Tribe, int32 RivalTribe, FString& Out, bool bFrameCamera = false);
	bool HoldSeasonalFestival(int32 Tribe, FString& Out, bool bFrameCamera = false);
	bool InvokeAncestralBoon(int32 Tribe, uint8 BoonId, FString& Out);
	float PalisadeDefenseBonus(int32 Tribe) const;
	float AncestralHuntBonus(int32 Tribe) const;
	float AncestralHarvestBonus(int32 Tribe) const;
	void SyncNewBuildingProps();
	void AdvWarfareNeolithicFestivalTick(float Dt);
	FVector S2SitePos(int32 Tribe, int32 Type, const FVector& Fallback) const;
	bool bS2Init = false, bGraveMesh = false; float S2Acc = 0.f, S2SndAcc = 0.f, S2LastHour = 0.f, S2VoiceCd = 0.f; int32 S2Cursor = 0, S2DayCount = 0; float AmbVol[5] = {};
	FVector WindDir = FVector(1, 0, 0); TArray<FVector> LimpPrev; TArray<int32> DogAnim;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BuildISM[PTB_Num];
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PartISM[PT_PARTS]; // composite buildings (palisade, workshop, stores, ritual ground...) from real log / rock / hide meshes
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GhostPartISM[PT_PARTS];
	TArray<FVector> SiteSolids; float BuiltStoreT = 0.f; bool bOldBuilt = false;
	void S2PartsInit(); bool S2IsComposite(int32 Type) const; void S2SiteParts(const FPTSite& S, TArray<FTransform>* PX, TArray<FVector>* Solid, bool bAll); void S2GhostParts(); void S2BuiltStores(float Dt);
	FVector S2Spot(int32 Tribe, int32 Type, const FVector& Fallback) const { return S2SitePos(Tribe, Type, Fallback); }
	FVector S2GraveSpot(int32 Tribe, const FVector& Fallback) const; void S2AutoBuild(int32 Tribe, bool bFree); FVector S2AltarFire(int32 Tribe, const FVector& Fallback, int32 Which = 0) const;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ArtISM[4];
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CultISM[24]; // demo: culture pack v2 (totems, shrines/altars, hide rack)
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HerbISM;
	/** jobs at real places: berry bushes (gatherers) and herb patches (healers) around each camp, the hide rack (tailors), the totem (shaman), hut walls (builders) */
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BerryISM; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HerbPlantISM;
	void PlaceGatherPlants();
	// step 4: grass in the villages - meadow grass round the camp, short worn turf by the fire, huts and paths, none in hut floors / stores / work sheds
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> VGrassISM; TMap<int32, TArray<FTransform>> VGrassX; TArray<int32> VGrassSig; float VGrassT = 0.f;
	// step 6: trodden paths (ground decals) and a wattle fence ring that follow the growing camp
	UPROPERTY() TArray<TObjectPtr<UDecalComponent>> VPathDecals; TArray<int32> VPathTribe; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> VFenceISM; TMap<int32, TArray<FTransform>> VFenceX; TMap<int32, FVector4> VFenceRing; TMap<int32, TArray<float>> VFenceGap; /* S32: fence centre/radius (W = gap half-angle deg) and gap yaws, for routing people through the gaps */ void FenceRoute(const FPTAgent& A, FVector& Dir) const;
	/* S32 pathfinding */ struct FPTPath { FVector Tgt = FVector::ZeroVector; TArray<FVector2D> Pts; int32 Idx = 0; double T = 0.0; }; TMap<int32, FPTPath> Paths; int32 PathBudget = 0; uint64 PathFrame = 0;
	bool PathDir(int32 Ix, const FPTAgent& A, float BodyR, FVector& Dir); bool LineBlocked(const FVector2D& P, const FVector2D& Q, float BodyR, const FVector2D& Tgt) const; bool FindPath(const FVector2D& S, const FVector2D& G, float BodyR, TArray<FVector2D>& Out) const; bool FindPathPass(const FVector2D& S, const FVector2D& G, float BodyR, TArray<FVector2D>& Out, int32 Pass) const;

	FVector CampAt(int32 t, float X, float Y) const; // camp layout point (scaled around the fire like the culture props)
	FVector HideRackPos(int32 t) const { return CampAt(t, -650.f, 820.f); }
	FVector TotemPos(int32 t) const { return CampAt(t, 520.f, 380.f); }
	FVector HutWallSpot(int32 t, int32 I, FVector* OutFace = nullptr) const;
	int32 NearestPlant(const TArray<FVector>& P, const TArray<int32>& Tr, int32 Tribe, const FVector& From, int32 Pick) const;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ghost;
	UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> DogComps;
	UPROPERTY() TMap<FName, TObjectPtr<USoundBase>> Sounds;
	UPROPERTY() TObjectPtr<USoundAttenuation> Atten;
	UPROPERTY() TObjectPtr<UAudioComponent> Amb[5];
	UPROPERTY() TObjectPtr<UAudioComponent> Drums;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Fires; UPROPERTY() TObjectPtr<USoundAttenuation> FireAtten;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> EraHutISM[4];

	bool bStarted = false;
	UPROPERTY() TArray<TObjectPtr<UPTSpeciesData>> Species;
	TArray<FPTAgent> Agents;
	TArray<int32> FreeAgents;
	TArray<FPTGroup> Groups;
	TArray<FPTCarcass> Carcasses;
	TArray<FPTFish> Fish;
	TArray<FPTNest> Nests;
	TArray<FVector> SchoolCenters;
	TArray<int32> SchoolRiverIdx;
	TArray<FPTTribeState> Tribes;
	TArray<FVector> RiverPts;
	TArray<FVector> Springs;
	FBox2D Bounds = FBox2D(FVector2D(-300000, -300000), FVector2D(300000, 300000));
	TArray<float> HeightGrid;
	int32 GridN = 256;
	TMap<FIntPoint, TArray<int32>> Cells;
	float CellSize = 5000.f;
	FVector CamPos = FVector::ZeroVector;
	int32 LastDay = -1;
	float LastHourLogged = -1.f;
	float RiverZ = 0.f;
	FVector LastKillPos = FVector::ZeroVector;
	FVector LastHumanKillPos = FVector::ZeroVector;
	TArray<FVector> Graves;
	int32 LastCarcass = INDEX_NONE;
	float DayCounter = 0.f;
	int32 TotalManKills = 0, TotalBurials = 0, TotalSnared = 0;
	int32 HumanSpecies = INDEX_NONE;
	int32 TotalBirths = 0, TotalDeaths = 0, TotalKills = 0, TotalPairs = 0, TotalHybrids = 0, TotalCaptives = 0;
	FRandomStream Rng;

	UPROPERTY() TObjectPtr<APTEcosystemVisuals> Visuals;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> SpeciesISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CarcassISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FishISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HutISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PropISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> NestISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> PondISM;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> GraveISM;
	UPROPERTY() TArray<TObjectPtr<class UDecalComponent>> BloodDecals;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> InsectISM;
	float CallTimer = 0.f;
	UPROPERTY() TArray<TObjectPtr<APTCreature>> CreaturePool;
	UPROPERTY() TArray<TObjectPtr<APTPerson>> PersonPool;
	UPROPERTY() TObjectPtr<UPTPeopleLooks> PeopleLooks;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") float PersonRadius = 12000.f;
	UPROPERTY(EditAnywhere, Category = "Ecosystem") int32 MaxPersonActors = 120;
	UPROPERTY() TObjectPtr<AActor> ViewCam;
	UPROPERTY() TObjectPtr<UPTTimeSubsystem> Time;
	UPROPERTY() TObjectPtr<class UPTWeatherSubsystem> Weather;
	float RainHourAcc = 0.f;
	UPROPERTY() TObjectPtr<UPTSettlementResourceSubsystem> Res;
};
