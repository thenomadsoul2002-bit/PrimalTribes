#include "PTSpeciesData.h"

TArray<FName> UPTSpeciesData::BuiltInIds()
{
	return { "Deer", "Aurochs", "Horse", "Boar", "Hare", "Wolf", "CaveLion", "Leopard", "Bear", "Crocodile", "Vulture", "Songbird", "Human", "Fox", "Squirrel", "Rodent", "Frog", "Snake", "Duck", "Goose", "Heron", "Crow", "Hawk", "Owl", "Mammoth" }; // S22: Mammoth appended (indices of the others unchanged)
}

void UPTSpeciesData::ApplyDefaults(UPTSpeciesData* D, FName Id)
{
	if (!D) return;
	D->SpeciesId = Id;
	D->DisplayName = FText::FromName(Id);
	D->Prey.Reset();
	auto Set = [D](EPTDiet Diet, EPTBiome B, int32 Max, int32 GMin, int32 GMax, float Walk, float Run, float Hp, float Atk, float Meat, FVector Size)
	{
		D->Diet = Diet; D->Biome = B; D->MaxPopulation = Max; D->GroupMin = GMin; D->GroupMax = GMax;
		D->WalkSpeed = Walk; D->RunSpeed = Run; D->MaxHealth = Hp; D->AttackDamage = Atk; D->MeatAmount = Meat; D->BodySizeCm = Size;
	};
	D->Movement = EPTMovement::Ground; D->bNocturnal = false; D->bIsHuman = false; D->bMigratory = false; D->bPerches = false; D->CallPeakHour = 6.f; D->CallsPerMinute = 2.f;
	D->BirthRatePerDay = 0.02f; D->LifespanDays = 500.f; D->HungerPerHour = 4.f; D->ThirstPerHour = 5.f; D->SightRange = 6000.f; D->FearRange = 3000.f;
	D->bBreedsAllYear = false; D->bMonogamous = false; D->bLaysEggs = false; D->HatchSurvival = 1.f; D->ConceiveChance = 0.15f;
	if (Id == "Deer")          { Set(EPTDiet::Herbivore, EPTBiome::Forest, 140, 4, 10, 140, 1100, 80, 0, 60, FVector(170, 45, 120)); }
	else if (Id == "Aurochs")  { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 90, 6, 14, 120, 750, 300, 25, 300, FVector(300, 90, 175)); D->FearRange = 2000.f; }
	else if (Id == "Horse")    { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 90, 5, 12, 150, 1300, 150, 10, 150, FVector(220, 60, 145)); }
	else if (Id == "Boar")     { Set(EPTDiet::Omnivore, EPTBiome::Forest, 80, 3, 8, 110, 800, 120, 20, 70, FVector(150, 55, 90)); D->FearRange = 2000.f; }
	else if (Id == "Hare")     { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 120, 1, 2, 120, 1400, 10, 0, 4, FVector(50, 18, 30)); D->BirthRatePerDay = 0.06f; D->LifespanDays = 150.f; D->FearRange = 1500.f; }
	else if (Id == "Wolf")     { Set(EPTDiet::Carnivore, EPTBiome::Forest, 36, 4, 8, 160, 1200, 90, 18, 30, FVector(130, 35, 80)); D->Prey = { "Deer", "Horse", "Boar", "Hare", "Aurochs" }; D->SightRange = 9000.f; D->HungerPerHour = 3.f; D->BirthRatePerDay = 0.015f; }
	else if (Id == "CaveLion") { Set(EPTDiet::Carnivore, EPTBiome::Meadow, 12, 2, 5, 130, 1500, 220, 45, 60, FVector(230, 55, 115)); D->Prey = { "Deer", "Horse", "Aurochs", "Boar", "Human" }; D->SightRange = 9000.f; D->HungerPerHour = 2.5f; D->BirthRatePerDay = 0.01f; }
	else if (Id == "Leopard")  { Set(EPTDiet::Carnivore, EPTBiome::Forest, 10, 1, 1, 130, 1400, 120, 30, 35, FVector(170, 35, 75)); D->Prey = { "Deer", "Boar", "Hare", "Human" }; D->bNocturnal = true; D->HungerPerHour = 2.5f; D->BirthRatePerDay = 0.01f; }
	else if (Id == "Bear")     { Set(EPTDiet::Omnivore, EPTBiome::Forest, 10, 1, 2, 110, 1000, 400, 50, 150, FVector(220, 90, 130)); D->Prey = { "Deer", "Boar", "Human" }; D->HungerPerHour = 3.f; D->BirthRatePerDay = 0.008f; }
	else if (Id == "Crocodile"){ Set(EPTDiet::Carnivore, EPTBiome::River, 16, 1, 1, 60, 900, 350, 70, 100, FVector(450, 70, 45)); D->Movement = EPTMovement::Amphibious; D->Prey = { "Deer", "Horse", "Aurochs", "Boar", "Wolf", "Human" }; D->SightRange = 2500.f; D->HungerPerHour = 1.f; D->ThirstPerHour = 0.f; D->BirthRatePerDay = 0.01f; D->LifespanDays = 1500.f; }
	else if (Id == "Vulture")  { Set(EPTDiet::Scavenger, EPTBiome::Any, 24, 3, 6, 900, 1400, 40, 0, 5, FVector(90, 220, 30)); D->Movement = EPTMovement::Air; D->SightRange = 60000.f; D->HungerPerHour = 2.f; D->ThirstPerHour = 1.f; }
	else if (Id == "Songbird") { Set(EPTDiet::Herbivore, EPTBiome::Any, 160, 15, 30, 800, 1200, 5, 0, 1, FVector(15, 25, 10)); D->Movement = EPTMovement::Air; D->bPerches = true; D->HungerPerHour = 1.5f; D->ThirstPerHour = 0.f; D->BirthRatePerDay = 0.05f; D->LifespanDays = 200.f; }
	else if (Id == "Fox")      { Set(EPTDiet::Carnivore, EPTBiome::Forest, 24, 1, 2, 130, 1200, 40, 8, 8, FVector(90, 25, 45)); D->Prey = { "Hare", "Rodent", "Squirrel", "Frog", "Songbird", "Duck" }; D->bNocturnal = true; D->FearRange = 2500.f; D->HungerPerHour = 3.f; D->LifespanDays = 200.f; D->MaturityDays = 24.f; }
	else if (Id == "Squirrel") { Set(EPTDiet::Herbivore, EPTBiome::Forest, 80, 1, 3, 100, 700, 5, 0, 1, FVector(35, 12, 20)); D->FearRange = 1200.f; D->LifespanDays = 150.f; D->MaturityDays = 12.f; }
	else if (Id == "Rodent")   { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 150, 2, 5, 60, 400, 2, 0, 0.5f, FVector(15, 6, 8)); D->FearRange = 800.f; D->LifespanDays = 60.f; D->MaturityDays = 4.f; }
	else if (Id == "Frog")     { Set(EPTDiet::Herbivore, EPTBiome::River, 120, 3, 8, 40, 250, 2, 0, 0.3f, FVector(10, 8, 6)); D->Movement = EPTMovement::Amphibious; D->FearRange = 500.f; D->ThirstPerHour = 0.f; D->LifespanDays = 100.f; D->MaturityDays = 12.f; D->CallPeakHour = 21.f; D->CallsPerMinute = 6.f; }
	else if (Id == "Snake")    { Set(EPTDiet::Carnivore, EPTBiome::Meadow, 30, 1, 1, 50, 200, 15, 6, 1, FVector(120, 8, 6)); D->Prey = { "Rodent", "Frog", "Hare" }; D->FearRange = 600.f; D->SightRange = 1500.f; D->HungerPerHour = 0.5f; D->ThirstPerHour = 0.5f; D->MaturityDays = 48.f; }
	else if (Id == "Duck")     { Set(EPTDiet::Herbivore, EPTBiome::River, 70, 4, 10, 60, 1200, 8, 0, 1.5f, FVector(55, 25, 30)); D->Movement = EPTMovement::Amphibious; D->bPerches = true; D->FearRange = 1500.f; D->ThirstPerHour = 0.f; D->LifespanDays = 250.f; D->MaturityDays = 12.f; }
	else if (Id == "Goose")    { Set(EPTDiet::Herbivore, EPTBiome::River, 50, 6, 14, 70, 1400, 15, 0, 3, FVector(80, 35, 55)); D->Movement = EPTMovement::Amphibious; D->bMigratory = true; D->bPerches = true; D->FearRange = 2000.f; D->ThirstPerHour = 0.f; D->LifespanDays = 400.f; D->MaturityDays = 24.f; }
	else if (Id == "Heron")    { Set(EPTDiet::Piscivore, EPTBiome::River, 14, 1, 1, 50, 900, 10, 0, 2, FVector(70, 30, 120)); D->Movement = EPTMovement::Amphibious; D->bPerches = true; D->FearRange = 2500.f; D->ThirstPerHour = 0.f; D->HungerPerHour = 0.f; D->LifespanDays = 400.f; D->MaturityDays = 24.f; }
	else if (Id == "Crow")     { Set(EPTDiet::Scavenger, EPTBiome::Any, 50, 4, 10, 700, 1100, 6, 0, 0.5f, FVector(45, 90, 15)); D->Movement = EPTMovement::Air; D->bPerches = true; D->SightRange = 30000.f; D->HungerPerHour = 2.f; D->ThirstPerHour = 0.f; D->MaturityDays = 24.f; }
	else if (Id == "Hawk")     { Set(EPTDiet::Carnivore, EPTBiome::Any, 14, 1, 1, 900, 2200, 12, 6, 1, FVector(55, 120, 20)); D->Movement = EPTMovement::Air; D->bPerches = true; D->Prey = { "Hare", "Rodent", "Squirrel", "Snake", "Songbird" }; D->SightRange = 12000.f; D->HungerPerHour = 2.f; D->ThirstPerHour = 0.f; D->MaturityDays = 24.f; }
	else if (Id == "Owl")      { Set(EPTDiet::Carnivore, EPTBiome::Forest, 14, 1, 1, 600, 1300, 8, 4, 1, FVector(40, 100, 35)); D->Movement = EPTMovement::Air; D->bPerches = true; D->bNocturnal = true; D->Prey = { "Rodent", "Frog", "Hare" }; D->SightRange = 6000.f; D->HungerPerHour = 2.f; D->ThirstPerHour = 0.f; D->MaturityDays = 24.f; D->CallPeakHour = 23.f; D->CallsPerMinute = 1.f; }
	else if (Id == "Mammoth")  { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 22, 5, 9, 95, 650, 1600, 70, 1500, FVector(480, 200, 340)); D->FearRange = 1200.f; D->LifespanDays = 2500.f; D->BirthRatePerDay = 0.006f; } // S22
	else if (Id == "Human")    { Set(EPTDiet::Omnivore, EPTBiome::Any, 400, 1, 1, 140, 550, 100, 15, 50, FVector(40, 30, 170)); D->bIsHuman = true; D->HungerPerHour = 3.f; D->ThirstPerHour = 5.f; D->LifespanDays = 1700.f; D->MaturityDays = 700.f; D->BirthRatePerDay = 0.f; }

	auto Breed = [D](ESeason S, bool AllYear, bool Mono, float Gest, int32 LMin, int32 LMax) { D->MatingSeason = S; D->bBreedsAllYear = AllYear; D->bMonogamous = Mono; D->GestationDays = Gest; D->LitterMin = LMin; D->LitterMax = LMax; };
	if (Id == "Deer")           Breed(ESeason::Autumn, false, false, 22, 1, 2);
	else if (Id == "Aurochs")   Breed(ESeason::Summer, false, false, 36, 1, 1);
	else if (Id == "Horse")     Breed(ESeason::Spring, false, false, 44, 1, 1);
	else if (Id == "Boar")      Breed(ESeason::Autumn, false, false, 15, 3, 7);
	else if (Id == "Hare")      Breed(ESeason::Spring, true, false, 3, 2, 4);
	else if (Id == "Wolf")      Breed(ESeason::Winter, false, true, 8, 3, 6);
	else if (Id == "CaveLion")  Breed(ESeason::Spring, true, false, 14, 2, 4);
	else if (Id == "Leopard")   Breed(ESeason::Spring, true, false, 12, 2, 3);
	else if (Id == "Bear")      Breed(ESeason::Summer, false, false, 26, 1, 3);
	else if (Id == "Crocodile") { Breed(ESeason::Spring, false, false, 11, 20, 45); D->bLaysEggs = true; D->HatchSurvival = 0.12f; }
	else if (Id == "Vulture")   Breed(ESeason::Winter, false, true, 7, 1, 1);
	else if (Id == "Songbird")  { Breed(ESeason::Spring, false, true, 2, 3, 5); D->bLaysEggs = true; D->HatchSurvival = 0.6f; }
	else if (Id == "Fox")       Breed(ESeason::Winter, false, true, 7, 3, 5);
	else if (Id == "Squirrel")  Breed(ESeason::Spring, false, false, 5, 2, 4);
	else if (Id == "Rodent")    Breed(ESeason::Spring, true, false, 2, 3, 7);
	else if (Id == "Frog")      { Breed(ESeason::Spring, false, false, 3, 200, 600); D->bLaysEggs = true; D->HatchSurvival = 0.02f; }
	else if (Id == "Snake")     { Breed(ESeason::Spring, false, false, 6, 6, 15); D->bLaysEggs = true; D->HatchSurvival = 0.2f; }
	else if (Id == "Duck")      { Breed(ESeason::Spring, false, true, 4, 6, 10); D->bLaysEggs = true; D->HatchSurvival = 0.4f; }
	else if (Id == "Goose")     { Breed(ESeason::Spring, false, true, 4, 4, 7); D->bLaysEggs = true; D->HatchSurvival = 0.5f; }
	else if (Id == "Heron")     { Breed(ESeason::Spring, false, true, 4, 3, 5); D->bLaysEggs = true; D->HatchSurvival = 0.4f; }
	else if (Id == "Crow")      { Breed(ESeason::Spring, false, true, 3, 3, 5); D->bLaysEggs = true; D->HatchSurvival = 0.5f; }
	else if (Id == "Hawk")      { Breed(ESeason::Spring, false, true, 5, 2, 3); D->bLaysEggs = true; D->HatchSurvival = 0.6f; }
	else if (Id == "Owl")       { Breed(ESeason::Winter, false, true, 5, 2, 4); D->bLaysEggs = true; D->HatchSurvival = 0.5f; }
	else if (Id == "Mammoth")  { Set(EPTDiet::Herbivore, EPTBiome::Meadow, 22, 5, 9, 95, 650, 1600, 70, 1500, FVector(480, 200, 340)); D->FearRange = 1200.f; D->LifespanDays = 2500.f; D->BirthRatePerDay = 0.006f; } // S22
	else if (Id == "Human")     { Breed(ESeason::Spring, true, true, 36, 1, 1); D->ConceiveChance = 0.04f; }

	D->ThirstPerHour *= 0.5f; D->HungerPerHour *= 0.75f;
	// small animals get their water from dew/food
	if (Id == "Hare" || Id == "Squirrel" || Id == "Rodent" || Id == "Snake" || Id == "Fox") D->ThirstPerHour = 0.f;
	if (Id == "Hare" || Id == "Squirrel" || Id == "Rodent") D->HungerPerHour = 2.f;
	// butchering yields and danger
	using R = EResourceType;
	D->Yields.Reset(); D->Danger = 0.f; D->bSnareable = false;
	auto Y = [D](std::initializer_list<TPair<EResourceType, int32>> L) { for (const auto& P : L) D->Yields.Add(P.Key, P.Value); };
	if (Id == "Deer")           Y({ {R::Hides, 2}, {R::Bone, 3}, {R::Fat, 1} });
	else if (Id == "Aurochs")   { Y({ {R::Hides, 5}, {R::Bone, 8}, {R::Fat, 4} }); D->Danger = 0.6f; }
	else if (Id == "Horse")     Y({ {R::Hides, 3}, {R::Bone, 5}, {R::Fat, 2} });
	else if (Id == "Boar")      { Y({ {R::Hides, 2}, {R::Bone, 2}, {R::Fat, 3}, {R::TeethClaws, 2} }); D->Danger = 0.4f; }
	else if (Id == "Wolf")      { Y({ {R::Hides, 2}, {R::Bone, 2}, {R::TeethClaws, 4} }); D->Danger = 0.5f; }
	else if (Id == "CaveLion" || Id == "Leopard") { Y({ {R::Hides, 3}, {R::Bone, 3}, {R::TeethClaws, 6} }); D->Danger = 0.9f; }
	else if (Id == "Bear")      { Y({ {R::Hides, 5}, {R::Bone, 5}, {R::Fat, 8}, {R::TeethClaws, 8} }); D->Danger = 1.f; }
	else if (Id == "Crocodile") { Y({ {R::CrocSkin, 4}, {R::Bone, 3}, {R::TeethClaws, 10} }); D->Danger = 1.f; }
	else if (Id == "Fox")       { Y({ {R::Hides, 1}, {R::TeethClaws, 1} }); D->bSnareable = true; }
	else if (Id == "Hare" || Id == "Squirrel" || Id == "Rodent") { Y({ {R::Hides, 1} }); D->bSnareable = true; }
	else if (Id == "Frog" || Id == "Snake") { Y({ {R::Bone, 1} }); D->bSnareable = Id == "Snake"; }
	else if (Id == "Duck" || Id == "Goose" || Id == "Heron" || Id == "Crow" || Id == "Songbird") { Y({ {R::Feathers, Id == "Songbird" ? 1 : 4}, {R::Fat, Id == "Goose" ? 2 : 0} }); D->bSnareable = Id != "Heron"; }
	else if (Id == "Vulture" || Id == "Hawk" || Id == "Owl") Y({ {R::Feathers, 6}, {R::TeethClaws, 2} });
}
