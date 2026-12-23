#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PTTypes.h"
#include "PTSettlementResourceSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPTOnResourceChanged, ETribe, Tribe, EResourceType, Resource, int32, NewAmount);

/** Stockpiles per tribe settlement: wood, stone, flint, food, hides, water. */
UCLASS()
class PRIMALTRIBES_API UPTSettlementResourceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UPROPERTY(BlueprintAssignable, Category = "Resources")
	FPTOnResourceChanged OnResourceChanged;

	/** Adds up to Amount (clamped to capacity). Returns how much was actually stored. */
	UFUNCTION(BlueprintCallable, Category = "Resources")
	int32 AddResource(ETribe Tribe, EResourceType Resource, int32 Amount);

	/** Removes Amount if available. Returns false (and removes nothing) if there is not enough. */
	UFUNCTION(BlueprintCallable, Category = "Resources")
	bool RemoveResource(ETribe Tribe, EResourceType Resource, int32 Amount);

	UFUNCTION(BlueprintPure, Category = "Resources")
	int32 GetAmount(ETribe Tribe, EResourceType Resource) const;

	UFUNCTION(BlueprintPure, Category = "Resources")
	bool HasResources(ETribe Tribe, const TMap<EResourceType, int32>& Cost) const;

	/** Removes a whole cost (e.g. a building) atomically. */
	UFUNCTION(BlueprintCallable, Category = "Resources")
	bool SpendResources(ETribe Tribe, const TMap<EResourceType, int32>& Cost);

	/** Moves resources between tribes (trade or raid loot). Returns amount moved. */
	UFUNCTION(BlueprintCallable, Category = "Resources")
	int32 TransferResource(ETribe From, ETribe To, EResourceType Resource, int32 Amount);

	UFUNCTION(BlueprintCallable, Category = "Resources")
	void SetCapacity(ETribe Tribe, int32 CapacityPerType);

	UFUNCTION(BlueprintPure, Category = "Resources")
	FResourceStock GetStock(ETribe Tribe) const;

private:
	FResourceStock& FindOrAddStore(ETribe Tribe);

	UPROPERTY()
	TMap<ETribe, FResourceStock> Stores;
};
