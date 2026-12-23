#include "PTTribeDataAsset.h"

FOutfitSet UPTTribeDataAsset::GetOutfit(ESex Sex, EOutfitTier Tier) const
{
	return (Sex == ESex::Male ? OutfitsMale : OutfitsFemale).Get(Tier);
}

FPrimaryAssetId UPTTribeDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("Tribe"), GetFName());
}
