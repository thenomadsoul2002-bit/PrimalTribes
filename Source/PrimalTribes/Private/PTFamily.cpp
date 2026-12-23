// PrimalTribes S11 - family life and group / tribe social activities.
// Free will first: these are things people choose to do in their own time (evenings, breaks, childhood),
// never while carrying out a player order. Gatherings are called by the chief, elders or shaman, or by the player (pt.gather).
#include "PTEcosystemSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTSpeciesData.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"

namespace PTSA { enum : uint8 { None, Sit, Talk, Hug, Greet, Play, Groom, Groomed, Grieve, Eat, Drum, Dance, Story, Fight, Cheer, Pray, Watch }; }
extern int32 GPTBirthDemoMom;
static const TCHAR* GPTGatherName[PTG_Num] = { TEXT(""), TEXT("evening fire"), TEXT("feast"), TEXT("children's games"), TEXT("wrestling and spear contest"), TEXT("council"), TEXT("newborn welcome"), TEXT("coming of age"), TEXT("dance") };
const TCHAR* UPTEcosystemSubsystem::GatherName(uint8 K) { return K < PTG_Num ? GPTGatherName[K] : TEXT(""); }

static int32 GPTFamLog = 0; static float GPTGatherMinReal = 120.f;
static FAutoConsoleVariableRef CVPTGatherMin(TEXT("pt.gather.minreal"), GPTGatherMinReal, TEXT("a gathering lasts at least this many real seconds at 1x game speed"));
extern int32 GPTRitesOff;
static FAutoConsoleVariableRef CVPTFamLog(TEXT("pt.fam.log"), GPTFamLog, TEXT("log family/social events"));

bool UPTEcosystemSubsystem::FamHuman(int32 i) const { return Agents.IsValidIndex(i) && Agents[i].bAlive && Agents[i].Species == HumanSpecies && Soc.IsValidIndex(i) && !Agents[i].bCaptive; }
bool UPTEcosystemSubsystem::FamChild(int32 i) const { const UPTSpeciesData* D = GetHumanData(); return D && Agents.IsValidIndex(i) && Agents[i].AgeDays < D->MaturityDays; }
bool UPTEcosystemSubsystem::FamElder(int32 i) const { const UPTSpeciesData* D = GetHumanData(); const float Mat = D ? FMath::Max(1.f, D->MaturityDays) : 100.f; return Agents.IsValidIndex(i) && Agents[i].LifeDays > Mat && Agents[i].AgeDays >= Mat + (Agents[i].LifeDays - Mat) * (34.f / 44.f); }
int32 UPTEcosystemSubsystem::FamFather(int32 i) const
{
	if (!Soc.IsValidIndex(i)) return INDEX_NONE;
	if (Soc[i].Father != INDEX_NONE) return Soc[i].Father;
	return Agents.IsValidIndex(Agents[i].Mother) ? Agents[Agents[i].Mother].Mate : INDEX_NONE;
}
FString UPTEcosystemSubsystem::FamName(int32 i) const { return Soc.IsValidIndex(i) && Soc[i].bInit ? Soc[i].Name : FString(TEXT("someone")); }
bool UPTEcosystemSubsystem::FamRelated(int32 a, int32 b) const
{
	if (a == b) return true;
	const FPTAgent& A = Agents[a]; const FPTAgent& B = Agents[b];
	if (A.Mother == b || B.Mother == a || FamFather(a) == b || FamFather(b) == a) return true;
	if (A.Mother != INDEX_NONE && A.Mother == B.Mother) return true;
	return false;
}
void UPTEcosystemSubsystem::FamRelatives(int32 i, TArray<int32>& Out, bool bAlive) const
{
	Out.Reset(); if (!Agents.IsValidIndex(i)) return;
	auto Add = [&](int32 j) { if (Agents.IsValidIndex(j) && j != i && (!bAlive || Agents[j].bAlive)) Out.AddUnique(j); };
	const FPTAgent& A = Agents[i];
	Add(A.Mate); Add(A.Mother); Add(FamFather(i));
	for (int32 j = 0; j < Agents.Num(); ++j)
	{
		const FPTAgent& B = Agents[j]; if (j == i || B.Species != HumanSpecies || B.Tribe != A.Tribe) continue;
		if (B.Mother == i || (Soc.IsValidIndex(j) && Soc[j].Father == i) || (A.Mother != INDEX_NONE && B.Mother == A.Mother)) Add(j);
	}
}
extern TArray<FVector> GPTBedAdult, GPTBedChild; static int32 GPTSleepBeds = 1; static FAutoConsoleVariableRef CVSleepBeds(TEXT("pt.sleep.beds"), GPTSleepBeds, TEXT("routines: villagers sleep on their hut beds"));
FVector UPTEcosystemSubsystem::FamHome(int32 i) const
{
	const FPTAgent& A = Agents[i]; if (!Tribes.IsValidIndex(A.Tribe)) return A.Pos;
	int32 Key = i; // a couple shares the woman's hut; children use their mother's
	if (FamChild(i) && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive) Key = A.Mother;
	else if (!A.bFemale && Agents.IsValidIndex(A.Mate) && Agents[A.Mate].bAlive) Key = A.Mate;
	// S14: each family sleeps inside its own hut: the family key picks a hut, members spread on the floor inside (< 2 m from the centre of a 6-7 m hut)
	const int32 NH = SocHutCount(A.Tribe);
	if (NH > 0)
	{
		const int32 Hh = (int32)(((uint32)Key * 2654435761u) % (uint32)NH);
		const FVector Hc = HutSpot(A.Tribe, Hh);
		const float a = (float)((uint32)i * 40503u % 360u) * PI / 180.f, r = 60.f + (float)((uint32)i * 2246822519u % 140u);
		if (GPTSleepBeds) // routines: sleep on this hut's own bedding (adults on the family beds, kids on the child beds), spread a little so two sleepers share a bed side by side
		{
			const TArray<FVector>& BS = (FamChild(i) && GPTBedChild.Num()) ? GPTBedChild : GPTBedAdult;
			TArray<FVector, TInlineAllocator<4>> Mine; for (const FVector& B : BS) if (FVector::Dist2D(B, Hc) < 420.f) Mine.Add(B);
			if (Mine.Num()) { const FVector B = Mine[(uint32)i % (uint32)Mine.Num()]; return FVector(B.X, B.Y, Hc.Z) + FVector(FMath::Cos(a), FMath::Sin(a), 0) * 30.f; }
		}
		return Hc + FVector(FMath::Cos(a), FMath::Sin(a), 0) * r;
	}
	// 16 Dec: no hut yet (a new camp): sleep in a ring 3-5 m round the fire, each family together, never on the fire or on each other
	const float FA = (float)((uint32)Key * 40503u % 360u) * PI / 180.f + (float)((int32)(((uint32)i * 7u) % 9u) - 4) * 0.4f; // each sleeper their own place: 9 angles x 3 rings, about 1.6 m apart (the whole clan had piled up in a 3 m heap)
	const float FR = 330.f + (float)(((uint32)i * 5u / 9u) % 3u) * 95.f;
	return FreeSpot(Tribes[A.Tribe].Village + FVector(FMath::Cos(FA), FMath::Sin(FA), 0.f) * FR, 45.f);
}
static void PTSetSoc(FPTSoc& S, uint8 Act, float Secs, int32 With = INDEX_NONE) { S.SocAct = Act; S.SocLeft = Secs; S.SocWith = With; }

void UPTEcosystemSubsystem::StartGather(int32 t, uint8 Kind, const FVector& P, float Hours, int32 Lead)
{
	if (!TSoc.IsValidIndex(t) || Kind == PTG_None || Kind >= PTG_Num) return;
	FPTTribeSoc& TS = TSoc[t];
	for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Gath && Agents.IsValidIndex(i) && Agents[i].Tribe == t) { Soc[i].Gath = 0; Soc[i].GRole = 0; }
	TS.Gather = Kind; TS.GatherPos = P; TS.GatherLeft = Hours; TS.GatherClock = 0.f; TS.GatherLead = Lead; TS.GatherN = 0;
	// who comes: everyone free, nearby and not busy with an order, injury or rite (free will: the hungry, exhausted and thirsty stay away)
	TArray<int32> Who; const FVector V = Tribes[t].Village;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (!FamHuman(i) || Agents[i].Tribe != t || Orders.Contains(i) || Soc[i].Injury || Soc[i].Ritual) continue;
		const FPTAgent& A = Agents[i];
		if (FVector::Dist2D(A.Pos, V) > 7000.f || A.Thirst > 70.f || A.Energy < 12.f) continue;
		const bool bKid = FamChild(i);
		bool bIn = true;
		switch (Kind)
		{
		case PTG_Games: bIn = bKid && A.AgeDays > GetHumanData()->MaturityDays * 0.15f; break;
		case PTG_Council: bIn = (i == TS.Chief || FamElder(i) || (Soc[i].Job == EPTJob::Shaman)) && !bKid; break;
		case PTG_Contest: bIn = !bKid || Rng.FRand() < 0.5f; break;
		case PTG_Welcome: { TArray<int32> Rel; FamRelatives(Lead, Rel, true); bIn = i == Lead || Rel.Contains(i) || Rng.FRand() < 0.35f; break; }
		case PTG_ComingOfAge: { TArray<int32> Rel; FamRelatives(Lead, Rel, true); bIn = i == Lead || Rel.Contains(i) || Rng.FRand() < 0.5f; break; }
		default: break;
		}
		if (bIn) Who.Add(i);
	}
	if (Kind == PTG_Council && TS.Chief != INDEX_NONE) Who.AddUnique(TS.Chief);
	// families sit together: order the ring by household
	auto FamKey = [&](int32 i) { const FPTAgent& A = Agents[i]; int32 K = i; if (FamChild(i) && A.Mother != INDEX_NONE) K = A.Mother; if (Agents.IsValidIndex(Agents[K].Mate) && Agents[K].Mate < K) K = Agents[K].Mate; return K * 4 + (FamChild(i) ? 2 : 0); };
	Who.Sort([&](int32 a, int32 b) { return FamKey(a) < FamKey(b); });
	TS.GatherN = Who.Num(); int32 Drummers = 0, Fighters = 0, Slot = 0;
	for (int32 i : Who)
	{
		FPTSoc& S = Soc[i]; S.Gath = Kind; S.GSlot = Slot++; S.GRole = PTSA::Sit; S.SocAct = 0; S.SocLeft = 0.f;
		const bool bKid = FamChild(i);
		switch (Kind)
		{
		case PTG_Fire: S.GRole = (i == Lead) ? PTSA::Story : (!bKid && Drummers < 2 && Rng.FRand() < 0.25f) ? (++Drummers, PTSA::Drum) : (Rng.FRand() < 0.3f ? PTSA::Talk : PTSA::Sit); break;
		case PTG_Feast: S.GRole = PTSA::Eat; break;
		case PTG_Games: S.GRole = PTSA::Play; break;
		case PTG_Contest: S.GRole = (!bKid && !FamElder(i) && Fighters < 2 && (!Agents[i].bFemale || S.GSlot >= TSoc[t].GatherN - 2)) ? (++Fighters, PTSA::Fight) : PTSA::Cheer; break;
		case PTG_Council: S.GRole = (i == TS.Chief) ? PTSA::Story : PTSA::Talk; break;
		case PTG_Welcome: S.GRole = (i == Lead) ? PTSA::Watch : (Rng.FRand() < 0.5f ? PTSA::Greet : PTSA::Hug); break;
		case PTG_ComingOfAge: S.GRole = (i == Lead) ? PTSA::Pray : PTSA::Dance; break;
		case PTG_Dance: S.GRole = (!bKid && Drummers < 2 && Rng.FRand() < 0.3f) ? (++Drummers, PTSA::Drum) : PTSA::Dance; break;
		default: break;
		}
	}
	TS.GatherN = Who.Num();
	if (Kind == PTG_Contest && Fighters < 2) { for (int32 i : Who) { Soc[i].Gath = 0; } TS.Gather = 0; UE_LOG(LogTemp, Log, TEXT("[PTFam] tribe %d: no contest, only %d fighters among %d"), t, Fighters, Who.Num()); return; }
	FString Line;
	switch (Kind)
	{
	case PTG_Fire: Line = Lead != INDEX_NONE ? FString::Printf(TEXT("The tribe gathers at the fire. Old %s tells the story of the first hunt."), *FamName(Lead)) : FString(TEXT("The tribe gathers at the fire to sing.")); break;
	case PTG_Feast: Line = TEXT("The stores are full: the tribe holds a feast."); break;
	case PTG_Games: Line = TEXT("The children run off to play their games."); break;
	case PTG_Contest: Line = TEXT("The young men wrestle and throw spears to win respect."); break;
	case PTG_Council: Line = TS.Chief != INDEX_NONE ? FString::Printf(TEXT("%s calls the elders to council."), *FamName(TS.Chief)) : FString(TEXT("The elders hold council.")); break;
	case PTG_Welcome: Line = FString::Printf(TEXT("The tribe welcomes %s's newborn."), *FamName(Lead)); break;
	case PTG_ComingOfAge: Line = FString::Printf(TEXT("%s comes of age; the tribe dances around them."), *FamName(Lead)); break;
	case PTG_Dance: Line = TEXT("Drums at dusk: the tribe dances."); break;
	default: break;
	}
	if (!Line.IsEmpty()) SocLog(t, Line);
	UE_LOG(LogTemp, Log, TEXT("[PTFam] tribe %d starts %s with %d people"), t, GatherName(Kind), Who.Num());
}

void UPTEcosystemSubsystem::EndGather(int32 t)
{
	FPTTribeSoc& TS = TSoc[t]; const uint8 K = TS.Gather;
	static const float Lift[PTG_Num] = { 0.f, 3.f, 8.f, 2.f, 3.f, 2.f, 4.f, 5.f, 5.f };
	TS.Morale = FMath::Clamp(TS.Morale + (K < PTG_Num ? Lift[K] : 0.f), 0.f, 100.f);
	TArray<int32> Fighters;
	for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].Gath && Agents.IsValidIndex(i) && Agents[i].Tribe == t)
	{
		if (Soc[i].GRole == PTSA::Fight) Fighters.Add(i);
		Soc[i].Morale = FMath::Min(100.f, Soc[i].Morale + 4.f); Soc[i].Gath = 0; Soc[i].GRole = 0;
		if (Agents[i].State == EPTCreatureState::Rest) Agents[i].State = EPTCreatureState::Wander;
	}
	if (K == PTG_Contest && Fighters.Num() >= 2)
	{
		const int32 W = Agents[Fighters[0]].Genes.Strength + Rng.FRand() * 0.4f > Agents[Fighters[1]].Genes.Strength + Rng.FRand() * 0.4f ? Fighters[0] : Fighters[1];
		const int32 L = W == Fighters[0] ? Fighters[1] : Fighters[0];
		Soc[W].Respect += 6.f; SocStory(W, FString::Printf(TEXT("Beat %s in the wrestling."), *FamName(L))); SocStory(L, FString::Printf(TEXT("Lost a wrestling bout to %s."), *FamName(W)));
		SocLog(t, FString::Printf(TEXT("%s wins the contest and earns respect."), *FamName(W)));
	}
	if (K == PTG_Feast) SocLog(t, TEXT("Bellies full, the tribe sings late into the night."));
	TS.Gather = 0; TS.GatherLead = INDEX_NONE;
}

void UPTEcosystemSubsystem::FamilyTick(float Dt)
{
	if (!Time || HumanSpecies == INDEX_NONE) return;
	const float Hour = Time->GetTimeOfDay(); const int32 Day = Time->GetDayIndex();
	float dH = Hour - FamLastHour; if (dH < 0.f) dH += 24.f; if (dH > 2.f) dH = 0.f; FamLastHour = Hour;
	for (int32 i = 0; i < Soc.Num(); ++i) if (Soc[i].SocLeft > 0.f) { Soc[i].SocLeft -= Dt; if (Soc[i].SocLeft <= 0.f) Soc[i].SocAct = 0; }
	FamAcc += Dt; if (FamAcc < 0.5f) { FamGatherMove(Dt); return; } FamAcc = 0.f;
	const UPTSpeciesData* HD = GetHumanData(); if (!HD) return;
	// births, deaths and growing up
	TSet<int32> Now;
	for (int32 i = 0; i < Agents.Num(); ++i) if (FamHuman(i)) Now.Add(i);
	if (bFamInit)
	{
		for (int32 i : FamAlive) if (!Now.Contains(i) && Agents.IsValidIndex(i) && !Agents[i].bAlive && Agents[i].Species == HumanSpecies)
		{ // grief: the family stops and mourns together
			TArray<int32> Rel; FamRelatives(i, Rel, true); int32 N = 0;
			for (int32 r : Rel) if (FamHuman(r) && !Orders.Contains(r))
			{
				PTSetSoc(Soc[r], PTSA::Grieve, 45.f, i); Soc[r].Morale = FMath::Max(0.f, Soc[r].Morale - 12.f); ++N;
				SocStory(r, FString::Printf(TEXT("Mourned %s."), *FamName(i))); S2Voice(r, TEXT("grief"));
			}
			if (N && Tribes.IsValidIndex(Agents[i].Tribe)) SocLog(Agents[i].Tribe, FString::Printf(TEXT("%s's family grieves together."), *FamName(i)));
		}
		for (int32 i : Now) if (!FamAlive.Contains(i))
		{
			const FPTAgent& A = Agents[i];
			if (A.AgeDays < HD->MaturityDays * 0.1f && Agents.IsValidIndex(A.Mother))
			{
				Soc[i].Father = Agents[A.Mother].Mate;
				if (TSoc.IsValidIndex(A.Tribe) && !TSoc[A.Tribe].Gather && !TSoc[A.Tribe].Ritual && Agents[A.Mother].bAlive && A.Mother != GPTBirthDemoMom) StartGather(A.Tribe, PTG_Welcome, Agents[A.Mother].Pos, 0.6f, A.Mother);
				if (Soc.IsValidIndex(A.Mother)) SocStory(A.Mother, TEXT("Gave birth; the tribe came to welcome the baby."));
			}
		}
		for (int32 i : FamKids) if (Now.Contains(i) && !FamChild(i) && TSoc.IsValidIndex(Agents[i].Tribe))
		{
			SocStory(i, TEXT("Came of age before the whole tribe."));
			if (!TSoc[Agents[i].Tribe].Gather && !TSoc[Agents[i].Tribe].Ritual) StartGather(Agents[i].Tribe, PTG_ComingOfAge, S2SitePos(Agents[i].Tribe, PTB_FirePit, Tribes[Agents[i].Tribe].Village), 0.8f, i);
		}
	}
	if (!bFamInit)
	{ // founding families: the starting camp already has couples, children with parents and grandparents
		for (int32 t = 0; t < Tribes.Num(); ++t)
		{
			TArray<int32> Men, Women, Kids;
			for (int32 i : Now) if (Agents[i].Tribe == t) { if (FamChild(i)) Kids.Add(i); else (Agents[i].bFemale ? Women : Men).Add(i); }
			auto ByAge = [&](int32 a, int32 b) { return Agents[a].AgeDays > Agents[b].AgeDays; };
			Men.Sort(ByAge); Women.Sort(ByAge);
			for (int32 w : Women) if (!Agents.IsValidIndex(Agents[w].Mate))
			{
				int32 Best = INDEX_NONE; float BD = 1e9f;
				for (int32 m : Men) if (!Agents.IsValidIndex(Agents[m].Mate)) { const float d = FMath::Abs(Agents[m].AgeDays - Agents[w].AgeDays); if (d < BD) { BD = d; Best = m; } }
				if (Best != INDEX_NONE && Rng.FRand() < 0.8f) { Agents[w].Mate = Best; Agents[Best].Mate = w; SocStory(w, FString::Printf(TEXT("Shares a hut with %s."), *FamName(Best))); SocStory(Best, FString::Printf(TEXT("Shares a hut with %s."), *FamName(w))); }
			}
			// children to the mothers old enough to have them; grown children of the oldest women make grandparents
			const float Mat = HD->MaturityDays;
			for (int32 c : Kids) if (!Agents.IsValidIndex(Agents[c].Mother))
			{
				TArray<int32> Can; for (int32 w : Women) if (Agents[w].AgeDays > Agents[c].AgeDays + Mat * 0.9f && FamElder(w) == false) Can.Add(w);
				if (!Can.Num()) continue; const int32 Mo = Can[(c * 7) % Can.Num()];
				Agents[c].Mother = Mo; Soc[c].Father = Agents[Mo].Mate; SocStory(c, FString::Printf(TEXT("Child of %s."), *FamName(Mo)));
			}
			for (int32 a : Women) if (!Agents.IsValidIndex(Agents[a].Mother) && !FamElder(a))
				for (int32 g : Women) if (g != a && FamElder(g) && Agents[g].AgeDays > Agents[a].AgeDays + Mat && Rng.FRand() < 0.5f) { Agents[a].Mother = g; Soc[a].Father = Agents[g].Mate; SocStory(a, FString::Printf(TEXT("Daughter of old %s."), *FamName(g))); break; }
			for (int32 a : Men) if (!Agents.IsValidIndex(Agents[a].Mother) && !FamElder(a))
				for (int32 g : Women) if (FamElder(g) && Agents[g].AgeDays > Agents[a].AgeDays + Mat && Rng.FRand() < 0.4f) { Agents[a].Mother = g; Soc[a].Father = Agents[g].Mate; SocStory(a, FString::Printf(TEXT("Son of old %s."), *FamName(g))); break; }
		}
	}
	for (int32 i : Now) if (Soc[i].Father == INDEX_NONE && Agents.IsValidIndex(Agents[i].Mother)) Soc[i].Father = Agents[Agents[i].Mother].Mate;
	FamAlive = Now; FamKids.Reset(); for (int32 i : Now) if (FamChild(i)) FamKids.Add(i); bFamInit = true;
	// tribe gatherings: called by the chief/elders on their own schedule
	for (int32 t = 0; t < TSoc.Num() && t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t];
		if (TS.Gather)
		{
			TS.GatherLeft -= dH; TS.GatherClock += 0.5f;
			int32 In = 0; for (int32 i : Now) if (Soc[i].Gath == TS.Gather && Agents[i].Tribe == t) ++In;
			if ((TS.GatherLeft <= 0.f && TS.GatherClock >= GPTGatherMinReal) || In == 0 || (TS.Ritual && !GPTRitesOff) || ((Hour >= 22.25f || Hour < 5.f) && TS.Gather != PTG_Welcome)) EndGather(t); // routines: everyone goes to bed by ~22:15
			continue;
		}
		if (TS.Ritual || !bFamAuto) continue;
		const FVector Fire = S2SitePos(t, PTB_FirePit, Tribes[t].Village + FVector(150.f, -250.f, 0));
		int32 Eld = INDEX_NONE; float Old = 0.f; for (int32 i : Now) if (Agents[i].Tribe == t && Agents[i].AgeDays > Old && !FamChild(i)) { Old = Agents[i].AgeDays; Eld = i; }
		const int32 Food = Res ? Res->GetAmount(Tribes[t].Tribe, EResourceType::Food) : 0;
		if (Hour >= 17.5f && Hour < 18.6f && Day - TS.LastFeastDay >= 3 && Food > FMath::Max(60, TS.Pop * 8))
		{ TS.LastFeastDay = Day; if (Res) Res->RemoveResource(Tribes[t].Tribe, EResourceType::Food, FMath::Max(4, TS.Pop / 2)); StartGather(t, PTG_Feast, Fire, 1.2f, Eld); }
		else if (Hour >= 19.f && Hour < 20.5f && TS.LastGatherDay != Day) { TS.LastGatherDay = Day; StartGather(t, (Day % 4 == 3) ? PTG_Dance : PTG_Fire, (Day % 4 == 3) ? S2SitePos(t, PTB_RitualGround, Fire) : S2SitePos(t, PTB_StoryCircle, Fire), 2.f, Eld); } // 16 Dec: evening stories at the story circle, dances at the ritual ground
		else if (Hour >= 15.f && Hour < 16.f && Day - TS.LastGamesDay >= 2) { TS.LastGamesDay = Day; StartGather(t, PTG_Games, FamOpenSpot(t, Tribes[t].Village), 1.f); }
		else if (Hour >= 16.2f && Hour < 17.f && Day - TS.LastContestDay >= 4) { TS.LastContestDay = Day; StartGather(t, PTG_Contest, FamOpenSpot(t, Tribes[t].Village), 0.8f); }
		else if (Hour >= 10.f && Hour < 11.f && Day - TS.LastCouncilDay >= 3) { TS.LastCouncilDay = Day; StartGather(t, PTG_Council, Tribes[t].Village + FVector(-300.f, -600.f, 0), 0.7f, TS.Chief); }
	}
	FamGatherMove(0.f);
}

// rings: families side by side, kids in the inner ring, leaders/fighters in the middle
void UPTEcosystemSubsystem::FamGatherMove(float Dt)
{
	for (int32 t = 0; t < TSoc.Num(); ++t)
	{
		const FPTTribeSoc& TS = TSoc[t]; if (!TS.Gather) continue;
		const FVector C = TS.GatherPos; const int32 N = FMath::Max(1, TS.GatherN);
		int32 FightK = 0;
		for (int32 i = 0; i < Soc.Num(); ++i)
		{
			if (Soc[i].Gath != TS.Gather || !Agents.IsValidIndex(i) || !Agents[i].bAlive || Agents[i].Tribe != t) continue;
			FPTAgent& A = Agents[i]; const FPTSoc& S = Soc[i]; const bool bKid = FamChild(i);
			FVector T; const float a = (S.GSlot + 0.5f) / N * 2.f * PI;
			const float Rb = TS.Gather == PTG_Council ? 170.f : TS.Gather == PTG_Welcome ? 180.f : 260.f + N * 9.f;
			const float R = bKid && TS.Gather != PTG_Games ? Rb - 70.f : Rb;
			if (S.GRole == PTSA::Story || S.GRole == PTSA::Watch || S.GRole == PTSA::Pray) T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * (TS.Gather == PTG_Fire || TS.Gather == PTG_Feast ? 200.f : 40.f);
			else if (S.GRole == PTSA::Fight) { T = C + FVector((FightK++ ? 55.f : -55.f), 0, 0); }
			else if (S.GRole == PTSA::Play) { const float b = a + TS.GatherClock * 0.07f * ((i & 1) ? 1.f : -1.f); T = C + FVector(FMath::Cos(b), FMath::Sin(b), 0) * (200.f + 180.f * FMath::Abs(FMath::Sin(TS.GatherClock * 0.05f + i))); }
			else if (S.GRole == PTSA::Dance) { const float b = a + TS.GatherClock * 0.04f; T = C + FVector(FMath::Cos(b), FMath::Sin(b), 0) * R; }
			else T = C + FVector(FMath::Cos(a), FMath::Sin(a), 0) * R;
			A.Target = T; A.State = (S.GRole == PTSA::Play || S.GRole == PTSA::Dance) ? EPTCreatureState::Wander : EPTCreatureState::Rest;
			if (A.Speed < 20.f && FVector::Dist2D(A.Pos, T) < 160.f)
			{
				FVector Look = C - A.Pos; if (S.GRole == PTSA::Fight) { for (int32 j = 0; j < Soc.Num(); ++j) if (j != i && Soc[j].Gath == TS.Gather && Soc[j].GRole == PTSA::Fight && Agents.IsValidIndex(j)) Look = Agents[j].Pos - A.Pos; }
				if (S.GRole == PTSA::Story && TS.Gather == PTG_Fire) Look = C - A.Pos; // the storyteller faces the fire and listeners
				if (!Look.IsNearlyZero()) A.Yaw = Look.Rotation().Yaw;
			}
		}
	}
}

// per-person family life in free time; returns true when it decided what to do
bool UPTEcosystemSubsystem::FamilyThink(int32 I, float Hour)
{
	if (!FamHuman(I) || Orders.Contains(I)) return false;
	FPTAgent& A = Agents[I]; FPTSoc& S = Soc[I];
	if (S.Gath) return true; // a gathering is moving them (FamGatherMove)
	const bool bKid = FamChild(I); const UPTSpeciesData* HD = GetHumanData();
	const bool bSleep = Hour < 5.5f || Hour >= 21.5f; if (bSleep) return false;
	const bool bWork = (Hour >= 7.f && Hour < 12.f) || (Hour >= 13.f && Hour < 18.f);
	auto Near = [&](int32 j, float R) { return Agents.IsValidIndex(j) && FVector::DistSquared2D(Agents[j].Pos, A.Pos) < R * R; };
	// grieving: kneel where they are
	if (S.SocAct == PTSA::Grieve && S.SocLeft > 0.f) { A.State = EPTCreatureState::Rest; A.Target = A.Pos; return true; }
	// a scared child runs to its mother and clings to her
	if (bKid && A.Fear > 30.f && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive)
	{
		A.State = EPTCreatureState::Flee; A.Target = Agents[A.Mother].Pos;
		if (Near(A.Mother, 150.f)) { PTSetSoc(S, PTSA::Hug, 3.f, A.Mother); PTSetSoc(Soc[A.Mother], PTSA::Hug, 3.f, I); }
		return true;
	}
	// couples greet when they meet again after being apart
	if (Agents.IsValidIndex(A.Mate) && Agents[A.Mate].bAlive)
	{
		const float D2 = FVector::DistSquared2D(Agents[A.Mate].Pos, A.Pos);
		if (D2 > 2500.f * 2500.f) S.bMateApart = true;
		else if (S.bMateApart && D2 < 220.f * 220.f) { S.bMateApart = false; PTSetSoc(S, PTSA::Greet, 3.f, A.Mate); if (Soc.IsValidIndex(A.Mate)) { PTSetSoc(Soc[A.Mate], PTSA::Hug, 3.f, I); Soc[A.Mate].bMateApart = false; } S2Voice(I, TEXT("greet")); }
	}
	if (S.SocAct && S.SocLeft > 0.f) { A.State = EPTCreatureState::Rest; if (Agents.IsValidIndex(S.SocWith) && !Near(S.SocWith, 110.f)) { A.State = EPTCreatureState::Wander; A.Target = Agents[S.SocWith].Pos; } return true; }
	// teens follow a parent of their sex at work and copy them (learning the trade)
	extern float GPTTeenWork; const bool bTeenWorker = bKid && HD && A.AgeDays >= HD->MaturityDays * GPTTeenWork && Soc.IsValidIndex(I) && (int32)S.Job >= 1 && (int32)S.Job <= 9; // ~13+: has a job of their own
	if (bKid && HD && A.AgeDays > HD->MaturityDays * 0.6f && bWork && !bTeenWorker)
	{
		const int32 P = A.bFemale ? A.Mother : FamFather(I);
		if (Agents.IsValidIndex(P) && Agents[P].bAlive && !FamChild(P))
		{
			A.State = EPTCreatureState::Wander; A.Target = Agents[P].Pos + FVector(70.f, 60.f, 0); S.SocWith = P;
			if (!S.bLearnt && Near(P, 200.f) && Rng.FRand() < 0.01f) { S.bLearnt = true; SocStory(I, FString::Printf(TEXT("Learnt the trade watching %s."), *FamName(P))); }
			return true;
		}
	}
	if (bWork && (!bKid || bTeenWorker)) return false; // adults (and working teens) keep to their work; family life is for breaks and evenings
	const float Roll = Rng.FRand();
	if (bKid)
	{ // siblings and friends play together, near mother
		int32 Pal = INDEX_NONE; float Best = 2500.f * 2500.f;
		for (int32 j : FamKids) if (j != I && Agents.IsValidIndex(j) && Agents[j].Tribe == A.Tribe)
		{ float d = FVector::DistSquared2D(Agents[j].Pos, A.Pos) * ((A.Mother != INDEX_NONE && Agents[j].Mother == A.Mother) ? 0.3f : 1.f); if (d < Best) { Best = d; Pal = j; } }
		if (Hour >= 18.f)
		{ // evening: sit with mother at the family hearth, or with grandma for a story
			const int32 Mo = A.Mother; const int32 G = Agents.IsValidIndex(Mo) ? Agents[Mo].Mother : INDEX_NONE;
			const int32 Who = (Agents.IsValidIndex(G) && Agents[G].bAlive && (I % 2)) ? G : Mo;
			if (Agents.IsValidIndex(Who) && Agents[Who].bAlive) { A.State = EPTCreatureState::Rest; A.Target = Agents[Who].Pos + FVector(60.f, -50.f, 0); if (Near(Who, 150.f)) { PTSetSoc(S, PTSA::Sit, 12.f, Who); if (Who == G) PTSetSoc(Soc[G], PTSA::Story, 12.f, I); } return true; }
		}
		if (Pal != INDEX_NONE && Roll < 0.6f) { A.State = EPTCreatureState::Wander; A.Target = Agents[Pal].Pos + FVector(Rng.FRandRange(-250.f, 250.f), Rng.FRandRange(-250.f, 250.f), 0); if (Near(Pal, 300.f) && Roll < 0.25f) PTSetSoc(S, PTSA::Play, 4.f, INDEX_NONE); return true; }
		return false;
	}
	// adults, off work: family hearth in the evening
	if (Hour >= 18.f)
	{
		const FVector H = FamHome(I); const FVector Spot = H + FVector(A.bFemale ? -55.f : 55.f, 0, 0);
		A.State = EPTCreatureState::Rest; A.Target = Spot;
		if (FVector::Dist2D(A.Pos, Spot) < 160.f)
		{
			const bool bMate = Agents.IsValidIndex(A.Mate) && Agents[A.Mate].bAlive && Near(A.Mate, 200.f);
			uint8 Act = PTSA::Sit; if (bMate && Roll < 0.15f) Act = PTSA::Hug; else if (Roll < 0.45f) Act = PTSA::Talk;
			if (FamElder(I)) Act = Roll < 0.5f ? PTSA::Story : PTSA::Sit;
			PTSetSoc(S, Act, 10.f + Rng.FRand() * 8.f, bMate ? A.Mate : INDEX_NONE);
			A.Yaw = (H - A.Pos).Rotation().Yaw + 90.f;
		}
		return true;
	}
	// midday break and mornings: courtship, visiting kin, gossip and grooming
	if (Roll < 0.25f && !Agents.IsValidIndex(A.Mate) && HD && A.AgeDays > HD->MaturityDays && A.AgeDays < A.LifeDays * 0.7f)
	{
		int32 Best = INDEX_NONE; float BD = 4000.f * 4000.f;
		for (int32 j : FamAlive) if (Agents.IsValidIndex(j) && Agents[j].Tribe == A.Tribe && Agents[j].bFemale != A.bFemale && !Agents.IsValidIndex(Agents[j].Mate) && !FamChild(j) && !FamRelated(I, j) && Agents[j].AgeDays < Agents[j].LifeDays * 0.7f)
		{ const float d = FVector::DistSquared2D(Agents[j].Pos, A.Pos); if (d < BD) { BD = d; Best = j; } }
		if (Best != INDEX_NONE)
		{
			A.State = EPTCreatureState::Wander; A.Target = Agents[Best].Pos + FVector(80.f, 0, 0);
			if (Near(Best, 200.f))
			{
				PTSetSoc(S, PTSA::Talk, 8.f, Best); PTSetSoc(Soc[Best], PTSA::Talk, 8.f, I);
				S.Court = (S.CourtWith == Best ? S.Court : 0) + 1; S.CourtWith = Best;
				if (S.Court >= 3)
				{
					A.Mate = Best; Agents[Best].Mate = I; S.Court = 0;
					SocStory(I, FString::Printf(TEXT("Took %s as mate."), *FamName(Best))); SocStory(Best, FString::Printf(TEXT("Took %s as mate."), *FamName(I)));
				S2Rite(A.Tribe, 4, I, Best); // S32: a wedding at the fire (skipped if another rite is on)
					SocLog(A.Tribe, FString::Printf(TEXT("%s and %s become mates and share a hut."), *FamName(I), *FamName(Best)));
					PTSetSoc(S, PTSA::Hug, 4.f, Best); PTSetSoc(Soc[Best], PTSA::Hug, 4.f, I);
				}
			}
			return true;
		}
	}
	if (Roll < 0.4f && Agents.IsValidIndex(A.Mother) && Agents[A.Mother].bAlive && !Near(A.Mother, 2500.f))
	{ A.State = EPTCreatureState::Wander; A.Target = Agents[A.Mother].Pos + FVector(70.f, 50.f, 0); if (Near(A.Mother, 200.f)) { PTSetSoc(S, PTSA::Hug, 3.f, A.Mother); PTSetSoc(Soc[A.Mother], PTSA::Talk, 6.f, I); } return true; }
	if (Roll < 0.7f)
	{ // gossip or grooming with the nearest free tribemate
		int32 Best = INDEX_NONE; float BD = 1800.f * 1800.f;
		for (int32 j : FamAlive) if (j != I && Agents.IsValidIndex(j) && Agents[j].Tribe == A.Tribe && !FamChild(j) && !Soc[j].Gath && !Orders.Contains(j)) { const float d = FVector::DistSquared2D(Agents[j].Pos, A.Pos); if (d < BD) { BD = d; Best = j; } }
		if (Best != INDEX_NONE)
		{
			A.State = EPTCreatureState::Wander; A.Target = Agents[Best].Pos + FVector(-60.f, 0, 0);
			if (Near(Best, 150.f)) { const bool bGroom = Rng.FRand() < 0.35f; PTSetSoc(S, bGroom ? PTSA::Groom : PTSA::Talk, 10.f, Best); PTSetSoc(Soc[Best], bGroom ? PTSA::Groomed : PTSA::Talk, 10.f, I); A.Yaw = (Agents[Best].Pos - A.Pos).Rotation().Yaw; }
			return true;
		}
	}
	return false;
}

// what a person's social life shows as (PTAct ids in PTPersonAnim)
int32 UPTEcosystemSubsystem::SocialAction(int32 I)
{
	if (!Soc.IsValidIndex(I) || !Agents.IsValidIndex(I)) return 0;
	const FPTSoc& S = Soc[I]; const FPTAgent& A = Agents[I];
	uint8 R = S.Gath ? S.GRole : (S.SocLeft > 0.f ? S.SocAct : 0);
	if (!R) { // a teen beside the parent they learn from copies what the parent is doing
		if (FamChild(I) && Agents.IsValidIndex(S.SocWith) && Agents[S.SocWith].bAlive && !FamChild(S.SocWith) && A.Speed < 25.f && FVector::DistSquared2D(Agents[S.SocWith].Pos, A.Pos) < 250.f * 250.f && GetTime() && GetTime()->GetTimeOfDay() < 18.f && GetTime()->GetTimeOfDay() > 7.f) { const int32 PA = PersonAction(S.SocWith); return (PA == 6 || PA == 25 || PA == 24) ? 0 : PA; }
		return 0; }
	const bool bMoving = A.Speed > 25.f;
	if (bMoving) return (R == PTSA::Dance) ? 16 : (R == PTSA::Play) ? 26 : 0;
	switch (R)
	{
	case PTSA::Sit: case PTSA::Groomed: return 12;
	case PTSA::Talk: return (I + (int32)(S.GSlot)) % 3 == 0 ? 12 : 14;
	case PTSA::Story: return 14;
	case PTSA::Hug: return 15;
	case PTSA::Greet: case PTSA::Cheer: return 29;
	case PTSA::Play: return 26;
	case PTSA::Groom: return 19;
	case PTSA::Grieve: case PTSA::Pray: return 18;
	case PTSA::Eat: return 10;
	case PTSA::Drum: return 17;
	case PTSA::Dance: return 16;
	case PTSA::Fight: return 23;
	case PTSA::Watch: return 25;
	default: return 0;
	}
}

static UPTEcosystemSubsystem* PTFamEco(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
// an open patch of ground near camp (away from the family huts) for games and contests
FVector UPTEcosystemSubsystem::FamOpenSpot(int32 t, const FVector& Pref) const
{
	if (!Tribes.IsValidIndex(t)) return Pref; const FVector V = Tribes[t].Village;
	FVector Best = Pref; float BestS = -1.f;
	TArray<FVector> Huts; // same layout as RebuildHuts: an uneven ring around the fire pit
	{ const FPTTribeState& T = Tribes[t]; const FVector Fire = T.Village + FVector(150.f, -250.f, 0);
	  for (int32 h = 0; h < SocHutCount(t); ++h) Huts.Add(HutSpot(t, h)); (void)Fire; }
	for (int32 k = 0; k < 16; ++k) for (float R : { 2300.f, 2700.f })
	{
		const float a = k * 2.f * PI / 16.f; const FVector C = V + FVector(FMath::Cos(a), FMath::Sin(a), 0) * R;
		float Md = 1e9f; for (int32 i : FamAlive) if (Agents.IsValidIndex(i) && Agents[i].Tribe == t) Md = FMath::Min(Md, FVector::Dist2D(V + Agents[i].Offset, C));
		for (const FPTSite& S : Sites) if (S.Tribe == t) Md = FMath::Min(Md, FVector::Dist2D(S.Pos, C));
		for (const FVector& Hh : Huts) Md = FMath::Min(Md, FVector::Dist2D(Hh, C) - 300.f);
		for (const FVector& O : TreeObs) if (O.Z > 0.f && FVector::DistSquared2D(O, C) < 600.f * 600.f) Md = FMath::Min(Md, FVector::Dist2D(O, C));
		const float Sc = FMath::Min(Md, 900.f) - R * 0.1f; if (Sc > BestS) { BestS = Sc; Best = C; }
	}
	return Best;
}
void UPTEcosystemSubsystem::PlayerGather(int32 t, int32 K, float Hours)
{
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return; const FVector V = Tribes[t].Village;
	const FVector P = (K == 3 || K == 4) ? FamOpenSpot(t, V + FVector(600.f, 500.f, 0)) : (K == 5) ? V + FVector(-300.f, -600.f, 0) : K == 1 ? S2SitePos(t, PTB_StoryCircle, S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0))) : K == 8 ? S2SitePos(t, PTB_RitualGround, S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0))) : S2SitePos(t, PTB_FirePit, V + FVector(150.f, -250.f, 0)); // 16 Dec: stories at the story circle, dances at the ritual ground
	int32 Eld = INDEX_NONE; float Old = 0.f; for (int32 i : FamAlive) if (Agents.IsValidIndex(i) && Agents[i].Tribe == t && !FamChild(i) && Agents[i].AgeDays > Old) { Old = Agents[i].AgeDays; Eld = i; }
	StartGather(t, (uint8)K, P, Hours, K == 5 ? TSoc[t].Chief : Eld);
}
void UPTEcosystemSubsystem::FamInfo(int32 t)
{
	int32 Pairs = 0, SocN = 0, Gath = 0;
	for (int32 i : FamAlive) if (Agents.IsValidIndex(i) && Agents[i].Tribe == t) { if (Agents.IsValidIndex(Agents[i].Mate)) ++Pairs; if (Soc[i].SocLeft > 0.f) ++SocN; if (Soc[i].Gath) ++Gath; }
	UE_LOG(LogTemp, Log, TEXT("[PTFam] tribe %d: %d in pairs, %d busy socially, %d at gathering '%s'"), t, Pairs, SocN, Gath, TSoc.IsValidIndex(t) ? GatherName(TSoc[t].Gather) : TEXT(""));
}
static FAutoConsoleCommandWithWorldAndArgs GPTGather(TEXT("pt.gather"), TEXT("pt.gather <tribe> <1 fire|2 feast|3 games|4 contest|5 council|8 dance> [hours]: call a tribe gathering (player call)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTFamEco(W)) E->PlayerGather(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 1, A.Num() > 2 ? FCString::Atof(*A[2]) : 1.5f); }));
static FAutoConsoleCommandWithWorldAndArgs GPTGatherView(TEXT("pt.gather.view"), TEXT("pt.gather.view <tribe> [dist] [height] [yaw]: camera on the tribe's gathering"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTFamEco(W)) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; if (!E->TSoc.IsValidIndex(t)) return;
		E->ViewPointAt(E->TSoc[t].GatherPos, A.Num() > 1 ? FCString::Atof(*A[1]) : 900.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 500.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 30.f, 60.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GPTFamAuto(TEXT("pt.fam.auto"), TEXT("pt.fam.auto <0|1>: scheduled tribe gatherings on/off"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTFamEco(W)) E->bFamAuto = !A.Num() || FCString::Atoi(*A[0]) != 0; }));
static FAutoConsoleCommandWithWorldAndArgs GPTFamInfo(TEXT("pt.fam.info"), TEXT("log family / social state of a tribe"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTFamEco(W)) E->FamInfo(A.Num() ? FCString::Atoi(*A[0]) : 1); }));

// S14 family tree helpers
void UPTEcosystemSubsystem::FamJump(int32 Id)
{
	if (!Agents.IsValidIndex(Id)) return;
	Selected = Id; SelSet.Reset(); SelSet.Add(Id);
	if (Agents[Id].bAlive) FollowAgent = Id; else { FollowAgent = INDEX_NONE; ViewPoint(Agents[Id].Pos, 900.f, 400.f, Agents[Id].Yaw + 150.f); }
	UE_LOG(LogTemp, Log, TEXT("[PTFam] jump to %d %s"), Id, *FamName(Id));
}
FString UPTEcosystemSubsystem::FamDeathNote(int32 Id) const
{
	if (!Soc.IsValidIndex(Id)) return TEXT("cause unknown");
	for (int32 k = Soc[Id].Story.Num() - 1; k >= 0; --k) { const FString& L = Soc[Id].Story[k]; if (L.Contains(TEXT("ied")) || L.Contains(TEXT("illed")) || L.Contains(TEXT("Hurt")) || L.Contains(TEXT("fever"))) return L.Left(48); }
	return TEXT("cause unknown");
}
FString UPTEcosystemSubsystem::FamLineage(int32 Id) const
{
	static const TCHAR* TN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
	if (!Agents.IsValidIndex(Id)) return FString();
	const int32 Mo = Agents[Id].Mother, Fa = FamFather(Id);
	if (!Agents.IsValidIndex(Mo) || !Agents.IsValidIndex(Fa) || !Tribes.IsValidIndex(Agents[Mo].Tribe) || !Tribes.IsValidIndex(Agents[Fa].Tribe)) return FString();
	const int32 a = (int32)Tribes[Agents[Mo].Tribe].Tribe, b = (int32)Tribes[Agents[Fa].Tribe].Tribe;
	if (a == b || a < 0 || a > 3 || b < 0 || b > 3) return FString();
	return FString::Printf(TEXT("[mixed: %s x %s]"), TN[a], TN[b]);
}
static FAutoConsoleCommandWithWorldAndArgs GPTFamTree(TEXT("pt.fam.tree"), TEXT("pt.fam.tree <0|1> [agent]: show the family tree panel (also key Y)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { E->bFamTree = A.Num() ? FCString::Atoi(*A[0]) != 0 : !E->bFamTree; if (A.Num() > 1) E->FamJump(FCString::Atoi(*A[1])); } }));
static FAutoConsoleCommandWithWorldAndArgs GPTFamClick(TEXT("pt.fam.click"), TEXT("pt.fam.click <row>: same as clicking relative row <row> in the panel/tree (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const int32 k = A.Num() ? FCString::Atoi(*A[0]) : 0; if (E->RelIds.IsValidIndex(k)) E->FamJump(E->RelIds[k]); } }));
static FAutoConsoleCommandWithWorldAndArgs GPTFamPick(TEXT("pt.fam.pick"), TEXT("pt.fam.pick <tribe>: select the person in the tribe with the most relatives (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; int32 Best = INDEX_NONE, BN = -1; for (int32 i = 0; i < E->GetAgents().Num(); ++i) if (E->GetAgents()[i].bAlive && E->GetAgents()[i].Tribe == t && E->Soc.IsValidIndex(i) && E->Soc[i].bInit) { TArray<int32> R; E->FamRelatives(i, R, false); if (R.Num() > BN) { BN = R.Num(); Best = i; } } if (Best != INDEX_NONE) E->FamJump(Best); } }));
