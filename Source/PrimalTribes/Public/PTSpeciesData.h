#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PTTypes.h"
#include "PTSpeciesData.generated.h"

class UStaticMesh;
class USkeletalMesh;
class UAnimSequence;
class UMaterialInterface;
class USoundBase;

UENUM(BlueprintType)
enum class EPTDiet : uint8 { Herbivore, Carnivore, Omnivore, Scavenger, Piscivore };

UENUM(BlueprintType)
enum class EPTMovement : uint8 { Ground, Air, Amphibious };

UENUM(BlueprintType)
enum class EPTBiome : uint8 { Any, River, Meadow, Forest };

/** One animal species (or the human body plan). Asset: /Game/PrimalTribes/Species/DA_Species_<Id>. */
UCLASS(BlueprintType)
class PRIMALTRIBES_API UPTSpeciesData : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") FName SpeciesId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") EPTDiet Diet = EPTDiet::Herbivore;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") EPTMovement Movement = EPTMovement::Ground;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") EPTBiome Biome = EPTBiome::Meadow;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") bool bIsHuman = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") bool bNocturnal = false;
	/** Leaves the map in winter and returns in spring (geese). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") bool bMigratory = false;
	/** Birds: lands to rest/perch and takes off when people, predators or the camera come close. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") bool bPerches = false;
	/** Ambient call (bird song etc.); played near the camera, more often at CallPeakHour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TSoftObjectPtr<USoundBase> CallSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CallPeakHour = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CallsPerMinute = 2.f;
	/** Species this one hunts (SpeciesId). "Human" for man-eaters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Species") TArray<FName> Prey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") int32 MaxPopulation = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") int32 GroupMin = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") int32 GroupMax = 8;
	/** Births per adult per game day at low density (scaled by season and crowding). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") float BirthRatePerDay = 0.02f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") float LifespanDays = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Population") float MaturityDays = 48.f;

	/** Season in which adults pair and conceive (ignored if bBreedsAllYear). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") ESeason MatingSeason = ESeason::Autumn;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") bool bBreedsAllYear = false;
	/** Pairs for life (wolves, humans, vultures); otherwise one male serves a harem in his group. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") bool bMonogamous = false;
	/** Gestation or incubation in game days (48 days per year). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") float GestationDays = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") int32 LitterMin = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") int32 LitterMax = 1;
	/** Lays a nest of eggs (crocodiles on the bank); hatch survival applies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") bool bLaysEggs = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") float HatchSurvival = 1.f;
	/** Chance per breeding-season day that a fed, paired adult female conceives. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breeding") float ConceiveChance = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float WalkSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float RunSpeed = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float MaxHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float AttackDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float MeatAmount = 50.f;
	/** What villagers get from butchering one adult (besides meat as Food). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunting") TMap<EResourceType, int32> Yields;
	/** 0 = harmless, 1 = can kill a lone hunter. Hunters only take dangerous prey as a group. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunting") float Danger = 0.f;
	/** Small game caught in villagers' snares. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunting") bool bSnareable = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float SightRange = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") float FearRange = 3000.f;
	/** Placeholder body size in cm (length, width, height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Body") FVector BodySizeCm = FVector(180, 50, 110);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs") float HungerPerHour = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs") float ThirstPerHour = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs") float EnergyPerHour = 4.f;

	/** Far/medium detail: instanced static mesh. Placeholder = cube scaled to BodySizeCm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UStaticMesh> InstanceMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UMaterialInterface> InstanceMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") FVector MeshScale = FVector(1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") float MeshYawOffset = 0.f;
	/** True when InstanceMesh is the placeholder box (scaled from BodySizeCm, pivot at centre). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") bool bPlaceholder = true;
	/** Near detail: fully animated skeletal actor (APTCreature) used within NearSkeletalRadius of the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<USkeletalMesh> SkeletalMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UAnimSequence> RunAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UAnimSequence> EatAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual") TSoftObjectPtr<UAnimSequence> DeathAnim;
	/** Female model (sexual dimorphism: does without antlers, maneless lionesses...). Falls back to the male set when empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<USkeletalMesh> FemaleSkeletalMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<UAnimSequence> FemaleIdleAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<UAnimSequence> FemaleWalkAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<UAnimSequence> FemaleRunAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<UAnimSequence> FemaleEatAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") TSoftObjectPtr<UAnimSequence> FemaleDeathAnim;
	/** Female body scale relative to male (e.g. 0.85 for a hind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual|Female") float FemaleScale = 1.f;

	/** Fills sensible defaults for a built-in species id (Deer, Aurochs, Horse, Boar, Hare, Wolf, CaveLion, Leopard, Bear, Crocodile, Vulture, Songbird, Human). */
	UFUNCTION(BlueprintCallable, Category = "Species")
	static void ApplyDefaults(UPTSpeciesData* Data, FName Id);

	static TArray<FName> BuiltInIds();
};

/** Species modelled for the game in Blender (Scripts/blender_animal.py): /Game/PrimalTribes/Animals/<Id>/SK_<Id>, ANIM_<Id>_<Clip>, M_PT_<Id>Skin. */
extern PRIMALTRIBES_API int32 GPTRealBoar; // 17 Dec: 1 = the boar is the sculpted pack pig in a wild-boar coat, not the Blender model
inline bool PTIsBlenderAnimal(FName Id)
{
	if (GPTRealBoar && Id == FName(TEXT("Boar"))) return false;
	static const FName N[] = { TEXT("Boar"), TEXT("Aurochs"), TEXT("Horse"), TEXT("Bear"), TEXT("CaveLion"), TEXT("Leopard"), TEXT("Squirrel"), TEXT("Rodent"), TEXT("Frog"), TEXT("Snake"), TEXT("Duck"), TEXT("Goose"), TEXT("Hawk"), TEXT("Owl") };
	for (const FName& X : N) if (X == Id) return true;
	return false;
}
