#include "PTEcosystemSubsystem.h"
#include "Components/BrushComponent.h"
#include "PTSpeciesData.h"
int32 GPTRealBoar = 1; static FAutoConsoleVariableRef CVPTRealBoar(TEXT("pt.animals.realboar"), GPTRealBoar, TEXT("17 Dec: 1 = boars use the sculpted pack pig in a wild-boar coat (read at start)"));
static float GPTRealBoarScale = 0.85f; static FAutoConsoleVariableRef CVPTRealBoarScale(TEXT("pt.animals.realboar.scale"), GPTRealBoarScale, TEXT("17 Dec: size of the wild boar model"));
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PTCreature.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Misc/ScopeExit.h"
#include "Misc/PackageName.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Containers/Ticker.h"
#include "PTTimeSubsystem.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "PTPerson.h"
#include "PTPersonAnim.h"
#include "LandscapeProxy.h"
#include "Components/PointLightComponent.h"
void PTSetViewMinClear(float V);
FVector GPTWorkPos[16]; static float GPTWorkYaw[16]; // demo: lean-to (k 0) and longhouse (k 1) spots per tribe
static FAutoConsoleCommandWithWorldAndArgs GPTViewWork(TEXT("pt.view.work"), TEXT("pt.view.work <tribe> <0 lean-to|1 longhouse> [dist] [height] [yawoff]: look at a tribe's work building"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
		const int32 t = A.Num() > 0 ? FCString::Atoi(*A[0]) : 1, k = A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, i = FMath::Clamp(t * 2 + k, 0, 15);
		const float Dist = A.Num() > 2 ? FCString::Atof(*A[2]) : 1400.f, H = A.Num() > 3 ? FCString::Atof(*A[3]) : 300.f, Yo = A.Num() > 4 ? FCString::Atof(*A[4]) : 30.f;
		E->ViewPointAt(GPTWorkPos[i], Dist, H, GPTWorkYaw[i] + Yo, 150.f); UE_LOG(LogTemp, Log, TEXT("[PTWork] view %d at %s"), i, *GPTWorkPos[i].ToCompactString()); }));
static TMap<int32, float> GPTPoseKidAge; // S26: posed children shown at a set age fraction (0.35 = ~5 y, 0.72 = ~10 y)
static TArray<TObjectPtr<UObject>> GPTGrassOwners; // S26: owners for landscape-grass exclusion boxes (hut floors, posed kids)
static UObject* PTGrassOwner(int32 k) { while (GPTGrassOwners.Num() <= k) { USceneComponent* O = NewObject<USceneComponent>(GetTransientPackage()); O->AddToRoot(); GPTGrassOwners.Add(O); } return GPTGrassOwners[k]; }
int32 GPTSwimDbg = 0; static FAutoConsoleVariableRef CVSwimDbg(TEXT("pt.swim.dbg"), GPTSwimDbg, TEXT("log swimmer bone heights vs the water surface"));
float GPTSwimZMove = 105.f, GPTSwimZStill = 128.f; /* 16 Dec: measured: at 45 the pelvis rode 37 cm above the surface (floating in the air); the 'under the water' look was the test camera sitting under the surface. Now the head is ~12 cm out */ static FAutoConsoleVariableRef CVPTSwimZM(TEXT("pt.swim.zmove"), GPTSwimZMove, TEXT("person swimming: feet this far under the surface while moving")); static FAutoConsoleVariableRef CVPTSwimZS(TEXT("pt.swim.zstill"), GPTSwimZStill, TEXT("person treading water: feet this far under the surface"));
float GPTCrocLurkZ = 118.f, GPTCrocSwimZ = 102.f; // same depths as the croc attack scene (the lurk and swim clips lift the body so the eyes and back break the surface) static FAutoConsoleVariableRef CVPTCrocLurkZ(TEXT("pt.croc.lurkz"), GPTCrocLurkZ, TEXT("animals: how far a lurking croc's root sits below the water surface")); static FAutoConsoleVariableRef CVPTCrocSwimZ(TEXT("pt.croc.swimz"), GPTCrocSwimZ, TEXT("animals: swimming croc root depth"));
float GPTSndNear = 2600.f; static FAutoConsoleVariableRef CVPTSndNear(TEXT("pt.snd.near"), GPTSndNear, TEXT("step 7: people within this range make footstep and tool sounds"));
float GPTStepVol = 1.f; static FAutoConsoleVariableRef CVPTStepVol(TEXT("pt.snd.steps"), GPTStepVol, TEXT("step 7: footstep volume"));
int32 GPTStepsThisFrame = 0;
static int32 GPTGrassClear = 1; static FAutoConsoleVariableRef CVGrassClear(TEXT("pt.grass.clearhuts"), GPTGrassClear, TEXT("S26: no landscape grass inside hut footprints / around posed kids"));
TMap<int32, int32> GPTBabyHolder; // S31: baby agent -> mother agent (baby held in front of her chest)
static float GPTHoldZ = 38.f; static FAutoConsoleVariableRef CVHoldZ(TEXT("pt.hold.z"), GPTHoldZ, TEXT("S31: baby feet this far below the mother's spine_03 (x her scale)"));
static int32 GPTHoldMode = 1; static FAutoConsoleVariableRef CVHoldMode(TEXT("pt.hold.mode"), GPTHoldMode, TEXT("demo: 1 = baby sits on the mother's forearms facing her (hands seat), 0 = old chest spot"));
static float GPTHoldYaw = 40.f; static FAutoConsoleVariableRef CVHoldYaw(TEXT("pt.hold.yaw"), GPTHoldYaw, TEXT("demo: held baby faces out, turned this far (deg)"));
int32 GPTRaidCount = 0;
static int32 GPTCombatOn = 1; static FAutoConsoleVariableRef CVCombatOn(TEXT("pt.combat"), GPTCombatOn, TEXT("demo: combat pack - fighters carry spears/clubs/bows and use the combat clips; archers hold back and shoot"));
static TSet<int32> GPTBattleMen; // S30: staged battle/hunt participants (older men may fight there too)
static float GPTArcherRange = 2400.f; static FAutoConsoleVariableRef CVArcherRange(TEXT("pt.combat.archerrange"), GPTArcherRange, TEXT("demo: archers stop and shoot inside this range (cm)"));
static float GPTArrowScale = 1.6f; static FAutoConsoleVariableRef CVArrowScale(TEXT("pt.combat.arrowscale"), GPTArrowScale, TEXT("demo: in-flight arrow scale so arrows read on camera (stuck arrows are 1.0)"));
static float GPTArrowSpeed = 2800.f; static FAutoConsoleVariableRef CVArrowSpeed(TEXT("pt.combat.arrowspeed"), GPTArrowSpeed, TEXT("demo: arrow speed cm/s"));
static float GPTMeleeScale = 0.3f; static FAutoConsoleVariableRef CVMeleeScale(TEXT("pt.combat.melee"), GPTMeleeScale, TEXT("demo: human-vs-human melee damage scale"));
static int32 GPTBundleOn = 1; static FAutoConsoleVariableRef CVBundleOn(TEXT("pt.bundle"), GPTBundleOn, TEXT("demo: babies in arms are the swaddled newborn bundle (birth pack) instead of the baby pawn"));
static TMap<int32, int32> GPTCbForce; static TMap<int32, int32> GPTCbForceTarget; // pt.combat.test
static int32 GPTArrowsFired = 0, GPTArrowsStuck = 0;
int32 GPTStartFresh = 1; static FAutoConsoleVariableRef CVStartFresh(TEXT("pt.start.fresh"), GPTStartFresh, TEXT("demo: 1 = fresh start (15 people, materials for 2 huts + fire, the camp builds itself; read at world start, -PTOldStart on the command line = 0), 0 = old pre-built camps"));
static float GPTHutRate = 0.0016f; static FAutoConsoleVariableRef CVHutRate(TEXT("pt.start.hutrate"), GPTHutRate, TEXT("demo: hut build progress per builder-second (max 6 builders count)"));
static float GPTFirstRaidSecs = 360.f; static FAutoConsoleVariableRef CVFirstRaid(TEXT("pt.raid.first"), GPTFirstRaidSecs, TEXT("demo: seconds of play before the first raid on the player's camp"));
static int32 GPTWearOn = 1; static FAutoConsoleVariableRef CVWearOn(TEXT("pt.wear"), GPTWearOn, TEXT("demo: clothes wear/dirt over time"));
static float GPTWearDays = 30.f; static FAutoConsoleVariableRef CVWearDays(TEXT("pt.wear.days"), GPTWearDays, TEXT("demo: days between new clothes"));
static float GPTMamScanYaw = -90.f; static FAutoConsoleVariableRef CVMamYaw(TEXT("pt.mam.yaw"), GPTMamScanYaw, TEXT("demo: scan mammoth mesh yaw offset"));
static int32 GPTMamNear = 1; static FAutoConsoleVariableRef CVMamNear(TEXT("pt.demo.mamnear"), GPTMamNear, TEXT("demo: bring the mammoth herd (with a calf) to grass near the player camp at start")); static bool GPTMamNoView = false;
static float GPTMamAdultScale = 1.f; static FAutoConsoleVariableRef CVMamAS(TEXT("pt.mam.adultscale"), GPTMamAdultScale, TEXT("demo: scan mammoth adult scale"));
static float GPTHoldSeat = 58.f; static FAutoConsoleVariableRef CVHoldSeat(TEXT("pt.hold.seat"), GPTHoldSeat, TEXT("demo: baby feet this far below her hands (x her scale)"));
static float GPTHoldFwd2 = 20.f; static FAutoConsoleVariableRef CVHoldFwd2(TEXT("pt.hold.fwd2"), GPTHoldFwd2, TEXT("demo: baby this far in front of her hands"));
static int32 GPTHoldAct = 0; static FAutoConsoleVariableRef CVHoldAct(TEXT("pt.hold.act"), GPTHoldAct, TEXT("demo: held baby pose (15 hug her, 0 idle)"));
static float GPTHoldFwd = 18.f; static FAutoConsoleVariableRef CVHoldFwd(TEXT("pt.hold.fwd"), GPTHoldFwd, TEXT("S31: baby this far in front of her chest"));
const TArray<FTransform>& PTStyleHutX(int32 k, float& OutR);
const TArray<FTransform>& PTStyleHutX(int32 k, float& OutR);
static int32 GPTRaisedFloor = 1; static FAutoConsoleVariableRef CVPTRaisedFloor(TEXT("pt.floor.raised"), GPTRaisedFloor, TEXT("people resting or working in camp stand on raised floors (stilt huts)"));
static TMap<int32, float> GPTPoseZOff; // S25: per-agent floor offset while posed (stilt hut interiors)
static int32 GPTViewRetry = 0; static FVector GPTVRLoc; static float GPTVRDist = 0.f, GPTVRH = 0.f, GPTVRYaw = 0.f, GPTVRLookZ = 0.f;
static int32 GPTViewSettle = 0; static bool GPTInReaim = false; static float GPTViewMinClear = 140.f; // re-trace the pose camera for a few seconds (landscape streams in late -> camera under terrain)
static int32 GPTPoseStand = 0; static FAutoConsoleVariableRef CVPoseStand(TEXT("pt.pose.stand"), GPTPoseStand, TEXT("S18: posed people stand idle (no kneeling work) for screenshots"));
static FString GPTPoseLook; // pt.eco.pose 5th arg: only pose people whose body asset name contains this
static int32 GPTWalkerSex = -1;
static float GPTPoseSpread = 1.f;
static int32 GPTForceTier = -1;
static float GPTPoseFace = 0.f; // pt.eco.poseface <deg>: turn posed people away from the camera (90 side, 180 back) // pt.outfit 0 hot|1 mild|2 cold|-1 follow the weather
static int32 GPTHutGroundRetries = 0; // landscape collision is not ready at startup: re-place huts/props once traces succeed // pt.eco.follow 4th arg: 0 male, 1 female, -1 any
#include "PTWeatherSubsystem.h"
#include "PTSpeciesData.h"
#include "PTTimeSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "Sound/SoundBase.h"
#include "Components/DecalComponent.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Engine/Engine.h"
extern int32 GPTStuckEvents, GPTStuckGhosts;
static void PTBlendCulture(TArray<FPTTribeSoc>& TSoc, int32 To, int32 From, const TCHAR* Via, FRandomStream& Rng); static int32 GPTTradeWalk = 1; static int32 GPTUnstick = 1; static int32 GPTPathOn = 1; static FAutoConsoleVariableRef CVPTPathOn(TEXT("pt.path"), GPTPathOn, TEXT("S32: people plan routes round obstacles (A*)")); static FAutoConsoleVariableRef CVPTUnstick(TEXT("pt.unstick"), GPTUnstick, TEXT("S32: people who cannot get past something sidestep, then walk through")); static FAutoConsoleCommand GPTStuckStat(TEXT("pt.stuck.stat"), TEXT("log unstick events since last call"), FConsoleCommandDelegate::CreateLambda([]() { UE_LOG(LogTemp, Display, TEXT("[PTStuck] stuck events %d, walked-through %d"), GPTStuckEvents, GPTStuckGhosts); GPTStuckEvents = GPTStuckGhosts = 0; }));

// ---- command-file hook: drive the game without any simulated input.
// Lines appended to C:/Users/theno/keira/cmd.txt are executed in order ("wait <sec>" pauses the queue).
static int32 GPTFollow = -1; static float GPTFollowDist = 380.f; static bool GPTFollowStatic = false; static float GPTFollowH = 10.f, GPTFollowLook = 75.f;
static TArray<FString> GPTCmdQueue; static double GPTCmdNext = 0.0, GPTCmdPoll = 0.0;
static double GPTFpsT0 = 0.0; static int32 GPTFpsFrames = 0;
static void PTPollCommandFile(UWorld* W)
{
	const double Now = FPlatformTime::Seconds();
	++GPTFpsFrames;
	if (GPTFpsT0 == 0.0) GPTFpsT0 = Now;
	if (Now - GPTFpsT0 > 5.0) { UE_LOG(LogTemp, Log, TEXT("[PTFps] %.1f fps (%.2f ms) game %.2f render %.2f gpu %.2f ms"), GPTFpsFrames / (Now - GPTFpsT0), (Now - GPTFpsT0) * 1000.0 / FMath::Max(1, GPTFpsFrames), FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())); /* 17 Dec: what limits the frame */ GPTFpsT0 = Now; GPTFpsFrames = 0; }
	// Milestone Y: optional rolling 10 s performance summary (pt.perf.log 1 = on, default on) for packaged frame-time checks
	{
		static bool bPerfCV = false; if (!bPerfCV) { bPerfCV = true; IConsoleManager::Get().RegisterConsoleVariable(TEXT("pt.perf.log"), 1, TEXT("Milestone Y: log a rolling 10 s [PTPerf] avg fps / frame ms / game / render / gpu summary"), ECVF_Default); }
		static double PerfT0 = 0.0, PerfGameSum = 0.0, PerfRenderSum = 0.0, PerfGpuSum = 0.0; static int32 PerfFrames = 0, PerfN = 0;
		const IConsoleVariable* PV = IConsoleManager::Get().FindConsoleVariable(TEXT("pt.perf.log"));
		if (PV && PV->GetInt() != 0)
		{
			if (PerfT0 == 0.0) PerfT0 = Now;
			++PerfFrames;
			PerfGameSum += FPlatformTime::ToMilliseconds(GGameThreadTime); PerfRenderSum += FPlatformTime::ToMilliseconds(GRenderThreadTime); PerfGpuSum += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); ++PerfN;
			if (Now - PerfT0 >= 10.0 && PerfFrames > 1)
			{
				const double Span = Now - PerfT0;
				UE_LOG(LogTemp, Log, TEXT("[PTPerf] 10s avg %.1f fps (%.2f ms) game %.2f render %.2f gpu %.2f ms frames %d"), (PerfFrames - 1) / Span, Span * 1000.0 / (PerfFrames - 1), PerfGameSum / FMath::Max(1, PerfN), PerfRenderSum / FMath::Max(1, PerfN), PerfGpuSum / FMath::Max(1, PerfN), PerfFrames);
				PerfT0 = Now; PerfFrames = 0; PerfGameSum = PerfRenderSum = PerfGpuSum = 0.0; PerfN = 0;
			}
		}
	}
	const FString Path = TEXT("C:/Users/theno/keira/cmd.txt");
	if (Now >= GPTCmdPoll)
	{
		GPTCmdPoll = Now + 0.25;
		if (IFileManager::Get().FileExists(*Path))
		{
			TArray<FString> Lines;
			if (FFileHelper::LoadFileToStringArray(Lines, *Path)) { IFileManager::Get().Delete(*Path); for (FString& L : Lines) { L.TrimStartAndEndInline(); if (!L.IsEmpty()) GPTCmdQueue.Add(L); } }
		}
	}
	while (GPTCmdQueue.Num() && Now >= GPTCmdNext)
	{
		const FString L = GPTCmdQueue[0]; GPTCmdQueue.RemoveAt(0);
		FFileHelper::SaveStringToFile(FDateTime::Now().ToString(TEXT("%H:%M:%S ")) + L + TEXT("\n"), TEXT("C:/Users/theno/keira/cmd_done.txt"), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
		if (L.StartsWith(TEXT("wait "))) { GPTCmdNext = Now + FCString::Atof(*L.Mid(5)); break; }
		UE_LOG(LogTemp, Log, TEXT("[PTCmd] %s"), *L);
		{ APlayerController* CPC = W ? W->GetFirstPlayerController() : nullptr;
		  if (CPC) CPC->ConsoleCommand(L, true); else if (GEngine) GEngine->Exec(W, *L); }
	}
}

DEFINE_LOG_CATEGORY_STATIC(LogPTEco, Log, All);

APTEcosystemVisuals::APTEcosystemVisuals()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetActorEnableCollision(false);
}

static const TCHAR* GSpeciesPath = TEXT("/Game/PrimalTribes/Species/");
static const TCHAR* GTribeNames[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };

bool UPTEcosystemSubsystem::DoesSupportWorldType(const EWorldType::Type T) const
{
	return T == EWorldType::Game || T == EWorldType::PIE;
}

TStatId UPTEcosystemSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPTEcosystemSubsystem, STATGROUP_Tickables); }

int32 UPTEcosystemSubsystem::SpeciesIndex(FName Id) const
{
	for (int32 i = 0; i < Species.Num(); ++i) if (Species[i]->SpeciesId == Id) return i;
	return INDEX_NONE;
}

static float GPTLastManHunt = -1000.f; static float GPTManHuntGap = 240.f; static FAutoConsoleVariableRef CVManHuntGap(TEXT("pt.pred.manhuntgap"), GPTManHuntGap, TEXT("demo: min seconds between predator hunts on villagers (adult men away from camp only)"));
bool UPTEcosystemSubsystem::Hunts(int32 Pred, int32 PreySp) const
{
	return Species.IsValidIndex(Pred) && Species.IsValidIndex(PreySp) && Species[Pred]->Prey.Contains(Species[PreySp]->SpeciesId);
}

void UPTEcosystemSubsystem::LoadSpecies()
{
	Species.Reset();
	for (const FName& Id : UPTSpeciesData::BuiltInIds())
	{
		const FString Path = FString::Printf(TEXT("%sDA_Species_%s.DA_Species_%s"), GSpeciesPath, *Id.ToString(), *Id.ToString());
		UPTSpeciesData* D = LoadObject<UPTSpeciesData>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!D)
		{
			D = NewObject<UPTSpeciesData>(this);
			UPTSpeciesData::ApplyDefaults(D, Id);
		}
		// animals: a species whose data asset has no model was never drawn (placeholder blocks are off) - wire the models the project has
		if (D->SkeletalMesh.IsNull() && Id == FName(TEXT("Crocodile")))
		{
			const FString C = TEXT("/Game/PrimalTribes/Animals/Croc/");
			D->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(C + TEXT("SK_Crocodile.SK_Crocodile")));
			D->IdleAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(C + TEXT("A_Croc_Lurk_Submerged.A_Croc_Lurk_Submerged")));
			D->WalkAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(C + TEXT("A_Croc_Stalk_Swim.A_Croc_Stalk_Swim")));
			D->RunAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(C + TEXT("A_Croc_Stalk_Swim.A_Croc_Stalk_Swim")));
			D->EatAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(C + TEXT("A_Croc_Bite_Hold.A_Croc_Bite_Hold")));
			D->DeathAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(C + TEXT("A_Croc_Death.A_Croc_Death")));
			D->MeshYawOffset = -90.f; D->bPlaceholder = false;
		}
		if (Id == FName("Boar") && GPTRealBoar && FPackageName::DoesPackageExist(TEXT("/Game/AnimalVarietyPack/Pig/Meshes/SK_Pig")))
		{ // 17 Dec: the user: the home-made animals "suck". The boar is now the sculpted, fully animated pack pig, recoloured as a dark bristly wild boar
			const FString P = TEXT("/Game/AnimalVarietyPack/Pig/");
			auto A = [&](const TCHAR* N) { return TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(P + FString::Printf(TEXT("Animations/ANIM_Pig_%s.ANIM_Pig_%s"), N, N))); };
			D->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(P + TEXT("Meshes/SK_Pig.SK_Pig"))); D->FemaleSkeletalMesh.Reset();
			D->IdleAnim = A(TEXT("IdleBreathe")); D->WalkAnim = A(TEXT("Walk")); D->RunAnim = A(TEXT("Run")); D->EatAnim = A(TEXT("SniffleforFood")); D->DeathAnim = A(TEXT("Death"));
			D->MeshScale = FVector(GPTRealBoarScale * 0.8f, GPTRealBoarScale, GPTRealBoarScale * 1.05f); /* mesh X = width: a wild boar is narrow and high-shouldered, the farm pig is broad */ D->MeshYawOffset = -90.f; D->bPlaceholder = false;
		}
		else if (PTIsBlenderAnimal(Id))
		{ // animals modelled for the game in Blender (Scripts/blender_animal.py): own rig and clips, true adult size
			const FString S = Id.ToString(), P = FString::Printf(TEXT("/Game/PrimalTribes/Animals/%s/"), *S);
			if (FPackageName::DoesPackageExist(P + TEXT("SK_") + S))
			{
				auto A = [&](const TCHAR* N) { return TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(P + FString::Printf(TEXT("ANIM_%s_%s.ANIM_%s_%s"), *S, N, *S, N))); };
				D->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(P + FString::Printf(TEXT("SK_%s.SK_%s"), *S, *S)));
				D->FemaleSkeletalMesh.Reset(); D->IdleAnim = A(TEXT("Idle")); D->WalkAnim = A(TEXT("Walk")); D->RunAnim = A(TEXT("Run")); D->EatAnim = A(TEXT("Eat")); D->DeathAnim = A(TEXT("Death"));
				D->MeshScale = FVector(1.f); D->MeshYawOffset = 0.f; D->bPlaceholder = false;
			}
		}
		Species.Add(D);
	}
	HumanSpecies = SpeciesIndex("Human");
	for (const UPTSpeciesData* D : Species) UE_LOG(LogTemp, Log, TEXT("[PTAnimals] %s model %s"), *D->SpeciesId.ToString(), D->SkeletalMesh.IsNull() ? (D->bPlaceholder ? TEXT("NONE (not drawn)") : TEXT("instanced mesh")) : *D->SkeletalMesh.ToSoftObjectPath().GetAssetName());
}

void UPTEcosystemSubsystem::FindWorldBounds()
{
	UWorld* W = GetWorld();
	FBox Box(ForceInit);
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		const FString Cls = It->GetClass()->GetName();
		if (Cls.Contains(TEXT("Landscape"))) Box += It->GetComponentsBoundingBox(true);
	}
	if (Box.IsValid && Box.GetExtent().X > 50000.f)
		Bounds = FBox2D(FVector2D(Box.Min.X, Box.Min.Y), FVector2D(Box.Max.X, Box.Max.Y));
	Bounds = Bounds.ExpandBy(-3000.f);
	HeightGrid.Init(TNumericLimits<float>::Lowest(), GridN * GridN);
}

void UPTEcosystemSubsystem::SampleRiver()
{
	RiverPts.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->GetClass()->GetName().Contains(TEXT("WaterBodyRiver"))) continue;
		if (USplineComponent* S = It->FindComponentByClass<USplineComponent>())
		{
			const float Len = S->GetSplineLength();
			for (float D = 0; D <= Len; D += 1000.f) RiverPts.Add(S->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World));
		}
	}
	if (RiverPts.Num() == 0)
	{
		for (float X = Bounds.Min.X; X < Bounds.Max.X; X += 1000.f) RiverPts.Add(FVector(X, 0, 0));
	}
	float Sum = 0; for (const FVector& P : RiverPts) Sum += P.Z; RiverZ = Sum / RiverPts.Num();
	UE_LOG(LogPTEco, Log, TEXT("[Eco] river samples %d, mean Z %.0f, bounds %s"), RiverPts.Num(), RiverZ, *Bounds.ToString());
}

FVector UPTEcosystemSubsystem::NearestRiver(const FVector& P, float* OutDist, int32* OutIdx) const
{
	float Best = TNumericLimits<float>::Max(); int32 BI = 0;
	for (int32 i = 0; i < RiverPts.Num(); i += 2)
	{
		const float D = FVector::DistSquared2D(P, RiverPts[i]);
		if (D < Best) { Best = D; BI = i; }
	}
	for (int32 i = FMath::Max(0, BI - 2); i <= FMath::Min(RiverPts.Num() - 1, BI + 2); ++i)
	{
		const float D = FVector::DistSquared2D(P, RiverPts[i]);
		if (D < Best) { Best = D; BI = i; }
	}
	if (OutDist) *OutDist = FMath::Sqrt(Best);
	if (OutIdx) *OutIdx = BI;
	return RiverPts.IsValidIndex(BI) ? RiverPts[BI] : FVector::ZeroVector;
}

// water depth at P: the river surface (spline height of the nearest river sample) above the ground; 0 when dry or away from the river
float UPTEcosystemSubsystem::WaterDepthAt(const FVector& P, float GZ, float* OutSurf) const
{
	if (!RiverPts.Num()) return 0.f;
	float RD = 1e9f; const FVector Rv = NearestRiver(P, &RD);
	if (RD > 3500.f) return 0.f;
	if (OutSurf) *OutSurf = Rv.Z;
	return FMath::Max(0.f, Rv.Z - GZ);
}

FVector UPTEcosystemSubsystem::BankPoint(const FVector& P, float Extra) const
{
	// nearest water: a spring / water hole if closer than the river
	float RD; NearestRiver(P, &RD);
	for (const FVector& Sp : Springs) if (FVector::Dist2D(Sp, P) + 3000.f < RD) { RD = FVector::Dist2D(Sp, P); }
	for (const FVector& Sp : Springs) if (FVector::Dist2D(Sp, P) == RD) return Sp + (P - Sp).GetSafeNormal2D() * 150.f;
	const FVector R = NearestRiver(P);
	FVector Dir = (P - R).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) Dir = FVector(1, 0, 0);
	// Walk outward from river spline to find the true shoreline (ground >= water surface Z)
	float ShoreD = 2200.f;
	bool bFoundShore = false;
	for (float d = 1200.f; d <= 4600.f; d += 150.f)
	{
		const FVector Probe = R + Dir * d;
		bool bOk = false;
		const float GZ = TraceGround(Probe.X, Probe.Y, bOk);
		if (bOk && GZ >= R.Z - 4.f)
		{
			ShoreD = d;
			bFoundShore = true;
			break;
		}
	}
	// Clamp negative drinking offsets so villagers/animals stand right at the shallow wet edge instead of wading deep
	const float SafeExtra = Extra < 0.f ? FMath::Clamp(Extra * 0.15f, -45.f, 0.f) : Extra;
	FVector Out = R + Dir * (bFoundShore ? (ShoreD + SafeExtra) : (2200.f + SafeExtra));
	bool bOkZ = false;
	const float FinalZ = TraceGround(Out.X, Out.Y, bOkZ);
	if (bOkZ) Out.Z = FinalZ;
	return Out;
}

float UPTEcosystemSubsystem::TraceGround(float X, float Y, bool& bOk) const
{
	bOk = false;
	UWorld* W = GetWorld();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PTEcoGround), false);
	if (Visuals) Q.AddIgnoredActor(Visuals);
	// S16: one multi-trace, take the first landscape hit (trees, water, props and people above it no longer make the trace give up)
	TArray<FHitResult> Hs; FCollisionResponseParams RP; RP.CollisionResponse.SetAllChannels(ECR_Overlap);
	W->LineTraceMultiByChannel(Hs, FVector(X, Y, 300000.f), FVector(X, Y, -300000.f), ECC_Visibility, Q, RP);
	for (const FHitResult& H : Hs) { AActor* A = H.GetActor(); if (A && A->GetClass()->GetName().Contains(TEXT("Landscape"))) { bOk = true; return H.ImpactPoint.Z; } }
	return 0.f;
}

static TMap<FIntPoint, float> GPTFineZ; // 16 Dec: 2 m height cache near the camera
float UPTEcosystemSubsystem::GroundZ(float X, float Y)
{
	// 16 Dec: the 256 x 256 grid has a point every ~23 m: on banks and slopes the blend was metres off the real ground, so animals
	// and people walked inside the hill or above the river bank. Near the camera (what you can see) use the real ground every 2 m.
	if (FVector2D::DistSquared(FVector2D(X, Y), FVector2D(CamPos)) < 30000.f * 30000.f)
	{
		const float fx = X / 200.f, fy = Y / 200.f; const int32 ix = FMath::FloorToInt(fx), iy = FMath::FloorToInt(fy); const float tx = fx - ix, ty = fy - iy;
		float H[4]; bool bAll = true;
		for (int32 k = 0; k < 4 && bAll; ++k)
		{
			const FIntPoint Kc(ix + (k & 1), iy + (k >> 1));
			if (const float* Z = GPTFineZ.Find(Kc)) { H[k] = *Z; continue; }
			bool bOk; const float Z = TraceGround(Kc.X * 200.f, Kc.Y * 200.f, bOk);
			if (bOk) { if (GPTFineZ.Num() > 3000000) GPTFineZ.Reset(); GPTFineZ.Add(Kc, Z); H[k] = Z; } else bAll = false;
		}
		if (bAll) return FMath::Lerp(FMath::Lerp(H[0], H[1], tx), FMath::Lerp(H[2], H[3], tx), ty);
	}
	const FVector2D Sz = Bounds.GetSize();
	const float fx = FMath::Clamp((X - Bounds.Min.X) / Sz.X * (GridN - 1), 0.f, GridN - 1.001f);
	const float fy = FMath::Clamp((Y - Bounds.Min.Y) / Sz.Y * (GridN - 1), 0.f, GridN - 1.001f);
	const int32 ix = (int32)fx, iy = (int32)fy;
	const float tx = fx - ix, ty = fy - iy;
	float H[4];
	const int32 Ofs[4][2] = { {0,0},{1,0},{0,1},{1,1} };
	for (int32 k = 0; k < 4; ++k)
	{
		const int32 gx = ix + Ofs[k][0], gy = iy + Ofs[k][1];
		float& Cell = HeightGrid[gy * GridN + gx];
		if (Cell == TNumericLimits<float>::Lowest())
		{
			bool bOk; const float Z = TraceGround(Bounds.Min.X + gx * Sz.X / (GridN - 1), Bounds.Min.Y + gy * Sz.Y / (GridN - 1), bOk);
			if (bOk) Cell = Z; // don't cache a failed trace (landscape not streamed yet) - that put far-village cameras underground
			H[k] = bOk ? Z : RiverZ + 300.f; continue;
		}
		H[k] = Cell;
	}
	const float Grid = FMath::Lerp(FMath::Lerp(H[0], H[1], tx), FMath::Lerp(H[2], H[3], tx), ty);
	return Grid;
}

EPTBiome UPTEcosystemSubsystem::BiomeAt(const FVector& P)
{
	float D; NearestRiver(P, &D);
	if (D < 2600.f) return EPTBiome::River;
	const float H = GroundZ(P.X, P.Y) - RiverZ;
	const float N = FMath::PerlinNoise2D(FVector2D(P.X, P.Y) / 60000.f);
	if (H > 800.f && N > -0.05f) return EPTBiome::Forest;
	return EPTBiome::Meadow;
}

FVector UPTEcosystemSubsystem::RandomPointInBiome(EPTBiome B, const FVector* Near, float Radius)
{
	FVector P = FVector::ZeroVector;
	for (int32 Try = 0; Try < 40; ++Try)
	{
		if (Near) P = *Near + FVector(Rng.FRandRange(-Radius, Radius), Rng.FRandRange(-Radius, Radius), 0);
		else P = FVector(Rng.FRandRange(Bounds.Min.X, Bounds.Max.X), Rng.FRandRange(Bounds.Min.Y, Bounds.Max.Y), 0);
		P.X = FMath::Clamp(P.X, Bounds.Min.X, Bounds.Max.X); P.Y = FMath::Clamp(P.Y, Bounds.Min.Y, Bounds.Max.Y);
		if (B == EPTBiome::River)
		{
			int32 Idx = Rng.RandRange(0, RiverPts.Num() - 1);
			if (Near) NearestRiver(*Near, nullptr, &Idx), Idx = FMath::Clamp(Idx + Rng.RandRange(-20, 20), 0, RiverPts.Num() - 1);
			const FVector R = RiverPts[Idx];
			const FVector Side = FVector::CrossProduct(((RiverPts[FMath::Min(Idx + 1, RiverPts.Num() - 1)] - RiverPts[FMath::Max(Idx - 1, 0)]).GetSafeNormal2D()), FVector::UpVector);
			P = R + Side * (Rng.FRandRange(0.f, 1.f) < 0.5f ? -1.f : 1.f) * Rng.FRandRange(500.f, 1800.f);
			break;
		}
		float D; NearestRiver(P, &D);
		if (D < 2800.f) continue;
		if (B == EPTBiome::Any || BiomeAt(P) == B) break;
	}
	P.Z = GroundZ(P.X, P.Y);
	return P;
}

int32 UPTEcosystemSubsystem::SpawnAgent(int32 Sp, const FVector& P, int32 Group, float AgeDays, int8 Tribe, uint8 Role)
{
	if (!Species.IsValidIndex(Sp) || !Species[Sp]) return INDEX_NONE;
	const UPTSpeciesData* D = Species[Sp];
	int32 I;
	if (FreeAgents.Num()) I = FreeAgents.Pop(); else I = Agents.AddDefaulted();
	FPTAgent& A = Agents[I];
	A = FPTAgent();
	A.Species = Sp; A.Group = Group; A.Tribe = Tribe; A.Role = Role; A.bAlive = true;
	A.Pos = P; A.Target = P; A.Yaw = Rng.FRandRange(0, 360);
	A.Health = D->MaxHealth; A.AgeDays = AgeDays; A.LifeDays = D->LifespanDays * Rng.FRandRange(0.7f, 1.15f);
	A.Hunger = Rng.FRandRange(5, 45); A.Thirst = Rng.FRandRange(5, 45); A.Energy = Rng.FRandRange(50, 100);
	A.Offset = FVector(Rng.FRandRange(-1, 1), Rng.FRandRange(-1, 1), 0) * (D->BodySizeCm.X * 2.5f + 300.f);
	A.Scale = FMath::Lerp(0.55f, 1.f, FMath::Clamp(AgeDays / FMath::Max(1.f, D->MaturityDays), 0.f, 1.f)) * Rng.FRandRange(0.92f, 1.08f);
	A.SimAccum = Rng.FRandRange(0.f, FarStepSeconds);
	A.ThinkTimer = Rng.FRandRange(0.f, 1.f);
	A.bFemale = Rng.FRand() < 0.5f;
	A.Genes.Size = Rng.FRandRange(0.92f, 1.08f); A.Genes.Strength = Rng.FRandRange(0.9f, 1.1f); A.Genes.Speed = Rng.FRandRange(0.92f, 1.08f); A.Genes.Fertility = Rng.FRandRange(0.85f, 1.15f);
	if (Tribe >= 0 && Tribe < 4) A.TribeMix[Tribe] = 1.f;
	A.Scale = AdultScale(A) * FMath::Lerp(0.3f, 1.f, FMath::Clamp(AgeDays / FMath::Max(1.f, D->MaturityDays), 0.f, 1.f));
	if (D->Movement == EPTMovement::Air) A.State = EPTCreatureState::Circle;
	if (D->SpeciesId == "Crocodile") A.State = EPTCreatureState::Ambush;
	return I;
}

int32 UPTEcosystemSubsystem::SpawnGroup(int32 Sp, const FVector& Center, int32 Count)
{
	const int32 G = Groups.AddDefaulted();
	Groups[G].Species = Sp; Groups[G].Home = Center; Groups[G].Goal = Center;
	const UPTSpeciesData* D = Species[Sp];
	for (int32 k = 0; k < Count; ++k)
	{
		FVector P = Center + FVector(Rng.FRandRange(-1500, 1500), Rng.FRandRange(-1500, 1500), 0);
		if (D->Movement == EPTMovement::Air) P.Z = GroundZ(P.X, P.Y) + Rng.FRandRange(2500, 5000);
		else P.Z = GroundZ(P.X, P.Y);
		const float Age = Rng.FRandRange(0.f, D->LifespanDays * 0.6f);
		const int32 I = SpawnAgent(Sp, P, G, Age);
		if (k == 0) Groups[G].Leader = I;
	}
	return G;
}

void UPTEcosystemSubsystem::KillAgent(int32 I, bool bViolent, int32 Killer)
{
	if (!Agents.IsValidIndex(I)) return;
	FPTAgent& A = Agents[I];
	if (!A.bAlive) return;
	if (!Species.IsValidIndex(A.Species) || !Species[A.Species]) return;
	const bool bKillerOk = Agents.IsValidIndex(Killer) && Species.IsValidIndex(Agents[Killer].Species) && Species[Agents[Killer].Species];
	// S30 content rule: animals never kill women or children - they break free and run home
	if (Species[A.Species]->bIsHuman && bKillerOk && !Species[Agents[Killer].Species]->bIsHuman && (A.bFemale || A.AgeDays < Species[A.Species]->MaturityDays || FamChild(I)))
	{ A.Health = FMath::Max(A.Health, Species[A.Species]->MaxHealth * 0.3f); A.State = EPTCreatureState::Flee; A.Fear = 100.f; A.StateTime = 0.f; if (Tribes.IsValidIndex(A.Tribe)) A.Target = Tribes[A.Tribe].Village; A.TargetAgent = INDEX_NONE; A.Speed = 0.f;
	  FPTAgent& KA0 = Agents[Killer]; KA0.State = EPTCreatureState::Wander; KA0.TargetAgent = INDEX_NONE; KA0.Target = KA0.Pos + (KA0.Pos - A.Pos).GetSafeNormal2D() * 3000.f; { static TMap<int32, double> GLastEsc; const double Nw = FPlatformTime::Seconds(); double& Le = GLastEsc.FindOrAdd(I); if (Nw - Le > 25.0) { Le = Nw; UE_LOG(LogPTEco, Log, TEXT("[Eco] villager %d escaped a %s"), I, *Species[KA0.Species]->SpeciesId.ToString());
		  if (Tribes.IsValidIndex(A.Tribe)) { Tribes[A.Tribe].Danger.Add(A.Pos); Tribes[A.Tribe].DangerUntil.Add(DayCounter + 3.f); } // S32: the tribe remembers where it struck and keeps away for a few days
		  if (Tribes.IsValidIndex(A.Tribe)) { const FString Who = Soc.IsValidIndex(I) && Soc[I].bInit ? Soc[I].Name : FString(TEXT("A villager")); const FString Sp = Species[KA0.Species]->SpeciesId.ToString().ToLower();
		    SocLogAt(A.Tribe, Sp == TEXT("crocodile") ? FString::Printf(TEXT("A crocodile burst from the water at %s, who tore free and ran for camp!"), *Who) : FString::Printf(TEXT("A %s attacked %s, who broke free and fled!"), *Sp, *Who), A.Pos, I); } } } return; }
	A.bAlive = false;
	const bool bByCroc = bKillerOk && Species[Agents[Killer].Species]->SpeciesId == "Crocodile";
	const bool bVictimHuman = Species[A.Species]->bIsHuman;
	if (bKillerOk)
	{
		FPTAgent& KA = Agents[Killer];
		const UPTSpeciesData* KD = Species[KA.Species];
		if (bVictimHuman && !KD->bIsHuman)
		{
			KA.HumanKills++; TotalManKills++; LastHumanKillPos = A.Pos;
			if (Tribes.IsValidIndex(A.Tribe)) { Tribes[A.Tribe].Danger.Add(A.Pos); Tribes[A.Tribe].DangerUntil.Add(DayCounter + 10.f); }
			if (Tribes.IsValidIndex(A.Tribe)) { const FString Who = Soc.IsValidIndex(I) && Soc[I].bInit ? Soc[I].Name : FString(TEXT("A villager")); SocLogAt(A.Tribe, bByCroc ? FString::Printf(TEXT("%s was seized by a crocodile and dragged under."), *Who) : FString::Printf(TEXT("%s was killed by a %s."), *Who, *KD->SpeciesId.ToString().ToLower()), A.Pos, Killer); } UE_LOG(LogPTEco, Log, TEXT("[Eco] %s killed a %s villager%s (agent %d male adult, %.0f from camp)"), *KD->SpeciesId.ToString(), A.Tribe >= 0 ? GTribeNames[A.Tribe] : TEXT("?"), bByCroc ? TEXT(" (death roll, dragged under)") : TEXT(""), I, Tribes.IsValidIndex(A.Tribe) ? FVector::Dist2D(A.Pos, Tribes[A.Tribe].Village) : -1.f);
		}
		if (KD->bIsHuman && !bVictimHuman && Species[A.Species]->Danger >= 0.5f && Tribes.IsValidIndex(KA.Tribe)) Tribes[KA.Tribe].PredatorKills++;
	}
	TotalDeaths++;
	if (bViolent) { TotalKills++; LastKillPos = A.Pos; }
	if (A.Tribe >= 0 && Tribes.IsValidIndex(A.Tribe)) Tribes[A.Tribe].Deaths++;
	const UPTSpeciesData* D = Species[A.Species];
	{
		FVector P = A.Pos; P.Z = GroundZ(P.X, P.Y);
		int32 C;
		if (bByCroc)
		{
			const FVector R = NearestRiver(A.Pos);
			if (bViolent) SpawnBlood(P, D->BodySizeCm.X, A.Yaw, true, R);
			C = AddCarcass(R + FVector(0, 0, -150.f), A.Species, D->MeatAmount * A.Scale, A.Yaw);
			Carcasses[C].bUnderwater = true;
		}
		else
		{
			C = AddCarcass(P, A.Species, D->MeatAmount * A.Scale, A.Yaw);
			if (bViolent) SpawnBlood(P, D->BodySizeCm.X, A.Yaw);
		}
		Carcasses[C].Tribe = A.Tribe;
		if (bVictimHuman && A.Person != INDEX_NONE && PersonPool.IsValidIndex(A.Person) && PersonPool[A.Person] && !Carcasses[C].bUnderwater)
		{ // the body falls (death clip) and stays where it fell
			APTPerson* Pp = PersonPool[A.Person]; Pp->AgentIndex = -2; Pp->SetDead(true, (int32)(I * 7 + (bViolent ? 3 : 0)));
			if (APTPerson** Old = CorpsePersons.Find(C)) if (*Old && *Old != Pp) { (*Old)->SetDead(false); (*Old)->AgentIndex = INDEX_NONE; (*Old)->SetActorHiddenInGame(true); }
			CorpsePersons.Add(C, Pp); A.Person = INDEX_NONE;
		}
		Carcasses[C].bDismembered = bViolent && (A.LostLimbs > 0 || (bKillerOk && Species[Agents[Killer].Species]->Danger >= 0.9f));
	}
	if (A.Group != INDEX_NONE && Groups.IsValidIndex(A.Group) && Groups[A.Group].Leader == I)
	{
		Groups[A.Group].Leader = INDEX_NONE;
		for (int32 j = 0; j < Agents.Num(); ++j) if (Agents[j].bAlive && Agents[j].Group == A.Group) { Groups[A.Group].Leader = j; break; }
	}
	if (A.Creature != INDEX_NONE && CreaturePool.IsValidIndex(A.Creature) && CreaturePool[A.Creature])
	{
		CreaturePool[A.Creature]->SetActorHiddenInGame(true);
		CreaturePool[A.Creature]->AgentIndex = INDEX_NONE;
	}
	A.Creature = INDEX_NONE;
	FreeAgents.Add(I);
}

int32 UPTEcosystemSubsystem::AddCarcass(const FVector& P, int32 Sp, float Meat, float Yaw)
{
	int32 I = Carcasses.IndexOfByPredicate([](const FPTCarcass& C) { return !C.bAlive; });
	if (I == INDEX_NONE) I = Carcasses.AddDefaulted();
	FPTCarcass& C = Carcasses[I];
	C = FPTCarcass();
	C.Pos = P; C.Species = Sp; C.Meat = Meat; C.AgeHours = 0; C.Yaw = Yaw; C.bAlive = true;
	LastCarcass = I;
	return I;
}

void UPTEcosystemSubsystem::RebuildGrid()
{
	for (auto& Pair : Cells) Pair.Value.Reset();
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i];
		if (!A.bAlive) continue;
		Cells.FindOrAdd(FIntPoint(FMath::FloorToInt(A.Pos.X / CellSize), FMath::FloorToInt(A.Pos.Y / CellSize))).Add(i);
	}
}

// ForNear is defined inline in PTEcosystemSubsystem.h (was duplicated in PTCulture.cpp; collided in unity builds)

void UPTEcosystemSubsystem::SeedWorld()
{
	for (int32 s = 0; s < Species.Num(); ++s)
	{
		const UPTSpeciesData* D = Species[s];
		if (D->bIsHuman) continue;
		int32 Target = FMath::RoundToInt(D->MaxPopulation * 0.7f);
		while (Target > 0)
		{
			const int32 N = FMath::Min(Target, Rng.RandRange(D->GroupMin, D->GroupMax));
			FVector C = RandomPointInBiome(D->Biome);
			if (D->Movement == EPTMovement::Air) C.Z += 3000.f;
			SpawnGroup(s, C, N);
			Target -= N;
		}
	}
}

void UPTEcosystemSubsystem::SeedTribes()
{
	Tribes.Reset();
	if (HumanSpecies == INDEX_NONE || RiverPts.Num() < 10) return;
	const float Fr[4] = { 0.18f, 0.42f, 0.64f, 0.86f };
	for (int32 t = 0; t < 4; ++t)
	{
		FPTTribeState T; T.Tribe = (ETribe)t;
		const int32 Idx = FMath::Clamp((int32)(RiverPts.Num() * Fr[t]), 1, RiverPts.Num() - 2);
		const FVector Dir = (RiverPts[Idx + 1] - RiverPts[Idx - 1]).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector) * ((t % 2) ? 1.f : -1.f);
		T.Village = RiverPts[Idx] + Side * 7000.f; T.Village.Z = GroundZ(T.Village.X, T.Village.Y);
		for (int32 o = 0; o < 4; ++o) T.Relation[o] = (o == t) ? 100.f : Rng.FRandRange(-30.f, 40.f);
		const int32 TI = Tribes.Add(T);
		const int32 G = Groups.AddDefaulted(); Groups[G].Species = HumanSpecies; Groups[G].Home = T.Village; Groups[G].Goal = T.Village;
		if (FParse::Param(FCommandLine::Get(), TEXT("PTOldStart"))) GPTStartFresh = 0;
		if (GPTStartFresh) // fresh start: 16 adults (8 men, 8 women), no elders, no children
		{
			const float Mat = Species[HumanSpecies]->MaturityDays;
			for (int32 k = 0; k < 16; ++k)
			{
				FVector P = T.Village + FVector(Rng.FRandRange(-500, 500), Rng.FRandRange(-500, 500), 0); P.Z = GroundZ(P.X, P.Y);
				const int32 I = SpawnAgent(HumanSpecies, P, G, Mat * Rng.FRandRange(1.05f, 1.7f), (int8)TI, (uint8)(k % 4));
				if (!Agents.IsValidIndex(I)) continue;
				Agents[I].bFemale = (k % 2) == 0; Agents[I].Pregnant = 0;
				if (Agents[I].LifeDays > 0.f) Agents[I].AgeDays = FMath::Max(Mat * 1.05f, FMath::Min(Agents[I].AgeDays, Agents[I].LifeDays * Rng.FRandRange(0.42f, 0.58f))); // prime-age adults, nobody old
				if (k == 1) Groups[G].Leader = I;
			}
		}
		else for (int32 k = 0; k < VillagersPerTribe; ++k)
		{
			FVector P = T.Village + FVector(Rng.FRandRange(-1200, 1200), Rng.FRandRange(-1200, 1200), 0); P.Z = GroundZ(P.X, P.Y);
			const uint8 Role = (uint8)(k % 4);
			const int32 I = SpawnAgent(HumanSpecies, P, G, Rng.FRandRange(300.f, 1300.f), (int8)TI, Role);
			if (k == 0) Groups[G].Leader = I;
			if (T.Tribe == ETribe::Floresiensis && k >= 2 && (k % 4) == 3 && Agents.IsValidIndex(I) && Species.IsValidIndex(HumanSpecies)) Agents[I].AgeDays = Species[HumanSpecies]->MaturityDays * Rng.FRandRange(0.18f, 0.62f); // S27: Floresiensis start with real children (~3-10 y)
		}
		if (Res)
		{
			if (GPTStartFresh) { for (int32 r = 0; r <= (int32)EResourceType::Tusk; ++r) { const int32 Have = Res->GetAmount(T.Tribe, (EResourceType)r); if (Have > 0) Res->RemoveResource(T.Tribe, (EResourceType)r, Have); } // nothing but the starting stock
				// fresh start: a week of food (16 people x 2 meals x 7 days), just enough for 2 huts (poles 10, hides 4, grass 10 each) and a fire pit (wood 5, stone 8)
				Res->AddResource(T.Tribe, EResourceType::Food, 16 * 2 * 7); Res->AddResource(T.Tribe, EResourceType::Water, 16 * 2 * 7); // and a week of water skins
				Res->AddResource(T.Tribe, EResourceType::Poles, 20); Res->AddResource(T.Tribe, EResourceType::Hides, 8); Res->AddResource(T.Tribe, EResourceType::Grass, 20);
				Res->AddResource(T.Tribe, EResourceType::Wood, 5); Res->AddResource(T.Tribe, EResourceType::Stone, 11); // the stores keep a quarter of the stone pile as flint: 9 stone + 2 flint
			} else {
			Res->AddResource(T.Tribe, EResourceType::Food, 120);
			Res->AddResource(T.Tribe, EResourceType::Wood, 60); Res->AddResource(T.Tribe, EResourceType::Poles, 20); Res->AddResource(T.Tribe, EResourceType::Grass, 30); // S14 starting bundles
			Res->AddResource(T.Tribe, EResourceType::Water, 60); }
		}
	}
}

void UPTEcosystemSubsystem::SeedFish()
{
	Fish.Reset(); SchoolCenters.Reset(); SchoolRiverIdx.Reset();
	const int32 Schools = FMath::Max(1, FishCount / 25);
	for (int32 s = 0; s < Schools; ++s)
	{
		const int32 Idx = Rng.RandRange(0, RiverPts.Num() - 1);
		SchoolRiverIdx.Add(Idx);
		SchoolCenters.Add(RiverPts[Idx] + FVector(0, 0, -120.f));
		for (int32 k = 0; k < 25; ++k)
		{
			FPTFish F; F.School = s; F.Pos = SchoolCenters.Last() + FVector(Rng.FRandRange(-300, 300), Rng.FRandRange(-300, 300), Rng.FRandRange(-60, 40));
			F.Vel = FVector(Rng.FRandRange(-50, 50), Rng.FRandRange(-50, 50), 0);
			Fish.Add(F);
		}
	}
}

void UPTEcosystemSubsystem::BuildVisuals()
{
	UWorld* W = GetWorld();
	FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
	Visuals = W->SpawnActor<APTEcosystemVisuals>(APTEcosystemVisuals::StaticClass(), FTransform::Identity, SP);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	auto Make = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, float CullDist, bool bShadow)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
		C->SetupAttachment(Visuals->GetRootComponent());
		C->SetStaticMesh(Mesh);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bShadow);
		C->SetCullDistances(0, (int32)CullDist);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		return C;
	};
	for (UPTSpeciesData* D : Species)
	{
		UStaticMesh* M = D->InstanceMesh.LoadSynchronous();
		if (!M) M = Cube;
		SpeciesISM.Add(Make(M, D->InstanceMaterial.LoadSynchronous(), RenderRadius, D->Movement != EPTMovement::Air));
	}
	UMaterialInterface* CarcMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Species/MI_PH_Carcass.MI_PH_Carcass"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* FishMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Species/MI_PH_Fish.MI_PH_Fish"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* HutMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Species/MI_PH_Hut.MI_PH_Hut"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	CarcassISM = Make(Cube, CarcMat, RenderRadius, true);
	FishISM = Make(Cube, FishMat, 30000.f, false);
	UStaticMesh* HutMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Huts/SM_HideHut.SM_HideHut"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bRealHut = HutMesh != nullptr;
	HutISM = Make(bRealHut ? HutMesh : Cone, bRealHut ? nullptr : HutMat, 400000.f, true);
	if (UStaticMesh* PropMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Huts/SM_CampProps.SM_CampProps"), nullptr, LOAD_NoWarn | LOAD_Quiet)) PropISM = Make(PropMesh, nullptr, 250000.f, true);
	{ UStaticMesh* GM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S2/SM_PT_Grave.SM_PT_Grave"), nullptr, LOAD_NoWarn | LOAD_Quiet); bGraveMesh = GM != nullptr; GraveISM = GM ? Make(GM, nullptr, 60000.f, true) : Make(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")), HutMat, 60000.f, true); }
	NestISM = Make(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")), HutMat, 60000.f, false);
	// water holes: shallow muddy ponds at each spring
	UMaterialInterface* PondMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Weather/M_PT_Pond.M_PT_Pond"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	PondISM = Make(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")), PondMat, 200000.f, false);
	if (PondISM)
	{
		TArray<FTransform> PT;
		for (const FVector& S : Springs)
		{
			const float R = Rng.FRandRange(5.f, 9.f);
			float MinZ = GroundZ(S.X, S.Y);
			for (int32 k = 0; k < 6; ++k) { const float Ang = k * PI / 3.f; MinZ = FMath::Min(MinZ, GroundZ(S.X + FMath::Cos(Ang) * R * 45.f, S.Y + FMath::Sin(Ang) * R * 45.f)); }
			PT.Add(FTransform(FRotator(0, Rng.FRandRange(0.f, 360.f), 0), FVector(S.X, S.Y, MinZ + 4.f), FVector(R, R * Rng.FRandRange(0.6f, 1.f), 0.03f)));
		}
		PondISM->AddInstances(PT, false, true);
	}
	RebuildHuts();
}

static int32 GPTWPAll = 0; static FAutoConsoleVariableRef CVPTWPAll(TEXT("pt.wpall"), GPTWPAll, TEXT("S16 test: override the world-partition loading range at begin play (off: no measurable help)"));
void UPTEcosystemSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// S16: load the whole (small) world-partition map instead of streaming cells around the camera: camera jumps showed black void ground and late-loading people
	if (GEngine && GPTWPAll) for (int32 g = 0; g < 4; ++g) GEngine->Exec(&InWorld, *FString::Printf(TEXT("wp.Runtime.OverrideRuntimeSpatialHashLoadingRange -grid=%d -range=1000000"), g));
	Rng.Initialize(20261212);
	Time = InWorld.GetSubsystem<UPTTimeSubsystem>();
	Weather = InWorld.GetSubsystem<UPTWeatherSubsystem>();
	PeopleLooks = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	{ extern void PTBuildChildMorphs(const UPTPeopleLooks*); PTBuildChildMorphs(PeopleLooks); } // S21
	Res = InWorld.GetSubsystem<UPTSettlementResourceSubsystem>();
	LoadSpecies();
	FindWorldBounds();
	SampleRiver();
	for (int32 k = 0; k < 90; ++k) { FVector Sp = RandomPointInBiome(EPTBiome::Any); Springs.Add(Sp); }
	SeedTribes();
	BuildVisuals();
	SeedWorld();
	SeedFish();
	bStarted = true;
	UE_LOG(LogPTEco, Log, TEXT("[Eco] started: %s"), *GetStatsString());
}

void UPTEcosystemSubsystem::Deinitialize()
{
	bStarted = false;
	Super::Deinitialize();
}

static int32 GPTDemoInfants = 1; static FAutoConsoleVariableRef CVDemoInfants(TEXT("pt.demo.infants"), GPTDemoInfants, TEXT("seed one infant (held by its mother) per camp at start"));
static int32 GPTDemoPreg = 1; static FAutoConsoleVariableRef CVDemoPreg(TEXT("pt.demo.preg"), GPTDemoPreg, TEXT("demo: seed one late pregnancy per camp (births at about 4, 8, 12, 16 real minutes) and one mid pregnancy, so births happen during hands-off play"));
static int32 GPTStreamBlock = 1; static FAutoConsoleVariableRef CVStreamBlock(TEXT("pt.streamblock"), GPTStreamBlock, TEXT("block on World Partition streaming for a few frames after a far camera jump"));
static int32 GPTMorphProbe = 0; static FAutoConsoleVariableRef CVPTMorphProbe(TEXT("pt.morph.probe"), GPTMorphProbe, TEXT("step 8: log skinned meshes whose morph weight count does not match their mesh, for the first frames"));
static void PTMorphProbe(UWorld* W)
{
	static int32 N = 0; if (!GPTMorphProbe || N > 6) return; ++N;
	int32 Bad = 0, All = 0;
	for (TObjectIterator<USkinnedMeshComponent> It; It; ++It)
	{
		USkinnedMeshComponent* C = *It; if (!C || C->GetWorld() != W || !C->IsRegistered()) continue;
		const USkeletalMesh* M = Cast<USkeletalMesh>(C->GetSkinnedAsset()); if (!M) continue; ++All;
		int32 NM = M->GetMorphTargets().Num(); const int32 NW = C->MorphTargetWeights.Num();
		if (const FSkeletalMeshRenderData* RD = M->GetResourceForRendering()) { FString LS; bool bB = false; for (const FSkeletalMeshLODRenderData& LD : RD->LODRenderData) { LS += FString::Printf(TEXT("%u/"), LD.MorphTargetVertexInfoBuffers.GetNumMorphs()); if (LD.MorphTargetVertexInfoBuffers.GetNumMorphs() != (uint32)NW && LD.MorphTargetVertexInfoBuffers.GetNumMorphs() > 0) bB = true; } if (bB) { NM = -1; if (Bad < 3) UE_LOG(LogTemp, Warning, TEXT("[PTMorph] %s lod buffers %s forced %d pred %d"), *M->GetName(), *LS, C->GetForcedLOD(), C->GetPredictedLODLevel()); } }
		if (NM != NW && Bad++ < 25) UE_LOG(LogTemp, Warning, TEXT("[PTMorph] frame %d %s.%s mesh %s morphs %d weights %d leader %s visible %d"), N, C->GetOwner() ? *C->GetOwner()->GetName() : TEXT("-"), *C->GetName(), *M->GetName(), NM, NW, C->LeaderPoseComponent.IsValid() ? *C->LeaderPoseComponent->GetName() : TEXT("-"), C->IsVisible() ? 1 : 0);
	}
	UE_LOG(LogTemp, Log, TEXT("[PTMorph] frame %d: %d of %d skinned meshes mismatched"), N, Bad, All);
}
void UPTEcosystemSubsystem::Tick(float Dt)
{
	PTMorphProbe(GetWorld());	PTPollCommandFile(GetWorld());
	if (!bSocInit && HumanSpecies != INDEX_NONE && Agents.Num() > 0 && Tribes.Num() > 0) { bSocInit = true; SocInit(); }
	FrontTick(Dt);
	{ // demo: no ground pop-in after camera jumps - when the view moves far in one frame, block until World Partition has streamed the new cells (short hitch instead of 10-25 s of missing landscape)
		static FVector GPTLastCam = FVector::ZeroVector; static int32 GPTBlockN = 0;
		if (GPTStreamBlock) if (APlayerController* PCc = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr) if (PCc->PlayerCameraManager)
		{ const FVector Cc = PCc->PlayerCameraManager->GetCameraLocation(); if (FVector::DistSquared2D(Cc, GPTLastCam) > 6000.f * 6000.f) GPTBlockN = 3; GPTLastCam = Cc; }
		if (GPTBlockN > 0) { --GPTBlockN; GetWorld()->BlockTillLevelStreamingCompleted(); }
	}
	{ /* S30 demo: mammoth herd near the camp at start so it is seen in play */ static bool bMamNear = false; if (GPTMamNear && !bMamNear && Tribes.Num() && Agents.Num() && GetWorld() && GetWorld()->GetTimeSeconds() > 8.f) { bMamNear = true; GPTMamNoView = true; ViewMammothCalf(0.f, 0.f); GPTMamNoView = false; } }
	{ // S30 demo: births during hands-off play (labour happens off screen inside a hut, see GiveBirth)
		static bool bPregSeeded = false;
		if (GPTDemoPreg && !GPTStartFresh && !bPregSeeded && Tribes.Num() && GetWorld() && GetWorld()->GetTimeSeconds() > 6.f) { bPregSeeded = true; const int32 HS = SpeciesIndex("Human");
			const float SPD = Time ? FMath::Max(1.f, Time->RealSecondsPerDay) : 720.f;
			if (HS != INDEX_NONE) for (int32 t = 0; t < Tribes.Num(); ++t)
			{
				const UPTSpeciesData* HD = Species[HS]; int32 Set = 0;
				for (int32 i = 0; i < Agents.Num() && Set < 2; ++i) { FPTAgent& W = Agents[i]; if (!W.bAlive || W.Tribe != t || W.Species != HS || !W.bFemale || W.Pregnant > 0.f || BabyMothers.Contains(i) || W.AgeDays < HD->MaturityDays * 1.05f || (W.LifeDays > 0.f && W.AgeDays > W.LifeDays * 0.6f)) continue;
					bool bMom = false; for (const FPTAgent& B : Agents) if (B.bAlive && B.Mother == i && B.AgeDays < HD->MaturityDays * 0.12f) { bMom = true; break; } if (bMom) continue;
					W.Pregnant = Set == 0 ? (240.f + 240.f * t) / SPD : HD->GestationDays * 0.45f; W.SireGenes = W.Genes; for (int32 k = 0; k < 4; ++k) W.SireMix[k] = W.TribeMix[k];
					UE_LOG(LogTemp, Log, TEXT("[PTBirth] demo seed tribe %d woman %d preg %.2f days"), t, i, W.Pregnant); ++Set; }
			} }
	}
	{
		static int32 GPTSeedTries = 0; // demo: every camp starts with one infant in its mother's arms (the start population had no babies, so nobody was ever carried)
		if (GPTDemoInfants && !GPTStartFresh && GPTSeedTries < 3 && Tribes.Num() && GetWorld() && GetWorld()->GetTimeSeconds() > 3.f) { ++GPTSeedTries; const int32 HS = SpeciesIndex("Human");
			if (HS != INDEX_NONE) for (int32 t = 0; t < Tribes.Num(); ++t)
			{
				const float Mat = Species[HS]->MaturityDays; bool bHas = false; int32 Mom = INDEX_NONE;
				for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& B = Agents[i]; if (!B.bAlive || B.Tribe != t || B.Species != HS) continue;
					if (B.AgeDays < Mat * 0.12f && B.Mother != INDEX_NONE) bHas = true;
					else if (Mom == INDEX_NONE && B.bFemale && B.AgeDays > Mat * 1.1f && (B.LifeDays <= 0.f || B.AgeDays < B.LifeDays * 0.6f)) Mom = i; }
				if (bHas || Mom == INDEX_NONE) continue;
				const int32 Bb = SpawnAgent(HS, Agents[Mom].Pos, Agents[Mom].Group, Mat * 0.03f, (int8)t, 0);
				if (Agents.IsValidIndex(Bb)) { Agents[Bb].Mother = Mom; Agents[Bb].bFemale = (t % 2) == 1; UE_LOG(LogTemp, Log, TEXT("[PTBaby] tribe %d infant %d with mother %d"), t, Bb, Mom); }
			} }
	}
	ObsT -= Dt; if (ObsT <= 0.f) { ObsT = 3.f; RebuildObstacles(); }
	SeparateAgents(Dt);
	if (bStarted) { OrdersTick(FMath::Min(Dt, 0.1f)); StoresTick(Dt); ForestTick(Dt); }
	S2Tick(Dt);
	if (GPTStartFresh) FreshTick(Dt);
	{ // demo: the world does not wait for the player - a first raid between tribes a few minutes into play (warriors are adult men; children are never targeted)
		static float GPTRaidClock = 0.f; static bool bFirstRaid = false;
		if (UIMode == 2 && !bFirstRaid && Tribes.Num() >= 2) { GPTRaidClock += Dt; if (GPTRaidClock > GPTFirstRaidSecs) { bFirstRaid = true; int32 A = INDEX_NONE; for (int32 t = 0; t < 4 && t < Tribes.Num(); ++t) if (t != UITribe && (A == INDEX_NONE || Religion[t] == 2)) A = t; if (A != INDEX_NONE) { DebugRaid(A, UITribe); UE_LOG(LogTemp, Log, TEXT("[PTRaid] opening raid %d -> %d"), A, UITribe); } } }
	}
	if (GPTViewRetry > 0) { --GPTViewRetry; GPTInReaim = true; ViewPointAt(GPTVRLoc, GPTVRDist, GPTVRH, GPTVRYaw, GPTVRLookZ); GPTInReaim = false; }
	if (GPTFollow >= 0 && Agents.IsValidIndex(GPTFollow) && !Species[Agents[GPTFollow].Species]->bIsHuman) { static float LT = 0.f; LT += Dt; if (LT > 1.f) { LT = 0.f; const FPTAgent& FA = Agents[GPTFollow]; APTCreature* Cr = CreaturePool.IsValidIndex(FA.Creature) ? CreaturePool[FA.Creature] : nullptr;
		{ bool bT = false; const float TZ = TraceGround(FA.Pos.X, FA.Pos.Y, bT); UE_LOG(LogTemp, Log, TEXT("[PTFollow] trace z %.0f ok %d vis %d"), TZ, bT ? 1 : 0, (Cr && Cr->Body) ? (int32)Cr->Body->IsVisible() : -1); }
		UE_LOG(LogTemp, Log, TEXT("[PTFollow] agent %d alive %d pos %s ground %.0f state %d creature %d actor %s hidden %d mesh %s ext %s"), GPTFollow, FA.bAlive ? 1 : 0, *FA.Pos.ToCompactString(), GroundZ(FA.Pos.X, FA.Pos.Y), (int32)FA.State, FA.Creature, Cr ? *Cr->GetActorLocation().ToCompactString() : TEXT("-"), Cr ? (int32)Cr->IsHidden() : -1,
			(Cr && Cr->Body && Cr->Body->GetSkeletalMeshAsset()) ? *Cr->Body->GetSkeletalMeshAsset()->GetName() : TEXT("-"), (Cr && Cr->Body) ? *Cr->Body->Bounds.BoxExtent.ToCompactString() : TEXT("-")); } }
	if (GPTFollow >= 0 && Agents.IsValidIndex(GPTFollow) && Agents[GPTFollow].bAlive) { const FPTAgent& FA = Agents[GPTFollow]; ViewPointAt(FA.Pos + (GPTFollowStatic ? FRotator(0, FA.Yaw, 0).Vector() * 110.f : FVector::ZeroVector), GPTFollowDist, GPTFollowH + FMath::Max(0.f, FA.Pos.Z - GroundZ(FA.Pos.X, FA.Pos.Y)), FA.Yaw + 90.f, GPTFollowLook + FMath::Max(0.f, FA.Pos.Z - GroundZ(FA.Pos.X, FA.Pos.Y))); if (GPTFollowStatic) GPTFollow = -1; }
	if (!bStarted) return;
	Dt = FMath::Min(Dt, 0.1f);
	const float Speed = Time ? Time->GetGameSpeed() : 1.f;
	const float SecPerDay = Time ? FMath::Max(1.f, Time->RealSecondsPerDay) : 720.f;
		const float SimDt = Dt * Speed;
	if (UWorld* TickWorld = GetWorld()) if (APlayerController* PC = TickWorld->GetFirstPlayerController())
		if (PC->PlayerCameraManager) CamPos = PC->PlayerCameraManager->GetCameraLocation();

	if (Time)
	{
		const int32 Day = Time->GetDayIndex() + Time->GetYear() * 1000 + (int32)Time->GetSeason() * 100;
		if (LastDay != -1 && Day != LastDay) OnNewDay();
		LastDay = Day;
		const float H = FMath::FloorToFloat(Time->GetTimeOfDay());
		if (H != LastHourLogged) { LastHourLogged = H; if ((int32)H % 3 == 0) UE_LOG(LogPTEco, Log, TEXT("[Eco] %02d:00 %s"), (int32)H, *GetStatsString()); if ((int32)H == 8 || (int32)H == 15) TribeEvents(); if ((int32)H == 11) CaptiveDay(); }
		WeatherNews(); // S32: every frame, so no change of weather is missed /* S32: twice a day - more trade, raids and news between tribes */
	}

	if (SimDt > 0.f)
	{
		RebuildGrid();
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			FPTAgent& A = Agents[i];
			if (!A.bAlive) continue;
			A.bNear = FVector::DistSquared2D(A.Pos, CamPos) < NearRadius * NearRadius;
			A.SimAccum += SimDt;
			if (A.bNear || A.SimAccum >= FarStepSeconds)
			{
				const float Step = A.SimAccum;
				A.SimAccum = 0.f;
				SimAgent(i, Step, Step * 24.f / SecPerDay);
			}
		}
		for (FPTCarcass& C : Carcasses)
		{
			if (!C.bAlive) continue;
			C.AgeHours += SimDt * 24.f / SecPerDay;
			if (C.AgeHours > 24.f) C.Meat = FMath::Max(0.f, C.Meat - SimDt * 24.f / SecPerDay * 0.8f); // rot
			if (C.AgeHours > 96.f || (C.Meat <= 0.f && C.AgeHours > 48.f)) C.bAlive = false;
		}
		SimFish(SimDt);
		RainHourAcc += SimDt * 24.f / SecPerDay;
		if (RainHourAcc >= 1.f)
		{
			RainHourAcc -= 1.f;
			if (Weather && Weather->IsRaining() && Res) for (const FPTTribeState& T : Tribes) Res->AddResource(T.Tribe, EResourceType::Water, 8);
		}
	}
	PlayCalls(Dt);
	UpdateVisuals();
}

void UPTEcosystemSubsystem::SimAgent(int32 I, float Dt, float GH)
{
	if (Posed.Contains(I)) return; // frozen for a screenshot
	if (!Agents.IsValidIndex(I) || !Agents[I].bAlive) return;
	FPTAgent& A = Agents[I];
	if (!Species.IsValidIndex(A.Species) || !Species[A.Species]) return;
	const UPTSpeciesData* D = Species[A.Species];
	const float Temp = Time ? Time->GetTemperatureC() : 20.f;
	const float Heat = Temp > 25.f ? 1.f + (Temp - 25.f) * 0.08f : 1.f;
	const bool bResting = A.State == EPTCreatureState::Rest;
	const bool bWinter = Time && Time->GetSeason() == ESeason::Winter;
	A.Hunger = FMath::Clamp(A.Hunger + D->HungerPerHour * GH * (bResting ? 0.5f : 1.f) * (bWinter && !D->bIsHuman ? 1.4f : 1.f), 0.f, 100.f);
	// cold: villagers caught out in snow, far from fire/huts, sicken and can die of exposure
	if (D->bIsHuman && Weather && Tribes.IsValidIndex(A.Tribe) && (Weather->IsSnowing() || (Temp < 3.f && Weather->IsRaining())) && FVector::Dist2D(A.Pos, Tribes[A.Tribe].Village) > 2500.f)
		A.Health -= (Weather->GetWeather() == EPTWeather::Blizzard ? 3.f : 1.f) * GH;
	A.Thirst = FMath::Clamp(A.Thirst + D->ThirstPerHour * GH * Heat, 0.f, 100.f);
	A.Energy = FMath::Clamp(A.Energy + (bResting ? 12.f : -D->EnergyPerHour * (A.Speed > D->WalkSpeed * 1.5f ? 3.f : 1.f)) * GH, 0.f, 100.f);
	A.Fear = FMath::Max(0.f, A.Fear - 40.f * GH);
	A.AgeDays += GH / 24.f;
	if (A.Pregnant > 0.f) { A.Pregnant -= GH / 24.f; if (A.Pregnant <= 0.f) { A.Pregnant = 0.f; GiveBirth(I); } }
	if (!Agents[I].bAlive) return;
	if (A.Wounds > 0.f) { A.Health -= A.Wounds * 0.05f * GH; A.Wounds = FMath::Max(0.f, A.Wounds - 4.f * GH); }
	if (A.Hunger >= 100.f || A.Thirst >= 100.f) A.Health -= 2.f * GH;
	else A.Health = FMath::Min(D->MaxHealth, A.Health + 2.f * GH);
	A.Scale = AdultScale(A) * FMath::Lerp(0.3f, 1.f, FMath::Clamp(A.AgeDays / FMath::Max(1.f, D->MaturityDays), 0.f, 1.f));
	if (A.Health <= 0.f || A.AgeDays > A.LifeDays) { KillAgent(I, false); return; }

	A.StateTime += Dt;
	A.ThinkTimer -= Dt;
	if (Orders.Contains(I)) A.ThinkTimer = FMath::Max(A.ThinkTimer, 0.5f); // under an order: needs still tick, own decisions resume when it ends
	if (A.ThinkTimer <= 0.f) { A.ThinkTimer = A.bNear ? Rng.FRandRange(0.4f, 0.9f) : FarStepSeconds; Think(I); }
	if (!Agents[I].bAlive) return;

	FPTAgent& B = Agents[I];
	// state effects
	switch (B.State)
	{
	case EPTCreatureState::Graze: B.Hunger = FMath::Max(0.f, B.Hunger - 25.f * GH); break;
	case EPTCreatureState::Drink: if (FVector::Dist2D(B.Pos, B.Target) < 400.f) B.Thirst = FMath::Max(0.f, B.Thirst - 120.f * GH); break;
	case EPTCreatureState::EatCarcass:
		if (Carcasses.IsValidIndex(B.TargetCarcass) && Carcasses[B.TargetCarcass].bAlive && FVector::Dist2D(B.Pos, Carcasses[B.TargetCarcass].Pos) < 500.f)
		{
			const float Bite = FMath::Min(Carcasses[B.TargetCarcass].Meat, 30.f * GH * B.Scale);
			Carcasses[B.TargetCarcass].Meat -= Bite;
			B.Hunger = FMath::Max(0.f, B.Hunger - Bite * 3.f);
			if (D->bIsHuman) { B.Carry += FMath::CeilToInt(Bite); B.CarrySpecies = Carcasses[B.TargetCarcass].Species; }
		}
		break;
	case EPTCreatureState::Hunt:
	case EPTCreatureState::Attack:
	case EPTCreatureState::Raid:
		if (Agents.IsValidIndex(B.TargetAgent) && Agents[B.TargetAgent].bAlive)
		{
			FPTAgent& T = Agents[B.TargetAgent];
			B.Target = T.Pos;
			if (GPTCombatOn && D->bIsHuman && !B.bFemale && (I % 3) == 0 && !(Species[T.Species]->bIsHuman && T.AgeDays < Species[T.Species]->MaturityDays))
			{ // demo: archers stop at bow range and shoot (abstract damage here; the arrows themselves are drawn near the camera)
				const float Dd = FVector::Dist2D(B.Pos, T.Pos);
				if (Dd < GPTArcherRange && Dd > 300.f)
				{
					B.Target = B.Pos; FVector Dir = T.Pos - B.Pos; Dir.Z = 0.f; if (!Dir.IsNearlyZero()) B.Yaw = Dir.Rotation().Yaw;
					T.Health -= FMath::Max(D->AttackDamage, 8.f) * 0.3f * Dt; T.Fear = 100.f; T.Wounds = FMath::Min(100.f, T.Wounds + 2.f * Dt);
					if (T.Health <= 0.f) { KillAgent(B.TargetAgent, true, I); B.TargetAgent = INDEX_NONE; }
					break;
				}
			}
			if (D->bIsHuman && !Species[T.Species]->bIsHuman && Species[T.Species]->Danger > 0.4f && B.State == EPTCreatureState::Hunt)
			{ // 16 Dec: dangerous game (mammoth, bison, bear...) is speared from 9-20 m, not stabbed up close
				const float Dd = FVector::Dist2D(B.Pos, T.Pos);
				if (Dd < 2000.f && Dd > 900.f)
				{
					B.Target = B.Pos; FVector Dir = T.Pos - B.Pos; Dir.Z = 0.f; if (!Dir.IsNearlyZero()) B.Yaw = Dir.Rotation().Yaw;
					T.Health -= FMath::Max(D->AttackDamage, 8.f) * 0.35f * Dt; T.Wounds = FMath::Min(100.f, T.Wounds + 2.f * Dt); if (T.State != EPTCreatureState::Attack) T.Fear = 100.f;
					if (T.Health <= 0.f) { KillAgent(B.TargetAgent, true, I); B.TargetAgent = INDEX_NONE; }
					break;
				}
				if (Dd <= 900.f) { B.Target = B.Pos + (B.Pos - T.Pos).GetSafeNormal2D() * 600.f; break; } // too close: back off to throwing range
			}
			const float Reach = 120.f + Species[T.Species]->BodySizeCm.X * 0.5f + D->BodySizeCm.X * 0.5f;
			// Everyday crocodile ambush: trigger the full dramatic lunge -> bite -> death-roll -> drag-under scene visibly on camera
			if (D->SpeciesId == FName("Crocodile") && !CrocSceneActive() && FVector::Dist2D(B.Pos, T.Pos) < Reach + 350.f)
			{
				float RD = 1e9f; NearestRiver(T.Pos, &RD);
				if (RD < 2600.f && CrocAttackLive(I, B.TargetAgent)) break;
			}
			if (FVector::Dist2D(B.Pos, T.Pos) < Reach)
			{
				B.State = (B.State == EPTCreatureState::Raid) ? EPTCreatureState::Raid : EPTCreatureState::Attack;
				if (Species[T.Species]->bIsHuman && T.Fear < 99.f) RaiseAlarm(B.TargetAgent, I);
				T.Health -= D->AttackDamage * B.Scale * B.Genes.Strength * Dt * ((GPTCombatOn && D->bIsHuman && Species[T.Species]->bIsHuman) ? GPTMeleeScale : 1.f); // demo: man-to-man fights last long enough to be seen
				T.Wounds = FMath::Min(100.f, T.Wounds + D->AttackDamage * Dt * 0.5f);
				T.Fear = 100.f;
				// Visible wound/blood feedback on predator bites/swipes (adults & wildlife only, never children)
				if (!D->bIsHuman && D->AttackDamage >= 12.f && !(Species[T.Species]->bIsHuman && T.AgeDays < Species[T.Species]->MaturityDays) && Rng.FRand() < 0.35f * Dt)
					SpawnBlood(T.Pos, 38.f, B.Yaw);
				if (D->AttackDamage >= 18.f && T.LostLimbs < 2 && Rng.FRand() < 0.03f * Dt * D->AttackDamage / 20.f)
				{
					T.LostLimbs++;
					SpawnBlood(T.Pos, 60.f, Rng.FRandRange(0, 360));
					UE_LOG(LogPTEco, Log, TEXT("[Eco] %s lost a limb to a %s"), *Species[T.Species]->SpeciesId.ToString(), *D->SpeciesId.ToString());
				}
				// prey fights back
				if (Species[T.Species]->AttackDamage > 0.f && (Species[T.Species]->bIsHuman ? T.Role == 1 : true)) B.Health -= Species[T.Species]->AttackDamage * 0.5f * Dt;
				if (T.Health <= 0.f)
				{
					const FVector KP = T.Pos;
					KillAgent(B.TargetAgent, true, I);
					B.TargetAgent = INDEX_NONE;
					if (B.State != EPTCreatureState::Raid)
					{
						float Best = 1e12f; int32 BC = INDEX_NONE;
						for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, KP); if (d < Best) { Best = d; BC = c; } }
						B.TargetCarcass = BC; B.State = EPTCreatureState::EatCarcass; B.StateTime = 0;
						if (BC != INDEX_NONE) B.Target = Carcasses[BC].Pos;
					}
				}
				if (B.Health <= 0.f) { KillAgent(I, true, B.TargetAgent); return; }
			}
		}
		break;
	default: break;
	}
	MoveAgent(Agents[I], Dt);
}

float GPTFloKidMinScale = 0.6f; // S27: 0.8 made 5- and 10-year-olds the same size static FAutoConsoleVariableRef CVFloKidMin(TEXT("pt.flokid.minscale"), GPTFloKidMinScale, TEXT("S24: smallest Floresiensis child scale relative to adults"));
float GPTPoseDist = 3600.f; static FAutoConsoleVariableRef CVPoseDist(TEXT("pt.pose.dist"), GPTPoseDist, TEXT("S24: pt.eco.pose distance from the village centre (cm)"));
float UPTEcosystemSubsystem::AdultScale(const FPTAgent& A) const
{
	float S = A.Genes.Size;
	if (A.Tribe >= 0)
	{
		static const float TribeScale[4] = { 0.97f, 1.f, 1.03f, 0.62f };
		float Sum = 0, W = 0; for (int32 t = 0; t < 4; ++t) { Sum += A.TribeMix[t] * TribeScale[t]; W += A.TribeMix[t]; }
		if (W > 0.f) S *= Sum / W;
	}
	return S;
}

FPTGenes UPTEcosystemSubsystem::MixGenes(const FPTGenes& A, const FPTGenes& B, FRandomStream& R)
{
	auto M = [&R](float X, float Y) { const float Pick = FMath::Lerp(X, Y, R.FRandRange(0.25f, 0.75f)); return FMath::Clamp(Pick * (1.f + R.FRandRange(-0.06f, 0.06f)), 0.6f, 1.5f); };
	FPTGenes G; G.Size = M(A.Size, B.Size); G.Strength = M(A.Strength, B.Strength); G.Speed = M(A.Speed, B.Speed); G.Fertility = M(A.Fertility, B.Fertility);
	return G;
}

void UPTEcosystemSubsystem::Think(int32 I)
{
	FPTAgent& A = Agents[I];
	const UPTSpeciesData* D = Species[A.Species];
	if (D->Movement == EPTMovement::Air) { ThinkAir(I); return; }
	if (D->SpeciesId == "Crocodile") { ThinkCroc(I); return; }
	// 17 Dec (mammoths stuck in the river): land animals never rest, graze or idle in deep water, and never aim for a spot in it.
	// They used to stop mid-crossing (Rest = stay where you are) and stood for minutes in 2-4 m of water. Now they wade out to the nearest dry bank.
	if (!D->bIsHuman && D->Movement == EPTMovement::Ground && RiverPts.Num() && A.State != EPTCreatureState::Flee && A.State != EPTCreatureState::Attack && A.State != EPTCreatureState::Dead && !Orders.Contains(I))
	{
		const float Dp = WaterDepthAt(A.Pos, GroundZ(A.Pos.X, A.Pos.Y));
		const bool bIdle = A.State == EPTCreatureState::Rest || A.State == EPTCreatureState::Graze || A.State == EPTCreatureState::Drink || A.State == EPTCreatureState::EatCarcass;
		const bool bWetGoal = WaterDepthAt(A.Target, GroundZ(A.Target.X, A.Target.Y)) > 40.f;
		if (Dp > 50.f && (bIdle || bWetGoal || A.StateTime > 20.f)) // or still wet after 20 s (blocked by a steep bank / far goal)
		{
			const FVector R = NearestRiver(A.Pos); FVector Out = (A.Pos - R).GetSafeNormal2D();
			if (Out.IsNearlyZero()) Out = FVector(FMath::Cos(A.Yaw), FMath::Sin(A.Yaw), 0.f);
			FVector Dry = A.Pos; bool bFound = false;
			for (int32 s = 0; s < 2 && !bFound; ++s) { const FVector Dir = s == 0 ? Out : -Out; for (float d = 200.f; d <= 8000.f; d += 200.f) { const FVector P = A.Pos + Dir * d; const float G = GroundZ(P.X, P.Y); if (WaterDepthAt(P, G) < 10.f) { Dry = P + Dir * 300.f; Dry.Z = GroundZ(Dry.X, Dry.Y); bFound = true; break; } } }
			if (bFound) { A.State = EPTCreatureState::Wander; A.Target = Dry; A.TargetAgent = INDEX_NONE; A.StateTime = 0.f; return; }
		}
		else if (Dp > 50.f && A.State == EPTCreatureState::Wander && FVector::DistSquared2D(A.Pos, A.Target) > 150.f * 150.f) return; // wading across to a dry goal: keep going, don't stop to rest mid-river
	}
	const bool bNight = Time ? Time->IsNight() : false;
	const bool bAwake = D->bNocturnal ? true : !bNight;
	const bool bYoung = A.AgeDays < D->MaturityDays * 0.5f;
	if (Weather && Weather->IsStorm() && A.State != EPTCreatureState::Flee && A.State != EPTCreatureState::Attack && A.State != EPTCreatureState::Raid)
	{
		if (D->bIsHuman && Tribes.IsValidIndex(A.Tribe)) { A.State = EPTCreatureState::Rest; A.Target = FamHome(I); A.TargetAgent = INDEX_NONE; return; } // 17 Dec: shelter at your own hut / sleeping place (all went to the camp centre and lay in a heap on the fire)
		if (Rng.FRand() < 0.7f) { A.State = EPTCreatureState::Rest; A.Target = FVector(A.Pos.X, A.Pos.Y, GroundZ(A.Pos.X, A.Pos.Y)); return; }
	}

	// 1. threats: flee (or defend young / fight back)
	int32 Threat = INDEX_NONE; float ThreatD2 = D->FearRange * D->FearRange;
	ForNear(A.Pos, D->FearRange, [&](int32 j, float D2)
	{
		const FPTAgent& O = Agents[j];
		if (j == I || !O.bAlive) return;
		const bool bHostile = Hunts(O.Species, A.Species) && (O.State == EPTCreatureState::Hunt || O.State == EPTCreatureState::Attack || O.Hunger > 50.f);
		const bool bRaider = D->bIsHuman && O.Tribe >= 0 && O.Tribe != A.Tribe && O.State == EPTCreatureState::Raid;
		const bool bSpook = D->bPerches && (Species[O.Species]->bIsHuman || Species[O.Species]->Diet == EPTDiet::Carnivore) && O.Species != A.Species;
		if ((bHostile || bRaider || bSpook) && D2 < ThreatD2) { ThreatD2 = D2; Threat = j; }
	});
	if (Threat == INDEX_NONE && D->bPerches && FVector::DistSquared(A.Pos, CamPos) < 1200.f * 1200.f)
	{
		A.State = EPTCreatureState::Flee; A.Fear = 80.f; A.Target = A.Pos + (A.Pos - CamPos).GetSafeNormal2D() * 3000.f; return;
	}
	if (Threat != INDEX_NONE)
	{
		const bool bCanFight = D->AttackDamage > 0.f && !bYoung && (D->bIsHuman ? (A.Role == 1 || Agents[Threat].State == EPTCreatureState::Raid) : (D->Diet != EPTDiet::Herbivore || D->SpeciesId == "Aurochs"));
		// mothers with young nearby stand and fight
		bool bProtect = false;
		if (A.bFemale && D->AttackDamage > 0.f) ForNear(A.Pos, 3000.f, [&](int32 j, float) { if (Agents[j].bAlive && Agents[j].Mother == I) bProtect = true; });
		if ((bCanFight && (bProtect || D->bIsHuman || Rng.FRand() < 0.35f)) && Species[Agents[Threat].Species]->SpeciesId != "Crocodile")
		{
			A.State = EPTCreatureState::Attack; A.TargetAgent = Threat; A.Fear = 60.f;
		}
		else
		{
			A.State = EPTCreatureState::Flee; A.Fear = 100.f; A.StateTime = 0;
			const FVector Away = (A.Pos - Agents[Threat].Pos).GetSafeNormal2D();
			A.Target = (D->bIsHuman && Tribes.IsValidIndex(A.Tribe)) ? Tribes[A.Tribe].Village : A.Pos + Away * 4000.f;
			// alert the group
			ForNear(A.Pos, 2500.f, [&](int32 j, float) { FPTAgent& O = Agents[j]; if (O.bAlive && O.Group == A.Group && O.State != EPTCreatureState::Attack) { O.State = EPTCreatureState::Flee; O.Fear = 90.f; O.Target = O.Pos + Away * 4000.f; } });
		}
		return;
	}
	if (A.State == EPTCreatureState::Flee && A.Fear > 30.f && FVector::Dist2D(A.Pos, A.Target) > 300.f) return;
	if (Trips.Contains(I)) { ThinkTrip(I); return; }
	if (A.State == EPTCreatureState::Raid) { ThinkRaid(I); return; }
	if (D->bIsHuman) { ThinkHuman(I, Time ? Time->GetTimeOfDay() : 12.f); return; }
	if (D->bMigratory && Time && Time->GetSeason() == ESeason::Winter) { A.State = EPTCreatureState::Migrate; A.Target = FVector(Bounds.Max.X, A.Pos.Y, A.Pos.Z); return; }

	// 2. young follow mother
	if (bYoung && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive && Agents[A.Mother].Species == A.Species)
	{
		const FPTAgent& Mo = Agents[A.Mother];
		A.State = (Mo.State == EPTCreatureState::Rest) ? EPTCreatureState::Rest : EPTCreatureState::Wander;
		A.Target = Mo.Pos + A.Offset * 0.3f;
		A.Hunger = FMath::Min(A.Hunger, Mo.Hunger); A.Thirst = FMath::Min(A.Thirst, Mo.Thirst);
		return;
	}

	// 3. carnivores: hunt / scavenge
	const bool bPredator = D->Prey.Num() > 0;
	if ((A.State == EPTCreatureState::Hunt || A.State == EPTCreatureState::Attack) && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && A.StateTime < 90.f && A.Energy > 5.f) return;
	if (A.State == EPTCreatureState::EatCarcass && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bAlive && Carcasses[A.TargetCarcass].Meat > 0.f && A.Hunger > 5.f) return;
	if ((bPredator || D->Diet == EPTDiet::Omnivore) && A.Hunger > 45.f && bAwake)
	{
		float Best = D->SightRange * D->SightRange; int32 BC = INDEX_NONE;
		for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Meat > 1.f) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, A.Pos); if (d < Best) { Best = d; BC = c; } }
		if (BC != INDEX_NONE) { A.State = EPTCreatureState::EatCarcass; A.TargetCarcass = BC; A.Target = Carcasses[BC].Pos; A.StateTime = 0; return; }
		if (bPredator && A.Energy > 25.f)
		{
			// pack members join the leader's hunt
			if (A.Group != INDEX_NONE && Groups.IsValidIndex(A.Group) && Agents.IsValidIndex(Groups[A.Group].Leader))
			{
				const FPTAgent& L = Agents[Groups[A.Group].Leader];
				if (L.bAlive && L.State == EPTCreatureState::Hunt && Agents.IsValidIndex(L.TargetAgent) && Agents[L.TargetAgent].bAlive) { A.State = EPTCreatureState::Hunt; A.TargetAgent = L.TargetAgent; A.StateTime = 0; return; }
			}
			int32 Prey = INDEX_NONE; float PD = D->SightRange * D->SightRange;
			ForNear(A.Pos, D->SightRange, [&](int32 j, float D2)
			{
				const FPTAgent& O = Agents[j];
				if (!O.bAlive || !Hunts(A.Species, O.Species)) return;
				float W = D2;
				if (O.AgeDays < Species[O.Species]->MaturityDays * 0.5f) W *= 0.4f;  // young and weak first
				if (O.Health < Species[O.Species]->MaxHealth * 0.5f) W *= 0.5f;
				if (Species[O.Species]->bIsHuman)
				{
					// S30 content rule: animals only take adult men, never children or women, and only away from camp, at most one man-hunt every few minutes
					if (O.bFemale || O.AgeDays < Species[O.Species]->MaturityDays || Scripted.Contains(j)) return;
					if (Tribes.IsValidIndex(O.Tribe) && FVector::Dist2D(O.Pos, Tribes[O.Tribe].Village) < 3000.f) return;
					if (GetWorld() && GetWorld()->GetTimeSeconds() - GPTLastManHunt < GPTManHuntGap) return;
					bool bLone = true; ForNear(O.Pos, 2000.f, [&](int32 k, float) { if (k != j && Agents[k].bAlive && Agents[k].Tribe == O.Tribe) bLone = false; });
					const bool bEdge = Tribes.IsValidIndex(O.Tribe) && FVector::Dist2D(O.Pos, Tribes[O.Tribe].Village) > 2500.f;
					const bool bNightNow = Time && Time->IsNight();
					W *= (bLone || O.Wounds > 30.f || O.AgeDays < 300.f) ? (bNightNow ? 0.4f : 0.8f) : 4.f;
					if (bEdge) W *= 0.7f;
					if (A.HumanKills > 0) W *= 0.25f; // man-eater
				}
				if (W < PD) { PD = W; Prey = j; }
			});
			if (Prey != INDEX_NONE) { A.State = EPTCreatureState::Hunt; A.TargetAgent = Prey; A.StateTime = 0; if (Species[Agents[Prey].Species]->bIsHuman && GetWorld()) { GPTLastManHunt = GetWorld()->GetTimeSeconds(); UE_LOG(LogTemp, Log, TEXT("[PTPred] %s hunts villager %d"), *D->SpeciesId.ToString(), Prey); } return; }
		}
	}

	// man-eaters return to the settlements at night
	if (A.HumanKills > 0 && bPredator && A.Hunger > 35.f && bNight && Tribes.Num())
	{
		float Best = 1e18f; FVector V = A.Pos;
		for (const FPTTribeState& T : Tribes) { const float d = FVector::DistSquared2D(T.Village, A.Pos); if (d < Best) { Best = d; V = T.Village; } }
		A.State = EPTCreatureState::Wander; A.Target = V + (A.Pos - V).GetSafeNormal2D() * 2600.f; return;
	}
	// 4. drink
	if (A.Thirst > 60.f && (bAwake || A.Thirst > 80.f))
	{
		if (A.State != EPTCreatureState::Drink) { A.State = EPTCreatureState::Drink; A.Target = BankPoint(A.Pos, -400.f); A.StateTime = 0; }
		if (A.Thirst > 5.f && A.StateTime < 120.f) return;
	}
	if (A.State == EPTCreatureState::Drink && A.Thirst > 5.f && A.StateTime < 120.f) return;

	// 5. rest at night / when tired
	if (!bAwake || A.Energy < 15.f)
	{
		if (A.State != EPTCreatureState::Rest) { A.State = EPTCreatureState::Rest; A.Target = A.Pos; }
		return;
	}

	// 6. herd / graze / migrate
	FPTGroup* G = Groups.IsValidIndex(A.Group) ? &Groups[A.Group] : nullptr;
	if (G && G->Leader == I)
	{
		G->GoalTimer -= 1.f;
		if (G->GoalTimer <= 0.f || FVector::Dist2D(A.Pos, G->Goal) < 600.f)
		{
			G->GoalTimer = Rng.FRandRange(40.f, 120.f);
			const ESeason S = Time ? Time->GetSeason() : ESeason::Summer;
			const UPTWeatherSubsystem* WxM = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
			const bool bDroughtNow = WxM && WxM->IsDrought();
			const bool bMigrate = D->Diet == EPTDiet::Herbivore && (S == ESeason::Autumn || S == ESeason::Winter || D->bMigratory);
			if (bDroughtNow) { G->Goal = BankPoint(A.Pos, 2800.f); }
			else if (bMigrate) { G->Goal = RandomPointInBiome(EPTBiome::Meadow, &A.Pos, 30000.f); float RD; NearestRiver(G->Goal, &RD); if (RD > 20000.f) G->Goal = BankPoint(G->Goal, 6000.f); }
			else G->Goal = RandomPointInBiome(D->Biome, &G->Home, D->Biome == EPTBiome::River ? 8000.f : 25000.f);
			A.State = (bMigrate && !bDroughtNow) ? EPTCreatureState::Migrate : EPTCreatureState::Wander;
		}
		if (A.Hunger > 35.f && D->Diet != EPTDiet::Carnivore && Rng.FRand() < 0.5f) { A.State = EPTCreatureState::Graze; A.Target = A.Pos; return; }
		A.Target = G->Goal;
		if (A.State != EPTCreatureState::Migrate) A.State = EPTCreatureState::Wander;
		return;
	}
	if (G && Agents.IsValidIndex(G->Leader) && Agents[G->Leader].bAlive)
	{
		const FPTAgent& L = Agents[G->Leader];
		const FVector Slot = L.Pos + A.Offset;
		if (FVector::Dist2D(A.Pos, Slot) > 1500.f) { A.State = L.State == EPTCreatureState::Migrate ? EPTCreatureState::Migrate : EPTCreatureState::Wander; A.Target = Slot; }
		else if (D->Diet != EPTDiet::Carnivore && A.Hunger > 15.f) { A.State = EPTCreatureState::Graze; A.Target = A.Pos; }
		else { A.State = EPTCreatureState::Wander; A.Target = Slot + FVector(Rng.FRandRange(-300, 300), Rng.FRandRange(-300, 300), 0); }
		return;
	}
	if (FVector::Dist2D(A.Pos, A.Target) < 300.f) { A.State = EPTCreatureState::Wander; A.Target = RandomPointInBiome(D->Biome, &A.Pos, 6000.f); }
}

static TAutoConsoleVariable<int32> CVarPTPlaceholders(TEXT("pt.eco.placeholders"), 0, TEXT("1 = draw grey placeholder blocks for species without real models (default hidden)"));

void UPTEcosystemSubsystem::ThinkCroc(int32 I)
{
	FPTAgent& A = Agents[I];
	const UPTSpeciesData* D = Species[A.Species];
	if (A.State == EPTCreatureState::Attack && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && A.StateTime < 20.f) return;
	if (A.State == EPTCreatureState::EatCarcass && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bAlive && Carcasses[A.TargetCarcass].Meat > 0.f && A.Hunger > 5.f) return;
	if (A.Hunger > 30.f)
	{
		int32 Prey = INDEX_NONE; float PD = D->SightRange * D->SightRange;
		const bool bManEater = A.Hunger > 70.f && Rng.FRand() < 0.08f; // rarely takes people
		ForNear(A.Pos, D->SightRange, [&](int32 j, float D2)
		{
			const FPTAgent& O = Agents[j];
			if (!O.bAlive || !Hunts(A.Species, O.Species)) return;
			if (Species[O.Species]->bIsHuman)
			{
				if (!bManEater || (O.State != EPTCreatureState::Drink && O.Role != 3)) return;
				bool bCompany = false; // only lone villagers at the water
				ForNear(O.Pos, 1500.f, [&](int32 k, float) { if (k != j && Agents[k].bAlive && Agents[k].Species == O.Species) bCompany = true; });
				if (bCompany) return;
			}
			float RD; NearestRiver(O.Pos, &RD);
			if (RD < 3000.f && (O.State == EPTCreatureState::Drink || O.Role == 2 || O.Role == 3) && D2 < PD) { PD = D2; Prey = j; }
		});
		if (Prey != INDEX_NONE) { A.State = EPTCreatureState::Attack; A.TargetAgent = Prey; A.StateTime = 0; return; }
	}
	// animals: Nile crocs bask on the bank through the warm part of the day (thermoregulation) and go back to the water to hunt at dusk
	{
		const float Hour = Time ? Time->GetTimeOfDay() : 12.f;
		const bool bBaskTime = Hour > 8.5f + (I % 5) * 0.3f && Hour < 16.f - (I % 3) * 0.5f && A.Hunger < 65.f && RiverPts.Num() > 0;
		if (bBaskTime)
		{
			if (A.State != EPTCreatureState::Wander && A.State != EPTCreatureState::Rest)
			{ // pick a haul-out spot: walk out from the nearest river point until the ground is clearly above the water
				int32 Idx; const FVector R = NearestRiver(A.Pos, nullptr, &Idx);
				FVector Out = (A.Pos - R).GetSafeNormal2D(); if (Out.IsNearlyZero()) Out = FVector(1, 0, 0);
				if (Rng.FRand() < 0.5f) Out = -Out; // either bank
				FVector Spot = R + Out * 2000.f;
				for (float d = 100.f; d < 2200.f; d += 50.f) { const FVector P = R + Out * d; bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk); if (bOk && G > R.Z + 25.f) { Spot = R + Out * (d + Rng.FRandRange(80.f, 260.f)); break; } }
				A.Target = Spot; A.State = EPTCreatureState::Wander; A.StateTime = 0;
			}
			if (A.State == EPTCreatureState::Wander && (FVector::Dist2D(A.Pos, A.Target) < 120.f || A.StateTime > 90.f)) { A.State = EPTCreatureState::Rest; A.Target = A.Pos; A.StateTime = 0; }
			return;
		}
		if (A.State == EPTCreatureState::Rest || A.State == EPTCreatureState::Wander) { A.StateTime = 301.f; } // back into the water: pick a fresh ambush spot below
	}
	// lie in ambush near a drinking place, drift slowly along the river
	A.State = EPTCreatureState::Ambush;
	if (FVector::Dist2D(A.Pos, A.Target) < 200.f || A.StateTime > 300.f)
	{
		int32 Idx; NearestRiver(A.Pos, nullptr, &Idx);
		Idx = FMath::Clamp(Idx + Rng.RandRange(-6, 6), 0, RiverPts.Num() - 1);
		const FVector R = RiverPts[Idx];
		A.Target = R + (A.Pos - R).GetSafeNormal2D() * Rng.FRandRange(600.f, 1900.f);
		A.StateTime = 0;
	}
}

void UPTEcosystemSubsystem::ThinkAir(int32 I)
{
	FPTAgent& A = Agents[I];
	const UPTSpeciesData* D = Species[A.Species];
	FPTGroup* G = Groups.IsValidIndex(A.Group) ? &Groups[A.Group] : nullptr;
	const bool bNight = Time ? Time->IsNight() : false;
	const bool bAwake = D->bNocturnal ? bNight : !bNight;
	// spooked off the perch by people, predators or the camera
	const bool bSmallBird = D->SpeciesId == "Songbird"; const float SpookR = bSmallBird ? 450.f : 1500.f; // S30: songbirds let people and the camera come close
	extern double GPTAmbHoldUntil; const bool bAmbHold = GetWorld() && GetWorld()->GetTimeSeconds() < GPTAmbHoldUntil;
	bool bSpooked = !bAmbHold && FVector::DistSquared(A.Pos, CamPos) < SpookR * SpookR;
	if (!bSpooked && !bAmbHold) ForNear(A.Pos, SpookR, [&](int32 j, float) { const FPTAgent& O = Agents[j]; if (O.bAlive && O.Species != A.Species && (Species[O.Species]->bIsHuman || Species[O.Species]->Diet == EPTDiet::Carnivore)) bSpooked = true; });
	if (D->bPerches && !bSpooked && (!bAwake || A.Energy < 20.f || (A.State == EPTCreatureState::Rest && A.StateTime < 60.f)))
	{
		if (A.State != EPTCreatureState::Rest) { A.State = EPTCreatureState::Rest; A.StateTime = 0; A.Target = FVector(A.Pos.X, A.Pos.Y, GroundZ(A.Pos.X, A.Pos.Y)); }
		return;
	}
	if (A.State == EPTCreatureState::Rest) { A.State = EPTCreatureState::Circle; A.Target = A.Pos + FVector(Rng.FRandRange(-3000, 3000), Rng.FRandRange(-3000, 3000), 2500.f); A.StateTime = 0; return; }
	// raptors hunt small game
	if (D->Prey.Num() && bAwake)
	{
		if (A.State == EPTCreatureState::Hunt && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && A.StateTime < 60.f) return;
		if (A.State == EPTCreatureState::EatCarcass && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bAlive && Carcasses[A.TargetCarcass].Meat > 0.f && A.Hunger > 5.f) return;
		if (A.Hunger > 40.f)
		{
			int32 Prey = INDEX_NONE; float PD = D->SightRange * D->SightRange;
			ForNear(A.Pos, D->SightRange, [&](int32 j, float D2) { const FPTAgent& O = Agents[j]; if (O.bAlive && Hunts(A.Species, O.Species) && D2 < PD) { PD = D2; Prey = j; } });
			if (Prey != INDEX_NONE) { A.State = EPTCreatureState::Hunt; A.TargetAgent = Prey; A.StateTime = 0; return; }
		}
	}
	if (D->Diet == EPTDiet::Scavenger)
	{
		float Best = D->SightRange * D->SightRange; int32 BC = INDEX_NONE;
		for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Meat > 1.f) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, A.Pos); if (d < Best) { Best = d; BC = c; } }
		if (BC != INDEX_NONE)
		{
			A.TargetCarcass = BC;
			const FVector C = Carcasses[BC].Pos;
			// circle for a while, then land and feed
			if (A.Hunger > 40.f && Carcasses[BC].AgeHours > 1.5f) { A.State = EPTCreatureState::EatCarcass; A.Target = C + A.Offset * 0.3f; return; }
			A.State = EPTCreatureState::Circle;
			const float Ang = (GetWorld()->GetTimeSeconds() * 0.12f + I * 0.7f);
			A.Target = C + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 2200.f; A.Target.Z = C.Z + 2500.f + (I % 5) * 300.f;
			return;
		}
		A.Hunger = FMath::Max(0.f, A.Hunger - 1.f);
	}
	A.State = EPTCreatureState::Circle;
	if (G)
	{
		const bool bCampFlock = bSmallBird && Tribes.Num() && (A.Group % 3) != 0; // S30: two flocks in three live around the camps and their trees, low over the huts
		if (G->Leader == I && (FVector::Dist2D(A.Pos, G->Goal) < (bCampFlock ? 500.f : 2000.f) || G->Goal.IsZero() || (bCampFlock && G->Goal.Z - GroundZ(G->Goal.X, G->Goal.Y) > 1500.f)))
		{
			if (bCampFlock) { const FVector V = Tribes[(A.Group / 3 + (int32)(GetWorld()->GetTimeSeconds() / 600.f)) % Tribes.Num()].Village; const float Ang = Rng.FRandRange(0.f, 2.f * PI), R = Rng.FRandRange(600.f, 3500.f); G->Goal = V + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, 0.f); G->Goal.Z = GroundZ(G->Goal.X, G->Goal.Y) + Rng.FRandRange(250.f, 900.f); }
			else { G->Goal = RandomPointInBiome(EPTBiome::Any, &A.Pos, 40000.f); G->Goal.Z += Rng.FRandRange(2500, 6000); }
		}
		if (D->SpeciesId == "Songbird")
		{
			// murmuration: offsets swirl around the flock centre
			const float Tm = GetWorld()->GetTimeSeconds();
			const FVector Sw = A.Offset.RotateAngleAxis(Tm * 35.f + (I % 17) * 21.f, FVector::UpVector) * (0.5f + 0.4f * FMath::Sin(Tm * 0.6f + I));
			const FVector Lead = Agents.IsValidIndex(G->Leader) ? Agents[G->Leader].Pos : G->Goal;
			A.Target = (G->Leader == I ? G->Goal : Lead) + Sw + FVector(0, 0, 250.f * FMath::Sin(Tm * 0.8f + I * 0.3f));
			if (A.Hunger > (bCampFlock ? 25.f : 50.f) && Rng.FRand() < (bCampFlock ? 0.12f : 0.05f)) { A.State = EPTCreatureState::Rest; A.StateTime = 0; A.Hunger = 0.f; A.Target = FVector(A.Pos.X, A.Pos.Y, GroundZ(A.Pos.X, A.Pos.Y)); }
		}
		else A.Target = G->Goal + A.Offset * 3.f;
	}
}

int32 GPTCaptiveWork = 1; static FAutoConsoleVariableRef CVCapWork(TEXT("pt.captive.work"), GPTCaptiveWork, TEXT("captives work by day (hide scraping) and are penned at night"));
// 16 Dec: captive guards - one grown man of a tribe that holds captives keeps watch over them from dawn to late night
int32 GPTChiefLodge = 1; static FAutoConsoleVariableRef CVPTChiefLodge(TEXT("pt.chieflodge"), GPTChiefLodge, TEXT("17 Dec: the first family hut is the chief's lodge (bigger, skulls at the door, totem)"));
int32 GPTRankDemo = 0; static FAutoConsoleVariableRef CVPTRankDemo(TEXT("pt.rank.demo"), GPTRankDemo, TEXT("17 Dec: posed people (pt.eco.pose) wear the four regalia in turn, for screenshots"));
int32 GPTCaptiveGuard = 1; static FAutoConsoleVariableRef CVCapGuard(TEXT("pt.captive.guard"), GPTCaptiveGuard, TEXT("a tribe holding captives sets a man to guard them"));
TMap<int32, int32> GPTCapGuard; TMap<int32, FVector> GPTCapCentre; TMap<int32, double> GPTCapGuardT;
int32 GPTAllianceWed = 1; static FAutoConsoleVariableRef CVAllyWed(TEXT("pt.alliance.wed"), GPTAllianceWed, TEXT("tribes on good terms seal alliances by marriage"));
void UPTEcosystemSubsystem::ThinkHuman(int32 I, float Hour)
{
	if (!Agents.IsValidIndex(I)) return;
	FPTAgent& A = Agents[I];
	if (!Species.IsValidIndex(A.Species) || !Species[A.Species]) return;
	const UPTSpeciesData* D = Species[A.Species];
	if (!Tribes.IsValidIndex(A.Tribe)) return;
	FPTTribeState& T = Tribes[A.Tribe];
	const FVector Home = FamHome(I); // S14: sleep inside the family hut
	const bool bChild = A.AgeDays < D->MaturityDays * 0.6f;
	if (Soc.IsValidIndex(I) && (Soc[I].Ritual || Soc[I].Injury) && !A.bCaptive && S2Work(I, Hour)) return; // rituals and the sick come first
	if (A.bCaptive && !(Soc.IsValidIndex(I) && Soc[I].Ritual) && A.State != EPTCreatureState::Flee && GPTCaptiveWork) // 16 Dec: captives work by day under the tribe's eye; at night a dark tribe pens them in the altar cage, others keep them by the fire
	{
		const bool bDay = Hour >= 7.f && Hour < 18.5f; const FVector Fire = S2SitePos(A.Tribe, PTB_FirePit, T.Village + FVector(150.f, -250.f, 0));
		const FVector Cg = S2AltarFire(A.Tribe, FVector(1e9f), 3);
		const FVector WorkAt = S2SitePos(A.Tribe, PTB_HideFrame, S2SitePos(A.Tribe, PTB_DryRack, FVector(1e9f))); const bool bAtFire = WorkAt.X > 1e8f;
		FVector Sp = bDay ? (bAtFire ? Fire : WorkAt) + FVector(FMath::Cos(I * 1.9f + 0.6f), FMath::Sin(I * 1.9f + 0.6f), 0.f) * (bAtFire ? 340.f : 160.f)
			: Cg.X < 1e8f ? Cg + FVector(FMath::Cos(I * 1.9f), FMath::Sin(I * 1.9f), 0.f) * 45.f : Fire + FVector(FMath::Cos(I * 1.9f), FMath::Sin(I * 1.9f), 0.f) * 330.f;
		if (FVector::DistSquared2D(A.Pos, Sp) > 50.f * 50.f) { A.Target = Sp; A.Target.Z = A.Pos.Z; A.State = EPTCreatureState::Wander; } else { A.Target = A.Pos; A.Speed = 0.f; }
		return;
	}
	if (GPTCaptiveGuard && !A.bCaptive && !bChild && !A.bFemale && A.State != EPTCreatureState::Raid && A.State != EPTCreatureState::Flee && !Orders.Contains(I) && !Trips.Contains(I) && A.Carry <= 0 && GetWorld())
	{
		const double Now = GetWorld()->GetTimeSeconds(); double& Tc = GPTCapGuardT.FindOrAdd(A.Tribe, -100.0);
		if (Now - Tc > 4.0) // re-check the captives and the guard every few seconds
		{
			Tc = Now; FVector Sum = FVector::ZeroVector; int32 Nc = 0;
			for (int32 c = 0; c < Agents.Num(); ++c) { const FPTAgent& C = Agents[c]; if (C.bAlive && C.bCaptive && C.Tribe == A.Tribe && !Trips.Contains(c) && FVector::DistSquared2D(C.Pos, T.Village) < 4000.f * 4000.f) { Sum += C.Pos; ++Nc; } }
			if (!Nc) GPTCapGuard.Remove(A.Tribe);
			else
			{
				const FVector Cc = Sum / Nc; GPTCapCentre.Add(A.Tribe, Cc);
				const int32* G = GPTCapGuard.Find(A.Tribe);
				auto Ok = [&](int32 g) { if (!Agents.IsValidIndex(g)) return false; const FPTAgent& Q = Agents[g]; return Q.bAlive && Q.Tribe == A.Tribe && !Q.bCaptive && !Q.bFemale && IsPerson(g) && Q.State != EPTCreatureState::Raid && Q.State != EPTCreatureState::Flee && !Trips.Contains(g) && !Orders.Contains(g) && Q.AgeDays >= Species[Q.Species]->MaturityDays && Q.Health > 40.f; };
				if (!G || !Ok(*G))
				{
					int32 Best = INDEX_NONE; float BD = 1e18f;
					for (int32 g = 0; g < Agents.Num(); ++g) if (Ok(g) && !(Soc.IsValidIndex(g) && Soc[g].Ritual)) { const float Dd = FVector::DistSquared2D(Agents[g].Pos, Cc) + (Agents[g].LifeDays > 0.f && Agents[g].AgeDays > Agents[g].LifeDays * 0.78f ? 4e6f : 0.f); if (Dd < BD) { BD = Dd; Best = g; } }
					if (Best != INDEX_NONE) { GPTCapGuard.Add(A.Tribe, Best); UE_LOG(LogTemp, Log, TEXT("[Eco] tribe %d sets %d to guard %d captive(s)"), A.Tribe, Best, Nc); SocStory(Best, TEXT("Stood guard over the captives.")); }
				}
			}
		}
		const int32* G = GPTCapGuard.Find(A.Tribe);
		if (G && *G == I && Hour >= 6.f && Hour < 23.5f && !(Soc.IsValidIndex(I) && (Soc[I].Ritual || Soc[I].Injury)) && (A.Hunger < 70.f))
		{
			const FVector Cc = GPTCapCentre.FindRef(A.Tribe); FVector Dir = (T.Village - Cc).GetSafeNormal2D(); if (Dir.IsNearlyZero()) Dir = FVector(1, 0, 0);
			const FVector Sp = Cc + Dir.RotateAngleAxis(25.f, FVector::UpVector) * 260.f; // between the captives and the open ground, a spear's length off
			if (FVector::DistSquared2D(A.Pos, Sp) > 60.f * 60.f) { A.Target = Sp; A.Target.Z = A.Pos.Z; A.State = EPTCreatureState::Wander; } else { A.Target = A.Pos; A.Speed = 0.f; }
			return;
		}
	}
	auto AtHome = [&]() { return FVector::Dist2D(A.Pos, T.Village) < 2500.f; };
	// storage: a load is carried to the store pile of its kind and set down there (water goes to the hearth)
	if (A.Carry > 0 && Res && !Orders.Contains(I))
	{
		const EResourceType RT = A.Role == 3 ? EResourceType::Water : (A.Role == 0 && A.CarrySpecies == INDEX_NONE && (I % 3) == 0 ? EResourceType::Wood : EResourceType::Food); // one gatherer in three brings firewood
		const FVector Dest = RT == EResourceType::Water ? FireSeat(A.Tribe, I) : StorePos(A.Tribe, StoreKindOf(RT));
		if (FVector::Dist2D(A.Pos, Dest) < 230.f)
		{
			Res->AddResource(T.Tribe, RT, A.Carry);
			if (Species.IsValidIndex(A.CarrySpecies))
				for (const TPair<EResourceType, int32>& Y : Species[A.CarrySpecies]->Yields) if (Y.Value > 0) Res->AddResource(T.Tribe, Y.Key, Y.Value);
			A.Carry = 0; A.CarrySpecies = INDEX_NONE; ++StatDeliver; A.State = EPTCreatureState::Wander; A.Target = A.Pos;
			S2Sound(TEXT("drop"), A.Pos, 0.6f);
		}
		else
		{ A.State = EPTCreatureState::Wander; if (FVector::Dist2D(A.Target, Dest) > 200.f) A.Target = Dest + FVector(FMath::Cos(I * 1.9f), FMath::Sin(I * 1.9f), 0.f) * 120.f; return; }
	}
	// meals: hungry villagers fetch food from the food store and eat it sitting at the fire
	{
		const float NowS = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		const bool bBaby = A.AgeDays < D->MaturityDays * 0.12f;
		if (const float* EU = EatUntil.Find(I)) { if (*EU > NowS) { A.State = EPTCreatureState::Rest; A.Target = A.Pos; return; } EatUntil.Remove(I); }
		if (MealHeld.Contains(I))
		{
			const FVector Seat = FireSeat(A.Tribe, I);
			if (FVector::Dist2D(A.Pos, Seat) < 130.f) { MealHeld.Remove(I); A.Hunger = FMath::Max(0.f, A.Hunger - 55.f); EatUntil.Add(I, NowS + 16.f + (I % 5)); ++StatMeals; A.State = EPTCreatureState::Rest; A.Target = A.Pos; return; }
			A.State = EPTCreatureState::Wander; A.Target = Seat; return;
		}
		const bool bNight = Hour < 5.5f || Hour >= 21.5f;
		const bool bMealHour = (Hour >= 7.f && Hour < 8.f) || (Hour >= 12.f && Hour < 13.f) || (Hour >= 18.5f && Hour < 20.f);
		if (!bBaby && Res && !A.bCaptive && A.Carry <= 0 && !Orders.Contains(I) && FVector::Dist2D(A.Pos, T.Village) < 4500.f && ((!bNight && A.Hunger > 45.f) || (bMealHour && A.Hunger > 12.f) || A.Hunger > 80.f)
			&& Res->GetAmount(T.Tribe, EResourceType::Food) > 0)
		{
			const FVector S = StorePos(A.Tribe, 0);
			if (FVector::Dist2D(A.Pos, S) < 200.f) { if (Res->RemoveResource(T.Tribe, EResourceType::Food, 1)) { MealHeld.Add(I); ++StatTakeFood; A.Target = FireSeat(A.Tribe, I); A.State = EPTCreatureState::Wander; return; } }
			else { A.State = EPTCreatureState::Wander; A.Target = S + FVector(FMath::Cos(I * 2.4f), FMath::Sin(I * 2.4f), 0.f) * 110.f; return; }
		}
		if (AtHome() && Res && A.Thirst > 40.f && Res->RemoveResource(T.Tribe, EResourceType::Water, 1)) A.Thirst = FMath::Max(0.f, A.Thirst - 60.f); // water skins by the hearth
	}
	const int32 Food = Res ? Res->GetAmount(T.Tribe, EResourceType::Food) : 100;
	// famine: desperate villagers eat the dead
	if (bAllowFamineCannibalism && A.Hunger > 75.f && Food <= 0 && !bChild)
	{
		if (A.State == EPTCreatureState::EatCarcass && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bAlive && Carcasses[A.TargetCarcass].Meat > 0.f) return;
		float Best = 8000.f * 8000.f; int32 BC = INDEX_NONE;
		for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Meat > 2.f && !Carcasses[c].bUnderwater) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, A.Pos); if (d < Best) { Best = d; BC = c; } }
		if (BC != INDEX_NONE)
		{
			if (Species[Carcasses[BC].Species]->bIsHuman && A.State != EPTCreatureState::EatCarcass) { T.CannibalMeals++; UE_LOG(LogPTEco, Log, TEXT("[Eco] famine: %s villagers eat the dead"), GTribeNames[A.Tribe]); }
			A.State = EPTCreatureState::EatCarcass; A.TargetCarcass = BC; A.Target = Carcasses[BC].Pos; A.StateTime = 0; return;
		}
	}
	// the dead: carried home and buried (or left, depending on the tribe's custom)
	if (A.State == EPTCreatureState::Work && A.TargetCarcass != INDEX_NONE && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bClaimed)
	{
		FPTCarcass& Body = Carcasses[A.TargetCarcass];
		if (!Body.bAlive) { A.TargetCarcass = INDEX_NONE; }
		else if (FVector::Dist2D(A.Pos, Body.Pos) < 250.f)
		{
			const int32 RlD = Religion[FMath::Clamp(A.Tribe, 0, 3)]; extern int32 GPTFaithDead;
			if (RlD == 2 && GPTFaithDead) // 16 Dec: a dark faith does not bury: the dead is laid before the altar of blood (or out on the open ground) for the birds and beasts, and the skull is kept
			{
				const FVector AlS = S2SitePos(A.Tribe, PTB_DarkAltar, FVector(1e9f));
				const float Ang = Rng.FRandRange(0.f, 2.f * PI);
				FVector X = T.Village + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 3200.f;
				if (AlS.X < 1e8f) { const FVector Fd = (AlS - S2AltarFire(A.Tribe, AlS, 0)).GetSafeNormal2D(); const FVector Pp2(-Fd.Y, Fd.X, 0.f); static int32 GSide = 0; const float Sd = (GSide++ % 2) ? 1.f : -1.f; X = AlS + (Pp2 * Sd * (175.f + 60.f * ((GSide / 2) % 3)) - Fd * 20.f) * TribeBuildScale(A.Tribe); } // beside the altar stone, left and right in turn, away from the fire
				X.Z = GroundZ(X.X, X.Y);
				Body.Pos = X; if (APTPerson** Cp = CorpsePersons.Find(A.TargetCarcass)) if (*Cp) (*Cp)->SetActorLocation(X + FVector(0, 0, (*Cp)->GetActorLocation().Z - GroundZ((*Cp)->GetActorLocation().X, (*Cp)->GetActorLocation().Y)));
				T.Burials++; TotalBurials++; S2OnBurial(A.Tribe, AlS.X < 1e8f ? S2AltarFire(A.Tribe, X, 0) : X);
				if (Visuals) // the body, wrapped in a hide, stays laid out before the altar (also when no one was near to see it die)
				{
					static TWeakObjectPtr<UInstancedStaticMeshComponent> GExposed;
					if (!GExposed.IsValid()) if (UStaticMesh* RM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/SM_PT_HideRoll.SM_PT_HideRoll"), nullptr, LOAD_NoWarn | LOAD_Quiet))
					{ UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals); C->SetStaticMesh(RM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetupAttachment(Visuals->GetRootComponent()); C->SetCullDistances(0, 60000); C->RegisterComponent(); GExposed = C; }
					if (GExposed.IsValid()) { const FVector Ex = GExposed->GetStaticMesh()->GetBounds().BoxExtent * 2.f; const float Bk = TribeBuildScale(A.Tribe); const int32 Lx = Ex.X >= Ex.Y && Ex.X >= Ex.Z ? 0 : Ex.Y >= Ex.Z ? 1 : 2; FVector Sc; for (int32 k = 0; k < 3; ++k) Sc[k] = (k == Lx ? 165.f : 38.f) * Bk / FMath::Max(1.f, (float)Ex[k]);
						const float Yw = (AlS - S2AltarFire(A.Tribe, AlS, 0)).Rotation().Yaw + (Lx == 0 ? 0.f : 90.f); GExposed->AddInstance(FTransform(FRotator(0.f, Yw, 0.f), X + FVector(0, 0, 6.f), Sc), true); UE_LOG(LogTemp, Log, TEXT("[PTBld] body laid out at the altar, roll extent %s"), *Ex.ToCompactString()); }
				}
				A.TargetCarcass = INDEX_NONE; A.State = EPTCreatureState::Rest; A.StateTime = 0; A.Target = A.Pos;
				UE_LOG(LogPTEco, Log, TEXT("[Eco] %s give their dead to the altar"), GTribeNames[A.Tribe]);
				return;
			}
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			FVector G = T.Village + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * Rng.FRandRange(2800.f, 3600.f); G.Z = GroundZ(G.X, G.Y);
			G = S2GraveSpot(A.Tribe, G); // 16 Dec: in the burial ground once the tribe has one
			Graves.Add(G); T.Burials++; TotalBurials++; S2OnBurial(A.Tribe, G); if (RlD == 1 && GPTFaithDead && GetWorld()) { extern TArray<FVector4> GPTPyres; GPTPyres.Add(FVector4(G.X, G.Y, G.Z, GetWorld()->GetTimeSeconds() + 150.0)); } // a neutral faith burns its dead on a pyre first
			Body.bAlive = false; A.TargetCarcass = INDEX_NONE; A.State = EPTCreatureState::Rest; A.StateTime = 0; A.Target = A.Pos; // mourning
			UE_LOG(LogPTEco, Log, TEXT("[Eco] %s bury their dead"), GTribeNames[A.Tribe]);
			return;
		}
		else { A.Target = Body.Pos; return; }
	}
	if (!bChild && A.Role == 0 && Hour > 7.f && Hour < 18.f)
	{
		static const float BurialCustom[4] = { 0.9f, 0.8f, 0.6f, 0.3f };
		for (int32 c = 0; c < Carcasses.Num(); ++c)
		{
			FPTCarcass& Body = Carcasses[c];
			if (!Body.bAlive || Body.bClaimed || Body.bUnderwater || Body.Tribe != A.Tribe || FVector::Dist2D(Body.Pos, T.Village) > 9000.f) continue;
			Body.bClaimed = true;
			if (Rng.FRand() > BurialCustom[A.Tribe]) continue; // left to the scavengers
			A.State = EPTCreatureState::Work; A.TargetCarcass = c; A.Target = Body.Pos; A.StateTime = 0; return;
		}
	}
	const bool bSleep = Hour < 5.5f || Hour >= 21.5f;
	const bool bWork = (Hour >= 7.f && Hour < 12.f) || (Hour >= 13.f && Hour < 18.f);
	if (A.Thirst > 75.f) { if (A.State != EPTCreatureState::Drink) { A.State = EPTCreatureState::Drink; A.Target = BankPoint(A.Pos, -300.f); A.StateTime = 0; } return; }
	if (A.State == EPTCreatureState::Drink && A.Thirst > 5.f && A.StateTime < 100.f) return;
	{ // S32 weather: storms send everyone to shelter; in rain or snow half the camp stays in
		static TWeakObjectPtr<UPTWeatherSubsystem> WS; if (!WS.IsValid() && GetWorld()) WS = GetWorld()->GetSubsystem<UPTWeatherSubsystem>();
		const UPTWeatherSubsystem* Wx = WS.Get();
		if (Wx && !A.bCaptive && !Orders.Contains(I) && !Trips.Contains(I) && A.State != EPTCreatureState::Raid && A.State != EPTCreatureState::Flee && FVector::Dist2D(A.Pos, T.Village) < 9000.f)
		{
			const bool bShelter = Wx->IsStorm() || ((Wx->IsRaining() || Wx->IsSnowing()) && (I % 2) == 0 && Wx->GetWetness() + Wx->GetSnow() > 0.3f);
			if (bShelter && !(bChild && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive && FVector::Dist2D(A.Pos, Agents[A.Mother].Pos) > 600.f))
			{ A.State = EPTCreatureState::Rest; if (FVector::Dist2D(A.Target, Home) > 150.f) { A.Target = Home; A.StateTime = 0.f; } if (FVector::Dist2D(A.Pos, Home) > 200.f) A.State = EPTCreatureState::Wander; return; }
		}
	}
	if (FamilyThink(I, Hour)) return; // S11: family life and gatherings in free time
	// Milestone D: night-watch guards patrol around the glowing campfire instead of sleeping
	if (bSleep && !bChild && A.Energy >= 18.f && Soc.IsValidIndex(I) && (Soc[I].Job == EPTJob::Guard || (Soc[I].Trait == 1 && (I % 5) == 0)))
	{
		const FVector FireP = CampFire(A.Tribe);
		const float WatchAng = (float)(I % 6) * (2.f * PI / 6.f) + (GetWorld() ? (float)GetWorld()->GetTimeSeconds() * 0.04f : 0.f);
		const FVector PatrolP = FireP + FVector(FMath::Cos(WatchAng), FMath::Sin(WatchAng), 0.f) * 520.f;
		A.State = EPTCreatureState::Wander;
		if (FVector::Dist2D(A.Pos, A.Target) < 160.f || FVector::Dist2D(A.Target, FireP) > 1200.f) A.Target = PatrolP;
		return;
	}
	if (bSleep || bChild || !bWork || A.Energy < 10.f)
	{
		if (bChild && !bSleep && SocChild(I)) return;
		if (bChild && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive && !bSleep) { A.State = EPTCreatureState::Wander; A.Target = Agents[A.Mother].Pos + A.Offset * 0.2f; return; }
		A.State = bSleep ? EPTCreatureState::Rest : EPTCreatureState::Wander;
		if (FVector::Dist2D(A.Pos, A.Target) < 200.f || FVector::Dist2D(A.Target, T.Village) > 3000.f)
			A.Target = bSleep ? Home : T.Village + FVector(Rng.FRandRange(-1200, 1200), Rng.FRandRange(-1200, 1200), 0);
		return;
	}
	if (A.Carry <= 0 && (S2Work(I, Hour) || SocWork(I, Hour))) return; // camp jobs: knapping, building, hide work, healing, guarding, caring, rituals
	if (A.Carry > 0) { A.State = EPTCreatureState::Wander; A.Target = Home; return; }
	switch (A.Role)
	{
	case 1: // hunter
	{
		if (BabyMothers.Contains(I)) { A.State = EPTCreatureState::Wander; A.TargetAgent = INDEX_NONE; A.Target = RandomPointInBiome(EPTBiome::Any, &T.Village, 1500.f); return; } // 16 Dec: a mother with a small baby stays near camp, she does not hunt
		if ((A.State == EPTCreatureState::Hunt || A.State == EPTCreatureState::Attack) && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && A.StateTime < 120.f && !SwimSurf.Contains(A.TargetAgent)) return; // 16 Dec: give up when the prey takes to the water
		if (A.State == EPTCreatureState::EatCarcass && Carcasses.IsValidIndex(A.TargetCarcass) && Carcasses[A.TargetCarcass].bAlive && Carcasses[A.TargetCarcass].Meat > 0.f && A.Carry < 25) return;
		float Best = 12000.f * 12000.f; int32 BC = INDEX_NONE;
		for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Meat > 5.f && !Carcasses[c].bUnderwater && !Species[Carcasses[c].Species]->bIsHuman) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, A.Pos); if (d < Best) { Best = d; BC = c; } }
		if (BC != INDEX_NONE) { A.State = EPTCreatureState::EatCarcass; A.TargetCarcass = BC; A.Target = Carcasses[BC].Pos; A.StateTime = 0; return; }
		// share the target of a fellow hunter
		int32 Prey = INDEX_NONE; float PD = 15000.f * 15000.f;
		ForNear(T.Village, 15000.f, [&](int32 j, float)
		{
			const FPTAgent& O = Agents[j];
			if (!O.bAlive) return;
			if (O.Tribe == A.Tribe && O.Role == 1 && O.State == EPTCreatureState::Hunt && Agents.IsValidIndex(O.TargetAgent) && Agents[O.TargetAgent].bAlive && !SwimSurf.Contains(O.TargetAgent)) { Prey = O.TargetAgent; PD = 0; return; }
			const UPTSpeciesData* OD = Species[O.Species];
			if (OD->bIsHuman || OD->Movement != EPTMovement::Ground || SwimSurf.Contains(j) || InDanger(A.Tribe, O.Pos)) return; // 16 Dec: no hunting swimming or water animals
			float d = FVector::DistSquared2D(O.Pos, A.Pos);
			if (OD->Danger > 0.4f && O.HumanKills == 0)
			{
				int32 Mates = 0; ForNear(A.Pos, 3000.f, [&](int32 k, float) { if (Agents[k].bAlive && Agents[k].Tribe == A.Tribe && Agents[k].Role == 1) ++Mates; });
				if (Mates < 4) return;  // dangerous game only as a group hunt (16 Dec: the count includes the hunter himself)
			}
			if (O.HumanKills > 0) d *= 0.1f;      // hunt down the man-eater
			if (OD->MeatAmount < 5.f) d *= 3.f;
			if (d < PD) { bool bWet = false; for (int32 k = 1; k < 6 && !bWet; ++k) { const FVector P = FMath::Lerp(A.Pos, O.Pos, k / 6.f); bool bG = false; const float G = TraceGround(P.X, P.Y, bG); bWet = bG && WaterDepthAt(P, G) > 70.f; } if (!bWet) { PD = d; Prey = j; } } // 16 Dec: no prey across deep water
		});
		if (Prey != INDEX_NONE) { A.State = EPTCreatureState::Hunt; A.TargetAgent = Prey; A.StateTime = 0; return; }
		A.State = EPTCreatureState::Wander; A.Target = RandomPointInBiome(EPTBiome::Any, &T.Village, 9000.f);
		return;
	}
	case 2: // fisher
	case 3: // water carrier
	{
		if (A.State != EPTCreatureState::Work)
		{
			A.State = EPTCreatureState::Work; A.StateTime = 0;
			for (int32 Try = 0; Try < 5; ++Try)
			{
				A.Target = BankPoint(T.Village + FVector(Rng.FRandRange(-6000, 6000), Rng.FRandRange(-6000, 6000), 0), -200.f);
				if (!InDanger(A.Tribe, A.Target)) break;
			}
			return;
		}
		if (FVector::Dist2D(A.Pos, A.Target) < 300.f && A.StateTime > (A.Role == 2 ? 60.f : 15.f))
		{
			if (A.Role == 2)
			{
				int32 Caught = 0;
				for (int32 f = Fish.Num() - 1; f >= 0 && Caught < 2; --f) if (FVector::DistSquared2D(Fish[f].Pos, A.Pos) < 4000.f * 4000.f) { Fish.RemoveAtSwap(f); ++Caught; }
				A.Carry = 2 + Caught * 3;
			}
			else A.Carry = 6;
			A.State = EPTCreatureState::Wander; A.Target = Home;
		}
		return;
	}
	default: // gatherer
	{
		if (A.State != EPTCreatureState::Work)
		{
			A.State = EPTCreatureState::Work; A.StateTime = 0;
			// go to a real bush near the village (stand at its edge, facing it) so the picking animation happens at the plant
			{ // the camp's own berry bushes first (each gatherer its own bush, so they spread over the patch)
				const int32 Bb = NearestPlant(BerryPos, BerryTribe, A.Tribe, A.Pos, I);
				if (Bb != INDEX_NONE && !InDanger(A.Tribe, BerryPos[Bb]))
				{
					const FVector B = BerryPos[Bb]; const FVector Side = (T.Village - B).GetSafeNormal2D().RotateAngleAxis((I % 5) * 50.f - 100.f, FVector::UpVector);
					A.Target = B + (Side.IsNearlyZero() ? FVector(1, 0, 0) : Side) * 85.f; return;
				}
				TArray<int32> Near; for (int32 b = 0; b < BushPos.Num(); ++b) if (FVector::DistSquared2D(BushPos[b], T.Village) < 5000.f * 5000.f && !InDanger(A.Tribe, BushPos[b])) Near.Add(b);
				if (Near.Num())
				{
					const FVector B = BushPos[Near[Rng.RandRange(0, Near.Num() - 1)]];
					const FVector Side = (A.Pos - B).GetSafeNormal2D(); A.Target = B + (Side.IsNearlyZero() ? FVector(1, 0, 0) : Side) * 90.f;
					return;
				}
			}
			for (int32 Try = 0; Try < 4; ++Try) { A.Target = RandomPointInBiome(EPTBiome::Any, &T.Village, 5000.f); if (!InDanger(A.Tribe, A.Target)) break; }
			return;
		}
		if (FVector::Dist2D(A.Pos, A.Target) < 300.f && A.StateTime > 45.f)
		{
			{ const ESeason Se = Time ? Time->GetSeason() : ESeason::Summer; A.Carry = Se == ESeason::Winter ? 1 + (Rng.FRand() < 0.5f) : Se == ESeason::Autumn ? 5 : 4; } // S32 seasons: plants are scarce in winter, plentiful in autumn
			A.State = EPTCreatureState::Wander; A.Target = Home;
			// check snares: small game near the gathering spot
			if (Rng.FRand() < 0.35f)
			{
				int32 Caught = INDEX_NONE;
				ForNear(A.Pos, 4000.f, [&](int32 j, float) { if (Caught == INDEX_NONE && Agents[j].bAlive && Species[Agents[j].Species]->bSnareable) Caught = j; });
				if (Caught != INDEX_NONE)
				{
					const int32 Sp = Agents[Caught].Species;
					KillAgent(Caught, true, I);
					if (Carcasses.IsValidIndex(LastCarcass)) Carcasses[LastCarcass].bAlive = false; // carried away whole
					A.Carry += FMath::CeilToInt(Species[Sp]->MeatAmount); A.CarrySpecies = Sp; TotalSnared++;
				}
			}
		}
		return;
	}
	}
}

// 17 Dec: walk quality measurement (pt.walk.stat): people near the camera who have somewhere to go - how often they move at
// under half their intended pace, stall suddenly, walk sideways to where they face, or jerk their heading from frame to frame
static float GPTLastWant = 0.f; int32 GPTSharp[5] = { 0, 0, 0, 0, 0 };
static int32 GPTHeadOn = 1; static FAutoConsoleVariableRef CVPTHeadOn(TEXT("pt.walk.head"), GPTHeadOn, TEXT("17 Dec: 1 = people step where their body faces and turn quickly (0 = old: step any way, body turns 180 deg/s)"));
static float GPTHeadTurn = 360.f; static FAutoConsoleVariableRef CVPTHeadTurn(TEXT("pt.walk.turn"), GPTHeadTurn, TEXT("how fast a walker turns, deg/s"));
struct FPTWalkStat { int64 Intent = 0, Slow = 0, Stall = 0, Side = 0, Jit = 0; int64 SlowBy[16] = {}, IntentBy[16] = {}; };
static FPTWalkStat GPTWalk; static TMap<int32, FVector2D> GPTWalkPrev; static TMap<int32, uint8> GPTWalkFast;
static void PTWalkSample(int32 Ix, const FPTAgent& A, const FVector& Prev, float Real, float Dt, bool bWatch)
{
	if (!bWatch || !A.bNear || GPTLastWant < 60.f || FVector::Dist2D(A.Pos, A.Target) < 250.f) { GPTWalkPrev.Remove(Ix); GPTWalkFast.Remove(Ix); return; }
	const int32 St = (int32)A.State & 15; GPTWalk.Intent++; GPTWalk.IntentBy[St]++;
	if (Real < 0.5f * GPTLastWant) { GPTWalk.Slow++; GPTWalk.SlowBy[St]++; }
	uint8& F = GPTWalkFast.FindOrAdd(Ix, 0); if (F && Real < 0.25f * GPTLastWant) GPTWalk.Stall++; F = Real >= 0.6f * GPTLastWant ? 1 : 0;
	FVector2D Mv(A.Pos - Prev); if (Mv.Size() > 0.3f) { Mv.Normalize(); const FVector Fw = FRotator(0, A.Yaw, 0).Vector(); if (Mv.X * Fw.X + Mv.Y * Fw.Y < 0.766f) GPTWalk.Side++;
		if (const FVector2D* P = GPTWalkPrev.Find(Ix)) if (FVector2D::DotProduct(*P, Mv) < 0.906f) GPTWalk.Jit++; GPTWalkPrev.Add(Ix, Mv); }
}
static FAutoConsoleCommand GPTWalkStatCmd(TEXT("pt.walk.stat"), TEXT("walk quality of people near the camera since the last call"), FConsoleCommandDelegate::CreateLambda([]()
{
	const double N = FMath::Max<int64>(1, GPTWalk.Intent); FString By; static const TCHAR* SN[14] = { TEXT("Wander"), TEXT("Graze"), TEXT("Drink"), TEXT("Rest"), TEXT("Flee"), TEXT("Hunt"), TEXT("Attack"), TEXT("Eat"), TEXT("Migrate"), TEXT("Ambush"), TEXT("Circle"), TEXT("Work"), TEXT("Raid"), TEXT("Dead") };
	for (int32 s = 0; s < 14; ++s) if (GPTWalk.IntentBy[s]) By += FString::Printf(TEXT(" %s %lld/%lld"), SN[s], GPTWalk.SlowBy[s], GPTWalk.IntentBy[s]);
	extern int32 GPTSharp[5];
	UE_LOG(LogTemp, Display, TEXT("[PTWalk] frames %lld slow %.1f%% stalls %lld (%.2f per 100 frames) sideways %.1f%% jitter %.1f%% | slow by state:%s | sharp-turn frames: new target %d, sidestep %d, route %d, steering %d"), GPTWalk.Intent, 100.0 * GPTWalk.Slow / N, GPTWalk.Stall, 100.0 * GPTWalk.Stall / N, 100.0 * GPTWalk.Side / N, 100.0 * GPTWalk.Jit / N, *By, GPTSharp[0], GPTSharp[1], GPTSharp[2], GPTSharp[3]);
	GPTWalk = FPTWalkStat(); for (int32 k = 0; k < 5; ++k) GPTSharp[k] = 0;
}));
TMap<int32, float> GPTVisSpd; // 16 Dec: the speed people really move at (after collision pushes), smoothed: the walk clip follows it, not the wanted speed
void UPTEcosystemSubsystem::MoveAgent(FPTAgent& A, float Dt)
{
	const FVector PrevPos = A.Pos; ON_SCOPE_EXIT { if (Species[A.Species]->bIsHuman && Dt > 0.f) { const float Real = FVector::Dist2D(PrevPos, A.Pos) / Dt; float& V = GPTVisSpd.FindOrAdd((int32)(&A - Agents.GetData()), Real); V = FMath::FInterpTo(V, FMath::Min(Real, FMath::Max(A.Speed, 0.f) * 1.05f), Dt, 5.f);
		PTWalkSample((int32)(&A - Agents.GetData()), A, PrevPos, Real, Dt, FVector::DistSquared2D(A.Pos, CamPos) < 5000.f * 5000.f && !Posed.Contains((int32)(&A - Agents.GetData()))); } };
	const UPTSpeciesData* D = Species[A.Species];
	float Want = D->WalkSpeed;
	switch (A.State)
	{
	case EPTCreatureState::Flee: case EPTCreatureState::Hunt: case EPTCreatureState::Attack: case EPTCreatureState::Raid: Want = D->RunSpeed; break;
	case EPTCreatureState::Rest: case EPTCreatureState::Graze: Want = D->WalkSpeed * (D->bIsHuman ? 0.8f : 0.25f); break; // 17 Dec: people going home to rest walk like tired people, not creep at a quarter pace (the laboured walk)
	case EPTCreatureState::Ambush: Want = D->WalkSpeed * 0.5f; break;
	default: break;
	}
	if (A.Mother != INDEX_NONE && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive && A.AgeDays < D->MaturityDays * 0.5f) Want = FMath::Max(Want, Agents[A.Mother].Speed * 1.1f);
	if (A.Pregnant > 0.f) Want *= 0.75f;
	if (D->bIsHuman && A.State == EPTCreatureState::Hunt && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && !Species[Agents[A.TargetAgent].Species]->bIsHuman && Agents[A.TargetAgent].State != EPTCreatureState::Flee && Agents[A.TargetAgent].Speed < 200.f && FVector::DistSquared2D(A.Pos, Agents[A.TargetAgent].Pos) < 2500.f * 2500.f) Want = FMath::Max(D->WalkSpeed * 0.55f, Agents[A.TargetAgent].Speed * 1.4f); // 16 Dec: hunters creep up on unaware prey; once it bolts they run
	if ((A.State == EPTCreatureState::Drink && A.Thirst > 85.f) || A.State == EPTCreatureState::Migrate) Want = FMath::Max(Want, D->WalkSpeed * 3.f);
	Want *= FMath::Max(0.3f, 1.f - 0.3f * A.LostLimbs) * (A.Wounds > 50.f ? 0.7f : 1.f);
	// people keep a natural walking pace when tired (they rest instead of crawling); animals slow with low energy
	Want *= A.Genes.Speed * (D->bIsHuman ? FMath::Clamp(0.8f + A.Energy / 250.f, 0.8f, 1.f) : FMath::Clamp(0.5f + A.Energy / 100.f, 0.5f, 1.f));
	GPTLastWant = D->bIsHuman ? Want : 0.f;
	FVector To = A.Target - A.Pos;
	if (D->Movement != EPTMovement::Air) To.Z = 0.f;
	const float Dist = To.Size();
	const float Stop = (A.State == EPTCreatureState::Graze || A.State == EPTCreatureState::Rest) ? 150.f : 40.f;
	if (Dist < Stop) { A.Speed = 0.f; }
	else
	{
		// a person reaches walking pace in ~2 steps; slow down for the last metre instead of shuffling at half speed
		if (D->bIsHuman) { const float Arrive = FMath::Clamp(Dist / 120.f, 0.45f, 1.f); A.Speed = FMath::FInterpTo(A.Speed, Want * Arrive, Dt, 7.f); }
		else A.Speed = FMath::FInterpTo(A.Speed, Want, Dt, 2.f);
		FVector Dir = To / Dist;
		// Milestone D: doorway / shelter / stockpile turn-waiting & slot staggering
		if (D->bIsHuman && Dist < 240.f && A.Speed > 15.f && FVector::DistSquared2D(A.Pos, CamPos) < 18000.f * 18000.f)
		{
			const int32 SelfIx = (int32)(&A - Agents.GetData());
			bool bYield = false;
			ForNear(A.Pos, 95.f, [&](int32 j, float)
			{
				if (bYield || j == SelfIx || !Agents.IsValidIndex(j) || !Agents[j].bAlive || Agents[j].Species != HumanSpecies) return;
				const FVector Rel = Agents[j].Pos - A.Pos;
				const float Fwd = Rel.X * Dir.X + Rel.Y * Dir.Y;
				if (Fwd > 15.f && FVector::DistSquared2D(Agents[j].Pos, A.Target) < Dist * Dist) bYield = true;
			});
			if (bYield)
			{
				A.Speed = FMath::Min(A.Speed, 18.f);
				Dir = Dir.RotateAngleAxis((SelfIx % 2) ? 28.f : -28.f, FVector::UpVector);
			}
		}
		const float BodyR = D->bIsHuman ? 28.f * A.Scale : FMath::Clamp(D->BodySizeCm.Y * 0.5f * A.Scale, 20.f, 120.f);
		const bool bCol = D->Movement != EPTMovement::Air && FVector::DistSquared2D(A.Pos, CamPos) < 20000.f * 20000.f;
		// S32: smart walking. 1) a planned route (A* on a 50 cm grid round huts, fences, racks, trees) when the straight line is
		// blocked; 2) unstick: someone who wants to walk but has not got 60 cm from where they were 2 s ago re-plans, then
		// sidesteps (alternating sides), and after more tries walks straight through for 1.5 s instead of standing stuck.
		struct FPTStuck { FVector2D Anchor = FVector2D::ZeroVector; float T = 0.f, Esc = 0.f; int32 Tries = 0; float Side = 1.f; bool bGhost = false; bool bInit = false; FVector2D Hold = FVector2D::ZeroVector; bool bHold = false; };
		static TMap<int32, FPTStuck> GPTStuckM;
		FPTStuck* SK = nullptr; const int32 Ix = (int32)(&A - Agents.GetData());
		if (bCol && D->bIsHuman && GPTUnstick)
		{
			SK = &GPTStuckM.FindOrAdd(Ix);
			if (!SK->bInit) { SK->bInit = true; SK->Anchor = FVector2D(A.Pos); }
			if (SK->bHold) { if (FVector2D::Distance(SK->Hold, FVector2D(A.Target)) < 40.f && Dist < 260.f) A.Speed = 0.f; else SK->bHold = false; } // S32: stays put next to a blocked spot while it is still the goal
		}
		const bool bEsc = SK && SK->Esc > 0.f;
		if (bEsc) { SK->Esc -= Dt; if (!SK->bGhost) Dir = Dir.RotateAngleAxis(75.f * SK->Side, FVector::UpVector); }
		else
		{
			const bool bPath = bCol && D->bIsHuman && GPTPathOn && PathDir(Ix, A, BodyR, Dir);
			if (bCol && D->bIsHuman && !bPath) FenceRoute(A, Dir);
			if (bCol && !(bPath && GPTHeadOn)) SteerAgent(A, Dir, BodyR); // 17 Dec: a planned route already keeps clear of obstacles; steering on top of it made walkers zigzag
		}
		float StepV = A.Speed; if (D->bIsHuman && A.bFemale && A.Pregnant > 0.f && D->GestationDays > 0.f && 1.f - A.Pregnant / D->GestationDays > 0.45f) StepV = FMath::Min(StepV, 72.f * A.Scale); // S32: late pregnancy walks slowly (her walk clip steps at ~46 cm/s)
		// 17 Dec: people walk where they face. The wanted direction changes every frame (route corners, steering round huts, sidesteps)
		// while the body turned at 180 deg/s, so for ~10% of their walking people slid sideways or backwards ("struggling to walk").
		// Now the body turns toward the wanted direction quickly and the step follows the body; a sharp turn slows the step.
		bool bHeadDone = false;
		if (D->bIsHuman && GPTHeadOn && !(bEsc && SK->bGhost))
		{
			const float TY = Dir.Rotation().Yaw;
			{ // why do walkers turn sharply? (pt.walk.stat)
				static TMap<int32, FVector> LastTgt; FVector& LT = LastTgt.FindOrAdd(Ix, A.Target); const bool bNewT = FVector::DistSquared2D(LT, A.Target) > 100.f * 100.f; LT = A.Target;
				if (FMath::Abs(FMath::FindDeltaAngleDegrees(A.Yaw, TY)) > 80.f && A.bNear && FVector::DistSquared2D(A.Pos, CamPos) < 5000.f * 5000.f)
				{ extern int32 GPTSharp[5]; GPTSharp[bNewT ? 0 : bEsc ? 1 : Paths.Contains(Ix) && Paths[Ix].Pts.Num() ? 2 : 3]++; }
			}
			A.Yaw = FMath::FixedTurn(A.Yaw, TY, GPTHeadTurn * Dt);
			const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(A.Yaw, TY));
			StepV *= Off < 25.f ? 1.f : FMath::GetMappedRangeValueClamped(FVector2f(25.f, 110.f), FVector2f(1.f, 0.12f), Off);
			Dir = FRotator(0.f, A.Yaw, 0.f).Vector(); bHeadDone = true;
		}
		A.Pos += Dir * FMath::Min(Dist, StepV * Dt);
		if (bCol && !(bEsc && SK->bGhost)) ResolveAgent(A, BodyR);
		if (SK)
		{
			if (FVector2D::Distance(FVector2D(A.Pos), SK->Anchor) > FMath::Clamp(A.Speed * 0.6f, 15.f, 60.f)) { SK->Anchor = FVector2D(A.Pos); SK->T = 0.f; if (!bEsc) SK->Tries = 0; }
			else if (!bEsc && A.Speed > 12.f && (SK->T += Dt) > 2.f)
			{
				++GPTStuckEvents; SK->T = 0.f; SK->Tries++; { static IConsoleVariable* CVL = IConsoleManager::Get().FindConsoleVariable(TEXT("pt.stuck.log")); if (CVL && CVL->GetInt()) { float FR = 1e9f; for (const auto& KV : VFenceRing) { const float dd = FVector2D::Distance(FVector2D(A.Pos), FVector2D(KV.Value.X, KV.Value.Y)) - KV.Value.Z; if (FMath::Abs(dd) < FMath::Abs(FR)) FR = dd; } const FPTPath* PP = Paths.Find(Ix); FVector NO = FVector::ZeroVector; float ND = 1e9f; if (const TArray<int32>* OL = ObsGrid.Find(FIntPoint(FMath::FloorToInt(A.Pos.X / 1000.f), FMath::FloorToInt(A.Pos.Y / 1000.f)))) for (int32 oi : *OL) { const float dd = FVector2D::Distance(FVector2D(A.Pos), FVector2D(Obs[oi])) - Obs[oi].Z; if (dd < ND) { ND = dd; NO = Obs[oi]; } } TArray<FVector2D> TP; const bool bLB = LineBlocked(FVector2D(A.Pos), FVector2D(A.Target), BodyR, FVector2D(A.Target)); const bool bFP = bLB && FindPath(FVector2D(A.Pos), FVector2D(A.Target), BodyR, TP);
						UE_LOG(LogTemp, Log, TEXT("[PTStuckAt] %.0f %.0f state %d dist %.0f try %d tribe %d role %d tgt %.0f %.0f path %d fence %.0f obs %.0f %.0f r %.0f gap %.0f blocked %d found %d"), A.Pos.X, A.Pos.Y, (int32)A.State, Dist, SK->Tries, (int32)A.Tribe, (int32)A.Role, A.Target.X, A.Target.Y, PP ? PP->Pts.Num() : -1, FR, NO.X, NO.Y, NO.Z, ND, bLB ? 1 : 0, bFP ? 1 : 0); } }
				if (Dist < 220.f && (A.State == EPTCreatureState::Wander || A.State == EPTCreatureState::Rest)) { SK->bHold = true; SK->Hold = FVector2D(A.Target); A.Speed = 0.f; SK->Tries = 0; } // nearly there and the spot is blocked: stop here instead of shuffling
					else if (SK->Tries == 1) Paths.Remove(Ix); // first: plan a fresh route from here
				else { SK->Side = -SK->Side; SK->bGhost = SK->Tries >= 4; SK->Esc = SK->bGhost ? 1.5f : 1.2f; if (SK->bGhost) { SK->Tries = 0; ++GPTStuckGhosts; } }
			}
		}
		const float TargetYaw = Dir.Rotation().Yaw;
		if (!bHeadDone) A.Yaw = FMath::FixedTurn(A.Yaw, TargetYaw, 180.f * Dt);
	}
	A.Pos.X = FMath::Clamp(A.Pos.X, Bounds.Min.X, Bounds.Max.X); A.Pos.Y = FMath::Clamp(A.Pos.Y, Bounds.Min.Y, Bounds.Max.Y);
	if (D->Movement == EPTMovement::Air)
	{
		const float G = GroundZ(A.Pos.X, A.Pos.Y);
		if (A.State == EPTCreatureState::EatCarcass || A.State == EPTCreatureState::Rest) A.Pos.Z = FMath::FInterpTo(A.Pos.Z, G + 10.f, Dt, 1.f);
		else if (A.State == EPTCreatureState::Hunt || A.State == EPTCreatureState::Attack) A.Pos.Z = FMath::Max(A.Pos.Z, G + 20.f);
		else A.Pos.Z = FMath::Max(A.Pos.Z, G + 800.f);
		return;
	}
	const float G = GroundZ(A.Pos.X, A.Pos.Y);
	float RD; const FVector R = NearestRiver(A.Pos, &RD);
	if (D->Movement == EPTMovement::Amphibious && RD < 2300.f) A.Pos.Z = FMath::Max(G, R.Z - D->BodySizeCm.Z * 0.4f);
	else if (RD < 2200.f) A.Pos.Z = FMath::Max(G, R.Z - D->BodySizeCm.Z * 0.6f);  // swimming
	else A.Pos.Z = G;
}

void UPTEcosystemSubsystem::SimFish(float Dt)
{
	for (int32 s = 0; s < SchoolCenters.Num(); ++s)
	{
		int32& Idx = SchoolRiverIdx[s];
		const FVector Goal = RiverPts[Idx] + FVector(0, 0, -120.f);
		if (FVector::Dist2D(SchoolCenters[s], Goal) < 200.f) Idx = FMath::Clamp(Idx + (Rng.FRand() < 0.5f ? -1 : 1), 0, RiverPts.Num() - 1);
		SchoolCenters[s] += (Goal - SchoolCenters[s]).GetSafeNormal() * 60.f * Dt;
	}
	for (FPTFish& F : Fish)
	{
		if (!SchoolCenters.IsValidIndex(F.School)) continue;
		const FVector C = SchoolCenters[F.School];
		F.Vel += ((C - F.Pos) * 0.4f + FVector(Rng.FRandRange(-60, 60), Rng.FRandRange(-60, 60), Rng.FRandRange(-10, 10))) * Dt;
		F.Vel = F.Vel.GetClampedToMaxSize(160.f);
		F.Pos += F.Vel * Dt;
		F.Pos.Z = FMath::Clamp(F.Pos.Z, C.Z - 80.f, C.Z + 60.f);
	}
}

void UPTEcosystemSubsystem::OnNewDay()
{
	DayCounter += 1.f;
	SocDaily();
	for (FPTTribeState& T : Tribes) if (T.HutsBurned > 0 && Res && Res->RemoveResource(T.Tribe, EResourceType::Wood, 20)) T.HutsBurned--;
	RebuildHuts();
	Breed();
	HatchNests(1.f);
	const ESeason S = Time ? Time->GetSeason() : ESeason::Summer;
	// fish spawn in spring: schools refill
	if (S == ESeason::Spring)
	{
		TArray<int32> Count; Count.Init(0, SchoolCenters.Num());
		for (const FPTFish& F : Fish) if (Count.IsValidIndex(F.School)) Count[F.School]++;
		for (int32 s = 0; s < Count.Num(); ++s)
			for (int32 k = Count[s]; k < 25; ++k) { FPTFish F; F.School = s; F.Pos = SchoolCenters[s] + FVector(Rng.FRandRange(-200, 200), Rng.FRandRange(-200, 200), 0); Fish.Add(F); }
	}
	// migrants arrive only if a species was wiped out locally
	TArray<int32> Pop; Pop.Init(0, Species.Num());
	for (const FPTAgent& A : Agents) if (A.bAlive) Pop[A.Species]++;
	for (int32 s = 0; s < Species.Num(); ++s)
	{
		const UPTSpeciesData* D = Species[s];
		if (D->bIsHuman || Pop[s] >= FMath::Max(2, D->MaxPopulation / 12)) continue;
		FVector Edge(Rng.FRand() < 0.5f ? Bounds.Min.X + 2000.f : Bounds.Max.X - 2000.f, Rng.FRandRange(Bounds.Min.Y, Bounds.Max.Y), 0);
		if (D->Biome == EPTBiome::River) Edge = RandomPointInBiome(EPTBiome::River);
		Edge.Z = GroundZ(Edge.X, Edge.Y) + (D->Movement == EPTMovement::Air ? 3000.f : 0.f);
		SpawnGroup(s, Edge, FMath::Max(2, D->GroupMin));
		UE_LOG(LogPTEco, Log, TEXT("[Eco] migrants: %s"), *D->SpeciesId.ToString());
	}
	UE_LOG(LogPTEco, Log, TEXT("[Eco] new day: %s"), *GetStatsString());
}

void UPTEcosystemSubsystem::Breed()
{
	const ESeason S = Time ? Time->GetSeason() : ESeason::Summer;
	TArray<int32> Pop; Pop.Init(0, Species.Num());
	TArray<int32> TribePop; TribePop.Init(0, Tribes.Num());
	for (const FPTAgent& A : Agents) if (A.bAlive) { Pop[A.Species]++; if (TribePop.IsValidIndex(A.Tribe)) TribePop[A.Tribe]++; }
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		FPTAgent& F = Agents[i];
		if (!F.bAlive || !F.bFemale || F.Pregnant > 0.f) continue;
		const UPTSpeciesData* D = Species[F.Species];
		if (F.AgeDays < D->MaturityDays || F.AgeDays > F.LifeDays * 0.85f) continue;
		if (!D->bBreedsAllYear && S != D->MatingSeason) continue;
		if (F.Hunger > 60.f || F.Health < D->MaxHealth * 0.5f) continue;            // too hungry/weak
		if (Pop[F.Species] >= D->MaxPopulation) continue;                            // carrying capacity
		if (D->bIsHuman && Tribes.IsValidIndex(F.Tribe) && Res && Res->GetAmount(Tribes[F.Tribe].Tribe, EResourceType::Food) < TribePop[F.Tribe] * 2) continue;
		// find a partner
		int32 Male = INDEX_NONE;
		if (D->bMonogamous && Agents.IsValidIndex(F.Mate) && Agents[F.Mate].bAlive && Agents[F.Mate].Species == F.Species) Male = F.Mate;
		else
		{
			float Best = TNumericLimits<float>::Max();
			ForNear(F.Pos, D->bIsHuman ? 6000.f : 10000.f, [&](int32 j, float D2)
			{
				const FPTAgent& M = Agents[j];
				if (!M.bAlive || M.bFemale || M.Species != F.Species || M.AgeDays < D->MaturityDays) return;
				if (D->bMonogamous && Agents.IsValidIndex(M.Mate) && Agents[M.Mate].bAlive && M.Mate != i) return;
				const float Score = D->bMonogamous ? D2 : D2 / FMath::Square(M.Genes.Strength * M.Genes.Size); // harem: strongest male wins
				if (Score < Best) { Best = Score; Male = j; }
			});
			if (Male != INDEX_NONE) { F.Mate = Male; if (D->bMonogamous) Agents[Male].Mate = i; TotalPairs++; }
		}
		if (Male == INDEX_NONE) continue;
		const float Crowd = 1.f - (float)Pop[F.Species] / FMath::Max(1, D->MaxPopulation);
		const float Chance = D->ConceiveChance * F.Genes.Fertility * Agents[Male].Genes.Fertility * FMath::Clamp(Crowd * 1.5f, 0.1f, 1.f);
		if (Rng.FRand() < Chance)
		{
			F.Pregnant = D->bLaysEggs ? 2.f : D->GestationDays * Rng.FRandRange(0.9f, 1.1f);
			F.SireGenes = Agents[Male].Genes;
			for (int32 t = 0; t < 4; ++t) F.SireMix[t] = Agents[Male].TribeMix[t];
		}
	}
}

extern int32 GPTBirthDemoMom;
void UPTEcosystemSubsystem::GiveBirth(int32 I)
{
	FPTAgent& Mo = Agents[I];
	const UPTSpeciesData* D = Species[Mo.Species];
	const int32 N = Rng.RandRange(D->LitterMin, D->LitterMax);
	if (D->bLaysEggs)
	{
		FPTNest Nest; Nest.Species = Mo.Species; Nest.Mother = I; Nest.Group = Mo.Group; Nest.Eggs = N; Nest.DaysLeft = D->GestationDays; Nest.bAlive = true;
		Nest.Genes = MixGenes(Mo.Genes, Mo.SireGenes, Rng);
		Nest.Pos = D->Movement == EPTMovement::Amphibious ? BankPoint(Mo.Pos, 500.f) : FVector(Mo.Pos.X, Mo.Pos.Y, 0);
		Nest.Pos.Z = GroundZ(Nest.Pos.X, Nest.Pos.Y);
		Nests.Add(Nest);
		return;
	}
	const FPTGenes MoG = Mo.Genes, SiG = Mo.SireGenes;
	float Mix[4]; for (int32 t = 0; t < 4; ++t) Mix[t] = 0.5f * (Mo.TribeMix[t] + Mo.SireMix[t]);
	FVector P0 = Mo.Pos; if (D->bIsHuman && Tribes.IsValidIndex(Mo.Tribe) && GPTBirthDemoMom != I) { const int32 NH = SocHutCount(Mo.Tribe); if (NH > 0) { P0 = HutSpot(Mo.Tribe, Rng.RandRange(0, NH - 1)); P0.Z = GroundZ(P0.X, P0.Y); Mo.Pos = P0; Mo.Target = P0; SocLog(Mo.Tribe, TEXT("A baby is born in the hut. Mother and child are well.")); } UE_LOG(LogTemp, Log, TEXT("[PTBirth] natural birth tribe %d mom %d huts %d"), Mo.Tribe, I, NH); } /* S30: births happen inside a hut, off screen */
	const FVector P = P0; const int32 G = Mo.Group; const int8 Tr = Mo.Tribe; const int32 Sp = Mo.Species;
	for (int32 k = 0; k < N; ++k)
	{
		const int32 C = SpawnAgent(Sp, P + FVector(Rng.FRandRange(-150, 150), Rng.FRandRange(-150, 150), 0), G, 0.f, Tr, (uint8)Rng.RandRange(0, 3));
		FPTAgent& Ch = Agents[C];
		Ch.Mother = I; Ch.Genes = MixGenes(MoG, SiG, Rng);
		if (D->bIsHuman)
		{
			int32 Kinds = 0; for (int32 t = 0; t < 4; ++t) { Ch.TribeMix[t] = Mix[t]; if (Mix[t] > 0.2f) ++Kinds; }
			if (Kinds > 1) TotalHybrids++;
			if (Tribes.IsValidIndex(Tr)) Tribes[Tr].Births++;
		}
		Ch.Hunger = 10.f; Ch.Thirst = 10.f;
		TotalBirths++;
	}
}

void UPTEcosystemSubsystem::HatchNests(float Days)
{
	for (FPTNest& N : Nests)
	{
		if (!N.bAlive) continue;
		N.DaysLeft -= Days;
		if (N.DaysLeft > 0.f) continue;
		N.bAlive = false;
		const UPTSpeciesData* D = Species[N.Species];
		const int32 Live = FMath::Max(0, FMath::RoundToInt(N.Eggs * D->HatchSurvival * Rng.FRandRange(0.6f, 1.4f)));
		for (int32 k = 0; k < Live; ++k)
		{
			FVector P = N.Pos + FVector(Rng.FRandRange(-200, 200), Rng.FRandRange(-200, 200), 0);
			if (D->Movement == EPTMovement::Air) P.Z += 1500.f;
			const int32 C = SpawnAgent(N.Species, P, N.Group, 0.f);
			Agents[C].Mother = (Agents.IsValidIndex(N.Mother) && Agents[N.Mother].bAlive) ? N.Mother : INDEX_NONE;
			Agents[C].Genes = N.Genes;
			TotalBirths++;
		}
	}
	Nests.RemoveAll([](const FPTNest& N) { return !N.bAlive; });
}

void UPTEcosystemSubsystem::TribeEvents()
{
	if (!Res || Tribes.Num() < 2) return;
	if (bAllowRitualKilling)
	{
		TArray<int32> TP; TP.Init(0, Tribes.Num());
		for (const FPTAgent& A : Agents) if (A.bAlive && TP.IsValidIndex(A.Tribe)) TP[A.Tribe]++;
		for (int32 t = 0; t < Tribes.Num(); ++t)
		{
			const bool bFamine = Res->GetAmount(Tribes[t].Tribe, EResourceType::Food) < TP[t];
			const bool bRitual = Time && Time->GetDayIndex() % 6 == 0;
			if (!(bFamine || bRitual) || Rng.FRand() > (bFamine ? 0.6f : 0.3f)) continue;
			for (int32 i = 0; i < Agents.Num(); ++i)
			{
				FPTAgent& C = Agents[i];
				if (!C.bAlive || !C.bCaptive || C.Tribe != t) continue;
				C.Pos = Tribes[t].Village; C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y);
				Tribes[t].Executions++;
				UE_LOG(LogPTEco, Log, TEXT("[Eco] %s %s a captive"), GTribeNames[t], bFamine ? TEXT("execute") : TEXT("sacrifice"));
				KillAgent(i, true);
				break;
			}
		}
	}
	const int32 a = Rng.RandRange(0, Tribes.Num() - 1);
	int32 b = Rng.RandRange(0, Tribes.Num() - 2); if (b >= a) ++b;
	FPTTribeState& TA = Tribes[a]; FPTTribeState& TB = Tribes[b];
	const bool bAllied = Allies.Contains((int64)FMath::Min(a, b) * 16 + FMath::Max(a, b)); // 16 Dec: sworn allies drift apart slowly and never raid each other
	TA.Relation[b] = FMath::Clamp(TA.Relation[b] + (bAllied ? FMath::Max(0.f, Rng.FRandRange(-4.f, 8.f)) : Rng.FRandRange(-12.f, 8.f)) - (a < 4 && Religion[a] == 2 ? 10.f : 0.f) + (a < 4 && Religion[a] == 0 ? 4.f : 0.f), -100.f, 100.f); // demo: dark faiths are warlike, good faiths peaceful
	if (GPTAllianceWed && TA.Relation[b] > 35.f && TB.Relation[a] > 20.f && Rng.FRand() < 0.2f && HumanSpecies != INDEX_NONE) // 16 Dec: a marriage between the tribes seals an alliance - a woman of b goes to live with a man of a
	{
		const float Mat = Species[HumanSpecies]->MaturityDays; int32 Bride = INDEX_NONE, Groom = INDEX_NONE;
		for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& G = Agents[i]; if (!G.bAlive || G.Species != HumanSpecies || G.bCaptive || Agents.IsValidIndex(G.Mate) || G.AgeDays < Mat || G.AgeDays > Mat * 2.2f || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
			if (G.Tribe == b && G.bFemale && G.Pregnant <= 0.f && Bride == INDEX_NONE && !BabyMothers.Contains(i)) Bride = i; else if (G.Tribe == a && !G.bFemale && Groom == INDEX_NONE && G.Role != 1) Groom = i; }
		if (Bride != INDEX_NONE && Groom != INDEX_NONE)
		{
			FPTAgent& Br = Agents[Bride]; Br.Tribe = a; Br.Group = Agents[Groom].Group; Br.Mate = Groom; Agents[Groom].Mate = Bride; Br.State = EPTCreatureState::Wander; Br.Target = TA.Village; Br.Mother = INDEX_NONE;
			TA.Relation[b] = FMath::Clamp(TA.Relation[b] + 25.f, -100.f, 100.f); TB.Relation[a] = FMath::Clamp(TB.Relation[a] + 25.f, -100.f, 100.f);
			SocStory(Bride, FString::Printf(TEXT("Left the %s to marry %s of the %s; the marriage sealed an alliance."), GTribeNames[b], *Soc[Groom].Name, GTribeNames[a])); SocStory(Groom, FString::Printf(TEXT("Took %s of the %s as his wife, binding the two tribes."), *Soc[Bride].Name, GTribeNames[b]));
			if (TSoc.IsValidIndex(a)) SocLogAt(a, FString::Printf(TEXT("Alliance! %s of the %s comes to marry %s. Our two tribes are bound by blood."), *Soc[Bride].Name, GTribeNames[b], *Soc[Groom].Name), Br.Pos, Bride);
			if (TSoc.IsValidIndex(b)) SocLogAt(b, FString::Printf(TEXT("Alliance! Our %s goes to the %s to marry %s. The tribes are now friends."), *Soc[Bride].Name, GTribeNames[a], *Soc[Groom].Name), Br.Pos, Bride);
			UE_LOG(LogPTEco, Log, TEXT("[Eco] alliance marriage %d (%s) -> %d (%s)"), Bride, GTribeNames[b], Groom, GTribeNames[a]); PTBlendCulture(TSoc, a, b, TEXT("marriage"), Rng); PTBlendCulture(TSoc, b, a, TEXT("marriage"), Rng);
			{ extern TMap<int32, int32> GPTPendingWed; GPTPendingWed.Add(Bride, Groom); } // the wedding is held at the groom's fire once she has walked there
			return;
		}
	}
	if (TA.Relation[b] > 10.f)
	{
		// trade: surplus food for wood / hides. S32: neighbours send traders who walk the goods over; far tribes still swap by runner (instant)
		if (GPTTradeWalk) { bool bBusy = false; for (const auto& P : Trips) if (P.Value.From == a || P.Value.From == b) bBusy = true; if (bBusy) return; if (StartTrade(a, b)) { TA.Relation[b] += 5.f; TB.Relation[a] += 5.f; return; } }
		const int32 F = Res->TransferResource(TA.Tribe, TB.Tribe, EResourceType::Food, 10);
		const int32 W = Res->TransferResource(TB.Tribe, TA.Tribe, EResourceType::Wood, 10);
		const int32 H = Res->TransferResource(TB.Tribe, TA.Tribe, EResourceType::Hides, 2);
		TA.Relation[b] += 5.f; TB.Relation[a] += 5.f;
		UE_LOG(LogPTEco, Log, TEXT("[Eco] trade %s<->%s food %d wood %d hides %d"), GTribeNames[a], GTribeNames[b], F, W, H);
		if (F + W + H > 0) { const FString Ln = FString::Printf(TEXT("Trade with the %s: %d food for %d wood and %d hides."), GTribeNames[b], F, W, H); const FString Lb = FString::Printf(TEXT("Trade with the %s: %d wood and %d hides for %d food."), GTribeNames[a], W, H, F);
			if (TSoc.IsValidIndex(a)) SocLogAt(a, Ln, TA.Village); if (TSoc.IsValidIndex(b)) SocLogAt(b, Lb, TB.Village); }
		return;
	}
	if (TA.Relation[b] < -15.f && !bAllied && Rng.FRand() < 0.6f)
	{
		int32 Sent = 0;
		for (int32 i = 0; i < Agents.Num() && Sent < 6; ++i)
		{
			FPTAgent& R = Agents[i];
			if (!R.bAlive || R.Tribe != a || R.Role != 1 || R.AgeDays < Species[R.Species]->MaturityDays) continue;
			R.State = EPTCreatureState::Raid; R.Target = TB.Village; R.StateTime = 0; R.TargetAgent = INDEX_NONE; ++Sent;
		}
		TA.RaidTarget = b; TB.Relation[a] -= 20.f;
		UE_LOG(LogPTEco, Log, TEXT("[Eco] RAID %s -> %s with %d warriors"), GTribeNames[a], GTribeNames[b], Sent); ++GPTRaidCount; if (Sent > 0) { int32 Lead = INDEX_NONE; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Tribe == a && Agents[i].State == EPTCreatureState::Raid) { Lead = i; break; }
			if (TSoc.IsValidIndex(a)) SocLogAt(a, FString::Printf(TEXT("A war band of %d sets out to raid the %s."), Sent, GTribeNames[b]), Agents.IsValidIndex(Lead) ? Agents[Lead].Pos : TA.Village, Lead);
			if (TSoc.IsValidIndex(b)) SocLogAt(b, FString::Printf(TEXT("Raiders from the %s come with spears (%d warriors)!"), GTribeNames[a], Sent), Agents.IsValidIndex(Lead) ? Agents[Lead].Pos : TB.Village, Lead); }
	}
}

static void PTBlendCulture(TArray<FPTTribeSoc>& TSoc, int32 To, int32 From, const TCHAR* Via, FRandomStream& Rng)
{
	if (!TSoc.IsValidIndex(To) || !TSoc.IsValidIndex(From) || To == From) return;
	static const TCHAR* Gifts[4][3] = {
		{ TEXT("heavy hide-stitching"), TEXT("mammoth-bone framing"), TEXT("ambush hunting lore") },
		{ TEXT("ochre painting"), TEXT("fine flint knapping"), TEXT("spear-throwing craft") },
		{ TEXT("turf-hearth building"), TEXT("mountain herb drying"), TEXT("cold-weather fur lining") },
		{ TEXT("forest snare-making"), TEXT("leaf-thatch weaving"), TEXT("jungle herbalism") }
	};
	FPTTribeSoc& D = TSoc[To]; const FPTTribeSoc& S = TSoc[From];
	const float Bonus = (S.Era > D.Era ? 14.f : 6.f);
	D.Knowledge += Bonus;
	D.Morale = FMath::Clamp(D.Morale + 2.f, 0.f, 100.f);
	D.Art += 1;
	const TCHAR* Gift = Gifts[FMath::Clamp(From, 0, 3)][Rng.RandRange(0, 2)];
	const FString Entry = FString::Printf(TEXT("Culture: through %s with the %s, our people borrow %s (+%.0f knowledge)."), Via, GTribeNames[From], Gift, Bonus);
	D.Chronicle.Add(Entry); if (D.Chronicle.Num() > 40) D.Chronicle.RemoveAt(0);
	UE_LOG(LogPTEco, Log, TEXT("[PTCulture] %s borrowed %s from %s via %s (+%.0f knowledge)"), GTribeNames[To], Gift, GTribeNames[From], Via, Bonus);
}
static FAutoConsoleVariableRef CVPTTradeWalk(TEXT("pt.trade.walk"), GPTTradeWalk, TEXT("S32: traders walk between neighbouring camps (0 = instant swap)"));
bool UPTEcosystemSubsystem::StartTrade(int32 a, int32 b)
{
	if (!Res || !Tribes.IsValidIndex(a) || !Tribes.IsValidIndex(b) || FVector::Dist2D(Tribes[a].Village, Tribes[b].Village) > 220000.f) return false;
	TArray<int32> Pick;
	for (int32 i = 0; i < Agents.Num() && Pick.Num() < 2; ++i)
	{
		const FPTAgent& R = Agents[i];
		if (!R.bAlive || R.Tribe != a || R.bCaptive || R.Pregnant > 0.f || Trips.Contains(i) || R.State == EPTCreatureState::Raid || R.State == EPTCreatureState::Flee) continue;
		const UPTSpeciesData* D = Species[R.Species]; if (!D->bIsHuman || R.AgeDays < D->MaturityDays || R.AgeDays > R.LifeDays * 0.75f) continue;
		if (FVector::Dist2D(R.Pos, Tribes[a].Village) > 6000.f) continue;
		Pick.Add(i);
	}
	if (!Pick.Num()) return false;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (int32 k = 0; k < Pick.Num(); ++k) { FPTTrip Tr; Tr.From = a; Tr.To = b; Tr.Slot = k; Tr.bLead = k == 0; Tr.T0 = Now; Trips.Add(Pick[k], Tr); FPTAgent& R = Agents[Pick[k]]; R.Carry = FMath::Max(R.Carry, 5); R.TargetAgent = INDEX_NONE; }
	const FString Who = Soc.IsValidIndex(Pick[0]) && Soc[Pick[0]].bInit ? Soc[Pick[0]].Name : FString(TEXT("A trader"));
	if (TSoc.IsValidIndex(a)) SocLogAt(a, FString::Printf(TEXT("%s sets out for the %s camp with food to trade."), *Who, GTribeNames[b]), Agents[Pick[0]].Pos, Pick[0]);
	if (TSoc.IsValidIndex(b)) SocLogAt(b, FString::Printf(TEXT("Traders from the %s are on their way to us."), GTribeNames[a]), Agents[Pick[0]].Pos, Pick[0]);
	UE_LOG(LogPTEco, Log, TEXT("[Eco] trade trip %s -> %s with %d traders (lead %d)"), GTribeNames[a], GTribeNames[b], Pick.Num(), Pick[0]);
	return true;
}
void UPTEcosystemSubsystem::ThinkTrip(int32 I)
{
	FPTTrip& Tr = Trips[I]; FPTAgent& A = Agents[I];
	if (!Res || !Tribes.IsValidIndex(Tr.From) || !Tribes.IsValidIndex(Tr.To)) { Trips.Remove(I); return; }
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const FVector Side = FVector(0.f, Tr.Slot ? 160.f : -160.f, 0.f);
	A.State = EPTCreatureState::Wander; A.TargetAgent = INDEX_NONE;
	if (Tr.Phase == 0) // walking there with the goods
	{
		const FVector Dst = Tribes[Tr.To].Village + (Tribes[Tr.From].Village - Tribes[Tr.To].Village).GetSafeNormal2D() * 900.f + Side;
		A.Target = Dst; A.Carry = FMath::Max(A.Carry, 5);
		if (Tr.bSlave && FVector::Dist2D(A.Pos, Dst) < 450.f)
		{ // S32 slave trade: the captive is handed over at the buyer's camp and stays there
			A.Tribe = Tr.To; A.Carry = 0; A.Target = Tribes[Tr.To].Village; CaptiveFrom.FindOrAdd(I);
			Res->TransferResource(Tribes[Tr.To].Tribe, Tribes[Tr.From].Tribe, EResourceType::Food, 20); Res->TransferResource(Tribes[Tr.To].Tribe, Tribes[Tr.From].Tribe, EResourceType::Hides, 3);
			const FString Who = Soc.IsValidIndex(I) && Soc[I].bInit ? Soc[I].Name : FString(TEXT("a captive"));
			if (TSoc.IsValidIndex(Tr.To)) SocLogAt(Tr.To, FString::Printf(TEXT("We buy %s from the %s for 20 food and 3 hides."), *Who, GTribeNames[Tr.From]), A.Pos, I);
			if (TSoc.IsValidIndex(Tr.From)) SocLogAt(Tr.From, FString::Printf(TEXT("%s is sold to the %s."), *Who, GTribeNames[Tr.To]), A.Pos, I);
			Trips.Remove(I); return;
		}
		if (FVector::Dist2D(A.Pos, Dst) < 450.f)
		{
			Tr.Phase = 1; Tr.T0 = Now;
			if (Tr.bLead && Tr.OfferK >= 0) // 16 Dec: the deal struck on the trade screen
			{
				const int32 G1 = Res->TransferResource(Tribes[Tr.From].Tribe, Tribes[Tr.To].Tribe, (EResourceType)Tr.OfferK, Tr.OfferN); const int32 G2 = Res->TransferResource(Tribes[Tr.To].Tribe, Tribes[Tr.From].Tribe, (EResourceType)Tr.AskK, Tr.AskN);
				const UEnum* En = StaticEnum<EResourceType>(); const FString N1 = En ? En->GetDisplayNameTextByValue(Tr.OfferK).ToString().ToLower() : FString(TEXT("goods")), N2 = En ? En->GetDisplayNameTextByValue(Tr.AskK).ToString().ToLower() : FString(TEXT("goods"));
				Tr.Wood = 0; Tr.Hides = 0; Tr.Food = G2; Tr.OfferN = G1;
				if (TSoc.IsValidIndex(Tr.From)) SocLogAt(Tr.From, FString::Printf(TEXT("Our traders reach the %s and hand over %d %s for %d %s."), GTribeNames[Tr.To], G1, *N1, G2, *N2), A.Pos, I);
				if (TSoc.IsValidIndex(Tr.To)) SocLogAt(Tr.To, FString::Printf(TEXT("Traders from the %s arrive: %d %s for %d %s."), GTribeNames[Tr.From], G1, *N1, G2, *N2), A.Pos, I);
				UE_LOG(LogPTEco, Log, TEXT("[Eco] deal: %s -> %s gave %d %s got %d %s"), GTribeNames[Tr.From], GTribeNames[Tr.To], G1, *N1, G2, *N2); PTBlendCulture(TSoc, Tr.From, Tr.To, TEXT("trade"), Rng); PTBlendCulture(TSoc, Tr.To, Tr.From, TEXT("trade"), Rng);
			}
			else if (Tr.bLead)
			{
				Tr.Food = Res->TransferResource(Tribes[Tr.From].Tribe, Tribes[Tr.To].Tribe, EResourceType::Food, 10);
				Tr.Wood = Res->TransferResource(Tribes[Tr.To].Tribe, Tribes[Tr.From].Tribe, EResourceType::Wood, 10);
				Tr.Hides = Res->TransferResource(Tribes[Tr.To].Tribe, Tribes[Tr.From].Tribe, EResourceType::Hides, 2);
				if (TSoc.IsValidIndex(Tr.To)) SocLogAt(Tr.To, FString::Printf(TEXT("Traders from the %s arrive: %d food for %d wood and %d hides."), GTribeNames[Tr.From], Tr.Food, Tr.Wood, Tr.Hides), A.Pos, I);
				UE_LOG(LogPTEco, Log, TEXT("[Eco] traders of %s arrived at %s: food %d wood %d hides %d"), GTribeNames[Tr.From], GTribeNames[Tr.To], Tr.Food, Tr.Wood, Tr.Hides); PTBlendCulture(TSoc, Tr.From, Tr.To, TEXT("trade"), Rng); PTBlendCulture(TSoc, Tr.To, Tr.From, TEXT("trade"), Rng);
			}
		}
	}
	else if (Tr.Phase == 1) // a while at the other camp
	{
		A.Target = A.Pos; A.Speed = 0.f; A.Carry = 0;
		if (Now - Tr.T0 > 30.0) { Tr.Phase = 2; A.Carry = 5; }
	}
	else // home with what they got
	{
		const FVector Dst = Tribes[Tr.From].Village + Side;
		A.Target = Dst; A.Carry = FMath::Max(A.Carry, 5);
		if (FVector::Dist2D(A.Pos, Dst) < 700.f)
		{
			A.Carry = 0; const bool bLead = Tr.bLead; const int32 From = Tr.From, To = Tr.To, W = Tr.Wood, H = Tr.Hides;
			Trips.Remove(I);
			if (bLead && TSoc.IsValidIndex(From) && (W || H)) SocLogAt(From, FString::Printf(TEXT("Our traders are back from the %s with %d wood and %d hides."), GTribeNames[To], W, H), A.Pos, I); else if (bLead && TSoc.IsValidIndex(From)) SocLogAt(From, FString::Printf(TEXT("Our traders are home again from the %s."), GTribeNames[To]), A.Pos, I);
		}
	}
}void UPTEcosystemSubsystem::TestTakeCaptives(int32 From, int32 To, int32 N)
{
	if (!Tribes.IsValidIndex(From) || !Tribes.IsValidIndex(To) || HumanSpecies == INDEX_NONE) return;
	for (int32 i = 0; i < Agents.Num() && N > 0; ++i)
	{
		FPTAgent& C = Agents[i]; if (C.Tribe != From || C.bCaptive || !IsEligibleAdultForCapture(i)) continue;
		C.Tribe = To; C.bCaptive = true; C.Mate = INDEX_NONE; C.State = EPTCreatureState::Wander; C.Pos = Tribes[To].Village + FVector(300.f + N * 80.f, 300.f, 0.f); C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y); C.Target = C.Pos; C.Fear = 100.f; CaptiveFrom.Add(i, From); --N;
		UE_LOG(LogPTEco, Log, TEXT("[Eco] test captive %d %s -> %s"), i, GTribeNames[From], GTribeNames[To]);
	}
}
static int32 GPTCaptiveLife = 1; static FAutoConsoleVariableRef CVPTCaptiveLife(TEXT("pt.captive.life"), GPTCaptiveLife, TEXT("S32: captives escape, are adopted, freed or sold"));
void UPTEcosystemSubsystem::CaptiveDay()
{
	if (!GPTCaptiveLife || !Res) return;
	auto Nm = [&](int32 i) { return Soc.IsValidIndex(i) && Soc[i].bInit ? Soc[i].Name : FString(TEXT("a captive")); };
	TArray<int32> Caps; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].bCaptive && !FamChild(i) && Agents[i].Species == HumanSpecies && !Trips.Contains(i)) Caps.Add(i);
	TMap<int32, int32> PerTribe; for (int32 i : Caps) PerTribe.FindOrAdd(Agents[i].Tribe)++;
	for (int32 i : Caps)
	{
		FPTAgent& C = Agents[i]; const int32 t = C.Tribe; if (!Tribes.IsValidIndex(t)) continue;
		const int32 Rl = Religion[FMath::Clamp(t, 0, 3)]; const int32* FromP = CaptiveFrom.Find(i); const int32 From = FromP ? *FromP : -1;
		const float r = Rng.FRand();
		if (Rl == 0 && r < 0.2f) // good faith: the captive is taken in as one of the tribe
		{
			C.bCaptive = false; C.Fear = 0.f; CaptiveFrom.Remove(i);
			SocLogAt(t, FString::Printf(TEXT("%s is no longer a captive: the tribe adopts her as one of its own."), *Nm(i)), C.Pos, i); SocStory(i, TEXT("Was adopted by the tribe that took her.")); if (Tribes.IsValidIndex(From)) PTBlendCulture(TSoc, t, From, TEXT("adoption"), Rng);
			continue;
		}
		if (Rl == 0 && r < 0.3f && Tribes.IsValidIndex(From)) // or set free to walk home
		{
			C.bCaptive = false; C.Tribe = From; C.State = EPTCreatureState::Wander; C.Target = Tribes[From].Village; C.Fear = 0.f; CaptiveFrom.Remove(i);
			SocLogAt(t, FString::Printf(TEXT("The tribe frees %s, who sets off home to the %s."), *Nm(i), GTribeNames[From]), C.Pos, i);
			if (TSoc.IsValidIndex(From)) SocLogAt(From, FString::Printf(TEXT("%s has been set free by the %s and is walking home!"), *Nm(i), GTribeNames[t]), C.Pos, i);
			Tribes[From].Relation[t] = FMath::Clamp(Tribes[From].Relation[t] + 15.f, -100.f, 100.f);
			continue;
		}
		const float EscapeP = Rl == 2 ? 0.12f : 0.08f; // harsh masters: more try to run
		if (r > 1.f - EscapeP && Tribes.IsValidIndex(From))
		{
			extern TMap<int32, int32> GPTCapGuard; const int32* Gd = GPTCapGuard.Find(t); const bool bGuard = Gd && Agents.IsValidIndex(*Gd) && Agents[*Gd].bAlive && FVector::DistSquared2D(Agents[*Gd].Pos, C.Pos) < 1500.f * 1500.f;
			const bool bCaught = Rng.FRand() < (bGuard ? 0.85f : 0.3f); // 16 Dec: a watchful guard catches most who run
			if (bCaught && bGuard) { SocLogAt(t, FString::Printf(TEXT("%s tries to slip away in the night, but %s, on guard, runs her down and drags her back."), *Nm(i), *Nm(*Gd)), C.Pos, i); SocStory(*Gd, TEXT("Caught a captive trying to escape.")); if (Soc.IsValidIndex(i)) Soc[i].Morale = FMath::Max(0.f, Soc[i].Morale - 15.f); continue; }
			if (bCaught) { SocLogAt(t, FString::Printf(TEXT("%s tries to slip away in the night but is caught and dragged back."), *Nm(i)), C.Pos, i); if (Soc.IsValidIndex(i)) Soc[i].Morale = FMath::Max(0.f, Soc[i].Morale - 15.f); continue; }
			C.bCaptive = false; C.Tribe = From; C.State = EPTCreatureState::Flee; C.Fear = 100.f; C.Target = Tribes[From].Village; CaptiveFrom.Remove(i);
			SocLogAt(t, FString::Printf(TEXT("%s has escaped! She runs for the %s camp."), *Nm(i), GTribeNames[From]), C.Pos, i);
			if (TSoc.IsValidIndex(From)) SocLogAt(From, FString::Printf(TEXT("%s escaped from the %s and is running home!"), *Nm(i), GTribeNames[t]), C.Pos, i);
			continue;
		}
		if (Rl != 0 && PerTribe.FindRef(t) >= 2 && r < 0.15f) // slave trade: sell to a neighbour whose faith allows it
		{
			int32 Buyer = -1; float BD = 1e18f;
			for (int32 b = 0; b < Tribes.Num() && b < 4; ++b) if (b != t && b != From && Religion[b] != 0 && Tribes[t].Relation[b] > -10.f) { const float D = FVector::DistSquared2D(Tribes[b].Village, Tribes[t].Village); if (D < BD && D < 220000.f * 220000.f) { BD = D; Buyer = b; } }
			if (Buyer >= 0)
			{
				FPTTrip Tr; Tr.From = t; Tr.To = Buyer; Tr.bSlave = true; Tr.bLead = true; Tr.T0 = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0; Trips.Add(i, Tr); PerTribe.FindOrAdd(t)--;
				SocLogAt(t, FString::Printf(TEXT("%s is led away to be sold to the %s."), *Nm(i), GTribeNames[Buyer]), C.Pos, i);
				if (TSoc.IsValidIndex(Buyer)) SocLogAt(Buyer, FString::Printf(TEXT("The %s are bringing a captive to sell to us."), GTribeNames[t]), C.Pos, i);
				continue;
			}
		}
	}
	// uprising: three or more captives under a dark faith rise together
	for (const auto& P : PerTribe) if (P.Value >= 3 && Tribes.IsValidIndex(P.Key) && Religion[FMath::Clamp(P.Key, 0, 3)] == 2 && Rng.FRand() < 0.25f)
	{
		int32 N = 0, Lead = INDEX_NONE;
		for (int32 i : Caps) if (Agents[i].bAlive && Agents[i].bCaptive && Agents[i].Tribe == P.Key) { const int32* F = CaptiveFrom.Find(i); if (F && Tribes.IsValidIndex(*F)) { FPTAgent& C = Agents[i]; C.bCaptive = false; C.Tribe = *F; C.State = EPTCreatureState::Flee; C.Fear = 100.f; C.Target = Tribes[*F].Village; CaptiveFrom.Remove(i); ++N; if (Lead == INDEX_NONE) Lead = i; } }
		if (N) SocLogAt(P.Key, FString::Printf(TEXT("The captives rise up! %d of them break free and flee into the dark."), N), Agents.IsValidIndex(Lead) ? Agents[Lead].Pos : Tribes[P.Key].Village, Lead);
	}
	UE_LOG(LogPTEco, Log, TEXT("[Eco] captive day: %d captives"), Caps.Num());
}void UPTEcosystemSubsystem::DbgPool()
{ // S32 fault finding: which species have bodies on screen, and are they visible
	if (Agents.IsValidIndex(GPTFollow)) { const FPTAgent& FA = Agents[GPTFollow]; bool bOk; const float Tg = TraceGround(FA.Pos.X, FA.Pos.Y, bOk); AActor* CA = CreaturePool.IsValidIndex(FA.Creature) ? CreaturePool[FA.Creature] : nullptr;
		USkeletalMeshComponent* SB = CA ? CA->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		UE_LOG(LogTemp, Log, TEXT("[PTPool] follow #%d %s pos %s groundZ %.0f trace %.0f(%d) cam %s creature %d actor %s hidden %d vis %d bounds %s"), GPTFollow, Species.IsValidIndex(FA.Species) ? *Species[FA.Species]->GetName() : TEXT("?"), *FA.Pos.ToCompactString(), GroundZ(FA.Pos.X, FA.Pos.Y), Tg, bOk ? 1 : 0, *CamPos.ToCompactString(), FA.Creature, CA ? *CA->GetActorLocation().ToCompactString() : TEXT("-"), CA ? (int32)CA->IsHidden() : -1, SB ? (int32)SB->IsVisible() : -1, SB ? *SB->Bounds.GetBox().ToString() : TEXT("-"));
				if (PersonPool.IsValidIndex(FA.Person) && PersonPool[FA.Person]) { APTPerson* Pp = PersonPool[FA.Person]; TArray<USkeletalMeshComponent*> Ms; Pp->GetComponents(Ms); int32 V = 0, Hd = 0; for (USkeletalMeshComponent* M : Ms) { if (M->IsVisible()) ++V; if (M->bHiddenInGame) ++Hd; }
					UE_LOG(LogTemp, Log, TEXT("[PTPool] person actor %s at %s hidden %d meshes %d visible %d hiddenInGame %d swim %d surf %.0f recently rendered %d"), *Pp->GetName(), *Pp->GetActorLocation().ToCompactString(), (int32)Pp->IsHidden(), Ms.Num(), V, Hd, (int32)SwimSurf.Contains(GPTFollow), SwimSurf.Contains(GPTFollow) ? SwimSurf[GPTFollow] : 0.f, (int32)Pp->WasRecentlyRendered(0.5f)); } }
	TMap<FString, FString> Info; TMap<FString, int32> Num, Vis;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& G = Agents[i]; if (!G.bAlive || !CreaturePool.IsValidIndex(G.Creature) || !CreaturePool[G.Creature]) continue;
		const FString Sp = Species[G.Species]->GetName(); Num.FindOrAdd(Sp)++;
		if (USkeletalMeshComponent* B = CreaturePool[G.Creature]->FindComponentByClass<USkeletalMeshComponent>())
		{
			if (B->IsVisible() && !CreaturePool[G.Creature]->IsHidden()) Vis.FindOrAdd(Sp)++;
			if (!Info.Contains(Sp)) Info.Add(Sp, FString::Printf(TEXT("mesh %s mat %s anim %s bounds %.0f lod %d"), *GetNameSafe(B->GetSkeletalMeshAsset()), *GetNameSafe(B->GetNumMaterials() ? B->GetMaterial(0) : nullptr), *GetNameSafe(B->AnimationData.AnimToPlay ? B->AnimationData.AnimToPlay.Get() : (B->GetSingleNodeInstance() ? B->GetSingleNodeInstance()->GetAnimationAsset() : nullptr)), B->Bounds.SphereRadius, B->GetPredictedLODLevel()));
		}
	}
	for (const auto& P : Num) UE_LOG(LogTemp, Log, TEXT("[PTPool] %s bodies %d visible %d %s"), *P.Key, P.Value, Vis.FindRef(P.Key), *Info.FindRef(P.Key));
}
static float GPTRaidCapture = 0.35f; static FAutoConsoleVariableRef CVRaidCap(TEXT("pt.raid.capture"), GPTRaidCapture, TEXT("chance a raid that reaches the camp drags a captive home"));
void UPTEcosystemSubsystem::WeatherNews()
{ // S32: the player's tribe hears when the weather or the season turns
	UWorld* W = GetWorld(); if (!W) return;
	const UPTWeatherSubsystem* Wx = W->GetSubsystem<UPTWeatherSubsystem>(); if (!Wx) return;
	const int32 Wn = (int32)Wx->GetWeather(); const int32 Sn = Time ? (int32)Time->GetSeason() : -1;
	const int32 t = FMath::Clamp(UITribe, 0, Tribes.Num() - 1); if (!Tribes.IsValidIndex(t)) return;
	if (LastNewsSeason != -1 && Sn != LastNewsSeason)
	{
		static const TCHAR* SN[] = { TEXT("Spring comes: new grass, young animals and the first berries."), TEXT("Summer: long hot days, the herds are fat and the river runs low."), TEXT("Autumn: the leaves turn and the nuts fall. Time to stockpile for the cold."), TEXT("Winter has come: plants die back, the cold bites, and furs are needed.") };
		SocLogAt(t, SN[FMath::Clamp(Sn, 0, 3)], Tribes[t].Village);
	}
	if (LastNewsWeather != -1 && Wn != LastNewsWeather)
	{
		const TCHAR* L = nullptr;
		switch ((EPTWeather)Wn)
		{
		case EPTWeather::Rain: L = TEXT("Rain sets in. Some of the camp stays in the huts."); break;
		case EPTWeather::Thunderstorm: L = TEXT("A thunderstorm rolls in: everyone runs for the huts!"); break;
		case EPTWeather::Fog: L = TEXT("Thick fog: predators are hard to see."); break;
		case EPTWeather::Snow: L = TEXT("Snow is falling."); break;
		case EPTWeather::Blizzard: L = TEXT("A blizzard! Everyone shelters in the huts."); break;
		case EPTWeather::Clear: if (LastNewsWeather == (int32)EPTWeather::Thunderstorm || LastNewsWeather == (int32)EPTWeather::Blizzard || LastNewsWeather == (int32)EPTWeather::Rain) L = TEXT("The sky clears and people come out to work again."); break;
		default: break;
		}
		if (L) SocLogAt(t, L, Tribes[t].Village);
	}
	LastNewsSeason = Sn; LastNewsWeather = Wn;
}void UPTEcosystemSubsystem::ThinkRaid(int32 I)
{
	FPTAgent& A = Agents[I];
	if (!Tribes.IsValidIndex(A.Tribe)) { A.State = EPTCreatureState::Wander; return; }
	FPTTribeState& Own = Tribes[A.Tribe];
	const int32 E = Own.RaidTarget;
	if (!Tribes.IsValidIndex(E)) { A.State = EPTCreatureState::Wander; A.Target = Own.Village; return; }
	FPTTribeState& Enemy = Tribes[E];
	if (Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive && A.StateTime < 240.f) return;
	const bool bThere = FVector::Dist2D(A.Pos, Enemy.Village) < 3500.f;
	if (!bThere && A.StateTime < 240.f) { A.Target = Enemy.Village; return; }
	int32 Foe = INDEX_NONE; float FD = 4000.f * 4000.f;
	if (A.StateTime < 240.f)
		ForNear(A.Pos, 4000.f, [&](int32 j, float D2) { const FPTAgent& O = Agents[j]; if (O.bAlive && O.Tribe == E && !O.bFemale && O.AgeDays > Species[O.Species]->MaturityDays && D2 < FD) { FD = D2; Foe = j; } });
	if (Foe != INDEX_NONE) { A.TargetAgent = Foe; return; }
	// loot, maybe take a captive, go home
	if (Res)
	{
		Res->TransferResource(Enemy.Tribe, Own.Tribe, EResourceType::Food, 15);
		Res->TransferResource(Enemy.Tribe, Own.Tribe, EResourceType::Hides, 3);
	}
	if (Enemy.HutsBurned < 7 && Rng.FRand() < 0.5f) { Enemy.HutsBurned++; RebuildHuts(); UE_LOG(LogPTEco, Log, TEXT("[Eco] %s raiders burn a %s hut"), GTribeNames[A.Tribe], GTribeNames[E]); }
	if (Rng.FRand() < GPTRaidCapture)
	{
		int32 Cap = INDEX_NONE;
		ForNear(A.Pos, 4000.f, [&](int32 j, float) { const FPTAgent& O = Agents[j]; if (Cap == INDEX_NONE && O.Tribe == E && !O.bCaptive && IsEligibleAdultForCapture(j)) Cap = j; });
		if (Cap != INDEX_NONE)
		{
			FPTAgent& C = Agents[Cap];
			if (Tribes.IsValidIndex(C.Tribe)) Tribes[C.Tribe].Danger.Add(C.Pos), Tribes[C.Tribe].DangerUntil.Add(DayCounter + 6.f);
			const int32 FromT = C.Tribe;
			C.Tribe = A.Tribe; C.Group = A.Group; C.bCaptive = true; C.Mate = INDEX_NONE; C.State = EPTCreatureState::Wander; C.Target = Own.Village; C.Fear = 100.f;
			TotalCaptives++; CaptiveFrom.Add(Cap, FromT); if (Soc.IsValidIndex(Cap)) { Soc[Cap].CaptiveStatus = EPTCaptiveStatus::Captive; Soc[Cap].OriginTribe = (int8)FromT; Soc[Cap].Obedience = 25.f; Soc[Cap].Unrest = 65.f; Soc[Cap].DaysCaptive = 0; Soc[Cap].AssignedLabor = EPTCaptiveLabor::Hauling; } if (TSoc.IsValidIndex(FromT) && A.Tribe >= 0 && A.Tribe < 4) TSoc[FromT].ActiveGrievance[A.Tribe]++;
			{ const FString Who = Soc.IsValidIndex(Cap) && Soc[Cap].bInit ? Soc[Cap].Name : FString(TEXT("A woman")); // S32: seen by both tribes
			  if (TSoc.IsValidIndex(A.Tribe)) SocLogAt(A.Tribe, FString::Printf(TEXT("Our raiders drag %s of the %s back to camp as a captive. She will be made to work."), *Who, FromT >= 0 && FromT < 4 ? GTribeNames[FromT] : TEXT("strangers")), C.Pos, Cap);
			  if (TSoc.IsValidIndex(FromT)) SocLogAt(FromT, FString::Printf(TEXT("The %s raiders have taken %s captive!"), GTribeNames[A.Tribe], *Who), C.Pos, Cap); }
			UE_LOG(LogPTEco, Log, TEXT("[Eco] captive taken %s -> %s"), GTribeNames[E], GTribeNames[A.Tribe]);
			if (A.Tribe >= 0 && A.Tribe < 4 && Religion[A.Tribe] == 2 && TSoc.IsValidIndex(A.Tribe) && TSoc[A.Tribe].Ritual == 0) // 16 Dec: a dark tribe feasts its victory before the altar
			{ const FVector Alt = S2AltarFire(A.Tribe, FVector(1e9f)); if (Alt.X < 1e8f) { S2StartRitual(A.Tribe, 2, Alt, 2.f, INDEX_NONE); SocLogAt(A.Tribe, TEXT("The raiders come home in triumph. Before the altar of blood the spoils are roasted, the trophies raised, and the drums beat until dawn."), Alt); } }
			// Hard rule: children are never taken, captured, enslaved, or targeted in raids.
		}
	}
	A.State = EPTCreatureState::Wander; A.Target = Own.Village + A.Offset; A.TargetAgent = INDEX_NONE;
}

static int32 GPTPrewarm = 1; static FAutoConsoleVariableRef CVPTPrewarm(TEXT("pt.prewarm"), GPTPrewarm, TEXT("S16: give every human a person actor up front (kept hidden when far) so camera jumps do not show late-loading hair"));
void UPTEcosystemSubsystem::UpdateVisuals()
{
	ArrowTick(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.03f); BirthDemoTick(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.03f); BattleTick(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.03f);
	if (!Visuals) return;
	GPTStepsThisFrame = 0;
	const float RR2 = RenderRadius * RenderRadius;
	const float SK2 = NearSkeletalRadius * NearSkeletalRadius;
	TArray<TArray<FTransform>> Per; Per.SetNum(Species.Num());
	for (APTCreature* C : CreaturePool) if (C && C->AgentIndex != INDEX_NONE && (!Agents.IsValidIndex(C->AgentIndex) || !Agents[C->AgentIndex].bAlive || FVector::DistSquared2D(Agents[C->AgentIndex].Pos, CamPos) > SK2 * 1.2f))
	{
		if (Agents.IsValidIndex(C->AgentIndex)) Agents[C->AgentIndex].Creature = INDEX_NONE;
		C->AgentIndex = INDEX_NONE; C->SetActorHiddenInGame(true);
	}
	const float PR2 = PersonRadius * PersonRadius;
	for (auto It = CorpsePersons.CreateIterator(); It; ++It)
	{ // corpses: kept until buried (carcass removed), eaten down, rotten or far from the camera
		APTPerson* Pp = It.Value(); const bool bValid = Carcasses.IsValidIndex(It.Key());
		const FPTCarcass* Cc = bValid ? &Carcasses[It.Key()] : nullptr;
		if (!Pp || !Cc || !Cc->bAlive || Cc->AgeHours > 72.f || FVector::DistSquared2D(Cc->Pos, CamPos) > PersonRadius * PersonRadius * 1.44f)
		{ UE_LOG(LogTemp, Log, TEXT("[PTAnim] corpse released: valid=%d alive=%d age=%.1f"), Cc ? 1 : 0, Cc ? (int32)Cc->bAlive : 0, Cc ? Cc->AgeHours : 0.f); if (Pp) { Pp->SetDead(false); Pp->AgentIndex = INDEX_NONE; Pp->SetActorHiddenInGame(true); } It.RemoveCurrent(); }
	}
	// S16: sticky person actors. A person far from the camera keeps its actor (hidden, look and grooms kept), so a camera jump
	// does not respawn/re-apply people (that left them bald for 2-5 s while grooms re-initialised). Only dead/invalid ones are freed;
	// when the pool is full the farthest hidden actor is recycled.
	for (APTPerson* Pp : PersonPool) if (Pp && Pp->AgentIndex >= 0)
	{
		if (!Agents.IsValidIndex(Pp->AgentIndex) || !Agents[Pp->AgentIndex].bAlive)
		{
			if (Agents.IsValidIndex(Pp->AgentIndex)) Agents[Pp->AgentIndex].Person = INDEX_NONE;
			Pp->AgentIndex = INDEX_NONE; Pp->SetActorHiddenInGame(true);
		}
		else if (FVector::DistSquared2D(Agents[Pp->AgentIndex].Pos, CamPos) > PR2 * 1.2f && !Pp->IsHidden() && !Scripted.Contains(Pp->AgentIndex)) Pp->SetActorHiddenInGame(true);
	}
	const EOutfitTier OTier = GPTForceTier >= 0 ? (EOutfitTier)GPTForceTier : (Time ? Time->GetOutfitTier() : EOutfitTier::Mild);
	TSet<int32> BundleMoms; if (GPTBundleOn) for (const TPair<int32, int32>& BP : GPTBabyHolder) BundleMoms.Add(BP.Value);
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive) continue;
		if (!Species.IsValidIndex(A.Species) || !Species[A.Species]) continue;
		const float D2 = FVector::DistSquared2D(A.Pos, CamPos);
		if (Species[A.Species]->bIsHuman && PeopleLooks && (D2 < PR2 || (GPTPrewarm && A.Person == INDEX_NONE && PersonPool.Num() < MaxPersonActors)) && Tribes.IsValidIndex(A.Tribe))
		{
			UPTSpeciesData* HD = Species[A.Species];
			const bool bChild = A.AgeDays < HD->MaturityDays;
			// children take their mother's look seed (face/skin/hair family resemblance)
			const uint32 LSeed = (bChild && Agents.IsValidIndex(A.Mother)) ? (uint32)A.Mother : (uint32)i;
			const FPTPersonLook* Look = PeopleLooks->Pick(Tribes[A.Tribe].Tribe, A.bFemale, LSeed * 2654435761u);
			if (Look)
			{
				if (A.Person == INDEX_NONE)
				{
					int32 Free = PersonPool.IndexOfByPredicate([](const APTPerson* P) { return P && P->AgentIndex == INDEX_NONE; });
					if (Free == INDEX_NONE && PersonPool.Num() >= MaxPersonActors)
					{ // pool full: recycle the farthest hidden one
						float Best = -1.f; for (int32 q = 0; q < PersonPool.Num(); ++q) { APTPerson* Q = PersonPool[q]; if (Q && Q->AgentIndex >= 0 && Q->IsHidden() && Agents.IsValidIndex(Q->AgentIndex)) { const float DQ = FVector::DistSquared2D(Agents[Q->AgentIndex].Pos, CamPos); if (DQ > Best) { Best = DQ; Free = q; } } }
						if (Free != INDEX_NONE) { Agents[PersonPool[Free]->AgentIndex].Person = INDEX_NONE; PersonPool[Free]->AgentIndex = INDEX_NONE; }
					}
					if (Free == INDEX_NONE && PersonPool.Num() < MaxPersonActors)
					{
						FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
						Free = PersonPool.Add(GetWorld()->SpawnActor<APTPerson>(APTPerson::StaticClass(), FTransform(A.Pos), SP));
					}
					if (Free != INDEX_NONE) { A.Person = Free; PersonPool[Free]->AgentIndex = i; PersonPool[Free]->bNoProps = false; PersonPool[Free]->SetAction(0); PersonPool[Free]->CurAction = -1; /* 17 Dec: a pooled body handed to someone else starts with empty hands; their own action is set below */ PersonPool[Free]->bBabyHint = bChild && A.AgeDays < HD->MaturityDays * 0.1f; PersonPool[Free]->Apply(*Look, OTier, LSeed * 7919u + (bChild ? 13u : 0u), bChild); }
				}
				if (A.Person != INDEX_NONE)
				{
					APTPerson* Pp = PersonPool[A.Person];
					if (Scripted.Contains(i)) continue; // demo croc scene animates this one
					const bool bBundled = GPTBundleOn && GPTBabyHolder.Contains(i); if (bBundled) { if (!Pp->IsHidden()) Pp->SetActorHiddenInGame(true); continue; } // demo birth pack: the baby rides as the bundle in her arms
					if (Pp->IsHidden() && !Pp->bDeadPose) Pp->SetActorHiddenInGame(false); // S16: sticky actor coming back into view
					Pp->bBabyHint = bChild && A.AgeDays < HD->MaturityDays * 0.1f; if (Pp->Tier != OTier) Pp->Apply(*Look, OTier, LSeed * 7919u + (bChild ? 13u : 0u), bChild);
					// Floresiensis are ~1 m tall; stature from genes; children smaller
					const float TribeScale = Tribes[A.Tribe].Tribe == ETribe::Floresiensis ? 1.0f /* stature already in A.Scale (genes x 0.62) -> ~1.06 m */ : Tribes[A.Tribe].Tribe == ETribe::Neanderthal ? 0.95f : Tribes[A.Tribe].Tribe == ETribe::Denisovan ? 1.0f : 1.f;
					{ FVector PP = A.Pos; bool bOkG = false; const float GZ = TraceGround(PP.X, PP.Y, bOkG); if (bOkG) { PP.Z = GZ; A.Pos.Z = GZ; } if (const float* ZO = GPTPoseZOff.Find(i)) PP.Z += *ZO;
						  else if (bOkG && GPTRaisedFloor && (A.State == EPTCreatureState::Rest || A.State == EPTCreatureState::Work) && FVector::DistSquared2D(A.Pos, Tribes[A.Tribe].Village) < 6000.f * 6000.f)
						  { // 16 Dec: people slept on the ground under stilt-hut floors: inside a stilt hut they rest and work on its 118 cm floor
							float SR = 280.f; const TArray<FTransform>& SX = PTStyleHutX(3, SR);
							for (const FTransform& X : SX) { const float Sc = (float)X.GetScale3D().X; if (FVector::DistSquared2D(X.GetLocation(), PP) < FMath::Square(SR * 0.8f)) { PP.Z = FMath::Max(PP.Z, (float)X.GetLocation().Z + 118.f * Sc); break; } }
						  } // S25: posed on a raised floor (stilt hut)
					  { // swimming: water deeper than about shoulder height -> float at the surface (breaststroke when moving, treading water when still)
						const float Ht = 175.f * FMath::Max(0.3f, Pp->GetActorScale3D().Z); float Surf = 0.f;
						const float Dp = (bOkG && !Posed.Contains(i) && A.bAlive) ? WaterDepthAt(PP, GZ, &Surf) : 0.f;
						const bool bWas = SwimSurf.Contains(i);
						if (Dp > Ht * (bWas ? 0.62f : 0.72f)) { SwimSurf.Add(i, Surf); if (!bWas) UE_LOG(LogTemp, Log, TEXT("[PTSwim] person %d swims depth %.0f surf %.0f"), i, Dp, Surf); const float s = Ht / 175.f; PP.Z = FMath::Max(GZ, Surf - (A.Speed > 25.f ? GPTSwimZMove : GPTSwimZStill) * s); }
						else if (bWas) { SwimSurf.Remove(i); Pp->UpdateProps(Pp->CurAction); } // out of deep water: tools and loads back
						if (SwimSurf.Contains(i) && GPTSwimDbg && Pp->Body) { static double LastSw = 0.0; const double Nw = FPlatformTime::Seconds(); if (Nw - LastSw > 1.0) { LastSw = Nw; const float Sf = SwimSurf[i]; UE_LOG(LogTemp, Log, TEXT("[PTSwimDbg] %d spd %.0f act %d feetZ-surf %.0f head %.0f pelvis %.0f spine3 %.0f"), i, A.Speed, Pp->CurAction, PP.Z - Sf, (float)Pp->Body->GetSocketLocation(TEXT("head")).Z - Sf, (float)Pp->Body->GetSocketLocation(TEXT("pelvis")).Z - Sf, (float)Pp->Body->GetSocketLocation(TEXT("spine_03")).Z - Sf); } }
						if (SwimSurf.Contains(i)) { Pp->Tool->SetVisibility(false); Pp->Tool2->SetVisibility(false); } // 16 Dec: a swimmer carries nothing in sight (the shoulder basket floated over her head)
					  }
					   { extern TMap<int32, float> GPTDSLift; if (const float* DL = GPTDSLift.Find(i)) PP.Z += *DL; } // 19 Dec: the bound captive kneels on the dark altar slab
					  const bool bJump = FVector::DistSquared(Pp->GetActorLocation(), PP) > 150.f * 150.f; Pp->SetActorLocationAndRotation(PP, FRotator(0, A.Yaw - 90.f, 0), false, nullptr, bJump ? ETeleportType::ResetPhysics : ETeleportType::None); if (bJump) Pp->ResetHairSim();
					  if (const int32* MomI = GPTBabyHolder.Find(i)) if (Agents.IsValidIndex(*MomI) && Agents[*MomI].Person != INDEX_NONE && PersonPool.IsValidIndex(Agents[*MomI].Person)) if (APTPerson* Mo = PersonPool[Agents[*MomI].Person]) if (Mo->Body) // S31: held baby - in front of the mother's chest, facing the same way
					  { const float MS = Mo->GetActorScale3D().X; const FVector F = FRotator(0, Agents[*MomI].Yaw, 0).Vector(); // demo: the baby sits on her forearms, chest to chest, facing her
						  const FVector Ch = Mo->Body->GetSocketLocation(TEXT("spine_03")); const FVector Seat = (Mo->Body->GetSocketLocation(TEXT("hand_l")) + Mo->Body->GetSocketLocation(TEXT("hand_r"))) * 0.5f;
						  FVector BLc = GPTHoldMode ? FVector(Ch.X, Ch.Y, Ch.Z - GPTHoldSeat * MS) + F * GPTHoldFwd2 * MS : Ch + F * GPTHoldFwd * MS; (void)Seat; // demo: anchored at her chest, the baby's head just under her chin if (!GPTHoldMode) BLc.Z = Ch.Z - GPTHoldZ * MS;
						  Pp->SetActorLocationAndRotation(BLc, FRotator(0, Agents[*MomI].Yaw - 90.f + (GPTHoldMode ? GPTHoldYaw : 0.f), 0)); } }
					{
						// children: true proportions from the anim (big head, short limbs), not a uniformly shrunk adult
						const float* KO = bChild ? GPTPoseKidAge.Find(i) : nullptr; const float KF = bChild ? (KO ? *KO : FMath::Clamp(A.AgeDays / FMath::Max(1.f, HD->MaturityDays), 0.f, 1.f)) : 1.f; // S26: posed kid age
						float KS = Pp->SetKidShape(KF);
						if (bChild && KF > 0.5f && Tribes[A.Tribe].Tribe == ETribe::Floresiensis) KS = FMath::Max(KS, GPTFloKidMinScale); // S24: Floresiensis kids stay in proportion with their (already small) adults
						Pp->SetActorScale3D(FVector(TribeScale * A.Scale * (bChild ? KS / FMath::Lerp(0.3f, 1.f, KF) : 1.f)));
						Pp->SetElder(!bChild && FamElder(i)); const float VetWear = (!bChild && Soc.IsValidIndex(i) && (Soc[i].Disability > 0 || Soc[i].bVeteran)) ? 0.45f : 0.f; Pp->SetWear(FMath::Max(VetWear, GPTWearOn ? (0.15f + 0.65f * FMath::Frac((A.AgeDays + (float)(i % 37)) / GPTWearDays)) * (bChild ? 0.6f : 1.f) : 0.f)); // demo: clothes wear and get dirty, renewed every pt.wear.days // S28 aged look from 80% of lifespan
						Pp->SetCondition((A.bFemale && !bChild && A.Pregnant > 0.f && HD->GestationDays > 0.f) ? FMath::Clamp(1.f - A.Pregnant / HD->GestationDays, 0.f, 1.f) : 0.f, bChild ? 0 : A.LostLimbs); // demo: belly shows the term, a lost limb shows as a stump
					}
					int32 CbMode = 0, CbTgt = A.TargetAgent;
					if (GPTCombatOn && !bChild && !A.bFemale && (!(A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.8f) || GPTBattleMen.Contains(i)) && Agents.IsValidIndex(A.TargetAgent) && Agents[A.TargetAgent].bAlive
						&& (A.State == EPTCreatureState::Raid || A.State == EPTCreatureState::Attack || A.State == EPTCreatureState::Hunt || A.State == EPTCreatureState::Ambush))
					{ const bool bHumanT = Species[Agents[A.TargetAgent].Species]->bIsHuman; CbMode = (i % 3 == 0) ? 4 : bHumanT ? ((i % 3 == 1) ? 1 : ((i / 3) % 2 ? 2 : 3)) : 1; }
					if (const int32* CF = GPTCbForce.Find(i)) if (!bChild && !A.bFemale) { CbMode = *CF; if (const int32* CT = GPTCbForceTarget.Find(i)) CbTgt = *CT; }
					{ const int32 Ev = Pp->CombatTick(CbMode, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.03f, Posed.Contains(i) && !GPTCbForce.Contains(i) ? 0.f : A.Speed, i); if (Ev == 1 && Agents.IsValidIndex(CbTgt)) FireArrow(i, CbTgt); }
					{ extern int32 GPTPaintAllExt; Pp->SetWarPaint(!bChild && (A.State == EPTCreatureState::Raid || (GPTPaintAllExt && !A.bFemale) || (Soc.IsValidIndex(i) && Soc[i].Ritual && TSoc.IsValidIndex(A.Tribe) && TSoc[A.Tribe].Ritual == 6))); Pp->SetRank(bChild ? 0 : (GPTRankDemo && Posed.Contains(i) ? 1 + (i % 4) : RankOf(i))); } // 17 Dec: regalia; 16 Dec: war paint on raiders (and at the blood rite)
					Pp->SetSpeed(Posed.Contains(i) || SwimSurf.Contains(i) ? 0.f : ((A.bFemale && A.Pregnant > 0.f && HD->GestationDays > 0.f && 1.f - A.Pregnant / HD->GestationDays > 0.45f) ? FMath::Min(A.Speed, 72.f * A.Scale) : A.Speed) * 0.f + [&]{ const float* VS = GPTVisSpd.Find(i); const float Cap = (A.bFemale && A.Pregnant > 0.f && HD->GestationDays > 0.f && 1.f - A.Pregnant / HD->GestationDays > 0.45f) ? FMath::Min(A.Speed, 72.f * A.Scale) : A.Speed; return VS ? FMath::Min(*VS, FMath::Max(Cap, 0.f)) : Cap; }()); /* S32: same cap as the walk step; 16 Dec: real speed */ // swimmers: the stroke is the action layer over the still pose
					Pp->SetCrowdLOD(Scripted.Contains(i) || Posed.Contains(i) ? 0 : D2 > 4500.f * 4500.f ? 2 : D2 > 2000.f * 2000.f ? 1 : 0); // S30 perf
					if (Pp->LastHealth >= 0.f && A.Health < Pp->LastHealth - 2.f) { if (CbMode) Pp->CombatOneShot((i + (int32)A.Health) % 2 ? TEXT("HitReact_Front") : TEXT("Stagger")); else Pp->PlayHit((int32)(i + (int32)A.Health)); } Pp->LastHealth = A.Health;
					Pp->SetBundle(BundleMoms.Contains(i) && !CbMode);
					Pp->SetCarryKind(CarryVisual(i)); // the load on the shoulder: poles, grass, hides, stone, food, meat
					const int32 CurA = !CbMode ? (GPTBabyHolder.Contains(i) ? GPTHoldAct : (GPTPoseStand && Posed.Contains(i)) ? 0 : PersonAction(i)) : 0;
					if (!CbMode) { if (CurA != Pp->CurAction) Pp->SetAction(CurA, 1.f); } // S18: pt.pose.stand keeps posed people standing
					if (UPTPersonAnim* PA = Pp->Body ? Cast<UPTPersonAnim>(Pp->Body->GetAnimInstance()) : nullptr) { PA->MoveSpeed = Posed.Contains(i) ? 0.f : A.Speed; PA->CarryKind = Pp->CarryKind; }
					// Dec 19 + Milestone D: live facial emotions & talking driven by state, personality, fever/injury, mood, and friendships
					{
						const FPTSoc* SC = Soc.IsValidIndex(i) && Soc[i].bInit ? &Soc[i] : nullptr;
						const uint8 Tr = SC ? SC->Trait : 0;
						const bool bSick = SC && SC->Injury > 0;
						const bool bNearFriend = SC && Agents.IsValidIndex(SC->Friend) && Agents[SC->Friend].bAlive && FVector::DistSquared2D(A.Pos, Agents[SC->Friend].Pos) < 380.f * 380.f;
						uint8 Emo = 0; float EStr = 0.f, Tlk = 0.f;
						if (bSick || A.Wounds > 15.f || A.Health < 55.f || CurA == 24) { Emo = 5; EStr = 0.92f; } // Pain / Fever
						else if ((A.Fear > (Tr == 1 ? 0.65f : 0.35f)) || A.State == EPTCreatureState::Flee || A.bCaptive) { Emo = 3; EStr = 0.9f; } // Fear (Brave suppresses mild fear)
						else if (CbMode > 0 || A.State == EPTCreatureState::Attack || A.State == EPTCreatureState::Raid || A.State == EPTCreatureState::Hunt || CurA == 21 || CurA == 22 || CurA == 23) { Emo = 2; EStr = 0.85f; Tlk = (CbMode > 0 && ((i + (int32)GetWorld()->GetTimeSeconds()) % 4 == 0)) ? 0.55f : 0.f; } // Angry
						else if (CurA == 33 || A.Hunger > 75.f || A.Thirst > 75.f || A.Energy < 20.f || (SC && SC->MoodScore < 34.f)) { Emo = 4; EStr = 0.8f; } // Sad
						else if (CurA == 18 || CurA == 19 || CurA == 34 || CurA == 35 || CurA == 37) { Emo = 6; EStr = 0.85f; Tlk = (CurA == 34) ? 0.9f : (CurA == 18 || CurA == 19) ? 0.45f : 0.f; } // Awe / solemn ritual
						else if (CurA == 15 || CurA == 16 || CurA == 25 || CurA == 26 || CurA == 28 || CurA == 29 || CurA == 36 || CurA == 38 || bNearFriend || (SC && SC->MoodScore > 74.f) || (Tr == 2 && A.Health > 75.f) || (CurA == 14 && A.Health > 70.f) || (CurA == 12 && A.Health > 75.f && A.Hunger < 50.f)) { Emo = 1; EStr = (CurA == 15 || CurA == 16 || CurA == 38 || CurA == 26) ? 0.95f : 0.72f; } // Happy
						if (CurA == 14) Tlk = 1.0f; // Talk / storyteller
						else if (CurA == 29) Tlk = 0.8f; // Greet
						else if (bNearFriend && ((i + (int32)(GetWorld()->GetTimeSeconds() * 0.5f)) % 3 == 0)) Tlk = 0.55f; // Friendly chat
						else if (CurA == 12 && ((i + (int32)(GetWorld()->GetTimeSeconds() * 0.35f)) % 5 == 0)) Tlk = 0.35f; // Story-circle reaction
						Pp->SetFaceState(Emo, EStr, Tlk);
					}
					if (D2 < GPTSndNear * GPTSndNear && !Posed.Contains(i)) { const int32 Ev = Pp->SoundEvents(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.03f); // step 7: sounds on the pose: footfalls, axe, knapping, hammer
						if ((Ev & 1) && GPTStepsThisFrame < 8) { ++GPTStepsThisFrame; const bool bKid = A.AgeDays < HD->MaturityDays * 0.6f; S2Sound(*FString::Printf(TEXT("step_grass%d"), (int32)((i + GFrameCounter) % 3)), A.Pos, (A.Speed > 260.f ? 0.55f : 0.32f) * (bKid ? 0.6f : 1.f) * GPTStepVol); }
						if (Ev & 2) S2Sound(TEXT("chop"), A.Pos, 0.9f); if (Ev & 4) S2Sound(*FString::Printf(TEXT("knap%d"), (int32)(GFrameCounter % 3)), A.Pos, 0.7f); if (Ev & 8) S2Sound(*FString::Printf(TEXT("knap%d"), (int32)((GFrameCounter + i) % 3)), A.Pos, 0.4f); }
					continue;
				}
			}
		}
		if (D2 > RR2) continue;
		UPTSpeciesData* D = Species[A.Species];
		if (D->bMigratory && A.State == EPTCreatureState::Migrate && A.Pos.X >= Bounds.Max.X - 10.f) continue;
		if (D2 < SK2 && !D->SkeletalMesh.IsNull())
		{
			if (A.Creature == INDEX_NONE)
			{
				int32 Free = CreaturePool.IndexOfByPredicate([](const APTCreature* C) { return C && C->AgentIndex == INDEX_NONE; });
				if (Free == INDEX_NONE && CreaturePool.Num() < MaxSkeletalActors)
				{
					FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
					Free = CreaturePool.Add(GetWorld()->SpawnActor<APTCreature>(APTCreature::StaticClass(), FTransform(A.Pos), SP));
				}
				if (Free != INDEX_NONE) { A.Creature = Free; CreaturePool[Free]->bCalf = D->SpeciesId == FName(TEXT("Mammoth")) && A.AgeDays < D->MaturityDays * 0.5f; CreaturePool[Free]->Bind(D, i, A.bFemale); }
			}
			if (A.Creature != INDEX_NONE)
			{
				APTCreature* C = CreaturePool[A.Creature];
				FVector VisPos = A.Pos;
				FRotator VisRot(0.f, A.Yaw + D->MeshYawOffset, 0.f);
				if (D->Movement == EPTMovement::Ground && !C->IsCroc() && !SwimSurf.Contains(i) && A.State != EPTCreatureState::Dead)
				{ // exact terrain contact + smooth slope/riverbank alignment (no floating on banks or sinking into hills)
					FHitResult GH; FCollisionQueryParams GQ(SCENE_QUERY_STAT(PTAnimGround), false); GQ.AddIgnoredActor(C);
					if (GetWorld()->LineTraceSingleByChannel(GH, FVector(A.Pos.X, A.Pos.Y, A.Pos.Z + 300.f), FVector(A.Pos.X, A.Pos.Y, A.Pos.Z - 500.f), ECC_Visibility, GQ)
						&& (!GH.GetActor() || (!GH.GetActor()->IsA<APTCreature>() && !GH.GetActor()->IsA<APTPerson>())))
					{
						VisPos.Z = GH.ImpactPoint.Z;
						const FVector N = GH.ImpactNormal.GetSafeNormal();
						const FVector Fwd = FRotator(0.f, VisRot.Yaw, 0.f).Vector();
						const FVector Rgt = FVector(-Fwd.Y, Fwd.X, 0.f);
						const float PitchDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-FVector::DotProduct(N, Fwd), -0.8f, 0.8f))), -26.f, 26.f);
						const float RollDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(N, Rgt), -0.8f, 0.8f))), -18.f, 18.f);
						const FRotator TargetR(PitchDeg, VisRot.Yaw, RollDeg);
						VisRot = FMath::RInterpTo(C->GetActorRotation(), TargetR, FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.001f, 0.1f), 9.f);
						VisRot.Yaw = TargetR.Yaw;
					}
				}
				C->SetActorLocationAndRotation(VisPos, VisRot);
				C->SetActorScale3D(D->MeshScale * A.Scale * (A.bFemale ? D->FemaleScale : 1.f));
				if (C->bFemale != A.bFemale) C->Bind(D, i, A.bFemale);
				if (C->IsMammoth()) // demo: scanned mammoth - calf mesh for the young (real size 1 m newborn .. 1.9 m), adults at scan size (3.3 m), HitReact when wounded
				{
					const bool bCalf = A.AgeDays < D->MaturityDays * 0.5f; C->SetCalf(bCalf);
					const float Mat = FMath::Clamp(A.AgeDays / FMath::Max(1.f, D->MaturityDays * 0.5f), 0.f, 1.f);
					const float Sc = bCalf ? FMath::Lerp(1.f, 1.9f, Mat) : FMath::Clamp(A.Scale / FMath::Max(0.01f, AdultScale(A)), 0.7f, 1.f) * GPTMamAdultScale;
					C->SetActorLocationAndRotation(A.Pos, FRotator(0, A.Yaw + (C->bDAScan ? D->MeshYawOffset : GPTMamScanYaw), 0));
					C->SetActorScale3D(FVector(Sc));
					if (A.bAlive && C->LastHealth >= 0.f && A.Health < C->LastHealth - 0.5f && A.State != EPTCreatureState::Dead) C->PlayOneShot(TEXT("HitReact"));
					C->LastHealth = A.Health;
				}
				if (PTIsBlenderAnimal(D->SpeciesId) && D->BodySizeCm.Z < 40.f && D->Movement != EPTMovement::Air && A.Pos.Z < GroundZ(A.Pos.X, A.Pos.Y) + 60.f)
				{ // small ground animals (frog, vole, snake, squirrel) are only a few cm tall: sit them on the real terrain, not the coarse height grid
					bool bG = false; const float G = TraceGround(A.Pos.X, A.Pos.Y, bG);
					if (bG) { FVector P = C->GetActorLocation(); P.Z = FMath::Max(P.Z, G + 0.5f); C->SetActorLocation(P); }
				}
				if (PTIsBlenderAnimal(D->SpeciesId)) // Blender models are true adult (male) size: the young scale from it, females are smaller
					C->SetActorScale3D(FVector(FMath::Clamp(A.Scale / FMath::Max(0.01f, AdultScale(A)), 0.3f, 1.f) * (A.bFemale ? (D->SpeciesId == FName(TEXT("Aurochs")) ? 0.82f : D->SpeciesId == FName(TEXT("CaveLion")) || D->SpeciesId == FName(TEXT("Bear")) ? 0.8f : 0.88f) : 1.f)));
				if (C->IsCroc()) // animals: in the water the croc rides low (eyes, nostrils and the scute ridge show); on the bank it walks and basks
				{
					float RD = 1e9f; const FVector Rv = RiverPts.Num() ? NearestRiver(A.Pos, &RD) : A.Pos;
					bool bG = false; const float G = TraceGround(A.Pos.X, A.Pos.Y, bG);
					C->bCrocOnLand = RD > 1500.f || (bG && G > Rv.Z + 10.f); // the ground trace can stop on the water surface itself: only ground clearly above the water is the bank
					
					const float CS = FMath::Clamp(A.Scale / FMath::Max(0.01f, AdultScale(A)), 0.45f, 1.f); C->SetActorScale3D(D->MeshScale * CS); // the croc model is already a full-size 4.6 m Nile croc: the agent's scale only shrinks the young
					if (!C->bCrocOnLand && A.State != EPTCreatureState::Dead) { FVector P = A.Pos; P.Z = FMath::Max(bG ? G : -1e9f, Rv.Z - (A.Speed > 10.f ? GPTCrocSwimZ : GPTCrocLurkZ) * CS); C->SetActorLocation(P); }
				}
				float VisSpeed = A.Speed;
				if (!C->IsCroc() && D->Movement == EPTMovement::Ground && A.bAlive && A.State != EPTCreatureState::Dead)
				{ // swimming: a land animal in water deeper than its legs floats with the back and head out, paddling (walk cycle) even when drifting
					bool bG = false; const float G = TraceGround(A.Pos.X, A.Pos.Y, bG); float Surf = 0.f;
					const float H = FMath::Max(10.f, D->BodySizeCm.Z) * FMath::Clamp(A.Scale / FMath::Max(0.01f, AdultScale(A)), 0.3f, 1.f);
					const float Dp = bG ? WaterDepthAt(A.Pos, G, &Surf) : 0.f; const bool bWas = SwimSurf.Contains(i);
					if (Dp > H * (bWas ? 0.55f : 0.65f)) { SwimSurf.Add(i, Surf); if (!bWas) UE_LOG(LogTemp, Log, TEXT("[PTSwim] %s %d swims depth %.0f"), *D->SpeciesId.ToString(), i, Dp); FVector P = C->GetActorLocation(); P.Z = FMath::Max(G, Surf - H * 0.78f); C->SetActorLocation(P); VisSpeed = FMath::Max(A.Speed, 60.f); }
					else if (bWas) SwimSurf.Remove(i);
				}
				C->SetVisualState(A.State, VisSpeed);
				continue;
			}
		}
		if (!D->SkeletalMesh.IsNull()) continue;            // real-model species never fall back to blocks
		if (D->bPlaceholder && CVarPTPlaceholders.GetValueOnGameThread() == 0) continue;
		FTransform T;
		if (D->bPlaceholder)
		{
			FVector S = D->BodySizeCm / 100.f * A.Scale;
			if (A.State == EPTCreatureState::Rest && D->Movement != EPTMovement::Air) S.Z *= 0.55f;
			T = FTransform(FRotator(0, A.Yaw, 0), A.Pos + FVector(0, 0, S.Z * 50.f), S);
		}
		else T = FTransform(FRotator(0, A.Yaw + D->MeshYawOffset, 0), A.Pos, D->MeshScale * A.Scale);
		Per[A.Species].Add(T);
	}
	auto Push = [](UInstancedStaticMeshComponent* C, const TArray<FTransform>& T)
	{
		if (!C) return;
		if (C->GetInstanceCount() != T.Num()) { C->ClearInstances(); if (T.Num()) C->AddInstances(T, false, true); }
		else if (T.Num()) C->BatchUpdateInstancesTransforms(0, T, true, true, true);
	};
	for (int32 s = 0; s < Species.Num(); ++s) Push(SpeciesISM[s], Per[s]);
	TArray<FTransform> CT;
	for (const FPTCarcass& C : Carcasses)
		if (C.bAlive && !C.bUnderwater && CVarPTPlaceholders.GetValueOnGameThread() != 0 && FVector::DistSquared2D(C.Pos, CamPos) < RR2)
		{
			const FVector B = Species[C.Species]->BodySizeCm / 100.f;
			CT.Add(FTransform(FRotator(0, C.Yaw, 90), C.Pos + FVector(0, 0, B.Y * 40.f), FVector(B.X * (C.bDismembered ? 0.7f : 1.f), B.Z, B.Y * (1.f - 0.6f * C.RotStage())) * FMath::Clamp(0.4f + C.Meat / FMath::Max(1.f, Species[C.Species]->MeatAmount), 0.4f, 1.f)));
		}
	Push(CarcassISM, CT);
	TArray<FTransform> FT;
	for (const FPTFish& F : Fish)
		if (CVarPTPlaceholders.GetValueOnGameThread() != 0 && FVector::DistSquared2D(F.Pos, CamPos) < 30000.f * 30000.f) FT.Add(FTransform(F.Vel.Rotation(), F.Pos, FVector(0.35f, 0.08f, 0.1f)));
	Push(FishISM, FT);
	TArray<FTransform> NT;
	if (CVarPTPlaceholders.GetValueOnGameThread() != 0) for (const FPTNest& N : Nests) NT.Add(FTransform(FRotator::ZeroRotator, N.Pos, FVector(1.2f, 1.2f, 0.2f)));
	Push(NestISM, NT);
	UpdateInsects();
}

int32 UPTEcosystemSubsystem::GetPopulation(FName Id) const
{
	const int32 S = SpeciesIndex(Id); int32 N = 0;
	for (const FPTAgent& A : Agents) if (A.bAlive && A.Species == S) ++N;
	return N;
}

FString UPTEcosystemSubsystem::GetStatsString() const
{
	TArray<int32> Pop; Pop.Init(0, Species.Num()); int32 Preg = 0, Young = 0;
	TArray<int32> TP; TP.Init(0, 4);
	for (const FPTAgent& A : Agents) if (A.bAlive)
	{
		Pop[A.Species]++; if (A.Pregnant > 0.f) ++Preg; if (A.AgeDays < Species[A.Species]->MaturityDays) ++Young;
		if (A.Tribe >= 0 && A.Tribe < 4) TP[A.Tribe]++;
	}
	FString S;
	for (int32 i = 0; i < Species.Num(); ++i) S += FString::Printf(TEXT("%s=%d "), *Species[i]->SpeciesId.ToString(), Pop[i]);
	int32 Carc = 0; for (const FPTCarcass& C : Carcasses) if (C.bAlive) ++Carc;
	S += FString::Printf(TEXT("| fish=%d carcasses=%d nests=%d pregnant=%d young=%d births=%d deaths=%d kills=%d pairs=%d hybrids=%d captives=%d | tribes"), Fish.Num(), Carc, Nests.Num(), Preg, Young, TotalBirths, TotalDeaths, TotalKills, TotalPairs, TotalHybrids, TotalCaptives);
	for (int32 t = 0; t < Tribes.Num(); ++t) S += FString::Printf(TEXT(" %s=%d(food %d)"), GTribeNames[t], TP[t], Res ? Res->GetAmount(Tribes[t].Tribe, EResourceType::Food) : 0);
	return S;
}

bool UPTEcosystemSubsystem::ViewPoint(FVector Loc, float Distance, float Height, float YawDeg) { return ViewPointAt(Loc, Distance, Height, YawDeg, 80.f); }
void PTSetViewMinClear(float V) { GPTViewMinClear = V; }
bool UPTEcosystemSubsystem::ViewPointAt(FVector Loc, float Distance, float Height, float YawDeg, float LookZ)
{
	GPTVRLoc = Loc; GPTVRDist = Distance; GPTVRH = Height; GPTVRYaw = YawDeg; GPTVRLookZ = LookZ;
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	if (!PC) return false;
	const FVector Back = FRotator(0, YawDeg, 0).Vector();
	FVector CamLoc = Loc - Back * Distance;
	// real trace from high above (the height grid is coarse and can sit above/below the streamed landscape)
	bool bOkC = false, bOkL = false;
	const float GC = TraceGround(CamLoc.X, CamLoc.Y, bOkC), GL = TraceGround(Loc.X, Loc.Y, bOkL);
	if (bOkL) Loc.Z = GL;
	// far village not streamed yet: keep re-aiming for a few seconds until the ground traces succeed
	if (!bOkL || !bOkC) { if (GPTViewRetry <= 0) GPTViewRetry = 240; } else GPTViewRetry = 0;
	CamLoc.Z = FMath::Max((bOkC ? GC : GroundZ(CamLoc.X, CamLoc.Y)) + GPTViewMinClear, Loc.Z + Height);
	{ bool bOkT = false; const float GT = TraceGround(CamLoc.X, CamLoc.Y, bOkT); if (bOkT && CamLoc.Z < GT + 40.f) CamLoc.Z = GT + 40.f; } // never below the terrain
	if (RiverPts.Num()) { float RDc = 1e9f; const FVector Rc = NearestRiver(CamLoc, &RDc); if (RDc < 2500.f && CamLoc.Z < Rc.Z + 120.f) CamLoc.Z = Rc.Z + 120.f; } // animals: never under the river surface (the underwater fog hides everything)
	const FRotator Rot = (Loc + FVector(0, 0, LookZ) - CamLoc).Rotation();
	if (!ViewCam)
	{
		FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
		ViewCam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(Rot, CamLoc), SP);
		if (ViewCam) { UWorldPartitionStreamingSourceComponent* SC = NewObject<UWorldPartitionStreamingSourceComponent>(ViewCam, TEXT("PTStreamSrc")); SC->RegisterComponent(); SC->EnableStreamingSource(); UE_LOG(LogTemp, Log, TEXT("[PTView] view camera is a streaming source")); } // S16: cells load around the pose camera itself
	}
	ViewCam->SetActorLocationAndRotation(CamLoc, Rot);
	UE_LOG(LogTemp, Log, TEXT("[PTView] at %s cam %s ground ok %d/%d retry %d"), *Loc.ToCompactString(), *CamLoc.ToCompactString(), bOkL ? 1 : 0, bOkC ? 1 : 0, GPTViewRetry);
	// ACameraActor constrains to 16:9 by default: on ultrawide screens that letterboxes the menus, the HUD is drawn inside the
	// narrower view while the mouse is measured from the window edge, so menu clicks landed ~440 px off. Fill the whole window instead.
	if (ACameraActor* CA = Cast<ACameraActor>(ViewCam)) { CA->GetCameraComponent()->SetFieldOfView(60.f); CA->GetCameraComponent()->SetConstraintAspectRatio(false); }
	if (APawn* P = PC->GetPawn()) P->SetActorLocation(FVector(Loc.X, Loc.Y, P->GetActorLocation().Z));
	PC->SetViewTargetWithBlend(ViewCam, 0.f);
	CamPos = CamLoc;
	return true;
}

bool UPTEcosystemSubsystem::ViewSpecies(FName Id, float Distance, float Height, int32 Nth)
{
	const int32 S = SpeciesIndex(Id);
	if (S == INDEX_NONE) return false;
	// prefer the biggest local group so herds look like herds
	TArray<int32> L;
	for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == S) L.Add(i);
	if (!L.Num()) return false;
	const FPTAgent& A = Agents[L[FMath::Clamp(Nth, 0, L.Num() - 1)]];
	return ViewPoint(A.Pos, Distance, Height, A.Yaw + 150.f);
}

void UPTEcosystemSubsystem::ReleaseView()
{
	Posed.Reset();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (PC->GetPawn()) PC->SetViewTargetWithBlend(PC->GetPawn(), 0.f);
}

static UPTEcosystemSubsystem* EcoOf(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
static FAutoConsoleCommandWithWorldAndArgs GEcoStats(TEXT("pt.eco.stats"), TEXT("Log ecosystem populations"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (auto* E = EcoOf(W)) UE_LOG(LogPTEco, Log, TEXT("[Eco] %s"), *E->GetStatsString()); }));
static FAutoConsoleCommandWithWorldAndArgs GEcoView(TEXT("pt.eco.view"), TEXT("pt.eco.view <Species> [Distance] [Height] [Nth]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (auto* E = EcoOf(W)) if (A.Num())
			E->ViewSpecies(FName(*A[0]), A.Num() > 1 ? FCString::Atof(*A[1]) : 2500.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 300.f, A.Num() > 3 ? FCString::Atoi(*A[3]) : 0);
	}));
static FAutoConsoleCommandWithWorldAndArgs GEcoVillage(TEXT("pt.eco.village"), TEXT("pt.eco.village <TribeIndex 0-3> [Distance] [Height] [Yaw]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (auto* E = EcoOf(W)) E->ViewPoint(E->GetVillage(A.Num() ? FCString::Atoi(*A[0]) : 0), A.Num() > 1 ? FCString::Atof(*A[1]) : 4000.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 900.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f);
	}));
static FAutoConsoleVariableRef CVPTPoseSpread(TEXT("pt.eco.posespread"), GPTPoseSpread, TEXT("spacing multiplier for pt.eco.pose (2+ = side by side, no overlap)"));
bool UPTEcosystemSubsystem::PoseGroup(int32 Tribe, int32 Count, int32 Mode, float Yaw)
{
	if (!Tribes.IsValidIndex(Tribe)) return false;
	Posed.Reset();
	const int32 HS = SpeciesIndex("Human");
	if (HS == INDEX_NONE) return false;
	const UPTSpeciesData* HD = Species[HS];
	TArray<int32> Men, Women, Kids;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HS || A.Tribe != Tribe) continue;
		if (!GPTPoseLook.IsEmpty() && PeopleLooks)
		{
			const FPTPersonLook* LK = PeopleLooks->Pick(Tribes[A.Tribe].Tribe, A.bFemale, (uint32)i * 2654435761u);
			if (!LK || !(LK->Body.ToSoftObjectPath().GetAssetName().Contains(GPTPoseLook) || LK->Id.ToString().Contains(GPTPoseLook))) continue;
		}
		if (A.AgeDays < HD->MaturityDays) Kids.Add(i); else (A.bFemale ? Women : Men).Add(i);
	}
	TArray<int32> Pick;
	if (Mode == 3 && Count <= 1) { if (Men.Num()) Pick.Add(Men[0]); else if (Women.Num()) Pick.Add(Women[0]); else if (Kids.Num()) Pick.Add(Kids[0]); }
	else if (Mode >= 2) { if (Men.Num()) Pick.Add(Men[0]); if (Women.Num()) Pick.Add(Women[0]); if (Men.Num() > 1) Pick.Add(Men[1]); }
	else if (Mode == 1) { if (Men.Num()) Pick.Add(Men[0]); if (Women.Num()) Pick.Add(Women[0]); for (int32 k = 0; k < Kids.Num() && Pick.Num() < Count; ++k) Pick.Add(Kids[k]); }
	else { for (int32 k = 0; Pick.Num() < Count && (k < Men.Num() || k < Women.Num()); ++k) { if (k < Men.Num()) Pick.Add(Men[k]); if (k < Women.Num() && Pick.Num() < Count) Pick.Add(Women[k]); } }
	if (!Pick.Num()) { UE_LOG(LogTemp, Warning, TEXT("[PTPose] no match for filter '%s' in tribe %d"), *GPTPoseLook, Tribe); return false; }
	// an open spot away from the huts
	const FVector Dir = FRotator(0, Yaw, 0).Vector();
	FVector C = Tribes[Tribe].Village + Dir * GPTPoseDist; // S14: outside the wider hut ring C.Z = GroundZ(C.X, C.Y);
	// camera sits on the +Dir side (ViewPoint puts it at Loc - Back*Dist with Back = Yaw+180+ThreeQ)
	const float ThreeQ = 30.f;
	const float CamDist = (Mode == 3 ? 340.f : Mode == 2 ? 300.f : (Mode == 1 ? 430.f : 500.f)) * FMath::Max(1.f, 0.55f + 0.45f * GPTPoseSpread);
	const FVector CamGuess = C + FRotator(0, Yaw - ThreeQ, 0).Vector() * CamDist;
	for (int32 n = 0; n < Pick.Num(); ++n)
	{
		FPTAgent& A = Agents[Pick[n]];
		const float Ang = (n - (Pick.Num() - 1) * 0.5f) * 22.f;
		// loose cluster: ~70 cm apart side to side, staggered front/back, a little jitter so it doesn't look like a line-up
		const float Rad = (Mode >= 2 ? 62.f : 72.f) * GPTPoseSpread;
		const float Lat = (n - (Pick.Num() - 1) * 0.5f) * Rad;
		const float Depth = (GPTPoseSpread > 1.01f ? 0.f : ((n % 2) ? -55.f : 15.f) + FMath::RandRange(-15.f, 15.f) + FMath::Abs(Lat) * 0.25f);
		const FVector Off = FRotator(0, Yaw + 90.f, 0).Vector() * (Lat + FMath::RandRange(-10.f, 10.f)) - Dir * Depth;
		FVector P = C + Off; P.Z = GroundZ(P.X, P.Y);
		A.Pos = P; A.Target = P; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
		A.Yaw = (CamGuess - P).Rotation().Yaw + (GPTPoseFace != 0.f ? GPTPoseFace : FMath::RandRange(-25.f, 25.f)); // roughly toward the camera, not all square-on
		Posed.Add(Pick[n]);
	}
	{ bool bOkC = false; const float ZC = TraceGround(C.X, C.Y, bOkC); const FVector CC(C.X, C.Y, bOkC ? ZC : GroundZ(C.X, C.Y)); ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(8)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(8), FBox(CC - FVector(520.f, 520.f, 400.f), CC + FVector(520.f, 520.f, 600.f))); } // S27: posed group stands on cleared ground
	const float TS = (Tribe == 3) ? 0.58f : 1.f; GPTViewMinClear = (Tribe == 3) ? 60.f : 140.f; // Floresiensis ~1.1 m: camera closer and lower
	return ViewPointAt(C, CamDist * TS, (Mode == 3 ? 120.f : Mode == 2 ? 165.f : 160.f) * (Tribe == 3 ? 0.4f : 1.f), Yaw + 180.f - ThreeQ, (Mode == 3 ? 92.f : Mode == 2 ? 155.f : 110.f) * (Tribe == 3 ? 0.5f : 1.f));
}

static FAutoConsoleCommandWithWorldAndArgs GEcoTrack(TEXT("pt.eco.track"), TEXT("pt.eco.track <Species> [Dist=400] [Height=60] [Nth=0] [Tribe=1]: camera follows the Nth closest animal of a species to a camp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (auto* E = EcoOf(W)) if (A.Num()) { GPTFollowDist = A.Num() > 1 ? FCString::Atof(*A[1]) : 400.f; GPTFollowH = A.Num() > 2 ? FCString::Atof(*A[2]) : 60.f; GPTFollowLook = 0.f; GPTFollowStatic = false;
			GPTFollow = E->FindSpeciesNear(FName(*A[0]), A.Num() > 3 ? FCString::Atoi(*A[3]) : 0, A.Num() > 4 ? FCString::Atoi(*A[4]) : 1); UE_LOG(LogTemp, Log, TEXT("[PTFollow] track %s agent %d"), *A[0], GPTFollow); }
	}));
int32 UPTEcosystemSubsystem::FindSpeciesNear(FName Id, int32 Nth, int32 Tribe) const
{
	const int32 S = SpeciesIndex(Id); if (S == INDEX_NONE) return -1; const FVector V = Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector;
	TArray<TPair<float, int32>> L; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == S) L.Add(TPair<float, int32>(FVector::DistSquared2D(Agents[i].Pos, V), i));
	if (!L.Num()) return -1; L.Sort([](const TPair<float, int32>& X, const TPair<float, int32>& Y) { return X.Key < Y.Key; }); return L[FMath::Clamp(Nth, 0, L.Num() - 1)].Value;
}

double GPTAmbHoldUntil = 0.0; // S30 demo: ambient close-up - posed perching birds are not spooked for a few seconds
bool UPTEcosystemSubsystem::ViewAmbient(FName Id, float Dist, float H, float YawOff, int32 Count)
{
	const int32 S = SpeciesIndex(Id); if (S == INDEX_NONE || !GetWorld()) return false; const UPTSpeciesData* D = Species[S];
	const int32 T = Tribes.IsValidIndex(UITribe) ? UITribe : (Tribes.IsValidIndex(1) ? 1 : 0); if (!Tribes.IsValidIndex(T)) return false; const FVector V = Tribes[T].Village;
	FVector Spot = V + FVector(2600.f, 0.f, 0.f); int32 Carc = INDEX_NONE;
	if (Id == FName(TEXT("Heron"))) { const FVector R = NearestRiver(V); const FVector O = (R - V).GetSafeNormal2D(); Spot = R; for (float d = 0.f; d < 4000.f; d += 40.f) { const FVector P = R - O * d; bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk); if (bOk && G > R.Z + 4.f) { Spot = P + O * 60.f; break; } } }
	else { float BS = -1.f; for (int32 k = 0; k < 12; ++k) { const FVector Q = V + FRotator(0, k * 30.f, 0).Vector() * 2600.f; const float R = FMath::Min(FVector::Dist2D(NearestRiver(Q), Q), 5000.f); if (R > BS) { BS = R; Spot = Q; } } }
	{ bool bOk = false; const float G = TraceGround(Spot.X, Spot.Y, bOk); Spot.Z = bOk ? G : GroundZ(Spot.X, Spot.Y); }
	if (Id == FName(TEXT("Vulture")))
	{
		float BD = 3000.f * 3000.f; for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Tribe < 0 && Carcasses[c].Meat > 1.f) { const float d = FVector::DistSquared2D(Carcasses[c].Pos, Spot); if (d < BD) { BD = d; Carc = c; } }
		if (Carc == INDEX_NONE) { const int32 DS = SpeciesIndex("Deer"); FPTCarcass Cc; Cc.Pos = Spot; Cc.Yaw = 30.f; Cc.Species = DS != INDEX_NONE ? DS : 0; Cc.Meat = 60.f; Cc.AgeHours = 3.f; Cc.bAlive = true; Carc = Carcasses.Add(Cc); }
		Spot = Carcasses[Carc].Pos; Carcasses[Carc].AgeHours = FMath::Max(Carcasses[Carc].AgeHours, 2.f); Carcasses[Carc].Meat = FMath::Max(Carcasses[Carc].Meat, 30.f);
	}
	for (int32 i = 0; i < Agents.Num(); ++i) { FPTAgent& O = Agents[i]; if (!O.bAlive || !Species[O.Species]->bIsHuman) continue; } // (people stay where they are)
	TArray<TPair<float, int32>> L; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == S) L.Add(TPair<float, int32>(FVector::DistSquared2D(Agents[i].Pos, Spot), i));
	if (!L.Num()) return false; L.Sort([](const TPair<float, int32>& X, const TPair<float, int32>& Y) { return X.Key < Y.Key; });
	const int32 N = FMath::Clamp(Count, 1, L.Num());
	for (int32 k = 0; k < N; ++k) { FPTAgent& A = Agents[L[k].Value]; const float Ang = k * 2.4f; const float Rr = k == 0 ? 0.f : (Carc != INDEX_NONE ? 140.f : 90.f + 60.f * k);
		A.Pos = Spot + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * Rr; bool bOk = false; const float G = TraceGround(A.Pos.X, A.Pos.Y, bOk); A.Pos.Z = bOk ? G : GroundZ(A.Pos.X, A.Pos.Y);
		A.Target = A.Pos; A.Speed = 0.f; A.StateTime = 0.f; A.Energy = FMath::Max(A.Energy, 60.f); A.Fear = 0.f;
		if (Carc != INDEX_NONE) { A.State = EPTCreatureState::EatCarcass; A.TargetCarcass = Carc; A.Hunger = 80.f; A.Yaw = (Spot - A.Pos).Rotation().Yaw; } else A.State = EPTCreatureState::Rest; }
	GPTAmbHoldUntil = GetWorld()->GetTimeSeconds() + 25.0;
	GPTFollow = L[0].Value; GPTFollowDist = Dist; GPTFollowH = H; GPTFollowLook = 8.f; GPTFollowStatic = true;
	{ FPTAgent& A0 = Agents[L[0].Value]; A0.Yaw = YawOff - 90.f + (Tribes.IsValidIndex(T) ? (V - A0.Pos).Rotation().Yaw : 0.f); }
	UE_LOG(LogTemp, Log, TEXT("[PTAmb] %s x%d at %s carcass %d"), *Id.ToString(), N, *Spot.ToCompactString(), Carc);
	return true;
}
void UPTEcosystemSubsystem::ViewSpecies(FName Id, int32 N, float Dist, float H, float YawOff)
{
	const int32 S = SpeciesIndex(Id); if (S == INDEX_NONE) return;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& G = Agents[i]; if (!G.bAlive || G.Species != S || N-- > 0) continue;
		float RD = -1.f; FVector L = G.Pos; if (RiverPts.Num()) { const FVector Rv = NearestRiver(G.Pos, &RD); if (RD < 2500.f) L.Z = FMath::Max(L.Z, Rv.Z); } // never put the camera under the river surface
		UE_LOG(LogTemp, Log, TEXT("[PTAnimals] view %s #%d at %s state %d river %.0f waterZ %.0f female %d scale %.2f creature %d"), *Id.ToString(), i, *G.Pos.ToCompactString(), (int32)G.State, RD, L.Z, G.bFemale ? 1 : 0, G.Scale, G.Creature);
		if (CreaturePool.IsValidIndex(G.Creature)) if (USkeletalMeshComponent* B = CreaturePool[G.Creature]->FindComponentByClass<USkeletalMeshComponent>()) for (int32 m = 0; m < B->GetNumMaterials(); ++m) UE_LOG(LogTemp, Log, TEXT("[PTAnimals]   mat %d %s mesh %s lod %d"), m, *GetNameSafe(B->GetMaterial(m)), *GetNameSafe(B->GetSkeletalMeshAsset()), B->GetPredictedLODLevel());
		ViewPointAt(L, Dist, H, G.Yaw + YawOff, 30.f);
		GPTFollow = i; GPTFollowDist = Dist; GPTFollowH = H; GPTFollowLook = FMath::Max(30.f, H * 0.35f); GPTFollowStatic = false; // keep the camera on it while it moves
		return; }
}
static FAutoConsoleCommandWithWorldAndArgs GPTSwimTest(TEXT("pt.swim.test"), TEXT("pt.swim.test <Species|person> [dist=500] [h=200]: puts the first living one into deep river water, sends it downstream, camera follows"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || !A.Num()) return; E->SwimTest(FName(*A[0]), A.Num() > 1 ? FCString::Atof(*A[1]) : 500.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 200.f); }));
void UPTEcosystemSubsystem::SwimTest(FName Id, float Dist, float H)
{
	const bool bPerson = Id == FName(TEXT("person")); const int32 S = bPerson ? INDEX_NONE : SpeciesIndex(Id); if (!bPerson && S == INDEX_NONE) return;
	int32 Who = INDEX_NONE; for (int32 i = 0; i < Agents.Num() && Who == INDEX_NONE; ++i) { const FPTAgent& G = Agents[i]; if (!G.bAlive) continue; if (bPerson ? (Species[G.Species]->bIsHuman && G.AgeDays > Species[G.Species]->MaturityDays) : G.Species == S) Who = i; }
	if (Who == INDEX_NONE) return; FPTAgent& G = Agents[Who];
	int32 Best = INDEX_NONE; float BD = 1e18f;
	for (int32 r = 0; r + 2 < RiverPts.Num(); ++r) { bool bOk = false; const float Gz = TraceGround(RiverPts[r].X, RiverPts[r].Y, bOk); if (!bOk || RiverPts[r].Z - Gz < 260.f) continue; bool bOk2 = false; const float Gz2 = TraceGround(RiverPts[r + 2].X, RiverPts[r + 2].Y, bOk2); if (!bOk2 || RiverPts[r + 2].Z - Gz2 < 220.f) continue;
		const float D = FVector::DistSquared2D(RiverPts[r], G.Pos); if (D < BD) { BD = D; Best = r; } }
	if (Best == INDEX_NONE) { UE_LOG(LogTemp, Log, TEXT("[PTSwim] no deep water found")); return; }
	bool bOk = false; G.Pos = RiverPts[Best]; G.Pos.Z = TraceGround(G.Pos.X, G.Pos.Y, bOk); G.Target = RiverPts[Best + 2]; G.State = EPTCreatureState::Wander; G.StateTime = 0.f; G.Fear = 0.f;
	Orders.Remove(Who); UE_LOG(LogTemp, Log, TEXT("[PTSwim] test %s agent %d at river %d depth %.0f"), *Id.ToString(), Who, Best, RiverPts[Best].Z - G.Pos.Z);
	GPTFollow = Who; GPTFollowDist = Dist; GPTFollowH = H; GPTFollowLook = FMath::Max(30.f, H * 0.35f); GPTFollowStatic = false;
}static FAutoConsoleCommandWithWorldAndArgs GPTViewSp(TEXT("pt.view.sp"), TEXT("pt.view.sp <Species> [nth=0] [dist=700] [h=250] [yawoff=150]: camera on the nth living animal of that species, where it really is (nothing moved)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) if (A.Num())
		E->ViewSpecies(FName(*A[0]), A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, A.Num() > 2 ? FCString::Atof(*A[2]) : 700.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 250.f, A.Num() > 4 ? FCString::Atof(*A[4]) : 150.f); }));
static FAutoConsoleCommandWithWorldAndArgs GPTViewAmb(TEXT("pt.view.amb"), TEXT("pt.view.amb <Songbird|Heron|Vulture|Hare|...> [dist=260] [h=35] [yawoff=0] [count=3]: demo close-up - brings the nearest few to open ground near the camp (heron at the river, vultures on a carcass) and frames them"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) if (A.Num()) E->ViewAmbient(FName(*A[0]), A.Num() > 1 ? FCString::Atof(*A[1]) : 260.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 35.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f, A.Num() > 4 ? FCString::Atoi(*A[4]) : 3); }));
static FAutoConsoleCommandWithWorldAndArgs GEcoFollow(TEXT("pt.eco.follow"), TEXT("pt.eco.follow <Tribe 0-3 | -1 stop> [Dist]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (auto* E = EcoOf(W)) { const int32 T = A.Num() ? FCString::Atoi(*A[0]) : -1; GPTFollowDist = A.Num() > 1 ? FCString::Atof(*A[1]) : 380.f; GPTFollowStatic = A.Num() > 2 && FCString::Atoi(*A[2]) != 0; GPTWalkerSex = A.Num() > 3 ? FCString::Atoi(*A[3]) : -1; GPTFollowH = 10.f; GPTFollowLook = 75.f; GPTFollow = T < 0 ? -1 : E->FindWalker(T); if (T < 0) E->ReleaseView(); UE_LOG(LogTemp, Log, TEXT("[PTFollow] agent %d"), GPTFollow); }
	}));
int32 UPTEcosystemSubsystem::FindWalker(int32 Tribe) const
{
	const int32 HS = SpeciesIndex("Human"); int32 Best = -1; float BestS = 0.f;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HS || A.Tribe != Tribe || Posed.Contains(i) || A.AgeDays < Species[HS]->MaturityDays) continue;
		if (GPTWalkerSex >= 0 && (int32)A.bFemale != GPTWalkerSex) continue;
		const float S = (A.Speed > 40.f && A.Speed < 260.f) ? 1000.f - FMath::Abs(A.Speed - 150.f) : 0.f;
		if (Best < 0 || S > BestS) { Best = i; BestS = S; }
	}
	return Best;
}
static FAutoConsoleCommandWithWorldAndArgs GEcoPose(TEXT("pt.eco.pose"), TEXT("pt.eco.pose <Tribe 0-3> [Count] [Mode 0 adults|1 family] [Yaw]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		GPTPoseLook = A.Num() > 4 ? A[4] : FString();
		if (auto* E = EcoOf(W)) E->PoseGroup(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 6, A.Num() > 2 ? FCString::Atoi(*A[2]) : 0, A.Num() > 3 ? FCString::Atof(*A[3]) : 200.f);
	}));

static FAutoConsoleCommandWithWorldAndArgs GEcoKill(TEXT("pt.eco.kill"), TEXT("View the latest kill site"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (auto* E = EcoOf(W)) E->ViewPoint(E->GetLatestKill(), A.Num() > 0 ? FCString::Atof(*A[0]) : 2500.f, A.Num() > 1 ? FCString::Atof(*A[1]) : 500.f, 40.f);
	}));
static FAutoConsoleCommandWithWorldAndArgs GPoseFace(TEXT("pt.eco.poseface"), TEXT("pt.eco.poseface <deg>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld*) { GPTPoseFace = A.Num() ? FCString::Atof(*A[0]) : 0.f; }));
static FAutoConsoleCommandWithWorldAndArgs GOutfitTier(TEXT("pt.outfit"), TEXT("pt.outfit <0 hot|1 mild|2 cold|-1 auto>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld*) { GPTForceTier = A.Num() ? FCString::Atoi(*A[0]) : -1; }));
static FAutoConsoleCommandWithWorldAndArgs GEcoRelease(TEXT("pt.eco.release"), TEXT("Back to the RTS camera"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (auto* E = EcoOf(W)) E->ReleaseView(); }));

int32 GPTHutFallbacks = 0; // S16: huts placed without a ground hit (cell not loaded yet) -> retrace later
void UPTEcosystemSubsystem::UpdateInsects()
{
	{
		// world-partition cells (and their landscape collision) stream in later than RebuildHuts runs: whenever a village's ground becomes traceable, re-place huts/props on it
		static double GNext = 0.0; static int32 GOkMask = 0; const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= GNext)
		{
			GNext = Now + 0.3; int32 Mask = 0;
			for (int32 t = 0; t < Tribes.Num() && t < 30; ++t) { bool bOk = false; TraceGround(Tribes[t].Village.X + 150.f, Tribes[t].Village.Y - 250.f, bOk); if (bOk) Mask |= (1 << t); }
			static int32 GRetrace = 0; if (GPTHutFallbacks > 0 && !(Mask & ~GOkMask) && GRetrace++ < 12) { UE_LOG(LogTemp, Log, TEXT("[PTProps] %d huts had no ground hit, re-placing"), GPTHutFallbacks); RebuildHuts(); }
			if (Mask & ~GOkMask) { GOkMask |= Mask; UE_LOG(LogTemp, Log, TEXT("[PTProps] ground ready mask %d, re-placing huts/props"), GOkMask); RebuildHuts(); }
		}
	}
	// Cheap ambient insects: positions are a pure function of time around the camera (no simulation state).
	static const TCHAR* Kinds[5] = { TEXT("Butterfly"), TEXT("Dragonfly"), TEXT("Bee"), TEXT("Firefly"), TEXT("Fly") };
	if (InsectISM.Num() == 0)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		for (int32 k = 0; k < 5; ++k)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
			C->SetupAttachment(Visuals->GetRootComponent());
			C->SetStaticMesh(Sphere);
			const FString MP = FString::Printf(TEXT("/Game/PrimalTribes/Species/MI_PH_%s.MI_PH_%s"), Kinds[k], Kinds[k]);
			if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *MP, nullptr, LOAD_NoWarn | LOAD_Quiet)) C->SetMaterial(0, M);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetCullDistances(0, 9000);
			C->SetMobility(EComponentMobility::Movable);
			C->RegisterComponent();
			InsectISM.Add(C);
		}
	}
	const float H = Time ? Time->GetTimeOfDay() : 12.f;
	const ESeason S = Time ? Time->GetSeason() : ESeason::Summer;
	const bool bDay = H > 7.f && H < 19.f && S != ESeason::Winter;
	const bool bDusk = (H > 19.5f || H < 4.5f) && (S == ESeason::Summer || S == ESeason::Spring);
	const float T = GetWorld()->GetTimeSeconds();
	TArray<FTransform> Out[5];
	auto Hash = [](int32 n) { uint32 x = (uint32)n * 2654435761u; x ^= x >> 13; return (x % 10000) / 10000.f; };
	const FVector C0(FMath::GridSnap(CamPos.X, 2000.0), FMath::GridSnap(CamPos.Y, 2000.0), 0);
	const float CamAGL = CamPos.Z - GroundZ(CamPos.X, CamPos.Y);
	if (CamAGL < 6000.f)
	{
		float RD; const FVector R = NearestRiver(CamPos, &RD);
		for (int32 n = 0; n < 160; ++n)
		{
			const float hx = Hash(n * 3 + 1) - 0.5f, hy = Hash(n * 3 + 2) - 0.5f, ph = Hash(n * 3 + 3) * 6.28f;
			FVector P = C0 + FVector(hx, hy, 0) * 9000.f + FVector(FMath::Sin(T * 0.7f + ph), FMath::Cos(T * 0.5f + ph * 1.3f), 0) * 150.f;
			const int32 Kind = n < 60 ? 0 : (n < 100 ? 2 : (n < 130 ? 1 : 3));
			if (Kind == 0) continue; // butterflies were flattened yellow spheres that read as a floating disc in close-ups
			if (Kind == 2 && !bDay) continue;
			if (Kind == 1) { if (!bDay || RD > 9000.f) continue; P = R + FVector(hx, hy, 0) * 3500.f + FVector(FMath::Sin(T * 2.1f + ph), FMath::Cos(T * 1.7f + ph), 0) * 300.f; }
			if (Kind == 3 && !bDusk) continue;
			P.Z = GroundZ(P.X, P.Y) + 60.f + 80.f * (1.f + FMath::Sin(T * 1.3f + ph));
			if (Kind == 1) P.Z = FMath::Max(P.Z, R.Z + 60.f);
			const float Sz = Kind == 0 ? 0.06f : (Kind == 1 ? 0.07f : (Kind == 2 ? 0.02f : 0.015f));
			Out[Kind].Add(FTransform(FRotator(0, T * 50.f + ph * 57.f, 0), P, FVector(Sz, Kind == 1 ? Sz * 0.3f : Sz, Sz * 0.3f)));
		}
		// flies buzzing over carcasses
		for (int32 c = 0; c < Carcasses.Num(); ++c)
		{
			const FPTCarcass& K = Carcasses[c];
			if (!K.bAlive || FVector::DistSquared2D(K.Pos, CamPos) > 8000.f * 8000.f || H < 6.f || H > 20.f) continue;
			for (int32 f = 0; f < 18; ++f)
			{
				const float ph = Hash(c * 31 + f) * 6.28f;
				Out[4].Add(FTransform(FRotator::ZeroRotator, K.Pos + FVector(FMath::Sin(T * 3.f + ph) * 60.f, FMath::Cos(T * 2.6f + ph) * 60.f, 30.f + 40.f * Hash(f)), FVector(0.008f)));
			}
		}
	}
	for (int32 k = 0; k < 5; ++k)
	{
		UInstancedStaticMeshComponent* C = InsectISM[k];
		if (C->GetInstanceCount() != Out[k].Num()) { C->ClearInstances(); if (Out[k].Num()) C->AddInstances(Out[k], false, true); }
		else if (Out[k].Num()) C->BatchUpdateInstancesTransforms(0, Out[k], true, true, true);
	}
}

void UPTEcosystemSubsystem::PlayCalls(float Dt)
{
	CallTimer -= Dt;
	if (CallTimer > 0.f) return;
	CallTimer = 0.5f;
	const float H = Time ? Time->GetTimeOfDay() : 12.f;
	for (int32 n = 0; n < 6; ++n)
	{
		if (!Agents.Num()) return;
		const int32 i = Rng.RandRange(0, Agents.Num() - 1);
		const FPTAgent& A = Agents[i];
		if (!A.bAlive || FVector::DistSquared(A.Pos, CamPos) > 6000.f * 6000.f) continue;
		const UPTSpeciesData* D = Species[A.Species];
		if (D->CallSound.IsNull()) continue;
		float dh = FMath::Abs(H - D->CallPeakHour); dh = FMath::Min(dh, 24.f - dh);
		const float Peak = FMath::Clamp(1.5f - dh / 4.f, 0.15f, 1.5f);
		if (Rng.FRand() < D->CallsPerMinute / 120.f * Peak * 20.f)
			if (USoundBase* Snd = D->CallSound.LoadSynchronous()) UGameplayStatics::PlaySoundAtLocation(GetWorld(), Snd, A.Pos, 1.f, Rng.FRandRange(0.9f, 1.1f));
	}
}


bool UPTEcosystemSubsystem::InDanger(int32 Tribe, const FVector& P) const
{
	if (!Tribes.IsValidIndex(Tribe)) return false;
	const FPTTribeState& T = Tribes[Tribe];
	for (int32 i = 0; i < T.Danger.Num(); ++i)
		if (T.DangerUntil[i] > DayCounter && FVector::DistSquared2D(T.Danger[i], P) < 4000.f * 4000.f) return true;
	return false;
}

void UPTEcosystemSubsystem::RaiseAlarm(int32 Victim, int32 Attacker)
{
	if (!Agents.IsValidIndex(Victim) || !Agents.IsValidIndex(Attacker)) return;
	const FPTAgent& V = Agents[Victim];
	const bool bCrocInWater = Species[Agents[Attacker].Species]->SpeciesId == "Crocodile";
	int32 Fighters = 0;
	ForNear(V.Pos, 6000.f, [&](int32 j, float)
	{
		FPTAgent& O = Agents[j];
		if (!O.bAlive || O.Tribe != V.Tribe || j == Victim) return;
		const bool bAdult = O.AgeDays > Species[O.Species]->MaturityDays;
		if (bAdult && !bCrocInWater && (O.Role == 1 || !O.bFemale)) { O.State = EPTCreatureState::Attack; O.TargetAgent = Attacker; O.StateTime = 0; ++Fighters; }
		else { O.State = EPTCreatureState::Flee; O.Fear = 100.f; O.Target = Tribes.IsValidIndex(O.Tribe) ? Tribes[O.Tribe].Village : O.Pos; }
	});
	if (Tribes.IsValidIndex(V.Tribe)) { Tribes[V.Tribe].Danger.Add(V.Pos); Tribes[V.Tribe].DangerUntil.Add(DayCounter + 4.f); }
	if (Tribes.IsValidIndex(V.Tribe) && !Species[Agents[Attacker].Species]->bIsHuman)
	{
		static TMap<int32, double> GLastPredAlert;
		const double NowS = FPlatformTime::Seconds();
		double& LastT = GLastPredAlert.FindOrAdd(Attacker);
		if (NowS - LastT > 25.0)
		{
			LastT = NowS;
			const FString SpName = Species[Agents[Attacker].Species]->DisplayName.IsEmpty() ? Species[Agents[Attacker].Species]->SpeciesId.ToString() : Species[Agents[Attacker].Species]->DisplayName.ToString();
			const FString Who = Soc.IsValidIndex(Victim) && Soc[Victim].bInit ? Soc[Victim].Name : FString(TEXT("a villager"));
			WorldEvent(V.Tribe, 2, V.Pos, Attacker, FString::Printf(TEXT("%s ATTACK! A %s is attacking %s!"), *SpName.ToUpper(), *SpName.ToLower(), *Who));
		}
	}
	UE_LOG(LogPTEco, Log, TEXT("[Eco] ALARM: %s villager attacked by %s, %d rally to fight"), V.Tribe >= 0 ? GTribeNames[V.Tribe] : TEXT("?"), *Species[Agents[Attacker].Species]->SpeciesId.ToString(), Fighters);
}

void UPTEcosystemSubsystem::Butcher(FPTAgent& Hunter, int32 C)
{
	if (!Carcasses.IsValidIndex(C)) return;
	Hunter.CarrySpecies = Carcasses[C].Species;
}

void UPTEcosystemSubsystem::SpawnBlood(const FVector& P, float Size, float Yaw, bool bDrag, const FVector& DragTo)
{
	UMaterialInterface* Blood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_BloodDecal.M_PT_BloodDecal"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Drag = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_DragDecal.M_PT_DragDecal"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	auto Spawn = [&](UMaterialInterface* M, const FVector& At, const FVector& Ext, float Yw)
	{
		if (!M) return;
		if (UDecalComponent* Dc = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), M, Ext, At, FRotator(-90, Yw, 0), 0.f)) // persistent
		{
			BloodDecals.Add(Dc);
			while (BloodDecals.Num() > MaxBloodDecals) { if (BloodDecals[0]) BloodDecals[0]->DestroyComponent(); BloodDecals.RemoveAt(0); }
		}
	};
	Spawn(Blood, P, FVector(150, Size * 0.8f, Size * 0.8f), Yaw);
	if (bDrag)
	{
		const FVector Mid = (P + DragTo) * 0.5f; const float Len = FVector::Dist2D(P, DragTo);
		Spawn(Drag ? Drag : Blood, FVector(Mid.X, Mid.Y, GroundZ(Mid.X, Mid.Y)), FVector(300, 60, Len * 0.5f), (DragTo - P).Rotation().Yaw + 90.f);
	}
}

static int32 GPTTribeHutStyles = 1; static FAutoConsoleVariableRef CVTribeHutStyles(TEXT("pt.huts.tribestyle"), GPTTribeHutStyles, TEXT("S25: per-tribe hut styles on every other family hut (bone dome / grass dome / sunken turf / stilt)"));
#include "PTInteriorData.inl"
static float GPTIBedScale = 0.72f; static float GPTIChildBedScale = 0.65f; static FAutoConsoleVariableRef CVIChildBed(TEXT("pt.interiors.childbedscale"), GPTIChildBedScale, TEXT("scale of the v2 child beds")); static FAutoConsoleVariableRef CVIBed(TEXT("pt.interiors.bedscale"), GPTIBedScale, TEXT("scale of the v2 hut beds (bigger meshes)"));
static int32 GPTInteriors = 1; static FAutoConsoleVariableRef CVInteriors(TEXT("pt.interiors"), GPTInteriors, TEXT("demo: furnish the tribe-style huts (re-applied on the next hut rebuild)"));
static TWeakObjectPtr<UInstancedStaticMeshComponent> GPTStyleISMG[4]; static TArray<FTransform> GPTStyleXG[4]; static bool GPTRoofsHidden = false;
UStaticMesh* PTStyleHutMesh(int32 k) { k = FMath::Clamp(k, 0, 3); if (GPTStyleISMG[k].IsValid()) return GPTStyleISMG[k]->GetStaticMesh(); static const TCHAR* SP[4] = { TEXT("/Game/PrimalTribes/Buildings/S25/SM_BoneHut.SM_BoneHut"), TEXT("/Game/PrimalTribes/Buildings/S15/SM_ThatchHut.SM_ThatchHut"), TEXT("/Game/PrimalTribes/Buildings/S25/SM_SunkenHut.SM_SunkenHut"), TEXT("/Game/PrimalTribes/Buildings/S25/SM_StiltHut.SM_StiltHut") }; return LoadObject<UStaticMesh>(nullptr, SP[k], nullptr, LOAD_NoWarn | LOAD_Quiet); }
const TArray<FTransform>& PTStyleHutX(int32 k, float& OutR) { k = FMath::Clamp(k, 0, 3); OutR = 280.f; if (GPTStyleISMG[k].IsValid() && GPTStyleISMG[k]->GetStaticMesh()) { const FVector E = GPTStyleISMG[k]->GetStaticMesh()->GetBounds().BoxExtent; OutR = FMath::Min(E.X, E.Y); } return GPTStyleXG[k]; }
static void PTSetRoofs(bool bHide) { GPTRoofsHidden = bHide; for (int32 i = 0; i < 3; ++i) if (GPTStyleISMG[i].IsValid()) { /* collision pass: the Floresiensis stilt hut keeps its platform - its interior sits on the 120 cm floor and floated with the hut removed; it is open-sided, so it is viewed from the side */ GPTStyleISMG[i]->ClearInstances(); if (!bHide && GPTStyleXG[i].Num()) GPTStyleISMG[i]->AddInstances(GPTStyleXG[i], false, true); } } // instances removed instead of SetVisibility (that run lost the landscape in packaged tests)
TArray<FVector> GPTBedAdult, GPTBedChild; // routines: world positions of the hut beds (FamHome sends sleepers to them)
static FVector GPTIHutPos[4][8]; static float GPTIHutYaw[4][8]; static int32 GPTIHutN[4] = { 0, 0, 0, 0 };
static FAutoConsoleCommandWithWorldAndArgs GPTRoofs(TEXT("pt.roofs"), TEXT("pt.roofs [0 hide|1 show]: hut roofs off to look inside (key I toggles)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld*)
	{
		PTSetRoofs(A.Num() ? FCString::Atoi(*A[0]) == 0 : !GPTRoofsHidden);
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTViewBundle(TEXT("pt.viewbundle"), TEXT("pt.viewbundle <tribe> [dist=60] [side=0 face|1 side]: close camera on a carried newborn bundle, looking at the baby's face"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = EcoOf(W); if (!E) return; const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 0; const float D = A.Num() > 1 ? FCString::Atof(*A[1]) : 60.f; const int32 Sd = A.Num() > 2 ? FCString::Atoi(*A[2]) : 0;
		const TArray<FPTAgent>& Ag = E->GetAgents();
		for (int32 i = 0; i < Ag.Num(); ++i) if (Ag[i].bAlive && Ag[i].Tribe == t) if (APTPerson* P = Cast<APTPerson>(E->PersonActorOf(i))) if (P->Bundle && P->Bundle->IsVisible() && !P->IsHidden())
		{
			const FTransform X = P->Bundle->GetComponentTransform(); const FVector Head = X.TransformPosition(FVector(0, -13.f, 1.5f));
			const FVector Dir = (Sd ? X.GetUnitAxis(EAxis::X) : X.GetUnitAxis(EAxis::Z)).GetSafeNormal();
			bool bOk = false; const float GZ = E->TraceGroundPub(Head.X, Head.Y, bOk);
			const FVector Cam = Head + Dir * D; const float Yaw = (Head - Cam).Rotation().Yaw;
			PTSetViewMinClear(10.f);
			E->ViewPointAt(FVector(Head.X, Head.Y, GZ), FVector::Dist2D(Cam, Head), Cam.Z - GZ, Yaw, Head.Z - GZ);
			UE_LOG(LogTemp, Log, TEXT("[PTBundle] agent %d head %s dir %s"), i, *Head.ToCompactString(), *Dir.ToCompactString()); return;
		}
		UE_LOG(LogTemp, Warning, TEXT("[PTBundle] no visible bundle in tribe %d"), t);
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTViewBabyOnly(TEXT("pt.viewbaby2"), TEXT("pt.viewbaby2 <tribe> [dist=90] [yaw=0] [dz=0]: close camera on the held infant itself"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = EcoOf(W); if (!E) return; const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 0; const TArray<FPTAgent>& Ag = E->GetAgents();
		for (const TPair<int32, int32>& P : GPTBabyHolder) if (Ag.IsValidIndex(P.Value) && Ag[P.Value].Tribe == t)
		{
			const FPTAgent& Mo = Ag[P.Value]; const FPTAgent& Bb = Ag[P.Key];
			AActor* BA = E->PersonActorOf(P.Key); if (!BA) { UE_LOG(LogTemp, Warning, TEXT("[PTBaby] baby %d has no actor"), P.Key); return; }
			FVector BL = BA->GetActorLocation(); FVector Org, Ext; BA->GetActorBounds(true, Org, Ext); bool bOk = false; const float GZ = E->TraceGroundPub(Org.X, Org.Y, bOk);
			UE_LOG(LogTemp, Log, TEXT("[PTBaby] baby %d actor %s bounds %s ext %s scale %.3f age %.1f"), P.Key, *BL.ToCompactString(), *Org.ToCompactString(), *Ext.ToCompactString(), BA->GetActorScale3D().X, Bb.AgeDays);
			const float D = A.Num() > 1 ? FCString::Atof(*A[1]) : 90.f, Dz = A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f;
			E->ViewPointAt(FVector(Org.X, Org.Y, GZ), D, Org.Z - GZ + 10.f + Dz, Mo.Yaw + 180.f + (A.Num() > 2 ? FCString::Atof(*A[2]) : 0.f), Org.Z - GZ + Dz); return;
		}
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTViewBaby(TEXT("pt.viewbaby"), TEXT("pt.viewbaby <tribe slot> [dist=230] [height=150] [yaw]: camera on a mother holding her infant"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = EcoOf(W); if (!E) return; const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 0; const TArray<FPTAgent>& Ag = E->GetAgents();
		for (const TPair<int32, int32>& P : GPTBabyHolder) if (Ag.IsValidIndex(P.Value) && Ag[P.Value].Tribe == t)
		{ const FPTAgent& Mo = Ag[P.Value]; E->ViewPointAt(Mo.Pos, A.Num() > 1 ? FCString::Atof(*A[1]) : 230.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 150.f, Mo.Yaw + 180.f + (A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f), 125.f); const FPTAgent& Bb = Ag[P.Key]; UE_LOG(LogTemp, Log, TEXT("[PTBaby] view mother %d (person %d pos %s) baby %d (person %d pos %s alive %d)"), P.Value, Mo.Person, *Mo.Pos.ToString(), P.Key, Bb.Person, *Bb.Pos.ToString(), Bb.bAlive ? 1 : 0); return; }
		UE_LOG(LogTemp, Warning, TEXT("[PTBaby] no held infant in tribe %d (%d holders)"), t, GPTBabyHolder.Num());
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTInteriorView(TEXT("pt.interiorview"), TEXT("pt.interiorview <tribe 0 Nean|1 Sap|2 Den|3 Flo> [hut] [dist=420] [height=520] [yaw]: roof cut away, camera looks into a furnished hut; pt.interiorview -1 restores the roofs"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		const int32 k = A.Num() ? FCString::Atoi(*A[0]) : 1;
		PTSetRoofs(k >= 0);
		if (k < 0 || k > 3 || !GPTIHutN[k]) return;
		const int32 h = FMath::Clamp(A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, 0, GPTIHutN[k] - 1);
		if (auto* E = EcoOf(W)) E->ViewPointAt(GPTIHutPos[k][h], A.Num() > 2 ? FCString::Atof(*A[2]) : 420.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 520.f, GPTIHutYaw[k][h] + (A.Num() > 4 ? FCString::Atof(*A[4]) : 0.f), (k == 3 ? 150.f : 40.f));
	}));
static float GPTWorkAng0 = 200.f, GPTWorkAng1 = 330.f; static FAutoConsoleVariableRef CVWA0(TEXT("pt.huts.workang0"), GPTWorkAng0, TEXT("drying shed angle")); static FAutoConsoleVariableRef CVWA1(TEXT("pt.huts.workang1"), GPTWorkAng1, TEXT("longhouse store angle"));
static int32 GPTWorkHuts = 1; static FAutoConsoleVariableRef CVWorkHuts(TEXT("pt.huts.work"), GPTWorkHuts, TEXT("era buildings (lean-to drying shed, longhouse store) beside the family huts"));
static int32 GPTHearthLights = 1; static float GPTHearthCd = 25.f, GPTHearthRad = 420.f;
static FAutoConsoleVariableRef CVHearthL(TEXT("pt.hearth.lights"), GPTHearthLights, TEXT("dim flickering hearth light in each hut interior at night (rebuild huts)"));
static FAutoConsoleVariableRef CVHearthCd(TEXT("pt.hearth.cd"), GPTHearthCd, TEXT("hut hearth light intensity at night (candela)"));
static FAutoConsoleVariableRef CVHearthRad(TEXT("pt.hearth.rad"), GPTHearthRad, TEXT("hut hearth light radius (cm)"));
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTHearthL;
static TWeakObjectPtr<UPointLightComponent> GPTCampFireL[4];
static TWeakObjectPtr<UPointLightComponent> GPTTorchL[4];
static bool PTHearthTick(float)
{
	UWorld* W = nullptr; for (auto& L : GPTHearthL) if (L.IsValid()) { W = L->GetWorld(); break; }
	if (!W) return true;
	const UPTTimeSubsystem* TS = W->GetSubsystem<UPTTimeSubsystem>(); const float Hr = TS ? TS->GetTimeOfDay() : 12.f;
	const float N = Hr >= 12.f ? FMath::Clamp((Hr - 18.0f) / 1.5f, 0.f, 1.f) : FMath::Clamp((6.5f - Hr) / 1.f, 0.f, 1.f);
	const double T = W->GetTimeSeconds();
	for (int32 i = 0; i < GPTHearthL.Num(); ++i) if (UPointLightComponent* L = GPTHearthL[i].Get())
	{
		const bool bOn = N > 0.01f && GPTHearthLights; if (L->IsVisible() != bOn) L->SetVisibility(bOn); if (!bOn) continue;
		const float F = 0.78f + 0.12f * FMath::Sin(T * 7.3 + i * 1.7) + 0.07f * FMath::Sin(T * 13.1 + i * 0.9) + 0.03f * FMath::Sin(T * 23.7 + i * 2.3);
		L->SetIntensity(GPTHearthCd * 1.6f * N * F);
	}
	// Milestone D: warm flickering central campfire pools & night-watch guard torchlights
	AActor* Vis = nullptr; for (auto& L : GPTHearthL) if (L.IsValid() && L->GetOwner()) { Vis = L->GetOwner(); break; }
	if (UPTEcosystemSubsystem* Eco = W->GetSubsystem<UPTEcosystemSubsystem>())
	{
		const auto& Ags = Eco->GetAgents();
		for (int32 t = 0; t < Eco->GetTribes().Num() && t < 4; ++t)
		{
			UPointLightComponent* CF = GPTCampFireL[t].Get();
			if (!CF && Vis)
			{
				CF = NewObject<UPointLightComponent>(Vis);
				CF->SetupAttachment(Vis->GetRootComponent());
				CF->SetMobility(EComponentMobility::Movable);
				CF->SetIntensityUnits(ELightUnits::Candelas);
				CF->SetAttenuationRadius(2800.f);
				CF->SetLightColor(FLinearColor(1.0f, 0.48f, 0.16f));
				CF->SetCastShadows(false);
				CF->RegisterComponent();
				GPTCampFireL[t] = CF;
			}
			if (CF)
			{
				const bool bOn = N > 0.01f && GPTHearthLights;
				if (CF->IsVisible() != bOn) CF->SetVisibility(bOn);
				if (bOn)
				{
					const FVector FP = Eco->CampFire(t) + FVector(0.f, 0.f, 115.f);
					CF->SetWorldLocation(FP);
					const float Flick = 0.80f + 0.11f * FMath::Sin(T * 6.4 + t * 2.1) + 0.06f * FMath::Sin(T * 14.3 + t) + 0.03f * FMath::Sin(T * 21.7);
					CF->SetIntensity(145.f * N * Flick);
				}
			}
			UPointLightComponent* TL = GPTTorchL[t].Get();
			if (!TL && Vis)
			{
				TL = NewObject<UPointLightComponent>(Vis);
				TL->SetupAttachment(Vis->GetRootComponent());
				TL->SetMobility(EComponentMobility::Movable);
				TL->SetIntensityUnits(ELightUnits::Candelas);
				TL->SetAttenuationRadius(1200.f);
				TL->SetLightColor(FLinearColor(1.0f, 0.56f, 0.20f));
				TL->SetCastShadows(false);
				TL->RegisterComponent();
				GPTTorchL[t] = TL;
			}
			if (TL)
			{
				const bool bOn = N > 0.01f && GPTHearthLights;
				if (TL->IsVisible() != bOn) TL->SetVisibility(bOn);
				if (bOn)
				{
					FVector TP = Eco->CampFire(t) + FVector(380.f, 0.f, 165.f);
					for (int32 i = 0; i < Ags.Num() && i < Eco->Soc.Num(); ++i)
						if (Ags[i].bAlive && Ags[i].Tribe == t && Eco->Soc[i].bInit && Eco->Soc[i].Job == EPTJob::Guard) { TP = Ags[i].Pos + FVector(0.f, 0.f, 165.f); break; }
					TL->SetWorldLocation(TP);
					const float Flick = 0.82f + 0.12f * FMath::Sin(T * 9.1 + t * 1.3) + 0.06f * FMath::Sin(T * 17.5);
					TL->SetIntensity(58.f * N * Flick);
				}
			}
		}
	}
	return true;
}

bool UPTEcosystemSubsystem::TriggerLivingEvent(const FString& What)
{
	const FString K = What.ToLower();
	const int32 t = FMath::Clamp(UITribe, 0, FMath::Max(0, Tribes.Num() - 1));
	UPTWeatherSubsystem* Wx = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
	if (K == TEXT("trade"))
	{
		const int32 Other = (t + 1) % FMath::Max(1, Tribes.Num());
		if (StartTrade(Other, t)) { return true; }
		PTBlendCulture(TSoc, t, Other, TEXT("trade"), Rng);
		SocLogAt(t, FString::Printf(TEXT("Traders from the %s arrive at camp with goods to barter!"), GTribeNames[Other]), Tribes[t].Village);
		return true;
	}
	if (K == TEXT("raid"))
	{
		const int32 Other = (t + 1) % FMath::Max(1, Tribes.Num());
		DebugRaid(Other, t);
		return true;
	}
	if (K == TEXT("drought"))
	{
		if (Time) Time->DebugSetSeason(ESeason::Summer);
		if (Wx) { Wx->SetWeather(EPTWeather::Clear, true); Wx->SetDrought(0.85f); }
		SocLogAt(t, TEXT("Summer drought: forage dries up and wild herds gather along the river."), Tribes[t].Village);
		return true;
	}
	if (K == TEXT("flood"))
	{
		if (Time) Time->DebugSetSeason(ESeason::Spring);
		if (Wx) { Wx->SetWeather(EPTWeather::Rain, true); Wx->SetFlood(0.85f); }
		SocLogAt(t, TEXT("Spring flood: the river swells over its banks!"), Tribes[t].Village);
		return true;
	}
	if (K == TEXT("migration"))
	{
		const int32 AuS = SpeciesIndex(TEXT("Aurochs")); const int32 DeS = SpeciesIndex(TEXT("Deer"));
		int32 Lead = INDEX_NONE;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			FPTAgent& A = Agents[i];
			if (!A.bAlive || (A.Species != AuS && A.Species != DeS)) continue;
			A.State = EPTCreatureState::Migrate;
			A.Target = Tribes[t].Village + FVector(3200.f, -1200.f, 0.f);
			if (Lead == INDEX_NONE) Lead = i;
		}
		const FVector P = Agents.IsValidIndex(Lead) ? Agents[Lead].Pos : Tribes[t].Village;
		SocLogAt(t, TEXT("Seasonal migration: a great herd moves across the valley!"), P, Lead);
		return true;
	}
	if (K == TEXT("aurora") || K == TEXT("night"))
	{
		if (Time) { Time->DebugSetSeason(ESeason::Winter); Time->SetTimeOfDay(22.5f); }
		if (Wx) { Wx->SetWeather(EPTWeather::Clear, true); Wx->SetAuroraForce(true); }
		SocLogAt(t, TEXT("Cold night sky: northern lights shimmer above the glowing campfires."), CampFire(t));
		return true;
	}
	if (K == TEXT("fever"))
	{
		for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
			if (Agents[i].bAlive && Agents[i].Tribe == t && Soc[i].bInit && !FamChild(i) && Soc[i].Injury == 0)
			{ Soc[i].Injury = 4; Soc[i].InjuryDays = 1.f; Selected = i; SocLogAt(t, FString::Printf(TEXT("%s is shivering with winter fever — the healer prepares herbs."), *Soc[i].Name), Agents[i].Pos, i); return true; }
		return false;
	}
	if (K == TEXT("store"))
	{
		for (int32 s = 0; s < Stores.Num(); ++s) if (Stores[s].Tribe == t && Stores[s].Kind == 0 && !Stores[s].bGround) { SelStore = s; Selected = INDEX_NONE; return true; }
		for (int32 s = 0; s < Stores.Num(); ++s) if (Stores[s].Tribe == t) { SelStore = s; Selected = INDEX_NONE; return true; }
		return false;
	}
	if (K == TEXT("dog"))
	{
		FPTDog G; G.Tribe = t; G.Pos = CampFire(t) + FVector(280.f, 180.f, 0.f); G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y); G.Age = 12.f; G.bAlive = true;
		Dogs.Add(G); if (TSoc.IsValidIndex(t)) TSoc[t].Dogs = Dogs.FilterByPredicate([t](const FPTDog& X) { return X.bAlive && X.Tribe == t; }).Num();
		SocLogAt(t, TEXT("A curious wolf stays by the camp food scraps and becomes a loyal Camp Dog!"), G.Pos);
		return true;
	}
	return false;
}
static FAutoConsoleCommandWithWorldAndArgs GPTEventCmd(TEXT("pt.event"), TEXT("pt.event <trade|raid|drought|flood|migration|aurora|fever|dog>: trigger a living-world event"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) if (A.Num()) E->TriggerLivingEvent(A[0]); }));
static int32 GPTAllStyle = 1; static FAutoConsoleVariableRef CVAllStyle(TEXT("pt.huts.allstyle"), GPTAllStyle, TEXT("routines: every family hut is the tribe style hut with a furnished interior (0 = every other hut, plain era huts between)"));
void UPTEcosystemSubsystem::RebuildHuts()
{
	GPTHutFallbacks = 0;
	if (!HutISM) return;
	// clear first so the ground traces below cannot hit the previous huts/props (they climbed and floated)
	HutISM->ClearInstances(); if (PropISM) PropISM->ClearInstances();
	for (int32 e = 0; e < 4; ++e) if (EraHutISM[e]) EraHutISM[e]->ClearInstances();
	TArray<FTransform> HutsE[4]; TArray<FTransform> StyleX[4]; // S24/S25: per-tribe hut styles (GIDEON item 3), indexed by ETribe
	TArray<float> HutsK[4]; // build scale of each HutsE entry (true-size meshes reset their scale to this)
	static TWeakObjectPtr<UInstancedStaticMeshComponent> GPTStyleISM[4];
	for (int32 k = 0; k < 4; ++k) if (GPTStyleISM[k].IsValid()) GPTStyleISM[k]->ClearInstances();
	for (int32 ti = 0; ti < Tribes.Num(); ++ti)
	{
		const FPTTribeState& T = Tribes[ti]; const float BK = TribeBuildScale(ti);
		{ static float GLastBK[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; if (ti < 8 && GLastBK[ti] != BK) { GLastBK[ti] = BK; UE_LOG(LogTemp, Log, TEXT("[PTBuildScale] tribe %d (kind %d) builds at %.2f"), ti, (int32)T.Tribe, BK); } }
		TArray<FTransform>& Huts = HutsE[FMath::Clamp(SocHutEra(ti) - 1, 0, 3)]; TArray<float>& HK = HutsK[FMath::Clamp(SocHutEra(ti) - 1, 0, 3)];
		for (int32 h = 0; h < SocHutCount(ti); ++h)
		{
			const int32 N0 = Huts.Num(), NS0 = StyleX[FMath::Clamp((int32)T.Tribe, 0, 3)].Num(); ON_SCOPE_EXIT { if (h == 0 && SocHutCount(ti) >= 2 && GPTChiefLodge) { const float LK = 1.25f; TArray<FTransform>& SX = StyleX[FMath::Clamp((int32)T.Tribe, 0, 3)]; for (int32 q = N0; q < Huts.Num(); ++q) { Huts[q].SetScale3D(Huts[q].GetScale3D() * LK); if (HK.IsValidIndex(q)) HK[q] *= LK; } for (int32 q = NS0; q < SX.Num(); ++q) SX[q].SetScale3D(SX[q].GetScale3D() * LK); } }; // 17 Dec: the first hut is the chief's lodge, a quarter bigger
			// S14: real-size family huts on a ring that widens with the hut count (HutSpot)
			const uint32 HS = (uint32)(h * 7919 + (int32)FMath::Abs(T.Village.X) * 31 + (int32)FMath::Abs(T.Village.Y) * 17);
			auto HR = [HS](int32 k) { uint32 x = (HS + (uint32)k * 2654435761u); x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (x % 10000) / 10000.f; };
			float Ang = 0.f, HSz = 1.3f; FVector P = HutSpot(ti, h, &Ang, &HSz);
			{ // lowest of 5 ground traces across the footprint so the floor never floats
				float Zm = TNumericLimits<float>::Max(); bool bAny = false;
				for (int32 s = 0; s < 5; ++s) { const FVector Q = P + (s ? FVector(FMath::Cos(s * PI / 2.f), FMath::Sin(s * PI / 2.f), 0) * (250.f * BK) : FVector::ZeroVector); bool bOk = false; const float Z = TraceGround(Q.X, Q.Y, bOk); if (bOk) { Zm = FMath::Min(Zm, Z); bAny = true; } }
				P.Z = bAny ? Zm : GroundZ(P.X, P.Y); if (!bAny) ++GPTHutFallbacks;
			}
			const bool bBurned = h < T.HutsBurned;
			if (GPTGrassClear) { static int32 GHutBoxes = 0; const int32 BoxId = 100 + ti * 64 + FMath::Min(h, 63); GHutBoxes++; ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(BoxId)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(BoxId), FBox(P - FVector(420.f * BK, 420.f * BK, 300.f), P + FVector(420.f * BK, 420.f * BK, 700.f))); } // S26: no grass through hut floors
			const bool bStyled = bRealHut && GPTTribeHutStyles && !bBurned && (GPTAllStyle || (h % 2) == 0); if (bStyled) { const int32 TI = FMath::Clamp((int32)T.Tribe, 0, 3); static const float StyleS[4] = { 1.0f, 1.0f, 0.8f, 1.0f }; StyleX[TI].Add(FTransform(FRotator(0.f, FMath::RadiansToDegrees(Ang) + 180.f + (HR(6) - 0.5f) * 20.f, 0.f), P + FVector(0, 0, -6.f), FVector(StyleS[TI] * (0.95f + 0.1f * HR(4)) * BK))); continue; } // door (+X) faces the fire
			if (bRealHut && !(bStyled && GPTAllStyle)) Huts.Add(FTransform(FRotator(bBurned ? 4.f : 0.f, FMath::RadiansToDegrees(Ang) - 90.f + (HR(6) - 0.5f) * 30.f, (HR(7) - 0.5f) * 4.f), P + FVector(0, 0, -8.f), bBurned ? FVector(1.3f * BK, 1.3f * BK, 0.22f * BK) : FVector(HSz) * FVector(1.f, 0.95f + 0.1f * HR(4), 1.0f + 0.12f * HR(5))));
			else Huts.Add(FTransform(FRotator(bBurned ? 8.f : 0.f, 0, 0), P + FVector(0, 0, (bBurned ? 20.f : 120.f) * BK), (bBurned ? FVector(4.2f, 4.2f, 0.35f) : FVector(4.f, 4.f, 2.6f)) * BK));
			HK.Add(BK);
		}
	}
	{ // demo fresh start: the hut being built - pole frame rising (0-30 %), then the cover growing up over it (30-100 %)
		static TWeakObjectPtr<UInstancedStaticMeshComponent> GPTFrameISM; TArray<FTransform> FX;
		extern int32 GPTOldHutStage; // staged construction (StageVisuals) replaced the rising frame / squashed hut
		for (int32 ti = 0; ti < Tribes.Num() && ti < TSoc.Num(); ++ti) if (GPTOldHutStage && GPTStartFresh && TSoc[ti].bHutPaid)
		{
			const float Pg = TSoc[ti].HutProg; float Ang = 0.f, HSz = 1.3f; FVector P = HutSpot(ti, SocHutCount(ti), &Ang, &HSz);
			bool bOk = false; const float Z = TraceGround(P.X, P.Y, bOk); P.Z = (bOk ? Z : GroundZ(P.X, P.Y)) - 8.f;
			const int32 TI = FMath::Clamp((int32)Tribes[ti].Tribe, 0, 3); static const float StyleS[4] = { 1.0f, 1.0f, 0.8f, 1.0f };
			const FRotator R(0.f, FMath::RadiansToDegrees(Ang) + 180.f, 0.f);
			FX.Add(FTransform(R, P, FVector(HSz * StyleS[TI], HSz * StyleS[TI], HSz * StyleS[TI] * FMath::Clamp(0.55f + Pg * 1.5f, 0.55f, 1.f) /* S33: poles stand half-raised from the start, no flat wheel */)));
			if (Pg > 0.3f) { const float C = FMath::SmoothStep(0.f, 1.f, (Pg - 0.3f) / 0.7f); StyleX[TI].Add(FTransform(R, P - FVector(0, 0, (1.f - C) * 60.f), FVector(HSz * StyleS[TI] * (0.96f + 0.04f * C), HSz * StyleS[TI] * (0.96f + 0.04f * C), HSz * StyleS[TI] * FMath::Max(0.06f, C)))); }
		}
		if (!GPTFrameISM.IsValid() && Visuals && FX.Num())
			if (UStaticMesh* FM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Buildings/S27/SM_HutFrame.SM_HutFrame"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{ UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals); C->SetStaticMesh(FM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(Visuals->GetRootComponent()); C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); GPTFrameISM = C; }
		if (GPTFrameISM.IsValid()) { GPTFrameISM->ClearInstances(); if (FX.Num()) GPTFrameISM->AddInstances(FX, false, true); }
		if (bS2Init) StageVisuals(); // poles going up, cover bands, the pile of carried materials
	}
	// demo: the era buildings stay as non-family buildings - a lean-to drying shed and a longhouse store / workshop beyond the family ring
	if (bRealHut && GPTAllStyle && GPTWorkHuts) for (int32 ti = 0; ti < Tribes.Num(); ++ti) for (int32 k = 0; k < 2; ++k)
	{
		if (GPTStartFresh && SocHutCount(ti) < (k == 0 ? 4 : 6)) continue; // fresh start: the drying shed comes with the 4th hut, the longhouse with the 6th
		float Ang = 0.f, HSz = 1.3f; HutSpot(ti, 0, &Ang, &HSz); float RMax = 0.f; const FVector Vc = Tribes[ti].Village; const float BK = TribeBuildScale(ti);
		for (int32 h = 0; h < SocHutCount(ti); ++h) RMax = FMath::Max(RMax, FVector::Dist2D(HutSpot(ti, h), Vc));
		Ang = FMath::DegreesToRadians(k == 0 ? GPTWorkAng0 : GPTWorkAng1) + ti * 0.7f; // outside the family ring, clear of the huts
		FVector P = Vc + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (RMax + (k == 0 ? 900.f : 1500.f) * BK);
		for (int32 q = 0; q < 12 && RiverPts.Num() && FVector::Dist2D(NearestRiver(P), P) < 1400.f * BK; ++q) { Ang += 0.45f; P = Vc + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (RMax + (k == 0 ? 900.f : 1500.f) * BK); } // keep the work buildings out of the river
		float Zm = TNumericLimits<float>::Max(); bool bAny = false;
		for (int32 q = 0; q < 5; ++q) { const FVector Q = P + (q ? FVector(FMath::Cos(q * PI / 2.f), FMath::Sin(q * PI / 2.f), 0) * (300.f * BK) : FVector::ZeroVector); bool bOk = false; const float Z = TraceGround(Q.X, Q.Y, bOk); if (bOk) { Zm = FMath::Min(Zm, Z); bAny = true; } }
		P.Z = bAny ? Zm : GroundZ(P.X, P.Y);
		HutsE[k == 0 ? 0 : 3].Add(FTransform(FRotator(0.f, FMath::RadiansToDegrees(Ang) - 90.f, 0.f), P + FVector(0, 0, -8.f), FVector(k == 0 ? HSz : HSz * 0.8f))); HutsK[k == 0 ? 0 : 3].Add(BK);
		if (ti < 8) { GPTWorkPos[ti * 2 + k] = P; GPTWorkYaw[ti * 2 + k] = FMath::RadiansToDegrees(Ang); }
		if (GPTGrassClear) { const int32 BoxId = 100 + ti * 64 + FMath::Min(SocHutCount(ti) + 1 + k * 2, 63); ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(BoxId)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(BoxId), FBox(P - FVector(600.f * BK, 600.f * BK, 300.f), P + FVector(600.f * BK, 600.f * BK, 700.f))); }
	}
	// era building styles: lean-tos (1), hide domes (2), mammoth-bone huts (3), longhouses (4)
	EnsureEraHutISMs();
	static const FVector EraScale[4] = { FVector(1.1f, 0.95f, 1.0f), FVector(1.f), FVector(1.1f, 1.1f, 1.15f), FVector(2.2f, 1.1f, 1.15f) }; // S14: lean-to >= 2.4 m tall, longhouse ~16 m long
	for (int32 e = 0; e < 4; ++e)
	{
		UInstancedStaticMeshComponent* C = e == 1 ? HutISM.Get() : EraHutISM[e].Get();
		TArray<FTransform> X = HutsE[e];
		const bool bOwnMesh = C && HutISM && C->GetStaticMesh() != HutISM->GetStaticMesh(); // real lean-to / longhouse model at true size
		if (bOwnMesh) for (int32 xi = 0; xi < X.Num(); ++xi) X[xi].SetScale3D(FVector(HutsK[e].IsValidIndex(xi) ? HutsK[e][xi] : 1.f)); // true-size mesh, times the tribe's build scale
		else if (bRealHut) for (FTransform& Tr : X) Tr.SetScale3D(Tr.GetScale3D() * EraScale[e]);
		if (!C) C = HutISM;
		else if (e != 1) C->ClearInstances();
		C->AddInstances(X, false, true);
		if ((e == 0 || e == 3) && X.Num()) UE_LOG(LogTemp, Log, TEXT("[PTWork] era %d mesh %s n %d first %s"), e + 1, C->GetStaticMesh() ? *C->GetStaticMesh()->GetName() : TEXT("none"), X.Num(), *X[0].GetLocation().ToCompactString());
	}
	// Neanderthal mammoth-bone + hide dome, Sapiens grass dome, Denisovan half-sunken stone + turf, Floresiensis bamboo + leaf stilt hut (S25 Blender meshes)
	static const TCHAR* StylePath[4] = { TEXT("/Game/PrimalTribes/Buildings/S25/SM_BoneHut.SM_BoneHut"), TEXT("/Game/PrimalTribes/Buildings/S15/SM_ThatchHut.SM_ThatchHut"), TEXT("/Game/PrimalTribes/Buildings/S25/SM_SunkenHut.SM_SunkenHut"), TEXT("/Game/PrimalTribes/Buildings/S25/SM_StiltHut.SM_StiltHut") };
	for (int32 k = 0; k < 4; ++k)
	{
		if (!StyleX[k].Num()) continue;
		if (!GPTStyleISM[k].IsValid() && Visuals)
			if (UStaticMesh* TM = LoadObject<UStaticMesh>(nullptr, StylePath[k], nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals); C->SetStaticMesh(TM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable);
				C->SetupAttachment(Visuals->GetRootComponent()); C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); GPTStyleISM[k] = C;
			}
		if (GPTStyleISM[k].IsValid()) GPTStyleISM[k]->AddInstances(StyleX[k], false, true);
		else UE_LOG(LogTemp, Warning, TEXT("[PTHut25] style mesh missing for tribe %d"), k);
		GPTStyleISMG[k] = GPTStyleISM[k]; GPTStyleXG[k] = StyleX[k]; if (GPTRoofsHidden && k < 3 && GPTStyleISM[k].IsValid()) GPTStyleISM[k]->ClearInstances(); GPTIHutN[k] = FMath::Min(StyleX[k].Num(), 8); for (int32 h = 0; h < GPTIHutN[k]; ++h) { GPTIHutPos[k][h] = StyleX[k][h].GetLocation(); GPTIHutYaw[k][h] = StyleX[k][h].Rotator().Yaw; }
	}
	if (GPTInteriors && Visuals) // demo: hut interiors (helpers\interiors): bedding, hearth, baskets, pots, tools, racks, toys; layout A/B alternate, door at local +X like the style huts
	{
		static TWeakObjectPtr<UInstancedStaticMeshComponent> GPTIISM[UE_ARRAY_COUNT(GPTIProps)];
		TArray<FTransform> IX[UE_ARRAY_COUNT(GPTIProps)];
		GPTBedAdult.Reset(); GPTBedChild.Reset();
		for (int32 k = 0; k < 4; ++k) for (int32 h = 0; h < StyleX[k].Num(); ++h)
		{
			const FTransform HutT(StyleX[k][h].GetRotation(), StyleX[k][h].GetLocation() + FVector(0, 0, 6.f));
			static const float NomS[4] = { 1.0f, 1.0f, 0.8f, 1.0f }; const float HS = (float)StyleX[k][h].GetScale3D().X / NomS[k]; // layouts are authored for the nominal hut size (Den already at 0.8)
			float PK = 1.f; for (int32 ti = 0; ti < Tribes.Num(); ++ti) if ((int32)Tribes[ti].Tribe == k) { PK = TribeBuildScale(ti); break; } // furniture built to the tribe's size too
			for (const FPTIRow& R : GPTIRows) if (R.T == k && R.L == (h % 2)) { IX[R.P].Add(FTransform(FRotator(0, R.Yaw, 0), FVector(R.X * HS, R.Y * HS, R.Z * PK), FVector(PK * R.S * (FCString::Strstr(GPTIProps[R.P], TEXT("ChildBed")) ? GPTIChildBedScale : FCString::Strstr(GPTIProps[R.P], TEXT("Bedding")) ? GPTIBedScale : 1.f))) * HutT); const FVector BL = IX[R.P].Last().GetLocation(); if (FCString::Strstr(GPTIProps[R.P], TEXT("ChildBed"))) GPTBedChild.Add(BL); else if (FCString::Strstr(GPTIProps[R.P], TEXT("Bedding"))) GPTBedAdult.Add(BL); } // v2 beds are 2.55x2.2 m / 1.5x1.2 m, so 0.9 keeps wall clearance; positions follow the hut scale (Den huts are 0.8)
		}
		for (int32 p = 0; p < (int32)UE_ARRAY_COUNT(GPTIProps); ++p)
		{
			if (!GPTIISM[p].IsValid())
				if (UStaticMesh* PM = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Interiors/%s.%s"), GPTIProps[p], GPTIProps[p]), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{ UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals); C->SetStaticMesh(PM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetCullDistances(0, 9000);
				  C->SetupAttachment(Visuals->GetRootComponent()); C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); GPTIISM[p] = C; }
			if (GPTIISM[p].IsValid()) { GPTIISM[p]->ClearInstances(); if (IX[p].Num()) GPTIISM[p]->AddInstances(IX[p], false, true); }
		}
		{ // night: a dim flickering hearth glow in each furnished hut
			for (auto& L : GPTHearthL) if (L.IsValid()) L->DestroyComponent(); GPTHearthL.Reset();
			if (GPTHearthLights) for (int32 p = 0; p < (int32)UE_ARRAY_COUNT(GPTIProps); ++p) if (FCString::Strstr(GPTIProps[p], TEXT("Hearth"))) for (const FTransform& X : IX[p])
			{
				UPointLightComponent* L = NewObject<UPointLightComponent>(Visuals); L->SetMobility(EComponentMobility::Movable); L->SetupAttachment(Visuals->GetRootComponent()); L->RegisterComponent();
				L->SetWorldLocation(X.GetLocation() + FVector(0, 0, 35.f)); L->SetCastShadows(false); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(0.f); L->SetAttenuationRadius(GPTHearthRad); L->SetSourceRadius(15.f);
				L->SetLightColor(FLinearColor(1.f, 0.5f, 0.22f)); L->SetVisibility(false); GPTHearthL.Add(L);
			}
			static bool bTick = false; if (!bTick) { bTick = true; FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&PTHearthTick), 0.05f); }
			UE_LOG(LogTemp, Log, TEXT("[PTHearth] %d hut hearth lights"), GPTHearthL.Num());
		}
	}
	if (PropISM)
	{
		TArray<FTransform> Props; int32 t = 0;
		for (const FPTTribeState& T : Tribes) { FVector P = T.Village + FVector(150.f, -250.f, 0); float Zmin = TNumericLimits<float>::Max(); for (int32 s = 0; s < 9; ++s) { const FVector Q = P + (s ? FVector(FMath::Cos(s * PI / 4.f), FMath::Sin(s * PI / 4.f), 0) * 75.f : FVector::ZeroVector); bool bOk = false; const float Z = TraceGround(Q.X, Q.Y, bOk); Zmin = FMath::Min(Zmin, bOk ? Z : GroundZ(Q.X, Q.Y)); } { bool bC0 = false; const float ZC0 = TraceGround(P.X, P.Y, bC0); P.Z = bC0 ? FMath::Max(ZC0 - 3.f, Zmin) : Zmin - 4.f; } { bool bC = false; const float ZC = TraceGround(P.X, P.Y, bC); UE_LOG(LogTemp, Log, TEXT("[PTProps] tribe %d at %.0f,%.0f pit Z %.1f traceC %d %.1f gridZ %.1f vis %s"), t, P.X, P.Y, P.Z, bC ? 1 : 0, ZC, GroundZ(P.X, P.Y), Visuals ? *Visuals->GetActorLocation().ToString() : TEXT("none")); } Props.Add(FTransform(FRotator(0, 40.f + 73.f * t, 0), P, FVector(TribeBuildScale(t)))); ++t; }
		PropISM->ClearInstances(); PropISM->AddInstances(Props, false, true);
	}
	if (GraveISM)
	{
		TArray<FTransform> G; for (const FVector& P : Graves) G.Add(bGraveMesh ? FTransform(FRotator(0, FMath::Fmod(FMath::Abs(P.X * 0.13f + P.Y * 0.07f), 360.f), 0), P) : FTransform(FRotator::ZeroRotator, P, FVector(2.f, 1.f, 0.35f)));
		GraveISM->ClearInstances(); if (G.Num()) GraveISM->AddInstances(G, false, true);
	}
}


static FAutoConsoleCommandWithWorldAndArgs GEcoSpeed(TEXT("pt.eco.speed"), TEXT("pt.eco.speed <GameSpeed> (time-lapse the whole world)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTTimeSubsystem* T = W ? W->GetSubsystem<UPTTimeSubsystem>() : nullptr) T->SetGameSpeed(A.Num() ? FCString::Atof(*A[0]) : 1.f);
	}));


// S25 (GIDEON item 3/8): a family of 4-5 (man, woman, 2-3 clothed children) standing inside one styled hut; camera inside the doorway looking in
bool UPTEcosystemSubsystem::PoseFamilyInHut(int32 t, int32 h, float CamIn, float CamYawOff, float CamH)
{
	if (!Tribes.IsValidIndex(t) || h < 0 || h >= SocHutCount(t)) return false;
	float Ang = 0.f, HSz = 1.3f; const FVector Hc = HutSpot(t, h, &Ang, &HSz);
	const FVector Out = -FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0); const FVector Side = FVector(-Out.Y, Out.X, 0);
	const ETribe TT = Tribes[t].Tribe; const bool bStilt = TT == ETribe::Floresiensis;
	const float S = TT == ETribe::Denisovan ? 0.8f : 1.f; const float ZOff = bStilt ? 118.f : 0.f;
	const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE) return false;
	int32 Man = INDEX_NONE, Wom = INDEX_NONE; TArray<int32> Kids;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t) continue;
		const bool bAdult = A.AgeDays >= Species[HS]->MaturityDays;
		if (bAdult && !A.bFemale && Man == INDEX_NONE) Man = i; else if (bAdult && A.bFemale && Wom == INDEX_NONE) Wom = i;
		else if (!bAdult && A.AgeDays >= Species[HS]->MaturityDays * 0.25f && Kids.Num() < 3) Kids.Add(i);
	}
	for (int32 i : Posed) { AnimForce.Remove(i); } GPTPoseZOff.Reset(); GPTPoseKidAge.Reset(); Posed.Reset(); PTSetViewMinClear(140.f);
	Kids.RemoveAll([this, HS](int32 i) { return Agents[i].AgeDays >= Species[HS]->MaturityDays * 0.6f; }); // S26b: only real children (adolescents render near-adult)
	// S26: real children of this hut's tribe; spawn them for the shot if the tribe has fewer than 2
	while (Kids.Num() < 2 && Man != INDEX_NONE) { const int32 C = SpawnAgent(HS, Hc, Agents[Man].Group, Species[HS]->MaturityDays * (Kids.Num() ? 0.72f : 0.35f), (int8)t, 0); if (C == INDEX_NONE) break; Kids.Add(C); UE_LOG(LogTemp, Log, TEXT("[PTFam] spawned child %d for tribe %d"), C, t); }
	static const float KidAge[3] = { 0.35f, 0.72f, 0.5f };
	for (int32 k = 0; k < Kids.Num(); ++k) GPTPoseKidAge.Add(Kids[k], KidAge[k % 3]);
	{ // S26: hearth inside the hut (fire pit + warm light) so interiors read
		static TWeakObjectPtr<UPointLightComponent> GHL; static TWeakObjectPtr<UStaticMeshComponent> GHM;
		if (Visuals && !GHL.IsValid()) { UPointLightComponent* L = NewObject<UPointLightComponent>(Visuals); L->SetupAttachment(Visuals->GetRootComponent()); L->SetMobility(EComponentMobility::Movable); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(7.f); L->SetLightColor(FLinearColor(1.f, 0.74f, 0.52f)); L->SetAttenuationRadius(600.f); /* S27: natural warm, less saturated */ L->SetCastShadows(true); L->SetSourceRadius(20.f); L->RegisterComponent(); GHL = L; }
		if (Visuals && !GHM.IsValid()) if (UStaticMesh* FM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S2/SM_PT_FirePit.SM_PT_FirePit"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Visuals); C->SetupAttachment(Visuals->GetRootComponent()); C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(FM); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->RegisterComponent(); GHM = C; }
		bool bOkH = false; const FVector HP0 = Hc + Out * 70.f * (TT == ETribe::Denisovan ? 0.8f : 1.f); const float HZ = TraceGround(HP0.X, HP0.Y, bOkH);
		const FVector HP(HP0.X, HP0.Y, (bOkH ? HZ : Hc.Z) + ZOff);
		if (GHL.IsValid()) GHL->SetWorldLocation(HP + FVector(0, 0, 45.f));
		{ // S27: cool daylight fill from the doorway
			static TWeakObjectPtr<UPointLightComponent> GFL;
			if (Visuals && !GFL.IsValid()) { UPointLightComponent* F2 = NewObject<UPointLightComponent>(Visuals); F2->SetupAttachment(Visuals->GetRootComponent()); F2->SetMobility(EComponentMobility::Movable); F2->SetIntensityUnits(ELightUnits::Candelas); F2->SetIntensity(5.f); F2->SetLightColor(FLinearColor(0.78f, 0.86f, 1.f)); F2->SetAttenuationRadius(520.f); F2->SetCastShadows(false); F2->SetSourceRadius(80.f); F2->RegisterComponent(); GFL = F2; }
			if (GFL.IsValid()) GFL->SetWorldLocation(FVector(HP.X, HP.Y, HP.Z) + Out * 150.f * S + FVector(0, 0, 160.f));
		}
		if (GHM.IsValid()) { GHM->SetWorldLocation(HP); GHM->SetWorldScale3D(FVector(0.4f)); }
	}
	// local spots: +x toward the door, +y to the side (cm, before hut scale)
	static const FVector2D Spot[5] = { FVector2D(-110, 85), FVector2D(-110, -85), FVector2D(-20, 10), FVector2D(-40, -100), FVector2D(-45, 110) };
	TArray<int32> Who; if (Man != INDEX_NONE) Who.Add(Man); if (Wom != INDEX_NONE) Who.Add(Wom); Who.Append(Kids);
	for (int32 k = 0; k < Who.Num() && k < 5; ++k)
	{
		FPTAgent& A = Agents[Who[k]];
		A.Pos = Hc + (Out * Spot[k].X + Side * Spot[k].Y) * S; A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
		A.Yaw = Out.Rotation().Yaw + (k % 2 ? 12.f : -12.f); Posed.Add(Who[k]); if (ZOff > 0.f) GPTPoseZOff.Add(Who[k], ZOff);
	}
	UE_LOG(LogTemp, Log, TEXT("[PTFam] tribe %d hut %d centre %s family %d (kids %d) zoff %.0f"), t, h, *Hc.ToCompactString(), Who.Num(), Kids.Num(), ZOff);
	const float CamYaw = Out.Rotation().Yaw + 180.f + CamYawOff;
	return ViewPointAt(Hc + FVector(0, 0, ZOff), CamIn * S, CamH + ZOff, CamYaw, 90.f + ZOff);
}
static FAutoConsoleCommandWithWorldAndArgs GPTHutFamily(TEXT("pt.hutfamily"), TEXT("pt.hutfamily <tribe> <hut> [camIn=230] [yawoff=0] [camH=150]: family of 4-5 inside the hut, camera inside the door"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->PoseFamilyInHut(A.Num() ? FCString::Atoi(*A[0]) : 0, A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, A.Num() > 2 ? FCString::Atof(*A[2]) : 230.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f, A.Num() > 4 ? FCString::Atof(*A[4]) : 150.f);
	}));

// S26: one child of a tribe at its camp, eye-level, grass cleared locally around it (spawned for the shot if the tribe has none)
bool UPTEcosystemSubsystem::PoseKidShot(int32 t, float AgeFrac, float CamDist, float YawOff)
{
	if (!Tribes.IsValidIndex(t)) return false; const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE) return false;
	int32 Kid = INDEX_NONE, Adult = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t) continue; if (A.AgeDays < Species[HS]->MaturityDays) { if (Kid == INDEX_NONE) Kid = i; } else if (Adult == INDEX_NONE) Adult = i; }
	FVector Spot = Tribes[t].Village + FVector(-420.f, 380.f, 0.f); { bool bOkS = false; const float SZ = TraceGround(Spot.X, Spot.Y, bOkS); if (bOkS) Spot.Z = SZ; }
	{ static TMap<int32, int32> GKidByAge; const int32 Key = t * 100 + FMath::RoundToInt(AgeFrac * 100.f); if (const int32* Prev = GKidByAge.Find(Key)) if (Agents.IsValidIndex(*Prev) && Agents[*Prev].bAlive) { PTSetViewMinClear(40.f); } }
	Kid = INDEX_NONE; // S26b: always a fresh child of the asked age (older 'kids' render as adolescents)
	if (Kid == INDEX_NONE) { Kid = SpawnAgent(HS, Spot, Adult != INDEX_NONE ? Agents[Adult].Group : INDEX_NONE, Species[HS]->MaturityDays * AgeFrac, (int8)t, 0); UE_LOG(LogTemp, Log, TEXT("[PTKid] tribe %d had no child, spawned %d"), t, Kid); }
	if (Kid == INDEX_NONE) return false;
	for (int32 i : Posed) AnimForce.Remove(i); GPTPoseZOff.Reset(); GPTPoseKidAge.Reset(); Posed.Reset();
	FPTAgent& A = Agents[Kid]; A.Pos = Spot; A.Target = Spot; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
	const float CamYaw = 200.f + YawOff; A.Yaw = CamYaw + 180.f; Posed.Add(Kid); GPTPoseKidAge.Add(Kid, AgeFrac);
	ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(7)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(7), FBox(Spot - FVector(450.f, 450.f, 400.f), Spot + FVector(450.f, 450.f, 600.f)));
	const float Fl = Tribes[t].Tribe == ETribe::Floresiensis ? 0.62f : 1.f; const float Eye = (60.f + 70.f * AgeFrac) * Fl;
	UE_LOG(LogTemp, Log, TEXT("[PTKid] tribe %d kid %d age %.2f at %s eye %.0f person-actor %d"), t, Kid, AgeFrac, *Spot.ToCompactString(), Eye, A.Person);
	PTSetViewMinClear(30.f);
	return ViewPointAt(Spot, CamDist, Eye, CamYaw, Eye * 0.6f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTKidShot(TEXT("pt.kidshot"), TEXT("pt.kidshot <tribe> <agefrac> [camdist=240] [yawoff=0]: a child of the tribe at camp, eye-level, local grass clear"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->PoseKidShot(A.Num() ? FCString::Atoi(*A[0]) : 3, A.Num() > 1 ? FCString::Atof(*A[1]) : 0.35f, A.Num() > 2 ? FCString::Atof(*A[2]) : 240.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f);
	}));

// S27 (GIDEON item 4, culture): evening storytelling ring - the tribe seated in a circle round its fire, one elder standing and talking, one drumming
bool UPTEcosystemSubsystem::PoseStoryRing(int32 t, int32 Count, float Radius, float CamDist, float CamH, float YawOff)
{
	if (!Tribes.IsValidIndex(t) || !FirePos.IsValidIndex(t)) return false; const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE) return false;
	FVector F = FirePos[t]; { bool bOk = false; const float Z = TraceGround(F.X, F.Y, bOk); if (bOk) F.Z = Z; }
	TArray<int32> Adults, Kids;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t) continue; (A.AgeDays < Species[HS]->MaturityDays * 0.6f ? Kids : Adults).Add(i); }
	for (int32 i : Posed) AnimForce.Remove(i); GPTPoseZOff.Reset(); GPTPoseKidAge.Reset(); Posed.Reset(); PTSetViewMinClear(60.f);
	TArray<int32> Who; for (int32 k = 0; k < Adults.Num() && Who.Num() < Count - 3; ++k) Who.Add(Adults[k]); for (int32 k = 0; k < Kids.Num() && Who.Num() < Count; ++k) Who.Add(Kids[k]);
	const int32 N = Who.Num(); if (!N) return false;
	ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(9)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(9), FBox(F - FVector(Radius + 250.f, Radius + 250.f, 400.f), F + FVector(Radius + 250.f, Radius + 250.f, 600.f)));
	for (int32 k = 0; k < N; ++k)
	{
		FPTAgent& A = Agents[Who[k]]; const bool bKid = A.AgeDays < Species[HS]->MaturityDays * 0.6f;
		const float Ang = (float)k / N * 2.f * PI + 0.2f; const float R = (k == 0 ? Radius * 0.8f : Radius) * (bKid ? 0.85f : 1.f) + FMath::RandRange(-18.f, 18.f);
		A.Pos = F + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * R; A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
		A.Yaw = (F - A.Pos).Rotation().Yaw + FMath::RandRange(-10.f, 10.f); Posed.Add(Who[k]);
		AnimForce.Add(Who[k], k == 0 ? 14 /*Talk: the storyteller stands*/ : k == 3 ? 17 /*Drum*/ : 12 /*Sit*/);
	}
	UE_LOG(LogTemp, Log, TEXT("[PTStory] tribe %d ring of %d (kids %d) at %s"), t, N, FMath::Min(Kids.Num(), N), *F.ToCompactString());
	const float CamYaw = FMath::RadiansToDegrees(0.2f) + 180.f + YawOff; // camera behind the circle, opposite the storyteller
	return ViewPointAt(F, CamDist, CamH, CamYaw, 60.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTStoryRing(TEXT("pt.storyring"), TEXT("pt.storyring <tribe> [count=12] [radius=300] [camdist=700] [camH=260] [yawoff=0]: evening storytelling circle at the tribe fire"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->PoseStoryRing(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 12, A.Num() > 2 ? FCString::Atof(*A[2]) : 300.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 700.f, A.Num() > 4 ? FCString::Atof(*A[4]) : 260.f, A.Num() > 5 ? FCString::Atof(*A[5]) : 0.f);
	}));

// S27 (Gideon: "people from baby to elder"): one tribe's ages side by side on cleared grass - mother carrying a baby in a hide bundle, toddler, ~5, ~10, teen, man, woman, elder.
// Children/teen are fresh agents of the tribe (real child looks, kid hair, tribe outfits); the same lineup is reused for the close-ups (Mode 1 young end, 2 elder end).
static float GPTBabyZ = 95.f; static FAutoConsoleVariableRef CVBabyZ(TEXT("pt.ages.babyz"), GPTBabyZ, TEXT("S28: lineup baby height in the mother's arms"));
static float GPTBabyX = 0.f; static FAutoConsoleVariableRef CVBabyX(TEXT("pt.ages.babyx"), GPTBabyX, TEXT("S28"));
static float GPTBabyFwd = 30.f; static FAutoConsoleVariableRef CVBabyFwd(TEXT("pt.ages.babyfwd"), GPTBabyFwd, TEXT("S28"));
static int32 GPTMomAct = 25; static FAutoConsoleVariableRef CVMomAct(TEXT("pt.ages.momact"), GPTMomAct, TEXT("S29: mother's pose in the lineup (25 hold baby, 15 hug)"));
static float GPTFloDist = 0.55f; static FAutoConsoleVariableRef CVFloDist(TEXT("pt.ages.flodist"), GPTFloDist, TEXT("S29: extra camera distance factor for the (tiny) Floresiensis"));
static float GPTBabyYaw = 0.f; static FAutoConsoleVariableRef CVBabyYaw(TEXT("pt.ages.babyyaw"), GPTBabyYaw, TEXT("S28: lineup baby yaw"));
bool UPTEcosystemSubsystem::PoseAgeLineup(int32 t, int32 Mode, float Dist, int32 Skip)
{
	if (!Tribes.IsValidIndex(t)) return false; const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE) return false;
	const float Mat = Species[HS]->MaturityDays;
	static TMap<int32, TArray<int32>> GLine;
	TArray<int32>& L = GLine.FindOrAdd(t);
	bool bValid = L.Num() == 9; for (int32 i : L) if (!Agents.IsValidIndex(i) || !Agents[i].bAlive) bValid = false;
	FVector C = Tribes[t].Village + FVector(-300.f, 1500.f, 0.f);
	{ // open grass: nearest spot outside the hut ring where neither the line of people nor the camera (+Y side) is near any hut
		bool bFound = false;
		for (float R = 2000.f; R <= 4200.f && !bFound; R += 300.f) for (int32 q = 0; q < 24 && !bFound; ++q)
		{
			const float An = q * 2.f * PI / 24.f; const FVector Cand = Tribes[t].Village + FVector(FMath::Cos(An), FMath::Sin(An), 0.f) * R;
			const FVector Chk[4] = { Cand + FVector(-450.f, 0, 0), Cand + FVector(450.f, 0, 0), Cand + FVector(0, 700.f, 0), Cand + FVector(0, 350.f, 0) };
			bool bOkC = true;
			for (int32 ti = 0; ti < Tribes.Num() && bOkC; ++ti) { for (int32 hh = 0; hh < SocHutCount(ti) && bOkC; ++hh) { const FVector H = HutSpot(ti, hh, nullptr, nullptr); for (const FVector& X : Chk) if (FVector::Dist2D(X, H) < 900.f) bOkC = false; } if (FVector::Dist2D(Cand, Tribes[ti].Village) < 1200.f) bOkC = false; }
			if (bOkC && Skip-- <= 0) { C = Cand; bFound = true; } // Skip: take a later open spot (tree/rock in the first one)
		}
		UE_LOG(LogTemp, Log, TEXT("[PTAges] spot %s found %d"), *C.ToCompactString(), bFound ? 1 : 0);
	} { bool bOk = false; const float Z = TraceGround(C.X, C.Y, bOk); if (bOk) C.Z = Z; }
	if (!bValid)
	{
		L.Reset(); int32 Man = INDEX_NONE, Wom = INDEX_NONE, Mom = INDEX_NONE, Eld = INDEX_NONE, G = INDEX_NONE;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t || A.AgeDays < Mat) continue; G = A.Group;
			const bool bOld = A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.78f;
			if (bOld) { if (Eld == INDEX_NONE) Eld = i; continue; }
			if (!A.bFemale && Man == INDEX_NONE) Man = i; else if (A.bFemale && Wom == INDEX_NONE) Wom = i; else if (A.bFemale && Mom == INDEX_NONE) Mom = i;
		}
		if (Man == INDEX_NONE) { float BA = 1e30f; for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (A.bAlive && A.Species == HS && A.Tribe == t && !A.bFemale && A.AgeDays >= Mat && i != Eld && !(A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.85f) && A.AgeDays < BA) { BA = A.AgeDays; Man = i; } } } // S30: every lineup shows an adult man
		if (Man == INDEX_NONE) { Man = SpawnAgent(HS, C, G, Mat * 1.4f, (int8)t, 0); if (Agents.IsValidIndex(Man)) Agents[Man].bFemale = false; UE_LOG(LogTemp, Log, TEXT("[PTAges] tribe %d spawned man %d"), t, Man); }
		if (Mom == INDEX_NONE) { Mom = SpawnAgent(HS, C, G, Mat * 1.5f, (int8)t, 0); if (Agents.IsValidIndex(Mom)) Agents[Mom].bFemale = true; }
		if (Eld == INDEX_NONE) { Eld = SpawnAgent(HS, C, G, Mat * 3.f, (int8)t, 0); if (Agents.IsValidIndex(Eld)) Agents[Eld].AgeDays = Agents[Eld].LifeDays * 0.88f; UE_LOG(LogTemp, Log, TEXT("[PTAges] tribe %d spawned elder %d"), t, Eld); }
		static const float KidF[4] = { 0.15f, 0.31f, 0.62f, 0.88f };
		int32 Kid[4]; for (int32 k = 0; k < 4; ++k) { Kid[k] = SpawnAgent(HS, C, G, Mat * KidF[k], (int8)t, 0); if (Agents.IsValidIndex(Kid[k])) Agents[Kid[k]].bFemale = (k % 2) == 1; }
		const int32 Order[8] = { Mom, Kid[0], Kid[1], Kid[2], Kid[3], Man, Wom, Eld };
		for (int32 k = 0; k < 8; ++k) L.Add(Order[k]);
		{ const int32 Baby = SpawnAgent(HS, C, G, Mat * 0.03f, (int8)t, 0); if (Agents.IsValidIndex(Baby)) Agents[Baby].Mother = Mom; L.Add(Baby); } // S28: a real baby pawn held by the mother
		UE_LOG(LogTemp, Log, TEXT("[PTAges] tribe %d lineup mom %d kids %d %d %d %d man %d woman %d elder %d (elder age %.0f of life %.0f)"), t, Mom, Kid[0], Kid[1], Kid[2], Kid[3], Man, Wom, Eld, Agents.IsValidIndex(Eld) ? Agents[Eld].AgeDays : -1.f, Agents.IsValidIndex(Eld) ? Agents[Eld].LifeDays : -1.f);
	}
	if ((Mode >= 3 && Mode <= 5) || Mode >= 10) // S28 kid row (S31: Mode 10 + who*3 + view = neck close-up; who 0-5 kids g3 b3 g5 b5 g10 b10, 6 man, 7 woman, 8 elder; view 0 front 1 3/4 2 side): girl/boy at ~3, ~5, ~10 (fresh agents of the tribe), side by side, eye level. Mode 3 all six, 4 the four youngest, 5 the two 10-year-olds
	{
		static TMap<int32, TArray<int32>> GKids; TArray<int32>& KR = GKids.FindOrAdd(t);
		bool bOkK = KR.Num() == 6; for (int32 i : KR) if (!Agents.IsValidIndex(i) || !Agents[i].bAlive) bOkK = false;
		static const float KA[6] = { 0.19f, 0.19f, 0.31f, 0.31f, 0.62f, 0.62f };
		if (!bOkK) { KR.Reset(); int32 G = INDEX_NONE; if (Agents.IsValidIndex(L[5])) G = Agents[L[5]].Group; for (int32 k = 0; k < 6; ++k) { const int32 N = SpawnAgent(HS, C, G, Mat * KA[k], (int8)t, 0); if (Agents.IsValidIndex(N)) Agents[N].bFemale = (k % 2) == 0; KR.Add(N); } }
		for (int32 i : Posed) AnimForce.Remove(i); GPTPoseZOff.Reset(); GPTPoseKidAge.Reset(); Posed.Reset(); PTSetViewMinClear(30.f);
		for (int32 i : L) if (Agents.IsValidIndex(i)) Agents[i].Pos = C + FVector(0, -1600.f, 0); // lineup adults out of this shot
		if (Mode >= 10) for (int32 q = 0; q < 3; ++q) { const int32 Ai = L[5 + q]; if (!Agents.IsValidIndex(Ai)) continue; FPTAgent& A = Agents[Ai]; A.Pos = C + FVector((3.5f + q) * 70.f * FMath::Max(Tribes[t].Tribe == ETribe::Floresiensis ? 0.42f : 1.f, 0.55f) + 40.f, 0.f, 0.f); A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.Yaw = 90.f; Posed.Add(Ai); AnimForce.Add(Ai, 0); if (A.LifeDays > 0.f && q == 2) A.AgeDays = FMath::Max(A.AgeDays, A.LifeDays * 0.84f); }
		ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(10)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(10), FBox(C - FVector(650.f, 350.f, 400.f), C + FVector(650.f, 900.f, 600.f)));
		const float FlK = Tribes[t].Tribe == ETribe::Floresiensis ? 1.0f * (Agents.IsValidIndex(L[5]) ? Agents[L[5]].Scale : 0.62f) : 1.f; const float SpK = 70.f * FMath::Max(FlK, 0.55f);
		for (int32 k = 0; k < KR.Num(); ++k) if (Agents.IsValidIndex(KR[k]))
		{
			FPTAgent& A = Agents[KR[k]]; A.Pos = C + FVector((k - 2.5f) * SpK, 0.f, 0.f); A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f; A.Yaw = 90.f;
			Posed.Add(KR[k]); GPTPoseKidAge.Add(KR[k], KA[k]); AnimForce.Add(KR[k], 0);
		}
		for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && !Posed.Contains(i) && Species.IsValidIndex(Agents[i].Species) && Species[Agents[i].Species]->bIsHuman && FVector::Dist2D(Agents[i].Pos, C) < 1400.f) { FVector Dir = Agents[i].Pos - C; Dir.Z = 0.f; if (Dir.Y > 0.f) Dir.Y = -Dir.Y; Dir = Dir.GetSafeNormal(); if (Dir.IsNearlyZero()) Dir = FVector(0, -1, 0); Agents[i].Pos = C + Dir * 1800.f; Agents[i].Target = Agents[i].Pos; }
		if (Mode >= 10)
		{
			const int32 Who = Mode >= 100 ? (Mode - 100) / 10 : (Mode - 10) / 3, View = Mode >= 100 ? (Mode - 100) % 10 : (Mode - 10) % 3; /* S31b: Mode 100 + who*10 + view; view 3 = turned around, shot from the other side (the shaded side at midday) */ const int32 Ai = Who < 6 ? (KR.IsValidIndex(Who) ? KR[Who] : INDEX_NONE) : L[5 + (Who - 6)];
			if (!Agents.IsValidIndex(Ai)) return false;
			Agents[Ai].Pos.Y += 160.f * FMath::Max(FlK, 0.55f); Agents[Ai].Target = Agents[Ai].Pos; if (View == 3) Agents[Ai].Yaw = -90.f; // step out of the row toward the camera so neighbours don't block 3/4 and side views
			const FPTAgent& A = Agents[Ai]; FVector NeckW = A.Pos + FVector(0, 0, 100.f * FlK); float Sc = FlK;
			if (A.Person != INDEX_NONE && PersonPool.IsValidIndex(A.Person) && PersonPool[A.Person] && PersonPool[A.Person]->Body) { NeckW = PersonPool[A.Person]->Body->GetSocketLocation(TEXT("neck_02")); Sc = PersonPool[A.Person]->GetActorScale3D().X; }
			bool bOkG = false; const float GZ = TraceGround(A.Pos.X, A.Pos.Y, bOkG); FVector Lg = A.Pos; if (bOkG) Lg.Z = GZ;
			const float H = NeckW.Z - Lg.Z; UE_LOG(LogTemp, Log, TEXT("[PTNeck] tribe %d who %d view %d agent %d neckH %.0f scale %.2f"), t, Who, View, Ai, H, Sc);
			PTSetViewMinClear(10.f);
			return ViewPointAt(Lg, Dist * FMath::Max(Sc, 0.35f), H, View == 0 ? -90.f : View == 1 ? -45.f : View == 3 ? 90.f : 0.f, H);
		}
		FVector LocK = C; float EyeK = 95.f * FlK;
		if (Mode == 4) LocK = C + FVector(-1.f * SpK, 0, 0); else if (Mode == 5) { LocK = C + FVector(2.f * SpK, 0, 0); EyeK = 125.f * FlK; }
		UE_LOG(LogTemp, Log, TEXT("[PTAges] tribe %d kid row mode %d (girls %d %d %d boys %d %d %d)"), t, Mode, KR[0], KR[2], KR[4], KR[1], KR[3], KR[5]);
		return ViewPointAt(LocK, Dist * FMath::Max(FlK, 0.45f), EyeK, -90.f, EyeK * 0.7f);
	}
	for (int32 i : Posed) AnimForce.Remove(i); GPTPoseZOff.Reset(); GPTPoseKidAge.Reset(); Posed.Reset(); GPTBabyHolder.Reset(); PTSetViewMinClear(30.f);
	ALandscapeProxy::RemoveExclusionBox(PTGrassOwner(10)); ALandscapeProxy::AddExclusionBox(PTGrassOwner(10), FBox(C - FVector(650.f, 350.f, 400.f), C + FVector(650.f, 900.f, 600.f)));
	static const float KidF2[9] = { -1.f, 0.15f, 0.31f, 0.62f, 0.88f, -1.f, -1.f, -1.f, 0.03f };
	const float Fl = Tribes[t].Tribe == ETribe::Floresiensis ? 1.0f * (Agents.IsValidIndex(L[5]) ? Agents[L[5]].Scale : 0.62f) : 1.f; const float Sp = 95.f * (0.35f + 0.65f * Fl); // S28: Floresiensis agents are already ~0.62 scale on top of the 0.68 tribe scale
	for (int32 k = 0; k < L.Num(); ++k)
	{
		if (!Agents.IsValidIndex(L[k])) continue; FPTAgent& A = Agents[L[k]];
		A.Pos = k == 8 ? C + FVector(-3.5f * Sp + GPTBabyX * Fl, GPTBabyFwd * Fl, 0.f) : C + FVector((k - 3.5f) * Sp, (k % 2) ? 12.f : -12.f, 0.f); A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f; A.Yaw = 90.f; // face the camera, which stands on the far (+Y) side looking back at camp
		Posed.Add(L[k]); if (KidF2[k] > 0.f) GPTPoseKidAge.Add(L[k], KidF2[k]);
		AnimForce.Add(L[k], k == 0 ? GPTMomAct : k == 7 ? 27 : 0); if (k == 8) GPTBabyHolder.Add(L[8], L[0]); // S31: the baby stands in front of the mother's chest, she holds it (Hug) // mother cradles the baby, elder stoops, baby lies in her arms (Sleep pose lifted to her chest)
		if (k == 8) { A.Yaw = 90.f; }
	}
	if (Agents.IsValidIndex(L[7]) && Agents[L[7]].LifeDays > 0.f) Agents[L[7]].AgeDays = FMath::Max(Agents[L[7]].AgeDays, Agents[L[7]].LifeDays * 0.84f); // S28: lineup elder is past the 80% aged-look line
	for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && !Posed.Contains(i) && Species.IsValidIndex(Agents[i].Species) && Species[Agents[i].Species]->bIsHuman && FVector::Dist2D(Agents[i].Pos, C) < 1400.f)
	{ FVector Dir = Agents[i].Pos - C; Dir.Z = 0.f; if (Dir.Y > 0.f) Dir.Y = -Dir.Y; Dir = Dir.GetSafeNormal(); if (Dir.IsNearlyZero()) Dir = FVector(0, -1, 0); Agents[i].Pos = C + Dir * 1800.f; Agents[i].Target = Agents[i].Pos; } // S28: strays out of the shot (sent behind the lineup, away from the camera side)
	FVector Loc = C; float D = Dist * FMath::Max(Fl, 0.45f) * (Tribes[t].Tribe == ETribe::Floresiensis ? GPTFloDist : 1.f), Eye = 150.f * Fl * (Tribes[t].Tribe == ETribe::Floresiensis ? 0.8f : 1.f); // S28: distance scales with the tribe's size (Floresiensis was too far)
	if (Mode == 1) { Loc = C + FVector(-2.f * Sp, 0, 0); Eye = 115.f * Fl; } else if (Mode == 2) { Loc = C + FVector(2.5f * Sp, 0, 0); }
	else if (Mode == 6) { Loc = C + FVector(3.5f * Sp, 0, 0); Eye = 150.f * Fl; return ViewPointAt(Loc, D, Eye, -90.f, Eye * 0.95f); } // S31 elder face close-up
	else if (Mode == 7) { Loc = C + FVector(-3.5f * Sp, 0, 0); Eye = 125.f * Fl; return ViewPointAt(Loc, D, Eye, -90.f, Eye * 0.95f); } // S31 mother + held baby close-up
	return ViewPointAt(Loc, D, Eye, -90.f, Eye * 0.75f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTAgeLine(TEXT("pt.agelineup"), TEXT("pt.agelineup <tribe> [mode 0 wide|1 young end|2 elder end] [dist=760]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->PoseAgeLineup(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, A.Num() > 2 ? FCString::Atof(*A[2]) : 760.f, A.Num() > 3 ? FCString::Atoi(*A[3]) : 0);
	}));

// demo: show the condition systems on a real villager. Kind 0 late pregnancy, 1 mid pregnancy, 2 lost forearm (healed stump), 3 labour now (birth in her hut)
bool UPTEcosystemSubsystem::DemoCondition(int32 t, int32 Kind, float Dist, float Yaw)
{
	const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE || !Tribes.IsValidIndex(t)) return false; UPTSpeciesData* HD = Species[HS];
	int32 Best = INDEX_NONE; float BD = 1e30f; const FVector V = Tribes[t].Village;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t || A.AgeDays < HD->MaturityDays || (A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.75f) || Posed.Contains(i) || BabyMothers.Contains(i) || HutCrew.Contains(i)) continue;
		if (Kind != 2 && !A.bFemale) continue; if (Kind == 2 && A.bFemale) continue;
		const float D2 = FVector::DistSquared2D(A.Pos, V) + (A.Pregnant > 0.f ? 0.f : 1e8f) * (Kind != 2 ? 1.f : 0.f) + (A.LostLimbs > 0 ? 0.f : 1e8f) * (Kind == 2 ? 1.f : 0.f); if (D2 < BD) { BD = D2; Best = i; } }
	if (Best == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[PTCond] no candidate in tribe %d"), t); return false; }
	FPTAgent& A = Agents[Best];
	if (Kind == 0) A.Pregnant = HD->GestationDays * 0.1f; else if (Kind == 1) A.Pregnant = HD->GestationDays * 0.5f; else if (Kind == 3) A.Pregnant = 0.02f;
	else { if (A.LostLimbs < 1) A.LostLimbs = 1; SocLog(t, TEXT("A hunter who lost his forearm to a cave lion now makes tools by the fire.")); }
	if (Kind == 0 || Kind == 1) SocLog(t, TEXT("A woman of the camp is expecting; her mate stays close."));
	A.Target = A.Pos; A.Speed = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[PTCond] tribe %d kind %d agent %d preg %.1f of %.1f limbs %d"), t, Kind, Best, A.Pregnant, HD->GestationDays, A.LostLimbs);
	if (Kind != 3) { Posed.Add(Best); AnimForce.Add(Best, 0); } /* stand still for the camera; labour (3) walks to a hut and gives birth off screen */
	return ViewPointAt(A.Pos, Dist, 150.f, A.Yaw + 180.f + (Yaw != 0.f ? Yaw : (Kind == 2 ? 55.f : 90.f)), 105.f);
}
static bool PTViewCalfImpl(UPTEcosystemSubsystem* E, float Dist, float YawOff) { return E ? E->ViewMammothCalf(Dist, YawOff) : false; }
static FAutoConsoleCommandWithWorldAndArgs GPTViewCalf(TEXT("pt.view.calf"), TEXT("pt.view.calf [dist=1400] [yawoff=60]: frame a mammoth calf with its mother (makes one young if the herd has none)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { PTViewCalfImpl(W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr, A.Num() ? FCString::Atof(*A[0]) : 1400.f, A.Num() > 1 ? FCString::Atof(*A[1]) : 60.f); }));
bool UPTEcosystemSubsystem::ViewMammothCalf(float Dist, float YawOff)
{
	int32 MS = INDEX_NONE; for (int32 s = 0; s < Species.Num(); ++s) if (Species[s] && Species[s]->SpeciesId == FName(TEXT("Mammoth"))) MS = s; if (MS == INDEX_NONE) return false;
	const float Mat = Species[MS]->MaturityDays; int32 Calf = INDEX_NONE, NA = 0, NC = 0;
	for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == MS) { ++NA; if (Agents[i].AgeDays < Mat * 0.5f) { ++NC; if (Calf == INDEX_NONE && Agents.IsValidIndex(Agents[i].Mother) && Agents[Agents[i].Mother].bAlive) Calf = i; } }
	if (Calf == INDEX_NONE) // none with a living mother: make the youngest one a calf of the nearest adult cow
	{
		int32 Y = INDEX_NONE; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == MS && (Y == INDEX_NONE || Agents[i].AgeDays < Agents[Y].AgeDays)) Y = i;
		if (Y == INDEX_NONE) return false;
		int32 Mom = INDEX_NONE; float BD = 1e18f; for (int32 i = 0; i < Agents.Num(); ++i) if (i != Y && Agents[i].bAlive && Agents[i].Species == MS && Agents[i].bFemale && Agents[i].AgeDays > Mat) { const float d = FVector::DistSquared(Agents[i].Pos, Agents[Y].Pos); if (d < BD) { BD = d; Mom = i; } }
		Agents[Y].AgeDays = Mat * 0.2f; Agents[Y].Mother = Mom; Agents[Y].Scale = AdultScale(Agents[Y]) * FMath::Lerp(0.3f, 1.f, 0.2f);
		if (Mom != INDEX_NONE) Agents[Y].Pos = Agents[Mom].Pos + FVector(250.f, 180.f, 0.f);
		Calf = Y;
	}
	UE_LOG(LogTemp, Log, TEXT("[PTMam] mammoths %d calves %d view calf %d mother %d"), NA, NC, Calf, Agents[Calf].Mother);
	{ // S30: the herd migrates off the map edge - bring the calf's herd to open grass near a camp so it can be filmed (and seen in play)
		const int32 T = Tribes.IsValidIndex(UITribe) ? UITribe : (Tribes.IsValidIndex(1) ? 1 : 0); const FVector V = Tribes.IsValidIndex(T) ? Tribes[T].Village : FVector::ZeroVector;
		const FVector Cp = Agents[Calf].Pos; const bool bOff = Cp.X > Bounds.Max.X - 8000.f || Cp.X < Bounds.Min.X + 8000.f || Cp.Y > Bounds.Max.Y - 8000.f || Cp.Y < Bounds.Min.Y + 8000.f || FVector::Dist2D(Cp, V) > 25000.f;
		if (bOff && Tribes.IsValidIndex(T))
		{
			FVector Best = V + FVector(5000.f, 0, 0); float BS = -1.f;
			for (int32 k = 0; k < 16; ++k) { const FVector Q = V + FRotator(0, k * 22.5f, 0).Vector() * 5000.f; const float R = FVector::Dist2D(NearestRiver(Q), Q); const float Sc = FMath::Min(R, 6000.f); if (Sc > BS) { BS = Sc; Best = Q; } }
			const int32 Gp = Agents.IsValidIndex(Agents[Calf].Mother) ? Agents[Agents[Calf].Mother].Group : Agents[Calf].Group; int32 n = 0;
			for (int32 i = 0; i < Agents.Num(); ++i) { FPTAgent& H = Agents[i]; if (!H.bAlive || H.Species != MS || (i != Calf && i != H.Mother && H.Group != Gp && i != Agents[Calf].Mother)) continue;
				const FVector O = FVector(FMath::Cos(n * 1.3f), FMath::Sin(n * 1.3f), 0) * (350.f + 160.f * n); H.Pos = Best + O; { bool bT = false; const float TZ = TraceGround(H.Pos.X, H.Pos.Y, bT); H.Pos.Z = bT ? TZ : GroundZ(H.Pos.X, H.Pos.Y); } H.Target = H.Pos; H.State = EPTCreatureState::Graze; H.StateTime = 0.f; H.Speed = 0.f; ++n; }
			if (Agents.IsValidIndex(Agents[Calf].Mother)) { FPTAgent& Mo = Agents[Agents[Calf].Mother]; Agents[Calf].Pos = Mo.Pos + FVector(260.f, 160.f, 0.f); { bool bT = false; const float TZ = TraceGround(Agents[Calf].Pos.X, Agents[Calf].Pos.Y, bT); Agents[Calf].Pos.Z = bT ? TZ : GroundZ(Agents[Calf].Pos.X, Agents[Calf].Pos.Y); } }
			if (Groups.IsValidIndex(Gp)) { Groups[Gp].Goal = Best; Groups[Gp].GoalTimer = 600.f; }
			UE_LOG(LogTemp, Log, TEXT("[PTMam] herd %d brought to camp %d at %s (%d mammoths)"), Gp, T, *Best.ToCompactString(), n);
		}
	}
	const FVector P = Agents[Calf].Pos;
	{ const int32 Ci = Agents[Calf].Creature; APTCreature* C = CreaturePool.IsValidIndex(Ci) ? CreaturePool[Ci].Get() : nullptr; UE_LOG(LogTemp, Log, TEXT("[PTMam] calf %d pos %s state %d creature %d actor %s hidden %d mesh %s scale %.2f"), Calf, *P.ToCompactString(), (int32)Agents[Calf].State, Ci, C ? *C->GetActorLocation().ToCompactString() : TEXT("-"), C ? (int32)C->IsHidden() : -1, C && C->Body && C->Body->GetSkeletalMeshAsset() ? *C->Body->GetSkeletalMeshAsset()->GetName() : TEXT("-"), C ? C->GetActorScale3D().X : 0.f); }
	if (GPTMamNoView) return true;
	return ViewPointAt(P, Dist, 420.f, Agents[Calf].Yaw + YawOff, 90.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTDemoCond(TEXT("pt.demo.cond"), TEXT("pt.demo.cond <tribe> <0 late pregnancy|1 mid pregnancy|2 lost forearm|3 labour now> [dist=260]: show a condition on a villager and frame them"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->DemoCondition(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, A.Num() > 2 ? FCString::Atof(*A[2]) : 260.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f); }));


// ===== demo fresh start: camp site pick, relocation, the camp building itself =====
int32 UPTEcosystemSubsystem::TribeTe(int32 t) const { return Tribes.IsValidIndex(t) ? (int32)Tribes[t].Tribe : 0; }
FVector UPTEcosystemSubsystem::CampPos(int32 t) const { return Tribes.IsValidIndex(t) ? Tribes[t].Village : FVector::ZeroVector; }
bool UPTEcosystemSubsystem::CheckCampSpot(const FVector& P, int32 Self, FString& Why)
{
	if (RiverPts.Num() < 2) { Why = TEXT("no river data"); return true; }
	// anywhere on the land: only real problems refuse a spot (edge of the map, in/at the river, a cliff, on top of another tribe);
	// far from water is allowed with a warning - the people will walk for it
	if (P.X < Bounds.Min.X + 2500.f || P.X > Bounds.Max.X - 2500.f || P.Y < Bounds.Min.Y + 2500.f || P.Y > Bounds.Max.Y - 2500.f) { Why = TEXT("too close to the edge of the land"); return false; }
	const float DR = FVector::Dist2D(NearestRiver(P), P);
	if (DR < 900.f) { Why = TEXT("too close to the river (floods)"); return false; }
	const float BK = TribeBuildScale(Self); const float Rad = 1600.f * FMath::Max(BK, 0.6f);
	float Zmin = 1e9f, Zmax = -1e9f; for (int32 k = 0; k < 9; ++k) { const FVector Q = P + (k ? FVector(FMath::Cos(k * PI / 4.f), FMath::Sin(k * PI / 4.f), 0) * Rad : FVector::ZeroVector); const float Z = GroundZ(Q.X, Q.Y); Zmin = FMath::Min(Zmin, Z); Zmax = FMath::Max(Zmax, Z); }
	if (Zmax - Zmin > 750.f) { Why = FString::Printf(TEXT("ground too steep (%d m rise)"), (int32)((Zmax - Zmin) / 100.f)); return false; }
	for (int32 o = 0; o < Tribes.Num(); ++o) if (o != Self && FVector::Dist2D(Tribes[o].Village, P) < 5000.f) { Why = TEXT("too close to another tribe"); return false; }
	if (DR > 10000.f) { Why = FString::Printf(TEXT("ok - but water is far (%d m walk)"), (int32)(DR / 100.f)); return true; }
	Why = FString::Printf(TEXT("good: water %d m away"), (int32)(DR / 100.f)); return true;
}
void UPTEcosystemSubsystem::RandomCampSpot(int32 t)
{
	for (int32 n = 0; n < 400 && RiverPts.Num() > 4; ++n)
	{
		const int32 Idx = Rng.RandRange(2, RiverPts.Num() - 3);
		const FVector Dir = (RiverPts[Idx + 1] - RiverPts[Idx - 1]).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector) * (Rng.FRand() < 0.5f ? 1.f : -1.f);
		FVector P = RiverPts[Idx] + Side * Rng.FRandRange(3000.f, 8500.f); P.Z = GroundZ(P.X, P.Y);
		FString W; if (CheckCampSpot(P, t, W)) { PickSpot = P; bPickValid = true; PickWhy = W; PickFocus(); return; }
	}
	PickSpot = Tribes.IsValidIndex(t) ? Tribes[t].Village : FVector::ZeroVector; bPickValid = true; PickWhy = TEXT("the tribe's old camp"); PickFocus();
}
// camp picker: fly the free camera to the suggested spot (the player can then roam anywhere from there)
void UPTEcosystemSubsystem::PickFocus()
{
	if (UIMode != 1 || MenuPage != 3) return;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) if (PC->GetViewTarget() == Pn) { FVector L = PickSpot; L.Z = GroundZ(L.X, L.Y); Pn->SetActorLocation(L); }
}
void UPTEcosystemSubsystem::TryPickSpot(const FVector& P)
{
	FVector Q = P; Q.Z = GroundZ(Q.X, Q.Y); FString W; const bool bOk = CheckCampSpot(Q, TribeOfKind(PickKind), W);
	PickSpot = Q; bPickValid = bOk; PickWhy = W;
}
void UPTEcosystemSubsystem::RelocateTribe(int32 t, const FVector& P0)
{
	if (!Tribes.IsValidIndex(t)) return;
	FVector P = P0; P.Z = GroundZ(P.X, P.Y);
	for (int32 o = 0; o < Tribes.Num(); ++o) if (o != t && FVector::Dist2D(Tribes[o].Village, P) < 14000.f) { FVector Old = Tribes[t].Village; Tribes[t].Village = P; RelocateTribe(o, Old); Tribes[t].Village = Old; } // an AI tribe on that spot moves to our old one
	const FVector D = P - Tribes[t].Village; Tribes[t].Village = P;
	TSet<int32> Gs;
	for (FPTAgent& A : Agents) if (A.bAlive && A.Tribe == t) { A.Pos += D; A.Pos.Z = GroundZ(A.Pos.X, A.Pos.Y); A.Target += D; if (A.Group != INDEX_NONE) Gs.Add(A.Group); }
	for (int32 G : Gs) if (Groups.IsValidIndex(G)) { Groups[G].Home = P; Groups[G].Goal = P; }
	for (FPTSite& S : Sites) if (S.Tribe == t) { S.Pos += D; S.Pos.Z = GroundZ(S.Pos.X, S.Pos.Y); }
	// step 7: fire crackle follows the real fires (S2SoundTick)
	SocLog(t, TEXT("The people settle at a new camp site."));
	RebuildHuts(); S2RebuildSites(); RebuildObstacles(); FireScan = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[PTStart] tribe %d camp at %s"), t, *P.ToCompactString());
}
bool UPTEcosystemSubsystem::FreshNeedsHands(int32 t) const
{
	if (!GPTStartFresh || !TSoc.IsValidIndex(t)) return false;
	if (TSoc[t].Huts < 2) return true;
	for (const FPTSite& S : Sites) if (S.Tribe == t && !S.bDone && S.Type == PTB_FirePit) return true;
	return false;
}
void UPTEcosystemSubsystem::FreshGrow(int32 t, int32 N)
{
	if (!TSoc.IsValidIndex(t)) return; TSoc[t].Huts = N; TSoc[t].HutProg = 0.f; TSoc[t].bHutPaid = false;
	for (FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_FirePit) { S.Progress = 1.f; S.bDone = true; }
	RebuildHuts(); S2RebuildSites(); FireScan = 0.f;
}
void UPTEcosystemSubsystem::FreshTick(float Dt)
{
	if (!bS2Init || TSoc.Num() != Tribes.Num() || !Res || HumanSpecies == INDEX_NONE) return;
	if (!bFreshSites) { bFreshSites = true; for (int32 t = 0; t < Tribes.Num(); ++t) PlaceSite(t, PTB_FirePit, Tribes[t].Village + FVector(150.f, -250.f, 0), 0.f, false, 0.f); }
	FreshAcc += Dt; if (FreshAcc < 0.25f) return; const float St = FreshAcc; FreshAcc = 0.f;
	const float Mat = Species[HumanSpecies]->MaturityDays; bool bDirty = false;
	for (auto It = HutFetch.CreateIterator(); It; ++It) // a carrier who died, or whose hut is finished, puts the load back in the stores
	{
		const bool bAgent = Agents.IsValidIndex(It.Key()) && Agents[It.Key()].bAlive; const int32 Tt = bAgent ? Agents[It.Key()].Tribe : INDEX_NONE;
		if (bAgent && TSoc.IsValidIndex(Tt) && TSoc[Tt].bHutPaid) continue;
		if (It.Value().Amt > 0 && Res && Tribes.IsValidIndex(Tt)) Res->AddResource(Tribes[Tt].Tribe, It.Value().Res, It.Value().Amt);
		It.RemoveCurrent();
	}
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t]; const ETribe Tr = Tribes[t].Tribe; const FVector V = Tribes[t].Village;
		int32 Pop = 0; for (const FPTAgent& A : Agents) if (A.bAlive && A.Tribe == t && A.Species == HumanSpecies) ++Pop;
		// the rest of the camp follows the huts: drying rack, shrine, hide frame, healer hut (builders carry the materials as for any site)
		auto Has = [&](int32 Ty) { for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == Ty) return true; return false; };
		if (TS.Huts >= 2 && !Has(PTB_DryRack)) PlaceSite(t, PTB_DryRack, V + FVector(-650.f, 820.f, 0), 35.f, false, 0.f);
		else if (TS.Huts >= 3 && !Has(PTB_Shrine)) PlaceSite(t, PTB_Shrine, V + FVector(-300.f, -1100.f, 0), 0.f, false, 0.f);
		else if (TS.Huts >= 4 && !Has(PTB_HideFrame)) PlaceSite(t, PTB_HideFrame, V + FVector(700.f, 900.f, 0), 120.f, false, 0.f);
		else if (TS.Huts >= 5 && !Has(PTB_Healer)) PlaceSite(t, PTB_Healer, V + FVector(500.f, 650.f, 0) * 1.6f, 200.f, false, 0.f);
		else if (TS.Huts >= 3) S2AutoBuild(t, false); // workshop, story circle, burial ground, ritual ground as the camp grows
		const int32 Want = TS.Huts < 2 ? 2 : (Pop > TS.Huts * 4 + 2 && TS.Huts < 12 ? TS.Huts + 1 : TS.Huts);
		if (Want <= TS.Huts) continue;
		if (!TS.bHutPaid)
		{
			if (Res->GetAmount(Tr, EResourceType::Poles) >= 10 && Res->GetAmount(Tr, EResourceType::Hides) >= 4 && Res->GetAmount(Tr, EResourceType::Grass) >= 10)
			{ TS.bHutPaid = true; TS.bHutWait = false; TS.HutProg = 0.f; TS.HutStep = 0; TS.HutPoles = TS.HutGrass = TS.HutHides = 0; bDirty = true; // marked out: the builders carry each load from the stores (staged building)
			  SocLog(t, FString::Printf(TEXT("The people mark out hut %d and carry poles, hides and grass to it."), TS.Huts + 1)); }
			else { if (!TS.bHutWait) SocLog(t, TEXT("A new hut is needed; the gatherers bring poles, hides and grass.")); TS.bHutWait = true; continue; }
		}
		const FVector H = HutSpot(t, TS.Huts); int32 NB = 0;
		{ // the hut crew: up to 6 adults (not the hunters, the old or mothers of babies) carry its materials and raise it
			int32 NC = 0; bool bFire = false; for (const FPTSite& S : Sites) if (S.Tribe == t && !S.bDone && S.Type == PTB_FirePit) bFire = true;
			for (auto It = HutCrew.CreateIterator(); It; ++It) { const int32 c = *It; if (!Agents.IsValidIndex(c) || !Agents[c].bAlive || (Agents[c].Pregnant > 0.f && Agents[c].Pregnant < Species[HumanSpecies]->GestationDays * 0.4f)) { It.RemoveCurrent(); continue; } /* heavily pregnant women stop hauling poles */ if (Agents[c].Tribe == t) ++NC; }
			if (!bFire) for (int32 i = 0; i < Agents.Num() && NC < 6; ++i)
			{
				FPTAgent& G = Agents[i]; if (!G.bAlive || G.Tribe != t || G.Species != HumanSpecies || HutCrew.Contains(i) || G.AgeDays < Mat * 0.6f || (G.LifeDays > 0.f && G.AgeDays > G.LifeDays * 0.9f)) continue;
				if (G.Role == 1 || BabyMothers.Contains(i) || (G.Pregnant > 0.f && G.Pregnant < Species[HumanSpecies]->GestationDays * 0.4f) || G.bCaptive || Orders.Contains(i) || G.Carry > 0 || (Soc.IsValidIndex(i) && (Soc[i].Job == EPTJob::Hunter || Soc[i].Injury > 0))) continue;
				HutCrew.Add(i); ++NC; float HA = 0.f, HSz = 1.3f; const FVector Hc = HutSpot(t, TS.Huts, &HA, &HSz);
				if (G.State == EPTCreatureState::Work || G.State == EPTCreatureState::Wander) { G.State = EPTCreatureState::Work; G.StateTime = 0.f; G.Target = Hc + FVector(FMath::Cos(i * 1.3f), FMath::Sin(i * 1.3f), 0) * (265.f * HSz * 1.35f + 70.f); }
			}
		}
		ForNear(H, 650.f, [&](int32 j, float) { const FPTAgent& O = Agents[j]; if (O.bAlive && O.Tribe == t && O.Species == HumanSpecies && O.State == EPTCreatureState::Work && O.AgeDays >= Mat * 0.6f) ++NB; }); // adults (as ThinkHuman counts them)
		if (TS.HutStep < 0) { bDirty = true; TS.HutStep = 0; } // a load was dropped on the pile
		if (!NB) continue;
		const float Old = TS.HutProg; TS.HutProg = FMath::Max(Old, FMath::Min(HutAllowed(t), TS.HutProg + St * GPTHutRate * FMath::Min(NB, 6))); // only as far as the delivered material allows
		if (Old < 0.3f && TS.HutProg >= 0.3f) SocLog(t, FString::Printf(TEXT("Hut %d: the pole frame stands."), TS.Huts + 1));
		if (Old < 0.65f && TS.HutProg >= 0.65f) SocLog(t, FString::Printf(TEXT("Hut %d: covering the frame."), TS.Huts + 1));
		if (Rng.FRand() < St * 0.8f) S2Sound(TEXT("knap1"), H, 0.5f);
		const int32 Step = FMath::FloorToInt(TS.HutProg * 60.f); if (Step != TS.HutStep) { TS.HutStep = Step; bDirty = true; } // every pole and cover panel shows as it goes on
		if (TS.HutProg >= 1.f) { for (auto It = HutCrew.CreateIterator(); It; ++It) if (!Agents.IsValidIndex(*It) || Agents[*It].Tribe == t) It.RemoveCurrent(); TS.Huts++; TS.HutProg = 0.f; TS.bHutPaid = false; TS.HutStep = 0; TS.HutPoles = TS.HutGrass = TS.HutHides = 0; bDirty = true; SocLog(t, FString::Printf(TEXT("The builders finish a hut - %d huts in the camp."), TS.Huts)); UE_LOG(LogTemp, Log, TEXT("[PTStart] tribe %d hut %d done"), t, TS.Huts); }
	}
	if (bDirty) RebuildHuts();
}
static FAutoConsoleCommandWithWorldAndArgs GPTStartGrow(TEXT("pt.start.grow"), TEXT("pt.start.grow <tribe|-1 all> <huts>: fresh start test - finish the fire and N huts at once"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const int32 T = A.Num() ? FCString::Atoi(*A[0]) : -1, N = A.Num() > 1 ? FCString::Atoi(*A[1]) : 7; for (int32 t = 0; t < 4; ++t) if (T < 0 || T == t) E->FreshGrow(t, N); } }));
static FAutoConsoleCommandWithWorldAndArgs GPTStartPick(TEXT("pt.start.pick"), TEXT("pt.start.pick <tribe kind 0-3>: open the camp-site picker (menu page 3)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { E->EnterMenu(); E->PickKind = A.Num() ? FCString::Atoi(*A[0]) : 1; E->MenuPage = 3; E->RandomCampSpot(E->TribeOfKind(E->PickKind)); } }));
static FAutoConsoleCommandWithWorldAndArgs GPTViewSite(TEXT("pt.view.camp"), TEXT("pt.view.camp <tribe> [dist=2600] [height=1500] [yaw=35]: look at a tribe's camp centre"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; E->ViewPointAt(E->CampPos(t) + FVector(150.f, -250.f, 0), A.Num() > 1 ? FCString::Atof(*A[1]) : 2600.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 1500.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 35.f, 100.f); } }));

static FAutoConsoleCommandWithWorldAndArgs GPTViewBuild(TEXT("pt.view.build"), TEXT("pt.view.build <tribe> [dist=1300] [height=650] [yaw=35]: look at the hut being raised and log its delivered materials and carriers"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; E->ViewBuild(t, A.Num() > 1 ? FCString::Atof(*A[1]) : 1300.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 650.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 35.f); } }));
void UPTEcosystemSubsystem::ViewBuild(int32 t, float Dist, float H, float Yaw)
{
	if (!TSoc.IsValidIndex(t)) return; const FPTTribeSoc& TS = TSoc[t];
	int32 Car = 0, Loaded = 0; for (const auto& KV : HutFetch) if (Agents.IsValidIndex(KV.Key) && Agents[KV.Key].Tribe == t) { ++Car; if (KV.Value.Amt > 0) ++Loaded; }
	{ int32 AtHut = 0, Adults = 0, Work = 0, Near = 0; TMap<int32, int32> St; const FVector Hc = HutSpot(t, TS.Huts);
	  for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& G = Agents[i]; if (!G.bAlive || G.Tribe != t || !IsPerson(i) || G.AgeDays < Species[G.Species]->MaturityDays * 0.6f) continue; ++Adults; St.FindOrAdd((int32)G.State)++; if (G.State == EPTCreatureState::Work) ++Work; if (FVector::Dist2D(G.Target, Hc) < 900.f) ++AtHut; if (G.State == EPTCreatureState::Work && FVector::Dist2D(G.Pos, Hc) < 650.f) ++Near; }
	  FString SS; for (const auto& KV : St) SS += FString::Printf(TEXT("%d:%d "), KV.Key, KV.Value);
	  for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& G = Agents[i]; if (!G.bAlive || G.Tribe != t || !IsPerson(i) || G.AgeDays < Species[G.Species]->MaturityDays * 0.6f || !Soc.IsValidIndex(i)) continue;
		UE_LOG(LogTemp, Log, TEXT("[PTBuild]     #%d crew %d age %.0f life %.0f mat %.0f mom %d job %s role %d"), i, HutCrew.Contains(i) ? 1 : 0, G.AgeDays, G.LifeDays, Species[G.Species]->MaturityDays, BabyMothers.Contains(i) ? 1 : 0, PTJobName(Soc[i].Job), G.Role);
		if (0) UE_LOG(LogTemp, Log, TEXT("[PTBuild]     #%d job %s role %d state %d site %d fetch %d hutfetch %d carry %d target->hut %.0f target->camp %.0f"), i, PTJobName(Soc[i].Job), G.Role, (int32)G.State, Soc[i].Site, Fetch.Contains(i) ? 1 : 0, HutFetch.Contains(i) ? 1 : 0, G.Carry, FVector::Dist2D(G.Target, Hc), FVector::Dist2D(G.Target, Tribes[t].Village)); }
	  UE_LOG(LogTemp, Log, TEXT("[PTBuild]   adults %d working %d aiming at the hut %d building now %d  states %s needs-hands %d"), Adults, Work, AtHut, Near, *SS, FreshNeedsHands(t) ? 1 : 0); }
	UE_LOG(LogTemp, Log, TEXT("[PTBuild] tribe %d hut %d paid %d prog %.2f allowed %.2f delivered poles %d grass %d hides %d carriers %d (loaded %d) hauled %d"), t, TS.Huts + 1, TS.bHutPaid ? 1 : 0, TS.HutProg, HutAllowed(t), TS.HutPoles, TS.HutGrass, TS.HutHides, Car, Loaded, StatHauled);
	ViewPointAt(HutSpot(t, TS.Huts), Dist, H, Yaw, 60.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTEvents(TEXT("pt.events"), TEXT("pt.events: hands-off test summary - births, deaths, burials, kills, raids, huts per tribe + ecosystem stats"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->LogEvents(); }));
void UPTEcosystemSubsystem::LogEvents()
{
	UE_LOG(LogTemp, Log, TEXT("[PTEvents] day %d raids %d | %s"), Time ? Time->GetDayIndex() : -1, GPTRaidCount, *GetStatsString());
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		int32 Pop = 0, Kids = 0; for (const FPTAgent& A : Agents) if (A.bAlive && A.Tribe == t && A.Species == HumanSpecies) { ++Pop; if (A.AgeDays < Species[HumanSpecies]->MaturityDays) ++Kids; }
		UE_LOG(LogTemp, Log, TEXT("[PTEvents] tribe %d pop %d kids %d huts %d births %d deaths %d burials %d predator kills %d sites %d"), t, Pop, Kids, SocHutCount(t), Tribes[t].Births, Tribes[t].Deaths, Tribes[t].Burials, Tribes[t].PredatorKills, Sites.FilterByPredicate([t](const FPTSite& S) { return S.Tribe == t && S.bDone; }).Num());
	}
}

// ---- demo combat: arrows (helpers\combat v1). Flying arrows are drawn near the camera only; hits stick in adult men or game, misses stick in the ground ----
struct FPTArrowFx { TWeakObjectPtr<UStaticMeshComponent> C; FVector P = FVector::ZeroVector, V = FVector::ZeroVector; int32 Target = INDEX_NONE; float Life = 0.f; int32 Stuck = 0; bool bMiss = false; TWeakObjectPtr<AActor> Host; int32 HostAgent = INDEX_NONE; };
static TArray<FPTArrowFx> GPTArrows;
static UStaticMesh* PTArrowMesh(bool bStuck) { static UStaticMesh* M[2] = { nullptr, nullptr }; if (!M[bStuck]) { M[bStuck] = LoadObject<UStaticMesh>(nullptr, bStuck ? TEXT("/Game/PrimalTribes/Props/Combat/SM_Arrow_Stuck.SM_Arrow_Stuck") : TEXT("/Game/PrimalTribes/Props/Combat/SM_Arrow_Flint.SM_Arrow_Flint"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (M[bStuck]) M[bStuck]->AddToRoot(); } return M[bStuck]; }
FVector UPTEcosystemSubsystem::AimPoint(int32 To, AActor** Host, USkeletalMeshComponent** HostMesh)
{
	*Host = nullptr; *HostMesh = nullptr; if (!Agents.IsValidIndex(To)) return FVector::ZeroVector; const FPTAgent& T = Agents[To];
	if (Species[T.Species]->bIsHuman) { if (PersonPool.IsValidIndex(T.Person) && PersonPool[T.Person] && PersonPool[T.Person]->Body && !PersonPool[T.Person]->IsHidden()) { *Host = PersonPool[T.Person]; *HostMesh = PersonPool[T.Person]->Body; return PersonPool[T.Person]->Body->GetSocketLocation(TEXT("spine_03")); } return T.Pos + FVector(0, 0, 120.f); }
	if (CreaturePool.IsValidIndex(T.Creature) && CreaturePool[T.Creature] && CreaturePool[T.Creature]->Body && !CreaturePool[T.Creature]->IsHidden()) { *Host = CreaturePool[T.Creature]; *HostMesh = CreaturePool[T.Creature]->Body; return CreaturePool[T.Creature]->Body->Bounds.Origin; }
	return T.Pos + FVector(0, 0, Species[T.Species]->BodySizeCm.Z * 0.5f);
}
void UPTEcosystemSubsystem::FireArrow(int32 From, int32 To)
{
	if (!Visuals || !Agents.IsValidIndex(From) || !Agents.IsValidIndex(To)) return; const FPTAgent& A = Agents[From]; if (!PersonPool.IsValidIndex(A.Person) || !PersonPool[A.Person]) return;
	APTPerson* Pp = PersonPool[A.Person]; UStaticMesh* M = PTArrowMesh(false); if (!M) return;
	const FPTAgent& T = Agents[To]; if (Species[T.Species]->bIsHuman && (T.bFemale || T.AgeDays < Species[T.Species]->MaturityDays)) return; // never at women or children
	AActor* H = nullptr; USkeletalMeshComponent* HM = nullptr; FVector Tg = AimPoint(To, &H, &HM);
	const bool bMiss = Rng.FRand() < 0.3f; if (bMiss) Tg += FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * Rng.FRandRange(90.f, 260.f) - FVector(0, 0, 60.f);
	const FVector S = Pp->BowMesh && Pp->BowMesh->IsVisible() ? Pp->BowMesh->GetComponentLocation() : Pp->Body->GetSocketLocation(TEXT("hand_l"));
	const float Dh = FVector::Dist2D(S, Tg); const float Tt = FMath::Max(0.08f, Dh / GPTArrowSpeed);
	FVector V = (Tg - S) / Tt; V.Z += 0.5f * 980.f * Tt;
	if (GPTArrows.Num() > 90) { int32 Old = GPTArrows.IndexOfByPredicate([](const FPTArrowFx& X) { return X.Stuck != 0; }); if (Old == INDEX_NONE) Old = 0; if (GPTArrows[Old].C.IsValid()) GPTArrows[Old].C->DestroyComponent(); GPTArrows.RemoveAt(Old); }
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Visuals); C->SetStaticMesh(M); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetCastShadow(false); C->RegisterComponent();
	C->SetWorldLocationAndRotation(S, V.Rotation()); C->SetWorldScale3D(FVector(GPTArrowScale));
	FPTArrowFx F; F.C = C; F.P = S; F.V = V; F.Target = To; F.bMiss = bMiss; GPTArrows.Add(F); ++GPTArrowsFired;
	if (GPTArrowsFired <= 3 || GPTArrowsFired % 25 == 0) UE_LOG(LogTemp, Log, TEXT("[PTCombat] arrow %d from %d at %d dist %.0f miss %d"), GPTArrowsFired, From, To, Dh, bMiss ? 1 : 0);
}
void UPTEcosystemSubsystem::ArrowTick(float Dt)
{
	for (int32 k = GPTArrows.Num() - 1; k >= 0; --k)
	{
		FPTArrowFx& F = GPTArrows[k]; F.Life += Dt; UStaticMeshComponent* C = F.C.Get();
		bool bKill = !C;
		if (!bKill && F.Stuck == 0)
		{
			const FVector P0 = F.P; F.P += F.V * Dt; F.V.Z -= 980.f * Dt; C->SetWorldLocationAndRotation(F.P, F.V.Rotation());
			AActor* H = nullptr; USkeletalMeshComponent* HM = nullptr; const FVector Tg = (!F.bMiss && Agents.IsValidIndex(F.Target)) ? AimPoint(F.Target, &H, &HM) : FVector(1e9f);
			const bool bHit = !F.bMiss && FMath::PointDistToSegment(Tg, P0, F.P) < 60.f;
			bool bOkG = false; const float GZ = TraceGround(F.P.X, F.P.Y, bOkG);
			if (bHit && HM && H && GPTArrowsStuck >= 0)
			{
				int32 N = 0; for (const FPTArrowFx& O : GPTArrows) if (O.Stuck == 1 && O.Host.Get() == H) ++N;
				if (N >= 3) bKill = true;
				else
				{
					C->SetStaticMesh(PTArrowMesh(true)); C->SetWorldScale3D(FVector(1.f)); const FVector Dir = F.V.GetSafeNormal(); C->SetWorldLocationAndRotation(Tg - Dir * 4.f, Dir.Rotation() + FRotator(0, 0, Rng.FRandRange(0.f, 360.f)));
					const FName Bone = HM->FindClosestBone(Tg); C->AttachToComponent(HM, FAttachmentTransformRules::KeepWorldTransform, Bone);
					F.Stuck = 1; F.Life = 0.f; F.Host = H; ++GPTArrowsStuck;
					if (APTPerson* HP = Cast<APTPerson>(H)) { F.HostAgent = HP->AgentIndex; if (!HP->bDeadPose) HP->CombatOneShot(TEXT("HitReact_Arrow")); } else if (APTCreature* HC = Cast<APTCreature>(H)) { F.HostAgent = HC->AgentIndex; HC->PlayOneShot(TEXT("HitReact")); }
					if (Agents.IsValidIndex(F.Target)) SpawnBlood(Agents[F.Target].Pos, 25.f, F.V.Rotation().Yaw);
					if (GPTArrowsStuck <= 3 || GPTArrowsStuck % 20 == 0) UE_LOG(LogTemp, Log, TEXT("[PTCombat] arrow stuck %d in %s bone %s"), GPTArrowsStuck, *H->GetName(), *Bone.ToString());
				}
			}
			else if (bHit && !HM) bKill = true; // target not drawn
			else if (bOkG && F.P.Z < GZ + 2.f) { F.Stuck = 2; F.Life = 0.f; const FVector Dir = F.V.GetSafeNormal(); C->SetStaticMesh(PTArrowMesh(true)); C->SetWorldLocationAndRotation(FVector(F.P.X, F.P.Y, GZ + 2.f), Dir.Rotation()); }
			else if (F.Life > 4.f) bKill = true;
		}
		else if (!bKill && F.Stuck == 1)
		{
			AActor* H = F.Host.Get(); bool bGone = !H || H->IsHidden() || F.Life > 150.f;
			if (APTPerson* HP = Cast<APTPerson>(H)) bGone |= HP->AgentIndex != F.HostAgent; if (APTCreature* HC = Cast<APTCreature>(H)) bGone |= HC->AgentIndex != F.HostAgent;
			bKill = bGone;
		}
		else if (!bKill && F.Stuck == 2) bKill = F.Life > 30.f;
		if (bKill) { if (C) C->DestroyComponent(); GPTArrows.RemoveAtSwap(k); }
	}
}
static FAutoConsoleCommandWithWorldAndArgs GPTCbTest(TEXT("pt.combat.test"), TEXT("pt.combat.test <mode 0-4 | -1 clear> [target agent]: force combat gear/clips on posed and selected people (4 = bow, shoots at the target)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || !A.Num()) return; const int32 M = FCString::Atoi(*A[0]);
		TArray<int32> Who; for (int32 i : E->Posed) Who.Add(i); for (int32 i : E->SelSet) Who.AddUnique(i);
		if (M < 0) { GPTCbForce.Reset(); GPTCbForceTarget.Reset(); } else for (int32 i : Who) { GPTCbForce.Add(i, M); if (A.Num() > 1) GPTCbForceTarget.Add(i, FCString::Atoi(*A[1])); }
		UE_LOG(LogTemp, Log, TEXT("[PTCombat] test mode %d on %d people, arrows fired %d stuck %d"), M, Who.Num(), GPTArrowsFired, GPTArrowsStuck);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTViewFight(TEXT("pt.view.fight"), TEXT("pt.view.fight [kind 0 any|1 archer|2 melee|3 hunt] [dist=900] [height=260] [yawoff=70]: frame a fighter and his target"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
		const int32 K = A.Num() ? FCString::Atoi(*A[0]) : 0; const float Dist = A.Num() > 1 ? FCString::Atof(*A[1]) : 900.f, H = A.Num() > 2 ? FCString::Atof(*A[2]) : 260.f, Yo = A.Num() > 3 ? FCString::Atof(*A[3]) : 70.f;
		E->ViewFight(K, Dist, H, Yo);
	}));
bool UPTEcosystemSubsystem::ViewFight(int32 K, float Dist, float H, float Yo)
{
	int32 Best = INDEX_NONE, N = 0; float BestD = 1e12f; const FVector Cam = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& B = Agents[i]; if (!B.bAlive || !Species[B.Species]->bIsHuman || B.bFemale || !Agents.IsValidIndex(B.TargetAgent) || !Agents[B.TargetAgent].bAlive) continue;
		const bool bFight = B.State == EPTCreatureState::Raid || B.State == EPTCreatureState::Attack; const bool bHunt = B.State == EPTCreatureState::Hunt || B.State == EPTCreatureState::Ambush || (B.State == EPTCreatureState::Attack && !Species[Agents[B.TargetAgent].Species]->bIsHuman);
		const bool bHumT = Species[Agents[B.TargetAgent].Species]->bIsHuman;
		bool bOk = K == 0 ? (bFight || bHunt) : K == 1 ? (bFight && bHumT && i % 3 == 0) : K == 2 ? (bFight && bHumT && i % 3 != 0) : (bHunt && !bHumT);
		if (!bOk) continue; ++N;
		const float Dd = FVector::Dist2D(B.Pos, Agents[B.TargetAgent].Pos); const float Score = (K == 1 ? FMath::Abs(Dd - 1500.f) : Dd) + FVector::Dist2D(B.Pos, Cam) * 0.01f;
		if (Score < BestD) { BestD = Score; Best = i; }
	}
	UE_LOG(LogTemp, Log, TEXT("[PTCombat] view fight kind %d: %d candidates, pick %d"), K, N, Best);
	if (Best == INDEX_NONE) return false;
	const FPTAgent& B = Agents[Best]; const FPTAgent& T = Agents[B.TargetAgent]; const FVector Mid = (B.Pos + T.Pos) * 0.5f; FVector Dir = T.Pos - B.Pos; Dir.Z = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[PTCombat] fighter %d state %d target %d (%s) dist %.0f"), Best, (int32)B.State, B.TargetAgent, *Species[T.Species]->SpeciesId.ToString(), Dir.Size());
	return ViewPointAt(Mid, FMath::Max(Dist, Dir.Size() * 0.8f), H, Dir.Rotation().Yaw + Yo, 100.f);
}

// ---- demo birth sequence (helpers\birth v1) ----
struct FPTBirthDemo { int32 Tribe = -1, Mom = -1, Phase = -1; float T = 0.f; TArray<int32> Women; FVector Hut = FVector::ZeroVector, Door = FVector::ZeroVector; float Yaw = 0.f; };
static void PTHideBasket(APTPerson* Q, bool bHide) // S30: the woven-basket outfit accessory (Acc2) reads as a basket in arms during scripted scenes
{
	if (!Q || !Q->Body) return; TArray<USceneComponent*> Ch; Q->Body->GetChildrenComponents(false, Ch);
	for (USceneComponent* K : Ch) if (USkinnedMeshComponent* S3 = Cast<USkinnedMeshComponent>(K)) if (S3->GetSkinnedAsset() && S3->GetSkinnedAsset()->GetName().Contains(TEXT("Basket"))) S3->SetVisibility(!bHide);
}
static FPTBirthDemo GPTBirth;
int32 GPTStuckEvents = 0, GPTStuckGhosts = 0; // S32 (declared early via extern below)
static float GPTBirthCamYaw = 140.f; static FAutoConsoleVariableRef CVBirthCamYaw(TEXT("pt.birth.camyaw"), GPTBirthCamYaw, TEXT("demo: camera yaw offset for the birth presentation (180 = straight in front)"));
int32 GPTBirthDemoMom = INDEX_NONE; // S30: PTFamily holds the newborn welcome until the scripted birth scene ends
static UAnimSequence* PTBirthClip(const TCHAR* N) { return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Preg/Anims/A_MH_%s.A_MH_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); }
static FAutoConsoleCommandWithWorldAndArgs GPTBirthCmd(TEXT("pt.birth.demo"), TEXT("pt.birth.demo <tribe>: a late-term woman goes into labour in her hut (off screen), gives birth and presents the newborn at the door"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->BirthDemo(A.Num() ? FCString::Atoi(*A[0]) : 1); }));
bool UPTEcosystemSubsystem::BirthDemo(int32 t)
{
	const int32 HS = SpeciesIndex("Human"); if (HS == INDEX_NONE || !Tribes.IsValidIndex(t)) return false; UPTSpeciesData* HD = Species[HS];
	int32 Best = INDEX_NONE; float BD = 1e30f; TArray<int32> Wm;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HS || A.Tribe != t || !A.bFemale || A.AgeDays < HD->MaturityDays || (A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.75f) || BabyMothers.Contains(i)) continue;
		const float D2 = (A.Pregnant > 0.f ? 0.f : 1e9f) + FVector::DistSquared2D(A.Pos, Tribes[t].Village); if (D2 < BD) { BD = D2; Best = i; } }
	if (Best == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[PTBirth] no woman in tribe %d"), t); return false; }
	for (int32 i = 0; i < Agents.Num() && Wm.Num() < 4; ++i) { const FPTAgent& A = Agents[i]; if (i != Best && A.bAlive && A.Species == HS && A.Tribe == t && A.bFemale && A.AgeDays >= HD->MaturityDays && !BabyMothers.Contains(i)) Wm.Add(i); }
	GPTBirth = FPTBirthDemo(); GPTBirth.Tribe = t; GPTBirth.Mom = Best; GPTBirthDemoMom = Best; GPTBirth.Women = Wm; GPTBirth.Phase = 0; GPTBirth.T = 0.f;
	float Ang = 0.f, HSz = 1.3f; const FVector H = HutSpot(t, 0, &Ang, &HSz); bool bOk = false; const float Z = TraceGround(H.X, H.Y, bOk);
	GPTBirth.Hut = FVector(H.X, H.Y, bOk ? Z : GroundZ(H.X, H.Y)); const FVector Out = (GPTBirth.Hut - Tribes[t].Village).GetSafeNormal2D(); const FVector DirOut = Out.IsNearlyZero() ? FVector(1, 0, 0) : Out;
	GPTBirth.Door = GPTBirth.Hut - DirOut * 260.f * HSz; { bool b2 = false; const float Z2 = TraceGround(GPTBirth.Door.X, GPTBirth.Door.Y, b2); if (b2) GPTBirth.Door.Z = Z2; }
	GPTBirth.Yaw = (-DirOut).Rotation().Yaw; // facing out of the hut toward the camp
	FPTAgent& M = Agents[Best]; M.Pregnant = HD->GestationDays * 0.04f; // late term (g 0.96)
	SocLog(t, TEXT("A mother-to-be, heavy with child, rests by her hut."));
	UE_LOG(LogTemp, Log, TEXT("[PTBirth] start tribe %d mom %d women %d hut %s"), t, Best, Wm.Num(), *GPTBirth.Hut.ToCompactString());
	return ViewPointAt(GPTBirth.Door, 420.f, 150.f, GPTBirth.Yaw + 90.f, 110.f);
}
void UPTEcosystemSubsystem::BirthDemoTick(float Dt)
{
	FPTBirthDemo& B = GPTBirth; if (B.Phase < 0 || !Agents.IsValidIndex(B.Mom)) return;
	B.T += Dt; FPTAgent& M = Agents[B.Mom];
	auto Pp = [this](int32 i) -> APTPerson* { return (Agents.IsValidIndex(i) && PersonPool.IsValidIndex(Agents[i].Person)) ? PersonPool[Agents[i].Person].Get() : nullptr; };
	auto Place = [&](int32 i, const FVector& P, float Yaw) { if (APTPerson* Q = Pp(i)) { Q->SetActorLocationAndRotation(P, FRotator(0, Yaw - 90.f, 0)); Q->SetActorHiddenInGame(false); } Agents[i].Pos = P; Agents[i].Target = P; Agents[i].Speed = 0.f; };
	const FVector Side = FRotator(0, B.Yaw + 90.f, 0).Vector(), Fwd = FRotator(0, B.Yaw, 0).Vector();
	auto Next = [&](int32 Ph) { B.Phase = Ph; B.T = 0.f; };
	if (B.Phase >= 0 && B.Phase <= 3) { TArray<int32> Crew = B.Women; Crew.Add(B.Mom); for (int32 c : Crew) if (APTPerson* Q = Pp(c)) { PTHideBasket(Q, true); Q->bNoProps = true; if (Q->Tool) Q->Tool->SetVisibility(false); if (Q->Tool2) Q->Tool2->SetVisibility(false); } } // S30: no baskets/tools in the birth scene
	if (B.Phase == 0) // late belly at the hut door (Pregnant_Idle)
	{
		if (!Pp(B.Mom)) return; Scripted.Add(B.Mom); Place(B.Mom, B.Door, B.Yaw); Pp(B.Mom)->SetCondition(1.f, Pp(B.Mom)->KStump); if (B.T < 0.1f + Dt) if (UAnimSequence* S = PTBirthClip(TEXT("Pregnant_Idle"))) Pp(B.Mom)->ScenePlay(S, false);
		if (B.T > 5.f) { Next(1); SocLog(B.Tribe, TEXT("Her time has come: she goes into the hut with the midwife; the women gather at the door.")); ViewPointAt(B.Door + Fwd * 150.f, 950.f, 260.f, B.Yaw + 30.f, 120.f); }
	}
	else if (B.Phase == 1) // labour inside the hut, off screen; women wait outside
	{
		Place(B.Mom, B.Hut, B.Yaw + 180.f); if (APTPerson* Q = Pp(B.Mom)) if (B.T < 0.1f + Dt) if (UAnimSequence* S = PTBirthClip(TEXT("Labour_Kneel_Hut"))) Q->ScenePlay(S, false);
		for (int32 k = 0; k < B.Women.Num(); ++k) { const int32 w = B.Women[k]; if (!Pp(w)) continue; Scripted.Add(w);
			if (k == 0) { Place(w, B.Hut - Fwd * 45.f + Side * 40.f, B.Yaw + 180.f); if (B.T < 0.1f + Dt) if (UAnimSequence* S = PTBirthClip(TEXT("Midwife_Assist_Kneel"))) Pp(w)->ScenePlay(S, false); } // inside with her
			else { Place(w, B.Door + Fwd * 220.f + Side * (k - 2) * 110.f, B.Yaw + 180.f); if (B.T < 0.1f + Dt) if (UAnimSequence* S = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/PrimalTribes/People/Preg/Anims/A_MH_Pregnant_Idle.A_MH_Pregnant_Idle"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { (void)S; Pp(w)->SceneStop(); } } }
		if (APTPerson* Q = Pp(B.Mom)) Q->SetActorHiddenInGame(true); // off screen inside the hut
		if (B.Women.Num() && Pp(B.Women[0])) Pp(B.Women[0])->SetActorHiddenInGame(true);
		if (B.T > 8.f) { M.Pregnant = 0.0001f; Next(2); }
	}
	else if (B.Phase == 2) // the sim delivers the baby (GiveBirth) on its next tick
	{
		if (APTPerson* Q = Pp(B.Mom)) Q->SetActorHiddenInGame(true);
		if (M.Pregnant <= 0.f || B.T > 2.f) { M.Pregnant = 0.f; if (APTPerson* Q = Pp(B.Mom)) Q->SetCondition(0.f, Q->KStump); Next(3); SocLog(B.Tribe, TEXT("A newborn cries in the hut! Mother and child are well.")); ViewPointAt(B.Door + Fwd * 30.f, 360.f, 175.f, B.Yaw + GPTBirthCamYaw, 135.f); } // S30: in front of the mother (3/4), women at the sides
	}
	else if (B.Phase == 3) // present the newborn at the door, the women cheer
	{
		Place(B.Mom, B.Door, B.Yaw); if (APTPerson* Q = Pp(B.Mom)) { if (B.T < 0.1f + Dt) { if (UAnimSequence* S = PTBirthClip(TEXT("Mother_Present_Newborn"))) Q->ScenePlay(S, true); } Q->BundleInArms(Fwd); }
		for (int32 k = 0; k < B.Women.Num(); ++k) { const int32 w = B.Women[k]; if (!Pp(w)) continue; { const float Sd = (k % 2 ? 1.f : -1.f) * (170.f + (k / 2) * 95.f); const FVector Wp = B.Door + Fwd * (120.f + (k / 2) * 40.f) + Side * Sd; Place(w, Wp, (B.Door - Wp).Rotation().Yaw); } /* S30: women flank the mother */ if (B.T < 0.1f + Dt) if (UAnimSequence* S = PTBirthClip(TEXT("Tribe_Cheer_Birth"))) Pp(w)->ScenePlay(S, false); }
		if (B.T > 5.3f) Next(4); // S30: end on the clip's last frame (cradle, facing out); after that the sim takes her back
	}
	else
	{
		for (int32 w : B.Women) { Scripted.Remove(w); if (APTPerson* Q = Pp(w)) { Q->bNoProps = false; Q->SceneStop(); } }
		if (APTPerson* Q = Pp(B.Mom)) { Q->bNoProps = false; PTHideBasket(Q, false); }
		for (int32 w : B.Women) if (APTPerson* Q = Pp(w)) PTHideBasket(Q, false);
		Scripted.Remove(B.Mom); if (APTPerson* Q = Pp(B.Mom)) Q->SceneStop();
		GPTBirthDemoMom = INDEX_NONE; if (TSoc.IsValidIndex(B.Tribe) && !TSoc[B.Tribe].Gather && !TSoc[B.Tribe].Ritual && M.bAlive) StartGather(B.Tribe, PTG_Welcome, M.Pos, 0.6f, B.Mom);
		UE_LOG(LogTemp, Log, TEXT("[PTBirth] done tribe %d mom %d"), B.Tribe, B.Mom); B.Phase = -1;
	}
}

// ---- S30 demo: staged battle and hunt (so bows, arrows and melee are on camera) ----
struct FPTBattleDemo { TArray<int32> SideA, SideB; float T = -1.f; int32 Kind = 0; int32 Prey = INDEX_NONE; };
static FPTBattleDemo GPTBattle;
struct FPTBattleCam { int32 Mode = -1; float Sc = 1.f; int32 A = INDEX_NONE, B = INDEX_NONE; float Yaw = 0.f, H = 200.f, D = 600.f, LookZ = 110.f, Check = 0.f; };
static FPTBattleCam GPTBCam;
static float GPTBattleSecs = 45.f; static FAutoConsoleVariableRef CVBattleSecs(TEXT("pt.battle.secs"), GPTBattleSecs, TEXT("demo: how long the staged battle/hunt keeps its fighters engaged"));
static FAutoConsoleCommandWithWorldAndArgs GPTBattleCmd(TEXT("pt.battle.demo"), TEXT("pt.battle.demo <attacker> <defender> [men per side=6]: staged fight on open ground, archers behind the spearmen"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->BattleDemo(A.IsValidIndex(0) ? FCString::Atoi(*A[0]) : 0, A.IsValidIndex(1) ? FCString::Atoi(*A[1]) : 1, A.IsValidIndex(2) ? FCString::Atoi(*A[2]) : 6); }));
static FAutoConsoleCommandWithWorldAndArgs GPTHuntCmd(TEXT("pt.hunt.demo"), TEXT("pt.hunt.demo <tribe>: three hunters (one archer) stalk the nearest deer"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->HuntDemo(A.IsValidIndex(0) ? FCString::Atoi(*A[0]) : 1); }));
bool UPTEcosystemSubsystem::PTFightMan(int32 i, int32 t) const
{
	if (!Agents.IsValidIndex(i)) return false; const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Tribe != t || A.bFemale || !Species.IsValidIndex(A.Species) || !Species[A.Species] || !Species[A.Species]->bIsHuman) return false;
	const UPTSpeciesData* HD = Species[A.Species]; return !FamChild(i) && A.AgeDays >= HD->MaturityDays && !(A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.8f);
}
void UPTEcosystemSubsystem::PTPlaceAgent(int32 i, const FVector& P, float Yaw)
{
	FPTAgent& A = Agents[i]; bool bOk = false; const float Z = TraceGround(P.X, P.Y, bOk); FVector Q(P.X, P.Y, bOk ? Z : GroundZ(P.X, P.Y));
	A.Pos = Q; A.Target = Q; A.Yaw = Yaw; A.Speed = 0.f;
	if (Species[A.Species]->bIsHuman && PersonPool.IsValidIndex(A.Person) && PersonPool[A.Person]) PersonPool[A.Person]->SetActorLocationAndRotation(Q, FRotator(0, Yaw - 90.f, 0), false, nullptr, ETeleportType::ResetPhysics);
}
bool UPTEcosystemSubsystem::BattleDemo(int32 ta, int32 tb, int32 N)
{
	if (!Tribes.IsValidIndex(ta) || !Tribes.IsValidIndex(tb) || ta == tb) return false;
	FPTBattleDemo& B = GPTBattle; B = FPTBattleDemo(); B.Kind = 0;
	{ // own young men first, then own older men, then allies (A: any tribe but the defender; B: the rest)
		auto Fill = [&](TArray<int32>& S, int32 T, bool bAny, int32 NotT, const TArray<int32>& Taken) { for (int32 pass = 0; pass < 2; ++pass) for (int32 i = 0; i < Agents.Num() && S.Num() < N; ++i) { if (S.Contains(i) || Taken.Contains(i)) continue; const FPTAgent& A = Agents[i];
			if (!A.bAlive || A.bFemale || !Species[A.Species]->bIsHuman || A.Tribe < 0 || A.AgeDays < Species[A.Species]->MaturityDays * 0.85f) continue; if (bAny ? (A.Tribe == NotT || A.Tribe == T) : A.Tribe != T) continue;
			const bool bOld = A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.8f; if (pass == 0 && bOld) continue; if (A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.95f) continue; S.Add(i); } };
		Fill(B.SideA, ta, false, tb, B.SideB); Fill(B.SideB, tb, false, ta, B.SideA); Fill(B.SideA, ta, true, tb, B.SideB); Fill(B.SideB, tb, true, ta, B.SideA);
	}
	GPTBattleMen.Empty(); for (int32 i : B.SideA) GPTBattleMen.Add(i); for (int32 i : B.SideB) GPTBattleMen.Add(i);
	if (B.SideA.Num() < 2 || B.SideB.Num() < 2) { for (int32 t = 0; t < Tribes.Num(); ++t) { int32 Mm = 0, Ad = 0, El = 0; for (const FPTAgent& A : Agents) if (A.bAlive && A.Tribe == t && Species[A.Species]->bIsHuman && !A.bFemale) { ++Mm; if (A.AgeDays >= Species[A.Species]->MaturityDays) ++Ad; if (A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.75f) ++El; } UE_LOG(LogTemp, Warning, TEXT("[PTBattle] tribe %d males %d adult %d elder %d"), t, Mm, Ad, El); }
		UE_LOG(LogTemp, Warning, TEXT("[PTBattle] not enough men (%d vs %d)"), B.SideA.Num(), B.SideB.Num()); return false; }
	FVector Dir = (Tribes[ta].Village - Tribes[tb].Village).GetSafeNormal2D(); if (Dir.IsNearlyZero()) Dir = FVector(1, 0, 0);
	FVector Spot = Tribes[tb].Village + Dir * 2600.f; { float BestR = -1.f; for (int32 k = 0; k < 16; ++k) { const FVector Dk = Dir.RotateAngleAxis((k % 2 ? 1.f : -1.f) * ((k + 1) / 2) * 22.5f, FVector::UpVector); const FVector C = Tribes[tb].Village + Dk * 2600.f; const float R = FVector::Dist2D(C, NearestRiver(C)); if (R > BestR) { BestR = R; Spot = C; Dir = Dk; } if (R > 3500.f) break; } }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
	auto Line = [&](const TArray<int32>& S, float Sign) { int32 m = 0, a = 0; for (int32 i : S) { const bool bArch = (i % 3) == 0; const float Back = bArch ? 1300.f : 450.f; const int32 k = bArch ? a++ : m++;
		const FVector P = Spot + Dir * Sign * Back + Side * ((k % 2 ? 1.f : -1.f) * (90.f + (k / 2) * 190.f)); PTPlaceAgent(i, P, (Dir * -Sign).Rotation().Yaw); } };
	Line(B.SideA, 1.f); Line(B.SideB, -1.f);
	B.T = 0.f; BattleTick(0.f);
	SocLog(tb, TEXT("Raiders! Spearmen form a line; archers draw behind them."));
	UE_LOG(LogTemp, Log, TEXT("[PTBattle] battle %d vs %d: %d vs %d men at %s"), ta, tb, B.SideA.Num(), B.SideB.Num(), *Spot.ToCompactString());
	return ViewPointAt(Spot, 1700.f, 420.f, Dir.Rotation().Yaw + 90.f, 120.f);
}
bool UPTEcosystemSubsystem::HuntDemo(int32 t)
{
	if (!Tribes.IsValidIndex(t)) return false; const int32 DS = SpeciesIndex("Deer"); if (DS == INDEX_NONE) return false;
	FPTBattleDemo& B = GPTBattle; B = FPTBattleDemo(); B.Kind = 1;
	int32 Arch = INDEX_NONE; TArray<int32> Oth;
	for (int32 i = 0; i < Agents.Num(); ++i) if (PTFightMan(i, t)) { if ((i % 3) == 0 && Arch == INDEX_NONE) Arch = i; else if (Oth.Num() < 2 && (i % 3) != 0) Oth.Add(i); }
	if (Arch != INDEX_NONE) B.SideA.Add(Arch); B.SideA.Append(Oth); if (!B.SideA.Num()) return false; GPTBattleMen.Empty(); for (int32 i : B.SideA) GPTBattleMen.Add(i);
	float BD = 1e30f; for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& D = Agents[i]; if (!D.bAlive || D.Species != DS) continue; const float D2 = FVector::DistSquared2D(D.Pos, Tribes[t].Village); if (D2 < BD) { BD = D2; B.Prey = i; } }
	if (B.Prey == INDEX_NONE) return false;
	FPTAgent& Pr = Agents[B.Prey]; Pr.State = EPTCreatureState::Graze; Pr.Fear = 0.f;
	{ FVector Best = Tribes[t].Village + FVector(1800, 0, 0); float BR = -1.f; for (int32 k = 0; k < 12; ++k) { const FVector C = Tribes[t].Village + FRotator(0, k * 30.f, 0).Vector() * 2200.f; const float R = FVector::Dist2D(C, NearestRiver(C)); if (R > BR) { BR = R; Best = C; } if (R > 4000.f) break; }
	  FVector Dv = (Best - Tribes[t].Village).GetSafeNormal2D(); PTPlaceAgent(B.Prey, Best, Dv.Rotation().Yaw + 90.f); } // S30: the deer grazes at the camp edge in the open, so the hunt is filmable
	const FVector Dir = (Tribes[t].Village - Pr.Pos).GetSafeNormal2D().IsNearlyZero() ? FVector(1, 0, 0) : (Tribes[t].Village - Pr.Pos).GetSafeNormal2D(); const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
	for (int32 k = 0; k < B.SideA.Num(); ++k) { const int32 i = B.SideA[k]; const bool bArch = (i % 3) == 0; PTPlaceAgent(i, Pr.Pos + Dir * (bArch ? 1300.f : 1500.f) + Side * (k - 1) * 380.f, (-Dir).Rotation().Yaw); }
	B.T = 0.f; BattleTick(0.f);
	SocLog(t, TEXT("Hunters creep up on a deer; the bowman nocks an arrow."));
	UE_LOG(LogTemp, Log, TEXT("[PTBattle] hunt tribe %d: %d hunters on deer %d"), t, B.SideA.Num(), B.Prey);
	return ViewPointAt(Pr.Pos + Dir * 700.f, 1300.f, 320.f, Dir.Rotation().Yaw + 75.f, 110.f);
}
void UPTEcosystemSubsystem::BattleTick(float Dt)
{
	if (GPTBCam.Mode >= 0) { if (GPTBattle.T < -0.5f) GPTBCam.Mode = -1; else BattleCamUpdate(false); }
	FPTBattleDemo& B = GPTBattle; if (B.T < 0.f) return; B.T += Dt; if (B.T > GPTBattleSecs) { UE_LOG(LogTemp, Log, TEXT("[PTBattle] done kind %d"), B.Kind); B.T = -1.f; GPTBattleMen.Empty(); return; }
	auto Nearest = [&](int32 i, const TArray<int32>& Foes) { int32 Bi = INDEX_NONE; float Bd = 1e30f; for (int32 f : Foes) if (Agents.IsValidIndex(f) && Agents[f].bAlive) { const float d = FVector::DistSquared2D(Agents[i].Pos, Agents[f].Pos) + ((f % 3) == 0 ? 4e6f : 0.f); if (d < Bd) { Bd = d; Bi = f; } } return Bi; };
	auto Engage = [&](const TArray<int32>& S, const TArray<int32>& Foes, EPTCreatureState St) { for (int32 i : S) { if (!Agents.IsValidIndex(i) || !Agents[i].bAlive) continue; FPTAgent& A = Agents[i];
		if (A.Health < 20.f && (i % 3) != 0) continue; // badly wounded spearmen may fall back
		if (!Agents.IsValidIndex(A.TargetAgent) || !Agents[A.TargetAgent].bAlive || (B.Kind == 0 && !Foes.Contains(A.TargetAgent))) A.TargetAgent = Nearest(i, Foes);
		if (Agents.IsValidIndex(A.TargetAgent)) { A.State = St; A.StateTime = 0.f; } } };
	if (B.Kind == 0) { Engage(B.SideA, B.SideB, EPTCreatureState::Raid); Engage(B.SideB, B.SideA, EPTCreatureState::Attack); }
	else { TArray<int32> P; if (Agents.IsValidIndex(B.Prey) && Agents[B.Prey].bAlive) P.Add(B.Prey); else { B.T = GPTBattleSecs - 6.f; } Engage(B.SideA, P, EPTCreatureState::Attack); if (B.T < 8.f) for (int32 i : B.SideA) if ((i % 3) != 0 && Agents.IsValidIndex(i) && Agents[i].bAlive) { Agents[i].State = EPTCreatureState::Ambush; Agents[i].Target = Agents[i].Pos; Agents[i].Speed = 0.f; } } // spearmen wait in ambush while the bowman shoots
}


static FAutoConsoleCommandWithWorldAndArgs GPTViewBattleCmd(TEXT("pt.view.battle"), TEXT("pt.view.battle <0 wide|1 archer over the shoulder|2 melee pair, clear foreground|3 hunt> [dist scale=1]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->ViewBattle(A.IsValidIndex(0) ? FCString::Atoi(*A[0]) : 0, A.IsValidIndex(1) ? FCString::Atof(*A[1]) : 1.f); }));
// S30 v2: battle cameras track the chosen fighters every frame and keep a clear line of sight (trace vs trees/terrain/people; swing round or rise when blocked)
bool UPTEcosystemSubsystem::ViewBattle(int32 Mode, float Sc)
{
	if (Mode < 0) { GPTBCam.Mode = -1; return true; }
	GPTBCam = FPTBattleCam(); GPTBCam.Mode = Mode; GPTBCam.Sc = Sc;
	return BattleCamUpdate(true);
}
bool UPTEcosystemSubsystem::BattleCamUpdate(bool bPick)
{
	FPTBattleDemo& B = GPTBattle; FPTBattleCam& C = GPTBCam; if (C.Mode < 0) return false;
	TArray<int32> All = B.SideA; All.Append(B.SideB); if (B.Prey != INDEX_NONE) All.Add(B.Prey);
	auto Alive = [&](int32 i) { return Agents.IsValidIndex(i) && Agents[i].bAlive; };
	auto ActorOf = [&](int32 i) -> AActor* { return (Agents.IsValidIndex(i) && Species[Agents[i].Species]->bIsHuman && PersonPool.IsValidIndex(Agents[i].Person)) ? (AActor*)PersonPool[Agents[i].Person].Get() : nullptr; };
	auto CamAt = [&](const FVector& Tgt, float D, float H, float Yaw) { FVector Cam = Tgt - FRotator(0, Yaw, 0).Vector() * D; bool b = false; const float G = TraceGround(Cam.X, Cam.Y, b); Cam.Z = FMath::Max((b ? G : GroundZ(Cam.X, Cam.Y)) + 60.f, Tgt.Z + H); return Cam; };
	// 0 = clear; each blocker (tree, rock, terrain, person not in the shot) adds cost
	auto Blocked = [&](const FVector& Tgt, float D, float H, float Yaw, int32 S1, int32 S2) {
		const FVector Cam = CamAt(Tgt, D, H, Yaw); int32 n = 0;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PTBattleCam), true); if (AActor* X = ActorOf(S1)) Q.AddIgnoredActor(X); if (AActor* X = ActorOf(S2)) Q.AddIgnoredActor(X);
		for (float Zt : { 60.f, 130.f }) { FHitResult Hit; if (GetWorld()->LineTraceSingleByChannel(Hit, Cam, Tgt + FVector(0, 0, Zt), ECC_Visibility, Q)) n += 10; }
		for (int32 i = 0; i < Agents.Num(); ++i) { if (i == S1 || i == S2 || !Agents[i].bAlive) continue; const FVector P = Agents[i].Pos; if (FVector::DistSquared2D(P, Cam) > FVector::DistSquared2D(Tgt, Cam)) continue;
			if (FMath::PointDistToSegment(FVector(P.X, P.Y, 0), FVector(Cam.X, Cam.Y, 0), FVector(Tgt.X, Tgt.Y, 0)) < 120.f) ++n; }
		return n; };
	auto Solve = [&](const FVector& Tgt, float BaseYaw, int32 S1, int32 S2, std::initializer_list<float> Offs) {
		int32 Best = 1 << 20; float BY = BaseYaw + *Offs.begin(), BH = C.H, BD = C.D;
		for (float Hm : { 1.f, 1.7f, 2.6f }) { for (float Dm : { 1.f, 0.7f }) for (float O : Offs) { const int32 n = Blocked(Tgt, C.D * Dm, C.H * Hm, BaseYaw + O, S1, S2) + (Hm > 1.f ? 1 : 0); if (n < Best) { Best = n; BY = BaseYaw + O; BH = C.H * Hm; BD = C.D * Dm; } if (n == 0) break; } if (Best <= 1) break; }
		C.Yaw = BY; C.H = BH; C.D = BD; return Best; };
	FVector Tgt; float Sp = 0.f;
	const FVector CA = [&] { FVector V = FVector::ZeroVector; int32 n = 0; for (int32 i : B.SideA) if (Alive(i)) { V += Agents[i].Pos; ++n; } return n ? V / n : V; }();
	const FVector CB = B.Kind == 0 ? [&] { FVector V = FVector::ZeroVector; int32 n = 0; for (int32 i : B.SideB) if (Alive(i)) { V += Agents[i].Pos; ++n; } return n ? V / n : V; }() : (Alive(B.Prey) ? Agents[B.Prey].Pos : CA);
	FVector Ax = (CB - CA).GetSafeNormal2D(); if (Ax.IsNearlyZero()) Ax = FVector(1, 0, 0);
	if (C.Mode == 0 || C.Mode == 3)
	{
		// frame only the fighters that are actually in the fight (ignore stragglers far from the centre)
		const FVector Mid0 = (CA + CB) * 0.5f; FVector M = FVector::ZeroVector; int32 n = 0;
		for (int32 i : All) if (Alive(i) && FVector::Dist2D(Agents[i].Pos, Mid0) < 2500.f) { M += Agents[i].Pos; ++n; }
		Tgt = n ? M / n : Mid0; for (int32 i : All) if (Alive(i) && FVector::Dist2D(Agents[i].Pos, Tgt) < 2500.f) Sp = FMath::Max(Sp, FVector::Dist2D(Agents[i].Pos, Tgt));
		if (bPick) { C.D = FMath::Clamp(Sp * 1.1f, 650.f, 1500.f) * C.Sc; C.H = C.Mode == 3 ? 220.f : 320.f; C.LookZ = 100.f; const int32 n2 = Solve(Tgt, Ax.Rotation().Yaw + 90.f, B.Prey, -1, { 0.f, 180.f, 30.f, -30.f, 150.f, 210.f, 60.f, -60.f }); UE_LOG(LogTemp, Log, TEXT("[PTBattle] cam %d spread %.0f dist %.0f h %.0f block %d"), C.Mode, Sp, C.D, C.H, n2); }
	}
	else if (C.Mode == 1)
	{
		if (bPick || !Alive(C.A)) { C.A = INDEX_NONE; for (int32 pass = 0; pass < 2 && C.A == INDEX_NONE; ++pass) for (int32 i : All) if (Alive(i) && (i % 3) == 0 && Alive(Agents[i].TargetAgent) && (pass == 1 || Agents[i].Tribe != 3)) { C.A = i; break; } /* prefer full-size archers (tribe 3 are tiny) */ if (C.A == INDEX_NONE) return false; bPick = true; }
		const FPTAgent& A = Agents[C.A]; const FVector To = Alive(A.TargetAgent) ? Agents[A.TargetAgent].Pos : A.Pos + FRotator(0, A.Yaw, 0).Vector() * 1000.f; const FVector Dir = (To - A.Pos).GetSafeNormal2D();
		Tgt = A.Pos + Dir * 400.f; // over the shoulder: bow and archer in the near third, arrows flying away from camera toward the target
		if (bPick) { C.D = 900.f * C.Sc; C.H = 150.f; C.LookZ = 120.f; const int32 n2 = Solve(Tgt, Dir.Rotation().Yaw, C.A, A.TargetAgent, { 15.f, -15.f, 25.f, -25.f, 8.f, -8.f }); UE_LOG(LogTemp, Log, TEXT("[PTBattle] cam archer %d -> %d block %d"), C.A, A.TargetAgent, n2); }
	}
	else
	{
		if (bPick || !Alive(C.A) || !Alive(C.B) || FVector::Dist2D(Agents[C.A].Pos, Agents[C.B].Pos) > 900.f)
		{
			C.A = C.B = INDEX_NONE; float Bd = 1e30f; for (int32 i : All) if (Alive(i) && (i % 3) != 0 && Alive(Agents[i].TargetAgent) && Species[Agents[Agents[i].TargetAgent].Species]->bIsHuman) { const float d = FVector::Dist2D(Agents[i].Pos, Agents[Agents[i].TargetAgent].Pos); if (d < Bd) { Bd = d; C.A = i; C.B = Agents[i].TargetAgent; } }
			if (C.A == INDEX_NONE) return false; bPick = true;
		}
		Tgt = (Agents[C.A].Pos + Agents[C.B].Pos) * 0.5f; const FVector Dir = (Agents[C.B].Pos - Agents[C.A].Pos).GetSafeNormal2D();
		if (bPick) { C.D = 520.f * C.Sc; C.H = 170.f; C.LookZ = 115.f; const int32 n2 = Solve(Tgt, Dir.Rotation().Yaw, C.A, C.B, { 90.f, -90.f, 60.f, -60.f, 120.f, -120.f, 30.f, -30.f }); UE_LOG(LogTemp, Log, TEXT("[PTBattle] cam melee %d vs %d block %d"), C.A, C.B, n2); }
	}
	// re-check the line of sight a few times a second while tracking; swing round if something moved into the shot
	if (!bPick) { C.Check -= GetWorld()->GetDeltaSeconds(); if (C.Check <= 0.f) { C.Check = 0.5f; if (Blocked(Tgt, C.D, C.H, C.Yaw, C.A, C.B) > 0) { const float Y0 = C.Yaw; Solve(Tgt, Y0, C.A, C.B, { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f }); } } }
	return ViewPointAt(Tgt, C.D, C.H, C.Yaw, C.LookZ);
}
static FAutoConsoleCommandWithWorldAndArgs GPTTradeCmd(TEXT("pt.trade"), TEXT("pt.trade <from> <to>: send traders now (test)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const bool b = E->StartTrade(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 2); UE_LOG(LogTemp, Log, TEXT("[PTTrade] start %d"), b ? 1 : 0); } }));
static FAutoConsoleCommandWithWorld GPTCapDay(TEXT("pt.captive.day"), TEXT("run one day of captive life now (test)"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->CaptiveDay(); }));
static FAutoConsoleCommandWithWorldAndArgs GPTCapTake(TEXT("pt.captive.take"), TEXT("pt.captive.take <from> <to> [n]: make n adult women of tribe from captives of tribe to (test)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return; const int32 F = A.Num() ? FCString::Atoi(*A[0]) : 0, T = A.Num() > 1 ? FCString::Atoi(*A[1]) : 2, N = A.Num() > 2 ? FCString::Atoi(*A[2]) : 1; E->TestTakeCaptives(F, T, N); }));
static FAutoConsoleCommandWithWorld GPTDbgPool(TEXT("pt.dbg.pool"), TEXT("log, per species, the animals that have a body on screen and whether it is visible"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->DbgPool(); }));
static int32 GPTStuckLog = 0; static FAutoConsoleVariableRef CVPTStuckLog(TEXT("pt.stuck.log"), GPTStuckLog, TEXT("S32 fault finding: log where and why people get stuck"));

