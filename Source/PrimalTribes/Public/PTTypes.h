#pragma once

#include "CoreMinimal.h"
#include "PTTypes.generated.h"

class USkeletalMesh;

/** The four playable human species. */
UENUM(BlueprintType)
enum class ETribe : uint8
{
	Neanderthal,
	Sapiens,
	Denisovan,
	Floresiensis
};

UENUM(BlueprintType)
enum class ESex : uint8
{
	Male,
	Female
};

/** Raw resources a settlement can stockpile. */
UENUM(BlueprintType)
enum class EResourceType : uint8
{
	Wood,
	Stone,
	Flint,
	Food,
	Hides,
	Water,
	Bone,
	Fat,
	Feathers,
	TeethClaws,
	CrocSkin,
	Fish,
	Grass,
	Poles,
	Tusk // S23: mammoth ivory
};

UENUM(BlueprintType)
enum class ESeason : uint8
{
	Spring,
	Summer,
	Autumn,
	Winter
};

/** Clothing tier picked from the current temperature. */
UENUM(BlueprintType)
enum class EOutfitTier : uint8
{
	Hot,
	Mild,
	Cold
};

/** Modular clothing slots. Each slot is its own skeletal mesh component on the villager. */
UENUM(BlueprintType)
enum class EOutfitSlot : uint8
{
	Head,
	Torso,
	Legs,
	Feet,
	Accessory
};

/** Per-species tuning values. 1.0 is baseline (Sapiens). */
USTRUCT(BlueprintType)
struct FTribeTraits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0.1"))
	float Strength = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0.1"))
	float Endurance = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0.1"))
	float Craftsmanship = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0.1"))
	float Fertility = 1.f;

	/** Degrees C below which this tribe starts losing warmth faster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits")
	float ComfortMinC = 12.f;

	/** Degrees C above which this tribe starts overheating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits")
	float ComfortMaxC = 30.f;

	/** Uniform body scale (Floresiensis ~0.6, Neanderthal ~0.95 but stockier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0.3", ClampMax = "1.5"))
	float BodyScale = 1.f;

	/** How much food a villager eats per game day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traits", meta = (ClampMin = "0"))
	float FoodPerDay = 1.f;
};

/** One clothing set: a soft mesh reference per slot. Empty slots are hidden. */
USTRUCT(BlueprintType)
struct FOutfitSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	TSoftObjectPtr<USkeletalMesh> Head;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	TSoftObjectPtr<USkeletalMesh> Torso;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	TSoftObjectPtr<USkeletalMesh> Legs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	TSoftObjectPtr<USkeletalMesh> Feet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	TSoftObjectPtr<USkeletalMesh> Accessory;

	TSoftObjectPtr<USkeletalMesh> GetSlot(EOutfitSlot Slot) const
	{
		switch (Slot)
		{
		case EOutfitSlot::Head: return Head;
		case EOutfitSlot::Torso: return Torso;
		case EOutfitSlot::Legs: return Legs;
		case EOutfitSlot::Feet: return Feet;
		default: return Accessory;
		}
	}
};

/** Hot / mild / cold clothing for one sex. */
USTRUCT(BlueprintType)
struct FOutfitTierSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	FOutfitSet Hot;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	FOutfitSet Mild;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	FOutfitSet Cold;

	const FOutfitSet& Get(EOutfitTier Tier) const
	{
		switch (Tier)
		{
		case EOutfitTier::Hot: return Hot;
		case EOutfitTier::Cold: return Cold;
		default: return Mild;
		}
	}
};

/** Basic survival needs, all 0..100. Hunger/Thirst: 0 = sated. Warmth: 50 = comfortable. */
USTRUCT(BlueprintType)
struct FVillagerNeeds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs", meta = (ClampMin = "0", ClampMax = "100"))
	float Hunger = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs", meta = (ClampMin = "0", ClampMax = "100"))
	float Thirst = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs", meta = (ClampMin = "0", ClampMax = "100"))
	float Warmth = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs", meta = (ClampMin = "0", ClampMax = "100"))
	float Health = 100.f;
};

/** Amounts of every resource in one store. */
USTRUCT(BlueprintType)
struct FResourceStock
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources")
	TMap<EResourceType, int32> Amounts;

	/** Max of each resource type this store can hold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources")
	int32 CapacityPerType = 500;
};
