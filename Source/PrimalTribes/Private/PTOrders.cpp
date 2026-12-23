// PrimalTribes S7 - RTS control (select, move, context orders) and the resource logistics loop (carry, stores, spoilage).
#include "PTPerson.h"
#include "PTEcosystemSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTSpeciesData.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/World.h"
extern TMap<int32, int32> GPTBabyHolder; extern int32 GPTBabyProp; // demo

const TCHAR* PTOrderName(int32 T)
{
	static const TCHAR* N[] = { TEXT("Move"), TEXT("Chop tree"), TEXT("Gather"), TEXT("Hunt"), TEXT("Attack"), TEXT("Mine stone"), TEXT("Drink / fetch water"), TEXT("Butcher"), TEXT("Tend fire"), TEXT("Build"), TEXT("Heal"), TEXT("Tame"), TEXT("Haul") };
	return (T >= 0 && T < 13) ? N[T] : TEXT("");
}
static const TCHAR* GStoreName[8] = { TEXT("Meat & plant food store"), TEXT("Wood pile"), TEXT("Stone & flint pile"), TEXT("Hide store"), TEXT("Fish rack"), TEXT("Bone pile"), TEXT("Grass & reed store"), TEXT("Tool store") };
const TCHAR* PTStoreName(int32 K) { return (K >= 0 && K < 8) ? GStoreName[K] : TEXT("Store"); }
const TCHAR* PTStoreCategory(int32 K)
{
	if (K == 0 || K == 4) return TEXT("Food Store");
	if (K == 3 || K == 7) return TEXT("Craft Store");
	return TEXT("Material Pile");
}
float UPTEcosystemSubsystem::TotalPreservedFood(int32 Tribe) const
{
	float Sum = 0.f;
	for (const FPTStore& S : Stores) if (S.Tribe == Tribe && (S.Kind == 0 || S.Kind == 4)) Sum += FMath::Clamp(S.Preserved, 0.f, S.Amount);
	return Sum;
}
float UPTEcosystemSubsystem::TotalFreshFood(int32 Tribe) const
{
	float Sum = 0.f;
	for (const FPTStore& S : Stores) if (S.Tribe == Tribe && (S.Kind == 0 || S.Kind == 4)) Sum += FMath::Max(0.f, S.Amount - S.Preserved);
	return Sum;
}

bool UPTEcosystemSubsystem::IsPerson(int32 I) const { return Agents.IsValidIndex(I) && Agents[I].bAlive && Species.IsValidIndex(Agents[I].Species) && Species[Agents[I].Species]->bIsHuman; }

int32 UPTEcosystemSubsystem::ClassifyAt(const FVector& P, int32& OA, int32& OX)
{
	OA = INDEX_NONE; OX = INDEX_NONE;
	const int32 Me = SelSet.Num() ? SelSet[0] : Selected;
	const int32 MyTribe = Agents.IsValidIndex(Me) ? Agents[Me].Tribe : UITribe;
	// creatures and people under the cursor
	float BD = 200.f * 200.f; int32 B = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || SelSet.Contains(i)) continue; const float D2 = FVector::DistSquared2D(A.Pos, P); if (D2 < BD) { BD = D2; B = i; } }
	if (B != INDEX_NONE)
	{
		const FPTAgent& A = Agents[B];
		if (!Species.IsValidIndex(A.Species) || !Species[A.Species]) { OA = INDEX_NONE; }
		else
		{
			const UPTSpeciesData* D = Species[A.Species]; OA = B;
			if (D->bIsHuman)
			{
				if (A.Tribe != MyTribe) return (!FamChild(Me) ? 4 : 0);
				const bool bHurt = (A.Wounds > 10.f || A.Health < 70.f || (Soc.IsValidIndex(B) && Soc[B].Injury > 0));
				if (bHurt && !FamChild(B)) return 10; // any selected adult can send a healer; IssueOrder picks the healer
				OA = INDEX_NONE;
			}
			else
			{
				if (D->GetName().Contains(TEXT("Wolf")) && A.AgeDays < D->MaturityDays) return 11;
				return 3;
			}
		}
	}
	for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].Meat > 0.f && FVector::DistSquared2D(Carcasses[c].Pos, P) < 250.f * 250.f) { OX = c; return 7; }
	for (const FVector& F : FirePos) if (FVector::DistSquared2D(F, P) < 220.f * 220.f) return 8;
	for (int32 s = 0; s < Sites.Num(); ++s) if (!Sites[s].bDone && FVector::DistSquared2D(Sites[s].Pos, P) < 400.f * 400.f) { OX = s; return 9; }
	float TD = 260.f * 260.f; int32 T = INDEX_NONE;
	for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f) { const float D2 = FVector::DistSquared2D(FVector(TreeObs[k].X, TreeObs[k].Y, 0), P); if (D2 < TD) { TD = D2; T = k; } }
	if (T != INDEX_NONE) { OX = T; return TreeKind.IsValidIndex(T) && TreeKind[T] == 2 ? 5 : 1; }
	for (int32 b = 0; b < BushPos.Num(); ++b) if (FVector::DistSquared2D(BushPos[b], P) < 200.f * 200.f) { OX = b; return 2; }
	float RD = 1e9f; NearestRiver(P, &RD); if (RD < 300.f) return 6;
	return 0;
}

bool UPTEcosystemSubsystem::PickTreeRay(const FVector& O, const FVector& D, FVector& Out) const
{ // 16 Dec: trees don't block the mouse trace, so a click on a canopy lands on the ground behind it: find the first trunk/crown along the view ray
	const FVector2D O2(O), D2 = FVector2D(D).GetSafeNormal(); const float L2 = FVector2D(D).Size(); if (L2 < 1e-3f) return false;
	float BestT = 1e30f; int32 Best = INDEX_NONE;
	for (int32 k = 0; k < TreeObs.Num(); ++k)
	{
		if (TreeObs[k].Z <= 0.f || (TreeKind.IsValidIndex(k) && TreeKind[k] != 1)) continue;
		const FVector2D C(TreeObs[k].X, TreeObs[k].Y); const float S = FVector2D::DotProduct(C - O2, D2); if (S < 0.f || S > 60000.f) continue;
		const float Off = FVector2D::Distance(O2 + D2 * S, C); if (Off > 320.f) continue;
		const float T = S / L2; const float Z = O.Z + D.Z * T; bool bOk = false; const float G = TraceGround(C.X, C.Y, bOk); if (!bOk) continue;
		const float H = Z - G; const bool bHit = (H > -50.f && H < 350.f && Off < TreeObs[k].Z + 70.f) || (H >= 350.f && H < 1700.f && Off < 300.f);
		if (bHit && T < BestT) { BestT = T; Best = k; }
	}
	if (Best == INDEX_NONE) return false;
	bool bOk = false; Out = FVector(TreeObs[Best].X, TreeObs[Best].Y, TraceGround(TreeObs[Best].X, TreeObs[Best].Y, bOk)); return true;
}
bool UPTEcosystemSubsystem::AutoOrderAt(const FVector& P)
{ // 16 Dec: right-click a tree, rock or bush with nobody selected: the nearest fitting free adult of your tribe goes
	int32 OA, OX; const TArray<int32> PrevSel = SelSet; const int32 PrevOne = Selected; SelSet.Reset(); Selected = INDEX_NONE;
	const int32 T = ClassifyAt(P, OA, OX);
	UE_LOG(LogTemp, Log, TEXT("[PTOrder] right-click with nobody selected at %s: kind %d"), *P.ToCompactString(), T); if (T != 1 && T != 5 && T != 2) { SelSet = PrevSel; Selected = PrevOne; return false; }
	const EPTJob Want = T == 1 ? EPTJob::Builder : T == 5 ? EPTJob::Toolmaker : EPTJob::Gatherer;
	int32 Best = INDEX_NONE; float BS = 1e30f;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!IsPerson(i)) continue; const FPTAgent& A = Agents[i];
		if (!A.bAlive || A.Tribe != UITribe || Orders.Contains(i) || A.AgeDays < Species[A.Species]->MaturityDays || A.Health < 40.f) continue;
		float Sc = FVector::Dist2D(A.Pos, P); if (Soc.IsValidIndex(i) && Soc[i].Job == Want) Sc *= 0.35f;
		if (Sc < BS) { BS = Sc; Best = i; }
	}
	if (Best == INDEX_NONE) { SelSet = PrevSel; Selected = PrevOne; return false; }
	SelSet.Add(Best); IssueOrder(P);
	const TCHAR* What = T == 1 ? TEXT("cut the tree") : T == 5 ? TEXT("break stone from the rock") : TEXT("pick the bush");
	SocLogAt(UITribe, FString::Printf(TEXT("%s goes to %s."), Soc.IsValidIndex(Best) ? *Soc[Best].Name : TEXT("Someone"), What), P, Best);
	UE_LOG(LogTemp, Log, TEXT("[PTOrder] auto order %d for agent %d at %s"), T, Best, *P.ToCompactString());
	SelSet = PrevSel; Selected = PrevOne; return true;
}
void UPTEcosystemSubsystem::IssueOrder(const FVector& P)
{
	if (SelSet.Num() == 0 && Selected != INDEX_NONE) SelSet.Add(Selected);
	SelSet.RemoveAll([this](int32 i) { return !IsPerson(i); });
	if (SelSet.Num() == 0) return;
	int32 OA, OX; int32 T = ClassifyAt(P, OA, OX);
	if (T == 3 || T == 4) SelSet.RemoveAll([this](int32 i) { return FamChild(i); }); // combat and hunting are adults only
	if (SelSet.Num() == 0) return;
	if (T == 10)
	{ // send the nearest adult healer/shaman of the player's tribe, even if a gatherer was selected
		bool bHasHealer = false;
		for (int32 i : SelSet) if (Soc.IsValidIndex(i) && (Soc[i].Job == EPTJob::Healer || Soc[i].Job == EPTJob::Shaman) && !FamChild(i)) { bHasHealer = true; break; }
		if (!bHasHealer)
		{
			int32 Best = INDEX_NONE; float BD = 1e30f; const FVector From = Agents.IsValidIndex(OA) ? Agents[OA].Pos : P;
			for (int32 i = 0; i < Agents.Num(); ++i)
			{
				if (!IsPerson(i) || FamChild(i) || Agents[i].Tribe != UITribe || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
				if (Soc[i].Job != EPTJob::Healer && Soc[i].Job != EPTJob::Shaman) continue;
				const float D2 = FVector::DistSquared2D(Agents[i].Pos, From); if (D2 < BD) { BD = D2; Best = i; }
			}
			if (Best == INDEX_NONE) return;
			SelSet.Reset(); SelSet.Add(Best);
		}
		else SelSet.RemoveAll([this](int32 i) { return FamChild(i) || !Soc.IsValidIndex(i) || (Soc[i].Job != EPTJob::Healer && Soc[i].Job != EPTJob::Shaman); });
		if (SelSet.Num() == 0) return;
	}
	for (int32 n = 0; n < SelSet.Num(); ++n)
	{
		const int32 i = SelSet[n]; FPTAgent& A = Agents[i];
		FPTOrder O; O.Type = T; O.Agent = OA; O.Aux = OX; O.Pos = P;
		if ((T == 0 || SquadMode == 1) && SelSet.Num() > 1)
		{
			FVector Centroid = FVector::ZeroVector; for (int32 sId : SelSet) Centroid += Agents[sId].Pos; Centroid /= (float)SelSet.Num();
			const FVector FDir = (P - Centroid).GetSafeNormal2D();
			O.Pos = FormationSlot(P, FDir.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : FDir, n, SelSet.Num(), SquadFormation);
			O.bDefending = (SquadMode == 1 || SquadMode == 2);
		}
		// they are people, not units: forcing someone starving/exhausted costs morale and gets a grumble; work that suits their job is taken eagerly
		int32 Mood = 0;
		if (A.Hunger > 75.f || A.Thirst > 80.f || A.Energy < 20.f || A.Health < 35.f) Mood = -1;
		else if (Soc.IsValidIndex(i)) { const EPTJob J = Soc[i].Job; if ((T == 1 || T == 9) && J == EPTJob::Builder) Mood = 1; if ((T == 3 || T == 7) && J == EPTJob::Hunter) Mood = 1; if ((T == 2 || T == 6) && J == EPTJob::Gatherer) Mood = 1; if (T == 5 && J == EPTJob::Toolmaker) Mood = 1; if (T == 10 && J == EPTJob::Healer) Mood = 1; if (T == 4 && J == EPTJob::Guard) Mood = 1; }
		if (Soc.IsValidIndex(i))
		{
			Soc[i].Morale = FMath::Clamp(Soc[i].Morale + (Mood < 0 ? -6.f : Mood > 0 ? 1.f : -1.f), 0.f, 100.f);
			if (Mood < 0 && Soc[i].Story.Num() < 40) Soc[i].Story.Add(FString::Printf(TEXT("Was forced to %s while %s."), PTOrderName(T), A.Hunger > 75.f ? TEXT("starving") : A.Energy < 20.f ? TEXT("exhausted") : TEXT("hurting")));
		}
		O.Mood = Mood;
		if (n < 3) S2Voice(i, Mood < 0 ? TEXT("grumble") : Mood > 0 ? TEXT("eager") : TEXT("work"));
		UE_LOG(LogTemp, Log, TEXT("[PTOrder] %d mood %d (hunger %.0f energy %.0f)"), i, Mood, A.Hunger, A.Energy);
		Orders.Add(i, O);
		A.Target = O.Pos; A.TargetAgent = INDEX_NONE; A.State = (T == 3 || T == 4) ? EPTCreatureState::Hunt : EPTCreatureState::Wander; A.StateTime = 0.f;
	}
	MarkPos = P; MarkT = 1.5f; LastOrder = T;
	UE_LOG(LogTemp, Log, TEXT("[PTOrder] %s for %d people at %s"), PTOrderName(T), SelSet.Num(), *P.ToCompactString());
}

int32 UPTEcosystemSubsystem::NearestStore(int32 Tribe, int32 Kind, const FVector& P, bool bAllowGround) const
{
	int32 B = INDEX_NONE; float BD = 1e18f;
	for (int32 s = 0; s < Stores.Num(); ++s) { const FPTStore& S = Stores[s]; if (S.Tribe != Tribe || S.Kind != Kind || (S.bGround && !bAllowGround) || S.Amount >= S.Cap) continue; const float D = FVector::DistSquared2D(S.Pos, P); if (D < BD) { BD = D; B = s; } }
	return B;
}

int32 UPTEcosystemSubsystem::AddStore(int32 Tribe, int32 Kind, const FVector& P, bool bGround)
{
	FPTStore S; S.Tribe = Tribe; S.Kind = Kind; S.Pos = P; S.Pos.Z = GroundZ(P.X, P.Y); S.bGround = bGround; S.Cap = bGround ? 60.f : (Kind == 0 ? 300.f : 400.f);
	if (!bGround && (Kind == 0 || Kind == 4)) S.Preserved = 24.f;
	bStoreDirty = true; return Stores.Add(S);
}

FVector UPTEcosystemSubsystem::StorePos(int32 Tribe, int32 Kind) const
{ // the tribe's store pile of this kind (built store first, then a ground pile), else the camp centre
	const FVector V = Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector;
	int32 B = INDEX_NONE; float BD = 1e18f;
	for (int32 pass = 0; pass < 2 && B == INDEX_NONE; ++pass)
		for (int32 s = 0; s < Stores.Num(); ++s) { const FPTStore& S = Stores[s]; if (S.Tribe != Tribe || S.Kind != Kind || S.bGround != (pass == 1)) continue; const float D = FVector::DistSquared2D(S.Pos, V); if (D < BD) { BD = D; B = s; } }
	return B != INDEX_NONE ? Stores[B].Pos : V;
}
FVector UPTEcosystemSubsystem::CampFire(int32 t) const
{ // the tribe's own hearth: its finished fire pit, else the fire nearest the camp, else where the fire pit is being laid
	if (!Tribes.IsValidIndex(t)) return FVector::ZeroVector;
	for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_FirePit && S.bDone) return S.Pos;
	FVector F = FVector::ZeroVector; float BD = 2500.f * 2500.f;
	for (const FVector& P : FirePos) { const float D = FVector::DistSquared2D(P, Tribes[t].Village); if (D < BD) { BD = D; F = P; } }
	if (!F.IsZero()) return F;
	for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_FirePit) return S.Pos;
	return S2SitePos(t, PTB_FirePit, Tribes[t].Village + FVector(150.f, -250.f, 0));
}
FVector UPTEcosystemSubsystem::FireSeat(int32 Tribe, int32 I) const
{ // a place in the ring around the camp fire (each person their own spot)
	if (!Tribes.IsValidIndex(Tribe)) return FVector::ZeroVector;
	FVector F = CampAt(Tribe, 150.f, -250.f); float BD = 2500.f * 2500.f;
	for (const FVector& P : FirePos) { const float D = FVector::DistSquared2D(P, Tribes[Tribe].Village); if (D < BD) { BD = D; F = P; } }
	const float Ang = I * 0.83f, R = (190.f + (I % 3) * 45.f) * TribeBuildScale(Tribe);
	return FVector(F.X + FMath::Cos(Ang) * R, F.Y + FMath::Sin(Ang) * R, F.Z);
}
void UPTEcosystemSubsystem::LifeAudit()
{ // step 5: a head count of village life - who eats, who sits at the fire, who is in a hut, who sleeps, who works, who is away
	const float Hr = Time ? Time->GetTimeOfDay() : -1.f;
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		int32 N = 0, Eat = 0, Fire = 0, Hut = 0, Sleep = 0, Work = 0, Away = 0, Walk = 0, Gather = 0;
		const FVector V = Tribes[t].Village;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			const FPTAgent& A = Agents[i]; if (!A.bAlive || !IsPerson(i) || A.Tribe != t || A.bCaptive) continue; ++N;
			const int32 Act = PersonAction(i);
			const float FD = FVector::Dist2D(CampFire(t), A.Pos);
			const bool bHut = FVector::Dist2D(FamHome(i), A.Pos) < 260.f;
			if (FVector::Dist2D(A.Pos, V) > 3000.f) ++Away;
			if (Act == 10 || EatUntil.Contains(i)) ++Eat;
			if (FD < 650.f) ++Fire;
			if (bHut) ++Hut;
			if (Act == 13) ++Sleep;
			if (A.State == EPTCreatureState::Work) ++Work;
			if (A.Speed > 25.f) ++Walk;
			if (Soc.IsValidIndex(i) && SocialAction(i)) ++Gather;
		}
		UE_LOG(LogTemp, Display, TEXT("[PTLife] hour %5.2f tribe %d: people %d  eating %d  by the fire %d  in their hut %d  asleep %d  working %d  walking %d  social %d  away %d"), Hr, t, N, Eat, Fire, Hut, Sleep, Work, Walk, Gather, Away);
	}
}
static FAutoConsoleCommandWithWorld GOLifeAudit(TEXT("pt.life.audit"), TEXT("log village life by hour: eating, by the fire, in huts, asleep, working, away"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (W) if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->LifeAudit(); }));

void UPTEcosystemSubsystem::StoreAudit()
{
	UE_LOG(LogTemp, Display, TEXT("[PTStore] deliveries to stores=%d  food taken from the food store=%d  meals eaten at the fire=%d  material loads hauled store->site=%d  (eating now %d, carrying a meal %d, hauling %d)"),
		StatDeliver, StatTakeFood, StatMeals, StatHauled, EatUntil.Num(), MealHeld.Num(), Fetch.Num());
	for (int32 k = 0; k < Sites.Num(); ++k) if (Sites[k].Tribe == 1)
	{
		const FPTSite& St = Sites[k]; EResourceType NR = EResourceType::Wood; int32 Left = 0; const bool bNeed = SiteNeed(k, NR, Left);
		int32 Near = 0, Assigned = 0, Haul = 0; for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i) if (IsPerson(i)) { if (Soc[i].Site == k) { ++Assigned; if (FVector::Dist2D(Agents[i].Pos, St.Pos) < 450.f) ++Near; } if (const FPTFetch* F = Fetch.Find(i)) if (F->Site == k) ++Haul; }
		UE_LOG(LogTemp, Display, TEXT("[PTStore]   site %d %s done=%d got=%d progress=%.2f waiting=%d next=%s x%d (store has %d)  builders assigned %d, at site %d, hauling %d"), k, PTBuildDefs()[St.Type].Name, St.bDone ? 1 : 0, St.Got, St.Progress, St.bWaiting ? 1 : 0,
			bNeed ? *UEnum::GetValueAsString(NR) : TEXT("-"), Left, bNeed && Res ? Res->GetAmount(Tribes[1].Tribe, NR) : 0, Assigned, Near, Haul);
	}
	if (Tribes.IsValidIndex(1)) UE_LOG(LogTemp, Display, TEXT("[PTStore]   camp: Village %s  CampPos %s  HutSpot0 %s  CampFire %s  CampAt %s"), *Tribes[1].Village.ToCompactString(), *CampPos(1).ToCompactString(), *HutSpot(1, 0).ToCompactString(), *CampFire(1).ToCompactString(), *CampAt(1, 150.f, -250.f).ToCompactString());
	for (const FPTStore& S : Stores) if (!S.bGround && S.Tribe == 1) UE_LOG(LogTemp, Display, TEXT("[PTStore]   tribe %d %s store at %s holds %.0f / %.0f"), S.Tribe, PTStoreName(S.Kind), *S.Pos.ToCompactString(), S.Amount, S.Cap);
}
static FAutoConsoleCommandWithWorld GOStoreAudit(TEXT("pt.store.audit"), TEXT("log storage traffic: deliveries, meals fetched/eaten, materials hauled to sites"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (W) if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->StoreAudit(); }));
static EResourceType PTResOf(int32 Kind, int32 Sub) { return Kind == 0 ? EResourceType::Food : Kind == 1 ? EResourceType::Wood : Kind == 2 ? (Sub ? EResourceType::Flint : EResourceType::Stone) : EResourceType::Hides; }

void UPTEcosystemSubsystem::DropLoad(int32 I, FPTOrder& O)
{
	FPTAgent& A = Agents[I]; if (O.CarryAmt <= 0 || O.CarryKind < 0) return;
	int32 S = NearestStore(A.Tribe, O.CarryKind, A.Pos, true);
	if (S == INDEX_NONE || FVector::DistSquared2D(Stores[S].Pos, A.Pos) > 400.f * 400.f) S = AddStore(A.Tribe, O.CarryKind, A.Pos + FVector(60.f, 40.f, 0.f), true); // no store reached: it piles on the ground
	FPTStore& St = Stores[S]; const float Add = FMath::Min((float)O.CarryAmt, St.Cap - St.Amount); St.Amount += FMath::Max(0.f, Add);
	UE_LOG(LogTemp, Log, TEXT("[PTStore] %s dropped %d into %s%s (%.0f/%.0f)"), *FString::FromInt(I), O.CarryAmt, PTStoreName(O.CarryKind), St.bGround ? TEXT(" (ground pile)") : TEXT(""), St.Amount, St.Cap);
	O.CarryAmt = 0; A.Carry = 0; bStoreDirty = true;
}

// after a work step the person carries the load to the nearest store of that kind, then goes back (work jobs repeat)
void UPTEcosystemSubsystem::StartHaul(int32 I, FPTOrder& O, int32 Kind, int32 Amount, int32 Sub)
{
	FPTAgent& A = Agents[I]; O.CarryKind = Kind; O.CarryAmt = Amount; O.CarrySub = Sub; A.Carry = Amount;
	const int32 S = NearestStore(A.Tribe, Kind, A.Pos, false);
	O.Phase = 1; O.Work = 0.f;
	if (S != INDEX_NONE && FVector::DistSquared2D(Stores[S].Pos, A.Pos) < 8000.f * 8000.f) { O.Store = S; A.Target = Stores[S].Pos + FVector(FMath::FRandRange(-80.f, 80.f), FMath::FRandRange(-80.f, 80.f), 0.f); }
	else { O.Store = INDEX_NONE; DropLoad(I, O); O.Phase = 2; }
}

void UPTEcosystemSubsystem::OrdersTick(float Dt)
{
	MarkT = FMath::Max(0.f, MarkT - Dt);
	TArray<int32> Done;
	for (auto& KV : Orders)
	{
		const int32 I = KV.Key; FPTOrder& O = KV.Value;
		if (!IsPerson(I)) { Done.Add(I); continue; }
		FPTAgent& A = Agents[I]; O.T += Dt;
		const bool bWorkJob = false; // free will: an order is a one-off override, afterwards they decide for themselves
		if (O.T > 120.f) { Done.Add(I); continue; }
		// self-defence mid-task: adults hit back; children flee toward camp (combat is adults only)
		{
			int32 Foe = INDEX_NONE;
			for (int32 j = 0; j < Agents.Num(); ++j) { const FPTAgent& F = Agents[j]; if (F.bAlive && F.TargetAgent == I && (F.State == EPTCreatureState::Attack || F.State == EPTCreatureState::Hunt) && FVector::DistSquared2D(F.Pos, A.Pos) < 260.f * 260.f) { Foe = j; break; } }
			if (Foe != INDEX_NONE)
			{
				if (FamChild(I))
				{
					A.State = EPTCreatureState::Flee; A.Fear = 100.f; A.TargetAgent = INDEX_NONE;
					if (Tribes.IsValidIndex(A.Tribe)) A.Target = Tribes[A.Tribe].Village;
					Done.Add(I); continue;
				}
				FPTAgent& F = Agents[Foe]; A.State = EPTCreatureState::Attack; A.Yaw = (F.Pos - A.Pos).Rotation().Yaw; A.Speed = 0.f; A.Target = A.Pos;
				F.Health -= 25.f * Dt; F.Fear = FMath::Min(100.f, F.Fear + 30.f * Dt);
				if (!O.bDefending) { O.bDefending = true; S2Voice(I, TEXT("alarm")); }
				if (F.Health <= 0.f) KillAgent(Foe, true, I);
				continue;
			}
			O.bDefending = false;
		}
		if (O.Phase == 2) { Done.Add(I); continue; }
		if (O.Phase == 1)
		{ // hauling to a store
			A.State = EPTCreatureState::Wander;
			if (FVector::DistSquared2D(A.Pos, A.Target) < 120.f * 120.f) { DropLoad(I, O); Done.Add(I); }
			continue;
		}
		// moving targets
		if ((O.Type == 3 || O.Type == 4 || O.Type == 10 || O.Type == 11) && Agents.IsValidIndex(O.Agent))
		{
			if (!Agents[O.Agent].bAlive) { if (O.Type == 3) { int32 C = INDEX_NONE; float CD = 600.f * 600.f; for (int32 c = 0; c < Carcasses.Num(); ++c) { const float D2 = FVector::DistSquared2D(Carcasses[c].Pos, Agents[O.Agent].Pos); if (D2 < CD) { CD = D2; C = c; } } if (C != INDEX_NONE) { O.Type = 7; O.Aux = C; O.Pos = Carcasses[C].Pos; A.Target = O.Pos; O.Work = 0.f; continue; } } Done.Add(I); continue; }
			O.Pos = Agents[O.Agent].Pos; A.Target = O.Pos;
		}
		if (O.Type == 1 && (!TreeObs.IsValidIndex(O.Aux) || TreeObs[O.Aux].Z <= 0.f))
		{ // tree gone: take the next tree within 30 m (work job stays on)
			int32 T = INDEX_NONE; float TD = 3000.f * 3000.f; for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && TreeKind.IsValidIndex(k) && TreeKind[k] == 1) { const float D2 = FVector::DistSquared2D(FVector(TreeObs[k].X, TreeObs[k].Y, 0), A.Pos); if (D2 < TD) { TD = D2; T = k; } }
			if (T == INDEX_NONE) { Done.Add(I); continue; }
			O.Aux = T; O.Pos = FVector(TreeObs[T].X, TreeObs[T].Y, A.Pos.Z);
		}
		float Reach = 110.f;
		if (O.Type == 1 || O.Type == 5) Reach = (TreeObs.IsValidIndex(O.Aux) ? TreeObs[O.Aux].Z : 60.f) + 70.f;
		if (O.Type == 8) Reach = 190.f; if (O.Type == 9) Reach = 330.f; if (O.Type == 6) Reach = 400.f;
		// stand next to the work spot, not inside it
		const FVector To = O.Pos - A.Pos; const float Dd = To.Size2D();
		if (Dd > Reach) { A.Target = O.Pos - To.GetSafeNormal2D() * (Reach - 40.f); if (O.Type == 6) { float RD; const FVector R = NearestRiver(A.Pos, &RD); A.Target = R; } A.State = (O.Type == 3 || O.Type == 4) ? EPTCreatureState::Hunt : EPTCreatureState::Wander; continue; }
		A.Target = A.Pos; A.Speed = 0.f; A.Yaw = FMath::FixedTurn(A.Yaw, To.Rotation().Yaw, 360.f * Dt);
		A.State = (O.Type == 3 || O.Type == 4) ? EPTCreatureState::Attack : EPTCreatureState::Work;
		O.Work += Dt * (O.Mood < 0 ? 0.6f : O.Mood > 0 ? 1.2f : 1.f);
		switch (O.Type)
		{
		case 0: if (O.Work > 30.f) Done.Add(I); break;
		case 1: if (A.Person == INDEX_NONE && FMath::Fmod(O.Work, 0.9f) < Dt) S2Sound(TEXT("chop"), A.Pos, 0.9f); // drawn people chop in time with the swing (SoundEvents)
			if (O.Work > 7.f && TreeObs.IsValidIndex(O.Aux))
			{ // fell the tree: hide its instance, drop it from the obstacles, carry the wood
				if (FellForestTree(O.Aux, A.Pos)) {}
				else if (TreeRef.IsValidIndex(O.Aux) && TreeRef[O.Aux].Key.IsValid()) { UInstancedStaticMeshComponent* C = TreeRef[O.Aux].Key.Get(); FTransform T; if (C->GetInstanceTransform(TreeRef[O.Aux].Value, T, true)) { T.SetScale3D(FVector(0.001f)); C->UpdateInstanceTransform(TreeRef[O.Aux].Value, T, true, true, true); } }
				TreeObs[O.Aux].Z = 0.f; ObsT = 0.f; ++TreesFelled;
				S2Sound(TEXT("tree_fall"), A.Pos, 1.f);
				StartHaul(I, O, 1, 25, 0);
			}
			break;
		case 2: if (O.Work > 4.f) StartHaul(I, O, 0, 6, 0); break;
		case 5: if (A.Person == INDEX_NONE && FMath::Fmod(O.Work, 0.7f) < Dt) S2Sound(TEXT("knap0"), A.Pos, 0.8f); if (O.Work > 5.f) StartHaul(I, O, 2, 8, FMath::RandBool() ? 1 : 0); break;
		case 6: if (O.Work > 3.f) { A.Thirst = 0.f; if (Res && Tribes.IsValidIndex(A.Tribe)) Res->AddResource(Tribes[A.Tribe].Tribe, EResourceType::Water, 5); Done.Add(I); } break;
		case 7: if (O.Work > 5.f) { int32 Got = 0; if (Carcasses.IsValidIndex(O.Aux)) { Got = (int32)FMath::Min(Carcasses[O.Aux].Meat, 30.f); Carcasses[O.Aux].Meat -= Got; } if (Got > 0) { O.Type = 2; StartHaul(I, O, 0, Got, 0); O.Type = 7; } else Done.Add(I); } break;
		case 8: if (O.Work > 4.f) Done.Add(I); break;
		case 9: if (Sites.IsValidIndex(O.Aux) && !Sites[O.Aux].bDone) { if (!Sites[O.Aux].bPaused) { const float OldP = Sites[O.Aux].Progress; Sites[O.Aux].Progress = FMath::Min(1.f, OldP + Dt * (Sites[O.Aux].Type == PTB_FirePit ? 0.14f : 0.04f)); if (Sites[O.Aux].Type == PTB_FirePit && (int32)(OldP * 18.f) != (int32)(Sites[O.Aux].Progress * 18.f)) S2RebuildSites(); if (Sites[O.Aux].Progress >= 1.f) { Sites[O.Aux].bDone = true; S2RebuildSites(); Done.Add(I); } } } else Done.Add(I); break;
		case 10: if (Agents.IsValidIndex(O.Agent) && O.Work > 4.f) { FPTAgent& Pa = Agents[O.Agent]; Pa.Wounds = 0.f; Pa.Health = FMath::Max(Pa.Health, 90.f); Done.Add(I); } break;
		case 11: if (Agents.IsValidIndex(O.Agent) && O.Work > 4.f) { const int32 W = O.Agent; DebugDogs(A.Tribe, 1); KillAgent(W, false); Done.Add(I); } break;
		case 3: case 4: if (Agents.IsValidIndex(O.Agent)) { FPTAgent& V = Agents[O.Agent]; V.Health -= 35.f * Dt; V.Fear = 100.f; if (FMath::Fmod(O.Work, 0.8f) < Dt) S2Sound(TEXT("hit0"), V.Pos, 1.f); if (V.Health <= 0.f) KillAgent(O.Agent, true, I); } break;
		default: Done.Add(I); break;
		}
	}
	for (int32 I : Done)
	{
		if (const FPTOrder* Gone = Orders.Find(I))
		{
			if (Gone->Type == 12 && Stores.IsValidIndex(Gone->Aux)) Stores[Gone->Aux].bClaimed = false; // timed-out / cancelled haul must not lock the pile forever
		}
		Orders.Remove(I);
		if (Agents.IsValidIndex(I)) { Agents[I].ThinkTimer = 0.f; Agents[I].Carry = 0; if (Agents[I].State == EPTCreatureState::Hunt || Agents[I].State == EPTCreatureState::Work) { Agents[I].State = EPTCreatureState::Wander; Agents[I].Target = Agents[I].Pos; } }
	}
}

extern int32 GPTStartFresh;
void UPTEcosystemSubsystem::StoresTick(float Dt)
{
	if (!bStoreInit && Tribes.Num() > 0 && Visuals)
	{
		bStoreInit = true;
		for (int32 t = 0; t < Tribes.Num(); ++t)
		{
			const FVector V = Tribes[t].Village;
			AddStore(t, 0, V + FVector(-500.f, 450.f, 0)); AddStore(t, 1, V + FVector(650.f, 500.f, 0)); AddStore(t, 2, V + FVector(700.f, -150.f, 0)); AddStore(t, 3, V + FVector(-650.f, -200.f, 0));
			for (int32 s = Stores.Num() - 4; s < Stores.Num(); ++s) Stores[s].Amount = GPTStartFresh ? 0.f : Stores[s].Cap * 0.25f; // fresh start: the stores hold only the starting stock (synced in from the tribe stock)
			// S32 storage by type: a fish rack beside the meat rack, a bone pile by the stones, grass sheaves by the wood, a tool store by the hides
			AddStore(t, 4, V + FVector(-880.f, 760.f, 0)); AddStore(t, 5, V + FVector(980.f, -380.f, 0)); AddStore(t, 6, V + FVector(960.f, 820.f, 0)); AddStore(t, 7, V + FVector(-940.f, -520.f, 0));
		}
		// era-plausible looks from simple shapes: meat strips on a drying rack, stacked log pile, stone/flint cairn, folded hides
		static const TCHAR* MeshN[11] = { TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT("") };
		static const FLinearColor Col[11] = { FLinearColor(0.11f, 0.025f, 0.015f), FLinearColor(0.16f, 0.09f, 0.045f), FLinearColor(0.09f, 0.085f, 0.08f), FLinearColor(0.17f, 0.11f, 0.06f), FLinearColor(0.12f, 0.08f, 0.04f), FLinearColor::Gray, FLinearColor::Gray, FLinearColor::Gray, FLinearColor::Gray, FLinearColor::Gray, FLinearColor::Gray };
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		for (int32 k = 0; k < 11; ++k)
		{
			static const TCHAR* S8N[11] = { TEXT("/Game/PrimalTribes/S8/SM_PT_MeatStrip.SM_PT_MeatStrip"), TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"), TEXT("/Game/PrimalTribes/S8/SM_PT_HideFlat.SM_PT_HideFlat"), TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"),
				TEXT("/Game/PrimalTribes/S8/SM_PT_Fish.SM_PT_Fish"), TEXT("/Game/PrimalTribes/S8/SM_PT_Bone.SM_PT_Bone"), TEXT("/Game/PrimalTribes/S8/SM_PT_GrassSheaf.SM_PT_GrassSheaf"),
				TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SpearsLeaning.SM_PTI_SpearsLeaning"), TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Tall.SM_PTI_Basket_Tall"), TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ToolLayout.SM_PTI_ToolLayout") };
			UStaticMesh* Ms = LoadObject<UStaticMesh>(nullptr, S8N[k], nullptr, LOAD_NoWarn | LOAD_Quiet);
			const bool bReal = Ms != nullptr; bS8Props |= bReal;
			if (bReal) UE_LOG(LogTemp, Log, TEXT("[PTS8] store mesh %d %s size %s"), k, *Ms->GetName(), *(Ms->GetBounds().BoxExtent * 2.f).ToCompactString());
			if (!Ms) { UE_LOG(LogTemp, Error, TEXT("[PTAudit] store mesh %d missing (%s) - not cooked? hidden instead of an engine shape"), k, S8N[k]); StoreISM.Add(nullptr); continue; } (void)MeshN;
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
			C->SetupAttachment(Visuals->GetRootComponent()); C->SetStaticMesh(Ms); C->SetMobility(EComponentMobility::Movable); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCullDistances(0, 30000);
			if (Base && !bReal) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, C); M->SetVectorParameterValue(TEXT("Color"), Col[k]); C->SetMaterial(0, M); }
			C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity); StoreISM.Add(C);
		}
		UE_LOG(LogTemp, Log, TEXT("[PTStore] %d stores created"), Stores.Num());
	}
	// Milestone D: realistic seasonal food spoilage & smoking/drying preservation
	StoreT += Dt;
	if (StoreT > 2.f)
	{
		const float TempC = Time ? Time->GetTemperatureC() : 16.f;
		const UPTWeatherSubsystem* Wx = GetWorld() ? GetWorld()->GetSubsystem<UPTWeatherSubsystem>() : nullptr;
		const bool bRain = Wx && (Wx->IsRaining() || Wx->GetWetness() > 0.5f);
		const float TempMul = TempC > 22.f ? 2.1f : (TempC < 4.f ? 0.25f : (TempC < 10.f ? 0.55f : 1.0f));
		bool bHasDry[8] = {}, bHasFire[8] = {}, bHasCellar[8] = {}, bHasKiln[8] = {};
		for (const FPTSite& Si : Sites) if (Si.bDone && Si.Tribe >= 0 && Si.Tribe < 8) { if (Si.Type == PTB_DryRack) bHasDry[Si.Tribe] = true; if (Si.Type == PTB_FirePit) bHasFire[Si.Tribe] = true; if (Si.Type == PTB_RootCellar) bHasCellar[Si.Tribe] = true; if (Si.Type == PTB_PotteryKiln) bHasKiln[Si.Tribe] = true; }
		for (FPTStore& S : Stores)
		{
			S.Preserved = FMath::Clamp(S.Preserved, 0.f, S.Amount);
			const bool bFoodStore = (S.Kind == 0 || S.Kind == 4);
			const int32 Tr = FMath::Clamp(S.Tribe, 0, 7);
			// Drying racks & smoking fires actively convert fresh food into winter-safe smoked/dried food
			if (!S.bGround && bFoodStore && S.Amount > S.Preserved + 0.5f)
			{
				const float DryRate = (bHasDry[Tr] ? 0.018f : 0.f) + (bHasFire[Tr] ? 0.009f : 0.004f); // camp hearth always smokes slowly
				const float Conv = FMath::Min(S.Amount - S.Preserved, FMath::Max(0.15f, (S.Amount - S.Preserved) * DryRate) * StoreT);
				S.Preserved = FMath::Min(S.Amount, S.Preserved + Conv);
			}
			const float Fresh = FMath::Max(0.f, S.Amount - S.Preserved);
			const float BaseFreshRate = S.bGround ? (bFoodStore ? 0.0045f : 0.0008f) : (bFoodStore ? 0.00035f : 0.f);
			const float EffFreshRate = BaseFreshRate * (bFoodStore ? TempMul : 1.f) * (S.bGround && bRain ? 1.85f : 1.f) * (!S.bGround && bFoodStore && bHasCellar[Tr] ? 0.30f : 1.f) * (!S.bGround && bFoodStore && bHasKiln[Tr] ? 0.50f : 1.f);
			const float EffPresRate = bFoodStore ? EffFreshRate * 0.08f : 0.f;
			S.SpoilRate = EffFreshRate * 100.f;
			float Lost = 0.f;
			if (EffFreshRate > 0.f && Fresh > 0.f) Lost += FMath::Min(Fresh, Fresh * EffFreshRate * StoreT);
			if (EffPresRate > 0.f && S.Preserved > 0.f) { const float PL = FMath::Min(S.Preserved, S.Preserved * EffPresRate * StoreT); S.Preserved -= PL; Lost += PL; }
			if (Lost > 0.f) { S.Amount = FMath::Max(0.f, S.Amount - Lost); S.Spoiled += Lost; bStoreDirty = true; }
		}
		StoreT = 0.f; SyncStores();
		// haulers: idle adults carry ground piles to a proper typed store (wider urgency radius in rain)
		for (int32 s = 0; s < Stores.Num(); ++s)
		{
			FPTStore& G = Stores[s]; if (!G.bGround || G.Amount < 3.f || G.bClaimed) continue;
			const int32 To = NearestStore(G.Tribe, G.Kind, G.Pos, false); if (To == INDEX_NONE) continue;
			int32 H = INDEX_NONE; float HD = (bRain ? 6500.f : 4000.f) * (bRain ? 6500.f : 4000.f);
			for (int32 i = 0; i < Agents.Num(); ++i) if (IsPerson(i) && !FamChild(i) && Agents[i].Tribe == G.Tribe && !Orders.Contains(i) && Agents[i].AgeDays > Species[Agents[i].Species]->MaturityDays && Agents[i].State == EPTCreatureState::Wander) { const float D2 = FVector::DistSquared2D(Agents[i].Pos, G.Pos); if (D2 < HD) { HD = D2; H = i; } }
			if (H == INDEX_NONE) continue;
			FPTOrder O; O.Type = 12; O.Pos = G.Pos; O.Aux = s; Orders.Add(H, O); Agents[H].Target = G.Pos; G.bClaimed = true;
		}
	}
	// haul pick-up
	for (auto& KV : Orders) if (KV.Value.Type == 12 && KV.Value.Phase == 0 && Stores.IsValidIndex(KV.Value.Aux) && IsPerson(KV.Key))
	{
		FPTAgent& A = Agents[KV.Key]; FPTStore& G = Stores[KV.Value.Aux];
		if (FVector::DistSquared2D(A.Pos, G.Pos) < 150.f * 150.f) { const int32 Amt = (int32)FMath::Min(G.Amount, 20.f); G.Amount -= Amt; G.bClaimed = false; bStoreDirty = true; KV.Value.Type = 2; StartHaul(KV.Key, KV.Value, G.Kind, Amt, 0); KV.Value.Type = 13; }
	}
	// visible stacked contents
	if (bStoreDirty && StoreISM.Num() == 11)
	{
		bStoreDirty = false; static int32 GStoreRetry = 0; bool bStoreMissS21 = false;
		for (UInstancedStaticMeshComponent* C : StoreISM) if (C) C->ClearInstances();
		TArray<FTransform> X[11];
		const float StoneS = (StoreISM[2] && bS8Props && StoreISM[2]->GetStaticMesh()) ? 24.f / FMath::Max(1.f, StoreISM[2]->GetStaticMesh()->GetBounds().BoxExtent.GetMax() * 2.f) : 0.3f;
		for (const FPTStore& S : Stores)
		{
			const int32 N = FMath::Clamp(FMath::CeilToInt(S.Amount / (S.Kind == 1 ? 10.f : 8.f)), 0, 48);
			bool bOkZ = false; const float TZ = TraceGround(S.Pos.X, S.Pos.Y, bOkZ); const float Z = bOkZ ? TZ : S.Pos.Z; if (!bOkZ) bStoreMissS21 = true; // S21: piles sit on the streamed landscape, not the coarse grid
			FRandomStream Rs(int32(S.Pos.X * 0.37f + S.Pos.Y * 0.11f));
			int32 First[11]; for (int32 k = 0; k < 11; ++k) First[k] = X[k].Num(); // this store's instances, scaled to the tribe's size below
			if ((S.Kind == 0 || S.Kind == 4) && !S.bGround)
			{ // drying rack: two forked posts and a cross pole (bark logs), meat strips hanging, haunches/ribs on hides below
				for (int32 q = -1; q <= 1; q += 2) X[4].Add(FTransform(FRotator(90.f, 0.f, Rs.FRandRange(-4.f, 4.f)), FVector(S.Pos.X + q * 95.f, S.Pos.Y, Z + 90.f), FVector(1.7f, 0.33f, 0.33f)));
				X[4].Add(FTransform(FRotator(0.f, 0.f, 0.f), FVector(S.Pos.X, S.Pos.Y, Z + 172.f), FVector(1.95f, 0.22f, 0.22f)));
			}
			for (int32 n = 0; n < N; ++n)
			{
				if (S.Kind == 1) { const int32 Row = n / 6, Col = n % 6; X[1].Add(FTransform(FRotator(Rs.FRandRange(-2.f, 2.f), Rs.FRandRange(-6.f, 6.f), Rs.FRandRange(0.f, 360.f)), FVector(S.Pos.X + Rs.FRandRange(-8.f, 8.f), S.Pos.Y + (Col - 2.5f) * 24.f + (Row % 2) * 12.f, Z + 12.f + Row * 21.f), FVector(Rs.FRandRange(1.0f, 1.3f), 1.f, 1.f))); }
				else if (S.Kind == 2) { const float A = n * 2.4f, R = 16.f * FMath::Sqrt((float)n); X[2].Add(FTransform(FRotator(Rs.FRandRange(0.f, 360.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(0.f, 360.f)), FVector(S.Pos.X + FMath::Cos(A) * R, S.Pos.Y + FMath::Sin(A) * R, Z + 6.f + FMath::Max(0.f, 30.f - R * 0.4f)), FVector(Rs.FRandRange(0.7f, 1.3f) * StoneS)));}
				else if (S.Kind == 0) { if (S.bGround) X[0].Add(FTransform(FRotator(90.f, Rs.FRandRange(0.f, 360.f), 0), FVector(S.Pos.X + (n % 4) * 25.f, S.Pos.Y + (n / 4) * 20.f, Z + 4.f))); else X[0].Add(FTransform(FRotator(0.f, Rs.FRandRange(-25.f, 25.f), 0.f), FVector(S.Pos.X + ((n % 8) - 3.5f) * 22.f, S.Pos.Y + Rs.FRandRange(-4.f, 4.f), Z + 150.f - (n / 8) * 3.f), FVector(1.f, 1.f, Rs.FRandRange(0.85f, 1.15f)))); }
				else if (S.Kind == 4) { if (S.bGround) X[5].Add(FTransform(FRotator(0.f, Rs.FRandRange(0.f, 360.f), 90.f), FVector(S.Pos.X + (n % 4) * 20.f, S.Pos.Y + (n / 4) * 14.f, Z + 4.f))); else X[5].Add(FTransform(FRotator(-90.f, Rs.FRandRange(-30.f, 30.f), 0.f), FVector(S.Pos.X + ((n % 8) - 3.5f) * 22.f, S.Pos.Y + Rs.FRandRange(-4.f, 4.f), Z + 140.f - (n / 8) * 2.f))); } // S32 fish hung head-down on the rack
				else if (S.Kind == 5) { const float A = n * 2.4f, R = 14.f * FMath::Sqrt((float)n); X[6].Add(FTransform(FRotator(Rs.FRandRange(-25.f, 25.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-25.f, 25.f)), FVector(S.Pos.X + FMath::Cos(A) * R, S.Pos.Y + FMath::Sin(A) * R, Z + 5.f + FMath::Max(0.f, 26.f - R * 0.45f)))); } // bone pile
				else if (S.Kind == 6) { const float A = n * 0.9f, R = 18.f + (n / 7) * 16.f; X[7].Add(FTransform(FRotator(-12.f, FMath::RadiansToDegrees(A) + 180.f, 0.f), FVector(S.Pos.X + FMath::Cos(A) * R, S.Pos.Y + FMath::Sin(A) * R, Z), FVector(1.f, 1.f, Rs.FRandRange(0.85f, 1.1f)))); } // grass sheaves stood in stooks
				else if (S.Kind == 7) { } // tools: drawn once below
				else { X[3].Add(FTransform(FRotator(Rs.FRandRange(-2.f, 2.f), (n % 3) * 9.f - 9.f + Rs.FRandRange(-6.f, 6.f), 0), FVector(S.Pos.X + (n / 14) * 105.f, S.Pos.Y, Z + 2.f + (n % 14) * 2.2f), FVector(1.f, 1.f, 1.2f))); }
			}
			if ((S.Kind == 0 || S.Kind == 4) && !S.bGround) { const int32 NB = FMath::Clamp(N / 5, 0, 6); for (int32 b = 0; b < NB; ++b) X[9].Add(FTransform(FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), FVector(S.Pos.X + (b - 2.5f) * 38.f, S.Pos.Y + 95.f + Rs.FRandRange(-6.f, 6.f), Z), FVector(Rs.FRandRange(0.85f, 1.05f)))); } // S32: plant foods in baskets beside the meat rack
			if (S.Kind == 7 && !S.bGround) { X[8].Add(FTransform(FRotator(0.f, 0.f, 0.f), FVector(S.Pos.X, S.Pos.Y - 40.f, Z))); X[10].Add(FTransform(FRotator(0.f, 20.f, 0.f), FVector(S.Pos.X + 10.f, S.Pos.Y + 70.f, Z + 1.f))); } // S32 tool store: spears leaning on a rest, tools laid out
			if (const float BK = TribeBuildScale(S.Tribe); BK != 1.f) // Floresiensis racks and piles at their own size, shrunk around the store's foot
			{
				const FVector Pv(S.Pos.X, S.Pos.Y, Z);
				for (int32 k = 0; k < 11; ++k) for (int32 i = First[k]; i < X[k].Num(); ++i) { FTransform& T = X[k][i]; T.SetLocation(Pv + (T.GetLocation() - Pv) * BK); T.SetScale3D(T.GetScale3D() * BK); }
			}
		}
		for (int32 k = 0; k < 11; ++k) if (StoreISM[k] && X[k].Num()) StoreISM[k]->AddInstances(X[k], false, true);
		if (bStoreMissS21 && ++GStoreRetry < 600) bStoreDirty = true; // retry while cells stream in
	}
	// visible loads on carriers: placed in world space on the person's back every frame (wood: logs across the shoulders, meat: a haunch, stone: a stone in a sling, hides: a folded bundle)
	for (auto It = CarryComp.CreateIterator(); It; ++It)
	{
		const FPTOrder* O = Orders.Find(It.Key());
		if (!It.Value() || !O || O->CarryAmt <= 0 || !Agents.IsValidIndex(It.Key()) || !Agents[It.Key()].bAlive) { if (It.Value()) It.Value()->DestroyComponent(); It.RemoveCurrent(); }
	}
	for (auto& KV : Orders)
	{
		const FPTOrder& O = KV.Value; if (O.CarryAmt <= 0 || !Agents.IsValidIndex(KV.Key) || StoreISM.Num() != 11 || !Visuals) continue;
		const FPTAgent& A = Agents[KV.Key]; const int32 K = FMath::Clamp(O.CarryKind, 0, 3);
		TObjectPtr<UStaticMeshComponent>* Found = CarryComp.Find(KV.Key);
		UStaticMeshComponent* C = Found ? Found->Get() : nullptr;
		if (!C)
		{
			C = NewObject<UStaticMeshComponent>(Visuals); C->SetupAttachment(Visuals->GetRootComponent());
			static const TCHAR* CarryN[4] = { TEXT("/Game/PrimalTribes/S8/SM_PT_MeatHaunch.SM_PT_MeatHaunch"), TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), TEXT("/Game/PrimalTribes/S8/wicker_basket_01.wicker_basket_01"), TEXT("/Game/PrimalTribes/S8/SM_PT_HideRoll.SM_PT_HideRoll") };
			UStaticMesh* CM = LoadObject<UStaticMesh>(nullptr, CarryN[K], nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (CM) C->SetStaticMesh(CM); else { C->SetStaticMesh(StoreISM[K] ? StoreISM[K]->GetStaticMesh() : nullptr); if (StoreISM[K]) C->SetMaterial(0, StoreISM[K]->GetMaterial(0)); }
			C->ComponentTags.Add(CM ? FName(TEXT("S8")) : NAME_None);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->RegisterComponent(); CarryComp.Add(KV.Key, C);
		}
		const float H = FMath::Max(A.Scale, 0.6f);
		const FRotator Y(0.f, A.Yaw, 0.f); const FVector Fw = Y.Vector(), Rt = FRotationMatrix(Y).GetUnitAxis(EAxis::Y);
		FTransform X; const bool bS8 = C->ComponentHasTag(TEXT("S8"));
		if (bS8)
		{
			if (K == 1) X = FTransform(FRotationMatrix::MakeFromX(Rt).Rotator(), A.Pos - Fw * 17.f * H + FVector(0, 0, 140.f * H), FVector(H));                                  // a log across the shoulders
			else if (K == 0) X = FTransform(FRotationMatrix::MakeFromZ((Rt * 0.35f + FVector(0, 0, 1.f) - Fw * 0.3f).GetSafeNormal()).Rotator(), A.Pos - Fw * 18.f * H + Rt * 10.f * H + FVector(0, 0, 128.f * H), FVector(H)); // haunch over the shoulder
			else if (K == 2) { const FBox Bx = C->GetStaticMesh()->GetBoundingBox(); const float Sc = 42.f / FMath::Max(1.f, Bx.GetSize().GetMax()); X = FTransform(Y, A.Pos - Fw * (24.f * H) + FVector(0, 0, 95.f * H), FVector(Sc * H)); } // basket of stones on the back
			else X = FTransform(FRotationMatrix::MakeFromX(Rt).Rotator(), A.Pos - Fw * 17.f * H + FVector(0, 0, 128.f * H), FVector(H));                                     // rolled hide across the back
		}
		else if (K == 1) X = FTransform(FRotationMatrix::MakeFromZ(Rt).Rotator(), A.Pos - Fw * 16.f * H + FVector(0, 0, 138.f * H), FVector(0.2f, 0.2f, 1.15f) * H);
		else if (K == 0) X = FTransform(Y, A.Pos - Fw * 20.f * H + Rt * 8.f + FVector(0, 0, 132.f * H), FVector(0.42f, 0.26f, 0.3f) * H);
		else if (K == 2) X = FTransform(Y, A.Pos - Fw * 20.f * H + FVector(0, 0, 112.f * H), FVector(0.32f, 0.3f, 0.28f) * H);
		else X = FTransform(Y, A.Pos - Fw * 19.f * H + FVector(0, 0, 122.f * H), FVector(0.45f, 0.12f, 0.5f) * H);
		{ // S21: carried logs/baskets follow the visible person (real ground height) and vanish with them; they floated where far agents use the coarse height grid
			APTPerson* Pp = (A.Person != INDEX_NONE && PersonPool.IsValidIndex(A.Person)) ? PersonPool[A.Person].Get() : nullptr;
			if (Pp) { FVector L = X.GetLocation(); L.Z += Pp->GetActorLocation().Z - A.Pos.Z; X.SetLocation(L); }
			C->SetVisibility(Pp && !Pp->IsHidden());
		}
		C->SetWorldTransform(X);
	}
}

bool UPTEcosystemSubsystem::PickStoreRay(const FVector& O, const FVector& D)
{
	int32 B = INDEX_NONE; float BD = 250.f;
	for (int32 s = 0; s < Stores.Num(); ++s) { const FVector P = Stores[s].Pos + FVector(0, 0, 60.f); const float Dist = FMath::PointDistToLine(P, D, O); if (Dist < BD) { BD = Dist; B = s; } }
	SelStore = B; return B != INDEX_NONE;
}

bool UPTEcosystemSubsystem::PickSiteRay(const FVector& O, const FVector& D)
{
	int32 B = INDEX_NONE; float BD = 340.f;
	for (int32 s = 0; s < Sites.Num(); ++s)
	{
		const FVector P = Sites[s].Pos + FVector(0, 0, 110.f);
		const float Dist = FMath::PointDistToLine(P, D, O);
		if (Dist < BD) { BD = Dist; B = s; }
	}
	SelSite = B; return B != INDEX_NONE;
}

FVector UPTEcosystemSubsystem::FormationSlot(const FVector& Center, const FVector& Dir, int32 Index, int32 Count, int32 Formation) const
{
	const FVector Fwd = Dir.GetSafeNormal2D().IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : Dir.GetSafeNormal2D();
	const FVector Right(-Fwd.Y, Fwd.X, 0.f);
	const float Sp = 125.f;
	FVector Out = Center;
	if (Formation == 0) // Line
	{
		const float Off = ((float)Index - 0.5f * (float)(Count - 1)) * Sp;
		Out = Center + Right * Off;
	}
	else if (Formation == 1) // Wedge
	{
		if (Index == 0) Out = Center + Fwd * 90.f;
		else
		{
			const int32 Rank = (Index + 1) / 2;
			const float Side = (Index % 2 == 1) ? -1.f : 1.f;
			Out = Center + Fwd * (90.f - Rank * 105.f) + Right * (Side * Rank * 110.f);
		}
	}
	else // Ring
	{
		const float R = FMath::Max(160.f, Count * 38.f);
		const float Ang = (Count > 0 ? (2.f * PI * (float)Index / (float)Count) : 0.f);
		Out = Center + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * R;
	}
	bool bOk = false; Out.Z = TraceGround(Out.X, Out.Y, bOk); if (!bOk) Out.Z = Center.Z;
	return Out;
}

void UPTEcosystemSubsystem::IssueSquadOrder(int32 Mode, const FVector& TargetPos)
{
	SquadMode = FMath::Clamp(Mode, 0, 3);
	SelSet.RemoveAll([this](int32 i) { return !IsPerson(i) || FamChild(i); });
	if (SelSet.Num() == 0 && Selected != INDEX_NONE && IsPerson(Selected) && !FamChild(Selected)) SelSet.Add(Selected);
	if (SelSet.Num() == 0) return;

	FVector Goal = TargetPos;
	if (SquadMode == 2) // Guard Camp
	{
		Goal = CampFire(UITribe);
		const FVector Fwd(1.f, 0.f, 0.f);
		const int32 UseForm = (SquadFormation == 2) ? 2 : SquadFormation;
		for (int32 n = 0; n < SelSet.Num(); ++n)
		{
			const int32 i = SelSet[n]; FPTAgent& A = Agents[i];
			FPTOrder O; O.Type = 0; O.Pos = FormationSlot(Goal, Fwd, n, SelSet.Num(), UseForm == 0 ? 2 : UseForm); O.bDefending = true;
			Orders.Add(i, O); A.Target = O.Pos; A.State = EPTCreatureState::Wander; A.StateTime = 0.f;
		}
		MarkPos = Goal; MarkT = 1.5f;
		SocLogAt(UITribe, FString::Printf(TEXT("Warband (%d) takes up guard positions around camp."), SelSet.Num()), Goal);
		return;
	}
	if (SquadMode == 3) // Raid Rival
	{
		int32 BestT = -1; float BestD = 1e18f;
		const FVector Home = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
		for (int32 t = 0; t < Tribes.Num(); ++t) if (t != UITribe) { const float D = FVector::DistSquared2D(Home, Tribes[t].Village); if (D < BestD) { BestD = D; BestT = t; } }
		if (BestT < 0) return;
		Goal = Tribes[BestT].Village;
		const FVector Dir = (Goal - Home).GetSafeNormal2D();
		for (int32 n = 0; n < SelSet.Num(); ++n)
		{
			const int32 i = SelSet[n]; FPTAgent& A = Agents[i];
			FPTOrder O; O.Type = 4; O.Pos = FormationSlot(Goal, Dir, n, SelSet.Num(), SquadFormation); O.bDefending = true;
			Orders.Add(i, O); A.Target = O.Pos; A.State = EPTCreatureState::Raid; A.StateTime = 0.f;
		}
		MarkPos = Goal; MarkT = 1.5f;
		SocLogAt(UITribe, FString::Printf(TEXT("Warband (%d) marches to raid rival camp!"), SelSet.Num()), Goal);
		return;
	}
	IssueOrder(Goal);
}

void UPTEcosystemSubsystem::SetupSquadDemo()
{
	bPhotoMode = false; SelStore = INDEX_NONE; SelSite = INDEX_NONE; UIPanel = 0; FollowAgent = INDEX_NONE;
	SquadFormation = 1; SquadMode = 1;
	SelSet.Reset();
	const FVector Fire = CampFire(UITribe);
	const FVector Base = Fire + FVector(420.f, -260.f, 0.f);
	const FVector Fwd = (Base - Fire).GetSafeNormal2D();
	for (int32 i = 0; i < Agents.Num() && SelSet.Num() < 6; ++i)
	{
		if (!IsPerson(i) || Agents[i].Tribe != UITribe || FamChild(i)) continue;
		SelSet.Add(i);
	}
	if (SelSet.Num() > 0) Selected = SelSet[0];
	for (int32 n = 0; n < SelSet.Num(); ++n)
	{
		const int32 i = SelSet[n]; FPTAgent& A = Agents[i];
		const FVector Slot = FormationSlot(Base, Fwd, n, SelSet.Num(), SquadFormation);
		A.Pos = Slot; A.Target = Slot; A.Yaw = Fwd.Rotation().Yaw; A.Speed = 0.f;
		FPTOrder O; O.Type = 0; O.Pos = Slot; O.bDefending = true; Orders.Add(i, O);
	}
	ViewPoint(Base, 820.f, 430.f, Fwd.Rotation().Yaw + 145.f);
	UE_LOG(LogTemp, Log, TEXT("[PTSquadDemo] selected %d adults in Wedge formation at %s"), SelSet.Num(), *Base.ToCompactString());
}

void UPTEcosystemSubsystem::SetupVeteranDemo()
{
	bPhotoMode = false; SelStore = INDEX_NONE; SelSite = INDEX_NONE; UIPanel = 0; FollowAgent = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!IsPerson(i) || Agents[i].Tribe != UITribe || FamChild(i) || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
		FPTSoc& S = Soc[i];
		S.bVeteran = true; S.Disability = 1;
		S.Job = EPTJob::Toolmaker;
		S.Respect = FMath::Max(S.Respect, 42.f);
		Agents[i].Wounds = FMath::Max(Agents[i].Wounds, 18.f);
		SocStory(i, TEXT("Survived a cave lion mauling; walks with a lasting limp and crafts flint tools."));
		Selected = i; SelSet.Reset(); SelSet.Add(i);
		ViewPoint(Agents[i].Pos + FVector(0, 0, 95.f), 340.f, 120.f, Agents[i].Yaw + 165.f);
		UE_LOG(LogTemp, Log, TEXT("[PTVeteranDemo] agent %d (%s) veteran disability=%s"), i, *S.Name, DisabilityName(S.Disability));
		return;
	}
}

void UPTEcosystemSubsystem::SetupElderDemo()
{
	bPhotoMode = false; SelStore = INDEX_NONE; SelSite = INDEX_NONE; UIPanel = 0; FollowAgent = INDEX_NONE;
	const UPTSpeciesData* D = GetHumanData(); const float Mat = D ? FMath::Max(1.f, D->MaturityDays) : 100.f;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!IsPerson(i) || Agents[i].Tribe != UITribe || FamChild(i) || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
		FPTAgent& A = Agents[i];
		A.AgeDays = Mat + (A.LifeDays - Mat) * (40.f / 44.f);
		Soc[i].bVeteran = true;
		Soc[i].Respect = FMath::Max(Soc[i].Respect, 65.f);
		Selected = i; SelSet.Reset(); SelSet.Add(i);
		ViewPoint(A.Pos + FVector(0, 0, 105.f), 310.f, 110.f, A.Yaw + 170.f);
		UE_LOG(LogTemp, Log, TEXT("[PTElderDemo] agent %d (%s) elder ageDays=%.0f"), i, *Soc[i].Name, A.AgeDays);
		return;
	}
}

void UPTEcosystemSubsystem::SetupBuildingDemo()
{
	bPhotoMode = false; Selected = INDEX_NONE; SelSet.Reset(); SelStore = INDEX_NONE; UIPanel = 0; FollowAgent = INDEX_NONE;
	int32 Pick = INDEX_NONE;
	for (int32 s = 0; s < Sites.Num(); ++s) if (Sites[s].Tribe == UITribe && Sites[s].bDone) { Pick = s; break; }
	if (Pick == INDEX_NONE && Sites.Num() > 0) { Pick = 0; Sites[0].bDone = true; Sites[0].Progress = 1.f; }
	if (Pick == INDEX_NONE)
	{
		const FVector P = CampFire(UITribe) + FVector(520.f, 360.f, 0.f);
		PlaceSite(UITribe, PTB_Workshop, P, 0.f, true, 1.f);
		if (Sites.Num() > 0) Pick = Sites.Num() - 1;
	}
	if (Sites.IsValidIndex(Pick))
	{
		Sites[Pick].bDone = true; Sites[Pick].Progress = 1.f;
		Sites[Pick].Condition = 62.f; Sites[Pick].bRepairing = true;
		SelSite = Pick;
		ViewPoint(Sites[Pick].Pos + FVector(0, 0, 80.f), 680.f, 290.f, Sites[Pick].Yaw + 135.f);
		UE_LOG(LogTemp, Log, TEXT("[PTBuildingDemo] site #%d type %d cond=%.0f%%"), Pick, Sites[Pick].Type, Sites[Pick].Condition);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPTPhotoCmd(TEXT("pt.photo"), TEXT("pt.photo [0|1]: toggle or set Photo Mode"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { E->bPhotoMode = A.Num() ? (FCString::Atoi(*A[0]) != 0) : !E->bPhotoMode; UE_LOG(LogTemp, Log, TEXT("[PTPhoto] bPhotoMode=%d"), E->bPhotoMode ? 1 : 0); } }));
static FAutoConsoleCommandWithWorld GPTSquadDemoCmd(TEXT("pt.squad.demo"), TEXT("Select a 6-warrior adult squad in Wedge formation for live verification"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupSquadDemo(); }));
static FAutoConsoleCommandWithWorld GPTVeteranDemoCmd(TEXT("pt.veteran.demo"), TEXT("Select an adult veteran with lasting battle disability for live verification"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupVeteranDemo(); }));
static FAutoConsoleCommandWithWorld GPTElderDemoCmd(TEXT("pt.elder.demo"), TEXT("Select an Elder (age 56) with greyed hair & wisdom aura for live verification"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupElderDemo(); }));
static FAutoConsoleCommandWithWorld GPTBuildDemoCmd(TEXT("pt.building.demo"), TEXT("Select a worn building under maintenance for live verification"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupBuildingDemo(); }));

static UPTEcosystemSubsystem* OEco(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
static FAutoConsoleCommandWithWorldAndArgs GOSel(TEXT("pt.sel"), TEXT("pt.sel <agent id | -1 clear | t<tribe>:<n> nth adult> [add 0|1]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (!A.Num()) return; int32 Id = INDEX_NONE;
		if (A[0].StartsWith(TEXT("t"))) { FString L, R; A[0].Mid(1).Split(TEXT(":"), &L, &R); const int32 T = FCString::Atoi(*L), N = FCString::Atoi(*R); int32 c = 0; for (int32 i = 0; i < E->GetAgents().Num(); ++i) if (E->IsPerson(i) && E->GetAgents()[i].Tribe == T && E->GetAgents()[i].AgeDays > 20.f) { if (c++ == N) { Id = i; break; } } }
		else Id = FCString::Atoi(*A[0]);
		const bool bAdd = A.Num() > 1 && FCString::Atoi(*A[1]) != 0; if (!bAdd) E->SelSet.Reset();
		if (Id >= 0) { E->SelSet.AddUnique(Id); E->Selected = Id; } else E->Selected = INDEX_NONE;
		UE_LOG(LogTemp, Log, TEXT("[PTOrder] selected %d (set %d)"), Id, E->SelSet.Num()); } }));
static FAutoConsoleCommandWithWorldAndArgs GOOrder(TEXT("pt.order"), TEXT("pt.order <x> <y> : right-click at a world point (context order) | pt.order near <kind 1 tree|5 rock|7 carcass|9 site|3 animal> : nearest such target"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (A.Num() < 2) return; FVector P;
		if (A[0] == TEXT("near")) { const int32 K = FCString::Atoi(*A[1]); const int32 Me = E->SelSet.Num() ? E->SelSet[0] : E->Selected; if (!E->GetAgents().IsValidIndex(Me)) return; P = E->FindNearTarget(K, E->GetAgents()[Me].Pos); }
		else P = FVector(FCString::Atof(*A[0]), FCString::Atof(*A[1]), 0.f);
		P.Z = E->GetAgents().IsValidIndex(E->Selected) ? E->GetAgents()[E->Selected].Pos.Z : 0.f; E->IssueOrder(P); } }));
static FAutoConsoleCommandWithWorldAndArgs GOStore(TEXT("pt.store"), TEXT("pt.store <tribe> <kind 0 food|1 wood|2 stone|3 hide> <x> <y> : place a store | pt.store list"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (A.Num() && A[0] == TEXT("list")) { for (int32 s = 0; s < E->Stores.Num(); ++s) { const FPTStore& S = E->Stores[s]; UE_LOG(LogTemp, Log, TEXT("[PTStore] #%d tribe %d %s%s %.0f/%.0f spoiled %.0f at %s"), s, S.Tribe, PTStoreName(S.Kind), S.bGround ? TEXT(" (ground)") : TEXT(""), S.Amount, S.Cap, S.Spoiled, *S.Pos.ToCompactString()); } return; }
		if (A.Num() >= 4) E->AddStore(FCString::Atoi(*A[0]), FCString::Atoi(*A[1]), FVector(FCString::Atof(*A[2]), FCString::Atof(*A[3]), 0.f)); } }));
static FAutoConsoleCommandWithWorldAndArgs GOFollow(TEXT("pt.follow"), TEXT("pt.follow <agent id | -1>: camera follows a person"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) E->FollowAgent = A.Num() ? FCString::Atoi(*A[0]) : E->Selected; }));

FVector UPTEcosystemSubsystem::FindNearTarget(int32 K, const FVector& P) const
{
	FVector B = P; float BD = 1e18f;
	auto Try = [&](const FVector& X) { const float D = FVector::DistSquared2D(X, P); if (D < BD) { BD = D; B = X; } };
	if (K == 1 || K == 5) for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && TreeKind.IsValidIndex(k) && TreeKind[k] == (K == 1 ? 1 : 2)) Try(FVector(TreeObs[k].X, TreeObs[k].Y, P.Z));
	if (K == 7) for (const FPTCarcass& C : Carcasses) if (C.Meat > 0.f) Try(C.Pos);
	if (K == 9) for (const FPTSite& S : Sites) if (!S.bDone) Try(S.Pos);
	if (K == 3) for (const FPTAgent& A : Agents) if (A.bAlive && !Species[A.Species]->bIsHuman && Species[A.Species]->Movement == EPTMovement::Ground) Try(A.Pos);
	if (K == 2) for (const FVector& X : BushPos) Try(X);
	return B;
}

// Stores are the truth: anything the older AI added to/removed from the tribe stock is applied to the stores, then the HUD stock is set to what is stored.
void UPTEcosystemSubsystem::SyncStores()
{
	if (!Res) return;
	static const EResourceType KT[7] = { EResourceType::Food, EResourceType::Wood, EResourceType::Stone, EResourceType::Hides, EResourceType::Fish, EResourceType::Bone, EResourceType::Grass };
	for (int32 t = 0; t < Tribes.Num() && t < 4; ++t) for (int32 k = 0; k < 7; ++k)
	{
		const ETribe Tr = Tribes[t].Tribe;
		const float Cur = Res->GetAmount(Tr, KT[k]) + (k == 2 ? Res->GetAmount(Tr, EResourceType::Flint) : 0);
		float D = Cur - LastSync[t][k];
		if (D > 0.f)
		{ // put into stores; overflow piles on the ground beside the village
			for (int32 s = 0; s < Stores.Num() && D > 0.f; ++s) { FPTStore& S = Stores[s]; if (S.Tribe != t || S.Kind != k || S.bGround) continue; const float A = FMath::Min(D, S.Cap - S.Amount); if (A > 0.f) { S.Amount += A; D -= A; } }
			if (D > 0.5f) { int32 G = INDEX_NONE; for (int32 s = 0; s < Stores.Num(); ++s) if (Stores[s].Tribe == t && Stores[s].Kind == k && Stores[s].bGround && FVector::DistSquared2D(Stores[s].Pos, Tribes[t].Village) < 1500.f * 1500.f) G = s; if (G == INDEX_NONE) G = AddStore(t, k, Tribes[t].Village + FVector(300.f * (k - 1.5f), -700.f, 0.f), true); Stores[G].Cap = 100000.f; Stores[G].Amount += D; }
		}
		else if (D < 0.f)
		{ // taken out (eating, building, crafting): from ground piles near home first, then stores
			D = -D;
			for (int32 pass = 0; pass < 2 && D > 0.f; ++pass) for (FPTStore& S : Stores) { if (S.Tribe != t || S.Kind != k || S.bGround != (pass == 0)) continue; const float A = FMath::Min(D, S.Amount); S.Amount -= A; D -= A; }
		}
		bStoreDirty = true;
		const int32 Want = FMath::RoundToInt(StoreTotal(t, k)); // round, not floor: 7.9999 hides must stay 8
		if (k == 2)
		{ // keep stone/flint split roughly; flint is about a quarter of the pile
			const int32 Fl = Want / 4, St = Want - Fl;
			const int32 CS = Res->GetAmount(Tr, EResourceType::Stone), CF = Res->GetAmount(Tr, EResourceType::Flint);
			if (St > CS) Res->AddResource(Tr, EResourceType::Stone, St - CS); else if (St < CS) Res->RemoveResource(Tr, EResourceType::Stone, CS - St);
			if (Fl > CF) Res->AddResource(Tr, EResourceType::Flint, Fl - CF); else if (Fl < CF) Res->RemoveResource(Tr, EResourceType::Flint, CF - Fl);
		}
		else
		{
			const int32 C = Res->GetAmount(Tr, KT[k]);
			if (Want > C) Res->AddResource(Tr, KT[k], Want - C); else if (Want < C) Res->RemoveResource(Tr, KT[k], C - Want);
		}
		LastSync[t][k] = Res->GetAmount(Tr, KT[k]) + (k == 2 ? Res->GetAmount(Tr, EResourceType::Flint) : 0);
	}
	Stores.RemoveAll([](const FPTStore& S) { return S.bGround && S.Amount < 0.5f && !S.bClaimed; });
}

// drag-box: ScreenPts are the world positions inside the box, pre-projected by the controller (x,y screen, z unused) - the controller passes world-space agent ids instead via SelSet
void UPTEcosystemSubsystem::SelectBox(const TArray<FVector>& Ids, int32 Tribe, bool bAdd)
{
	if (!bAdd) SelSet.Reset();
	for (const FVector& V : Ids) { const int32 I = (int32)V.X; if (IsPerson(I) && Agents[I].Tribe == Tribe) SelSet.AddUnique(I); }
	Selected = SelSet.Num() ? SelSet[0] : INDEX_NONE;
	UE_LOG(LogTemp, Log, TEXT("[PTOrder] box selected %d"), SelSet.Num());
}

// ---------------------------------------------------------------------------------------------
// S8: what each person is visibly doing (procedural action layer in PTPersonAnim).
// Order work at the target, autonomous work by role, rest, needs, family and age all map to an action.
// ---------------------------------------------------------------------------------------------
static int32 GPTStalkOn = 1; static FAutoConsoleVariableRef CVStalkOn(TEXT("pt.stalk"), GPTStalkOn, TEXT("hunters creep up on prey (stalk pose) for the last 25 m"));
int32 UPTEcosystemSubsystem::PersonAction(int32 I)
{
	if (!Agents.IsValidIndex(I)) return 0;
	if (const int32* F = AnimForce.Find(I)) return *F;
	const FPTAgent& A = Agents[I];
	if (SwimSurf.Contains(I)) return A.Speed > 25.f ? 30 : 31; // in deep water: swim (breaststroke) or tread water
	UWorld* W = GetWorld(); const float Now = W ? W->GetTimeSeconds() : 0.f;
	if (Now - BabyT > 1.f)
	{ // mothers of infants carry them
		BabyT = Now; BabyMothers.Reset();
		for (const FPTAgent& B : Agents) if (B.bAlive && B.Mother != INDEX_NONE && Species.IsValidIndex(B.Species) && Species[B.Species]->bIsHuman && B.AgeDays < Species[B.Species]->MaturityDays * 0.12f) BabyMothers.Add(B.Mother);
		if (!GPTBabyProp) // demo: a real baby pawn in its mother's arms instead of the hide bundle (it rides at her chest; see GPTBabyHolder in PTEcosystemSubsystem.cpp)
		{
			GPTBabyHolder.Reset();
			for (int32 b = 0; b < Agents.Num(); ++b) { FPTAgent& B = Agents[b]; if (B.bAlive && Agents.IsValidIndex(B.Mother) && Agents[B.Mother].bAlive && Species.IsValidIndex(B.Species) && Species[B.Species]->bIsHuman && B.AgeDays < Species[B.Species]->MaturityDays * 0.12f) { GPTBabyHolder.Add(b, B.Mother); B.Pos = Agents[B.Mother].Pos; B.Target = B.Pos; } }
		}
	}
	const UPTSpeciesData* D = Species.IsValidIndex(A.Species) ? Species[A.Species] : nullptr;
	extern float GPTTeenWork; // a teen of ~13+ with a job of their own works like an adult (does not play with the ball at work)
	const bool bChild = D && A.AgeDays < D->MaturityDays && !(A.AgeDays >= D->MaturityDays * GPTTeenWork && Soc.IsValidIndex(I) && (int32)Soc[I].Job >= 1 && (int32)Soc[I].Job <= 9);
	const bool bElder = A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.78f;
	const bool bMoving = A.Speed > 25.f;
	if (A.Health < 30.f || A.Wounds > 40.f) return 24; // hurt
	if (const FPTOrder* O = Orders.Find(I))
	{
		if (O->CarryAmt > 0) return 6;
		if (O->bDefending) return 23;
		// only work where the job is: someone stopped short of the site (blocked, waiting, queueing) stands instead of miming it in mid-field
		// same reach the order's work progresses at (Orders tick): no miming the job before the work actually counts
		float Reach = 110.f;
		if (O->Type == 1 || O->Type == 5) Reach = (TreeObs.IsValidIndex(O->Aux) ? TreeObs[O->Aux].Z : 60.f) + 70.f;
		if (O->Type == 8) Reach = 190.f; if (O->Type == 9) Reach = 330.f;
		bool bAtJob = O->Pos.IsNearlyZero() || FVector::DistSquared2D(A.Pos, O->Pos) < FMath::Square(Reach + 40.f);
		if (O->Type == 6) { float RD = 1e9f; NearestRiver(A.Pos, &RD); bAtJob = RD < 450.f; }
		if (!bMoving && bAtJob)
		{
			switch (O->Type)
			{
			case 1: return 1; case 2: return 4; case 3: return 22; case 4: return 23; case 5: return 5; case 6: return 11; case 7: return 20;
			case 8: return 8; case 9: return 7; case 10: return 19; case 11: return 28; default: break;
			}
		}
	}
	if (const int32 RA = RitualAction(I)) return RA;
	{ extern TMap<int32, int32> GPTCapGuard; const int32* Gd = GPTCapGuard.Find(A.Tribe); if (Gd && *Gd == I && !bMoving) return 42; } // 16 Dec: the captives' guard stands watch, spear ready
	if (A.bCaptive && A.Speed < 15.f) { const FVector Cg = S2AltarFire(A.Tribe, FVector(1e9f), 3); if (Cg.X < 1e8f && FVector::DistSquared2D(A.Pos, Cg) < 150.f * 150.f) return (I % 2) ? 37 : 12; // caged: kneeling with the head bowed, or sitting hunched
		const float Hr = Time ? Time->GetTimeOfDay() : 12.f; if (Hr >= 7.f && Hr < 18.5f) return (I % 3 == 0) ? 2 : 3; return 12; } // forced work: scraping hides or knapping stone; at night sitting by the fire // 16 Dec: rites have their own movements
	if (A.Carry > 0 || A.CarrySpecies != INDEX_NONE) return 6;
	if (const FPTFetch* Fe = HutFetch.Find(I)) if (Fe->Amt > 0 && A.State == EPTCreatureState::Work) return 6; // carrying poles / grass / hides to the hut being raised
	if (const FPTFetch* Fe = Fetch.Find(I)) if (Fe->Amt > 0) return 6; // storage: hauling building material from the store pile
	if (MealHeld.Contains(I)) return 6; // carrying a meal from the food store to the fire
	if (const float* EU = EatUntil.Find(I)) if (*EU > Now && !bMoving) return 10; // eating at the fire
	if (const int32 SA = SocialAction(I)) return SA; // S11: gatherings, family and social life
	{ // routines: at night a resting villager who has reached home lies down to sleep (kids too), not sit/crouch on the bedding
		const float Hr = Time ? Time->GetTimeOfDay() : 12.f;
		if (!bMoving && A.State == EPTCreatureState::Rest && (Hr < 5.5f || Hr >= 21.5f)) return 13;
	}
	if (BabyMothers.Contains(I) && !bChild) return 25;
	if (bChild) return (!bMoving && ((I + (int32)(Now / 15.f)) % 3 != 0)) ? 26 : 0; // routines: idle kids play with their toy ball two windows in three
	if (bMoving && GPTStalkOn && A.State == EPTCreatureState::Hunt && A.Speed < 260.f && !SwimSurf.Contains(I) && Agents.IsValidIndex(A.TargetAgent) && FVector::DistSquared2D(Agents[A.TargetAgent].Pos, A.Pos) < 2500.f * 2500.f) return 32; // 16 Dec: stalking - creeping the last 25 m up to the prey
	if (bMoving) return bElder ? 27 : 0;
	switch (A.State)
	{
	case EPTCreatureState::Rest: return A.Energy < 35.f ? 13 : 12;
	case EPTCreatureState::Drink: return 11;
	case EPTCreatureState::EatCarcass: return 10;
	case EPTCreatureState::Attack: case EPTCreatureState::Raid: return 23;
	case EPTCreatureState::Hunt: case EPTCreatureState::Ambush: if (!Agents.IsValidIndex(A.TargetAgent)) return 32; return (Agents.IsValidIndex(A.TargetAgent) && FVector::DistSquared2D(Agents[A.TargetAgent].Pos, A.Pos) > 300.f * 300.f) ? 21 : 22; // 16 Dec: at range they throw, close in they stab
	case EPTCreatureState::Work: return WorkAction(I, Now);
	default: break;
	}
	// idle in camp: free-will chores and social life, varied per person and over time.
	// Fire and cooking chores only by a real fire - elsewhere the same slot is sitting or talking.
	static const int32 Idle[12] = { 0, 14, 12, 8, 2, 3, 9, 14, 29, 17, 16, 18 };
	if (A.Mate != INDEX_NONE && Agents.IsValidIndex(A.Mate) && FVector::DistSquared2D(Agents[A.Mate].Pos, A.Pos) < 160.f * 160.f && ((I + (int32)(Now / 30.f)) % 5 == 0)) return 15;
	const int32 Pick = Idle[(I * 5 + (int32)(Now / 18.f)) % 12];
	if ((Pick == 8 || Pick == 9) && !NearFire(A.Pos, 260.f)) return Pick == 8 ? 12 : 14;
	if ((Pick == 2 || Pick == 3) && !NearFire(A.Pos, 400.f) && FVector::DistSquared2D(A.Pos, CampAt(A.Tribe, 150.f, -250.f)) > 350.f * 350.f) return Pick == 2 ? 12 : 14; // no tool work out in the field
	return Pick;
}

// ---- location-aware work: the animation matches the job AND what is actually next to the person ----
// PTAct ids (PTPersonAnim.cpp): 2 knap, 3 scrape, 4 gather, 5 dig, 7 build, 8 tend fire, 9 cook, 11 drink/fetch water, 12 sit, 14 talk, 18 pray, 19 heal, 20 butcher, 22 spear stab
bool UPTEcosystemSubsystem::NearFire(const FVector& P, float R) const
{
	for (const FVector& F : FirePos) if (FVector::DistSquared2D(F, P) < R * R) return true;
	return false;
}
int32 UPTEcosystemSubsystem::WorkAction(int32 I, float Now)
{
	const FPTAgent& A = Agents[I];
	const float R2 = 320.f * 320.f;
	// not at the work spot yet (or blocked short of it): stand, don't mime the job in the wrong place
	if (FVector::DistSquared2D(A.Pos, A.Target) > 420.f * 420.f) return 0;
	// a carcass being worked
	if (Carcasses.IsValidIndex(A.TargetCarcass) && FVector::DistSquared2D(Carcasses[A.TargetCarcass].Pos, A.Pos) < R2) return 20;
	const EPTJob J = Soc.IsValidIndex(I) && Soc[I].bInit ? Soc[I].Job : EPTJob::None;
	const bool bAlt = ((I * 7 + (int32)(Now / 25.f)) % 3) == 0; // a little variety every 25 s
	// at an unfinished building site: build
	if (Soc.IsValidIndex(I) && Sites.IsValidIndex(Soc[I].Site) && !Sites[Soc[I].Site].bDone && FVector::DistSquared2D(Sites[Soc[I].Site].Pos, A.Pos) < 520.f * 520.f) return 7;
	for (const FPTSite& S : Sites) if (!S.bDone && S.Tribe == A.Tribe && FVector::DistSquared2D(S.Pos, A.Pos) < 450.f * 450.f) return 7;
	// fresh start: the hut being raised is not a Site; the people around its frame build (they dug at it with a stick before)
	if (TSoc.IsValidIndex(A.Tribe) && TSoc[A.Tribe].bHutPaid && FVector::DistSquared2D(HutSpot(A.Tribe, TSoc[A.Tribe].Huts), A.Pos) < 800.f * 800.f) return 7; // lashing poles and tying on the cover (the carriers carry real loads now)
	const int32 Tb = A.Tribe;
	auto Near = [&A](const FVector& P, float Rr) { return FVector::DistSquared2D(P, A.Pos) < Rr * Rr; };
	switch (J)
	{
	case EPTJob::Toolmaker: return (Near(CampAt(Tb, 150.f, -250.f), 300.f) || NearFire(A.Pos, 300.f) || Near(S2SitePos(Tb, PTB_Workshop, FVector(1e9f)), 350.f)) ? (bAlt ? 3 : 2) : 0; // knapping only at the work spot / a fire
	case EPTJob::Tailor:    return Near(HideRackPos(Tb), 300.f) ? 3 : 0;          // scraping hides only at the frames
	case EPTJob::Builder:   { if (NearFire(A.Pos, 300.f) && bAlt) return 8;        // building only at a hut; tending the fire if beside it
		for (int32 h = 0; h < SocHutCount(Tb); ++h) if (Near(HutSpot(Tb, h), 450.f)) return 7; return 0; }
	case EPTJob::Healer:    { for (int32 k = 0; k < Soc.Num(); ++k) if (Soc[k].Injury > 0 && Agents.IsValidIndex(k) && Agents[k].bAlive && FVector::DistSquared2D(Agents[k].Pos, A.Pos) < R2) return 19;
		for (const FVector& H : HerbPos) if (FVector::DistSquared2D(H, A.Pos) < 160.f * 160.f) return 4; return Near(S2SitePos(Tb, PTB_Healer, CampAt(Tb, 500.f, 650.f)), 350.f) ? 9 : 0; } // tending a patient, picking at the herb patch, else pounding remedies at the hut
	case EPTJob::Shaman:    return NearFire(A.Pos, 400.f) && bAlt ? 17 : ((Near(TotemPos(Tb), 400.f) || Near(S2SitePos(Tb, PTB_Shrine, TotemPos(Tb)), 400.f) || NearFire(A.Pos, 400.f)) ? 18 : 0);        // praying, drumming at the fire
	case EPTJob::Carer:     return bAlt ? 14 : 12;                               // watching the children
	case EPTJob::Guard:     return 0;                                            // standing watch
	default: break;
	}
	// role work out in the land
	switch (A.Role)
	{
	case 2: { float RD = 1e9f; NearestRiver(A.Pos, &RD); return RD < 450.f ? 22 : 0; } // fisher: spear-fishing only at the water
	case 3: { float RD = 1e9f; NearestRiver(A.Pos, &RD); return RD < 450.f ? 11 : 0; } // water carrier: filling at the bank
	case 1: return NearFire(A.Pos, 400.f) ? 2 : 0;                                 // hunter in camp: knapping points by the fire
	default: break;
	}
	// gatherer: picking only at a real bush, digging roots elsewhere in the meadow
	for (const FVector& B : BerryPos) if (FVector::DistSquared2D(B, A.Pos) < 200.f * 200.f) return 4;
	for (const FVector& B : BushPos) if (FVector::DistSquared2D(B, A.Pos) < R2) return 4;
	if (NearFire(A.Pos, 260.f)) return bAlt ? 9 : 8; // by the fire: cooking or tending it
	return FVector::DistSquared2D(A.Pos, A.Target) < 200.f * 200.f ? 5 : 0; // digging roots only where they went to dig
}
void UPTEcosystemSubsystem::JobsAudit()
{
	static const TCHAR* JN[] = { TEXT("None"), TEXT("Hunter"), TEXT("Gatherer"), TEXT("Toolmaker"), TEXT("Builder"), TEXT("Tailor"), TEXT("Healer"), TEXT("Guard"), TEXT("Carer"), TEXT("Shaman"), TEXT("Child"), TEXT("Apprentice") };
	struct FS { int32 N = 0, Work = 0, At = 0, Anim = 0, Build = 0, Fake = 0; double ObjD = 0.0; int32 ObjN = 0; float MaxObjD = 0.f; };
	FS St[12]; const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	auto MinD = [](const FVector& P, const TArray<FVector>& L) { float B = 1e9f; for (const FVector& X : L) B = FMath::Min(B, (float)FVector::Dist2D(P, X)); return B; };
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || !Species.IsValidIndex(A.Species) || !Species[A.Species]->bIsHuman || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
		const int32 J = FMath::Clamp((int32)Soc[i].Job, 0, 11); FS& S = St[J]; ++S.N;
		{ const int32 Ac = PersonAction(i); static const TSet<int32> WorkActs = { 1, 2, 3, 4, 5, 7, 8, 9, 18, 19, 20, 22 }; // miming a job away from it
			if (WorkActs.Contains(Ac) && !Orders.Contains(i) && (A.Speed > 25.f || FVector::Dist2D(A.Pos, A.Target) > 420.f)) { ++S.Fake; UE_LOG(LogTemp, Display, TEXT("[PTJobs]   fake? agent %d act %d speed %.0f toTarget %.0f state %d"), i, Ac, A.Speed, FVector::Dist2D(A.Pos, A.Target), (int32)A.State); } }
		if (A.State != EPTCreatureState::Work) continue; ++S.Work;
		const bool bAt = FVector::Dist2D(A.Pos, A.Target) < 160.f && A.Speed < 25.f; if (bAt) ++S.At;
		if (bAt && PersonAction(i) != 0) ++S.Anim;
		const int32 T = A.Tribe; TArray<FVector> Obj;
		{ // helping raise a building (fresh start: most adults build the first huts): the object is the site / hut frame
			bool bBuild = Soc[i].Site != INDEX_NONE && Sites.IsValidIndex(Soc[i].Site);
			if (!bBuild && TSoc.IsValidIndex(T) && FVector::Dist2D(A.Target, HutSpot(T, TSoc[T].Huts)) < 700.f) bBuild = true;
			if (bBuild) { ++S.Build; const float D = Sites.IsValidIndex(Soc[i].Site) ? FVector::Dist2D(A.Target, Sites[Soc[i].Site].Pos) : FVector::Dist2D(A.Target, HutSpot(T, TSoc[T].Huts)); S.ObjD += D; ++S.ObjN; S.MaxObjD = FMath::Max(S.MaxObjD, D); continue; }
		}
		switch ((EPTJob)J)
		{
		case EPTJob::Gatherer: if (A.Role != 0) { float RD = 1e9f; NearestRiver(A.Target, &RD); S.ObjD += RD; ++S.ObjN; S.MaxObjD = FMath::Max(S.MaxObjD, RD); continue; } // fishers / water carriers: at the river bank
			for (int32 k = 0; k < BerryPos.Num(); ++k) if (BerryTribe[k] == T) Obj.Add(BerryPos[k]); break;
		case EPTJob::Healer: for (int32 k = 0; k < HerbPos.Num(); ++k) if (HerbTribe[k] == T) Obj.Add(HerbPos[k]); Obj.Add(S2SitePos(T, PTB_Healer, CampAt(T, 500.f, 650.f))); for (int32 k = 0; k < Agents.Num(); ++k) if (Soc.IsValidIndex(k) && Soc[k].Injury > 0) Obj.Add(Agents[k].Pos); break;
		case EPTJob::Builder: for (const FPTSite& Si : Sites) if (Si.Tribe == T) Obj.Add(Si.Pos); for (int32 h = 0; h < SocHutCount(T); ++h) Obj.Add(HutSpot(T, h)); break;
		case EPTJob::Tailor: Obj.Add(HideRackPos(T)); break;
		case EPTJob::Shaman: Obj.Add(TotemPos(T)); Obj.Add(S2SitePos(T, PTB_Shrine, TotemPos(T))); break;
		case EPTJob::Toolmaker: Obj.Add(S2SitePos(T, PTB_Workshop, CampAt(T, 150.f, -250.f))); break;
		default: break;
		}
		if (Obj.Num()) { const float D = MinD(A.Target, Obj); S.ObjD += D; ++S.ObjN; S.MaxObjD = FMath::Max(S.MaxObjD, D); }
	}
	UE_LOG(LogTemp, Display, TEXT("[PTJobs] audit at %.0fs (hour %.1f): berry bushes %d, herb plants %d"), Now, Time ? Time->GetTimeOfDay() : -1.f, BerryPos.Num(), HerbPos.Num());
	for (int32 j = 1; j < 12; ++j) if (St[j].N)
		UE_LOG(LogTemp, Display, TEXT("[PTJobs]  %-10s people=%2d working=%2d (helping build %d) atSpot=%2d animating=%2d away=%d  spot->object avg=%4.0f max=%4.0f cm"), JN[j], St[j].N, St[j].Work, St[j].Build, St[j].At, St[j].Anim, St[j].Fake, St[j].ObjN ? St[j].ObjD / St[j].ObjN : -1.0, St[j].ObjN ? St[j].MaxObjD : -1.f);
}
static FAutoConsoleCommandWithWorld GOJobsAudit(TEXT("pt.jobs.audit"), TEXT("log, per job, how many workers are at their work spot and how far that spot is from the real object they work on"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W) { if (auto* E = OEco(W)) E->JobsAudit(); }));
static FAutoConsoleCommandWithWorldAndArgs GOViewJob(TEXT("pt.view.job"), TEXT("pt.view.job <job 1-11> [nth] [dist]: camera on a worker of that job who is at their work spot"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (!A.Num()) return; const int32 J = FCString::Atoi(*A[0]); int32 Nth = A.Num() > 1 ? FCString::Atoi(*A[1]) : 0;
		for (int32 i = 0; i < E->NumAgentsDbg(); ++i) { FPTAgent* Ag = E->DebugAgent(i); if (!Ag || !Ag->bAlive || Ag->State != EPTCreatureState::Work || E->JobOf(i) != J || FVector::Dist2D(Ag->Pos, Ag->Target) > 160.f) continue;
			if (Nth-- > 0) continue; E->ViewPointAt(Ag->Pos, A.Num() > 2 ? FCString::Atof(*A[2]) : 380.f, 170.f, Ag->Yaw + 150.f, 90.f); UE_LOG(LogTemp, Log, TEXT("[PTJobs] viewing agent %d job %d action %d"), i, J, E->PersonAction(i)); return; } } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewHunt(TEXT("pt.view.hunt"), TEXT("pt.view.hunt [dist]: camera on the hunter nearest to their prey; logs every hunter and their action"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { int32 Best = -1; float BD = 1e12f;
		for (int32 i = 0; i < E->NumAgentsDbg(); ++i) { FPTAgent* Ag = E->DebugAgent(i); if (!Ag || !Ag->bAlive || Ag->State != EPTCreatureState::Hunt || !E->IsPerson(i)) continue; FPTAgent* Pr = E->DebugAgent(Ag->TargetAgent); const float D = Pr ? FVector::Dist2D(Ag->Pos, Pr->Pos) : -1.f;
			UE_LOG(LogTemp, Log, TEXT("[PTHunt] hunter %d prey %d %s dist %.0f speed %.0f action %d preyState %d"), i, Ag->TargetAgent, Pr ? *E->SpeciesNameDbg(Pr->Species) : TEXT("-"), D, Ag->Speed, E->PersonAction(i), Pr ? (int32)Pr->State : -1); const float Sc = D - (E->PersonAction(i) == 32 ? 100000.f : 0.f); if (Pr && Sc < BD) { BD = Sc; Best = i; } }
		if (Best >= 0) { E->FollowAgent = Best; UE_LOG(LogTemp, Log, TEXT("[PTHunt] following %d"), Best); } } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewBerry(TEXT("pt.view.berry"), TEXT("pt.view.berry <i> [dist] [height] [yaw] / pt.view.herb: camera on a berry bush / herb plant"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { const int32 i = A.Num() ? FCString::Atoi(*A[0]) : 0; if (!E->BerryPos.IsValidIndex(i)) return;
		E->ViewPointAt(E->BerryPos[i], A.Num() > 1 ? FCString::Atof(*A[1]) : 450.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 180.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f, 60.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewHerb(TEXT("pt.view.herb"), TEXT("pt.view.herb <i> [dist] [height] [yaw]: camera on a herb plant"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { const int32 i = A.Num() ? FCString::Atoi(*A[0]) : 0; if (!E->HerbPos.IsValidIndex(i)) return;
		E->ViewPointAt(E->HerbPos[i], A.Num() > 1 ? FCString::Atof(*A[1]) : 250.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 120.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f, 30.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GOAnim(TEXT("pt.anim"), TEXT("pt.anim <action 0-29 | -1 clear> [agent id]: force a person's action animation (posed and selected people when no id)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (!A.Num()) return; const int32 Act = FCString::Atoi(*A[0]);
		TArray<int32> Who; if (A.Num() > 1) Who.Add(FCString::Atoi(*A[1])); else { for (int32 i : E->Posed) Who.Add(i); for (int32 i : E->SelSet) Who.AddUnique(i); }
		if (Act < 0) { if (A.Num() > 1) E->AnimForce.Remove(Who[0]); else E->AnimForce.Reset(); } else for (int32 i : Who) E->AnimForce.Add(i, Act);
		UE_LOG(LogTemp, Log, TEXT("[PTAnim] action %d on %d people"), Act, Who.Num()); } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewAgent(TEXT("pt.view.agent"), TEXT("pt.view.agent <id> [dist=220] [h=60] [yawoff=90]: low close camera on one person or animal (17 Dec: pose checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { if (!A.Num()) return; const int32 i = FCString::Atoi(*A[0]); const auto& Ag = E->GetAgents(); if (!Ag.IsValidIndex(i)) return;
		E->ViewPointAt(Ag[i].Pos, A.Num() > 1 ? FCString::Atof(*A[1]) : 220.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 60.f, Ag[i].Yaw + (A.Num() > 3 ? FCString::Atof(*A[3]) : 90.f), 35.f); } }));
// S9 test hooks: hit reactions and death falls on posed / selected people (or one id)
static void PTWho(UPTEcosystemSubsystem* E, const TArray<FString>& A, int32 Arg, TArray<int32>& Who) { if (A.Num() > Arg) Who.Add(FCString::Atoi(*A[Arg])); else { for (int32 i : E->Posed) Who.Add(i); for (int32 i : E->SelSet) Who.AddUnique(i); } }
static FAutoConsoleCommandWithWorldAndArgs GOHurt(TEXT("pt.hurt"), TEXT("pt.hurt <damage> [id]: wound posed/selected people (hit reaction)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { TArray<int32> Who; PTWho(E, A, 1, Who); const float D = A.Num() ? FCString::Atof(*A[0]) : 8.f;
		for (int32 i : Who) if (FPTAgent* Ag = E->DebugAgent(i)) if (Ag->bAlive) Ag->Health = FMath::Max(31.f, Ag->Health - D); } }));
static FAutoConsoleCommandWithWorldAndArgs GOKillP(TEXT("pt.killp"), TEXT("pt.killp [id]: kill one posed/selected person (death fall + corpse)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { TArray<int32> Who; PTWho(E, A, 0, Who);
		if (Who.Num() && E->DebugAgent(Who[0])) { E->Posed.Remove(Who[0]); E->AnimForce.Remove(Who[0]); E->DebugKill(Who[0]); UE_LOG(LogTemp, Log, TEXT("[PTAnim] killed %d corpses=%d"), Who[0], E->CorpsePersons.Num()); } } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewFire(TEXT("pt.viewfire"), TEXT("pt.viewfire <i> [dist] [height] [yaw]: camera on a campfire"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { const int32 i = A.Num() ? FCString::Atoi(*A[0]) : 0; if (!E->FirePos.IsValidIndex(i)) return;
		E->ViewPointAt(E->FirePos[i], A.Num() > 1 ? FCString::Atof(*A[1]) : 260.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 120.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f, 30.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GOViewCorpse(TEXT("pt.viewcorpse"), TEXT("pt.viewcorpse [dist] [height] [yaw]: camera on the latest villager corpse"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { for (auto& KV : E->CorpsePersons) if (KV.Value) {
		E->ViewPointAt(KV.Value->GetActorLocation(), A.Num() > 0 ? FCString::Atof(*A[0]) : 260.f, A.Num() > 1 ? FCString::Atof(*A[1]) : 140.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 30.f, 20.f); break; } } }));
static FAutoConsoleCommandWithWorldAndArgs GODeadPose(TEXT("pt.deadpose"), TEXT("pt.deadpose <0|1>: debug: posed people play the death clip (no kill)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { const bool bD = A.Num() && FCString::Atoi(*A[0]) != 0; int32 k = 0;
		for (int32 i : E->Posed) if (FPTAgent* Ag = E->DebugAgent(i)) if (APTPerson* P = E->DebugPerson(Ag->Person)) { P->SetDead(bD, k++);
			UE_LOG(LogTemp, Log, TEXT("[PTAnim] deadpose %s bounds %s vis=%d"), *P->GetName(), *P->Body->Bounds.Origin.ToCompactString(), P->Body->IsVisible() ? 1 : 0); } } }));
static FAutoConsoleCommandWithWorldAndArgs GOCorpseInfo(TEXT("pt.corpseinfo"), TEXT("log corpse actors"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) for (auto& KV : E->CorpsePersons) if (KV.Value) UE_LOG(LogTemp, Log, TEXT("[PTAnim] corpse %s loc %s bounds %s r=%.0f hidden=%d vis=%d mesh=%s"), *KV.Value->GetName(), *KV.Value->GetActorLocation().ToCompactString(), *KV.Value->Body->Bounds.Origin.ToCompactString(), KV.Value->Body->Bounds.SphereRadius, KV.Value->IsHidden() ? 1 : 0, KV.Value->Body->IsVisible() ? 1 : 0, KV.Value->Body->GetSkeletalMeshAsset() ? *KV.Value->Body->GetSkeletalMeshAsset()->GetName() : TEXT("none")); }));

APTPerson* UPTEcosystemSubsystem::DebugPerson(int32 P) const { return PersonPool.IsValidIndex(P) ? PersonPool[P].Get() : nullptr; }


static FAutoConsoleCommandWithWorldAndArgs GOViewStore(TEXT("pt.viewstore"), TEXT("pt.viewstore <i> [dist] [height] [yaw]: camera on a store"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = OEco(W)) { const int32 i = A.Num() ? FCString::Atoi(*A[0]) : 0; if (!E->Stores.IsValidIndex(i)) return;
		E->ViewPointAt(E->Stores[i].Pos, A.Num() > 1 ? FCString::Atof(*A[1]) : 300.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 150.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f, 30.f); } }));

static FAutoConsoleCommandWithWorld GPTDbgTreeScr(TEXT("pt.dbg.treescreen"), TEXT("log where cuttable trees are on screen (UI tests)"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr; if (!E || !PC) return;
	int32 N = 0, K1 = 0, Pr = 0; float MinD = 1e9f; const FVector CamL = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector; for (int32 k = 0; k < E->TreeObs.Num(); ++k) if (E->TreeKind.IsValidIndex(k) && E->TreeKind[k] == 1) { ++K1; MinD = FMath::Min(MinD, (float)FVector::Dist2D(CamL, FVector(E->TreeObs[k]))); } UE_LOG(LogTemp, Log, TEXT("[PTTreeScr] %d trees of kind 1, nearest %.0f cm from camera at %s"), K1, MinD, *CamL.ToCompactString());
	for (int32 k = 0; k < E->TreeObs.Num() && N < 12; ++k) { if (!E->TreeKind.IsValidIndex(k) || E->TreeKind[k] != 1 || E->TreeObs[k].Z <= 0.f) continue; bool bOk = false; const FVector P(E->TreeObs[k].X, E->TreeObs[k].Y, E->TraceGroundPub(E->TreeObs[k].X, E->TreeObs[k].Y, bOk) + 150.f); FVector2D S; if (PC->ProjectWorldLocationToScreen(P, S) && S.X > 40 && S.Y > 80 && S.X < 1600 && S.Y < 940) { UE_LOG(LogTemp, Log, TEXT("[PTTreeScr] tree %d trunk on screen at %.0f %.0f"), k, S.X, S.Y); ++N; } }
}));

static FAutoConsoleCommandWithWorld GPTDbgMeshes(TEXT("pt.dbg.meshes"), TEXT("log every instanced and plain mesh type in the world now, with counts (fault finding)"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	if (!W) return; TMap<FString, int32> Cnt; TMap<FString, FString> Info;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		TArray<UStaticMeshComponent*> Cs; It->GetComponents(Cs);
		for (UStaticMeshComponent* C : Cs) if (C && C->GetStaticMesh())
		{
			const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C); const FString K = FString::Printf(TEXT("%s %s"), I ? TEXT("ISM") : TEXT("SMC"), *C->GetStaticMesh()->GetName());
			Cnt.FindOrAdd(K) += I ? I->GetInstanceCount() : 1;
			if (!Info.Contains(K)) Info.Add(K, FString::Printf(TEXT("h %.0f owner %s class %s coll %d"), C->GetStaticMesh()->GetBounds().BoxExtent.Z * 2.f, *It->GetName(), *It->GetClass()->GetName(), (int32)C->GetCollisionEnabled()));
		}
	}
	for (const auto& P : Cnt) if (P.Value > 0) UE_LOG(LogTemp, Log, TEXT("[PTMeshes] %s x%d %s"), *P.Key, P.Value, *Info.FindRef(P.Key));
}));

// 16 Dec (Gideon: "people are not even looking in the right directions while building"): a person at work turns to face what they work on -
// the hut frame or site (the nearest stretch of a palisade), the fire, the hide rack, the bush, the patient, the carcass, the shrine, the workshop.
bool UPTEcosystemSubsystem::WorkFocus(int32 I, int32 Act, FVector& F)
{
	if (!Agents.IsValidIndex(I)) return false; const FPTAgent& A = Agents[I]; const int32 Tb = A.Tribe;
	float Best = 1e18f; bool bAny = false;
	auto Try = [&](const FVector& P, float MaxD) { const float D2 = FVector::DistSquared2D(P, A.Pos); if (D2 < MaxD * MaxD && D2 < Best && D2 > 1.f) { Best = D2; F = P; bAny = true; } };
	auto SitePt = [&](const FPTSite& S) { if (S.Type == PTB_Palisade || S.Type == PTB_Gate) { const FVector Ax = FRotator(0, S.Yaw, 0).Vector(); const float u = FMath::Clamp((float)FVector::DotProduct(A.Pos - S.Pos, Ax), -200.f, 200.f); return S.Pos + Ax * u; } return S.Pos; };
	{ extern TMap<int32, int32> GPTCapGuard; extern TMap<int32, FVector> GPTCapCentre; const int32* Gd = GPTCapGuard.Find(Tb); if (Gd && *Gd == I && Act == 42) { F = GPTCapCentre.FindRef(Tb); return FVector::DistSquared2D(F, A.Pos) > 1.f; } } // the guard watches the captives
	switch (Act)
	{
	case 7: // building
		if (Soc.IsValidIndex(I) && Sites.IsValidIndex(Soc[I].Site)) Try(SitePt(Sites[Soc[I].Site]), 900.f);
		if (!bAny) for (const FPTSite& S : Sites) if (!S.bDone && S.Tribe == Tb) Try(SitePt(S), 900.f);
		if (!bAny && TSoc.IsValidIndex(Tb)) { if (TSoc[Tb].bHutPaid) Try(HutSpot(Tb, TSoc[Tb].Huts), 1000.f); if (!bAny) for (int32 h = 0; h < SocHutCount(Tb); ++h) Try(HutSpot(Tb, h), 700.f); }
		return bAny;
	case 8: case 9: for (const FVector& P : FirePos) Try(P, 500.f); return bAny; // tending / cooking at the fire
	case 2: case 3: // knapping / scraping
		if (Soc.IsValidIndex(I) && Soc[I].Job == EPTJob::Tailor) { Try(HideRackPos(Tb), 500.f); return bAny; }
		Try(S2SitePos(Tb, PTB_Workshop, FVector(1e9f)), 450.f); if (!bAny) for (const FVector& P : FirePos) Try(P, 500.f); return bAny;
	case 4: for (const FVector& B : BerryPos) Try(B, 260.f); for (const FVector& B : BushPos) Try(B, 260.f); return bAny; // picking at a bush
	case 19: for (int32 k = 0; k < Soc.Num() && k < Agents.Num(); ++k) if (k != I && Soc[k].Injury > 0 && Agents[k].bAlive) Try(Agents[k].Pos, 300.f); return bAny; // tending a patient
	case 20: if (Carcasses.IsValidIndex(A.TargetCarcass)) Try(Carcasses[A.TargetCarcass].Pos, 400.f); return bAny; // butchering
	case 17: case 18: Try(TotemPos(Tb), 500.f); Try(S2SitePos(Tb, PTB_Shrine, FVector(1e9f)), 500.f); Try(S2SitePos(Tb, PTB_RitualGround, FVector(1e9f)), 800.f); for (const FVector& P : FirePos) Try(P, 500.f); return bAny; // praying / drumming
	default: return false;
	}
}
static int32 GPTFaceWork = 1; static FAutoConsoleVariableRef CVPTFaceWork(TEXT("pt.facework"), GPTFaceWork, TEXT("people at work turn to face what they work on (1 on)"));
float GPTWalkCamD = 420.f, GPTWalkCamH = 110.f; static FAutoConsoleVariableRef CVWcD(TEXT("pt.walkcam.d"), GPTWalkCamD, TEXT("walkcam distance")); static FAutoConsoleVariableRef CVWcH(TEXT("pt.walkcam.h"), GPTWalkCamH, TEXT("walkcam height"));
float GPTWalkCamL = 0.f; static FAutoConsoleVariableRef CVWcL(TEXT("pt.walkcam.l"), GPTWalkCamL, TEXT("walkcam: look-at raised this much"));
int32 GPTWalkCamF = 0; static FAutoConsoleVariableRef CVWcF(TEXT("pt.walkcam.f"), GPTWalkCamF, TEXT("walkcam -2 picks women only"));
int32 GPTWalkCam = -1; static FAutoConsoleVariableRef CVWalkCam(TEXT("pt.walkcam"), GPTWalkCam, TEXT("test: side-on camera beside this person (-1 off)"));
void UPTEcosystemSubsystem::FaceWork(float Dt)
{
	{ extern int32 GPTWalkCam; static int32 WcPick = -1; if (GPTWalkCam == -2) { if (!Agents.IsValidIndex(WcPick) || !Agents[WcPick].bAlive || Agents[WcPick].Speed < 40.f) { WcPick = -1; for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Tribe == UITribe && IsPerson(i) && (!GPTWalkCamF || Agents[i].bFemale) && Agents[i].Speed > 70.f && Agents[i].Speed < 200.f && !Agents[i].bCaptive) { WcPick = i; break; } } if (Agents.IsValidIndex(WcPick)) { const FPTAgent& W = Agents[WcPick]; ViewPoint(W.Pos + FVector(0, 0, GPTWalkCamL), GPTWalkCamD, GPTWalkCamH, W.Yaw + 90.f); } } if (GPTWalkCam >= 0 && Agents.IsValidIndex(GPTWalkCam) && Agents[GPTWalkCam].bAlive) { const FPTAgent& W = Agents[GPTWalkCam]; ViewPoint(W.Pos, 420.f, 110.f, W.Yaw + 90.f); } } // test: a side-on camera that walks beside one person
	if (!GPTFaceWork) return;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		FPTAgent& A = Agents[i]; if (!A.bAlive || A.Speed > 15.f || !IsPerson(i) || Orders.Contains(i)) continue; // orders turn their own people
		if (Soc.IsValidIndex(i) && (Soc[i].Gath || Soc[i].Ritual)) continue; // gatherings and rites face the circle
		const int32 Act = PersonAction(i); FVector Fp;
		if (!WorkFocus(i, Act, Fp)) continue;
		A.Yaw = FMath::FixedTurn(A.Yaw, (Fp - A.Pos).Rotation().Yaw, 240.f * Dt);
	}
}
static FAutoConsoleCommandWithWorld GPTFaceAudit(TEXT("pt.facework.audit"), TEXT("log how far people at work face away from what they work on"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
	int32 N = 0, Bad = 0; double Sum = 0.0; TMap<int32, int32> ByAct, BadAct;
	for (int32 i = 0; i < E->GetAgents().Num(); ++i)
	{
		const FPTAgent& A = E->GetAgents()[i]; if (!A.bAlive || A.Speed > 15.f || !E->IsPerson(i)) continue;
		const int32 Act = E->PersonAction(i); FVector F; if (!E->WorkFocus(i, Act, F)) continue;
		const float Err = FMath::Abs(FRotator::NormalizeAxis((F - A.Pos).Rotation().Yaw - A.Yaw)); ++N; Sum += Err; ByAct.FindOrAdd(Act)++; if (Err > 45.f) { ++Bad; BadAct.FindOrAdd(Act)++; }
	}
	FString S; for (const auto& KV : ByAct) S += FString::Printf(TEXT(" act%d=%d(bad %d)"), KV.Key, KV.Value, BadAct.FindRef(KV.Key));
	UE_LOG(LogTemp, Log, TEXT("[PTFace] working %d, mean error %.0f deg, facing away (>45) %d:%s"), N, N ? Sum / N : 0.0, Bad, *S);
}));