#include "PTVillagerCharacter.h"
#include "PTTribeDataAsset.h"
#include "PTTimeSubsystem.h"
#include "PrimalTribes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static USkeletalMeshComponent* MakeSlot(APTVillagerCharacter* Owner, const TCHAR* Name, USkeletalMeshComponent* Parent)
{
	USkeletalMeshComponent* Slot = Owner->CreateDefaultSubobject<USkeletalMeshComponent>(Name);
	Slot->SetupAttachment(Parent);
	Slot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Slot->bUseBoundsFromLeaderPoseComponent = true;
	return Slot;
}

APTVillagerCharacter::APTVillagerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f; // needs don't need per-frame updates

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
	Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	HeadSlot = MakeSlot(this, TEXT("HeadSlot"), Body);
	TorsoSlot = MakeSlot(this, TEXT("TorsoSlot"), Body);
	LegsSlot = MakeSlot(this, TEXT("LegsSlot"), Body);
	FeetSlot = MakeSlot(this, TEXT("FeetSlot"), Body);
	AccessorySlot = MakeSlot(this, TEXT("AccessorySlot"), Body);

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = 220.f;
	bUseControllerRotationYaw = false;
}

void APTVillagerCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (USkeletalMeshComponent* Slot : { HeadSlot.Get(), TorsoSlot.Get(), LegsSlot.Get(), FeetSlot.Get(), AccessorySlot.Get() })
	{
		if (Slot) Slot->SetLeaderPoseComponent(GetMesh());
	}
	ApplyBodyFromTribe();
}

void APTVillagerCharacter::BeginPlay()
{
	Super::BeginPlay();
	ApplyBodyFromTribe();

	if (UPTTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr)
	{
		Time->OnOutfitTierChanged.AddDynamic(this, &APTVillagerCharacter::HandleOutfitTierChanged);
		CurrentTier = Time->TierForTemperature(Time->GetTemperatureC());
	}
	ApplyOutfitTier(CurrentTier);
}

void APTVillagerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UPTTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr)
	{
		Time->OnOutfitTierChanged.RemoveDynamic(this, &APTVillagerCharacter::HandleOutfitTierChanged);
	}
	Super::EndPlay(EndPlayReason);
}

ETribe APTVillagerCharacter::GetTribe() const
{
	return TribeData ? TribeData->Tribe : ETribe::Sapiens;
}

void APTVillagerCharacter::ApplyBodyFromTribe()
{
	if (!TribeData) return;
	if (USkeletalMesh* BodyMesh = TribeData->GetBody(Sex).LoadSynchronous())
	{
		GetMesh()->SetSkeletalMeshAsset(BodyMesh);
	}
	const float Scale = TribeData->Traits.BodyScale;
	SetActorScale3D(FVector(Scale));
}

void APTVillagerCharacter::HandleOutfitTierChanged(EOutfitTier NewTier)
{
	if (bAutoOutfitByTemperature && !bDead)
	{
		ApplyOutfitTier(NewTier);
	}
}

void APTVillagerCharacter::ApplyOutfitTier(EOutfitTier Tier)
{
	CurrentTier = Tier;
	if (!TribeData) return;

	// TODO: switch to async loading (FStreamableManager) once there are many villagers.
	const FOutfitSet Outfit = TribeData->GetOutfit(Sex, Tier);
	for (EOutfitSlot Slot : { EOutfitSlot::Head, EOutfitSlot::Torso, EOutfitSlot::Legs, EOutfitSlot::Feet, EOutfitSlot::Accessory })
	{
		SetSlotMesh(Slot, Outfit.GetSlot(Slot).LoadSynchronous());
	}
}

USkeletalMeshComponent* APTVillagerCharacter::GetSlotComponent(EOutfitSlot Slot) const
{
	switch (Slot)
	{
	case EOutfitSlot::Head: return HeadSlot;
	case EOutfitSlot::Torso: return TorsoSlot;
	case EOutfitSlot::Legs: return LegsSlot;
	case EOutfitSlot::Feet: return FeetSlot;
	default: return AccessorySlot;
	}
}

void APTVillagerCharacter::SetSlotMesh(EOutfitSlot Slot, USkeletalMesh* NewMesh)
{
	if (USkeletalMeshComponent* Comp = GetSlotComponent(Slot))
	{
		Comp->SetSkeletalMeshAsset(NewMesh);
		Comp->SetVisibility(NewMesh != nullptr);
		Comp->SetLeaderPoseComponent(GetMesh());
	}
}

float APTVillagerCharacter::GetOutfitInsulation() const
{
	switch (CurrentTier)
	{
	case EOutfitTier::Hot: return 0.2f;
	case EOutfitTier::Cold: return 0.8f;
	default: return 0.5f;
	}
}

void APTVillagerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;

	const UPTTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr;
	if (!Time || Time->GetGameSpeed() <= 0.f) return;

	const float GameHours = DeltaSeconds * Time->GetGameSpeed() * 24.f / FMath::Max(Time->RealSecondsPerDay, 1.f);
	UpdateNeeds(GameHours);
}

void APTVillagerCharacter::UpdateNeeds(float GameHours)
{
	const UPTTimeSubsystem* Time = GetWorld()->GetSubsystem<UPTTimeSubsystem>();
	const FTribeTraits Traits = TribeData ? TribeData->Traits : FTribeTraits();

	Needs.Hunger = FMath::Clamp(Needs.Hunger + HungerPerHour * Traits.FoodPerDay * GameHours, 0.f, 100.f);
	Needs.Thirst = FMath::Clamp(Needs.Thirst + ThirstPerHour * GameHours, 0.f, 100.f);

	// Warmth drifts toward a target set by how far the air is outside the tribe's comfort band.
	const float TempC = Time ? Time->GetTemperatureC() : 20.f;
	float Target = 50.f;
	if (TempC < Traits.ComfortMinC) Target = 50.f - (Traits.ComfortMinC - TempC) * 4.f;
	else if (TempC > Traits.ComfortMaxC) Target = 50.f + (TempC - Traits.ComfortMaxC) * 4.f;
	const float Insulation = GetOutfitInsulation();
	// Warm clothes help in the cold, light clothes help in the heat.
	if (Target < 50.f) Target = FMath::Lerp(Target, 50.f, Insulation);
	else Target = FMath::Lerp(Target, 50.f, 1.f - Insulation);
	Target = FMath::Clamp(Target, 0.f, 100.f);
	Needs.Warmth = FMath::FInterpTo(Needs.Warmth, Target, GameHours, 0.5f);

	// Health damage from neglected needs.
	float Damage = 0.f;
	if (Needs.Hunger > 90.f) Damage += 2.f;
	if (Needs.Thirst > 90.f) Damage += 4.f;
	if (Needs.Warmth < 15.f || Needs.Warmth > 85.f) Damage += 3.f;
	if (Damage > 0.f)
	{
		ApplyDamageSimple(Damage * GameHours);
	}
	else if (Needs.Hunger < 50.f && Needs.Thirst < 50.f)
	{
		Needs.Health = FMath::Min(100.f, Needs.Health + 1.f * GameHours);
	}
}

void APTVillagerCharacter::Eat(float Amount)
{
	Needs.Hunger = FMath::Clamp(Needs.Hunger - Amount, 0.f, 100.f);
}

void APTVillagerCharacter::Drink(float Amount)
{
	Needs.Thirst = FMath::Clamp(Needs.Thirst - Amount, 0.f, 100.f);
}

void APTVillagerCharacter::ApplyDamageSimple(float Amount)
{
	if (bDead) return;
	Needs.Health = FMath::Clamp(Needs.Health - Amount, 0.f, 100.f);
	if (Needs.Health <= 0.f) Die();
}

void APTVillagerCharacter::Die()
{
	bDead = true;
	UE_LOG(LogPrimalTribes, Log, TEXT("Villager %s died."), *GetName());
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetSimulatePhysics(true);
	OnDied.Broadcast(this);
}
