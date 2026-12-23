#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PTTypes.h"
#include "PTTribeDataAsset.generated.h"

/** Everything that defines one species/tribe. One asset per tribe (DA_Tribe_Neanderthal, ...). */
UCLASS(BlueprintType)
class PRIMALTRIBES_API UPTTribeDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tribe")
	ETribe Tribe = ETribe::Sapiens;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tribe")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tribe", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tribe")
	FTribeTraits Traits;

	/** Base body (MetaHuman-derived skeletal mesh) per sex. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	TSoftObjectPtr<USkeletalMesh> BodyMale;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body")
	TSoftObjectPtr<USkeletalMesh> BodyFemale;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outfits")
	FOutfitTierSet OutfitsMale;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outfits")
	FOutfitTierSet OutfitsFemale;

	UFUNCTION(BlueprintPure, Category = "Tribe")
	FOutfitSet GetOutfit(ESex Sex, EOutfitTier Tier) const;

	UFUNCTION(BlueprintPure, Category = "Tribe")
	TSoftObjectPtr<USkeletalMesh> GetBody(ESex Sex) const { return Sex == ESex::Male ? BodyMale : BodyFemale; }

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};
