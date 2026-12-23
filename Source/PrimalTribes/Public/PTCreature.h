#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PTCreature.generated.h"

class USkeletalMeshComponent;
class UAnimSequence;
class UPTSpeciesData;

/** Behaviour states shared by every creature and simulated villager. */
UENUM(BlueprintType)
enum class EPTCreatureState : uint8
{
	Wander, Graze, Drink, Rest, Flee, Hunt, Attack, EatCarcass, Migrate, Ambush, Circle, Work, Raid, Dead
};

/**
 * Near-detail creature body. The ecosystem subsystem owns all creature state (needs, state machine)
 * as cheap data; when an agent comes within NearSkeletalRadius of the camera and its species has a
 * rigged mesh, it is shown with one of these pooled actors playing the matching animation.
 */
UCLASS()
class PRIMALTRIBES_API APTCreature : public AActor
{
	GENERATED_BODY()
public:
	APTCreature();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature")
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature")
	TObjectPtr<UPTSpeciesData> Species;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature")
	int32 AgentIndex = INDEX_NONE;

	void Bind(UPTSpeciesData* InSpecies, int32 InAgent, bool bInFemale = false);
	bool bFemale = false;
	void SetVisualState(EPTCreatureState State, float Speed);
	// demo: scanned mammoth - calves get the calf mesh/clips, Trumpet when the herd takes fright, HitReact when wounded
	bool IsMammoth() const; bool IsCroc() const; bool bCrocOnLand = false; // animals: crocodile clips (bank vs water)
	bool bDAScan = false; bool bCalf = false; float LastHealth = -1.f; double OneShotUntil = 0.0; double TrumpetCool = 0.0; EPTCreatureState LastState = EPTCreatureState::Wander;
	void SetCalf(bool bOn);
	void PlayOneShot(const TCHAR* Clip);
	UAnimSequence* MamAnim(const TCHAR* Clip) const;

	// woolly coat: strand fur grown in Blender (Scripts/blender_mammoth_fur.py), bound to the mammoth skeleton; made only for mammoths
	void UpdateFur();
	UPROPERTY() TObjectPtr<class UGroomComponent> Fur;
	// stride sync: walk/run clips play at the rate that keeps the planted foot still on the ground (no gliding)
	void SyncStride(bool bLocoClip);
	FVector StridePrevLoc = FVector::ZeroVector; float StrideSpeed = 0.f; float StrideRate = 1.f; int32 StrideFoot = INDEX_NONE; FVector StrideFootPrev = FVector::ZeroVector; bool bStrideHavePrev = false; bool bStrideTrot = false;
private:
	UPROPERTY() TObjectPtr<UAnimSequence> CurrentAnim;
};
