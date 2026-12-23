#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "PTRTSCameraPawn.h"
#include "Kismet/GameplayStatics.h"
// PrimalTribes - Advanced Captive/Thrall, Religion/Faith & Core Mechanics Systems
#include "PTEcosystemSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

static const TCHAR* GAdvTribeNames[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };

const TCHAR* PTCaptiveStatusName(EPTCaptiveStatus S)
{
	switch (S)
	{
	case EPTCaptiveStatus::Captive:    return TEXT("Captive");
	case EPTCaptiveStatus::Thrall:     return TEXT("Thrall");
	case EPTCaptiveStatus::Integrated: return TEXT("Integrated");
	default:                           return TEXT("Free");
	}
}

const TCHAR* PTCaptivePolicyName(EPTCaptivePolicy P)
{
	switch (P)
	{
	case EPTCaptivePolicy::Harsh:   return TEXT("Harsh");
	case EPTCaptivePolicy::Lenient: return TEXT("Lenient");
	default:                        return TEXT("Balanced");
	}
}

const TCHAR* PTCaptiveLaborName(EPTCaptiveLabor L)
{
	switch (L)
	{
	case EPTCaptiveLabor::Woodcutting:  return TEXT("Woodcutting");
	case EPTCaptiveLabor::Quarrying:    return TEXT("Quarrying");
	case EPTCaptiveLabor::Gathering:    return TEXT("Gathering");
	case EPTCaptiveLabor::Farming:      return TEXT("Farming");
	case EPTCaptiveLabor::Construction: return TEXT("Construction");
	case EPTCaptiveLabor::Crafting:     return TEXT("Crafting");
	default:                            return TEXT("Hauling");
	}
}

const TCHAR* PTSpiritPathName(uint8 Path)
{
	static const TCHAR* N[5] = {
		TEXT("Sun & Sky"),
		TEXT("Earth Mother"),
		TEXT("Blood of the Hunt"),
		TEXT("Ancestral Spirits"),
		TEXT("River & Storm")
	};
	return N[FMath::Clamp<int32>(Path, 0, 4)];
}

const TCHAR* PTSpiritPathDesc(uint8 Path)
{
	static const TCHAR* D[5] = {
		TEXT("+Warmth, +Morale, +Devotion in clear skies"),
		TEXT("+Fertility, +Gathering & Farming, +Healing"),
		TEXT("+Hunting & Combat power, +Harsh labor yield"),
		TEXT("+Research speed, +Skill XP, +Elder wisdom"),
		TEXT("+Fishing & Water, +Storm resilience, +Trade")
	};
	return D[FMath::Clamp<int32>(Path, 0, 4)];
}

const TCHAR* PTTenetName(int32 Idx)
{
	static const TCHAR* N[6] = {
		TEXT("Sacred Labor"),
		TEXT("Fertility Rites"),
		TEXT("Warrior Ancestors"),
		TEXT("Winter Hearth"),
		TEXT("Herbal Wisdom"),
		TEXT("Bountiful Hunt")
	};
	return N[FMath::Clamp(Idx, 0, 5)];
}

const TCHAR* PTTenetDesc(int32 Idx)
{
	static const TCHAR* D[6] = {
		TEXT("Thralls gain +50% obedience & -3 unrest/day"),
		TEXT("+20% food gathering & stronger population growth"),
		TEXT("+20% combat power & +15% camp guard coverage"),
		TEXT("+15 winter warmth & lower firewood consumption"),
		TEXT("+50% injury healing & +2 herbs gathered/day"),
		TEXT("+25% hunting yield & +2 hides stockpiled/day")
	};
	return D[FMath::Clamp(Idx, 0, 5)];
}

int32 PTTenetCost(int32 Idx)
{
	static const int32 C[6] = { 40, 45, 50, 40, 45, 50 };
	return C[FMath::Clamp(Idx, 0, 5)];
}

const TCHAR* PTRitualName(int32 Idx)
{
	static const TCHAR* N[6] = {
		TEXT("Hunt Blessing"),
		TEXT("Harvest Thanks"),
		TEXT("Solstice Vigil"),
		TEXT("Rain Invocation"),
		TEXT("Purification Rite"),
		TEXT("Ancestor Feast")
	};
	return N[FMath::Clamp(Idx, 0, 5)];
}

const TCHAR* PTRitualDesc(int32 Idx)
{
	static const TCHAR* D[6] = {
		TEXT("3d: +30% hunting food & leather"),
		TEXT("4d: +15 Morale & +25% gather yield"),
		TEXT("4d: +20 Warmth & +20 Devotion"),
		TEXT("3d: Shifts weather & +food/water"),
		TEXT("2d: Heals sick, -30 Heresy, -15 Unrest"),
		TEXT("4d: +35 Devotion & +20 Tribe Morale")
	};
	return D[FMath::Clamp(Idx, 0, 5)];
}

const TCHAR* PTRitualCostText(int32 Idx)
{
	static const TCHAR* C[6] = {
		TEXT("10 Wood, 4 Herbs"),
		TEXT("20 Food"),
		TEXT("15 Wood, 5 Hides"),
		TEXT("6 Herbs, 4 Bone"),
		TEXT("8 Herbs"),
		TEXT("25 Food, 5 Bone")
	};
	return C[FMath::Clamp(Idx, 0, 5)];
}

const TCHAR* PTOmenName(uint8 Omen)
{
	static const TCHAR* N[6] = {
		TEXT("Calm Skies"),
		TEXT("Blood Moon"),
		TEXT("Abundant Migration"),
		TEXT("Warm Sun"),
		TEXT("Harsh Frost Omen"),
		TEXT("Whispering Spirits")
	};
	return N[FMath::Clamp<int32>(Omen, 0, 5)];
}

const TCHAR* PTOmenDesc(uint8 Omen)
{
	static const TCHAR* D[6] = {
		TEXT("The spirits are quiet."),
		TEXT("+15% Combat, +6 Heresy/day until purified"),
		TEXT("+25% Hunting food, +5 Morale"),
		TEXT("+15 Warmth, +6 Devotion/day"),
		TEXT("-12 Warmth, +4 Heresy/day unless Solstice Vigil"),
		TEXT("+15% Research, +4 Heresy/day")
	};
	return D[FMath::Clamp<int32>(Omen, 0, 5)];
}

const TCHAR* PTToolTierName(uint8 Tier)
{
	static const TCHAR* N[5] = {
		TEXT("Flint"),
		TEXT("Polished Stone"),
		TEXT("Bone & Antler"),
		TEXT("Obsidian & Copper"),
		TEXT("Star-Metal")
	};
	return N[FMath::Clamp<int32>(Tier, 0, 4)];
}

const TCHAR* PTTrait2Name(uint8 T2)
{
	static const TCHAR* N[7] = {
		TEXT("Steady"),
		TEXT("Hardy"),
		TEXT("Swift"),
		TEXT("Devout"),
		TEXT("Fierce"),
		TEXT("Skilled Crafter"),
		TEXT("Stoic")
	};
	return N[FMath::Clamp<int32>(T2, 0, 6)];
}

const TCHAR* PTTrait2Desc(uint8 T2)
{
	static const TCHAR* D[7] = {
		TEXT("Reliable in camp duties"),
		TEXT("+20% cold & health resilience"),
		TEXT("+12% movement & haul speed"),
		TEXT("+3 Devotion/day at camp"),
		TEXT("+18% combat & guard strength"),
		TEXT("+18% crafting & tool output"),
		TEXT("-30% morale loss in hardship")
	};
	return D[FMath::Clamp<int32>(T2, 0, 6)];
}

bool UPTEcosystemSubsystem::IsEligibleAdultForCapture(int32 i) const
{
	if (!Agents.IsValidIndex(i) || HumanSpecies == INDEX_NONE || !Species.IsValidIndex(HumanSpecies) || !Species[HumanSpecies])
		return false;
	const FPTAgent& A = Agents[i];
	if (!A.bAlive || A.Species != HumanSpecies || A.Tribe < 0)
		return false;
	// STRICT HARD RULE: Children are NEVER captured, enslaved, traded, or targeted.
	const float Mat = FMath::Max(1.f, Species[HumanSpecies]->MaturityDays);
	if (A.AgeDays < Mat || FamChild(i))
		return false;
	if (Soc.IsValidIndex(i) && (Soc[i].Job == EPTJob::Child || Soc[i].Job == EPTJob::Apprentice))
		return false;
	if (A.Pregnant > 0.f || BabyMothers.Contains(i))
		return false;
	return true;
}

int32 UPTEcosystemSubsystem::VerifyNoChildCaptives() const
{
	int32 Violations = 0;
	const float Mat = (HumanSpecies != INDEX_NONE && Species.IsValidIndex(HumanSpecies) && Species[HumanSpecies])
		? FMath::Max(1.f, Species[HumanSpecies]->MaturityDays) : 100.f;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HumanSpecies) continue;
		const bool bChild = (A.AgeDays < Mat) || FamChild(i) || (Soc.IsValidIndex(i) && Soc[i].Job == EPTJob::Child);
		const bool bIsCap = A.bCaptive || (Soc.IsValidIndex(i) && (Soc[i].CaptiveStatus == EPTCaptiveStatus::Captive || Soc[i].CaptiveStatus == EPTCaptiveStatus::Thrall));
		if (bChild && bIsCap)
		{
			++Violations;
			UE_LOG(LogTemp, Error, TEXT("[PTAdv] CHILD CAPTIVE VIOLATION agent %d age %.1f mat %.1f"), i, A.AgeDays, Mat);
		}
	}
	return Violations;
}

bool UPTEcosystemSubsystem::HasTenet(int32 Tribe, int32 TenetIdx) const
{
	if (!TSoc.IsValidIndex(Tribe) || TenetIdx < 0 || TenetIdx >= 6) return false;
	return (TSoc[Tribe].TenetsMask & (1u << TenetIdx)) != 0;
}

float UPTEcosystemSubsystem::GetToolTierMultiplier(int32 AgentIdx) const
{
	if (!Soc.IsValidIndex(AgentIdx)) return 1.f;
	static const float Mul[5] = { 1.0f, 1.18f, 1.35f, 1.55f, 1.90f };
	const float Base = Mul[FMath::Clamp<int32>(Soc[AgentIdx].ToolTier, 0, 4)];
	return Soc[AgentIdx].ToolDurability < 10.f ? Base * 0.72f : Base;
}

int32 UPTEcosystemSubsystem::GetSkillLevel(int32 AgentIdx, int32 JobIdx) const
{
	if (!Soc.IsValidIndex(AgentIdx)) return 1;
	const float V = Soc[AgentIdx].Skill[FMath::Clamp(JobIdx, 0, 11)];
	return FMath::Clamp(1 + FMath::FloorToInt(V * 4.99f), 1, 5);
}

int32 UPTEcosystemSubsystem::CountCaptivesFrom(int32 HolderTribe, int32 OriginTribe) const
{
	int32 N = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!Agents[i].bAlive || !Agents[i].bCaptive || Agents[i].Tribe != HolderTribe) continue;
		const int32 Orig = (Soc.IsValidIndex(i) && Soc[i].OriginTribe >= 0) ? (int32)Soc[i].OriginTribe : CaptiveFrom.FindRef(i);
		if (Orig == OriginTribe) ++N;
	}
	return N;
}

void UPTEcosystemSubsystem::AdvInit()
{
	if (bAdvInit) return;
	bAdvInit = true;
	for (int32 t = 0; t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		// Default pantheon aligned with each tribe's character
		const ETribe Tr = Tribes.IsValidIndex(t) ? Tribes[t].Tribe : ETribe::Sapiens;
		TS.SpiritPath = Tr == ETribe::Neanderthal ? 2 : Tr == ETribe::Sapiens ? 0 : Tr == ETribe::Denisovan ? 3 : 1;
		TS.Devotion = 65.f;
		TS.Heresy = 8.f;
		TS.ActiveOmen = (uint8)(1 + (t % 3)); // start with a live omen
		TS.OmenDaysLeft = 4.f;
		TS.TribeToolTier = (uint8)FMath::Clamp(TS.Era - 1, 0, 3);
	}
	for (int32 i = 0; i < Soc.Num(); ++i)
	{
		if (Soc[i].Trait2 == 0)
			Soc[i].Trait2 = (uint8)(1 + ((i * 11 + 3) % 6));
		Soc[i].ToolDurability = FMath::Clamp(75.f + (i % 25), 50.f, 100.f);
	}
}

void UPTEcosystemSubsystem::AdvDaily()
{
	AdvInit();
	// Safety sanitize: ensure no child can ever be marked captive
	const float Mat = (HumanSpecies != INDEX_NONE && Species.IsValidIndex(HumanSpecies) && Species[HumanSpecies])
		? FMath::Max(1.f, Species[HumanSpecies]->MaturityDays) : 100.f;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (Agents[i].bAlive && Agents[i].Species == HumanSpecies && (Agents[i].AgeDays < Mat || FamChild(i)))
		{
			if (Agents[i].bCaptive) { Agents[i].bCaptive = false; CaptiveFrom.Remove(i); }
			if (Soc.IsValidIndex(i)) { Soc[i].CaptiveStatus = EPTCaptiveStatus::Free; }
		}
	}
	AdvCaptiveDaily();
	AdvFaithDaily();
	AdvMechanicsDaily();
	AdvClanRelDaily();
	AdvDogsDaily();
	AdvBuildingsDaily(); AdvHerdDaily();
}

void UPTEcosystemSubsystem::AdvCaptiveDaily()
{
	if (!Res) return;
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;
		if (TS.GuardSweepDaysLeft > 0.f)
		{
			TS.GuardSweepDaysLeft = FMath::Max(0.f, TS.GuardSweepDaysLeft - 1.f);
			if (TS.GuardSweepDaysLeft <= 0.f) TS.bGuardSweepActive = false;
		}
		for (int32 o = 0; o < 4; ++o)
			if (TS.TributeCooldown[o] > 0.f) TS.TributeCooldown[o] = FMath::Max(0.f, TS.TributeCooldown[o] - 1.f);

		// Collect adult guards & palisade/defensive structures
		TArray<FVector> GuardSpots;
		int32 GuardCount = 0;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive || !Soc.IsValidIndex(i)) continue;
			if (Soc[i].Job == EPTJob::Guard || (Soc[i].Job == EPTJob::Hunter && !Agents[i].bFemale))
			{
				GuardSpots.Add(Agents[i].Pos);
				++GuardCount;
			}
		}
		int32 DefenseSites = 0;
		for (const FPTSite& S : Sites)
			if (S.Tribe == t && S.bDone && (S.Type == PTB_Palisade || S.Type == PTB_Gate)) ++DefenseSites;

		TArray<int32> CapIdx;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || !Agents[i].bCaptive || Agents[i].Tribe != t) continue;
			if (!IsEligibleAdultForCapture(i)) { Agents[i].bCaptive = false; continue; }
			CapIdx.Add(i);
		}
		TS.CaptiveCount = CapIdx.Num();
		if (CapIdx.Num() == 0)
		{
			TS.GuardCoverage = FMath::Clamp((GuardCount * 18.f + DefenseSites * 10.f + (HasTenet(t, 2) ? 15.f : 0.f)), 0.f, 100.f);
			TS.RevoltRisk = 0.f;
			continue;
		}

		const float RawCov = (GuardCount * 22.f) / FMath::Max(1.f, (float)CapIdx.Num() * 0.65f)
			+ DefenseSites * 10.f
			+ (TS.bGuardSweepActive ? 30.f : 0.f)
			+ (HasTenet(t, 2) ? 15.f : 0.f);
		TS.GuardCoverage = FMath::Clamp(RawCov, 0.f, 100.f);

		float SumUnrest = 0.f;
		const bool bSacredLabor = HasTenet(t, 0);
		for (int32 i : CapIdx)
		{
			FPTAgent& A = Agents[i];
			if (!Soc.IsValidIndex(i)) continue;
			FPTSoc& S = Soc[i];
			if (S.CaptiveStatus == EPTCaptiveStatus::Free) S.CaptiveStatus = EPTCaptiveStatus::Captive;
			if (S.OriginTribe < 0)
			{
				const int32* F = CaptiveFrom.Find(i);
				S.OriginTribe = (int8)(F ? *F : ((t + 1) % FMath::Max(1, Tribes.Num())));
			}
			S.DaysCaptive++;

			// Check guard proximity
			bool bGuarded = TS.bGuardSweepActive || (TS.GuardCoverage >= 55.f);
			for (const FVector& GP : GuardSpots)
			{
				if (FVector::DistSquared2D(A.Pos, GP) < 2600.f * 2600.f) { bGuarded = true; break; }
			}
			S.bUnderGuard = bGuarded;

			// Policy simulation
			float OutputMul = 1.0f;
			float ObDelta = 0.f, UnDelta = 0.f;
			switch (TS.CaptivePolicy)
			{
			case EPTCaptivePolicy::Harsh:
				OutputMul = 1.35f * (TS.SpiritPath == 2 ? 1.12f : 1.f);
				ObDelta = 1.2f;
				UnDelta = bGuarded ? 3.5f : 7.5f;
				A.Energy = FMath::Max(10.f, A.Energy - 14.f);
				break;
			case EPTCaptivePolicy::Lenient:
				OutputMul = 0.85f;
				ObDelta = 8.0f * (bSacredLabor ? 1.5f : 1.f);
				UnDelta = bGuarded ? -7.0f : -4.5f;
				break;
			default: // Balanced
				OutputMul = 1.0f;
				ObDelta = 4.0f * (bSacredLabor ? 1.5f : 1.f);
				UnDelta = bGuarded ? -2.0f : 2.5f;
				break;
			}
			if (bSacredLabor) UnDelta -= 3.f;

			S.Obedience = FMath::Clamp(S.Obedience + ObDelta, 0.f, 100.f);
			S.Unrest = FMath::Clamp(S.Unrest + UnDelta, 0.f, 100.f);
			if (S.CaptiveStatus == EPTCaptiveStatus::Captive && S.Obedience >= 45.f)
				S.CaptiveStatus = EPTCaptiveStatus::Thrall;

			// Real labor output into tribe stores!
			const int32 BaseYield = FMath::Max(1, FMath::RoundToInt(3.f * OutputMul * GetToolTierMultiplier(i)));
			switch (S.AssignedLabor)
			{
			case EPTCaptiveLabor::Woodcutting:  Res->AddResource(Tr, EResourceType::Wood, BaseYield + 1); break;
			case EPTCaptiveLabor::Quarrying:    Res->AddResource(Tr, EResourceType::Stone, BaseYield); break;
			case EPTCaptiveLabor::Gathering:    Res->AddResource(Tr, EResourceType::Food, BaseYield + 1); break;
			case EPTCaptiveLabor::Farming:      Res->AddResource(Tr, EResourceType::Food, BaseYield + 2); break;
			case EPTCaptiveLabor::Construction: TS.BuildProgress += 0.12f * OutputMul; Res->AddResource(Tr, EResourceType::Wood, 1); break;
			case EPTCaptiveLabor::Crafting:     TS.Tools += 0.6f * OutputMul; Res->AddResource(Tr, EResourceType::Hides, 1); break;
			default: /* Hauling */              Res->AddResource(Tr, EResourceType::Wood, 2); Res->AddResource(Tr, EResourceType::Food, 2); break;
			}

			// Heresy trickle from unassimilated captives
			if (S.CaptiveStatus == EPTCaptiveStatus::Captive)
				TS.Heresy = FMath::Clamp(TS.Heresy + 0.6f, 0.f, 100.f);

			SumUnrest += S.Unrest;

			// Unguarded escape attempt
			if (!bGuarded && S.Unrest >= 70.f && Rng.FRand() < 0.18f && Tribes.IsValidIndex(S.OriginTribe))
			{
				const int32 Orig = S.OriginTribe;
				A.bCaptive = false; A.Tribe = (int8)Orig; A.State = EPTCreatureState::Flee; A.Target = Tribes[Orig].Village;
				S.CaptiveStatus = EPTCaptiveStatus::Free; CaptiveFrom.Remove(i);
				TS.CaptivesEscaped++;
				SocLogAt(t, FString::Printf(TEXT("Captive %s slipped past our guards and fled back to the %s!"), *S.Name, GAdvTribeNames[FMath::Clamp(Orig, 0, 3)]), A.Pos, i);
			}
		}

		const float AvgUnrest = SumUnrest / FMath::Max(1, CapIdx.Num());
		TS.RevoltRisk = FMath::Clamp(AvgUnrest * 1.15f - TS.GuardCoverage * 0.65f, 0.f, 100.f);

		// Coordinated Thrall Uprising
		if (CapIdx.Num() >= 2 && TS.RevoltRisk >= 72.f && Rng.FRand() < 0.30f)
		{
			if (TS.GuardCoverage >= 40.f)
			{
				// Guards quell the uprising
				TS.RevoltsQuelled++;
				for (int32 i : CapIdx) if (Soc.IsValidIndex(i)) Soc[i].Unrest = FMath::Max(25.f, Soc[i].Unrest - 30.f);
				SocLogAt(t, TEXT("A captive uprising broke out at camp, but our warriors swiftly quelled it!"), Tribes[t].Village);
			}
			else
			{
				// Captives break free and flee home
				int32 Fled = 0;
				for (int32 i : CapIdx)
				{
					if (!Soc.IsValidIndex(i)) continue;
					const int32 Orig = Tribes.IsValidIndex(Soc[i].OriginTribe) ? (int32)Soc[i].OriginTribe : ((t + 1) % Tribes.Num());
					Agents[i].bCaptive = false; Agents[i].Tribe = (int8)Orig; Agents[i].State = EPTCreatureState::Flee; Agents[i].Target = Tribes[Orig].Village;
					Soc[i].CaptiveStatus = EPTCaptiveStatus::Free; CaptiveFrom.Remove(i); ++Fled;
				}
				TS.CaptivesEscaped += Fled;
				SocLogAt(t, FString::Printf(TEXT("Thrall revolt! %d captives overpowered the camp and escaped!"), Fled), Tribes[t].Village);
			}
		}
	}
}

void UPTEcosystemSubsystem::AdvFaithDaily()
{
	if (!Res) return;
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;

		// Tick ritual cooldowns & active buff
		for (int32 k = 0; k < 6; ++k)
			if (TS.RitualCooldown[k] > 0.f) TS.RitualCooldown[k] = FMath::Max(0.f, TS.RitualCooldown[k] - 1.f);
		if (TS.ActiveBuffDaysLeft > 0.f)
		{
			TS.ActiveBuffDaysLeft = FMath::Max(0.f, TS.ActiveBuffDaysLeft - 1.f);
			if (TS.ActiveBuffDaysLeft <= 0.f) TS.ActiveBuff = 0;
		}

		// Count Shamans, Devout villagers & Sacred Sites
		int32 Shamans = 0, DevoutN = 0;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive || !Soc.IsValidIndex(i)) continue;
			if (Soc[i].Job == EPTJob::Shaman) ++Shamans;
			if (Soc[i].Trait2 == 3) ++DevoutN;
		}
		int32 SacredSites = 0;
		for (const FPTSite& S : Sites)
			if (S.Tribe == t && S.bDone && (S.Type == PTB_Shrine || S.Type == PTB_RitualGround || S.Type == PTB_DarkAltar)) ++SacredSites;

		// Devotion generation
		float DevGain = 4.f + Shamans * 6.f + SacredSites * 4.f + DevoutN * 2.5f + (TS.Faith > 65.f ? 3.f : 0.f);
		if (TS.ActiveOmen == 3) DevGain += 6.f; // Warm Sun
		if (TS.Heresy > 60.f) DevGain *= 0.6f;
		TS.Devotion = FMath::Clamp(TS.Devotion + DevGain, 0.f, 500.f);

		// Heresy & Schism drift
		float HerDelta = (TS.Faith < 40.f ? 3.5f : -1.5f) - Shamans * 2.f - SacredSites * 1.f;
		if (TS.ActiveOmen == 1) HerDelta += 6.f; // Blood Moon
		else if (TS.ActiveOmen == 4 && TS.ActiveBuff != 3) HerDelta += 4.f;
		else if (TS.ActiveOmen == 5) HerDelta += 4.f;
		TS.Heresy = FMath::Clamp(TS.Heresy + HerDelta, 0.f, 100.f);

		if (TS.Heresy > 70.f)
		{
			TS.Faith = FMath::Max(10.f, TS.Faith - 4.f);
			TS.Morale = FMath::Max(10.f, TS.Morale - 5.f);
		}

		// Tenet passive bonuses
		if (HasTenet(t, 1)) Res->AddResource(Tr, EResourceType::Food, 4);    // Fertility Rites
		if (HasTenet(t, 3)) TS.Warmth = FMath::Min(100.f, TS.Warmth + 8.f);  // Winter Hearth
		if (HasTenet(t, 4)) TS.Herbs = FMath::Min(99.f, TS.Herbs + 2.f);     // Herbal Wisdom
		if (HasTenet(t, 5)) { Res->AddResource(Tr, EResourceType::Food, 4); Res->AddResource(Tr, EResourceType::Hides, 2); } // Bountiful Hunt

		// Active ritual buff effects
		if (TS.ActiveBuff == 1) { Res->AddResource(Tr, EResourceType::Food, 6); Res->AddResource(Tr, EResourceType::Hides, 2); } // Hunt Blessing
		else if (TS.ActiveBuff == 2) { Res->AddResource(Tr, EResourceType::Food, 5); TS.Morale = FMath::Min(100.f, TS.Morale + 4.f); } // Harvest Thanks
		else if (TS.ActiveBuff == 3) { TS.Warmth = FMath::Min(100.f, TS.Warmth + 12.f); } // Solstice Vigil
		else if (TS.ActiveBuff == 4) { Res->AddResource(Tr, EResourceType::Water, 10); Res->AddResource(Tr, EResourceType::Food, 4); } // Rain Invocation
		else if (TS.ActiveBuff == 6) { TS.Morale = FMath::Min(100.f, TS.Morale + 6.f); } // Ancestor Feast

		// Omens rotation
		TS.OmenDaysLeft -= 1.f;
		if (TS.OmenDaysLeft <= 0.f)
		{
			TS.ActiveOmen = (uint8)Rng.RandRange(1, 5);
			TS.OmenDaysLeft = (float)Rng.RandRange(3, 6);
			SocLogAt(t, FString::Printf(TEXT("Omen observed: %s (%s)."), PTOmenName(TS.ActiveOmen), PTOmenDesc(TS.ActiveOmen)), Tribes[t].Village);
		}
	}
}

void UPTEcosystemSubsystem::AdvMechanicsDaily()
{
	if (!Res) return;
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;

		// Tool Tier progression based on Era + Resources
		const uint8 TargetTier = (uint8)FMath::Clamp(TS.Era - 1 + (TS.Tools >= 18.f ? 1 : 0), 0, 3);
		if (TargetTier > TS.TribeToolTier)
		{
			TS.TribeToolTier = TargetTier;
			SocLogAt(t, FString::Printf(TEXT("Our toolmakers now craft %s tools!"), PTToolTierName(TS.TribeToolTier)), Tribes[t].Village);
		}

		// Per-adult tool durability wear & auto-replacement + skill XP
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Tribe != t || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
			if (FamChild(i)) continue;
			FPTSoc& S = Soc[i];
			if (S.Trait2 == 0) S.Trait2 = (uint8)(1 + ((i * 11 + 3) % 6));
			if (S.ToolTier < TS.TribeToolTier && TS.Tools >= 1.f)
			{
				S.ToolTier = TS.TribeToolTier;
				S.ToolDurability = 100.f;
				TS.Tools = FMath::Max(0.f, TS.Tools - 1.f);
			}
			// Wear during work/combat
			S.ToolDurability = FMath::Max(0.f, S.ToolDurability - (S.Job == EPTJob::Hunter || S.Job == EPTJob::Guard ? 7.f : 4.5f));
			if (S.ToolDurability < 20.f && TS.Tools >= 1.f)
			{
				TS.Tools -= 1.f;
				S.ToolDurability = 100.f;
				S.ToolTier = TS.TribeToolTier;
			}
			// Ancestral Spirits boosts skill XP
			if (TS.SpiritPath == 3 && S.Job != EPTJob::None)
			{
				const int32 J = FMath::Clamp((int32)S.Job, 0, 11);
				S.Skill[J] = FMath::Min(1.f, S.Skill[J] + 0.015f);
			}
			// Herbal Wisdom heals wounds faster
			if (HasTenet(t, 4) && Agents[i].Wounds > 0.f)
				Agents[i].Wounds = FMath::Max(0.f, Agents[i].Wounds - 15.f);
		}

		// Multi-factor Morale Breakdown (Shelter, Food, Warmth, Faith, Safety, Captive Policy)
		const int32 Food = Res->GetAmount(Tr, EResourceType::Food);
		const float Preserved = TotalPreservedFood(t);
		TS.MoraleShelter = FMath::Clamp((TS.Huts * 3.5f - TS.Pop * 0.8f), -12.f, 15.f);
		TS.MoraleFood = FMath::Clamp((Food / FMath::Max(1.f, (float)TS.Pop)) * 1.8f + (Preserved > 20.f ? 4.f : 0.f) - 4.f, -15.f, 15.f);
		TS.MoraleWarmth = FMath::Clamp((TS.Warmth - 55.f) * 0.25f, -15.f, 12.f);
		TS.MoraleFaith = FMath::Clamp((TS.Faith - 50.f) * 0.22f - (TS.Heresy > 50.f ? (TS.Heresy - 50.f) * 0.2f : 0.f), -12.f, 12.f);
		TS.MoraleSafety = FMath::Clamp(TS.GuardCoverage * 0.12f - TS.RevoltRisk * 0.15f, -12.f, 12.f);
		TS.MoralePolicy = TS.CaptiveCount == 0 ? 0.f : (TS.CaptivePolicy == EPTCaptivePolicy::Harsh ? -5.f : TS.CaptivePolicy == EPTCaptivePolicy::Lenient ? 4.f : 0.f);
		const float TargetMorale = FMath::Clamp(55.f + TS.MoraleShelter + TS.MoraleFood + TS.MoraleWarmth + TS.MoraleFaith + TS.MoraleSafety + TS.MoralePolicy, 5.f, 100.f);
		TS.Morale = FMath::Clamp(FMath::Lerp(TS.Morale, TargetMorale, 0.35f), 5.f, 100.f);
	}
}

void UPTEcosystemSubsystem::SetCaptivePolicy(int32 Tribe, EPTCaptivePolicy Policy, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return; }
	TSoc[Tribe].CaptivePolicy = Policy;
	Out = FString::Printf(TEXT("Captive policy set to %s."), PTCaptivePolicyName(Policy));
	SocLogAt(Tribe, Out, Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector);
}

void UPTEcosystemSubsystem::AssignCaptiveLabor(int32 AgentIdx, EPTCaptiveLabor Labor)
{
	if (!Agents.IsValidIndex(AgentIdx) || !Agents[AgentIdx].bCaptive || FamChild(AgentIdx)) return;
	if (Soc.IsValidIndex(AgentIdx)) Soc[AgentIdx].AssignedLabor = Labor;
}

void UPTEcosystemSubsystem::CycleCaptiveLabor(int32 AgentIdx, FString& Out)
{
	if (!Soc.IsValidIndex(AgentIdx) || !Agents.IsValidIndex(AgentIdx) || !Agents[AgentIdx].bCaptive || FamChild(AgentIdx)) { Out = TEXT("Not a captive."); return; }
	const int32 Next = ((int32)Soc[AgentIdx].AssignedLabor + 1) % (int32)EPTCaptiveLabor::Count;
	Soc[AgentIdx].AssignedLabor = (EPTCaptiveLabor)Next;
	Out = FString::Printf(TEXT("%s assigned to %s."), *Soc[AgentIdx].Name, PTCaptiveLaborName(Soc[AgentIdx].AssignedLabor));
}

bool UPTEcosystemSubsystem::FreeCaptive(int32 AgentIdx, FString& Out)
{
	if (!Agents.IsValidIndex(AgentIdx) || !Agents[AgentIdx].bAlive || !Agents[AgentIdx].bCaptive || !Soc.IsValidIndex(AgentIdx))
	{
		Out = TEXT("No valid captive selected.");
		return false;
	}
	FPTAgent& A = Agents[AgentIdx];
	FPTSoc& S = Soc[AgentIdx];
	const int32 Holder = A.Tribe;
	const int32 Orig = Tribes.IsValidIndex(S.OriginTribe) ? (int32)S.OriginTribe : (CaptiveFrom.Contains(AgentIdx) ? CaptiveFrom[AgentIdx] : ((Holder + 1) % FMath::Max(1, Tribes.Num())));
	A.bCaptive = false;
	A.Tribe = (int8)Orig;
	A.Fear = 0.f;
	A.State = EPTCreatureState::Wander;
	if (Tribes.IsValidIndex(Orig)) A.Target = Tribes[Orig].Village;
	S.CaptiveStatus = EPTCaptiveStatus::Free;
	S.Unrest = 0.f;
	CaptiveFrom.Remove(AgentIdx);
	if (TSoc.IsValidIndex(Holder))
	{
		TSoc[Holder].CaptivesFreed++;
		TSoc[Holder].CaptiveCount = FMath::Max(0, TSoc[Holder].CaptiveCount - 1);
	}
	if (Tribes.IsValidIndex(Holder) && Tribes.IsValidIndex(Orig) && Holder != Orig)
	{
		Tribes[Holder].Relation[Orig] = FMath::Clamp(Tribes[Holder].Relation[Orig] + 15.f, -100.f, 100.f);
		Tribes[Orig].Relation[Holder] = FMath::Clamp(Tribes[Orig].Relation[Holder] + 15.f, -100.f, 100.f);
	}
	Out = FString::Printf(TEXT("Emancipated %s -> returning to %s (+15 relation)."), *S.Name, GAdvTribeNames[FMath::Clamp(Orig, 0, 3)]);
	if (TSoc.IsValidIndex(Holder)) SocLogAt(Holder, Out, A.Pos, AgentIdx);
	return true;
}

bool UPTEcosystemSubsystem::FreeAllCaptives(int32 Tribe, FString& Out)
{
	int32 N = 0; FString Dummy;
	for (int32 i = 0; i < Agents.Num(); ++i)
		if (Agents[i].bAlive && Agents[i].bCaptive && Agents[i].Tribe == Tribe)
			if (FreeCaptive(i, Dummy)) ++N;
	Out = N > 0 ? FString::Printf(TEXT("Emancipated all %d captives."), N) : TEXT("No captives to free.");
	return N > 0;
}

bool UPTEcosystemSubsystem::IntegrateCaptive(int32 AgentIdx, FString& Out)
{
	if (!Agents.IsValidIndex(AgentIdx) || !Agents[AgentIdx].bAlive || !Agents[AgentIdx].bCaptive || !Soc.IsValidIndex(AgentIdx) || FamChild(AgentIdx))
	{
		Out = TEXT("Not a captive.");
		return false;
	}
	FPTSoc& S = Soc[AgentIdx];
	if (S.Obedience < 65.f)
	{
		Out = FString::Printf(TEXT("%s needs 65+ Obedience to integrate (currently %d)."), *S.Name, FMath::RoundToInt(S.Obedience));
		return false;
	}
	FPTAgent& A = Agents[AgentIdx];
	const int32 Holder = A.Tribe;
	A.bCaptive = false;
	A.Fear = 0.f;
	S.CaptiveStatus = EPTCaptiveStatus::Integrated;
	S.Unrest = 0.f;
	S.Morale = FMath::Max(S.Morale, 70.f);
	CaptiveFrom.Remove(AgentIdx);
	if (TSoc.IsValidIndex(Holder))
	{
		TSoc[Holder].CaptivesIntegrated++;
		TSoc[Holder].CaptiveCount = FMath::Max(0, TSoc[Holder].CaptiveCount - 1);
	}
	Out = FString::Printf(TEXT("%s has been integrated as a full free member of the tribe!"), *S.Name);
	if (TSoc.IsValidIndex(Holder)) SocLogAt(Holder, Out, A.Pos, AgentIdx);
	SocStory(AgentIdx, TEXT("Earned freedom and became a full member of the tribe."));
	return true;
}

bool UPTEcosystemSubsystem::RansomCaptive(int32 AgentIdx, FString& Out)
{
	if (!Res || !Agents.IsValidIndex(AgentIdx) || !Agents[AgentIdx].bAlive || !Agents[AgentIdx].bCaptive || !Soc.IsValidIndex(AgentIdx) || FamChild(AgentIdx))
	{
		Out = TEXT("Not a captive.");
		return false;
	}
	FPTAgent& A = Agents[AgentIdx];
	FPTSoc& S = Soc[AgentIdx];
	const int32 Holder = A.Tribe;
	const int32 Orig = Tribes.IsValidIndex(S.OriginTribe) ? (int32)S.OriginTribe : (CaptiveFrom.Contains(AgentIdx) ? CaptiveFrom[AgentIdx] : ((Holder + 1) % FMath::Max(1, Tribes.Num())));
	if (!Tribes.IsValidIndex(Holder) || !Tribes.IsValidIndex(Orig)) { Out = TEXT("No rival tribe to ransom to."); return false; }

	const ETribe HoldTr = Tribes[Holder].Tribe;
	Res->AddResource(HoldTr, EResourceType::Food, 25);
	Res->AddResource(HoldTr, EResourceType::Hides, 8);
	Res->AddResource(HoldTr, EResourceType::Stone, 10);

	A.bCaptive = false; A.Tribe = (int8)Orig; A.Fear = 0.f; A.State = EPTCreatureState::Wander; A.Target = Tribes[Orig].Village;
	S.CaptiveStatus = EPTCaptiveStatus::Free; S.Unrest = 0.f; CaptiveFrom.Remove(AgentIdx);
	if (TSoc.IsValidIndex(Holder)) TSoc[Holder].CaptiveCount = FMath::Max(0, TSoc[Holder].CaptiveCount - 1);
	Tribes[Holder].Relation[Orig] = FMath::Clamp(Tribes[Holder].Relation[Orig] + 10.f, -100.f, 100.f);
	Tribes[Orig].Relation[Holder] = FMath::Clamp(Tribes[Orig].Relation[Holder] + 10.f, -100.f, 100.f);
	Out = FString::Printf(TEXT("Ransomed %s to %s for +25 Food, +8 Hides, +10 Stone (+10 relation)."), *S.Name, GAdvTribeNames[FMath::Clamp(Orig, 0, 3)]);
	if (TSoc.IsValidIndex(Holder)) SocLogAt(Holder, Out, A.Pos, AgentIdx);
	return true;
}

bool UPTEcosystemSubsystem::DeployGuardSweep(int32 Tribe, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	FPTTribeSoc& TS = TSoc[Tribe];
	TS.bGuardSweepActive = true;
	TS.GuardSweepDaysLeft = 3.f;
	for (int32 i = 0; i < Agents.Num(); ++i)
		if (Agents[i].bAlive && Agents[i].bCaptive && Agents[i].Tribe == Tribe && Soc.IsValidIndex(i))
			Soc[i].Unrest = FMath::Max(0.f, Soc[i].Unrest - 15.f);
	TS.GuardCoverage = FMath::Min(100.f, TS.GuardCoverage + 30.f);
	TS.RevoltRisk = FMath::Max(0.f, TS.RevoltRisk - 25.f);
	Out = TEXT("Guards deployed for 3 days (+30% coverage, -15 captive unrest).");
	SocLogAt(Tribe, Out, Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector);
	return true;
}

bool UPTEcosystemSubsystem::SetSpiritPath(int32 Tribe, uint8 Path, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe) || Path > 4) { Out = TEXT("Invalid spirit path."); return false; }
	TSoc[Tribe].SpiritPath = Path;
	// Map spirit path cleanly onto the 3 base alignments (0 Good, 1 Neutral, 2 Dark)
	const int32 BaseRel = (Path == 2) ? 2 : (Path == 0 || Path == 1) ? 0 : 1;
	if (Tribe >= 0 && Tribe < 4 && Religion[Tribe] != BaseRel) SetReligion(Tribe, BaseRel);
	Out = FString::Printf(TEXT("Spirit Path chosen: %s (%s)."), PTSpiritPathName(Path), PTSpiritPathDesc(Path));
	SocLogAt(Tribe, Out, Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector);
	return true;
}

bool UPTEcosystemSubsystem::UnlockTenet(int32 Tribe, int32 TenetIdx, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe) || TenetIdx < 0 || TenetIdx >= 6) { Out = TEXT("Invalid doctrine."); return false; }
	FPTTribeSoc& TS = TSoc[Tribe];
	if (HasTenet(Tribe, TenetIdx)) { Out = FString::Printf(TEXT("%s is already unlocked."), PTTenetName(TenetIdx)); return false; }
	const int32 Cost = PTTenetCost(TenetIdx);
	if (TS.Devotion < Cost)
	{
		Out = FString::Printf(TEXT("Need %d Devotion for %s (have %d)."), Cost, PTTenetName(TenetIdx), FMath::FloorToInt(TS.Devotion));
		return false;
	}
	TS.Devotion -= Cost;
	TS.TenetsMask |= (1u << TenetIdx);
	TS.Faith = FMath::Min(100.f, TS.Faith + 8.f);
	Out = FString::Printf(TEXT("Doctrine unlocked: %s! (%s)"), PTTenetName(TenetIdx), PTTenetDesc(TenetIdx));
	SocLogAt(Tribe, Out, Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector);
	return true;
}

bool UPTEcosystemSubsystem::InvokeRitual(int32 Tribe, int32 RitualIdx, FString& Out)
{
	if (!Res || !TSoc.IsValidIndex(Tribe) || !Tribes.IsValidIndex(Tribe) || RitualIdx < 0 || RitualIdx >= 6)
	{
		Out = TEXT("Cannot perform ritual.");
		return false;
	}
	FPTTribeSoc& TS = TSoc[Tribe];
	const ETribe Tr = Tribes[Tribe].Tribe;
	if (TS.RitualCooldown[RitualIdx] > 0.f)
	{
		Out = FString::Printf(TEXT("%s on cooldown (%.0f days left)."), PTRitualName(RitualIdx), TS.RitualCooldown[RitualIdx]);
		return false;
	}
	// Check & deduct offering costs
	switch (RitualIdx)
	{
	case 0: // Hunt Blessing: 10 Wood, 4 Herbs
		if (Res->GetAmount(Tr, EResourceType::Wood) < 10 || TS.Herbs < 4.f) { Out = TEXT("Need 10 Wood & 4 Herbs."); return false; }
		Res->RemoveResource(Tr, EResourceType::Wood, 10); TS.Herbs -= 4.f;
		TS.ActiveBuff = 1; TS.ActiveBuffDaysLeft = 3.f; TS.RitualCooldown[0] = 4.f;
		break;
	case 1: // Harvest Thanksgiving: 20 Food
		if (Res->GetAmount(Tr, EResourceType::Food) < 20) { Out = TEXT("Need 20 Food."); return false; }
		Res->RemoveResource(Tr, EResourceType::Food, 20);
		TS.Morale = FMath::Min(100.f, TS.Morale + 15.f);
		TS.ActiveBuff = 2; TS.ActiveBuffDaysLeft = 4.f; TS.RitualCooldown[1] = 5.f;
		break;
	case 2: // Solstice Vigil: 15 Wood, 5 Hides
		if (Res->GetAmount(Tr, EResourceType::Wood) < 15 || Res->GetAmount(Tr, EResourceType::Hides) < 5) { Out = TEXT("Need 15 Wood & 5 Hides."); return false; }
		Res->RemoveResource(Tr, EResourceType::Wood, 15); Res->RemoveResource(Tr, EResourceType::Hides, 5);
		TS.Warmth = FMath::Min(100.f, TS.Warmth + 20.f); TS.Devotion = FMath::Min(500.f, TS.Devotion + 20.f);
		TS.ActiveBuff = 3; TS.ActiveBuffDaysLeft = 4.f; TS.RitualCooldown[2] = 5.f;
		break;
	case 3: // Rain Invocation: 6 Herbs, 4 Bone
		if (TS.Herbs < 6.f || Res->GetAmount(Tr, EResourceType::Bone) < 4) { Out = TEXT("Need 6 Herbs & 4 Bone."); return false; }
		TS.Herbs -= 6.f; Res->RemoveResource(Tr, EResourceType::Bone, 4);
		TS.ActiveBuff = 4; TS.ActiveBuffDaysLeft = 3.f; TS.RitualCooldown[3] = 6.f;
		break;
	case 4: // Purification Rite: 8 Herbs
		if (TS.Herbs < 8.f) { Out = TEXT("Need 8 Herbs."); return false; }
		TS.Herbs -= 8.f;
		TS.Heresy = FMath::Max(0.f, TS.Heresy - 30.f);
		TS.Faith = FMath::Min(100.f, TS.Faith + 10.f);
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Tribe != Tribe || !Soc.IsValidIndex(i)) continue;
			if (Agents[i].bCaptive) Soc[i].Unrest = FMath::Max(0.f, Soc[i].Unrest - 15.f);
			else { Soc[i].Injury = 0; Agents[i].Wounds = 0.f; }
		}
		TS.ActiveBuff = 5; TS.ActiveBuffDaysLeft = 2.f; TS.RitualCooldown[4] = 4.f;
		break;
	case 5: // Ancestor Feast: 25 Food, 5 Bone
		if (Res->GetAmount(Tr, EResourceType::Food) < 25 || Res->GetAmount(Tr, EResourceType::Bone) < 5) { Out = TEXT("Need 25 Food & 5 Bone."); return false; }
		Res->RemoveResource(Tr, EResourceType::Food, 25); Res->RemoveResource(Tr, EResourceType::Bone, 5);
		TS.Devotion = FMath::Min(500.f, TS.Devotion + 35.f); TS.Morale = FMath::Min(100.f, TS.Morale + 20.f);
		TS.ActiveBuff = 6; TS.ActiveBuffDaysLeft = 4.f; TS.RitualCooldown[5] = 6.f;
		break;
	}
	Out = FString::Printf(TEXT("Invoked %s! (%s)"), PTRitualName(RitualIdx), PTRitualDesc(RitualIdx));
	SocLogAt(Tribe, Out, Tribes[Tribe].Village); { extern void PTTrackAudio(const TCHAR* Key); if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.85f); PTTrackAudio(TEXT("drum")); }
	return true;
}

void UPTEcosystemSubsystem::TestSetupCaptives(int32 Tribe, int32 Count)
{
	AdvInit();
	if (!Tribes.IsValidIndex(Tribe) || !TSoc.IsValidIndex(Tribe)) return;
	int32 Taken = 0;
	for (int32 i = 0; i < Agents.Num() && Taken < Count; ++i)
	{
		if (Agents[i].Tribe == Tribe || Agents[i].bCaptive) continue;
		if (!IsEligibleAdultForCapture(i)) continue;
		const int32 From = Agents[i].Tribe;
		FPTAgent& C = Agents[i];
		C.Tribe = (int8)Tribe;
		C.bCaptive = true;
		C.Mate = INDEX_NONE;
		C.State = EPTCreatureState::Wander;
		C.Pos = Tribes[Tribe].Village + FVector(320.f + Taken * 95.f, 260.f - (Taken % 2) * 140.f, 0.f);
		C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y);
		C.Target = C.Pos;
		C.Fear = 65.f;
		CaptiveFrom.Add(i, From);
		if (Soc.IsValidIndex(i))
		{
			FPTSoc& S = Soc[i];
			S.OriginTribe = (int8)From;
			S.DaysCaptive = 2 + Taken * 3;
			S.Obedience = FMath::Clamp(32.f + Taken * 16.f, 20.f, 82.f);
			S.Unrest = FMath::Clamp(58.f - Taken * 10.f, 18.f, 75.f);
			S.CaptiveStatus = S.Obedience >= 45.f ? EPTCaptiveStatus::Thrall : EPTCaptiveStatus::Captive;
			S.AssignedLabor = (EPTCaptiveLabor)(Taken % (int32)EPTCaptiveLabor::Count);
			S.bUnderGuard = (Taken % 2 == 0);
		}
		++Taken;
	}
	AdvCaptiveDaily();
	UE_LOG(LogTemp, Log, TEXT("[PTAdv] TestSetupCaptives tribe=%d taken=%d childViolations=%d"), Tribe, Taken, VerifyNoChildCaptives());
}

void UPTEcosystemSubsystem::TestSetupFaith(int32 Tribe)
{
	AdvInit();
	if (!TSoc.IsValidIndex(Tribe)) return;
	FPTTribeSoc& TS = TSoc[Tribe];
	TS.Devotion = FMath::Max(TS.Devotion, 140.f);
	TS.TenetsMask |= (1u << 0) | (1u << 3); // Sacred Labor + Winter Hearth
	TS.ActiveOmen = 2; // Abundant Migration
	TS.OmenDaysLeft = 5.f;
	TS.ActiveBuff = 1; // Hunt Blessing
	TS.ActiveBuffDaysLeft = 3.f;
	TS.Heresy = 14.f;
	TS.Faith = 78.f;
	UE_LOG(LogTemp, Log, TEXT("[PTAdv] TestSetupFaith tribe=%d devotion=%.0f tenets=%u"), Tribe, TS.Devotion, TS.TenetsMask);
}

static FAutoConsoleCommandWithWorldAndArgs GPTTestCaptivesCmd(
	TEXT("pt.testcaptives"),
	TEXT("pt.testcaptives [tribe=UITribe] [count=4]: populate adult-only captives with varied obedience/unrest/labor"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 T = A.Num() > 0 ? FCString::Atoi(*A[0]) : E->UITribe;
			const int32 N = A.Num() > 1 ? FCString::Atoi(*A[1]) : 4;
			E->TestSetupCaptives(T, N);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTTestFaithCmd(
	TEXT("pt.testfaith"),
	TEXT("pt.testfaith [tribe=UITribe]: populate faith devotion, tenets, omen and active ritual buff"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 T = A.Num() > 0 ? FCString::Atoi(*A[0]) : E->UITribe;
			E->TestSetupFaith(T);
		}
	}));

static FAutoConsoleCommandWithWorld GPTAdvVerifyCmd(
	TEXT("pt.adv.verify"),
	TEXT("pt.adv.verify: verify adult-only captive rule and log advanced system state"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 V = E->VerifyNoChildCaptives();
			const int32 T = E->UITribe;
			if (E->TSoc.IsValidIndex(T))
			{
				const FPTTribeSoc& TS = E->TSoc[T];
				UE_LOG(LogTemp, Log, TEXT("[PTAdvVerify] tribe=%d captives=%d guardCov=%.0f%% revoltRisk=%.0f%% policy=%s childViolations=%d devotion=%.0f heresy=%.0f%% spirit=%s toolTier=%s morale=%.0f (Shl=%.0f Food=%.0f Wrm=%.0f Fth=%.0f Saf=%.0f Pol=%.0f)"),
					T, TS.CaptiveCount, TS.GuardCoverage, TS.RevoltRisk, PTCaptivePolicyName(TS.CaptivePolicy), V,
					TS.Devotion, TS.Heresy, PTSpiritPathName(TS.SpiritPath), PTToolTierName(TS.TribeToolTier),
					TS.Morale, TS.MoraleShelter, TS.MoraleFood, TS.MoraleWarmth, TS.MoraleFaith, TS.MoraleSafety, TS.MoralePolicy);
			}
		}
	}));


// ============================================================================
// Deeper Clan Relationships, Domesticated Dogs (3 Roles) & New Buildings
// ============================================================================

const TCHAR* PTBondTypeName(EPTBondType T)
{
	switch (T)
	{
	case EPTBondType::Friend:    return TEXT("Friend");
	case EPTBondType::CloseAlly: return TEXT("Close Ally");
	case EPTBondType::Courting:  return TEXT("Courting");
	case EPTBondType::Partner:   return TEXT("Partner");
	case EPTBondType::Rival:     return TEXT("Rival");
	case EPTBondType::BloodFeud: return TEXT("Blood Feud");
	case EPTBondType::Mentor:    return TEXT("Mentor");
	case EPTBondType::Kin:       return TEXT("Kin");
	default:                     return TEXT("Acquaintance");
	}
}

const TCHAR* PTDogRoleName(uint8 R)
{
	switch (R % 3)
	{
	case 1:  return TEXT("Camp Watchdog");
	case 2:  return TEXT("Hearth Companion");
	default: return TEXT("Hunting Dog");
	}
}

const TCHAR* PTDogRoleDesc(uint8 R)
{
	switch (R % 3)
	{
	case 1:  return TEXT("Patrols perimeter, warns of raids & cuts captive escape/revolt risk");
	case 2:  return TEXT("Stays by the hearth, boosts clan morale & warms spirits in winter");
	default: return TEXT("Follows hunters, boosts hunt yield & drives off wolves/boars");
	}
}

int32 UPTEcosystemSubsystem::CountBuildings(int32 Tribe, int32 BuildType) const
{
	int32 N = 0;
	for (const FPTSite& S : Sites)
		if (S.Tribe == Tribe && S.Type == BuildType && S.bDone) ++N;
	return N;
}

int32 UPTEcosystemSubsystem::GetDogCap(int32 Tribe) const
{
	return 2 + CountBuildings(Tribe, PTB_Kennel) * 2 + CountBuildings(Tribe, PTB_WolfKennel) * 3;
}

void UPTEcosystemSubsystem::CountDogsByRole(int32 Tribe, int32& OutHunt, int32& OutWatch, int32& OutHearth) const
{
	OutHunt = OutWatch = OutHearth = 0;
	for (const FPTDog& D : Dogs)
	{
		if (!D.bAlive || D.Tribe != Tribe) continue;
		if (D.Role == 1) ++OutWatch;
		else if (D.Role == 2) ++OutHearth;
		else ++OutHunt;
	}
}

void UPTEcosystemSubsystem::AdjustBond(int32 A, int32 B, float Delta, bool bAllowRomance)
{
	if (A == B || !Agents.IsValidIndex(A) || !Agents.IsValidIndex(B) || !Soc.IsValidIndex(A) || !Soc.IsValidIndex(B)) return;
	const bool bChildA = FamChild(A), bChildB = FamChild(B);
	// STRICT HARD RULE: Children ONLY ever have Kin or Mentor bonds, NEVER romantic/courtship/partner!
	const bool bCanRomance = bAllowRomance && !bChildA && !bChildB && (Agents[A].bFemale != Agents[B].bFemale) && !FamRelated(A, B);

	auto UpdateOne = [&](int32 Src, int32 Dst)
	{
		TArray<FPTBond>& List = Soc[Src].Bonds;
		FPTBond* Found = List.FindByPredicate([Dst](const FPTBond& X) { return X.Other == Dst; });
		if (!Found)
		{
			if (List.Num() >= 10) return;
			FPTBond NB; NB.Other = Dst; NB.Affinity = 0.f; NB.Type = EPTBondType::Acquaintance;
			List.Add(NB);
			Found = &List.Last();
		}
		Found->Affinity = FMath::Clamp(Found->Affinity + Delta, -100.f, 100.f);
		if (Found->Type == EPTBondType::Kin || Found->Type == EPTBondType::Mentor) return;
		if (bChildA || bChildB) { Found->Type = EPTBondType::Mentor; return; }

		if (Found->Affinity <= -65.f) Found->Type = EPTBondType::BloodFeud;
		else if (Found->Affinity <= -30.f) Found->Type = EPTBondType::Rival;
		else if (bCanRomance && Found->Affinity >= 75.f && (Agents[Src].Mate == INDEX_NONE || Agents[Src].Mate == Dst))
			Found->Type = EPTBondType::Partner;
		else if (bCanRomance && Found->Affinity >= 50.f && Agents[Src].Mate == INDEX_NONE && Agents[Dst].Mate == INDEX_NONE)
			Found->Type = EPTBondType::Courting;
		else if (Found->Affinity >= 70.f) Found->Type = EPTBondType::CloseAlly;
		else if (Found->Affinity >= 35.f) Found->Type = EPTBondType::Friend;
		else Found->Type = EPTBondType::Acquaintance;
	};
	UpdateOne(A, B);
	UpdateOne(B, A);

	// Promote Courting -> Partner into Mate link cleanly (strictly adults only)
	if (bCanRomance && Agents[A].Mate == INDEX_NONE && Agents[B].Mate == INDEX_NONE)
	{
		FPTBond* BA = Soc[A].Bonds.FindByPredicate([B](const FPTBond& X) { return X.Other == B; });
		if (BA && BA->Type == EPTBondType::Partner)
		{
			Agents[A].Mate = B; Agents[B].Mate = A;
			const int32 T = Agents[A].Tribe;
			if (TSoc.IsValidIndex(T))
				SocLogAt(T, FString::Printf(TEXT("%s and %s have bonded as partners by the clan hearth!"), *Soc[A].Name, *Soc[B].Name), Agents[A].Pos, A);
		}
	}
}

void UPTEcosystemSubsystem::AdvClanRelDaily()
{
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		TArray<int32> Adults;
		for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive || !Soc[i].bInit) continue;
			if (!FamChild(i)) Adults.Add(i);

			// Decay Grief/Mourning
			if (Soc[i].GriefDays > 0.f)
			{
				const float Ease = (TS.ActiveBuff == 6 ? 2.f : 1.f);
				Soc[i].GriefDays = FMath::Max(0.f, Soc[i].GriefDays - Ease);
				Soc[i].Morale = FMath::Max(15.f, Soc[i].Morale - 6.f);
			}

			// Sync Kin / Partner / Mentor bonds & check mourning if a bonded person died
			for (FPTBond& B : Soc[i].Bonds)
			{
				if (Agents.IsValidIndex(B.Other) && !Agents[B.Other].bAlive && Soc[i].GriefDays <= 0.f &&
					(B.Type == EPTBondType::Partner || B.Type == EPTBondType::Kin || B.Type == EPTBondType::CloseAlly))
				{
					Soc[i].GriefDays = 4.f;
					Soc[i].GriefFor = Soc.IsValidIndex(B.Other) ? Soc[B.Other].Name : TEXT("kin");
				}
			}

			// Ensure Partner bond mirrors Mate (adults only)
			if (!FamChild(i) && Agents.IsValidIndex(Agents[i].Mate) && Agents[Agents[i].Mate].bAlive && !FamChild(Agents[i].Mate))
			{
				const int32 M = Agents[i].Mate;
				FPTBond* MB = Soc[i].Bonds.FindByPredicate([M](const FPTBond& X) { return X.Other == M; });
				if (!MB) { FPTBond NB; NB.Other = M; NB.Affinity = 82.f; NB.Type = EPTBondType::Partner; Soc[i].Bonds.Add(NB); }
				else { MB->Type = EPTBondType::Partner; MB->Affinity = FMath::Max(MB->Affinity, 75.f); }
				Soc[i].Morale = FMath::Min(100.f, Soc[i].Morale + 4.f);
			}
		}

		// Organic campfire/work affinity drift among adults
		for (int32 k = 0; k < Adults.Num() && k < 10; ++k)
		{
			if (Adults.Num() < 2) break;
			const int32 A = Adults[Rng.RandRange(0, Adults.Num() - 1)];
			const int32 B = Adults[Rng.RandRange(0, Adults.Num() - 1)];
			if (A == B) continue;
			const bool bStress = (TS.Morale < 42.f || TS.CaptivePolicy == EPTCaptivePolicy::Harsh);
			const float Delta = bStress && Rng.FRand() < 0.35f ? Rng.FRandRange(-14.f, -5.f) : Rng.FRandRange(4.f, 12.f);
			AdjustBond(A, B, Delta, true);
		}

		// Elder & Skilled Adult Mentorship -> accelerates youth/apprentice skill XP
		for (int32 i : Adults)
		{
			if (FamElder(i) || GetSkillLevel(i, (int32)Soc[i].Job) >= 4)
			{
				for (const FPTBond& B : Soc[i].Bonds)
				{
					if (B.Type == EPTBondType::Mentor && Soc.IsValidIndex(B.Other))
					{
						const int32 J = FMath::Clamp((int32)Soc[B.Other].Job, 0, 11);
						Soc[B.Other].Skill[J] = FMath::Min(1.f, Soc[B.Other].Skill[J] + 0.025f);
					}
				}
			}
		}
	}
}

void UPTEcosystemSubsystem::AdvDogsDaily()
{
	if (!Res) return;
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;
		int32 NHunt = 0, NWatch = 0, NHearth = 0;
		CountDogsByRole(t, NHunt, NWatch, NHearth);
		const int32 TotalDogs = NHunt + NWatch + NHearth;
		TS.Dogs = TotalDogs;

		// Small food scrap upkeep
		if (TotalDogs > 0) Res->RemoveResource(Tr, EResourceType::Food, FMath::Max(1, TotalDogs / 2));

		// Role bonuses
		if (NHunt > 0) { Res->AddResource(Tr, EResourceType::Food, NHunt * 4); Res->AddResource(Tr, EResourceType::Hides, NHunt); }
		if (NWatch > 0)
		{
			TS.GuardCoverage = FMath::Min(100.f, TS.GuardCoverage + NWatch * 12.f);
			TS.RevoltRisk = FMath::Max(0.f, TS.RevoltRisk - NWatch * 10.f);
		}
		if (NHearth > 0)
		{
			TS.Morale = FMath::Min(100.f, TS.Morale + NHearth * 3.f);
			TS.Warmth = FMath::Min(100.f, TS.Warmth + NHearth * 4.f);
		}

		// Wolf Kennel passively tames a pup if under cap
		const int32 Kennels = CountBuildings(t, PTB_WolfKennel);
		if (Kennels > 0 && TotalDogs < GetDogCap(t) && Res->GetAmount(Tr, EResourceType::Food) >= 12 && Rng.FRand() < 0.25f)
		{
			FString Dummy;
			TameCampDog(t, (uint8)(TotalDogs % 3), Dummy);
		}
	}
}

void UPTEcosystemSubsystem::AdvBuildingsDaily()
{
	if (!Res) return;
	for (int32 t = 0; t < Tribes.Num() && t < TSoc.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;

		// 1. Wolf Kennel: +10% camp security
		const int32 WK = CountBuildings(t, PTB_WolfKennel);
		if (WK > 0) TS.GuardCoverage = FMath::Min(100.f, TS.GuardCoverage + WK * 10.f);

		// 2. Captive Stockade: +25% guard coverage, -30% revolt risk
		const int32 CS = CountBuildings(t, PTB_CaptiveStockade);
		if (CS > 0)
		{
			TS.GuardCoverage = FMath::Min(100.f, TS.GuardCoverage + CS * 25.f);
			TS.RevoltRisk = FMath::Max(0.f, TS.RevoltRisk - CS * 30.f);
		}

		// 3. Root Cellar: boosts food store cap to 600 (spoilage -70% active in PTOrders.cpp)
		const int32 RC = CountBuildings(t, PTB_RootCellar);
		if (RC > 0)
		{
			for (FPTStore& S : Stores)
				if (S.Tribe == t && !S.bGround && (S.Kind == 0 || S.Kind == 4)) S.Cap = FMath::Max(S.Cap, 600.f);
		}

		// 4. Tannery & Toolmaker: +40% cured hides/clothing, +2 tools/day, repairs tool durability faster
		const int32 TN = CountBuildings(t, PTB_Tannery);
		if (TN > 0)
		{
			TS.Clothing += TN * 3.f;
			TS.Tools += TN * 2.f;
			Res->AddResource(Tr, EResourceType::Hides, TN * 2);
			for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
				if (Agents[i].bAlive && Agents[i].Tribe == t && !FamChild(i))
					Soc[i].ToolDurability = FMath::Min(100.f, Soc[i].ToolDurability + 15.f);
		}

		// 5. Sacred Megalith: +2x Shaman devotion aura, -4 heresy/day
		const int32 MG = CountBuildings(t, PTB_Megalith);
		if (MG > 0)
		{
			TS.Devotion = FMath::Min(500.f, TS.Devotion + MG * 14.f);
			TS.Heresy = FMath::Max(0.f, TS.Heresy - MG * 4.f);
			TS.Faith = FMath::Min(100.f, TS.Faith + MG * 3.f);
		}

		// 6. Lookout Watchtower: +18% guard coverage (+15% defender combat active in CombatBonus)
		const int32 WT = CountBuildings(t, PTB_Watchtower);
		const int32 FC = CountBuildings(t, PTB_FishingCamp);
		if (FC > 0 && Res)
		{
			int32 Fishers = 0;
			for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
				if (Agents[i].bAlive && Agents[i].Tribe == t && !Agents[i].bCaptive && Soc[i].bInit && (Soc[i].Job == EPTJob::Gatherer || Soc[i].Job == EPTJob::Hunter)) ++Fishers;
			const int32 FishFood = FC * 6 + FMath::Min(Fishers, FC * 2) * 2;
			Res->AddResource(Tr, EResourceType::Food, FishFood);
			Res->AddResource(Tr, EResourceType::Bone, FC);
		}
		if (WT > 0) TS.GuardCoverage = FMath::Min(100.f, TS.GuardCoverage + WT * 18.f);
		// 7. Neolithic Grain Plot, Livestock Pen, Pottery Kiln & Ochre Rock Art daily yields
		const float HarvMul = 1.f + AncestralHarvestBonus(t);
		const int32 GP = CountBuildings(t, PTB_GrainPlot);
		if (GP > 0 && Res) { const int32 Se = Time ? (int32)Time->GetSeason() : 1; const int32 PerPlot = (Se == 3) ? 0 : (Se == 2 ? 18 : 10); if (PerPlot > 0) Res->AddResource(Tr, EResourceType::Food, FMath::RoundToInt(GP * PerPlot * HarvMul)); }
		const int32 LP = CountBuildings(t, PTB_LivestockPen);
		if (LP > 0 && Res) { Res->AddResource(Tr, EResourceType::Food, FMath::RoundToInt(LP * 8.f * HarvMul)); Res->AddResource(Tr, EResourceType::Hides, LP * 3); }
		const int32 PK = CountBuildings(t, PTB_PotteryKiln);
		if (PK > 0 && Res) { Res->AddResource(Tr, EResourceType::Food, PK * 4); for (FPTStore& S : Stores) if (S.Tribe == t && !S.bGround && S.Kind == 0) { S.Preserved = FMath::Min(S.Amount, S.Preserved + PK * 4.f); break; } }
		const int32 RA = CountBuildings(t, PTB_RockArt);
		if (RA > 0) { TS.Faith = FMath::Min(100.f, TS.Faith + RA * 4.f); TS.Knowledge += RA * 4.f; TS.Devotion = FMath::Min(500.f, TS.Devotion + RA * 6.f); }
		if (TS.ActiveAncestralBoon == 1) { TS.Warmth = FMath::Min(100.f, TS.Warmth + 8.f); TS.WarmBonus = FMath::Max(TS.WarmBonus, 12.f); }
		if (TS.FestivalDaysLeft > 0.f) TS.FestivalDaysLeft = FMath::Max(0.f, TS.FestivalDaysLeft - 1.f);
	}
}

bool UPTEcosystemSubsystem::MediateDisputes(int32 Tribe, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	int32 Resolved = 0;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != Tribe || !Soc[i].bInit) continue;
		for (FPTBond& B : Soc[i].Bonds)
		{
			if (B.Type == EPTBondType::Rival || B.Type == EPTBondType::BloodFeud || B.Affinity < -20.f)
			{
				B.Affinity = FMath::Min(25.f, B.Affinity + 45.f);
				B.Type = EPTBondType::Acquaintance;
				++Resolved;
			}
		}
	}
	TSoc[Tribe].Morale = FMath::Min(100.f, TSoc[Tribe].Morale + 8.f);
	Out = Resolved > 0
		? FString::Printf(TEXT("Elders mediated %d clan disputes! (+8 Tribe Morale)"), FMath::Max(1, Resolved / 2))
		: TEXT("The clan is at peace — no active disputes to mediate.");
	SocLogAt(Tribe, Out, Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector);
	return Resolved > 0;
}

bool UPTEcosystemSubsystem::ArrangeClanFeast(int32 Tribe, FString& Out)
{
	if (!Res || !Tribes.IsValidIndex(Tribe) || !TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	const ETribe Tr = Tribes[Tribe].Tribe;
	if (Res->GetAmount(Tr, EResourceType::Food) < 15) { Out = TEXT("Clan Feast requires 15 Food."); return false; }
	Res->RemoveResource(Tr, EResourceType::Food, 15);
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != Tribe || Agents[i].bCaptive || !Soc[i].bInit) continue;
		Soc[i].GriefDays = FMath::Max(0.f, Soc[i].GriefDays - 2.f);
		Soc[i].Morale = FMath::Min(100.f, Soc[i].Morale + 10.f);
		for (FPTBond& B : Soc[i].Bonds) B.Affinity = FMath::Clamp(B.Affinity + 12.f, -100.f, 100.f);
	}
	TSoc[Tribe].Morale = FMath::Min(100.f, TSoc[Tribe].Morale + 10.f);
	Out = TEXT("Clan Feast held around the fire! (+12 Affinity across all bonds, grief eased, +10 Morale)");
	SocLogAt(Tribe, Out, Tribes[Tribe].Village); { extern void PTTrackAudio(const TCHAR* Key); if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.85f); PTTrackAudio(TEXT("drum")); }
	return true;
}

bool UPTEcosystemSubsystem::TameCampDog(int32 Tribe, uint8 Role, FString& Out)
{
	if (!Res || !Tribes.IsValidIndex(Tribe) || !TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	const int32 Cap = GetDogCap(Tribe);
	int32 H = 0, W = 0, C = 0; CountDogsByRole(Tribe, H, W, C);
	if (H + W + C >= Cap)
	{
		Out = FString::Printf(TEXT("Dog pack full (%d/%d). Build a Wolf Kennel (+3 cap)."), H + W + C, Cap);
		return false;
	}
	const ETribe Tr = Tribes[Tribe].Tribe;
	if (Res->GetAmount(Tr, EResourceType::Food) < 10) { Out = TEXT("Taming a dog requires 10 Food."); return false; }
	Res->RemoveResource(Tr, EResourceType::Food, 10);
	if (Res->GetAmount(Tr, EResourceType::Bone) >= 3) Res->RemoveResource(Tr, EResourceType::Bone, 3);

	FPTDog G;
	G.Tribe = Tribe;
	G.Age = 12.f;
	G.Role = Role % 3;
	G.Loyalty = 88.f;
	G.Health = 100.f;
	G.bAlive = true;
	const float Ang = Dogs.Num() * 1.35f;
	G.Pos = Tribes[Tribe].Village + FVector(FMath::Cos(Ang) * 320.f, FMath::Sin(Ang) * 320.f, 0.f);
	G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y);
	G.Target = G.Pos;
	const int32 Idx = Dogs.Add(G);
	extern TMap<int32, FString> GPTDogNames;
	static const TCHAR* PackNames[10] = { TEXT("Fang"), TEXT("Ash"), TEXT("Bark"), TEXT("Thorn"), TEXT("Lupin"), TEXT("Bracken"), TEXT("Flint"), TEXT("Ember"), TEXT("Shadow"), TEXT("Bramble") };
	GPTDogNames.Add(Idx, PackNames[Idx % 10]);
	TSoc[Tribe].Dogs = H + W + C + 1;
	Out = FString::Printf(TEXT("Tamed %s as a %s! (%d/%d pack)"), PackNames[Idx % 10], PTDogRoleName(G.Role), H + W + C + 1, Cap);
	SocLogAt(Tribe, Out, G.Pos); { extern void PTTrackAudio(const TCHAR* Key); if (USoundBase* Bk = S2Snd(TEXT("SW_PT_DogBark"))) UGameplayStatics::PlaySoundAtLocation(GetWorld(), Bk, G.Pos, 0.88f, 1.f, 0.f, Atten); PTTrackAudio(TEXT("dog")); }
	return true;
}

bool UPTEcosystemSubsystem::CycleDogRole(int32 DogIdx, FString& Out)
{
	if (!Dogs.IsValidIndex(DogIdx) || !Dogs[DogIdx].bAlive) { Out = TEXT("No dog selected."); return false; }
	Dogs[DogIdx].Role = (Dogs[DogIdx].Role + 1) % 3;
	Out = FString::Printf(TEXT("Dog reassigned to %s (%s)."), PTDogRoleName(Dogs[DogIdx].Role), PTDogRoleDesc(Dogs[DogIdx].Role));
	return true;
}

void UPTEcosystemSubsystem::TestSetupClanRelations(int32 Tribe)
{
	AdvInit();
	if (!Tribes.IsValidIndex(Tribe)) return;
	TArray<int32> Men, Women, Kids;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != Tribe || Agents[i].bCaptive || !Soc[i].bInit) continue;
		if (FamChild(i)) Kids.Add(i);
		else if (Agents[i].bFemale) Women.Add(i);
		else Men.Add(i);
	}
	if (Men.Num() >= 2 && Women.Num() >= 2)
	{
		const int32 M0 = Men[0], W0 = Women[0], M1 = Men[1], W1 = Women[1];
		Soc[M0].Bonds.Reset();
		// Partner, Courting, CloseAlly, Friend, Rival, Mentor/Kin
		FPTBond B1; B1.Other = W0; B1.Affinity = 88.f; B1.Type = EPTBondType::Partner; Soc[M0].Bonds.Add(B1);
		Agents[M0].Mate = W0; Agents[W0].Mate = M0;
		FPTBond B2; B2.Other = M1; B2.Affinity = 74.f; B2.Type = EPTBondType::CloseAlly; Soc[M0].Bonds.Add(B2);
		FPTBond B3; B3.Other = W1; B3.Affinity = 56.f; B3.Type = EPTBondType::Friend; Soc[M0].Bonds.Add(B3);
		if (Men.Num() >= 3) { FPTBond B4; B4.Other = Men[2]; B4.Affinity = -48.f; B4.Type = EPTBondType::Rival; Soc[M0].Bonds.Add(B4); }
		if (Women.Num() >= 3) { FPTBond B5; B5.Other = Women[2]; B5.Affinity = 62.f; B5.Type = EPTBondType::Kin; Soc[M0].Bonds.Add(B5); }
		if (Kids.Num() >= 1) { FPTBond B6; B6.Other = Kids[0]; B6.Affinity = 70.f; B6.Type = EPTBondType::Mentor; Soc[M0].Bonds.Add(B6); }
		// Also seed a Courting pair on M1 & W1
		Agents[M1].Mate = INDEX_NONE; Agents[W1].Mate = INDEX_NONE;
		FPTBond C1; C1.Other = W1; C1.Affinity = 58.f; C1.Type = EPTBondType::Courting; Soc[M1].Bonds.Add(C1);
		Selected = M0;
	}
	UE_LOG(LogTemp, Log, TEXT("[PTAdv] TestSetupClanRelations tribe=%d men=%d women=%d kids=%d"), Tribe, Men.Num(), Women.Num(), Kids.Num());
}

void UPTEcosystemSubsystem::TestSetupDogs(int32 Tribe, int32 Count)
{
	AdvInit();
	if (!Tribes.IsValidIndex(Tribe)) return;
	const FVector V = Tribes[Tribe].Village;
	extern TMap<int32, FString> GPTDogNames;
	static const TCHAR* PackNames[10] = { TEXT("Fang"), TEXT("Ash"), TEXT("Bark"), TEXT("Thorn"), TEXT("Lupin"), TEXT("Bracken"), TEXT("Flint"), TEXT("Ember"), TEXT("Shadow"), TEXT("Bramble") };
	for (int32 k = 0; k < Count; ++k)
	{
		FPTDog G;
		G.Tribe = Tribe;
		G.Age = 14.f;
		G.Role = (uint8)(k % 3);
		G.Loyalty = 86.f + (k % 3) * 4.f;
		G.Health = 100.f;
		G.bAlive = true;
		const float Ang = k * (2.f * PI / FMath::Max(1, Count));
		const float Rad = (G.Role == 2) ? 260.f : (G.Role == 1) ? 520.f : 380.f;
		G.Pos = V + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		G.Pos.Z = GroundZ(G.Pos.X, G.Pos.Y);
		G.Target = G.Pos;
		const int32 Idx = Dogs.Add(G);
		GPTDogNames.Add(Idx, PackNames[Idx % 10]);
	}
	AdvDogsDaily();
	UE_LOG(LogTemp, Log, TEXT("[PTAdv] TestSetupDogs tribe=%d added=%d total=%d"), Tribe, Count, Dogs.Num());
}

void UPTEcosystemSubsystem::TestSetupBuildings(int32 Tribe)
{
	AdvInit();
	if (!Tribes.IsValidIndex(Tribe)) return;
	const FVector V = Tribes[Tribe].Village;
	static const int32 NewTypes[6] = { PTB_WolfKennel, PTB_CaptiveStockade, PTB_RootCellar, PTB_Tannery, PTB_Megalith, PTB_Watchtower };
	for (int32 k = 0; k < 6; ++k)
	{
		const float Ang = FMath::DegreesToRadians(-65.f + k * 28.f);
		const float Rad = 950.f + (k % 2) * 260.f;
		FVector P = V + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		P.Z = GroundZ(P.X, P.Y);
		FPTSite S;
		S.Tribe = Tribe;
		S.Type = NewTypes[k];
		S.Pos = P;
		S.Yaw = FMath::RadiansToDegrees(Ang) + 180.f;
		S.Progress = 1.f;
		S.bDone = true;
		S.Condition = 100.f;
		Sites.Add(S);
	}
	S2RebuildSites();
	AdvBuildingsDaily(); AdvHerdDaily();
	UE_LOG(LogTemp, Log, TEXT("[PTAdv] TestSetupBuildings tribe=%d placed 6 new composite buildings"), Tribe);
}

static FAutoConsoleCommandWithWorldAndArgs GPTTestClanCmd(
	TEXT("pt.testclan"),
	TEXT("pt.testclan [tribe=UITribe]: seed adult clan relationships (Partner, Courting, CloseAlly, Friend, Rival, Mentor, Kin)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->TestSetupClanRelations(A.Num() > 0 ? FCString::Atoi(*A[0]) : E->UITribe);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTTestDogsCmd(
	TEXT("pt.testdogs"),
	TEXT("pt.testdogs [tribe=UITribe] [count=5]: spawn visible 3D camp dogs with roles (Hunting, Watchdog, Hearth)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->TestSetupDogs(A.Num() > 0 ? FCString::Atoi(*A[0]) : E->UITribe, A.Num() > 1 ? FCString::Atoi(*A[1]) : 5);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTTestBuildingsCmd(
	TEXT("pt.testbuildings"),
	TEXT("pt.testbuildings [tribe=UITribe]: place & finish all 6 new composite Stone Age buildings in camp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->TestSetupBuildings(A.Num() > 0 ? FCString::Atoi(*A[0]) : E->UITribe);
	}));


static FAutoConsoleCommandWithWorldAndArgs GPTRenamePersonCmd(
	TEXT("pt.rename.person"),
	TEXT("pt.rename.person <agentIdx|-1 selected> <new name>: rename a villager"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			if (A.Num() < 2) return;
			int32 Idx = FCString::Atoi(*A[0]);
			if (Idx < 0) Idx = E->Selected;
			if (!E->Soc.IsValidIndex(Idx)) return;
			FString Nm;
			for (int32 k = 1; k < A.Num(); ++k) { if (k > 1) Nm += TEXT(" "); Nm += A[k]; }
			Nm = Nm.TrimStartAndEnd();
			if (!Nm.IsEmpty())
			{
				E->Soc[Idx].Name = Nm;
				UE_LOG(LogTemp, Log, TEXT("[PTRename] agent %d renamed to %s"), Idx, *Nm);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTRenameClanCmd(
	TEXT("pt.rename.clan"),
	TEXT("pt.rename.clan <new clan name>: rename the player's clan"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			if (A.Num() < 1 || !E->TSoc.IsValidIndex(E->UITribe)) return;
			FString Nm;
			for (int32 k = 0; k < A.Num(); ++k) { if (k > 0) Nm += TEXT(" "); Nm += A[k]; }
			Nm = Nm.TrimStartAndEnd();
			if (!Nm.IsEmpty())
			{
				E->TSoc[E->UITribe].CustomClanName = Nm;
				UE_LOG(LogTemp, Log, TEXT("[PTRename] tribe %d clan renamed to %s"), E->UITribe, *Nm);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTSelSiteCmd(
	TEXT("pt.ui.selsite"),
	TEXT("pt.ui.selsite <siteIdx|-1>: select a building site to open the Building Info Panel"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 Idx = A.Num() > 0 ? FCString::Atoi(*A[0]) : (E->Sites.Num() > 0 ? E->Sites.Num() - 1 : INDEX_NONE);
			E->SelSite = E->Sites.IsValidIndex(Idx) ? Idx : INDEX_NONE;
			E->Selected = INDEX_NONE; E->SelSet.Reset();
		}
	}));


static FAutoConsoleCommandWithWorldAndArgs GPTAudioFeastDogCmd(
	TEXT("pt.audio.feastdog"),
	TEXT("pt.audio.feastdog [tribe=0]: trigger ArrangeClanFeast (drum) and TameCampDog (bark) for live verification"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPTEcosystemSubsystem* E = World ? World->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 T = Args.Num() ? FCString::Atoi(*Args[0]) : E->UITribe;
			FString Out1, Out2;
			E->ArrangeClanFeast(T, Out1);
			E->TameCampDog(T, 0, Out2);
			UE_LOG(LogTemp, Log, TEXT("[PTAudio] feastdog tribe=%d | %s | %s"), T, *Out1, *Out2);
		}
	}));

// ============================================================================
// RIVERS (RAFTING & FISHING), SEASONAL MEGAFAUNA MIGRATION, BIG HUNT & NOMADIC MIGRATION
// ============================================================================
struct FPTHerdState
{
	bool bActive = false;
	int32 SpeciesIdx = INDEX_NONE;
	int32 LastSeason = -1;
	TArray<int32> MemberIds;
	TArray<FVector> Route;
	int32 RouteIdx = 0;
};
static FPTHerdState GPTHerd;

struct FPTNomadState
{
	bool bMigrating = false;
	FVector Dest = FVector::ZeroVector;
	float Elapsed = 0.f;
	int32 PackedHuts = 2;
};
static FPTNomadState GPTNomad[4];
static float GPTRaftPhase = 0.f;

void UPTEcosystemSubsystem::AdvRiverHerdTick(float Dt)
{
	if (!GetWorld() || !Visuals) return;
	GPTRaftPhase += Dt;

	// 1. Floating 3D wooden lashed-log River Rafts gliding along RiverPts
	if (RiverPts.Num() >= 4)
	{
		if (!RaftLogISM)
		{
			if (UStaticMesh* LogM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SitLog.SM_PTI_SitLog"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				RaftLogISM = NewObject<UInstancedStaticMeshComponent>(Visuals);
				RaftLogISM->SetupAttachment(Visuals->GetRootComponent());
				RaftLogISM->SetStaticMesh(LogM);
				RaftLogISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				RaftLogISM->SetMobility(EComponentMobility::Movable);
				RaftLogISM->RegisterComponent();
			}
		}
		if (!RaftBundleISM)
		{
			if (UStaticMesh* BagM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				RaftBundleISM = NewObject<UInstancedStaticMeshComponent>(Visuals);
				RaftBundleISM->SetupAttachment(Visuals->GetRootComponent());
				RaftBundleISM->SetStaticMesh(BagM);
				RaftBundleISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				RaftBundleISM->SetMobility(EComponentMobility::Movable);
				RaftBundleISM->RegisterComponent();
			}
		}
		if (RaftLogISM)
		{
				TArray<FTransform> RaftLogX, RaftBundleX; // Milestone Y: build transforms once, push in one batch (was ClearInstances + ~48 single AddInstance calls every frame)
				RaftLogX.Reserve(42); RaftBundleX.Reserve(6);
			const int32 N = RiverPts.Num();
			// Place 6 rafts evenly along the river, with 2 biased near the player's village crossing
			int32 NearIdx = 0;
			if (Tribes.IsValidIndex(UITribe)) NearestRiver(Tribes[UITribe].Village, nullptr, &NearIdx);
			for (int32 r = 0; r < 6; ++r)
			{
				const float BaseIdx = (r < 2) ? (float)((NearIdx + (r == 0 ? 0 : 2)) % N) : (float)((r * N) / 6);
				const float SpeedPts = 0.08f + (r % 3) * 0.025f;
				float FIdx = FMath::Fmod(BaseIdx + GPTRaftPhase * SpeedPts, (float)(N - 1));
				if (FIdx < 0.f) FIdx += (float)(N - 1);
				const int32 i0 = FMath::Clamp(FMath::FloorToInt(FIdx), 0, N - 2);
				const float Frac = FIdx - (float)i0;
				FVector Pos = FMath::Lerp(RiverPts[i0], RiverPts[i0 + 1], Frac);
				FVector Dir = (RiverPts[i0 + 1] - RiverPts[i0]).GetSafeNormal2D();
				if (Dir.IsNearlyZero()) Dir = FVector(1.f, 0.f, 0.f);
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
				const float Bob = FMath::Sin(GPTRaftPhase * 1.8f + r * 1.3f) * 2.5f;
				Pos.Z += 6.f + Bob;
				const FRotator Rot(0.f, Yaw, 0.f);
				const FVector Right(-Dir.Y, Dir.X, 0.f);
				// 5 tightly lashed parallel timber logs
				for (int32 lg = -2; lg <= 2; ++lg)
				{
					const FVector LP = Pos + Right * (lg * 20.f);
					RaftLogX.Add(FTransform(Rot, LP, FVector(1.35f, 0.46f, 0.40f)));
				}
				// 2 lashed crossbeams sitting flush on deck
				const FRotator CrossRot(0.f, Yaw + 90.f, 0.f);
				RaftLogX.Add(FTransform(CrossRot, Pos + Dir * 42.f + FVector(0, 0, 10.f), FVector(0.68f, 0.30f, 0.28f)));
				RaftLogX.Add(FTransform(CrossRot, Pos - Dir * 42.f + FVector(0, 0, 10.f), FVector(0.68f, 0.30f, 0.28f)));
				// Hide supply bundle on raft deck
				if (RaftBundleISM)
					RaftBundleX.Add(FTransform(Rot, Pos - Dir * 18.f + FVector(0, 0, 22.f), FVector(0.85f, 0.85f, 0.72f)));
			}
				auto PTSyncISM = [](UInstancedStaticMeshComponent* C, const TArray<FTransform>& T)
				{
					if (!C) return;
					if (C->GetInstanceCount() != T.Num()) { C->ClearInstances(); if (T.Num()) C->AddInstances(T, false, true); }
					else if (T.Num()) C->BatchUpdateInstancesTransforms(0, T, true, true, true);
				};
				PTSyncISM(RaftLogISM, RaftLogX); PTSyncISM(RaftBundleISM, RaftBundleX);
		}
	}

	// 2. Steer migrating megafauna herd cohesively along seasonal waypoints
	if (GPTHerd.bActive && GPTHerd.Route.Num() > 0)
	{
		const FVector WP = GPTHerd.Route[GPTHerd.RouteIdx % GPTHerd.Route.Num()];
		int32 AliveCnt = 0, NearWP = 0;
		for (int32 Id : GPTHerd.MemberIds)
		{
			if (!Agents.IsValidIndex(Id) || !Agents[Id].bAlive) continue;
			++AliveCnt;
			FPTAgent& A = Agents[Id];
			if (A.State != EPTCreatureState::Attack && A.State != EPTCreatureState::Flee)
			{
				const float Ang = (Id % 9) * 0.7f;
				A.Target = WP + FVector(FMath::Cos(Ang) * 260.f, FMath::Sin(Ang) * 260.f, 0.f);
				A.Target.Z = GroundZ(A.Target.X, A.Target.Y);
				if (FVector::Dist2D(A.Pos, WP) < 520.f) ++NearWP;
			}
		}
		if (AliveCnt == 0) GPTHerd.bActive = false;
		else if (NearWP >= FMath::Max(1, AliveCnt / 2)) GPTHerd.RouteIdx = (GPTHerd.RouteIdx + 1) % GPTHerd.Route.Num();
	}

	// 3. Nomadic migration caravan: show carried hide packs on migrating adults & unpack on arrival
	bool bAnyNomad = false;
	for (int32 t = 0; t < 4; ++t) if (GPTNomad[t].bMigrating) bAnyNomad = true;
	if (bAnyNomad)
	{
		if (!NomadPackISM)
		{
			if (UStaticMesh* BagM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				NomadPackISM = NewObject<UInstancedStaticMeshComponent>(Visuals);
				NomadPackISM->SetupAttachment(Visuals->GetRootComponent());
				NomadPackISM->SetStaticMesh(BagM);
				NomadPackISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				NomadPackISM->SetMobility(EComponentMobility::Movable);
				NomadPackISM->RegisterComponent();
			}
		}
		if (NomadPackISM) NomadPackISM->ClearInstances();
		for (int32 t = 0; t < 4 && Tribes.IsValidIndex(t); ++t)
		{
			if (!GPTNomad[t].bMigrating) continue;
			GPTNomad[t].Elapsed += Dt;
			int32 Total = 0, Arrived = 0;
			for (int32 i = 0; i < Agents.Num(); ++i)
			{
				FPTAgent& A = Agents[i];
				if (!A.bAlive || A.Species != HumanSpecies || A.Tribe != t) continue;
				++Total;
				const float Ang = (i % 12) * 0.52f;
				const FVector Goal = GPTNomad[t].Dest + FVector(FMath::Cos(Ang) * 240.f, FMath::Sin(Ang) * 240.f, 0.f);
				A.Target = Goal;
				A.Target.Z = GroundZ(Goal.X, Goal.Y);
				if (FVector::Dist2D(A.Pos, GPTNomad[t].Dest) < 650.f) ++Arrived;
				// Visible carried bundle on marching adults
				if (NomadPackISM && !FamChild(i))
				{
					const FVector Back(-FMath::Cos(FMath::DegreesToRadians(A.Yaw)), -FMath::Sin(FMath::DegreesToRadians(A.Yaw)), 0.f);
					const FVector BP = A.Pos + Back * 26.f + FVector(0, 0, 108.f);
					NomadPackISM->AddInstance(FTransform(FRotator(0.f, A.Yaw, 0.f), BP, FVector(0.55f, 0.55f, 0.55f)), true);
				}
			}
			for (FPTDog& Dg : Dogs) if (Dg.bAlive && Dg.Tribe == t) { Dg.Target = GPTNomad[t].Dest + FVector(180.f, -140.f, 0.f); Dg.Target.Z = GroundZ(Dg.Target.X, Dg.Target.Y); }
			if (GPTNomad[t].Elapsed > 18.f || (Total > 0 && Arrived >= FMath::Max(1, Total / 2)))
			{
				GPTNomad[t].bMigrating = false;
				Tribes[t].Village = GPTNomad[t].Dest;
				// Unpack & re-establish hearth + shelters at the new site
				auto AddUnpacked = [&](int32 Type, FVector Off)
				{
					FPTSite S; S.Tribe = t; S.Type = Type; S.Pos = GPTNomad[t].Dest + Off; S.Pos.Z = GroundZ(S.Pos.X, S.Pos.Y);
					S.Yaw = FMath::Atan2(-Off.Y, -Off.X) * 180.f / PI; S.bDone = true; S.Condition = 100.f;
					Sites.Add(S);
				};
				AddUnpacked(PTB_FirePit, FVector(0.f, 0.f, 0.f));
				AddUnpacked(PTB_Hut, FVector(460.f, -240.f, 0.f));
				AddUnpacked(PTB_Hut, FVector(-440.f, 260.f, 0.f));
				if (GPTNomad[t].PackedHuts >= 3) AddUnpacked(PTB_DryRack, FVector(320.f, 340.f, 0.f));
				bHutsDirty = true; S2RebuildSites(); RebuildObstacles(); AdvDogsDaily(); AdvBuildingsDaily();
				SocLogAt(t, TEXT("The tribe unpacked camp and established a new hearth by the valley!"), GPTNomad[t].Dest);
				{ extern void PTTrackAudio(const TCHAR* Key); if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.85f); PTTrackAudio(TEXT("drum")); }
				if (NomadPackISM) NomadPackISM->ClearInstances();
			}
		}
	}
	else if (NomadPackISM && NomadPackISM->GetInstanceCount() > 0)
	{
		NomadPackISM->ClearInstances();
	}
}

void UPTEcosystemSubsystem::AdvHerdDaily()
{
	if (!Time || !Tribes.IsValidIndex(UITribe)) return;
	const int32 Season = (int32)Time->GetSeason();
	if (GPTHerd.LastSeason != Season)
	{
		GPTHerd.LastSeason = Season;
		TriggerHerdMigration(UITribe, false);
	}
}

void UPTEcosystemSubsystem::TriggerHerdMigration(int32 Tribe, bool bFrameCamera)
{
	if (!Tribes.IsValidIndex(Tribe)) return;
	const int32 MamS = SpeciesIndex(TEXT("Mammoth"));
	const int32 AurS = SpeciesIndex(TEXT("Aurochs"));
	const int32 DeerS = SpeciesIndex(TEXT("Deer"));
	const int32 PickS = (MamS != INDEX_NONE) ? MamS : (AurS != INDEX_NONE ? AurS : DeerS);
	if (PickS == INDEX_NONE) return;

	const FVector V = Tribes[Tribe].Village;
	FVector Riv = RiverPts.Num() ? NearestRiver(V) : (V + FVector(1600.f, 600.f, 0.f));
	FVector Dir = (Riv - V).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) Dir = FVector(1.f, 0.f, 0.f);
	const FVector Side(-Dir.Y, Dir.X, 0.f);
	const int32 Season = Time ? (int32)Time->GetSeason() : 1; // 0 Spring, 1 Summer, 2 Autumn, 3 Winter
	const bool bLushSeason = (Season == 0 || Season == 1);

	FVector Start = bLushSeason ? (V + Dir * 1350.f + Side * 500.f) : (V - Dir * 1500.f + Side * 700.f);
	Start.Z = GroundZ(Start.X, Start.Y);
	FVector Mid = bLushSeason ? (V + Dir * 1450.f - Side * 550.f) : (V - Dir * 1650.f - Side * 650.f);
	Mid.Z = GroundZ(Mid.X, Mid.Y);
	FVector End = Start + Side * 1100.f;
	End.Z = GroundZ(End.X, End.Y);

	GPTHerd.SpeciesIdx = PickS;
	GPTHerd.Route = { Mid, End, Start };
	GPTHerd.RouteIdx = 0;
	GPTHerd.MemberIds.Reset();

	// Gather existing alive members of PickS (and AurS) or spawn a fresh cohesive herd of 7 megafauna
	for (int32 i = 0; i < Agents.Num() && GPTHerd.MemberIds.Num() < 7; ++i)
	{
		if (Agents[i].bAlive && (Agents[i].Species == PickS || (AurS != INDEX_NONE && Agents[i].Species == AurS)))
		{
			const float Ang = GPTHerd.MemberIds.Num() * 0.9f;
			const float Rad = 180.f + (GPTHerd.MemberIds.Num() % 3) * 140.f;
			Agents[i].Pos = Start + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
			Agents[i].Pos.Z = GroundZ(Agents[i].Pos.X, Agents[i].Pos.Y);
			Agents[i].Target = Mid;
			Agents[i].State = EPTCreatureState::Wander;
			Agents[i].bNear = true;
			GPTHerd.MemberIds.Add(i);
		}
	}
	GPTHerd.bActive = GPTHerd.MemberIds.Num() > 0;
	const TCHAR* SpName = (PickS == MamS) ? TEXT("Mammoths") : (PickS == AurS ? TEXT("Aurochs") : TEXT("Deer"));
	const TCHAR* ZoneName = bLushSeason ? TEXT("river meadows") : TEXT("sheltered ridges");
	const FString Msg = FString::Printf(TEXT("Seasonal Migration: A herd of %d %s enters the %s!"), GPTHerd.MemberIds.Num(), SpName, ZoneName);
	SocLogAt(Tribe, Msg, Start);
	UE_LOG(LogTemp, Log, TEXT("[PTHerd] %s at %s"), *Msg, *Start.ToCompactString());

	if (bFrameCamera && GetWorld())
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (APawn* Pn = PC->GetPawn())
			{
				Pn->SetActorLocation(Start);
				if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->SetActorRotation(FRotator(0.f, 35.f, 0.f)); CP->SetZoom(1950.f, true); }
			}
	}
}

bool UPTEcosystemSubsystem::CallBigHunt(int32 Tribe, FString& Out)
{
	if (!Tribes.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	if (!GPTHerd.bActive || GPTHerd.MemberIds.Num() == 0) TriggerHerdMigration(Tribe, false);

	int32 TargetId = INDEX_NONE;
	for (int32 Id : GPTHerd.MemberIds) if (Agents.IsValidIndex(Id) && Agents[Id].bAlive) { TargetId = Id; break; }
	if (TargetId == INDEX_NONE) { Out = TEXT("No migrating megafauna herd in the valley."); return false; }
	const FVector PreyPos = Agents[TargetId].Pos;

	// STRICT ADULTS ONLY: never dispatch children (!FamChild)
	int32 HuntersSent = 0, DogsSent = 0, ChildViolations = 0;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num() && HuntersSent < 6; ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HumanSpecies || A.Tribe != Tribe || A.bCaptive) continue;
		if (FamChild(i)) continue; // Hard rule: adults only!
		if (Soc[i].Job == EPTJob::Hunter || Soc[i].Job == EPTJob::Guard || HuntersSent < 3)
		{
			if (FamChild(i)) { ++ChildViolations; continue; }
			const float Ang = HuntersSent * 1.05f;
			A.Pos = PreyPos + FVector(FMath::Cos(Ang) * 320.f, FMath::Sin(Ang) * 320.f, 0.f);
			A.Pos.Z = GroundZ(A.Pos.X, A.Pos.Y);
			A.Target = PreyPos;
			A.State = EPTCreatureState::Attack;
			
			A.bNear = true;
			++HuntersSent;
		}
	}
	for (FPTDog& Dg : Dogs)
	{
		if (Dg.bAlive && Dg.Tribe == Tribe && Dg.Role == 0)
		{
			const float Ang = DogsSent * 1.4f + 0.5f;
			Dg.Pos = PreyPos + FVector(FMath::Cos(Ang) * 260.f, FMath::Sin(Ang) * 260.f, 0.f);
			Dg.Pos.Z = GroundZ(Dg.Pos.X, Dg.Pos.Y);
			Dg.Target = PreyPos;
			++DogsSent;
		}
	}
	if (HuntersSent == 0) { Out = TEXT("No adult hunters available."); return false; }

	// Award big hunt haul & play drum + dog bark + combat hit audio
	const float SmMul = 1.f + StarMetalCombatBonus(Tribe);
	if (Res)
	{
		const ETribe Tr = Tribes[Tribe].Tribe;
		Res->AddResource(Tr, EResourceType::Food, FMath::RoundToInt(45.f * SmMul));
		Res->AddResource(Tr, EResourceType::Hides, FMath::RoundToInt(12.f * SmMul));
		Res->AddResource(Tr, EResourceType::Bone, FMath::RoundToInt(10.f * SmMul));
	}
	{
		extern void PTTrackAudio(const TCHAR* Key);
		if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.85f);
		PTTrackAudio(TEXT("drum"));
		if (DogsSent > 0) { S2Sound(TEXT("SW_PT_DogBark"), PreyPos, 0.85f); PTTrackAudio(TEXT("dog")); }
		S2Sound(TEXT("SW_PT_CombatHit"), PreyPos, 0.90f); PTTrackAudio(TEXT("combat"));
	}
	Out = FString::Printf(TEXT("Big Hunt launched! %d adult hunters & %d hunting dogs engaged the herd (+45 Food, +12 Hides, +10 Bone)."), HuntersSent, DogsSent);
	SocLogAt(Tribe, Out, PreyPos);
	UE_LOG(LogTemp, Log, TEXT("[PTBigHunt] tribe=%d hunters=%d dogs=%d target=%d childViolations=%d"), Tribe, HuntersSent, DogsSent, TargetId, ChildViolations);
	return true;
}

bool UPTEcosystemSubsystem::StartCampMigration(int32 Tribe, const FVector& DestPos, FString& Out, bool bInstantUnpack)
{
	if (!Tribes.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	FVector Dest = DestPos;
	Dest.Z = GroundZ(Dest.X, Dest.Y);
	if (RiverPts.Num())
	{
		const FVector NR = NearestRiver(Dest);
		if (Dest.Z < NR.Z + 35.f)
		{
			FVector Away = (Dest - NR).GetSafeNormal2D();
			if (Away.IsNearlyZero()) Away = FVector(0.f, 1.f, 0.f);
			for (float d = 900.f; d <= 5200.f; d += 180.f)
			{
				const FVector Cand = NR + Away * d;
				const float GZ = GroundZ(Cand.X, Cand.Y);
				if (GZ >= NR.Z + 45.f) { Dest = FVector(Cand.X, Cand.Y, GZ); break; }
			}
		}
	}

	// Pack up old camp structures (keep count of shelters to unpack)
	int32 Packed = 0;
	for (int32 i = Sites.Num() - 1; i >= 0; --i)
	{
		if (Sites[i].Tribe == Tribe)
		{
			Sites.RemoveAt(i);
			++Packed;
		}
	}
	GPTNomad[Tribe].bMigrating = true;
	GPTNomad[Tribe].Dest = Dest;
	GPTNomad[Tribe].Elapsed = bInstantUnpack ? 19.f : 0.f;
	GPTNomad[Tribe].PackedHuts = FMath::Max(2, Packed);

	// Move tribe members & dogs toward the new site (or gather around it if instant demo)
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HumanSpecies || A.Tribe != Tribe) continue;
		const float Ang = (i % 14) * 0.45f;
		const float Rad = bInstantUnpack ? (240.f + (i % 4) * 110.f) : (780.f + (i % 4) * 140.f);
		if (bInstantUnpack)
		{
			A.Pos = Dest + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
			A.Pos.Z = GroundZ(A.Pos.X, A.Pos.Y);
		}
		A.Target = Dest + FVector(FMath::Cos(Ang) * 260.f, FMath::Sin(Ang) * 260.f, 0.f);
		A.Target.Z = GroundZ(A.Target.X, A.Target.Y);
		A.bNear = true;
	}
	for (FPTDog& Dg : Dogs)
	{
		if (Dg.bAlive && Dg.Tribe == Tribe)
		{
			if (bInstantUnpack) { Dg.Pos = Dest + FVector(220.f, -180.f, 0.f); Dg.Pos.Z = GroundZ(Dg.Pos.X, Dg.Pos.Y); }
			Dg.Target = Dest + FVector(180.f, -150.f, 0.f);
		}
	}
	bHutsDirty = true; S2RebuildSites(); RebuildObstacles();
	Out = FString::Printf(TEXT("Nomadic Migration: Packed %d camp structures and moving tribe to new valley site!"), Packed);
	SocLogAt(Tribe, Out, Dest);
	UE_LOG(LogTemp, Log, TEXT("[PTMigrate] tribe=%d packed=%d dest=%s instant=%d"), Tribe, Packed, *Dest.ToCompactString(), bInstantUnpack ? 1 : 0);
	if (bInstantUnpack) AdvRiverHerdTick(0.1f);
	return true;
}

void UPTEcosystemSubsystem::TestSetupFishingCamp(int32 Tribe)
{
	if (!Tribes.IsValidIndex(Tribe)) return;
	const FVector V = Tribes[Tribe].Village;
	FVector R = RiverPts.Num() ? NearestRiver(V) : (V + FVector(1400.f, 0.f, 0.f));
	FVector TowardCamp = (V - R).GetSafeNormal2D();
	if (TowardCamp.IsNearlyZero()) TowardCamp = FVector(-1.f, 0.f, 0.f);
	FVector Bank = R + TowardCamp * 900.f;
	Bank.Z = GroundZ(Bank.X, Bank.Y);
	for (float d = 300.f; d <= 4800.f; d += 120.f)
	{
		const FVector Cand = R + TowardCamp * d;
		const float GZ = GroundZ(Cand.X, Cand.Y);
		if (GZ >= R.Z + 12.f) { Bank = FVector(Cand.X, Cand.Y, GZ); break; }
	}
	FPTSite S;
	S.Tribe = Tribe; S.Type = PTB_FishingCamp; S.Pos = Bank;
	S.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-TowardCamp.Y, -TowardCamp.X));
	S.bDone = true; S.Condition = 100.f;
	Sites.Add(S);
	bHutsDirty = true; S2RebuildSites(); RebuildObstacles(); AdvBuildingsDaily();
	SocLogAt(Tribe, TEXT("Riverbank Fishing Camp completed! (+6 Food/day, +1 Bone/day)"), Bank);
	UE_LOG(LogTemp, Log, TEXT("[PTFishing] placed FishingCamp for tribe %d at %s (river %s)"), Tribe, *Bank.ToCompactString(), *R.ToCompactString());
	if (GetWorld())
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (APawn* Pn = PC->GetPawn())
			{
				Pn->SetActorLocation(FMath::Lerp(Bank, R, 0.22f));
				if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->SetActorRotation(FRotator(0.f, 40.f, 0.f)); CP->SetZoom(1650.f, true); }
			}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPTTestFishingCmd(
	TEXT("pt.testfishing"),
	TEXT("pt.testfishing [tribe=0]: place a Fishing Camp on the riverbank and frame camp + river rafts"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPTEcosystemSubsystem* E = World ? World->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->TestSetupFishingCamp(Args.Num() ? FCString::Atoi(*Args[0]) : E->UITribe);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTHerdMigrateCmd(
	TEXT("pt.herd.migrate"),
	TEXT("pt.herd.migrate [tribe=0]: trigger a seasonal megafauna herd migration and frame the herd"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPTEcosystemSubsystem* E = World ? World->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->TriggerHerdMigration(Args.Num() ? FCString::Atoi(*Args[0]) : E->UITribe, true);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTHuntHerdCmd(
	TEXT("pt.hunt.herd"),
	TEXT("pt.hunt.herd [tribe=0]: launch adult-only Group Megafauna Hunt + Hunting Dogs"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPTEcosystemSubsystem* E = World ? World->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 T = Args.Num() ? FCString::Atoi(*Args[0]) : E->UITribe;
			FString Out;
			E->CallBigHunt(T, Out);
			UE_LOG(LogTemp, Log, TEXT("[PTBigHunt] cmd: %s"), *Out);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTMigrateDemoCmd(
	TEXT("pt.migrate.demo"),
	TEXT("pt.migrate.demo [tribe=0]: pack camp and migrate tribe to a fresh riverbank site"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPTEcosystemSubsystem* E = World ? World->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
		{
			const int32 T = Args.Num() ? FCString::Atoi(*Args[0]) : E->UITribe;
			const FVector OldV = E->GetVillage(T);
			const auto& RP = E->GetRiverPts();
			FVector Dest = OldV + FVector(3200.f, 1800.f, 0.f);
			for (int32 ang = 0; ang < 12; ++ang)
			{
				const float A = ang * (PI / 6.f);
				const FVector Cand = OldV + FVector(FMath::Cos(A) * 3600.f, FMath::Sin(A) * 3600.f, 0.f);
				float RD = 99999.f;
				FVector NR = Cand;
				if (RP.Num()) { for (const FVector& P : RP) { const float d = FVector::Dist2D(Cand, P); if (d < RD) { RD = d; NR = P; } } }
				if (RD > 2200.f) { Dest = Cand; break; }
			}
			FString Out;
			E->StartCampMigration(T, Dest, Out, true);
			const FVector FinalDest = E->GetVillage(T);
			if (APlayerController* PC = World->GetFirstPlayerController())
				if (APawn* Pn = PC->GetPawn())
				{
					Pn->SetActorLocation(FinalDest);
					if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->SetActorRotation(FRotator(0.f, 35.f, 0.f)); CP->SetZoom(1850.f, true); }
				}
		}
	}));

// ============================================================================
// 19 Dec: Deep Dark Religion & Animated Adult Altar Sacrifice (Gideon: "make the dark religion very dark" + "animations for the human sacrifices on altars")
// STRICTLY ADULTS ONLY: the victim is always an adult captive (!FamChild) and only adults (!FamChild) join the cult ring; children are kept away from the altar.
// Ritual kind 9 = the dark altar sacrifice, in three animated phases:
//   1 binding & invocation (captive kneels bound on the altar slab, shaman invokes, cult ring chants / drums)
//   2 ritual strike & blood-moon swell (crimson light + red tint surge, chant + war drum, spear strike, the captive falls, blood erupts)
//   3 aftermath & trophy (blood-soaked altar, a new skull stake rises in the ring, devotion / dread / combat fury, Chronicle)
// ============================================================================
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Sound/SoundBase.h"

extern void PTTrackAudio(const TCHAR* Key);
extern const TCHAR* PTReligionName(int32 Te, int32 R);

static int32 GPTDSPhase[4] = { 0, 0, 0, 0 };      // 0 none, 1 binding & invocation, 2 strike, 3 aftermath
static int32 GPTDSHold[4] = { 0, 0, 0, 0 };       // demo: hold the phase (no automatic advance)
static int32 GPTDSShaman[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
static int32 GPTDSRing[4] = { 0, 0, 0, 0 };
static int32 GPTDSStrikeLogged[4] = { 0, 0, 0, 0 };
static float GPTDSPhaseT[4] = { 0, 0, 0, 0 };
static float GPTDSSurge[4] = { 0, 0, 0, 0 };
static float GPTDSFury[4] = { 0, 0, 0, 0 };       // combat fury days left
static int32 GPTDSViol[4] = { 0, 0, 0, 0 };
static int32 GPTDSViolTotal = 0, GPTDSKeptAway = 0;
static TWeakObjectPtr<UStaticMeshComponent> GPTDSTrophy;
static float GPTDSTrophyT = 10.f;
static TWeakObjectPtr<UPointLightComponent> GPTDSBrazier[4][2];
static TSet<int32> GPTDSPropsDone;
static int32 GPTDSProps = 0; static TSet<int32> GPTDSFallen; static float GPTDSCamYawOff = 0.f; static FAutoConsoleVariableRef CVDSCamYaw(TEXT("pt.dark.camyaw"), GPTDSCamYawOff, TEXT("demo camera yaw offset"));
TMap<int32, float> GPTDSLift; static int32 GPTDSCorpse[4] = { 0, 0, 0, 0 };

bool PTDarkAdult(const UPTEcosystemSubsystem* E, int32 i)
{
	return E->Agents.IsValidIndex(i) && E->Agents[i].bAlive && E->Agents[i].Species == E->HumanSpecies && !E->FamChild(i);
}

void PTDarkPlay(UPTEcosystemSubsystem* E, const TCHAR* Name, const FVector& P, float Vol, const TCHAR* Key)
{
	if (USoundBase* S = E->S2Snd(Name)) { UGameplayStatics::PlaySoundAtLocation(E->GetWorld(), S, P + FVector(0, 0, 120.f), Vol); PTTrackAudio(Key); UE_LOG(LogTemp, Log, TEXT("[PTDarkAudio] played %s at %s vol %.2f"), Name, *P.ToCompactString(), Vol); }
	else UE_LOG(LogTemp, Warning, TEXT("[PTDarkAudio] missing %s"), Name);
}

bool PTDarkAltarSite(const UPTEcosystemSubsystem* E, int32 t, FVector& Pos, float& Yaw)
{
	for (const FPTSite& S : E->Sites) if (S.Tribe == t && S.Type == PTB_DarkAltar && S.bDone) { Pos = S.Pos; Yaw = S.Yaw; return true; }
	return false;
}

// extra ominous props round a dark altar: mammoth-skull trophy, more skull stakes, blood-soaked hides and blood-red stones
void PTDarkProps(UPTEcosystemSubsystem* E, int32 t)
{
	FVector A; float Yaw = 0.f;
	if (!E->Visuals || GPTDSPropsDone.Contains(t) || !PTDarkAltarSite(E, t, A, Yaw)) return;
	GPTDSPropsDone.Add(t);
	UWorld* W = E->GetWorld();
	auto Mesh = [](const TCHAR* P) { UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, P); if (M) M->AddToRoot(); return M; };
	static UStaticMesh* Skull = nullptr; static UStaticMesh* Mam = nullptr; static UStaticMesh* Rock = nullptr; static UStaticMesh* Hide = nullptr;
	if (!Skull) Skull = Mesh(TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"));
	if (!Mam) Mam = Mesh(TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_MammothSkull.SM_Trophy_MammothSkull"));
	if (!Rock) Rock = Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Blood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const FRotator R(0, Yaw, 0); const float BK = E->TribeBuildScale(t);
	auto Ground = [&](FVector P) { bool bOk = false; const float Z = E->TraceGroundPub(P.X, P.Y, bOk); P.Z = bOk ? Z : E->GroundZ(P.X, P.Y); return P; };
	auto Put = [&](UStaticMesh* M, const FVector& Local, float YawOff, const FVector& Sc, bool bBlood) -> UStaticMeshComponent*
	{
		if (!M) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(E->Visuals); C->SetStaticMesh(M); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetupAttachment(E->Visuals->GetRootComponent());
		C->RegisterComponent();
		const FVector P = Ground(A + R.RotateVector(Local * BK));
		C->SetWorldLocationAndRotation(P - FVector(0, 0, 6.f), FRotator(0.f, Yaw + YawOff, 0.f)); C->SetWorldScale3D(Sc * BK);
		if (bBlood && Blood) for (int32 s = 0; s < C->GetNumMaterials(); ++s) C->SetMaterial(s, Blood);
		++GPTDSProps; return C;
	};
	Put(Mam, FVector(0.f, 330.f, 0.f), 180.f, FVector(1.15f), false); // mammoth-skull trophy behind the altar, between the standing stones
	for (int32 k = 0; k < 8; ++k) { const float An = -PI * 0.5f + 0.7f + k * (2.f * PI - 1.4f) / 7.f; Put(Skull, FVector(FMath::Cos(An) * 790.f, FMath::Sin(An) * 790.f, 0.f), FMath::RadiansToDegrees(An) + 90.f, FVector(1.f), false); } // outer skull-stake ring
	for (int32 sd = -1; sd <= 1; sd += 2)
	{
		Put(Rock, FVector(sd * 300.f, -250.f, 0.f), 0.f, FVector(0.9f, 0.7f, 0.35f), true); // blood-stained stones flanking the way in
		Put(Rock, FVector(sd * 420.f, 120.f, 0.f), 30.f, FVector(0.7f, 0.6f, 0.3f), true);
	}
	static UMaterialInterface* DM = nullptr; if (!DM) { DM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_BloodDecal.M_PT_BloodDecal")); if (DM) DM->AddToRoot(); }
	if (DM) for (int32 k = 0; k < 6; ++k) { const float An = k * 1.05f; const FVector P = Ground(A + R.RotateVector(FVector(FMath::Cos(An) * (200.f + 40.f * (k % 3)), FMath::Sin(An) * (200.f + 40.f * (k % 3)) - 60.f, 0.f)));
		if (UDecalComponent* Dc = UGameplayStatics::SpawnDecalAtLocation(W, DM, FVector(70.f, 90.f, 70.f), P + FVector(0, 0, 20.f), FRotator(-90.f, k * 57.f, 0.f), 0.f)) Dc->SetFadeScreenSize(0.f); }
	UE_LOG(LogTemp, Log, TEXT("[PTDarkProps] tribe %d dark altar dressed with ominous props (total props %d)"), t, GPTDSProps);
}

void PTDarkBraziers(UPTEcosystemSubsystem* E, int32 t, float Dt)
{
	FVector A; float Yaw = 0.f;
	if (!E->Visuals || t < 0 || t > 3) return;
	const bool bDark = E->Religion[t] == 2 && PTDarkAltarSite(E, t, A, Yaw);
	const FRotator R(0, Yaw, 0); const float BK = E->TribeBuildScale(t);
	const float Time = E->GetWorld() ? E->GetWorld()->GetTimeSeconds() : 0.f;
	for (int32 k = 0; k < 2; ++k)
	{
		UPointLightComponent* L = GPTDSBrazier[t][k].Get();
		if (bDark && !L) { L = NewObject<UPointLightComponent>(E->Visuals); L->SetupAttachment(E->Visuals->GetRootComponent()); L->SetMobility(EComponentMobility::Movable); L->SetIntensityUnits(ELightUnits::Candelas); L->SetLightColor(FLinearColor(1.f, 0.05f, 0.015f)); L->SetAttenuationRadius(900.f); L->SetCastShadows(false); L->SetSourceRadius(25.f); L->RegisterComponent(); GPTDSBrazier[t][k] = L; }
		if (!L) continue;
		L->SetVisibility(bDark);
		if (!bDark) continue;
		const float sd = k == 0 ? -1.f : 1.f;
		FVector P = A + R.RotateVector(FVector(sd * 175.f, 130.f, 0.f) * BK); bool bOk = false; const float Z = E->TraceGroundPub(P.X, P.Y, bOk); P.Z = (bOk ? Z : P.Z) + 95.f;
		L->SetWorldLocation(P);
		const float Flick = 0.75f + 0.25f * FMath::Sin(Time * 9.f + k * 2.f) * FMath::Sin(Time * 5.3f + k);
		L->SetIntensity((45.f + 170.f * GPTDSSurge[t]) * Flick);
	}
}

int32 PTDarkFindVictim(UPTEcosystemSubsystem* E, int32 t)
{
	for (int32 i = 0; i < E->Agents.Num(); ++i)
		if (E->Agents[i].bCaptive && E->Agents[i].Tribe == t && E->Soc.IsValidIndex(i) && E->Soc[i].bInit && PTDarkAdult(E, i)) return i; // adults only
	return INDEX_NONE;
}

void PTDarkLogCheck(UPTEcosystemSubsystem* E, int32 t, const TCHAR* When)
{
	int32 V = 0, Ring = 0, Kids = 0;
	const FPTTribeSoc& TS = E->TSoc[t];
	for (int32 i = 0; i < E->Agents.Num(); ++i)
	{
		if (!E->Agents[i].bAlive || E->Agents[i].Species != E->HumanSpecies) continue;
		const bool bKid = E->FamChild(i);
		if (bKid && FVector::DistSquared2D(E->Agents[i].Pos, TS.RitualPos) < 1000.f * 1000.f) ++Kids;
		if (!E->Soc.IsValidIndex(i) || E->Soc[i].Ritual != 9 || E->Agents[i].Tribe != t) continue;
		if (bKid) ++V; else if (i != TS.RitualVictim && i != GPTDSShaman[t]) ++Ring;
	}
	if (E->Agents.IsValidIndex(TS.RitualVictim) && E->FamChild(TS.RitualVictim)) ++V;
	GPTDSViol[t] = V; GPTDSViolTotal += V;
	UE_LOG(LogTemp, Log, TEXT("[PTDarkSac] %s tribe %d phase %d victim %d shaman %d cultRing %d childrenInRing %d childrenNearAltar %d keptAway %d childViolations=%d"), When, t, GPTDSPhase[t], TS.RitualVictim, GPTDSShaman[t], Ring, V, Kids, GPTDSKeptAway, GPTDSViolTotal + Kids);
}

bool UPTEcosystemSubsystem::DarkStartSacrifice(int32 t, int32 Victim, bool bHold, FString& Out)
{
	if (t < 0 || t > 3 || !TSoc.IsValidIndex(t) || !Tribes.IsValidIndex(t)) { Out = TEXT("No such tribe."); return false; }
	if (Religion[t] != 2) { Out = TEXT("Only a dark faith offers blood on the altar."); return false; }
	FVector A; float Yaw = 0.f;
	if (!PTDarkAltarSite(this, t, A, Yaw)) { Out = TEXT("The dark faith needs its altar of blood first."); return false; }
	if (Victim == INDEX_NONE) Victim = PTDarkFindVictim(this, t);
	if (Victim == INDEX_NONE || !PTDarkAdult(this, Victim) || !Agents[Victim].bCaptive) { Out = TEXT("No adult captive to offer. The altar waits."); SocLogAt(t, Out, A); UE_LOG(LogTemp, Log, TEXT("[PTDarkSac] tribe %d: no adult captive - sacrifice not started"), t); return false; }
	FPTTribeSoc& TS = TSoc[t];
	for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Ritual && Agents.IsValidIndex(i) && Agents[i].Tribe == t) Soc[i].Ritual = 0;
	TS.Ritual = 9; TS.RitualPos = A; TS.RitualLeft = 3.0f; TS.RitualClock = 0.f; TS.RitualVictim = Victim; TS.bVictimDone = false; TS.RitualB = INDEX_NONE;
	GPTDSPhase[t] = 1; GPTDSCorpse[t] = 0; GPTDSHold[t] = bHold ? 1 : 0; GPTDSPhaseT[t] = 0.f; GPTDSStrikeLogged[t] = 0; GPTDSSurge[t] = 0.25f;
	Soc[Victim].Ritual = 9;
	// the officiant: the shaman / witch, else an adult of the tribe
	int32 Sh = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num() && Sh == INDEX_NONE; ++i) if (PTDarkAdult(this, i) && Agents[i].Tribe == t && !Agents[i].bCaptive && Soc.IsValidIndex(i) && Soc[i].bInit && Soc[i].Job == EPTJob::Shaman && i != Victim) Sh = i;
	if (Sh == INDEX_NONE) for (int32 i = 0; i < Agents.Num() && Sh == INDEX_NONE; ++i) if (PTDarkAdult(this, i) && Agents[i].Tribe == t && !Agents[i].bCaptive && Soc.IsValidIndex(i) && Soc[i].bInit && i != Victim) Sh = i;
	GPTDSShaman[t] = Sh; if (Sh != INDEX_NONE) Soc[Sh].Ritual = 9;
	// the cult ring: 4-8 adults, nearest first
	TArray<int32> Adults;
	for (int32 i = 0; i < Agents.Num(); ++i) if (i != Victim && i != Sh && PTDarkAdult(this, i) && Agents[i].Tribe == t && !Agents[i].bCaptive && Soc.IsValidIndex(i) && Soc[i].bInit && Agents[i].State != EPTCreatureState::Raid) Adults.Add(i);
	Adults.Sort([&](int32 a, int32 b) { return FVector::DistSquared2D(Agents[a].Pos, A) < FVector::DistSquared2D(Agents[b].Pos, A); });
	const int32 N = FMath::Min(8, Adults.Num());
	for (int32 k = 0; k < N; ++k) { Soc[Adults[k]].Ritual = 9; Agents[Adults[k]].State = EPTCreatureState::Work; }
	GPTDSRing[t] = N;
	PTDarkProps(this, t);
	const FString Rel = PTReligionName((int32)Tribes[t].Tribe, 2);
	SocLogAt(t, FString::Printf(TEXT("The %s bind %s upon the blood-soaked altar. The shaman calls on %s while the cult closes in, chanting."), *Rel, *Soc[Victim].Name, TS.Spirit.IsEmpty() ? TEXT("the dark spirits") : *TS.Spirit), A, Victim);
	PTDarkPlay(this, TEXT("SW_PT_DarkChant"), A, 1.0f, TEXT("dark_chant"));
	PTDarkLogCheck(this, t, TEXT("phase1 binding & invocation"));
	Out = TEXT("Blood Sacrifice begun: the adult captive is bound on the altar.");
	return true;
}

void PTDarkBloodBurst(UPTEcosystemSubsystem* E, int32 t)
{
	UWorld* W = E->GetWorld(); if (!W) return;
	static UMaterialInterface* M = nullptr; if (!M) { M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_BloodDecal.M_PT_BloodDecal")); if (M) M->AddToRoot(); }
	if (!M) return;
	FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(E, t, A, Yaw)) A = E->TSoc[t].RitualPos;
	FRandomStream R(t * 131 + 7); int32 N = 0;
	for (int32 k = 0; k < 12; ++k)
	{
		const float An = R.FRandRange(0.f, 2.f * PI), Rd = k < 4 ? R.FRandRange(0.f, 90.f) : R.FRandRange(90.f, 330.f);
		FVector P = A + FVector(FMath::Cos(An), FMath::Sin(An), 0.f) * Rd; bool bOk = false; const float Z = E->TraceGroundPub(P.X, P.Y, bOk); if (bOk) P.Z = Z;
		const float Sz = k < 4 ? R.FRandRange(110.f, 160.f) : R.FRandRange(45.f, 100.f);
		if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(W, M, FVector(90.f, Sz, Sz * R.FRandRange(0.6f, 1.f)), P + FVector(0, 0, 20.f), FRotator(-90.f, R.FRandRange(0.f, 360.f), 0.f), 0.f)) { D->SetFadeScreenSize(0.f); ++N; }
	}
	UE_LOG(LogTemp, Log, TEXT("[PTDarkSac] blood eruption: %d heavy blood decals across the altar and ground"), N);
}

void UPTEcosystemSubsystem::DarkSetPhase(int32 t, int32 Phase, bool bHold)
{
	if (t < 0 || t > 3 || !TSoc.IsValidIndex(t) || TSoc[t].Ritual != 9) return;
	FPTTribeSoc& TS = TSoc[t];
	GPTDSHold[t] = bHold ? 1 : 0;
	Phase = FMath::Clamp(Phase, 1, 3);
	if (Phase >= 2 && !TS.bVictimDone)
	{
		TS.bVictimDone = true; const int32 Vic = TS.RitualVictim;
		if (Agents.IsValidIndex(Vic) && Agents[Vic].bAlive && !FamChild(Vic)) // adults only
		{
			FVector SP; float FY = 0.f; if (DarkSacStage(Vic, SP, FY)) { Agents[Vic].Pos = FVector(SP.X, SP.Y, Agents[Vic].Pos.Z); Agents[Vic].Target = Agents[Vic].Pos; }
			S2Sound(TEXT("pain_m"), Agents[Vic].Pos, 1.f); S2Sound(TEXT("hit0"), Agents[Vic].Pos, 1.f);
			Tribes[t].Executions++; AnimForce.Add(Vic, 40); Agents[Vic].Speed = 0.f; GPTDSFallen.Add(Vic); // the body lies on the slab through the rite; the life is taken at the end of the rite
		}
		PTDarkBloodBurst(this, t);
		PTDarkPlay(this, TEXT("SW_PT_SacrificeDrum"), TS.RitualPos, 1.0f, TEXT("sacrifice_drum"));
		PTDarkPlay(this, TEXT("SW_PT_DarkChant"), TS.RitualPos, 0.9f, TEXT("dark_chant"));
	}
	if (Phase >= 3 && GPTDSPhase[t] < 3)
	{
		// a new skull-on-stake trophy rises in the widening ring
		FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(this, t, A, Yaw)) A = TS.RitualPos;
		static UStaticMesh* SK = nullptr; if (!SK) { SK = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake")); if (SK) SK->AddToRoot(); }
		static int32 TrophyN = 0;
		if (SK && Visuals)
		{
			const float An = -PI * 0.5f + 1.9f + (TrophyN++ % 6) * 0.42f; const float Rr = 470.f;
			FVector P = A + FRotator(0, Yaw, 0).RotateVector(FVector(FMath::Cos(An), FMath::Sin(An), 0.f) * Rr); bool bOk = false; const float Z = TraceGroundPub(P.X, P.Y, bOk); if (bOk) P.Z = Z;
			UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(Visuals); S->SetStaticMesh(SK); S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->SetupAttachment(Visuals->GetRootComponent());
			S->RegisterComponent(); S->SetWorldLocationAndRotation(P - FVector(0, 0, 8.f), FRotator(0.f, (A - P).Rotation().Yaw, 0.f)); S->SetWorldScale3D(FVector(0.05f));
			GPTDSTrophy = S; GPTDSTrophyT = 0.f;
		}
		TS.Devotion = FMath::Min(500.f, TS.Devotion + 25.f); TS.Faith = FMath::Min(100.f, TS.Faith + 15.f);
		TS.Heresy = FMath::Max(0.f, TS.Heresy - 10.f);
		GPTDSFury[t] = 3.f;
		for (int32 i = 0; i < Soc.Num(); ++i) if (Agents.IsValidIndex(i) && Agents[i].bAlive && Agents[i].Tribe == t && Soc[i].bInit && !Agents[i].bCaptive) Soc[i].Morale = FMath::Clamp(Soc[i].Morale - 4.f, 0.f, 100.f); // dread
		const FString VName = Soc.IsValidIndex(TS.RitualVictim) && Soc[TS.RitualVictim].bInit ? Soc[TS.RitualVictim].Name : FString(TEXT("The captive"));
		SocLogAt(t, FString::Printf(TEXT("%s lies still upon the blood-soaked altar. A new skull is raised on a stake in the ring; devotion deepens, dread silences the camp, and the warriors burn with combat fury (+20%%)."), *VName), TS.RitualPos);
	}
	GPTDSPhase[t] = Phase; GPTDSPhaseT[t] = 0.f;
	GPTDSSurge[t] = Phase == 1 ? 0.25f : Phase == 2 ? 1.f : 0.6f;
	if (Phase == 3) TS.RitualLeft = FMath::Max(TS.RitualLeft, 1.5f);
	PTDarkLogCheck(this, t, Phase == 2 ? TEXT("phase2 strike & blood-moon swell") : Phase == 3 ? TEXT("phase3 aftermath & trophy") : TEXT("phase1 binding & invocation"));
}

bool UPTEcosystemSubsystem::DarkBloodMoonRite(int32 t, FString& Out)
{
	if (t < 0 || t > 3 || !TSoc.IsValidIndex(t)) { Out = TEXT("No such tribe."); return false; }
	if (Religion[t] != 2) { Out = TEXT("Only a dark faith calls the Blood Moon."); return false; }
	FPTTribeSoc& TS = TSoc[t];
	TS.ActiveOmen = 1; TS.OmenDaysLeft = 4.f; GPTDSFury[t] = 4.f;
	TS.Devotion = FMath::Min(500.f, TS.Devotion + 10.f);
	FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(this, t, A, Yaw)) A = Tribes[t].Village;
	PTDarkPlay(this, TEXT("SW_PT_DarkChant"), A, 1.0f, TEXT("dark_chant"));
	PTDarkPlay(this, TEXT("SW_PT_SacrificeDrum"), A, 0.8f, TEXT("sacrifice_drum"));
	Out = TEXT("Blood Moon Rite: the moon turns crimson. Combat fury +20%.");
	SocLogAt(t, TEXT("Blood Moon Rite: the cult howls under a crimson moon; the warriors burn with combat fury (+20%)."), A);
	for (int32 q = 0; q < 4; ++q) GPTDSSurge[q] = FMath::Max(GPTDSSurge[q], q == t ? 0.8f : 0.f);
	return true;
}

bool UPTEcosystemSubsystem::DarkRaiseSkullStakes(int32 t, FString& Out)
{
	if (t < 0 || t > 3 || !TSoc.IsValidIndex(t)) { Out = TEXT("No such tribe."); return false; }
	if (Religion[t] != 2) { Out = TEXT("Only a dark faith raises skull stakes."); return false; }
	FVector A; float Yaw = 0.f;
	if (!PTDarkAltarSite(this, t, A, Yaw)) { Out = TEXT("The dark faith needs its altar of blood first."); return false; }
	static UStaticMesh* SK = nullptr; if (!SK) { SK = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake")); if (SK) SK->AddToRoot(); }
	static int32 Raised = 0; int32 N = 0;
	if (SK && Visuals) for (int32 k = 0; k < 4; ++k)
	{
		const float An = -PI * 0.5f + 0.55f + ((Raised + k) % 10) * 0.55f; const float Rr = 540.f + 30.f * ((Raised / 10) % 3);
		FVector P = A + FRotator(0, Yaw, 0).RotateVector(FVector(FMath::Cos(An), FMath::Sin(An), 0.f) * Rr); bool bOk = false; const float Z = TraceGroundPub(P.X, P.Y, bOk); if (bOk) P.Z = Z;
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(Visuals); S->SetStaticMesh(SK); S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->SetupAttachment(Visuals->GetRootComponent());
		S->RegisterComponent(); S->SetWorldLocationAndRotation(P - FVector(0, 0, 8.f), FRotator(0.f, (A - P).Rotation().Yaw, Rng.FRandRange(-5.f, 5.f))); ++N;
	}
	Raised += 4;
	FPTTribeSoc& TS = TSoc[t];
	TS.Devotion = FMath::Min(500.f, TS.Devotion + 15.f); TS.Heresy = FMath::Max(0.f, TS.Heresy - 20.f);
	Out = FString::Printf(TEXT("Raised %d skull stakes round the altar: devotion +15, heresy crushed -20%%."), N);
	SocLogAt(t, TEXT("New skull stakes rise round the altar of blood. The faithful bow lower; doubters fall silent."), A);
	PTDarkPlay(this, TEXT("SW_PT_DarkChant"), A, 0.8f, TEXT("dark_chant"));
	return true;
}

float UPTEcosystemSubsystem::DarkCombatFury(int32 t) const { return (t >= 0 && t < 4 && GPTDSFury[t] > 0.f) ? 0.2f : 0.f; }

// staging positions (altar-local, rotated by the altar yaw; the fire and the open side lie toward local -Y)
bool UPTEcosystemSubsystem::DarkSacStage(int32 I, FVector& Out, float& FaceYaw) const
{
	if (!Agents.IsValidIndex(I) || !Soc.IsValidIndex(I) || Soc[I].Ritual != 9) return false;
	const int32 t = Agents[I].Tribe; if (t < 0 || t > 3 || !TSoc.IsValidIndex(t) || TSoc[t].Ritual != 9) return false;
	const FPTTribeSoc& TS = TSoc[t];
	FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(this, t, A, Yaw)) { A = TS.RitualPos; }
	const FRotator R(0, Yaw, 0);
	auto L = [&](float x, float y) { FVector P = A + R.RotateVector(FVector(x, y, 0.f)); return P; };
	if (I == TS.RitualVictim)
	{
		Out = L(0.f, -10.f); // kneeling bound on top of the blood-soaked altar slab
		FaceYaw = (L(0.f, -900.f) - Out).Rotation().Yaw; return true;
	}
	if (I == GPTDSShaman[t])
	{
		Out = L(115.f, -95.f); // beside the slab, over the captive
		FaceYaw = ((GPTDSPhase[t] >= 2 ? L(10.f, -150.f) : L(0.f, -125.f)) - Out).Rotation().Yaw; return true;
	}
	// cult ring: evenly spaced round the altar fire, the front arc left open for the camera
	int32 Idx = 0, N = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!Soc.IsValidIndex(i) || Soc[i].Ritual != 9 || !Agents[i].bAlive || Agents[i].Tribe != t || i == TS.RitualVictim || i == GPTDSShaman[t]) continue;
		if (i == I) Idx = N; ++N;
	}
	if (N <= 0) return false;
	const float Span = FMath::DegreesToRadians(285.f);
	const float An = FMath::DegreesToRadians(52.f) + (N > 1 ? Span * Idx / (N - 1) : Span * 0.5f); // from the right flank, round the back, to the left flank
	const FVector Fire = L(0.f, -330.f);
	Out = Fire + R.RotateVector(FVector(FMath::Cos(An), FMath::Sin(An), 0.f) * 290.f);
	FaceYaw = (A - Out).Rotation().Yaw;
	return true;
}

int32 UPTEcosystemSubsystem::DarkSacAction(int32 I) const
{
	if (!Agents.IsValidIndex(I) || !Soc.IsValidIndex(I) || Soc[I].Ritual != 9) return 0;
	const int32 t = Agents[I].Tribe; if (t < 0 || t > 3 || !TSoc.IsValidIndex(t) || TSoc[t].Ritual != 9) return 0;
	const FPTTribeSoc& TS = TSoc[t]; const int32 Ph = GPTDSPhase[t];
	if (Agents[I].Speed > 30.f) return 0;
	if (I == TS.RitualVictim) return 37; // kneeling bound, head bowed
	if (I == GPTDSShaman[t]) return Ph == 1 ? 34 : Ph == 2 ? 22 : 18; // invocation to the sky / spear strike / prayer over the altar
	const int32 V = (I * 7) % 3;
	return Ph == 2 ? (V == 0 ? 17 : 34) : (V == 0 ? 17 : V == 1 ? 18 : 34); // drums, praying, chanting with arms raised
}

void UPTEcosystemSubsystem::DarkFaithTick(float Dt)
{
	for (int32 t = 0; t < 4; ++t)
	{
		if (GPTDSFury[t] > 0.f) GPTDSFury[t] = FMath::Max(0.f, GPTDSFury[t] - Dt / 240.f); // ~4 game days of fury
		if (Religion[t] == 2) PTDarkProps(this, t);
		PTDarkBraziers(this, t, Dt);
		if (!TSoc.IsValidIndex(t)) continue;
		FPTTribeSoc& TS = TSoc[t];
		if (TS.Ritual != 9) { if (GPTDSPhase[t]) { GPTDSPhase[t] = 0; GPTDSHold[t] = 0; GPTDSShaman[t] = INDEX_NONE; } if (!(TS.ActiveOmen == 1 && Religion[t] == 2)) GPTDSSurge[t] = FMath::FInterpTo(GPTDSSurge[t], 0.f, Dt, 0.6f); continue; }
		GPTDSPhaseT[t] += Dt;
		if (GPTDSHold[t]) TS.RitualLeft = FMath::Max(TS.RitualLeft, 2.f);
		else
		{
			if (GPTDSPhase[t] == 1 && GPTDSPhaseT[t] > 9.f) DarkSetPhase(t, 2, false);
			else if (GPTDSPhase[t] == 2 && GPTDSPhaseT[t] > 5.f) DarkSetPhase(t, 3, false);
			else if (GPTDSPhase[t] == 3 && GPTDSPhaseT[t] > 14.f) TS.RitualLeft = 0.f;
		}
		// keep children away from the altar and its blood
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Agents[i].bAlive || Agents[i].Species != HumanSpecies || !FamChild(i)) continue;
			if (Soc.IsValidIndex(i) && Soc[i].Ritual == 9) { Soc[i].Ritual = 0; ++GPTDSViolTotal; }
			const float D = FVector::Dist2D(Agents[i].Pos, TS.RitualPos);
			if (D < 1100.f) { const FVector Away = (Agents[i].Pos - TS.RitualPos).GetSafeNormal2D(); Agents[i].Target = TS.RitualPos + (Away.IsNearlyZero() ? FVector(1, 0, 0) : Away) * 1800.f; ++GPTDSKeptAway; }
		}
		// the captive kneels on the altar slab (about 85 cm above the ground); after the strike the body lies on the slab
		{
			const int32 Vic = TS.RitualVictim;
			if (Agents.IsValidIndex(Vic))
			{
				FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(this, t, A, Yaw)) A = TS.RitualPos;
				if (Agents[Vic].bAlive && (GPTDSFallen.Contains(Vic) || GPTDSPhase[t] >= 2))
				{
					FVector SP; float FY = 0.f; if (DarkSacStage(Vic, SP, FY)) { Agents[Vic].Pos = FVector(SP.X, SP.Y, Agents[Vic].Pos.Z); Agents[Vic].Target = Agents[Vic].Pos; }
					Agents[Vic].Speed = 0.f; AnimForce.Add(Vic, 40); GPTDSFallen.Add(Vic); GPTDSLift.Add(Vic, 84.f * TribeBuildScale(t));
				}
				else if (Agents[Vic].bAlive && GPTDSPhase[t] < 2)
				{
					FVector SP; float FY = 0.f; if (DarkSacStage(Vic, SP, FY)) { Agents[Vic].Pos = FVector(SP.X, SP.Y, Agents[Vic].Pos.Z); Agents[Vic].Target = Agents[Vic].Pos; Agents[Vic].Speed = 0.f; } // 19 Dec: the bound captive stays on the slab, not pushed off its edge
					if (FVector::DistSquared2D(Agents[Vic].Pos, A) < 170.f * 170.f) GPTDSLift.Add(Vic, 86.f * TribeBuildScale(t)); else GPTDSLift.Remove(Vic);
				}
				else
				{
					GPTDSLift.Remove(Vic);
					if (!Agents[Vic].bAlive)
					{
						for (auto& KV : CorpsePersons) if (KV.Value && FVector::DistSquared2D(KV.Value->GetActorLocation(), A) < 400.f * 400.f)
						{
							FVector CP = A; bool bOk = false; const float Z = TraceGroundPub(CP.X, CP.Y, bOk); CP.Z = (bOk ? Z : CP.Z) + 88.f * TribeBuildScale(t);
							if (GPTDSCorpse[t] == 0 || FVector::DistSquared(KV.Value->GetActorLocation(), CP) > 30.f * 30.f) KV.Value->SetActorLocationAndRotation(CP, FRotator(0.f, Yaw + 90.f, 0.f)); if (GPTDSCorpse[t] == 0) UE_LOG(LogTemp, Log, TEXT("[PTDarkSac] the sacrificed captive lies on the altar slab")); GPTDSCorpse[t] = 1;
							break;
						}
					}
				}
			}
		}
		// face the rite
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (!Soc.IsValidIndex(i) || Soc[i].Ritual != 9 || !Agents[i].bAlive || Agents[i].Tribe != t) continue;
			FVector P; float FY = 0.f;
			if (DarkSacStage(i, P, FY) && Agents[i].Speed < 20.f && FVector::DistSquared2D(Agents[i].Pos, P) < 200.f * 200.f) Agents[i].Yaw = FMath::FixedTurn(Agents[i].Yaw, FY, 240.f * Dt);
		}
		if (TS.RitualLeft <= 0.f)
		{
			for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Ritual == 9 && Agents.IsValidIndex(i) && Agents[i].Tribe == t) { Soc[i].Ritual = 0; Agents[i].State = EPTCreatureState::Wander; }
			TS.Ritual = 0; GPTDSPhase[t] = 0; GPTDSHold[t] = 0;
			if (Agents.IsValidIndex(TS.RitualVictim) && GPTDSFallen.Contains(TS.RitualVictim)) { const int32 FV = TS.RitualVictim; GPTDSFallen.Remove(FV); AnimForce.Remove(FV); GPTDSLift.Remove(FV); if (Agents[FV].bAlive && !FamChild(FV)) KillAgent(FV, true, GPTDSShaman[t]); }
			TS.RitualVictim = INDEX_NONE;
			UE_LOG(LogTemp, Log, TEXT("[PTDarkSac] tribe %d altar sacrifice ends, childViolations=%d"), t, GPTDSViolTotal);
		}
	}
	if (UStaticMeshComponent* S = GPTDSTrophy.Get()) { GPTDSTrophyT += Dt; const float K = FMath::Clamp(GPTDSTrophyT / 1.4f, 0.f, 1.f); S->SetWorldScale3D(FVector(FMath::InterpEaseOut(0.05f, 1.f, K, 2.f))); }
}

// crimson surge for the rite light / screen tint (called from PTCulture.cpp)
float PTDarkSurgeOf(int32 t) { return (t >= 0 && t < 4) ? GPTDSSurge[t] : 0.f; }
int32 PTDarkSacPhaseOf(int32 t) { return (t >= 0 && t < 4) ? GPTDSPhase[t] : 0; }

void UPTEcosystemSubsystem::DarkDemo(int32 Phase)
{
	const int32 t = FMath::Clamp(UITribe, 0, 3);
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;
	if (Phase <= 0 || TSoc[t].Ritual != 9)
	{
		if (Religion[t] != 2) { Religion[t] = 2; S2RebuildSites(); }
		FVector A; float Yaw = 0.f;
		if (!PTDarkAltarSite(this, t, A, Yaw))
		{
			bool bSite = false; for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_DarkAltar) bSite = true;
			if (!bSite) DebugBuild(t, PTB_DarkAltar, 1700.f, 300.f, 1.f);
			for (FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_DarkAltar) { S.Progress = 1.f; S.bDone = true; }
			S2RebuildSites();
		}
		if (PTDarkFindVictim(this, t) == INDEX_NONE) TestSetupCaptives(t, 2);
		FString Out; DarkStartSacrifice(t, INDEX_NONE, true, Out);
		UE_LOG(LogTemp, Log, TEXT("[PTDarkDemo] setup tribe %d religion %d: %s"), t, Religion[t], *Out);
	}
	for (int32 i = 0; i < Agents.Num(); ++i) if (Soc.IsValidIndex(i) && Soc[i].Ritual == 9 && Agents[i].bAlive && Agents[i].Tribe == t) { FVector SP; float FY = 0.f; if (DarkSacStage(i, SP, FY)) { Agents[i].Pos = FVector(SP.X, SP.Y, Agents[i].Pos.Z); Agents[i].Target = Agents[i].Pos; Agents[i].Speed = 0.f; Agents[i].Yaw = FY; } } // demo: the rite is already assembled
	if (Phase == 1) DarkSetPhase(t, 2, true);
	else if (Phase == 2) { DarkSetPhase(t, 2, true); DarkSetPhase(t, 3, true); }
	TSoc[t].Devotion = FMath::Max(TSoc[t].Devotion, 140.f);
	if (Phase == 3) { UIPanel = 4; }
	if (UWorld* DW = GetWorld()) if (GEngine) GEngine->Exec(DW, TEXT("pt.roofs 0")); // 19 Dec: the old-start camp has a mammoth-bone hut over the demo camera; hide hut roofs so the altar rite is in view
	// frame the altar close from its open fire side
	FVector A; float Yaw = 0.f; if (!PTDarkAltarSite(this, t, A, Yaw)) A = Tribes[t].Village;
	const FVector Front = FRotator(0, Yaw, 0).RotateVector(FVector(0.f, -1.f, 0.f));
	const float CamYaw = Yaw - 90.f + 180.f + (GPTDSCamYawOff); // same side pt.bld.view looks from: the open mouth of the altar
	if (Phase != 3) ViewPointAt(A - Front * 40.f, 330.f, 760.f, CamYaw, 60.f); // close, high enough to look over the cave-mouth boulders // high over the cave mouth boulders, looking down onto the altar
	UE_LOG(LogTemp, Log, TEXT("[PTDarkDemo] phase arg %d -> sacrifice phase %d, altar %s yaw %.0f"), Phase, GPTDSPhase[t], *A.ToCompactString(), Yaw);
}

static FAutoConsoleCommandWithWorldAndArgs GPTDarkDemoCmd(TEXT("pt.dark.demo"), TEXT("pt.dark.demo <0 setup+phase1|1 phase2 strike|2 phase3 aftermath|3 dark faith panel>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->DarkDemo(A.Num() ? FCString::Atoi(*A[0]) : 0); }));
static FAutoConsoleCommandWithWorldAndArgs GPTDarkSacCmd(TEXT("pt.dark.sacrifice"), TEXT("pt.dark.sacrifice [tribe]: start the animated adult altar sacrifice"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { FString Out; E->DarkStartSacrifice(A.Num() ? FCString::Atoi(*A[0]) : E->UITribe, INDEX_NONE, false, Out); } }));


// ============================================================================
// 19 Dec: Wandering Merchant & Adult-Only Slaver Caravans,
//         Acute Natural Disasters (Wildfire & Earthquake),
//         Meteor Impact Crater, Harvestable Star-Metal & Tier 4 Weapons
// ============================================================================
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTCaravanMeshes;
static TWeakObjectPtr<UPointLightComponent> GPTCaravanLight;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTFireFlames;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTFireSmokes;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTFireLogs;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTFireLights;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTQuakeRocks;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTMeteorMeshes;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTMeteorFlames;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTMeteorLights;
static float GPTCDMAnimT = 0.f;
static float GPTCDMDayAcc = 0.f;
static FVector GPTQuakeCamBase = FVector::ZeroVector;
static bool bGPTQuakeCamSaved = false;

static void PTClearMeshList(TArray<TWeakObjectPtr<UStaticMeshComponent>>& Arr)
{
	for (auto& W : Arr) if (UStaticMeshComponent* C = W.Get()) C->DestroyComponent();
	Arr.Reset();
}

static void PTClearLightList(TArray<TWeakObjectPtr<UPointLightComponent>>& Arr)
{
	for (auto& W : Arr) if (UPointLightComponent* L = W.Get()) L->DestroyComponent();
	Arr.Reset();
}

static UStaticMeshComponent* PTSpawnProp(UPTEcosystemSubsystem* E, const TCHAR* MeshPath, const FTransform& Xf, const TCHAR* MatOverride = nullptr, bool bCastShadow = true)
{
	if (!E || !E->Visuals) return nullptr;
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(E->Visuals);
	C->SetupAttachment(E->Visuals->GetRootComponent());
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(M);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bCastShadow);
	if (MatOverride)
	{
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MatOverride, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			for (int32 s = 0; s < FMath::Max(1, M->GetStaticMaterials().Num()); ++s) C->SetMaterial(s, Mat);
		}
	}
	C->SetWorldTransform(Xf);
	C->RegisterComponent();
	return C;
}

static UStaticMeshComponent* PTSpawnPropCm(UPTEcosystemSubsystem* E, const TCHAR* MeshPath, const FVector& Pos, const FRotator& Rot, const FVector& SizeCm, const TCHAR* MatOverride = nullptr, bool bCastShadow = true)
{
	if (!E || !E->Visuals) return nullptr;
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M) return nullptr;
	const FVector Ext = M->GetBounds().BoxExtent * 2.f;
	const FVector Sc(
		SizeCm.X / FMath::Max(1.f, Ext.X),
		SizeCm.Y / FMath::Max(1.f, Ext.Y),
		SizeCm.Z / FMath::Max(1.f, Ext.Z));
	return PTSpawnProp(E, MeshPath, FTransform(Rot, Pos, Sc), MatOverride, bCastShadow);
}

static void PTSpawnFlameCross(UPTEcosystemSubsystem* E, TArray<TWeakObjectPtr<UStaticMeshComponent>>& OutArr, const FVector& BasePos, float WidthCm, float HeightCm, float YawDeg)
{
	// Two crossed vertical planes using the game's real animated M_PT_FireFlip shader (no harsh black shadows)
	for (int32 p = 0; p < 2; ++p)
	{
		const float Yw = YawDeg + p * 90.f;
		const FVector P = BasePos + FVector(0.f, 0.f, HeightCm * 0.48f);
		if (UStaticMeshComponent* C = PTSpawnProp(E, TEXT("/Engine/BasicShapes/Plane.Plane"),
			FTransform(FRotator(0.f, Yw, 90.f), P, FVector(WidthCm / 100.f, HeightCm / 100.f, 1.f)),
			TEXT("/Game/PrimalTribes/FX/S10/M_PT_FireFlip.M_PT_FireFlip"), false))
		{
			OutArr.Add(C);
		}
	}
}

static UPointLightComponent* PTSpawnLight(UPTEcosystemSubsystem* E, const FVector& Pos, const FLinearColor& Col, float IntensityCd, float Radius)
{
	if (!E || !E->Visuals) return nullptr;
	UPointLightComponent* L = NewObject<UPointLightComponent>(E->Visuals);
	L->SetupAttachment(E->Visuals->GetRootComponent());
	L->SetMobility(EComponentMobility::Movable);
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetLightColor(Col);
	L->SetIntensity(IntensityCd);
	L->SetAttenuationRadius(Radius);
	L->SetCastShadows(false);
	L->SetSourceRadius(30.f);
	L->SetWorldLocation(Pos);
	L->RegisterComponent();
	return L;
}

static FVector PTFindDrySpotNear(UPTEcosystemSubsystem* E, const FVector& Center, float MinDist, float MaxDist, float SeedAng)
{
	FVector Best = Center + FVector(FMath::Cos(SeedAng) * MinDist, FMath::Sin(SeedAng) * MinDist, 0.f);
	Best.Z = E->PTGroundZ(Best.X, Best.Y);
	for (int32 step = 0; step < 36; ++step)
	{
		const float Ang = SeedAng + step * 0.349f;
		const float Dist = FMath::Lerp(MinDist, MaxDist, (float)(step % 4) / 3.f);
		FVector Cand = Center + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, 0.f);
		Cand.Z = E->PTGroundZ(Cand.X, Cand.Y);
		if (E->WaterDepthAt(Cand, Cand.Z) > 1.f) continue;
		float RivD = 99999.f;
		for (const FVector& RP : E->GetRiverPts()) RivD = FMath::Min(RivD, FVector::Dist2D(Cand, RP));
		if (RivD < 950.f) continue;
		bool bBlocked = false;
		for (const FPTSite& S : E->Sites)
		{
			if (FVector::DistSquared2D(S.Pos, Cand) < 460.f * 460.f) { bBlocked = true; break; }
		}
		if (!bBlocked) return Cand;
	}
	return Best;
}

static void PTFrameCameraAt(UPTEcosystemSubsystem* E, const FVector& Target, float Zoom, float YawDeg)
{
	if (!E || !E->GetWorld()) return;
	if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController())
	{
		if (APawn* Pn = PC->GetPawn())
		{
			E->FollowAgent = INDEX_NONE;
			Pn->SetActorLocation(Target);
			if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn))
			{
				CP->SetActorRotation(FRotator(0.f, YawDeg, 0.f));
				CP->SetZoom(Zoom, true);
			}
		}
	}
}

void UPTEcosystemSubsystem::SpawnCaravan(int32 Tribe, bool bSlaver, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;

	PTClearMeshList(GPTCaravanMeshes);
	if (UPointLightComponent* L = GPTCaravanLight.Get()) { L->DestroyComponent(); GPTCaravanLight = nullptr; }

	const FVector V = Tribes[t].Village;
	const FVector Pos = PTFindDrySpotNear(this, V, 1050.f, 1450.f, bSlaver ? 2.15f : 0.75f);

	ActiveCaravan = FPTCaravan();
	ActiveCaravan.bActive = true;
	ActiveCaravan.bSlaver = bSlaver;
	ActiveCaravan.TargetTribe = t;
	ActiveCaravan.Pos = Pos;
	ActiveCaravan.DaysLeft = 4.0f;
	ActiveCaravan.Name = bSlaver ? TEXT("Iron-Chain Adult Slaver Caravan") : TEXT("Amber-Road Wandering Merchant Caravan");
	ActiveCaravan.StockTools = 6;
	ActiveCaravan.StockHerbs = 12;
	ActiveCaravan.StockHides = 18;
	ActiveCaravan.StockSmokedFood = 45;
	ActiveCaravan.StockExotic = 3;
	ActiveCaravan.ThrallsForSale = 2;

	auto AddCm = [&](const TCHAR* Mesh, const FVector& Off, const FRotator& Rot, const FVector& SizeCm, const TCHAR* Mat = nullptr) {
		FVector P = Pos + Off;
		P.Z = GroundZ(P.X, P.Y) + Off.Z;
		if (UStaticMeshComponent* C = PTSpawnPropCm(this, Mesh, P, Rot, SizeCm, Mat, true))
			GPTCaravanMeshes.Add(C);
	};

	// 4 upright timber posts + wide angled hide trade canopy
	const float PoleX[4] = { -165.f, 165.f, -165.f, 165.f };
	const float PoleY[4] = { -115.f, -115.f, 115.f, 115.f };
	for (int32 k = 0; k < 4; ++k)
		AddCm(TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), FVector(PoleX[k], PoleY[k], 115.f), FRotator(90.f, 0.f, 0.f), FVector(230.f, 20.f, 20.f));

	AddCm(TEXT("/Game/PrimalTribes/S8/SM_PT_HideFlat.SM_PT_HideFlat"), FVector(0.f, 0.f, 225.f), FRotator(8.f, 0.f, 0.f), FVector(370.f, 270.f, 14.f),
		bSlaver ? TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat") : nullptr);
	AddCm(TEXT("/Game/PrimalTribes/S8/SM_PT_HideFlat.SM_PT_HideFlat"), FVector(0.f, -120.f, 120.f), FRotator(0.f, 0.f, 82.f), FVector(330.f, 210.f, 12.f));

	// Pack bundles, trade baskets, tool layout & leaning spears
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"), FVector(-115.f, 55.f, 38.f), FRotator(0.f, 25.f, 0.f), FVector(95.f, 85.f, 85.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"), FVector(-60.f, 105.f, 32.f), FRotator(0.f, 110.f, 0.f), FVector(80.f, 75.f, 72.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"), FVector(125.f, 80.f, 38.f), FRotator(0.f, -40.f, 0.f), FVector(92.f, 82.f, 84.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Tall.SM_PTI_Basket_Tall"), FVector(55.f, 45.f, 48.f), FRotator(0.f, 15.f, 0.f), FVector(72.f, 72.f, 105.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Tall.SM_PTI_Basket_Tall"), FVector(115.f, 20.f, 42.f), FRotator(0.f, 80.f, 0.f), FVector(64.f, 64.f, 92.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Tall.SM_PTI_Basket_Tall"), FVector(-145.f, -15.f, 45.f), FRotator(0.f, -20.f, 0.f), FVector(68.f, 68.f, 98.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ToolLayout.SM_PTI_ToolLayout"), FVector(0.f, 15.f, 12.f), FRotator(0.f, 10.f, 0.f), FVector(135.f, 95.f, 28.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SpearsLeaning.SM_PTI_SpearsLeaning"), FVector(190.f, -60.f, 95.f), FRotator(0.f, 30.f, 0.f), FVector(65.f, 65.f, 210.f));
	AddCm(TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SpearsLeaning.SM_PTI_SpearsLeaning"), FVector(-190.f, -60.f, 95.f), FRotator(0.f, -35.f, 0.f), FVector(65.f, 65.f, 210.f));

	// Caravan campfire bowl + real animated M_PT_FireFlip flames + balanced warm point light (120 cd)
	AddCm(TEXT("/Game/PrimalTribes/S2/SM_PT_FirePit.SM_PT_FirePit"), FVector(0.f, 215.f, 18.f), FRotator::ZeroRotator, FVector(125.f, 125.f, 45.f));
	FVector FireP = Pos + FVector(0.f, 215.f, 0.f); FireP.Z = GroundZ(FireP.X, FireP.Y) + 12.f;
	PTSpawnFlameCross(this, GPTCaravanMeshes, FireP, 85.f, 120.f, 20.f);
	if (bSlaver)
	{
		AddCm(TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"), FVector(-225.f, 165.f, 105.f), FRotator(0.f, 20.f, 0.f), FVector(65.f, 65.f, 220.f));
		AddCm(TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"), FVector(225.f, 165.f, 105.f), FRotator(0.f, -20.f, 0.f), FVector(65.f, 65.f, 220.f));
	}
	GPTCaravanLight = PTSpawnLight(this, FireP + FVector(0.f, 0.f, 125.f),
		bSlaver ? FLinearColor(1.0f, 0.25f, 0.08f) : FLinearColor(1.0f, 0.62f, 0.20f),
		120.f, 1100.f);

	if (USoundBase* Snd = S2Snd(TEXT("SW_PT_UIToast"))) UGameplayStatics::PlaySound2D(GetWorld(), Snd, 0.85f);
	S2Sound(TEXT("SW_PT_RitualDrum"), Pos, 0.55f);

	const FString Toast = bSlaver
		? TEXT("An Iron-Chain Adult Slaver Caravan has camped near our village! Open Tribes to inspect (adults only).")
		: TEXT("A Wandering Merchant Caravan has pitched camp nearby! Open Tribes to buy tools, herbs, hides & exotic goods.");
	SocLogAt(t, Toast, Pos);
	const int32 Viol = VerifyNoChildCaptives();
	UE_LOG(LogTemp, Log, TEXT("[PTCaravan] spawned %s at %s childViolations=%d"), *ActiveCaravan.Name, *Pos.ToCompactString(), Viol);

	if (bFrameCamera)
	{
		// Offset so the 3D caravan camp is clearly visible on the left/side beside the Tribes Trade UI
		PTFrameCameraAt(this, Pos + FVector(440.f, -160.f, 0.f), 1550.f, 32.f);
	}
}

bool UPTEcosystemSubsystem::CaravanTrade(int32 Tribe, int32 ActionId, FString& Out)
{
	if (!ActiveCaravan.bActive) { Out = TEXT("No caravan is currently visiting."); return false; }
	if (!Tribes.IsValidIndex(Tribe) || !TSoc.IsValidIndex(Tribe) || !Res) { Out = TEXT("Invalid tribe."); return false; }
	const ETribe Tr = Tribes[Tribe].Tribe;
	FPTTribeSoc& TS = TSoc[Tribe];

	auto Pay = [&](EResourceType K, int32 Amt) -> bool {
		if (Res->GetAmount(Tr, K) < Amt) return false;
		Res->RemoveResource(Tr, K, Amt);
		return true;
	};

	if (!ActiveCaravan.bSlaver)
	{
		if (ActionId == 0)
		{
			if (ActiveCaravan.StockTools <= 0) { Out = TEXT("Merchant is out of tools."); return false; }
			if (!Pay(EResourceType::Food, 20)) { Out = TEXT("Need 20 Food to buy tools."); return false; }
			TS.Tools += 3.f; ActiveCaravan.StockTools--;
			Out = TEXT("Bought +3 Tools from the Merchant Caravan (-20 Food).");
		}
		else if (ActionId == 1)
		{
			if (ActiveCaravan.StockHerbs <= 0) { Out = TEXT("Merchant is out of herbs."); return false; }
			if (!Pay(EResourceType::Food, 15)) { Out = TEXT("Need 15 Food to buy herbs."); return false; }
			TS.Herbs += 6.f; ActiveCaravan.StockHerbs--;
			Out = TEXT("Bought +6 Medicinal Herbs from the Merchant Caravan (-15 Food).");
		}
		else if (ActionId == 2)
		{
			if (ActiveCaravan.StockHides <= 0) { Out = TEXT("Merchant is out of hides."); return false; }
			if (!Pay(EResourceType::Wood, 18)) { Out = TEXT("Need 18 Wood to buy hides."); return false; }
			Res->AddResource(Tr, EResourceType::Hides, 10); ActiveCaravan.StockHides--;
			Out = TEXT("Bought +10 Cured Hides from the Merchant Caravan (-18 Wood).");
		}
		else if (ActionId == 3)
		{
			if (ActiveCaravan.StockSmokedFood <= 0) { Out = TEXT("Merchant is out of smoked food."); return false; }
			if (!Pay(EResourceType::Hides, 10)) { Out = TEXT("Need 10 Hides to buy smoked food."); return false; }
			Res->AddResource(Tr, EResourceType::Food, 25); ActiveCaravan.StockSmokedFood--;
			Out = TEXT("Bought +25 Smoked Food from the Merchant Caravan (-10 Hides).");
		}
		else if (ActionId == 4)
		{
			if (ActiveCaravan.StockExotic <= 0) { Out = TEXT("Merchant has no exotic goods left."); return false; }
			if (Res->GetAmount(Tr, EResourceType::Food) < 25 || Res->GetAmount(Tr, EResourceType::Hides) < 8) { Out = TEXT("Need 25 Food and 8 Hides for Exotic Goods."); return false; }
			Res->RemoveResource(Tr, EResourceType::Food, 25); Res->RemoveResource(Tr, EResourceType::Hides, 8);
			TS.Faith = FMath::Clamp(TS.Faith + 15.f, 0.f, 100.f);
			TS.Morale = FMath::Clamp(TS.Morale + 12.f, 0.f, 100.f);
			TS.Knowledge += 8.f;
			ActiveCaravan.StockExotic--;
			Out = TEXT("Bought Exotic Amber & Shell Beads (+15 Faith, +12 Morale, +8 Knowledge)!");
		}
		else if (ActionId == 5)
		{
			if (TS.StarMetalOre <= 0) { Out = TEXT("No Star-Metal Ore to sell."); return false; }
			TS.StarMetalOre--;
			Res->AddResource(Tr, EResourceType::Food, 80);
			Res->AddResource(Tr, EResourceType::Hides, 25);
			TS.Tools += 6.f;
			Out = TEXT("Sold 1 Star-Metal Ore to the Merchant Caravan (+80 Food, +25 Hides, +6 Tools)!");
		}
		else { Out = TEXT("Unknown merchant offer."); return false; }
		SocLogAt(Tribe, Out, ActiveCaravan.Pos);
		UE_LOG(LogTemp, Log, TEXT("[PTCaravan] merchant action=%d tribe=%d -> %s"), ActionId, Tribe, *Out);
		return true;
	}
	else
	{
		// SLAVER CARAVAN — STRICTLY ADULTS ONLY (!FamChild)
		if (ActionId == 10)
		{
			if (ActiveCaravan.ThrallsForSale <= 0) { Out = TEXT("No adult workers left for trade."); return false; }
			if (Res->GetAmount(Tr, EResourceType::Food) < 30 || Res->GetAmount(Tr, EResourceType::Hides) < 10) { Out = TEXT("Need 30 Food and 10 Hides."); return false; }
			int32 Pick = INDEX_NONE;
			for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
			{
				if (Agents[i].Tribe != Tribe && !Agents[i].bCaptive && IsEligibleAdultForCapture(i) && !FamChild(i))
				{
					Pick = i;
					break;
				}
			}
			if (Pick == INDEX_NONE) { Out = TEXT("No eligible adult worker available."); return false; }
			Res->RemoveResource(Tr, EResourceType::Food, 30);
			Res->RemoveResource(Tr, EResourceType::Hides, 10);
			const int8 OldTr = Agents[Pick].Tribe;
			Agents[Pick].Tribe = (int8)Tribe;
			Agents[Pick].bCaptive = true;
			Agents[Pick].Pos = ActiveCaravan.Pos + FVector(120.f, 0.f, 0.f);
			Agents[Pick].Pos.Z = GroundZ(Agents[Pick].Pos.X, Agents[Pick].Pos.Y);
			Agents[Pick].Target = Tribes[Tribe].Village;
			Soc[Pick].CaptiveStatus = EPTCaptiveStatus::Thrall;
			Soc[Pick].OriginTribe = OldTr;
			Soc[Pick].Obedience = 65.f;
			Soc[Pick].Unrest = 20.f;
			Soc[Pick].AssignedLabor = EPTCaptiveLabor::Hauling;
			ActiveCaravan.ThrallsForSale--;
			ActiveCaravan.bDealtWithSlaver = true;
			TS.CaptiveCount++;
			Out = FString::Printf(TEXT("Acquired adult thrall %s (-30 Food, -10 Hides)."), *Soc[Pick].Name);
		}
		else if (ActionId == 11)
		{
			int32 Pick = INDEX_NONE;
			for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
			{
				if (Agents[i].bAlive && Agents[i].Tribe == Tribe && Agents[i].bCaptive && IsEligibleAdultForCapture(i) && !FamChild(i))
				{
					Pick = i;
					break;
				}
			}
			if (Pick == INDEX_NONE) { Out = TEXT("No adult captive held to sell."); return false; }
			const FString CapName = Soc[Pick].Name;
			Agents[Pick].bAlive = false;
			Agents[Pick].bCaptive = false;
			Soc[Pick].CaptiveStatus = EPTCaptiveStatus::Free;
			TS.CaptiveCount = FMath::Max(0, TS.CaptiveCount - 1);
			Res->AddResource(Tr, EResourceType::Food, 55);
			Res->AddResource(Tr, EResourceType::Hides, 18);
			TS.Tools += 4.f;
			ActiveCaravan.bDealtWithSlaver = true;
			Out = FString::Printf(TEXT("Sold adult captive %s to the Slaver Caravan (+55 Food, +18 Hides, +4 Tools)."), *CapName);
		}
		else { Out = TEXT("Unknown slaver action."); return false; }

		if (Religion[FMath::Clamp(Tribe, 0, 3)] == 0)
		{
			TS.Faith = FMath::Clamp(TS.Faith - 8.f, 0.f, 100.f);
			TS.Morale = FMath::Clamp(TS.Morale - 6.f, 0.f, 100.f);
			TS.Heresy = FMath::Clamp(TS.Heresy + 5.f, 0.f, 100.f);
			Out += TEXT(" [Good-faith penalty: -8 Faith, -6 Morale]");
		}
		const int32 Viol = VerifyNoChildCaptives();
		SocLogAt(Tribe, Out, ActiveCaravan.Pos);
		UE_LOG(LogTemp, Log, TEXT("[PTCaravan] slaver action=%d tribe=%d childViolations=%d -> %s"), ActionId, Tribe, Viol, *Out);
		return true;
	}
}

void UPTEcosystemSubsystem::TriggerWildfire(int32 Tribe, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t)) return;

	PTClearMeshList(GPTFireFlames);
	PTClearMeshList(GPTFireSmokes);
	PTClearMeshList(GPTFireLogs);
	PTClearLightList(GPTFireLights);

	const FVector V = Tribes[t].Village;
	const FVector P = PTFindDrySpotNear(this, V, 860.f, 1250.f, -0.55f);
	ActiveDisaster = 1;
	DisasterPos = P;
	DisasterTimeLeft = 28.f;

	FRandomStream R(71923 + (int32)(P.X + P.Y));
	// Scorched ash bed on ground
	FVector AshP = P; AshP.Z = GroundZ(P.X, P.Y) + 2.f;
	if (UStaticMeshComponent* Ash = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Sphere.Sphere"), AshP, FRotator::ZeroRotator, FVector(760.f, 680.f, 10.f), TEXT("/Game/PrimalTribes/FX/S10/M_PT_AshMound.M_PT_AshMound"), false))
		GPTFireLogs.Add(Ash);

	// 16 dramatic crossed-plane animated roaring flames (M_PT_FireFlip, 130..250 cm tall!)
	for (int32 k = 0; k < 16; ++k)
	{
		const float Ang = k * 0.40f + R.FRandRange(-0.14f, 0.14f);
		const float Rad = (k < 4) ? R.FRandRange(25.f, 120.f) : R.FRandRange(130.f, 340.f);
		FVector FP = P + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		FP.Z = GroundZ(FP.X, FP.Y);
		PTSpawnFlameCross(this, GPTFireFlames, FP, R.FRandRange(115.f, 185.f), R.FRandRange(155.f, 265.f), R.FRandRange(0.f, 180.f));
	}
	// 6 rising smoke plumes
	for (int32 k = 0; k < 6; ++k)
	{
		const float Ang = k * 1.05f;
		const float Rad = R.FRandRange(50.f, 240.f);
		FVector SP = P + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		SP.Z = GroundZ(SP.X, SP.Y) + R.FRandRange(190.f, 310.f);
		if (UStaticMeshComponent* C = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/FX/SM_PT_SmokePuff.SM_PT_SmokePuff"),
			SP, FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), FVector(180.f, 180.f, 140.f),
			TEXT("/Game/PrimalTribes/FX/M_PT_Smoke.M_PT_Smoke"), false))
		{
			GPTFireSmokes.Add(C);
		}
	}
	// 10 charred fallen logs & firewood clusters
	for (int32 k = 0; k < 10; ++k)
	{
		const float Ang = k * 0.63f;
		const float Rad = R.FRandRange(45.f, 310.f);
		FVector LP = P + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		LP.Z = GroundZ(LP.X, LP.Y) + 14.f;
		const TCHAR* MPath = (k % 2 == 0) ? TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log") : TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Firewood.SM_PTI_Firewood");
		const FVector Sz = (k % 2 == 0) ? FVector(165.f, 28.f, 28.f) : FVector(110.f, 95.f, 45.f);
		if (UStaticMeshComponent* C = PTSpawnPropCm(this, MPath, LP, FRotator(R.FRandRange(-8.f, 8.f), R.FRandRange(0.f, 360.f), 0.f), Sz,
			TEXT("/Game/PrimalTribes/FX/S10/M_PT_Charred.M_PT_Charred"), true))
		{
			GPTFireLogs.Add(C);
		}
	}
	// 4 warm flickering orange-red firelight sources (160 cd — rich, vibrant, zero blowout)
	for (int32 k = 0; k < 4; ++k)
	{
		const float Ang = k * 1.57f;
		FVector LP = P + FVector(FMath::Cos(Ang) * 160.f, FMath::Sin(Ang) * 160.f, 0.f);
		LP.Z = GroundZ(LP.X, LP.Y) + 150.f;
		if (UPointLightComponent* L = PTSpawnLight(this, LP, FLinearColor(1.0f, 0.36f, 0.05f), 170.f, 1500.f))
			GPTFireLights.Add(L);
	}

	S2Sound(TEXT("SW_PT_CampfireLoop"), P, 1.25f);
	if (USoundBase* Snd = S2Snd(TEXT("SW_PT_UIToast"))) UGameplayStatics::PlaySound2D(GetWorld(), Snd, 0.9f);

	int32 Reacted = 0;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
	{
		FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Species != HumanSpecies || A.Tribe != t) continue;
		if (FamChild(i))
		{
			if (FVector::Dist2D(A.Pos, P) < 700.f) { A.Target = V; A.State = EPTCreatureState::Flee; }
			continue;
		}
		if (Reacted < 5 && !A.bCaptive)
		{
			const float Ang = Reacted * 1.15f + 0.4f;
			A.Pos = P + FVector(FMath::Cos(Ang) * 410.f, FMath::Sin(Ang) * 410.f, 0.f);
			A.Pos.Z = GroundZ(A.Pos.X, A.Pos.Y);
			A.Target = (Reacted < 3) ? P + FVector(FMath::Cos(Ang) * 310.f, FMath::Sin(Ang) * 310.f, 0.f) : V;
			A.bNear = true;
			++Reacted;
		}
	}

	int32 Damaged = 0;
	for (FPTSite& S : Sites)
	{
		if (S.Tribe == t && S.bDone && FVector::Dist2D(S.Pos, P) < 2800.f)
		{
			S.Condition = FMath::Max(38.f, S.Condition - R.FRandRange(8.f, 14.f));
			++Damaged;
		}
	}

	const FString Msg = FString::Printf(TEXT("DISASTER — Wildfire! A roaring brushfire erupts near camp (%d structures scorched — builders will repair)."), Damaged);
	SocLogAt(t, Msg, P);
	UE_LOG(LogTemp, Log, TEXT("[PTDisaster] wildfire tribe=%d pos=%s flames=%d damaged=%d childViolations=%d"),
		t, *P.ToCompactString(), GPTFireFlames.Num(), Damaged, VerifyNoChildCaptives());

	if (bFrameCamera)
		PTFrameCameraAt(this, P, 1350.f, 35.f);
}

void UPTEcosystemSubsystem::TriggerEarthquake(int32 Tribe, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t)) return;

	PTClearMeshList(GPTQuakeRocks);
	const FVector V = Tribes[t].Village;
	ActiveDisaster = 2;
	DisasterPos = V;
	DisasterTimeLeft = 18.f;
	QuakeShakeLeft = 4.5f;
	bGPTQuakeCamSaved = false;

	if (USoundBase* Th = S2Snd(TEXT("SW_PT_Thunder"))) UGameplayStatics::PlaySound2D(GetWorld(), Th, 1.0f, 0.65f);
	if (USoundBase* Dr = S2Snd(TEXT("SW_PT_SacrificeDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.9f, 0.62f);

	FRandomStream R(99412 + t * 31);
	for (int32 k = 0; k < 12; ++k)
	{
		const float Ang = k * 0.52f + R.FRandRange(-0.12f, 0.12f);
		const float Rad = R.FRandRange(340.f, 880.f);
		FVector RP = V + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		RP.Z = GroundZ(RP.X, RP.Y) + 18.f;
		if (WaterDepthAt(RP, RP.Z) > 2.f) continue;
		const TCHAR* MPath = (k % 2 == 0)
			? TEXT("/Game/PrimalTribes/Environment/PolyHaven/boulder_01/boulder_01.boulder_01")
			: TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09");
		const float W = R.FRandRange(105.f, 165.f);
		if (UStaticMeshComponent* C = PTSpawnPropCm(this, MPath, RP,
			FRotator(R.FRandRange(-18.f, 18.f), R.FRandRange(0.f, 360.f), R.FRandRange(-18.f, 18.f)),
			FVector(W, W * 0.85f, W * 0.72f), nullptr, true))
		{
			GPTQuakeRocks.Add(C);
		}
		if (k < 5)
		{
			if (UStaticMeshComponent* D = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/FX/SM_PT_SmokePuff.SM_PT_SmokePuff"),
				RP + FVector(0.f, 0.f, 65.f), FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), FVector(140.f, 140.f, 110.f),
				TEXT("/Game/PrimalTribes/FX/M_PT_Smoke.M_PT_Smoke"), false))
			{
				GPTQuakeRocks.Add(D);
			}
		}
	}

	int32 Worn = 0;
	for (FPTSite& S : Sites)
	{
		if (S.Tribe == t && S.bDone)
		{
			S.Condition = FMath::Max(42.f, S.Condition - R.FRandRange(6.f, 12.f));
			++Worn;
		}
	}

	const FString Msg = FString::Printf(TEXT("DISASTER — Earthquake! The valley shakes violently, tumbling boulders and wearing %d structures!"), Worn);
	SocLogAt(t, Msg, V);
	UE_LOG(LogTemp, Log, TEXT("[PTDisaster] earthquake tribe=%d debris=%d worn=%d childViolations=%d"),
		t, GPTQuakeRocks.Num(), Worn, VerifyNoChildCaptives());

	if (bFrameCamera)
		PTFrameCameraAt(this, V, 1750.f, 28.f);
}

void UPTEcosystemSubsystem::TriggerMeteorImpact(int32 Tribe, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t)) return;

	PTClearMeshList(GPTMeteorMeshes);
	PTClearMeshList(GPTMeteorFlames);
	PTClearLightList(GPTMeteorLights);

	const FVector V = Tribes[t].Village;
	const FVector P = PTFindDrySpotNear(this, V, 1050.f, 1480.f, -0.85f);
	bMeteorActive = true;
	MeteorCraterPos = P;
	MeteorOreRemaining = 6;

	if (USoundBase* Th = S2Snd(TEXT("SW_PT_Thunder"))) UGameplayStatics::PlaySound2D(GetWorld(), Th, 1.15f, 0.78f);
	if (USoundBase* Ht = S2Snd(TEXT("SW_PT_CombatHit"))) UGameplayStatics::PlaySound2D(GetWorld(), Ht, 1.0f, 0.70f);
	if (USoundBase* Dr = S2Snd(TEXT("SW_PT_SacrificeDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.95f, 0.65f);

	FRandomStream R(55109 + (int32)P.X);

	// 0) Wide scorched ash crater floor
	FVector AshP = P; AshP.Z = GroundZ(P.X, P.Y) + 2.f;
	if (UStaticMeshComponent* Ash = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Sphere.Sphere"), AshP, FRotator::ZeroRotator, FVector(640.f, 620.f, 12.f), TEXT("/Game/PrimalTribes/FX/S10/M_PT_AshMound.M_PT_AshMound"), false))
		GPTMeteorMeshes.Add(Ash);

	// 1) Outer crater rim: 16 large blackened boulders (135..205 cm!) forming a 520cm diameter crater ring
	for (int32 k = 0; k < 16; ++k)
	{
		const float Ang = k * (TWO_PI / 16.f) + R.FRandRange(-0.08f, 0.08f);
		const float Rad = R.FRandRange(225.f, 285.f);
		FVector BP = P + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		BP.Z = GroundZ(BP.X, BP.Y) + 26.f;
		const TCHAR* MPath = (k % 2 == 0)
			? TEXT("/Game/PrimalTribes/Environment/PolyHaven/boulder_01/boulder_01.boulder_01")
			: TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09");
		const float W = R.FRandRange(135.f, 200.f);
		if (UStaticMeshComponent* C = PTSpawnPropCm(this, MPath, BP,
			FRotator(R.FRandRange(-20.f, 20.f), FMath::RadiansToDegrees(Ang), R.FRandRange(-15.f, 15.f)),
			FVector(W, W * 0.85f, W * 0.72f),
			(k % 3 == 0) ? TEXT("/Game/PrimalTribes/FX/S10/M_PT_Ash.M_PT_Ash") : TEXT("/Game/PrimalTribes/FX/S10/M_PT_Charred.M_PT_Charred"), true))
		{
			GPTMeteorMeshes.Add(C);
		}
	}

	// 2) Dramatic central Star-Metal core rock (200 cm!) + 5 tall jagged metallic ore shards
	FVector CoreP = P; CoreP.Z = GroundZ(P.X, P.Y) + 52.f;
	if (UStaticMeshComponent* Core = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09"),
		CoreP, FRotator(16.f, 38.f, -10.f), FVector(205.f, 185.f, 165.f),
		TEXT("/Game/PrimalTribes/FX/S10/M_PT_Charred.M_PT_Charred"), true))
	{
		GPTMeteorMeshes.Add(Core);
	}
	for (int32 k = 0; k < 5; ++k)
	{
		const float Ang = k * (TWO_PI / 5.f);
		FVector SP = P + FVector(FMath::Cos(Ang) * 95.f, FMath::Sin(Ang) * 95.f, 0.f);
		SP.Z = GroundZ(SP.X, SP.Y) + 46.f;
		if (UStaticMeshComponent* Shard = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"),
			SP, FRotator(28.f, FMath::RadiansToDegrees(Ang), 12.f), FVector(70.f, 65.f, 155.f),
			TEXT("/Game/PrimalTribes/FX/S10/M_PT_Charred.M_PT_Charred"), true))
		{
			GPTMeteorMeshes.Add(Shard);
		}
	}

	// 3) Animated rim flames & rising smoke + balanced cyan-violet & molten glow lights (180..260 cd, zero blowout!)
	for (int32 k = 0; k < 6; ++k)
	{
		const float Ang = k * (TWO_PI / 6.f) + 0.25f;
		const float Rad = (k < 2) ? 65.f : 175.f;
		FVector FP = P + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
		FP.Z = GroundZ(FP.X, FP.Y);
		PTSpawnFlameCross(this, GPTMeteorFlames, FP, 95.f, 135.f, FMath::RadiansToDegrees(Ang));
	}
	for (int32 k = 0; k < 3; ++k)
	{
		FVector SP = P + FVector((k - 1) * 75.f, (k % 2 == 0 ? 45.f : -50.f), 0.f);
		SP.Z = GroundZ(SP.X, SP.Y) + 185.f + k * 45.f;
		if (UStaticMeshComponent* Sm = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/FX/SM_PT_SmokePuff.SM_PT_SmokePuff"),
			SP, FRotator(0.f, k * 110.f, 0.f), FVector(155.f, 155.f, 125.f),
			TEXT("/Game/PrimalTribes/FX/M_PT_Smoke.M_PT_Smoke"), false))
		{
			GPTMeteorMeshes.Add(Sm);
		}
	}
	if (UPointLightComponent* CyanL = PTSpawnLight(this, CoreP + FVector(0.f, 0.f, 130.f), FLinearColor(0.15f, 0.78f, 1.0f), 260.f, 1500.f))
		GPTMeteorLights.Add(CyanL);
	if (UPointLightComponent* VioletL = PTSpawnLight(this, CoreP + FVector(90.f, -70.f, 95.f), FLinearColor(0.68f, 0.22f, 1.0f), 190.f, 1200.f))
		GPTMeteorLights.Add(VioletL);
	if (UPointLightComponent* MoltenL = PTSpawnLight(this, CoreP + FVector(-95.f, 80.f, 85.f), FLinearColor(1.0f, 0.34f, 0.05f), 160.f, 1200.f))
		GPTMeteorLights.Add(MoltenL);

	const FString Msg = TEXT("METEOR IMPACT! A falling star tears across the sky and gouges a glowing Star-Metal crater near camp! Harvest the ore to forge Tier 4 Star-Metal Weapons!");
	SocLogAt(t, Msg, P);
	UE_LOG(LogTemp, Log, TEXT("[PTMeteor] crater spawned tribe=%d pos=%s ore=%d childViolations=%d"),
		t, *P.ToCompactString(), MeteorOreRemaining, VerifyNoChildCaptives());

	if (bFrameCamera)
		PTFrameCameraAt(this, P, 1280.f, 38.f);
}

bool UPTEcosystemSubsystem::HarvestStarMetal(int32 Tribe, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	if (!bMeteorActive || MeteorOreRemaining <= 0) { Out = TEXT("No Star-Metal ore left in the crater."); return false; }
	const int32 Gain = FMath::Min(2, MeteorOreRemaining);
	MeteorOreRemaining -= Gain;
	TSoc[Tribe].StarMetalOre += Gain;
	S2Sound(TEXT("SW_PT_WorkChop"), MeteorCraterPos, 0.9f);
	Out = FString::Printf(TEXT("Harvested +%d Star-Metal Ore from the glowing crater (Stockpile: %d Ore, %d left in crater)."),
		Gain, TSoc[Tribe].StarMetalOre, MeteorOreRemaining);
	SocLogAt(Tribe, Out, MeteorCraterPos);
	UE_LOG(LogTemp, Log, TEXT("[PTMeteor] harvest tribe=%d ore=%d remaining=%d"), Tribe, TSoc[Tribe].StarMetalOre, MeteorOreRemaining);
	return true;
}

bool UPTEcosystemSubsystem::ForgeStarMetalWeapon(int32 Tribe, FString& Out)
{
	if (!TSoc.IsValidIndex(Tribe) || !Tribes.IsValidIndex(Tribe)) { Out = TEXT("Invalid tribe."); return false; }
	FPTTribeSoc& TS = TSoc[Tribe];
	if (TS.StarMetalOre < 2) { Out = TEXT("Need 2 Star-Metal Ore to forge a Star-Metal Weapon."); return false; }
	TS.StarMetalOre -= 2;
	TS.StarMetalWeapons++;
	TS.TribeToolTier = 4;

	int32 Equipped = 0;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num() && Equipped < 6; ++i)
	{
		if (Agents[i].bAlive && Agents[i].Species == HumanSpecies && Agents[i].Tribe == Tribe && !Agents[i].bCaptive && !FamChild(i))
		{
			if (Soc[i].ToolTier < 4)
			{
				Soc[i].ToolTier = 4;
				Soc[i].ToolDurability = 100.f;
				++Equipped;
			}
		}
	}
	if (USoundBase* Snd = S2Snd(TEXT("SW_PT_BuildPlace"))) UGameplayStatics::PlaySound2D(GetWorld(), Snd, 0.95f);
	if (USoundBase* Tst = S2Snd(TEXT("SW_PT_UIToast"))) UGameplayStatics::PlaySound2D(GetWorld(), Tst, 0.85f);

	Out = FString::Printf(TEXT("Forged Legendary Star-Metal Weapon #%d! Tribe reached Tier 4: Star-Metal (+35%% Combat & Megafauna Hunt strength)!"), TS.StarMetalWeapons);
	SocLogAt(Tribe, Out, bMeteorActive ? MeteorCraterPos : Tribes[Tribe].Village);
	UE_LOG(LogTemp, Log, TEXT("[PTMeteor] forged tribe=%d weapons=%d tier=%s equippedAdults=%d childViolations=%d"),
		Tribe, TS.StarMetalWeapons, PTToolTierName(TS.TribeToolTier), Equipped, VerifyNoChildCaptives());
	return true;
}

float UPTEcosystemSubsystem::StarMetalCombatBonus(int32 Tribe) const
{
	return (TSoc.IsValidIndex(Tribe) && TSoc[Tribe].StarMetalWeapons > 0) ? 0.35f : 0.f;
}

void UPTEcosystemSubsystem::AdvCaravanDisasterMeteorTick(float Dt)
{
	if (Dt <= 0.f || Dt > 1.f) return;
	GPTCDMAnimT += Dt;
	AdvWarfareNeolithicFestivalTick(Dt);

	if (ActiveCaravan.bActive)
	{
		ActiveCaravan.DaysLeft -= Dt / 180.f;
		if (UPointLightComponent* L = GPTCaravanLight.Get())
			L->SetIntensity(115.f + 22.f * FMath::Sin(GPTCDMAnimT * 7.5f));
		if (ActiveCaravan.DaysLeft <= 0.f)
		{
			ActiveCaravan.bActive = false;
			PTClearMeshList(GPTCaravanMeshes);
			if (UPointLightComponent* L = GPTCaravanLight.Get()) { L->DestroyComponent(); GPTCaravanLight = nullptr; }
		}
	}

	if (ActiveDisaster == 1)
	{
		DisasterTimeLeft -= Dt;
		for (int32 k = 0; k < GPTFireLights.Num(); ++k)
		{
			if (UPointLightComponent* L = GPTFireLights[k].Get())
				L->SetIntensity(165.f + 40.f * FMath::Sin(GPTCDMAnimT * (10.f + k * 2.1f)));
		}
		if (DisasterTimeLeft <= 0.f)
		{
			ActiveDisaster = 0;
			PTClearMeshList(GPTFireFlames);
			PTClearMeshList(GPTFireSmokes);
			PTClearMeshList(GPTFireLogs);
			PTClearLightList(GPTFireLights);
		}
	}

	if (QuakeShakeLeft > 0.f && GetWorld())
	{
		QuakeShakeLeft = FMath::Max(0.f, QuakeShakeLeft - Dt);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (APawn* Pn = PC->GetPawn())
			{
				if (!bGPTQuakeCamSaved) { GPTQuakeCamBase = Pn->GetActorLocation(); bGPTQuakeCamSaved = true; }
				const float Amp = 32.f * (QuakeShakeLeft / 4.5f);
				const FVector Jitter(FMath::Sin(GPTCDMAnimT * 43.f) * Amp, FMath::Cos(GPTCDMAnimT * 37.f) * Amp, 0.f);
				Pn->SetActorLocation(QuakeShakeLeft > 0.f ? (GPTQuakeCamBase + Jitter) : GPTQuakeCamBase);
				if (QuakeShakeLeft <= 0.f) bGPTQuakeCamSaved = false;
			}
		}
	}
	if (ActiveDisaster == 2)
	{
		DisasterTimeLeft -= Dt;
		if (DisasterTimeLeft <= 0.f)
		{
			ActiveDisaster = 0;
			PTClearMeshList(GPTQuakeRocks);
		}
	}

	if (bMeteorActive)
	{
		for (int32 k = 0; k < GPTMeteorLights.Num(); ++k)
		{
			if (UPointLightComponent* L = GPTMeteorLights[k].Get())
			{
				const float BaseI = (k == 0) ? 250.f : (k == 1 ? 185.f : 155.f);
				L->SetIntensity(BaseI + 45.f * FMath::Sin(GPTCDMAnimT * (4.5f + k * 2.1f)));
			}
		}
		GPTCDMDayAcc += Dt;
		if (GPTCDMDayAcc >= 60.f && MeteorOreRemaining > 0)
		{
			GPTCDMDayAcc = 0.f;
			FString Dummy;
			HarvestStarMetal(FMath::Clamp(UITribe, 0, FMath::Max(0, Tribes.Num() - 1)), Dummy);
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPTCaravanDemoCmd(
	TEXT("pt.caravan.demo"),
	TEXT("pt.caravan.demo <0 merchant|1 slaver>: spawn caravan near camp, frame 3D camp, and open Tribes/Caravan trade UI"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const bool bSlaver = A.Num() > 0 && FCString::Atoi(*A[0]) != 0;
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			if (bSlaver && E->TSoc.IsValidIndex(t) && E->TSoc[t].CaptiveCount == 0)
				E->TestSetupCaptives(t, 1);
			E->SpawnCaravan(t, bSlaver, true);
			E->UIPanel = 6;
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTDisasterDemoCmd(
	TEXT("pt.disaster.demo"),
	TEXT("pt.disaster.demo <wildfire|quake>: trigger an acute natural disaster near camp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			const FString Kind = A.Num() > 0 ? A[0].ToLower() : FString(TEXT("wildfire"));
			E->UIPanel = 0;
			if (Kind.StartsWith(TEXT("q")) || Kind.StartsWith(TEXT("e")))
				E->TriggerEarthquake(t, true);
			else
				E->TriggerWildfire(t, true);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTMeteorDemoCmd(
	TEXT("pt.meteor.demo"),
	TEXT("pt.meteor.demo: spawn glowing 3D meteor crater near camp, harvest Star-Metal ore, forge Tier 4 Star-Metal weapon, and frame crater"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			E->UIPanel = 0;
			E->TriggerMeteorImpact(t, true);
			FString Out1, Out2;
			E->HarvestStarMetal(t, Out1);
			E->ForgeStarMetalWeapon(t, Out2);
		}
	}));

// ==================== 19 Dec: Timber Palisades, Adult Chieftain Duels, Warband Raids, Neolithic Farming/Livestock/Pottery, Solstice Festivals & Ancestral Boons ====================
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTDuelMeshes;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTDuelLights;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTFestMeshes;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTFestLights;
static TArray<TWeakObjectPtr<UStaticMeshComponent>> GPTBldExtraMeshes;
static TArray<TWeakObjectPtr<USkeletalMeshComponent>> GPTBldExtraSkels;
static TArray<TWeakObjectPtr<UPointLightComponent>> GPTBldExtraLights;
static int32 GPTLastSyncedSiteHash = -1;
static float GPTNewSysAnimT = 0.f;
static float GPTNewSysSyncAcc = 0.f;

static void PTClearSkelList(TArray<TWeakObjectPtr<USkeletalMeshComponent>>& Arr)
{
	for (auto& W : Arr) if (USkeletalMeshComponent* C = W.Get()) C->DestroyComponent();
	Arr.Reset();
}

static USkeletalMeshComponent* PTSpawnAnimalProp(UPTEcosystemSubsystem* E, const TCHAR* SkelPath, const FVector& Pos, float YawDeg, float ScaleMul)
{
	if (!E || !E->Visuals) return nullptr;
	USkeletalMesh* SM = LoadObject<USkeletalMesh>(nullptr, SkelPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!SM) return nullptr;
	USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(E->Visuals);
	C->SetupAttachment(E->Visuals->GetRootComponent());
	C->SetSkeletalMesh(SM);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(true);
	C->SetWorldTransform(FTransform(FRotator(0.f, YawDeg, 0.f), Pos, FVector(ScaleMul)));
	C->RegisterComponent();
	return C;
}

float UPTEcosystemSubsystem::PalisadeDefenseBonus(int32 Tribe) const
{
	return FMath::Min(0.45f, (float)CountBuildings(Tribe, PTB_Palisade) * 0.15f);
}

float UPTEcosystemSubsystem::AncestralHuntBonus(int32 Tribe) const
{
	return (TSoc.IsValidIndex(Tribe) && TSoc[Tribe].ActiveAncestralBoon == 2) ? 0.20f : 0.f;
}

float UPTEcosystemSubsystem::AncestralHarvestBonus(int32 Tribe) const
{
	return (TSoc.IsValidIndex(Tribe) && TSoc[Tribe].ActiveAncestralBoon == 3) ? 0.25f : 0.f;
}

void UPTEcosystemSubsystem::SyncNewBuildingProps()
{
	S2RebuildSites();
	if (!Visuals) return;
	PTClearMeshList(GPTBldExtraMeshes);
	PTClearSkelList(GPTBldExtraSkels);
	PTClearLightList(GPTBldExtraLights);

	const int32 SeasonIdx = Time ? (int32)Time->GetSeason() : 1; // 0 Spring, 1 Summer, 2 Autumn, 3 Winter
	for (int32 si = 0; si < Sites.Num(); ++si)
	{
		const FPTSite& S = Sites[si];
		if (!S.bDone) continue;
		const FRotator BaseRot(0.f, S.Yaw, 0.f);
		auto LocalToWorld = [&](const FVector& Off) -> FVector {
			FVector W = S.Pos + BaseRot.RotateVector(FVector(Off.X, Off.Y, 0.f));
			W.Z = GroundZ(W.X, W.Y) + Off.Z;
			return W;
		};

		if (S.Type == PTB_Palisade)
		{
			// Glowing defensive fire brazier behind the timber palisade wall
			const FVector FP = LocalToWorld(FVector(0.f, 78.f, 22.f));
			PTSpawnFlameCross(this, GPTBldExtraMeshes, FP, 68.f, 95.f, S.Yaw + 20.f);
			if (UPointLightComponent* L = PTSpawnLight(this, FP + FVector(0.f, 0.f, 55.f), FLinearColor(1.f, 0.56f, 0.18f), 145.f, 650.f))
				GPTBldExtraLights.Add(L);
		}
		else if (S.Type == PTB_GrainPlot)
		{
			// Tilled dark soil bed + lush seasonal grain/grass rows
			const FVector BedP = LocalToWorld(FVector(0.f, 0.f, 4.f));
			if (UStaticMeshComponent* Bed = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Cube.Cube"), BedP, BaseRot, FVector(395.f, 325.f, 10.f), TEXT("/Game/PrimalTribes/Huts/MI_HutDirt.MI_HutDirt"), false))
				GPTBldExtraMeshes.Add(Bed);
			const float GrowthZ = (SeasonIdx == 3) ? 28.f : (SeasonIdx == 2 ? 96.f : 74.f);
			const TCHAR* CropMat = (SeasonIdx == 3) ? TEXT("/Game/PrimalTribes/FX/S10/M_PT_Ash.M_PT_Ash")
				: TEXT("/Game/PrimalTribes/Environment/PolyHaven/grass_medium_01/MI_grass_medium_01.MI_grass_medium_01");
			for (int32 r = -2; r <= 2; ++r)
			{
				const FVector FurrowP = LocalToWorld(FVector(0.f, r * 58.f, 9.f));
				if (UStaticMeshComponent* Row = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Cube.Cube"), FurrowP, BaseRot, FVector(365.f, 24.f, 12.f), TEXT("/Game/PrimalTribes/Huts/MI_HutDirt.MI_HutDirt"), false))
					GPTBldExtraMeshes.Add(Row);
				for (int32 c = -3; c <= 3; ++c)
				{
					const FVector GP = LocalToWorld(FVector(c * 52.f, r * 58.f, GrowthZ * 0.42f));
					if (UStaticMeshComponent* Stalk = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/S8/SM_PT_GrassSheaf.SM_PT_GrassSheaf"), GP, FRotator(0.f, S.Yaw + (r * 37 + c * 53), 0.f), FVector(46.f, 46.f, GrowthZ), SeasonIdx == 2 ? nullptr : CropMat, true))
						GPTBldExtraMeshes.Add(Stalk);
				}
			}
		}
		else if (S.Type == PTB_LivestockPen)
		{
			// Water trough fill + domesticated herd animals standing inside the fenced corral
			const FVector DirtP = LocalToWorld(FVector(0.f, 0.f, 2.f));
			if (UStaticMeshComponent* Dirt = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Cube.Cube"), DirtP, BaseRot, FVector(490.f, 385.f, 6.f), TEXT("/Game/PrimalTribes/Huts/MI_HutDirt.MI_HutDirt"), false))
				GPTBldExtraMeshes.Add(Dirt);
			if (USkeletalMeshComponent* A1 = PTSpawnAnimalProp(this, TEXT("/Game/PrimalTribes/Animals/Aurochs/SK_Aurochs.SK_Aurochs"), LocalToWorld(FVector(-65.f, -20.f, 0.f)), S.Yaw + 28.f, 0.88f))
				GPTBldExtraSkels.Add(A1);
			if (USkeletalMeshComponent* A2 = PTSpawnAnimalProp(this, TEXT("/Game/PrimalTribes/Animals/Aurochs/SK_Aurochs.SK_Aurochs"), LocalToWorld(FVector(85.f, 35.f, 0.f)), S.Yaw - 135.f, 0.82f))
				GPTBldExtraSkels.Add(A2);
			if (USkeletalMeshComponent* B1 = PTSpawnAnimalProp(this, TEXT("/Game/PrimalTribes/Animals/Boar/SK_Boar.SK_Boar"), LocalToWorld(FVector(25.f, -85.f, 0.f)), S.Yaw + 110.f, 0.95f))
				GPTBldExtraSkels.Add(B1);
		}
		else if (S.Type == PTB_PotteryKiln)
		{
			// Stone-and-clay domed hearth kiln, glowing M_PT_FireFlip coals (160 cd), terracotta pots & rising smoke
			const FVector DomeP = LocalToWorld(FVector(0.f, 0.f, 62.f));
			if (UStaticMeshComponent* Dome = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Hearth_Nean.SM_PTI_Hearth_Nean"), DomeP, BaseRot, FVector(195.f, 195.f, 138.f), nullptr, true))
				GPTBldExtraMeshes.Add(Dome);
			const FVector CapP = LocalToWorld(FVector(0.f, 0.f, 138.f));
			if (UStaticMeshComponent* Cap = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Sphere.Sphere"), CapP, BaseRot, FVector(142.f, 142.f, 92.f), TEXT("/Game/PrimalTribes/Interiors/MI_SM_PTI_ClayPot_Store.MI_SM_PTI_ClayPot_Store"), true))
				GPTBldExtraMeshes.Add(Cap);
			// Stacked terracotta pots & fine jars
			const FVector PotOffs[5] = { FVector(135.f, -90.f, 36.f), FVector(172.f, -40.f, 30.f), FVector(122.f, -15.f, 28.f), FVector(-120.f, 88.f, 34.f), FVector(-165.f, 52.f, 26.f) };
			const TCHAR* PotMeshes[5] = {
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Store.SM_PTI_ClayPot_Store"),
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Cook.SM_PTI_ClayPot_Cook"),
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Fine_Jar.SM_PTI_Basket_Fine_Jar"),
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Store.SM_PTI_ClayPot_Store"),
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Cook.SM_PTI_ClayPot_Cook")
			};
			for (int32 p = 0; p < 5; ++p)
			{
				if (UStaticMeshComponent* Pot = PTSpawnPropCm(this, PotMeshes[p], LocalToWorld(PotOffs[p]), FRotator(0.f, S.Yaw + p * 65.f, 0.f), FVector(52.f, 52.f, 68.f), nullptr, true))
					GPTBldExtraMeshes.Add(Pot);
			}
			// Glowing kiln mouth flames + balanced 160 cd warm point light + smoke puff
			const FVector MouthP = LocalToWorld(FVector(0.f, -88.f, 22.f));
			PTSpawnFlameCross(this, GPTBldExtraMeshes, MouthP, 72.f, 92.f, S.Yaw);
			if (UPointLightComponent* L = PTSpawnLight(this, MouthP + FVector(0.f, -20.f, 45.f), FLinearColor(1.f, 0.48f, 0.14f), 160.f, 780.f))
				GPTBldExtraLights.Add(L);
			if (UStaticMeshComponent* Smk = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/FX/SM_PT_SmokePuff.SM_PT_SmokePuff"), LocalToWorld(FVector(0.f, 0.f, 235.f)), BaseRot, FVector(120.f, 120.f, 175.f), TEXT("/Game/PrimalTribes/FX/M_PT_Smoke.M_PT_Smoke"), false))
				GPTBldExtraMeshes.Add(Smk);
		}
		else if (S.Type == PTB_RockArt)
		{
			// Standing megalith slab displaying /Game/PrimalTribes/FX/M_PT_RockArtUV ochre mural, ochre bowls & twin flickering torches
			const FVector SlabP = LocalToWorld(FVector(0.f, 22.f, 138.f));
			if (UStaticMeshComponent* Backing = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09"), LocalToWorld(FVector(0.f, 48.f, 125.f)), BaseRot, FVector(280.f, 115.f, 285.f), nullptr, true))
				GPTBldExtraMeshes.Add(Backing);
			if (UStaticMeshComponent* Mural = PTSpawnPropCm(this, TEXT("/Engine/BasicShapes/Cube.Cube"), SlabP, BaseRot, FVector(235.f, 24.f, 225.f), TEXT("/Game/PrimalTribes/FX/M_PT_RockArtUV.M_PT_RockArtUV"), true))
				GPTBldExtraMeshes.Add(Mural);
			// Ochre pigment bowls
			if (UStaticMeshComponent* B1 = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Cook.SM_PTI_ClayPot_Cook"), LocalToWorld(FVector(-62.f, -92.f, 22.f)), BaseRot, FVector(46.f, 46.f, 42.f), nullptr, true))
				GPTBldExtraMeshes.Add(B1);
			if (UStaticMeshComponent* B2 = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Cook.SM_PTI_ClayPot_Cook"), LocalToWorld(FVector(58.f, -96.f, 22.f)), BaseRot, FVector(42.f, 42.f, 38.f), nullptr, true))
				GPTBldExtraMeshes.Add(B2);
			// Twin flickering torches flanking the megalith
			for (int32 sd = -1; sd <= 1; sd += 2)
			{
				const FVector TP = LocalToWorld(FVector(sd * 165.f, -95.f, 162.f));
				PTSpawnFlameCross(this, GPTBldExtraMeshes, TP, 52.f, 76.f, S.Yaw + sd * 30.f);
				if (UPointLightComponent* L = PTSpawnLight(this, TP + FVector(0.f, 0.f, 35.f), FLinearColor(1.f, 0.58f, 0.20f), 145.f, 680.f))
					GPTBldExtraLights.Add(L);
			}
		}
	}
}

bool UPTEcosystemSubsystem::LaunchChieftainDuel(int32 Tribe, int32 RivalTribe, FString& Out, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) { Out = TEXT("Invalid tribe."); return false; }
	int32 r = RivalTribe;
	if (!Tribes.IsValidIndex(r) || r == t) r = (t + 1) % FMath::Max(1, Tribes.Num());
	if (r == t) { Out = TEXT("No rival tribe available."); return false; }

	// STRICT ADULTS ONLY: find strongest alive adult champion from each tribe (!FamChild)
	int32 MyChamp = INDEX_NONE, RivalChamp = INDEX_NONE;
	float BestMy = -1.f, BestRival = -1.f;
	int32 ChildViolations = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!Agents[i].bAlive || !Species.IsValidIndex(Agents[i].Species) || !Species[Agents[i].Species]->bIsHuman) continue;
		if (FamChild(i)) continue; // strict adult-only gate
		if (Agents[i].bCaptive) continue;
		const float Score = CombatBonus(i) + (Soc.IsValidIndex(i) && Soc[i].Job == EPTJob::Hunter ? 0.25f : 0.f);
		if (Agents[i].Tribe == t && Score > BestMy) { BestMy = Score; MyChamp = i; }
		else if (Agents[i].Tribe == r && Score > BestRival) { BestRival = Score; RivalChamp = i; }
	}
	if (MyChamp == INDEX_NONE) { Out = TEXT("No eligible adult champion available."); return false; }
	if (FamChild(MyChamp) || (RivalChamp != INDEX_NONE && FamChild(RivalChamp))) { ++ChildViolations; return false; }

	PTClearMeshList(GPTDuelMeshes);
	PTClearLightList(GPTDuelLights);

	const FVector V = Tribes[t].Village;
	const FVector RingPos = PTFindDrySpotNear(this, V, 1150.f, 1550.f, 0.45f);
	DuelRingPos = RingPos;
	bDuelActive = true;
	DuelTimeLeft = 45.f;

	// Build torchlit stone duel ring + war stakes + 4 M_PT_FireFlip torches (150 cd)
	for (int32 k = 0; k < 16; ++k)
	{
		const float A = k * 2.f * PI / 16.f;
		FVector SP = RingPos + FVector(FMath::Cos(A) * 285.f, FMath::Sin(A) * 285.f, 0.f);
		SP.Z = GroundZ(SP.X, SP.Y) + 14.f;
		if (UStaticMeshComponent* St = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"), SP, FRotator(0.f, FMath::RadiansToDegrees(A), 0.f), FVector(52.f, 44.f, 34.f), nullptr, true))
			GPTDuelMeshes.Add(St);
	}
	for (int32 k = 0; k < 4; ++k)
	{
		const float A = (k + 0.5f) * 0.5f * PI;
		FVector TP = RingPos + FVector(FMath::Cos(A) * 320.f, FMath::Sin(A) * 320.f, 0.f);
		TP.Z = GroundZ(TP.X, TP.Y);
		if (UStaticMeshComponent* PostC = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), TP + FVector(0.f, 0.f, 88.f), FRotator(90.f, 0.f, 0.f), FVector(180.f, 18.f, 18.f), nullptr, true))
			GPTDuelMeshes.Add(PostC);
		PTSpawnFlameCross(this, GPTDuelMeshes, TP + FVector(0.f, 0.f, 175.f), 58.f, 86.f, k * 45.f);
		if (UPointLightComponent* L = PTSpawnLight(this, TP + FVector(0.f, 0.f, 210.f), FLinearColor(1.f, 0.56f, 0.18f), 155.f, 750.f))
			GPTDuelLights.Add(L);
	}
	FVector Spk1 = RingPos + FVector(340.f, 0.f, 0.f); Spk1.Z = GroundZ(Spk1.X, Spk1.Y) + 90.f;
	if (UStaticMeshComponent* Sk1 = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"), Spk1, FRotator(0.f, 180.f, 0.f), FVector(65.f, 65.f, 195.f), nullptr, true))
		GPTDuelMeshes.Add(Sk1);
	FVector Spk2 = RingPos + FVector(-340.f, 0.f, 0.f); Spk2.Z = GroundZ(Spk2.X, Spk2.Y) + 90.f;
	if (UStaticMeshComponent* Sk2 = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SpearsLeaning.SM_PTI_SpearsLeaning"), Spk2, FRotator::ZeroRotator, FVector(65.f, 65.f, 210.f), nullptr, true))
		GPTDuelMeshes.Add(Sk2);

	// Position the two adult champions facing each other inside the ring
	auto PlaceFighter = [&](int32 Idx, const FVector& P, float YawDeg) {
		FVector W = P; W.Z = GroundZ(W.X, W.Y);
		Agents[Idx].Pos = W; Agents[Idx].Target = W; Agents[Idx].Yaw = YawDeg;
	};
	PlaceFighter(MyChamp, RingPos + FVector(-115.f, 0.f, 0.f), 0.f);
	if (RivalChamp != INDEX_NONE) PlaceFighter(RivalChamp, RingPos + FVector(115.f, 0.f, 0.f), 180.f);

	// Bring up to 4 adult spectators around the outside of the ring (never children!)
	int32 Spec = 0;
	for (int32 i = 0; i < Agents.Num() && Spec < 4; ++i)
	{
		if (i == MyChamp || i == RivalChamp || !Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive) continue;
		if (FamChild(i)) continue;
		const float A = -0.8f + Spec * 0.55f;
		FVector SP = RingPos + FVector(FMath::Cos(A) * 390.f, FMath::Sin(A) * 390.f, 0.f);
		SP.Z = GroundZ(SP.X, SP.Y);
		Agents[i].Pos = SP; Agents[i].Target = SP; Agents[i].Yaw = FMath::RadiansToDegrees(FMath::Atan2(RingPos.Y - SP.Y, RingPos.X - SP.X));
		++Spec;
	}

	const bool bWin = (BestMy * 1.15f >= BestRival);
	const ETribe Tr = Tribes[t].Tribe;
	if (bWin)
	{
		if (Res)
		{
			Res->AddResource(Tr, EResourceType::Food, 45);
			Res->AddResource(Tr, EResourceType::Hides, 15);
		}
		TSoc[t].Tools += 4.f;
		TSoc[t].Faith = FMath::Min(100.f, TSoc[t].Faith + 10.f); TSoc[t].Morale = FMath::Min(100.f, TSoc[t].Morale + 10.f);
		TSoc[t].Devotion = FMath::Min(500.f, TSoc[t].Devotion + 15.f);
		for (int32 i = 0; i < Agents.Num(); ++i)
			if (Agents[i].bAlive && Agents[i].Tribe == t) if (Soc.IsValidIndex(i)) Soc[i].Morale = FMath::Min(100.f, Soc[i].Morale + 10.f);
		Out = FString::Printf(TEXT("Chieftain Duel WON! Adult champion triumphed over %s: +45 Food, +15 Hides, +4 Tools, +10 Morale."), GAdvTribeNames[FMath::Clamp((int32)Tribes[r].Tribe, 0, 3)]);
	}
	else
	{
		Out = FString::Printf(TEXT("Chieftain Duel fought fiercely against %s champion; honor held."), GAdvTribeNames[FMath::Clamp((int32)Tribes[r].Tribe, 0, 3)]);
	}

	{ extern void PTTrackAudio(const TCHAR* Key);
	  if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.85f);
	  S2Sound(TEXT("SW_PT_CombatHit"), RingPos, 0.90f);
	  PTTrackAudio(TEXT("drum")); PTTrackAudio(TEXT("combat")); }
	SocLogAt(t, Out, RingPos);
	UE_LOG(LogTemp, Log, TEXT("[PTWarfare] ChieftainDuel tribe=%d rival=%d myChamp=%d rivalChamp=%d win=%d childViolations=%d"), t, r, MyChamp, RivalChamp, bWin ? 1 : 0, ChildViolations);
	if (bFrameCamera) PTFrameCameraAt(this, RingPos + FVector(-140.f, -260.f, 0.f), 2050.f, 35.f);
	return true;
}

bool UPTEcosystemSubsystem::LaunchWarbandRaid(int32 Tribe, int32 RivalTribe, FString& Out, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) { Out = TEXT("Invalid tribe."); return false; }
	int32 r = RivalTribe;
	if (!Tribes.IsValidIndex(r) || r == t) r = (t + 1) % FMath::Max(1, Tribes.Num());
	if (r == t) { Out = TEXT("No rival tribe to raid."); return false; }

	// STRICT ADULTS ONLY: gather up to 6 alive adult warriors (!FamChild)
	TArray<int32> Warriors;
	int32 ChildViolations = 0;
	for (int32 i = 0; i < Agents.Num() && Warriors.Num() < 6; ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive) continue;
		if (!Species.IsValidIndex(Agents[i].Species) || !Species[Agents[i].Species]->bIsHuman) continue;
		if (FamChild(i)) continue; // strict adult-only gate
		Warriors.Add(i);
	}
	for (int32 WIdx : Warriors) if (FamChild(WIdx)) ++ChildViolations;
	if (Warriors.Num() == 0 || ChildViolations > 0) { Out = TEXT("No eligible adult warriors available for a warband raid."); return false; }

	float AvgBonus = 0.f;
	for (int32 WIdx : Warriors) AvgBonus += CombatBonus(WIdx);
	AvgBonus /= (float)Warriors.Num();

	const FVector RivalPos = Tribes[r].Village;
	const FVector Dir = (RivalPos - Tribes[t].Village).GetSafeNormal2D();
	for (int32 k = 0; k < Warriors.Num(); ++k)
	{
		const int32 WIdx = Warriors[k];
		const FVector Dest = Tribes[t].Village + Dir * 1450.f + FVector(-Dir.Y, Dir.X, 0.f) * ((k - 2.5f) * 110.f);
		Agents[WIdx].Target = FVector(Dest.X, Dest.Y, GroundZ(Dest.X, Dest.Y));
		Agents[WIdx].Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	}

	const int32 FoodLoot = FMath::RoundToInt(35.f * AvgBonus);
	const int32 HideLoot = FMath::RoundToInt(14.f * AvgBonus);
	const int32 WoodLoot = FMath::RoundToInt(8.f * AvgBonus);
	const ETribe Tr = Tribes[t].Tribe;
	if (Res)
	{
		Res->AddResource(Tr, EResourceType::Food, FoodLoot);
		Res->AddResource(Tr, EResourceType::Hides, HideLoot);
		Res->AddResource(Tr, EResourceType::Wood, WoodLoot);
	}
	TSoc[t].Tools += 3.f;
	Tribes[r].Relation[t] = FMath::Max(-100.f, Tribes[r].Relation[t] - 18.f);

	{ extern void PTTrackAudio(const TCHAR* Key);
	  if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.90f);
	  S2Sound(TEXT("SW_PT_CombatHit"), Tribes[t].Village + Dir * 600.f, 0.85f);
	  PTTrackAudio(TEXT("drum")); PTTrackAudio(TEXT("combat")); }

	Out = FString::Printf(TEXT("Warband Raid (%d adult warriors) struck %s: plundered +%d Food, +%d Hides, +%d Wood, +3 Tools."),
		Warriors.Num(), GAdvTribeNames[FMath::Clamp((int32)Tribes[r].Tribe, 0, 3)], FoodLoot, HideLoot, WoodLoot);
	SocLogAt(t, Out, Tribes[t].Village + Dir * 800.f);
	UE_LOG(LogTemp, Log, TEXT("[PTWarfare] WarbandRaid tribe=%d rival=%d warriors=%d childViolations=%d"), t, r, Warriors.Num(), ChildViolations);
	if (bFrameCamera) PTFrameCameraAt(this, Tribes[t].Village + Dir * 650.f, 2200.f, 35.f);
	return true;
}

bool UPTEcosystemSubsystem::HoldSeasonalFestival(int32 Tribe, FString& Out, bool bFrameCamera)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) { Out = TEXT("Invalid tribe."); return false; }

	PTClearMeshList(GPTFestMeshes);
	PTClearLightList(GPTFestLights);

	// Locate village Fire Pit (or Village center)
	FVector Center = Tribes[t].Village;
	for (const FPTSite& S : Sites)
	{
		if (S.Tribe == t && S.bDone && S.Type == PTB_FirePit) { Center = S.Pos; break; }
	}
	Center.Z = GroundZ(Center.X, Center.Y);
	FestivalCenterPos = Center;
	bFestivalActive = true;
	FestivalAnimTimeLeft = 60.f;

	const int32 SeasonIdx = Time ? (int32)Time->GetSeason() : 1;
	uint8 Kind = 0; // 0 Solstice, 1 Harvest, 2 Blood Eclipse
	const TCHAR* FestName = TEXT("Solstice Bonfire Festival");
	if ((t < 4 && Religion[t] == 2) || TSoc[t].ActiveOmen == 1) { Kind = 2; FestName = TEXT("Blood Eclipse Festival"); }
	else if (SeasonIdx == 2) { Kind = 1; FestName = TEXT("Autumn Harvest Festival"); }
	TSoc[t].LastFestivalKind = Kind;
	TSoc[t].FestivalDaysLeft = 2.0f;

	// Ignite 4 glowing M_PT_FireFlip festival bonfires around the Fire Pit (165 cd warm lights) + feast baskets
	const FLinearColor FlameCol = (Kind == 2) ? FLinearColor(1.f, 0.28f, 0.14f) : FLinearColor(1.f, 0.56f, 0.18f);
	for (int32 k = 0; k < 4; ++k)
	{
		const float A = (k + 0.25f) * 0.5f * PI;
		FVector BP = Center + FVector(FMath::Cos(A) * 320.f, FMath::Sin(A) * 320.f, 0.f);
		BP.Z = GroundZ(BP.X, BP.Y);
		if (UStaticMeshComponent* Pit = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/S2/SM_PT_FirePit.SM_PT_FirePit"), BP + FVector(0.f, 0.f, 16.f), FRotator::ZeroRotator, FVector(135.f, 135.f, 46.f), nullptr, true))
			GPTFestMeshes.Add(Pit);
		if (UStaticMeshComponent* Wood = PTSpawnPropCm(this, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Firewood.SM_PTI_Firewood"), BP + FVector(0.f, 0.f, 22.f), FRotator(0.f, k * 45.f, 0.f), FVector(105.f, 80.f, 52.f), nullptr, true))
			GPTFestMeshes.Add(Wood);
		PTSpawnFlameCross(this, GPTFestMeshes, BP + FVector(0.f, 0.f, 24.f), 115.f, 165.f, k * 40.f);
		if (UPointLightComponent* L = PTSpawnLight(this, BP + FVector(0.f, 0.f, 95.f), FlameCol, 165.f, 950.f))
			GPTFestLights.Add(L);
	}
	// Central grand bonfire flare over the Fire Pit
	PTSpawnFlameCross(this, GPTFestMeshes, Center + FVector(0.f, 0.f, 28.f), 130.f, 185.f, 15.f);
	if (UPointLightComponent* CL = PTSpawnLight(this, Center + FVector(0.f, 0.f, 110.f), FlameCol, 195.f, 1150.f))
		GPTFestLights.Add(CL);

	// Gather villagers around the bonfires to celebrate
	int32 Celebrants = 0;
	for (int32 i = 0; i < Agents.Num() && Celebrants < 10; ++i)
	{
		if (!Agents[i].bAlive || Agents[i].Tribe != t || Agents[i].bCaptive) continue;
		const float A = Celebrants * (2.f * PI / 10.f) + 0.15f;
		FVector CP = Center + FVector(FMath::Cos(A) * 235.f, FMath::Sin(A) * 235.f, 0.f);
		CP.Z = GroundZ(CP.X, CP.Y);
		Agents[i].Pos = CP; Agents[i].Target = CP;
		Agents[i].Yaw = FMath::RadiansToDegrees(FMath::Atan2(Center.Y - CP.Y, Center.X - CP.X));
		if (Soc.IsValidIndex(i)) Soc[i].Morale = FMath::Min(100.f, Soc[i].Morale + 18.f);
		++Celebrants;
	}
	TSoc[t].Faith = FMath::Min(100.f, TSoc[t].Faith + 12.f); TSoc[t].Morale = FMath::Min(100.f, TSoc[t].Morale + 18.f);
	TSoc[t].Devotion = FMath::Min(500.f, TSoc[t].Devotion + 18.f);

	{ extern void PTTrackAudio(const TCHAR* Key);
	  if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.90f);
	  PTTrackAudio(TEXT("drum")); }

	Out = FString::Printf(TEXT("%s held around the Fire Pit! %d clan members celebrate: +18 Morale, +12 Faith."), FestName, Celebrants);
	SocLogAt(t, Out, Center);
	UE_LOG(LogTemp, Log, TEXT("[PTFestival] %s tribe=%d celebrants=%d"), FestName, t, Celebrants);
	if (bFrameCamera) PTFrameCameraAt(this, Center + FVector(-260.f, -340.f, 0.f), 2150.f, 32.f);
	return true;
}

bool UPTEcosystemSubsystem::InvokeAncestralBoon(int32 Tribe, uint8 BoonId, FString& Out)
{
	const int32 t = FMath::Clamp(Tribe, 0, FMath::Max(0, Tribes.Num() - 1));
	if (!TSoc.IsValidIndex(t)) { Out = TEXT("Invalid tribe."); return false; }
	const uint8 Clamped = (uint8)FMath::Clamp<int32>((int32)BoonId, 1, 3);
	TSoc[t].ActiveAncestralBoon = Clamped;
	static const TCHAR* BoonNames[4] = { TEXT("None"), TEXT("Winter Warmth (Cold Protection)"), TEXT("Hunt Luck (+20% Hunt/Combat)"), TEXT("Bountiful Harvest (+25% Food)") };
	{ extern void PTTrackAudio(const TCHAR* Key);
	  if (USoundBase* Dr = S2Snd(TEXT("SW_PT_RitualDrum"))) UGameplayStatics::PlaySound2D(GetWorld(), Dr, 0.80f);
	  PTTrackAudio(TEXT("drum")); }
	Out = FString::Printf(TEXT("Ancestral Boon invoked: %s."), BoonNames[Clamped]);
	SocLogAt(t, Out, Tribes.IsValidIndex(t) ? Tribes[t].Village : FVector::ZeroVector);
	UE_LOG(LogTemp, Log, TEXT("[PTFestival] InvokeAncestralBoon tribe=%d boon=%d"), t, (int32)Clamped);
	return true;
}

void UPTEcosystemSubsystem::AdvWarfareNeolithicFestivalTick(float Dt)
{
	if (Dt <= 0.f || Dt > 1.f) return;
	GPTNewSysAnimT += Dt;
	GPTNewSysSyncAcc += Dt;

	// Sync completed building extra 3D props whenever site count/completion changes
	if (GPTNewSysSyncAcc >= 1.2f)
	{
		GPTNewSysSyncAcc = 0.f;
		int32 Hash = Sites.Num() * 31;
		for (int32 i = 0; i < Sites.Num(); ++i) if (Sites[i].bDone) Hash = Hash * 17 + Sites[i].Type + i;
		if (Hash != GPTLastSyncedSiteHash)
		{
			GPTLastSyncedSiteHash = Hash;
			SyncNewBuildingProps();
		}
	}

	// Smoothly flicker brazier, kiln, rock-art torch, duel ring & festival lights (120-240 cd)
	for (int32 k = 0; k < GPTBldExtraLights.Num(); ++k)
		if (UPointLightComponent* L = GPTBldExtraLights[k].Get())
			L->SetIntensity(148.f + 24.f * FMath::Sin(GPTNewSysAnimT * (7.2f + (k % 5) * 1.3f)));
	for (int32 k = 0; k < GPTDuelLights.Num(); ++k)
		if (UPointLightComponent* L = GPTDuelLights[k].Get())
			L->SetIntensity(155.f + 26.f * FMath::Sin(GPTNewSysAnimT * (8.5f + k * 1.7f)));
	for (int32 k = 0; k < GPTFestLights.Num(); ++k)
		if (UPointLightComponent* L = GPTFestLights[k].Get())
			L->SetIntensity((k == GPTFestLights.Num() - 1 ? 195.f : 165.f) + 32.f * FMath::Sin(GPTNewSysAnimT * (6.8f + k * 1.4f)));

	if (bDuelActive)
	{
		DuelTimeLeft -= Dt;
		if (DuelTimeLeft <= 0.f) { bDuelActive = false; PTClearMeshList(GPTDuelMeshes); PTClearLightList(GPTDuelLights); }
	}
	if (bFestivalActive)
	{
		FestivalAnimTimeLeft -= Dt;
		if (FestivalAnimTimeLeft <= 0.f) { bFestivalActive = false; PTClearMeshList(GPTFestMeshes); PTClearLightList(GPTFestLights); }
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPTWarfareDemoCmd(
	TEXT("pt.warfare.demo"),
	TEXT("pt.warfare.demo: place 3 Timber Palisade segments defending camp and launch an adult Chieftain Duel framed cleanly"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			const FVector V = E->GetTribes()[t].Village;
			const FVector RingCenter = PTFindDrySpotNear(E, V, 1150.f, 1550.f, 0.45f);
			// Place 3 defensive Timber Palisade segments curving cleanly behind the duel ring
			for (int32 k = -1; k <= 1; ++k)
			{
				FPTSite S;
				S.Tribe = t; S.Type = PTB_Palisade; S.bDone = true; S.Progress = 1.f; S.Condition = 100.f;
				const float Ang = 0.45f + k * 0.36f;
				FVector P = RingCenter + FVector(FMath::Cos(Ang) * 540.f, FMath::Sin(Ang) * 540.f, 0.f);
				P.Z = E->PTGroundZ(P.X, P.Y);
				S.Pos = P; S.Yaw = FMath::RadiansToDegrees(Ang) + 90.f;
				E->Sites.Add(S);
			}
			GPTLastSyncedSiteHash = -1;
			E->SyncNewBuildingProps();
			FString Out;
			E->LaunchChieftainDuel(t, (t + 1) % FMath::Max(1, E->GetTribes().Num()), Out, true);
			E->UIPanel = 6;
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTWarbandDemoCmd(
	TEXT("pt.warband.demo"),
	TEXT("pt.warband.demo: launch an adult-only Warband Raid against a rival tribe"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			FString Out;
			E->LaunchWarbandRaid(t, (t + 1) % FMath::Max(1, E->GetTribes().Num()), Out, false);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTNeolithicDemoCmd(
	TEXT("pt.neolithic.demo"),
	TEXT("pt.neolithic.demo: place Grain Plot, Livestock Pen, and Pottery Kiln on dry land beside camp and frame all three"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			E->UIPanel = 0;
			const FVector V = E->GetTribes()[t].Village;
			FVector Base = PTFindDrySpotNear(E, V, 1850.f, 2500.f, 2.35f);
			for (int32 st = 0; st < 36; ++st) { const float Ag = 2.1f + st * 0.174f; FVector C = V + FVector(FMath::Cos(Ag) * 2050.f, FMath::Sin(Ag) * 2050.f, 0.f); C.Z = E->PTGroundZ(C.X, C.Y); if (E->WaterDepthAt(C, C.Z) > 1.f) continue; bool bClr = true; for (int32 h = 0; h < E->SocHutCount(t); ++h) if (FVector::Dist2D(C, E->HutSpot(t, h)) < 1050.f) { bClr = false; break; } for (const FPTSite& Ex : E->Sites) if (FVector::Dist2D(C, Ex.Pos) < 900.f) { bClr = false; break; } if (bClr) { Base = C; break; } }
			const int32 Types[3] = { PTB_GrainPlot, PTB_LivestockPen, PTB_PotteryKiln };
			const FVector Offs[3] = { FVector(-460.f, 0.f, 0.f), FVector(120.f, 40.f, 0.f), FVector(620.f, -60.f, 0.f) };
			for (int32 k = 0; k < 3; ++k)
			{
				FPTSite S;
				S.Tribe = t; S.Type = Types[k]; S.bDone = true; S.Progress = 1.f; S.Condition = 100.f;
				FVector P = Base + Offs[k]; P.Z = E->PTGroundZ(P.X, P.Y);
				S.Pos = P; S.Yaw = (k == 2 ? -25.f : 10.f);
				E->Sites.Add(S);
			}
			GPTLastSyncedSiteHash = -1;
			E->SyncNewBuildingProps();
			E->SocLogAt(t, TEXT("Neolithic settlement built: Grain Plot (+10-18 Food/day), Livestock Pen (+8 Food, +3 Hides/day), Pottery Kiln (-50% spoilage)."), Base);
			PTFrameCameraAt(E, Base + FVector(80.f, 0.f, 0.f), 1950.f, -25.f);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTFestivalDemoCmd(
	TEXT("pt.festival.demo"),
	TEXT("pt.festival.demo: place Ochre Rock Art Sanctuary, hold Solstice Festival bonfires, invoke Ancestral Boon, and open Panel 4"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (!W) return;
		if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>())
		{
			const int32 t = FMath::Clamp(E->UITribe, 0, FMath::Max(0, E->GetTribes().Num() - 1));
			FVector Center = E->GetTribes()[t].Village;
			for (const FPTSite& S : E->Sites) if (S.Tribe == t && S.bDone && S.Type == PTB_FirePit) { Center = S.Pos; break; }
			FPTSite RA;
			RA.Tribe = t; RA.Type = PTB_RockArt; RA.bDone = true; RA.Progress = 1.f; RA.Condition = 100.f;
			FVector RP = Center + FVector(430.f, -180.f, 0.f); RP.Z = E->PTGroundZ(RP.X, RP.Y);
			RA.Pos = RP; RA.Yaw = -135.f;
			E->Sites.Add(RA);
			GPTLastSyncedSiteHash = -1;
			E->SyncNewBuildingProps();
			FString Out1, Out2;
			E->HoldSeasonalFestival(t, Out1, true);
			E->InvokeAncestralBoon(t, 3, Out2);
			E->UIPanel = 4;
		}
	}));
