#include "PTSettlementResourceSubsystem.h"

void UPTSettlementResourceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Starting stock for every tribe.
	for (ETribe Tribe : { ETribe::Neanderthal, ETribe::Sapiens, ETribe::Denisovan, ETribe::Floresiensis })
	{
		FResourceStock& Store = FindOrAddStore(Tribe);
		Store.Amounts.Add(EResourceType::Wood, 60);
		Store.Amounts.Add(EResourceType::Stone, 30);
		Store.Amounts.Add(EResourceType::Flint, 15);
		Store.Amounts.Add(EResourceType::Food, 80);
		Store.Amounts.Add(EResourceType::Hides, 10);
		Store.Amounts.Add(EResourceType::Water, 50);
	}
}

FResourceStock& UPTSettlementResourceSubsystem::FindOrAddStore(ETribe Tribe)
{
	return Stores.FindOrAdd(Tribe);
}

int32 UPTSettlementResourceSubsystem::AddResource(ETribe Tribe, EResourceType Resource, int32 Amount)
{
	if (Amount <= 0) return 0;
	FResourceStock& Store = FindOrAddStore(Tribe);
	int32& Current = Store.Amounts.FindOrAdd(Resource);
	const int32 Added = FMath::Clamp(Store.CapacityPerType - Current, 0, Amount);
	Current += Added;
	if (Added > 0) OnResourceChanged.Broadcast(Tribe, Resource, Current);
	return Added;
}

bool UPTSettlementResourceSubsystem::RemoveResource(ETribe Tribe, EResourceType Resource, int32 Amount)
{
	if (Amount <= 0) return true;
	FResourceStock& Store = FindOrAddStore(Tribe);
	int32& Current = Store.Amounts.FindOrAdd(Resource);
	if (Current < Amount) return false;
	Current -= Amount;
	OnResourceChanged.Broadcast(Tribe, Resource, Current);
	return true;
}

int32 UPTSettlementResourceSubsystem::GetAmount(ETribe Tribe, EResourceType Resource) const
{
	if (const FResourceStock* Store = Stores.Find(Tribe))
	{
		if (const int32* Value = Store->Amounts.Find(Resource)) return *Value;
	}
	return 0;
}

bool UPTSettlementResourceSubsystem::HasResources(ETribe Tribe, const TMap<EResourceType, int32>& Cost) const
{
	for (const TPair<EResourceType, int32>& Pair : Cost)
	{
		if (GetAmount(Tribe, Pair.Key) < Pair.Value) return false;
	}
	return true;
}

bool UPTSettlementResourceSubsystem::SpendResources(ETribe Tribe, const TMap<EResourceType, int32>& Cost)
{
	if (!HasResources(Tribe, Cost)) return false;
	for (const TPair<EResourceType, int32>& Pair : Cost)
	{
		RemoveResource(Tribe, Pair.Key, Pair.Value);
	}
	return true;
}

int32 UPTSettlementResourceSubsystem::TransferResource(ETribe From, ETribe To, EResourceType Resource, int32 Amount)
{
	const int32 Available = FMath::Min(GetAmount(From, Resource), Amount);
	if (Available <= 0) return 0;
	FResourceStock& ToStore = FindOrAddStore(To);
	const int32 Space = FMath::Max(0, ToStore.CapacityPerType - GetAmount(To, Resource));
	const int32 Moved = FMath::Min(Available, Space);
	if (Moved <= 0) return 0;
	RemoveResource(From, Resource, Moved);
	AddResource(To, Resource, Moved);
	return Moved;
}

void UPTSettlementResourceSubsystem::SetCapacity(ETribe Tribe, int32 CapacityPerType)
{
	FindOrAddStore(Tribe).CapacityPerType = FMath::Max(0, CapacityPerType);
}

FResourceStock UPTSettlementResourceSubsystem::GetStock(ETribe Tribe) const
{
	if (const FResourceStock* Store = Stores.Find(Tribe)) return *Store;
	return FResourceStock();
}
