#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PTTypes.h"
#include "PTVillagerCharacter.generated.h"

class UPTTribeDataAsset;
class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPTOnVillagerDied, class APTVillagerCharacter*, Villager);

/**
 * Base villager. The body is the Character mesh; clothing is modular:
 * one skeletal mesh component per slot (head, torso, legs, feet, accessory), all following the body's pose.
 * Outfits swap automatically between hot / mild / cold tiers as the temperature changes.
 */
UCLASS()
class PRIMALTRIBES_API APTVillagerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	APTVillagerCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outfit")
	TObjectPtr<USkeletalMeshComponent> HeadSlot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outfit")
	TObjectPtr<USkeletalMeshComponent> TorsoSlot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outfit")
	TObjectPtr<USkeletalMeshComponent> LegsSlot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outfit")
	TObjectPtr<USkeletalMeshComponent> FeetSlot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outfit")
	TObjectPtr<USkeletalMeshComponent> AccessorySlot;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Villager")
	TObjectPtr<UPTTribeDataAsset> TribeData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Villager")
	ESex Sex = ESex::Male;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Villager")
	FText VillagerName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs")
	FVillagerNeeds Needs;

	/** Hunger points gained per in-game hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs")
	float HungerPerHour = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Needs")
	float ThirstPerHour = 5.f;

	/** If true, outfit follows the world temperature tier automatically. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Outfit")
	bool bAutoOutfitByTemperature = true;

	UPROPERTY(BlueprintAssignable, Category = "Villager")
	FPTOnVillagerDied OnDied;

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void ApplyOutfitTier(EOutfitTier Tier);

	UFUNCTION(BlueprintCallable, Category = "Outfit")
	void SetSlotMesh(EOutfitSlot Slot, USkeletalMesh* NewMesh);

	UFUNCTION(BlueprintPure, Category = "Outfit")
	USkeletalMeshComponent* GetSlotComponent(EOutfitSlot Slot) const;

	UFUNCTION(BlueprintPure, Category = "Outfit")
	EOutfitTier GetCurrentTier() const { return CurrentTier; }

	UFUNCTION(BlueprintCallable, Category = "Needs")
	void Eat(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Needs")
	void Drink(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Needs")
	void ApplyDamageSimple(float Amount);

	UFUNCTION(BlueprintPure, Category = "Needs")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category = "Villager")
	ETribe GetTribe() const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleOutfitTierChanged(EOutfitTier NewTier);

	void ApplyBodyFromTribe();
	void UpdateNeeds(float GameHours);
	void Die();

	/** Insulation of the current outfit tier: how fast warmth moves toward the outside temperature. */
	float GetOutfitInsulation() const;

private:
	EOutfitTier CurrentTier = EOutfitTier::Mild;
	bool bDead = false;
};
