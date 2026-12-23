// PrimalTribes - society layer: jobs & skills, chiefs, research & eras, needs & morale, chronicle.
#include "PTEcosystemSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"

float GPTTeenWork = 0.8f; static FAutoConsoleVariableRef CVTeenWork(TEXT("pt.teen.work"), GPTTeenWork, TEXT("fraction of maturity (16 years) at which a teen takes up a job of their own (0.8 = 13 years); younger teens follow a parent and learn"));

const TCHAR* PTJobName(EPTJob J)
{
	static const TCHAR* N[] = { TEXT("Idle"), TEXT("Hunter"), TEXT("Gatherer"), TEXT("Toolmaker"), TEXT("Builder"), TEXT("Hide worker"), TEXT("Healer"), TEXT("Guard"), TEXT("Carer"), TEXT("Shaman"), TEXT("Child"), TEXT("Apprentice") };
	return N[FMath::Clamp((int32)J, 0, 11)];
}
const TCHAR* PTEraName(int32 E)
{
	static const TCHAR* N[] = { TEXT("Crude Stone"), TEXT("Shaped Stone"), TEXT("Bone & Antler"), TEXT("Advanced") };
	return N[FMath::Clamp(E - 1, 0, 3)];
}
const TCHAR* PTPersonalityName(uint8 T)
{
	static const TCHAR* N[] = { TEXT("Balanced"), TEXT("Brave"), TEXT("Gentle"), TEXT("Diligent"), TEXT("Restless"), TEXT("Wise") };
	return N[FMath::Clamp((int32)T, 0, 5)];
}
const TCHAR* PTPersonalityDesc(uint8 T)
{
	static const TCHAR* D[] = {
		TEXT("Steady temperament"),
		TEXT("Fearless in hunts & defense"),
		TEXT("Calms tribe & bonds easily"),
		TEXT("+15% work & hauling speed"),
		TEXT("Quick-footed & wide-ranging"),
		TEXT("+20% lore, healing & faith")
	};
	return D[FMath::Clamp((int32)T, 0, 5)];
}
static float GPTKnowEveryone = 0.3f; static FAutoConsoleVariableRef CVPTKnowEveryone(TEXT("pt.research.base"), GPTKnowEveryone, TEXT("17 Dec: knowledge per working adult per day on top of toolmakers, shamans and elders"));
// tech tree: researched in order; reaching the first tech of an era advances the era
const TArray<FPTTech>& PTTechs()
{
	static TArray<FPTTech> T = {
		{1, TEXT("Hand axes"), 0}, {1, TEXT("Hide lean-tos"), 0}, {1, TEXT("Fire keeping"), 0},
		{2, TEXT("Spears"), 30}, {2, TEXT("Scrapers"), 40}, {2, TEXT("Hide domes"), 50}, {2, TEXT("Fire pits"), 55}, {2, TEXT("Wolf taming"), 60},
		{3, TEXT("Bone needles"), 80}, {3, TEXT("Sewn clothes"), 90}, {3, TEXT("Bone tools"), 100}, {3, TEXT("Mammoth-bone huts"), 120}, {3, TEXT("Drying racks"), 120},
		{4, TEXT("Bow"), 160}, {4, TEXT("Nets"), 170}, {4, TEXT("Pottery"), 180}, {4, TEXT("Longhouses"), 200}, {4, TEXT("Palisades"), 210}, {4, TEXT("Totems"), 220}, {4, TEXT("Dog kennels"), 240} };
	return T;
}
const TArray<FPTBuildable>& PTBuildables()
{
	static TArray<FPTBuildable> B = {
		{1, TEXT("Lean-to"), 10, 0}, {1, TEXT("Campfire"), 5, 0}, {1, TEXT("Stone cache"), 0, 10},
		{2, TEXT("Hide dome"), 20, 0}, {2, TEXT("Fire pit"), 5, 10}, {2, TEXT("Scraping frame"), 15, 0}, {2, TEXT("Spear rack"), 10, 0},
		{3, TEXT("Mammoth-bone hut"), 10, 30}, {3, TEXT("Drying rack"), 15, 0}, {3, TEXT("Sewing tent"), 20, 0},
		{4, TEXT("Longhouse"), 60, 20}, {4, TEXT("Palisade"), 80, 0}, {4, TEXT("Totem pole"), 30, 0}, {4, TEXT("Dog kennel"), 25, 5}, {4, TEXT("Pottery kiln"), 10, 30} };
	return B;
}

static const TCHAR* GSyl[4][10] = {
	{ TEXT("Gar"), TEXT("Ur"), TEXT("Brak"), TEXT("Dho"), TEXT("Ka"), TEXT("Rum"), TEXT("Og"), TEXT("Tor"), TEXT("Haa"), TEXT("Mog") },
	{ TEXT("Ae"), TEXT("Li"), TEXT("Sha"), TEXT("Ren"), TEXT("Mi"), TEXT("Tal"), TEXT("Yo"), TEXT("Na"), TEXT("Ish"), TEXT("Vel") },
	{ TEXT("Dzo"), TEXT("Kha"), TEXT("Tse"), TEXT("Nor"), TEXT("Ulu"), TEXT("Bai"), TEXT("Sen"), TEXT("Gyo"), TEXT("Ta"), TEXT("Rin") },
	{ TEXT("Pi"), TEXT("Ku"), TEXT("Lo"), TEXT("Wi"), TEXT("Mo"), TEXT("Ti"), TEXT("Nu"), TEXT("Ri"), TEXT("Pa"), TEXT("Ke") } };

FString UPTEcosystemSubsystem::SocMakeName(int32 I) const
{
	const FPTAgent& A = Agents[I]; const int32 T = FMath::Clamp((int32)A.Tribe, 0, 3);
	uint32 h = (uint32)I * 2654435761u + 77u; auto Nx = [&h]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return h; };
	FString S = FString(GSyl[T][Nx() % 10]) + FString(GSyl[T][Nx() % 10]).ToLower();
	if (Nx() % 3 == 0) S += FString(GSyl[T][Nx() % 10]).ToLower();
	if (A.bFemale) S += (T == 0 ? TEXT("a") : T == 1 ? TEXT("e") : T == 2 ? TEXT("ma") : TEXT("i"));
	return S;
}

void UPTEcosystemSubsystem::SocEnsure(int32 I)
{
	if (Soc.Num() < Agents.Num()) Soc.SetNum(Agents.Num());
	FPTSoc& S = Soc[I];
	if (!S.bInit && Agents[I].bAlive && Agents[I].Species == HumanSpecies && Agents[I].Tribe >= 0)
	{
		S = FPTSoc(); S.bInit = true; S.bWasAlive = true; S.Name = SocMakeName(I);
		const FPTAgent& A = Agents[I];
		for (int32 k = 0; k < 12; ++k) S.Skill[k] = FMath::Clamp(Rng.FRandRange(0.05f, 0.3f) + A.AgeDays / FMath::Max(1.f, A.LifeDays) * 0.4f, 0.f, 1.f);
		S.Respect = Rng.FRandRange(0.f, 20.f);
		S.Trait = (uint8)((I * 7 + Rng.RandRange(0, 5)) % 6);
		S.MoodScore = 65.f + (S.Trait == 2 ? 8.f : 0.f);
	S.Trait2 = (uint8)(1 + ((I * 11 + 3) % 6)); S.ToolDurability = 100.f;
		if (Agents.IsValidIndex(A.Mother) && Soc.IsValidIndex(A.Mother) && Soc[A.Mother].bInit) S.Story.Add(FString::Printf(TEXT("Born to %s."), *Soc[A.Mother].Name));
		else S.Story.Add(TEXT("Grew up in the old camp."));
	}
}

void UPTEcosystemSubsystem::SocLog(int32 Tribe, const FString& Line)
{
	if (!TSoc.IsValidIndex(Tribe)) return;
	const int32 Day = Time ? Time->GetDayIndex() + 1 : (int32)DayCounter;
	TSoc[Tribe].Chronicle.Add(FString::Printf(TEXT("Day %d: %s"), Day, *Line));
	if (TSoc[Tribe].Chronicle.Num() > 60) TSoc[Tribe].Chronicle.RemoveAt(0);
	UE_LOG(LogTemp, Log, TEXT("[PTChron] %d %s"), Tribe, *Line);
	WorldEvent(Tribe, -1, bEvSet ? EvPos : (Tribes.IsValidIndex(Tribe) ? Tribes[Tribe].Village : FVector::ZeroVector), bEvSet ? EvAgent : INDEX_NONE, Line);
}
void UPTEcosystemSubsystem::WorldEvent(int32 Tribe, int32 Kind, const FVector& Pos, int32 Agent, const FString& Text)
{
	if (Kind < 0)
	{
		const FString Lw = Text.ToLower(); auto Has = [&](const TCHAR* W) { return Lw.Contains(W); };
		Kind = (Has(TEXT("paints")) || Has(TEXT("carves")) || Has(TEXT("story"))) ? 0
			: (Has(TEXT("rite")) || Has(TEXT("wedding")) || Has(TEXT("joined before")) || Has(TEXT("coming of age")) || Has(TEXT("vigil")) || Has(TEXT("follows the")) || Has(TEXT("adults")) || Has(TEXT("sacrific")) || Has(TEXT("offering")) || Has(TEXT("festival")) || Has(TEXT("altar")) || Has(TEXT("great bear"))) ? 8 /* 17 Dec: "the Great Bear" (a spirit) read as a bear attack */ : (Has(TEXT("raid")) || Has(TEXT("war band"))) ? 1
			: (Has(TEXT("lion")) || Has(TEXT("bear")) || Has(TEXT("wolf")) || Has(TEXT("wolves")) || Has(TEXT("crocodile")) || Has(TEXT("leopard")) || Has(TEXT("hyena")) || Has(TEXT("predator"))) ? 2
			: (Has(TEXT("born")) || Has(TEXT("baby"))) ? 3
			: (Has(TEXT("ritual")) || Has(TEXT("festival")) || Has(TEXT("blessing")) || Has(TEXT("shrine")) || Has(TEXT("spirits")) || Has(TEXT("sacrific")) || Has(TEXT("burial")) || Has(TEXT("buried"))) ? 8
			: (Has(TEXT("died")) || Has(TEXT("dead")) || Has(TEXT("killed"))) ? 4
			: (Has(TEXT("fire")) && Has(TEXT("spread"))) ? 5 : (Has(TEXT("sick")) || Has(TEXT("fever"))) ? 6
			: (Has(TEXT("trade")) || Has(TEXT("trader"))) ? 7 : (Has(TEXT(" mate")) || Has(TEXT("marri")) || Has(TEXT("wed"))) ? 9 : 0;
	}
	FPTEvent Ev; Ev.Text = Text; Ev.Pos = Pos; Ev.Tribe = Tribe; Ev.Kind = Kind; Ev.Agent = Agent; Ev.Serial = ++EventSerial;
	Events.Add(Ev); if (Events.Num() > 200) Events.RemoveAt(0);
	UE_LOG(LogTemp, Log, TEXT("[PTEvent] #%d tribe %d kind %d at (%.0f,%.0f) agent %d: %s"), Ev.Serial, Tribe, Kind, Pos.X, Pos.Y, Agent, *Text);
}
void UPTEcosystemSubsystem::SocStory(int32 I, const FString& Line)
{
	if (!Soc.IsValidIndex(I)) return;
	Soc[I].Story.Add(Line); if (Soc[I].Story.Num() > 12) Soc[I].Story.RemoveAt(0);
}

extern int32 GPTStartFresh;
void UPTEcosystemSubsystem::SocInit()
{
	TSoc.SetNum(Tribes.Num());
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& S = TSoc[t];
		const ETribe Tr = Tribes[t].Tribe;
		S.Tech = Tr == ETribe::Sapiens ? 4 : Tr == ETribe::Neanderthal ? 3 : 2;   // Sapiens start a little ahead with tools
		S.Era = PTTechs()[FMath::Max(0, S.Tech - 1)].Era;
		S.Huts = GPTStartFresh ? 0 : 7; // demo fresh start: no huts, the people build them
		S.KnowMul = Tr == ETribe::Sapiens ? 1.3f : Tr == ETribe::Neanderthal ? 1.0f : Tr == ETribe::Denisovan ? 1.05f : 0.9f;
		S.WarmBonus = Tr == ETribe::Neanderthal ? 0.2f : Tr == ETribe::Denisovan ? 0.25f : 0.f;
		S.Flavour = Tr == ETribe::Neanderthal ? TEXT("Strong, furs, ambush hunters") : Tr == ETribe::Sapiens ? TEXT("Tools, art, trade") : Tr == ETribe::Denisovan ? TEXT("Cold-hardy mountain folk") : TEXT("Small, forest, stealth");
		SocLog(t, FString::Printf(TEXT("The %s camp is founded (%s era)."), Tr == ETribe::Neanderthal ? TEXT("Neanderthal") : Tr == ETribe::Sapiens ? TEXT("Sapiens") : Tr == ETribe::Denisovan ? TEXT("Denisovan") : TEXT("Floresiensis"), PTEraName(S.Era)));
	}
	for (int32 i = 0; i < Agents.Num(); ++i) SocEnsure(i);
	AdvInit();
	SocDaily();
}

static float PTChiefScore(const FPTAgent& A, const FPTSoc& S, float Maturity)
{
	float Best = 0.f; for (int32 k = 1; k < 10; ++k) Best = FMath::Max(Best, S.Skill[k]);
	const float AgeF = A.AgeDays / FMath::Max(1.f, A.LifeDays);
	return A.Genes.Strength * 40.f + Best * 30.f + S.Respect + (AgeF > 0.25f && AgeF < 0.8f ? 15.f : 0.f) + A.Health * 0.1f - A.Wounds * 0.3f;
}

TMap<int32, uint8> GPTPinJob; int32 GPTJobAdj[8][12] = {}; // S31: player job orders (pinned people, quota changes)
void UPTEcosystemSubsystem::SocDaily()
{
	if (HumanSpecies == INDEX_NONE || !Species.IsValidIndex(HumanSpecies)) return;
	if (TSoc.Num() < Tribes.Num()) TSoc.SetNum(Tribes.Num());
	const UPTSpeciesData* HD = Species[HumanSpecies];
	const float Mat = FMath::Max(1.f, HD->MaturityDays);
	const float TempC = Time ? Time->GetTemperatureC() : 15.f;
	const bool bWinter = Time && Time->GetSeason() == ESeason::Winter;
	const float Cold = FMath::Clamp((15.f - TempC) / 25.f, 0.f, 1.f);
	for (int32 i = 0; i < Agents.Num(); ++i) SocEnsure(i);
	AdvInit();
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		FPTTribeSoc& TS = TSoc[t]; const ETribe Tr = Tribes[t].Tribe;
		// census, births & deaths into the chronicle
		TArray<int32> Adults, Kids, Teens, TeenW; int32 Elders = 0; // TeenW: teens of ~13+ who already hold a job of their own (Gideon: "let teens already start jobs")
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			FPTAgent& A = Agents[i]; if (A.Species != HumanSpecies || A.Tribe != t || !Soc.IsValidIndex(i) || !Soc[i].bInit) continue;
			FPTSoc& S = Soc[i];
			if (!A.bAlive) { if (S.bWasAlive) { S.bWasAlive = false; SocLog(t, FString::Printf(TEXT("%s the %s died%s."), *S.Name, PTJobName(S.Job), A.Wounds > 30.f ? TEXT(" of wounds") : A.Hunger > 90.f ? TEXT(" of hunger") : TEXT(""))); if (TS.Chief == i) { SocLog(t, FString::Printf(TEXT("Chief %s is dead. The tribe mourns."), *S.Name)); TS.Chief = INDEX_NONE; } } continue; }
			if (!S.bAnnounced) { S.bAnnounced = true; if (A.AgeDays < 3.f && Soc.IsValidIndex(A.Mother)) SocLog(t, FString::Printf(TEXT("%s was born to %s."), *S.Name, *Soc[A.Mother].Name)); }
			if (A.AgeDays < Mat * 0.6f) Kids.Add(i); else if (A.AgeDays < Mat * GPTTeenWork) Teens.Add(i); else if (A.AgeDays < Mat) TeenW.Add(i); else { Adults.Add(i); if (A.AgeDays > A.LifeDays * 0.75f) ++Elders; }
		}
		TS.Pop = Adults.Num() + Teens.Num() + TeenW.Num() + Kids.Num(); TS.Kids = Kids.Num();
		TArray<int32> Workers = Adults; Workers.Append(TeenW); // everyone who holds a job
		const int32 Food = Res ? Res->GetAmount(Tr, EResourceType::Food) : 100;
		const bool bFamine = Food <= 2;
		// chief: succession and challenges
		if (!Agents.IsValidIndex(TS.Chief) || !Agents[TS.Chief].bAlive || Agents[TS.Chief].Tribe != t)
		{
			int32 Best = INDEX_NONE; float BS = -1.f;
			for (int32 i : Adults) { const float Sc = PTChiefScore(Agents[i], Soc[i], Mat); if (Sc > BS) { BS = Sc; Best = i; } }
			if (Best != INDEX_NONE) { TS.Chief = Best; Soc[Best].Respect += 20.f; SocLog(t, FString::Printf(TEXT("%s becomes chief, chosen for strength and skill."), *Soc[Best].Name)); SocStory(Best, TEXT("Was chosen as chief.")); }
		}
		else if (Adults.Num() > 3 && Rng.FRand() < (TS.Morale < 50.f ? 0.12f : 0.04f))
		{
			const int32 Ch = TS.Chief; const float CS = PTChiefScore(Agents[Ch], Soc[Ch], Mat);
			int32 Rival = INDEX_NONE; float RS = 0.f;
			for (int32 i : Adults) if (i != Ch) { const float Sc = PTChiefScore(Agents[i], Soc[i], Mat) * Rng.FRandRange(0.8f, 1.2f); if (Sc > RS) { RS = Sc; Rival = i; } }
			if (Rival != INDEX_NONE && RS > CS * 0.92f)
			{
				const float PRival = Agents[Rival].Genes.Strength / FMath::Max(0.1f, Agents[Rival].Genes.Strength + Agents[Ch].Genes.Strength) + (RS - CS) / 200.f;
				const bool bRivalWins = Rng.FRand() < PRival;
				const int32 W = bRivalWins ? Rival : Ch, L = bRivalWins ? Ch : Rival;
				SocLog(t, FString::Printf(TEXT("%s challenges chief %s to a fight before the whole tribe."), *Soc[Rival].Name, *Soc[Ch].Name));
				if (Rng.FRand() < 0.45f) { SocLog(t, FString::Printf(TEXT("%s is beaten to death by %s."), *Soc[L].Name, *Soc[W].Name)); Agents[L].Wounds = 100.f; KillAgent(L, true, W); }
				else { Agents[L].Wounds += 45.f; Agents[L].Health -= 40.f; SocLog(t, FString::Printf(TEXT("%s is left bleeding and humiliated by %s."), *Soc[L].Name, *Soc[W].Name)); SocStory(L, TEXT("Lost a fight for the chiefdom.")); }
				if (bRivalWins) { TS.Chief = Rival; Soc[Rival].Respect += 25.f; SocLog(t, FString::Printf(TEXT("%s is the new chief."), *Soc[Rival].Name)); SocStory(Rival, TEXT("Won the chiefdom in a fight.")); }
				else { Soc[Ch].Respect += 10.f; SocStory(Ch, TEXT("Defended the chiefdom in a fight.")); }
			}
		}
		// Milestone D: maintain friendships & individual mood scores
		for (int32 idx = 0; idx < Workers.Num(); ++idx)
		{
			const int32 i = Workers[idx]; FPTSoc& S = Soc[i]; const FPTAgent& A = Agents[i];
			if (!Agents.IsValidIndex(S.Friend) || !Agents[S.Friend].bAlive || Agents[S.Friend].Tribe != t || S.Friend == i)
			{
				for (int32 k = 1; k < Workers.Num(); ++k)
				{
					const int32 cand = Workers[(idx + k * 3) % Workers.Num()];
					if (cand != i && cand != A.Mate && cand != S.Grudge) { S.Friend = cand; break; }
				}
			}
			float M = TS.Morale * 0.45f + (100.f - A.Hunger) * 0.18f + (100.f - A.Thirst) * 0.12f + A.Energy * 0.15f + (TS.Faith - 50.f) * 0.15f;
			if (S.Injury > 0 || A.Wounds > 20.f) M -= 24.f;
			if (S.Trait == 2) M += 8.f; else if (S.Trait == 4 && A.State == EPTCreatureState::Rest) M -= 6.f;
			if (Agents.IsValidIndex(S.Friend) && Agents[S.Friend].bAlive && FVector::DistSquared2D(A.Pos, Agents[S.Friend].Pos) < 1600.f * 1600.f) M += 6.f;
			S.MoodScore = FMath::Clamp(M, 0.f, 100.f);
			S.Morale = FMath::Clamp(FMath::Lerp(S.Morale, S.MoodScore, 0.5f), 0.f, 100.f);
		}
		const bool bAutumn = Time && Time->GetSeason() == ESeason::Autumn;
		// the chief's priorities
		TS.Priority = bFamine ? 2 : bWinter ? 1 : (TS.Morale < 40.f ? 4 : 3);
		static const TCHAR* PriText[] = { TEXT(""), TEXT("Winter: hunt and stockpile furs"), TEXT("Famine: everyone finds food"), TEXT("Build and learn"), TEXT("Heal and calm the tribe") };
		TS.PriorityText = (bAutumn && !bFamine) ? FString(TEXT("Autumn: harvest & smoke food for winter")) : FString(PriText[TS.Priority]);
		// job targets
		float W[12] = { 0, 0.22f, 0.22f, 0.10f, 0.10f, 0.08f, 0.05f, 0.08f, Kids.Num() ? 0.07f : 0.f, 0.04f, 0, 0 };
		if (bAutumn) { W[1] += 0.06f; W[2] += 0.08f; W[5] += 0.04f; }
		if (TS.Faith > 65.f) { const int32 Rel = Religion[FMath::Clamp(t, 0, 3)]; if (Rel == 0) W[6] += 0.03f; else if (Rel == 1) W[1] += 0.04f; else W[7] += 0.05f; }
		if (TS.Priority == 1) { W[1] += 0.12f; W[5] += 0.06f; W[4] -= 0.04f; }
		if (TS.Priority == 2) { W[1] += 0.15f; W[2] += 0.2f; W[3] -= 0.05f; W[4] -= 0.06f; W[5] -= 0.04f; }
		if (TS.Priority == 3) { W[3] += 0.05f; W[4] += 0.05f; }
		if (TS.Priority == 4) { W[6] += 0.06f; W[9] += 0.04f; }
		if (Tr == ETribe::Neanderthal) W[1] += 0.08f; if (Tr == ETribe::Sapiens) W[3] += 0.05f; if (Tr == ETribe::Floresiensis) W[2] += 0.08f;
		{ // S32 smart chief: share out the work by what is actually short, and say so
			const float PerHead = Food / FMath::Max(1.f, (float)TS.Pop);
			const int32 Hides = Res ? Res->GetAmount(Tr, EResourceType::Hides) : 50, Wood = Res ? Res->GetAmount(Tr, EResourceType::Wood) : 50;
			int32 Hurt = 0; for (int32 i : Adults) if (Agents[i].Wounds > 25.f || Soc[i].Injury) ++Hurt;
			bool bThreat = false; for (int32 d = 0; d < Tribes[t].DangerUntil.Num(); ++d) if (Tribes[t].DangerUntil[d] > DayCounter) { bThreat = true; break; }
			uint8 Need = 0;
			if (PerHead < 3.f) { W[1] += 0.10f; W[2] += 0.12f; W[4] -= 0.04f; Need = 1; }
			else if (Hides < TS.Pop && (bWinter || Cold > 0.3f)) { W[1] += 0.06f; W[5] += 0.08f; Need = 2; }
			else if (Wood < 20) { W[4] += 0.08f; Need = 3; }
			if (Hurt >= 2) { W[6] += 0.06f; if (!Need) Need = 4; }
			if (bThreat) { W[7] += 0.08f; if (!Need) Need = 5; }
			if (Need && Need != TS.LastNeed && Agents.IsValidIndex(TS.Chief))
			{
				static const TCHAR* NT[] = { TEXT(""), TEXT("food is running low, so more go out to hunt and gather"), TEXT("the cold is coming and there are too few hides, so more hunt and sew furs"), TEXT("the wood pile is low, so more fetch wood and build"), TEXT("too many are wounded, so another learns to heal"), TEXT("danger is near, so more stand guard") };
				SocLog(t, FString::Printf(TEXT("Chief %s decides: %s."), *Soc[TS.Chief].Name, NT[Need]));
			}
			TS.LastNeed = Need;
		}
		float WS = 0; for (int32 k = 1; k < 10; ++k) { W[k] = FMath::Max(0.f, W[k]); WS += W[k]; }
		int32 Want[12] = {}; int32 Have[12] = {};
		for (int32 k = 1; k < 10; ++k) Want[k] = FMath::Max(k == 1 || k == 2 ? 1 : 0, FMath::RoundToInt(W[k] / WS * Workers.Num()));
		Want[9] = FMath::Min(Want[9], 1); if (Adults.Num() >= 6) Want[9] = FMath::Max(Want[9], 1);
		if (t >= 0 && t < 8) for (int32 k = 1; k < 10; ++k) Want[k] = FMath::Max(0, Want[k] + GPTJobAdj[t][k]);
		for (int32 i : Workers) Have[(int32)Soc[i].Job]++;
		int32 Changes = 0;
		for (int32 i : Workers)
		{
			const bool bTeen = Agents[i].AgeDays < Mat;
			if (const uint8* Pn = GPTPinJob.Find(i)) { const uint8 Pin = *Pn; if (bTeen && (Pin == 1 || Pin == 7 || Pin == 9)) { GPTPinJob.Remove(i); } else { if ((int32)Soc[i].Job != Pin) { Have[(int32)Soc[i].Job]--; Soc[i].Job = (EPTJob)Pin; Have[Pin]++; } continue; } }
			FPTSoc& S = Soc[i]; const int32 J = (int32)S.Job;
			const bool bNeedNew = J == 0 || J >= 10 || (bTeen && (J == 1 || J == 7 || J == 9)) || (Have[J] > Want[J] && Changes < 3);
			if (!bNeedNew) continue;
			int32 BestJ = 0; float BestV = -1.f;
			for (int32 k = 1; k < 10; ++k) if (Have[k] < Want[k] && !(bTeen && (k == 1 || k == 7 || k == 9))) { const float V = (Want[k] - Have[k]) * 0.5f + S.Skill[k] + (bTeen && (int32)S.MentorJob == k ? 0.6f : 0.f); /* a teen takes up the trade they learnt; hunter/guard/shaman stay adult-only */ if (V > BestV) { BestV = V; BestJ = k; } }
			if (BestJ == 0) { if (J == 0 || J >= 10) BestJ = 2; else continue; }
			if (J > 0 && J < 10) Have[J]--; Have[BestJ]++; ++Changes;
			S.Job = (EPTJob)BestJ; SocStory(i, bTeen ? FString::Printf(TEXT("Took up work as a young %s."), PTJobName(S.Job)) : FString::Printf(TEXT("Became a %s."), PTJobName(S.Job)));
		}
		// teens apprentice to the most skilled adult of a job; kids are children
		for (int32 i : Teens)
		{
			FPTSoc& S = Soc[i];
			if (S.Job != EPTJob::Apprentice || !Agents.IsValidIndex(S.Mentor) || !Agents[S.Mentor].bAlive)
			{
				const int32 J = 1 + (i % 6); int32 Best = INDEX_NONE; float BS = -1.f;
				for (int32 a : Adults) if ((int32)Soc[a].Job == J && Soc[a].Skill[J] > BS) { BS = Soc[a].Skill[J]; Best = a; }
				if (Best != INDEX_NONE) { S.Job = EPTJob::Apprentice; S.Mentor = Best; S.MentorJob = (EPTJob)J; SocStory(i, FString::Printf(TEXT("Apprenticed to %s the %s."), *Soc[Best].Name, PTJobName((EPTJob)J))); }
			}
		}
		for (int32 i : Kids) Soc[i].Job = EPTJob::Child;
		// roles for the movement sim
		for (int32 i : Workers) { FPTAgent& A = Agents[i]; const EPTJob J = Soc[i].Job; A.Role = J == EPTJob::Hunter ? (i % 4 == 0 ? 2 : 1) : J == EPTJob::Gatherer ? (i % 3 == 0 ? 3 : 0) : 0; }
		for (int32 i : Teens) { FPTAgent& A = Agents[i]; if (Agents.IsValidIndex(Soc[i].Mentor)) A.Role = Agents[Soc[i].Mentor].Role; }
		// work output, skills, teaching
		float Know = 0.f; int32 Healers = 0, Guards = 0, Carers = 0, Shamans = 0;
		for (int32 i : Workers)
		{
			FPTAgent& A = Agents[i]; FPTSoc& S = Soc[i]; const int32 J = (int32)S.Job;
			const float Sk = S.Skill[J]; const bool bElder = A.AgeDays > A.LifeDays * 0.75f;
			S.Skill[J] = FMath::Min(1.f, S.Skill[J] + 0.025f * (1.f - S.Skill[J] * 0.6f) * (bElder ? 0.5f : 1.f));
			if (bElder) Know += 0.6f;
			Know += GPTKnowEveryone; // 17 Dec: everyday learning by every working adult - a fresh camp has hardly any toolmakers or shamans, and research stood still for days
			switch (S.Job)
			{
			case EPTJob::Toolmaker: Know += 1.2f * (0.5f + Sk); if (Res && Res->RemoveResource(Tr, EResourceType::Stone, 1)) TS.Tools += 1.f + Sk; break;
			case EPTJob::Shaman: Know += 1.6f * (0.5f + Sk); ++Shamans; break;
			case EPTJob::Builder: TS.BuildProgress += 12.f * (0.5f + Sk); if (Res && (!GPTStartFresh || Res->GetAmount(Tr, EResourceType::Wood) > 10) && Res->RemoveResource(Tr, EResourceType::Wood, 1)) Res->AddResource(Tr, EResourceType::Poles, 2); break; // S14: split wood into poles (fresh start: only spare wood, the fire pit needs its 5)
			case EPTJob::Gatherer: if (Res) Res->AddResource(Tr, EResourceType::Grass, 2 + (int32)(2.f * Sk)); break; // S14: long grass cut and bundled
			case EPTJob::Tailor: if (Res && Res->RemoveResource(Tr, EResourceType::Hides, 1)) TS.Clothing += 1.f + Sk; else TS.Clothing += 0.2f; break;
			case EPTJob::Healer: ++Healers; break;
			case EPTJob::Guard: ++Guards; break;
			case EPTJob::Carer: ++Carers; break;
			default: break;
			}
			if (Sk > 0.5f && S.Skill[J] - 0.025f <= 0.5f) SocStory(i, FString::Printf(TEXT("Became a skilled %s."), PTJobName(S.Job)));
		}
		for (int32 i : Teens)
		{
			FPTSoc& S = Soc[i]; const int32 J = (int32)S.MentorJob; if (J <= 0 || J >= 10) continue;
			const float Teach = Agents.IsValidIndex(S.Mentor) ? Soc[S.Mentor].Skill[J] : 0.f;
			S.Skill[J] = FMath::Min(1.f, S.Skill[J] + 0.02f + 0.04f * Teach);
		}
		// healing
		for (int32 i : Adults) if (Agents[i].Wounds > 0.f && Healers > 0) { Agents[i].Wounds = FMath::Max(0.f, Agents[i].Wounds - 25.f * Healers); Agents[i].Health = FMath::Min(100.f, Agents[i].Health + 12.f); }
		// building: new huts (era style) when builders finish and wood allows
		if (!GPTStartFresh && TS.BuildProgress >= 100.f && TS.Huts < 12 && Res && Res->RemoveResource(Tr, EResourceType::Wood, 15))
		{
			TS.BuildProgress -= 100.f; TS.Huts++;
			static const TCHAR* HutN[] = { TEXT("lean-to"), TEXT("hide dome"), TEXT("mammoth-bone hut"), TEXT("longhouse") };
			SocLog(t, FString::Printf(TEXT("The builders raise a new %s (%d huts)."), HutN[FMath::Clamp(TS.Era - 1, 0, 3)], TS.Huts));
		}
		TS.BuildProgress = FMath::Min(TS.BuildProgress, 150.f);
		// research
		TS.Knowledge += Know * TS.KnowMul;
		UE_LOG(LogTemp, Log, TEXT("[PTRes] tribe %d day +%.1f knowledge (now %.0f), tech %d, era %d"), t, Know * TS.KnowMul, TS.Knowledge, TS.Tech, TS.Era);
		const TArray<FPTTech>& Techs = PTTechs();
		while (TS.Tech < Techs.Num() && TS.Knowledge >= Techs[TS.Tech].Cost)
		{
			TS.Knowledge -= Techs[TS.Tech].Cost; const FPTTech& Tc = Techs[TS.Tech]; TS.Tech++;
			SocLog(t, FString::Printf(TEXT("Discovery: %s!"), Tc.Name));
			if (Tc.Era > TS.Era) { TS.Era = Tc.Era; SocLog(t, FString::Printf(TEXT("The tribe enters the %s era."), PTEraName(TS.Era))); bHutsDirty = true; }
		}
		// needs: warmth and morale
		const float ClothF = TS.Pop > 0 ? FMath::Min(0.5f, TS.Clothing / TS.Pop * 0.15f) : 0.f;
		TS.Warmth = FMath::Clamp(100.f * (1.f - Cold * (1.f - ClothF - TS.WarmBonus - 0.08f * TS.Era)), 0.f, 100.f);
		if (TS.Warmth < 30.f) for (int32 i : Adults) { Agents[i].Health -= 4.f; Agents[i].Energy -= 10.f; }
		float M = 55.f + FMath::Clamp(Food / FMath::Max(1, TS.Pop) * 2.f, 0.f, 15.f) + (TS.Warmth - 50.f) * 0.2f + Shamans * 6.f + Carers * 2.f + (Agents.IsValidIndex(TS.Chief) ? Soc[TS.Chief].Respect * 0.1f : -10.f);
		if (bFamine) { M -= 25.f; if (!TS.bFamine) SocLog(t, TEXT("Famine: the stores are empty.")); for (int32 i : Adults) { Agents[i].Health -= 3.f; } }
		TS.bFamine = bFamine;
		TS.Morale = FMath::Clamp(FMath::Lerp(TS.Morale, M, 0.35f), 0.f, 100.f);
		TS.Guards = Guards;
		for (int32 i : Adults) Soc[i].Morale = TS.Morale;
		// hunts in the chronicle
		const int32 FoodDelta = Food - TS.LastFood; const bool bFirst = TS.LastFood <= -999; TS.LastFood = Food; if (bFirst) TS.LastFood = Food;
		if (!bFirst && FoodDelta > 25) SocLog(t, FString::Printf(TEXT("The hunters bring home meat (+%d food)."), FoodDelta));
	}
	S2Daily();
	if (bHutsDirty) { bHutsDirty = false; RebuildHuts(); }
	AdvDaily();
}

// work hours: villagers with a camp job go to their spot and work there; returns true if handled
bool UPTEcosystemSubsystem::SocWork(int32 I, float Hour)
{
	if (!Soc.IsValidIndex(I) || !Soc[I].bInit) return false;
	FPTAgent& A = Agents[I]; FPTSoc& S = Soc[I];
	const FVector V = Tribes[A.Tribe].Village;
	EPTJob J = S.Job;
	if (J == EPTJob::Apprentice)
	{
		if (Agents.IsValidIndex(S.Mentor) && Agents[S.Mentor].bAlive) { const FPTAgent& Mt = Agents[S.Mentor]; if (S.MentorJob == EPTJob::Hunter || S.MentorJob == EPTJob::Gatherer) return false; A.State = EPTCreatureState::Work; A.Target = Mt.Pos + A.Offset.GetSafeNormal() * 160.f; return true; }
		return false;
	}
	if (J == EPTJob::Hunter || J == EPTJob::Gatherer || J == EPTJob::None || J == EPTJob::Child) return false;
	const float Ang = (I % 7) * 0.9f;
	FVector Spot = V;
	switch (J)
	{
	case EPTJob::Toolmaker: { const FVector Wk = S2SitePos(A.Tribe, PTB_Workshop, FVector(1e9f)); if (Wk.X < 1e8f) { Spot = Wk + FVector(FMath::Cos(Ang) * 150.f, FMath::Sin(Ang) * 90.f, 0) * TribeBuildScale(A.Tribe); break; } // 16 Dec: knappers work under the workshop roof once there is one
		Spot = CampAt(A.Tribe, 150.f, -250.f) + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 240.f * TribeBuildScale(A.Tribe); break; } // knapping at the fire ring
	case EPTJob::Builder: Spot = HutWallSpot(A.Tribe, I); break;                                                          // no site to raise: repairing a hut, at its wall
	case EPTJob::Tailor: { const FVector R = HideRackPos(A.Tribe); Spot = R + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 130.f * TribeBuildScale(A.Tribe); break; } // scraping hides at the hide rack
	case EPTJob::Healer: Spot = S2SitePos(A.Tribe, PTB_Healer, CampAt(A.Tribe, 500.f, 650.f)) + FVector(-200.f, 150.f, 0); break;
	case EPTJob::Shaman: { const FVector Tt = TotemPos(A.Tribe); Spot = S2SitePos(A.Tribe, PTB_Shrine, Tt); Spot += (V - Spot).GetSafeNormal2D() * 150.f; break; } // at the shrine / totem, facing it
	case EPTJob::Carer:
	{
		int32 Kid = INDEX_NONE; for (int32 k = 0; k < Agents.Num() && Kid == INDEX_NONE; ++k) if (Agents[k].bAlive && Agents[k].Tribe == A.Tribe && Soc.IsValidIndex(k) && Soc[k].Job == EPTJob::Child) Kid = k;
		Spot = Kid != INDEX_NONE ? Agents[Kid].Pos + FVector(120.f, 0, 0) : V + FVector(300.f, 300.f, 0); break;
	}
	case EPTJob::Guard:
	{
		if (FVector::Dist2D(A.Pos, A.Target) > 200.f && A.State == EPTCreatureState::Work && A.StateTime < 60.f) return true;
		const float GA = Rng.FRandRange(0.f, 2.f * PI); Spot = V + FVector(FMath::Cos(GA), FMath::Sin(GA), 0) * 2600.f; A.StateTime = 0.f; break; // patrol the edge
	}
	default: break;
	}
	if (A.State != EPTCreatureState::Work) A.StateTime = 0.f;
	A.State = EPTCreatureState::Work; A.Target = J == EPTJob::Healer ? Spot : FreeSpot(Spot); // 16 Dec: never a spot inside the rack or wall
	return true;
}

// children follow a carer when there is one (else their mother) and play around them
bool UPTEcosystemSubsystem::SocChild(int32 I)
{
	FPTAgent& A = Agents[I];
	int32 Carer = INDEX_NONE;
	for (int32 k = 0; k < Agents.Num() && Carer == INDEX_NONE; ++k) if (Agents[k].bAlive && Agents[k].Tribe == A.Tribe && Soc.IsValidIndex(k) && Soc[k].Job == EPTJob::Carer) Carer = k;
	const int32 F = Carer != INDEX_NONE ? Carer : A.Mother;
	if (!Agents.IsValidIndex(F) || !Agents[F].bAlive) return false;
	A.State = EPTCreatureState::Wander;
	if (FVector::Dist2D(A.Pos, A.Target) < 120.f || FVector::Dist2D(A.Target, Agents[F].Pos) > 900.f)
		A.Target = Agents[F].Pos + FVector(Rng.FRandRange(-600.f, 600.f), Rng.FRandRange(-600.f, 600.f), 0); // running about, playing
	return true;
}

int32 UPTEcosystemSubsystem::SocHutEra(int32 Tribe) const { return TSoc.IsValidIndex(Tribe) ? TSoc[Tribe].Era : 2; }
int32 UPTEcosystemSubsystem::SocHutCount(int32 Tribe) const { return TSoc.IsValidIndex(Tribe) ? TSoc[Tribe].Huts : 7; }

void UPTEcosystemSubsystem::SelectNearestRay(const FVector& O, const FVector& Dir)
{
	float Best = 250.f; int32 B = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Species != HumanSpecies) continue;
		const FVector P = A.Pos + FVector(0, 0, 90.f); const float t = FVector::DotProduct(P - O, Dir); if (t < 0.f) continue;
		const float d = FVector::Dist(O + Dir * t, P); if (d < Best) { Best = d; B = i; }
	}
	if (B != INDEX_NONE) { Selected = B; UITribe = Agents[B].Tribe; }
}

static UPTEcosystemSubsystem* PTSocEco(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
static FAutoConsoleCommandWithWorldAndArgs GPTUiSelect(TEXT("pt.ui.select"), TEXT("pt.ui.select <tribe> [n]: select the n-th adult of a tribe"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) E->UISelect(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 0); }));
static FAutoConsoleCommandWithWorldAndArgs GPTUiPanel(TEXT("pt.ui.panel"), TEXT("pt.ui.panel <0 none|1 research|2 build|3 chronicle>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) E->UIPanel = A.Num() ? FCString::Atoi(*A[0]) : 0; }));
static FAutoConsoleCommandWithWorldAndArgs GPTUiTribe(TEXT("pt.ui.tribe"), TEXT("pt.ui.tribe <0-3>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) E->UITribe = A.Num() ? FCString::Atoi(*A[0]) : 1; }));
static FAutoConsoleCommandWithWorldAndArgs GPTUiShow(TEXT("pt.ui"), TEXT("pt.ui <0|1> show the game UI"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) E->bShowUI = !A.Num() || FCString::Atoi(*A[0]) != 0; }));
static FAutoConsoleCommandWithWorldAndArgs GPTEra(TEXT("pt.era"), TEXT("pt.era <tribe> <1-4>: debug-set a tribe's era (huts change style)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) E->DebugSetEra(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 1); }));
static FAutoConsoleCommandWithWorldAndArgs GPTSocDays(TEXT("pt.soc.days"), TEXT("pt.soc.days <n>: run n society days (jobs, research, chiefs) at once"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = PTSocEco(W)) { const int32 N = A.Num() ? FCString::Atoi(*A[0]) : 1; for (int32 k = 0; k < N; ++k) E->DebugSocDay(); } }));

void UPTEcosystemSubsystem::UISelect(int32 Tribe, int32 N)
{
	UITribe = Tribe; int32 c = 0;
	for (int32 i = 0; i < Agents.Num(); ++i) if (Agents[i].bAlive && Agents[i].Species == HumanSpecies && Agents[i].Tribe == Tribe && Soc.IsValidIndex(i) && Soc[i].Job != EPTJob::Child && Soc[i].Job != EPTJob::Apprentice) { if (c++ == N) { Selected = i; return; } }
}
void UPTEcosystemSubsystem::DebugSetEra(int32 Tribe, int32 Era)
{
	if (!TSoc.IsValidIndex(Tribe)) return;
	TSoc[Tribe].Era = FMath::Clamp(Era, 1, 4);
	const TArray<FPTTech>& T = PTTechs(); int32 k = 0; while (k < T.Num() && T[k].Era <= TSoc[Tribe].Era) ++k; TSoc[Tribe].Tech = FMath::Max(1, k - 2);
	RebuildHuts();
}
void UPTEcosystemSubsystem::DebugSocDay() { SocDaily(); }

void UPTEcosystemSubsystem::EnsureEraHutISMs()
{
	if (!HutISM || !Visuals) return;
	static const TCHAR* Mats[4] = { TEXT("/Game/PrimalTribes/Huts/MI_HutHide2.MI_HutHide2"), nullptr, TEXT("/Game/PrimalTribes/Huts/MI_HutBone.MI_HutBone"), TEXT("/Game/PrimalTribes/Huts/MI_HutLong.MI_HutLong") };
	for (int32 e = 0; e < 4; ++e)
	{
		if (e == 1 || EraHutISM[e]) continue;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
		// demo: real lean-to and longhouse models (Blender, keira\demo\bld) for the era-1 / era-4 buildings
		UStaticMesh* Own = e == 0 ? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Buildings/S27/SM_LeanTo.SM_LeanTo"), nullptr, LOAD_NoWarn | LOAD_Quiet) : e == 3 ? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Buildings/S27/SM_Longhouse.SM_Longhouse"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		if (Own) { C->SetStaticMesh(Own); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(Visuals->GetRootComponent()); C->RegisterComponent(); C->SetWorldTransform(HutISM->GetComponentTransform()); EraHutISM[e] = C; UE_LOG(LogTemp, Log, TEXT("[PTSoc] era %d building mesh %s"), e + 1, *Own->GetName()); continue; }
		C->SetStaticMesh(HutISM->GetStaticMesh());
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Visuals->GetRootComponent());
		C->RegisterComponent();
		C->SetWorldTransform(HutISM->GetComponentTransform());
		if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, Mats[e]))
		{
			if (UStaticMesh* SM = HutISM->GetStaticMesh())
				for (int32 s = 0; s < SM->GetStaticMaterials().Num(); ++s)
				{
					const UMaterialInterface* Cur = HutISM->GetMaterial(s);
					const FString SN = SM->GetStaticMaterials()[s].MaterialSlotName.ToString() + TEXT("|") + (Cur ? Cur->GetName() : FString());
					UE_LOG(LogTemp, Log, TEXT("[PTSoc] era %d hut slot %d %s"), e + 1, s, *SN);
					if (SN.Contains(TEXT("Hide"))) C->SetMaterial(s, MI);
				}
		}
		EraHutISM[e] = C;
	}
}

// S14: one place for the hut ring. Huts are ~6.4-7.7 m across (scale 1.2-1.45 of the 5.3 m SM_HideHut), so the ring radius grows with the hut count to keep them apart
// Floresiensis stand ~0.42 of a Sapiens: their huts, fires, racks, stores and camp layout are built to their size
static float GPTFloBuild = 0.62f; // matches their ~1.06 m stature (0.62 of the other tribes)
static FAutoConsoleVariableRef CVFloBuild(TEXT("pt.flo.buildscale"), GPTFloBuild, TEXT("Size of Floresiensis buildings and camp layout relative to the other tribes (takes effect as the camp rebuilds)"));
float UPTEcosystemSubsystem::TribeBuildScale(int32 t) const
{
	return Tribes.IsValidIndex(t) && Tribes[t].Tribe == ETribe::Floresiensis ? FMath::Clamp(GPTFloBuild, 0.2f, 1.f) : 1.f;
}
int32 UPTEcosystemSubsystem::TribeNear(const FVector& P, float MaxDist) const
{
	int32 B = INDEX_NONE; float BD = MaxDist * MaxDist;
	for (int32 t = 0; t < Tribes.Num(); ++t) { const float D = FVector::DistSquared2D(Tribes[t].Village, P); if (D < BD) { BD = D; B = t; } }
	return B;
}

FVector UPTEcosystemSubsystem::HutSpot(int32 t, int32 h, float* OutAng, float* OutSize) const
{
	if (!Tribes.IsValidIndex(t)) return FVector::ZeroVector;
	const FPTTribeState& T = Tribes[t]; const float K = TribeBuildScale(t);
	const uint32 HS = (uint32)(h * 7919 + (int32)FMath::Abs(T.Village.X) * 31 + (int32)FMath::Abs(T.Village.Y) * 17);
	auto HR = [HS](int32 k) { uint32 x = (HS + (uint32)k * 2654435761u); x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (x % 10000) / 10000.f; };
	const int32 N = FMath::Max(7, SocHutCount(t));
	const int32 Era = FMath::Clamp(SocHutEra(t), 1, 4);
	const float D = ((Era == 4 ? 1500.f : 780.f) + 250.f) * K; // footprint + walking gap (scaled with the tribe's build size)
	const float R0 = FMath::Max(1350.f * K, N * D / (2.f * PI));
	const float Ang = h * 2.f * PI / N + (HR(1) - 0.5f) * 0.25f;
	if (OutAng) *OutAng = Ang;
	if (OutSize) *OutSize = (1.2f + 0.25f * HR(3)) * K;
	const FVector Fire = T.Village + FVector(150.f, -250.f, 0);
	return Fire + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * (R0 + (300.f * HR(2) + (h % 2) * 250.f) * K);
}

bool UPTEcosystemSubsystem::PoseAtHut(int32 t, int32 h, float CamDist, float CamYawOff)
{
	if (!Tribes.IsValidIndex(t) || h < 0 || h >= SocHutCount(t)) return false;
	float Ang = 0.f, HSz = 1.3f; const FVector Hc = HutSpot(t, h, &Ang, &HSz);
	const FVector Out = -FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0); // the door faces the fire
	const int32 Era = FMath::Clamp(SocHutEra(t), 1, 4);
	const float Rad = 265.f * HSz * (Era == 4 ? 1.1f : Era == 3 ? 1.1f : 1.f);
	FVector Door = Hc + Out * (Rad + 40.f); bool bOk = false; const float Z = TraceGround(Door.X, Door.Y, bOk); Door.Z = bOk ? Z : GroundZ(Door.X, Door.Y);
	const int32 HS = SpeciesIndex("Human"); int32 Pick = INDEX_NONE;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (A.bAlive && A.Species == HS && A.Tribe == t && !A.bFemale && A.AgeDays >= Species[HS]->MaturityDays) { Pick = i; break; } }
	if (Pick == INDEX_NONE) return false;
	Posed.Reset(); FPTAgent& A = Agents[Pick];
	A.Pos = Door + FRotator(0, Out.Rotation().Yaw + 90.f, 0).Vector() * 70.f; A.Target = A.Pos; A.Speed = 0.f; A.State = EPTCreatureState::Rest; A.StateTime = 0.f;
	const float CamYaw = Out.Rotation().Yaw + CamYawOff;
	A.Yaw = CamYaw; Posed.Add(Pick);
	UE_LOG(LogTemp, Log, TEXT("[PTHut] tribe %d hut %d centre %s size %.2f door %s agent %d"), t, h, *Hc.ToCompactString(), HSz, *Door.ToCompactString(), Pick);
	return ViewPointAt(Door, CamDist, 150.f, CamYaw + 180.f, 140.f);
}
static FAutoConsoleCommandWithWorldAndArgs GPTHutView(TEXT("pt.hutview"), TEXT("pt.hutview <tribe> <hut> [camdist] [yawoff]: an adult at the hut door, camera on it (scale check)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr)
			E->PoseAtHut(A.Num() ? FCString::Atoi(*A[0]) : 1, A.Num() > 1 ? FCString::Atoi(*A[1]) : 0, A.Num() > 2 ? FCString::Atof(*A[2]) : 1100.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 25.f);
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTTeens(TEXT("pt.teens"), TEXT("pt.teens [tribe n]: (test: first age n kids of the tribe to 13-15) list every teen (10-16): age in years, job, state, action, distance to their work"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return; if (Args.Num() >= 2) E->TeensMake(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1])); E->TeensLog(); }));
void UPTEcosystemSubsystem::TeensLog()
{
	const UPTSpeciesData* HD = GetHumanData(); if (!HD) return; const float Mat = HD->MaturityDays; int32 N = 0, Work = 0;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i]; if (!A.bAlive || !IsPerson(i) || !Soc.IsValidIndex(i) || A.AgeDays < Mat * 0.6f || A.AgeDays >= Mat) continue; ++N;
		const int32 Act = PersonAction(i); if ((int32)Soc[i].Job >= 1 && (int32)Soc[i].Job <= 9) ++Work;
		UE_LOG(LogTemp, Log, TEXT("[PTTeen] #%d tribe %d age %.1f job %s mentor-job %s state %d action %d"), i, A.Tribe, A.AgeDays / Mat * 16.f, PTJobName(Soc[i].Job), PTJobName(Soc[i].MentorJob), (int32)A.State, Act);
	}
	UE_LOG(LogTemp, Log, TEXT("[PTTeen] %d teens, %d with a job of their own"), N, Work);
}
void UPTEcosystemSubsystem::TeensMake(int32 t, int32 N)
{
	const UPTSpeciesData* HD = GetHumanData(); if (!HD) return; const float Mat = HD->MaturityDays; int32 c = 0;
	for (int32 i = 0; i < Agents.Num() && c < N; ++i) { FPTAgent& A = Agents[i]; if (!A.bAlive || !IsPerson(i) || A.Tribe != t || A.AgeDays >= Mat * 0.6f || A.AgeDays < Mat * 0.2f) continue; A.AgeDays = Mat * (0.82f + 0.05f * (c % 3)); ++c; }
	UE_LOG(LogTemp, Log, TEXT("[PTTeen] aged %d kids of tribe %d into teens"), c, t);
}
static FAutoConsoleCommandWithWorldAndArgs GPTWhere(TEXT("pt.where"), TEXT("pt.where <agent>: log an agent's sim position, state and its person actor's location"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E && Args.Num()) E->WhereLog(FCString::Atoi(*Args[0])); }));
void UPTEcosystemSubsystem::WhereLog(int32 i)
{
	if (!Agents.IsValidIndex(i)) return; const FPTAgent& A = Agents[i];
	FString PL = TEXT("none"); if (PersonPool.IsValidIndex(A.Person) && PersonPool[A.Person]) PL = PersonPool[A.Person]->GetActorLocation().ToCompactString() + (PersonPool[A.Person]->IsHidden() ? TEXT(" hidden") : TEXT(""));
	UE_LOG(LogTemp, Log, TEXT("[PTWhere] #%d alive %d pos %s target %s state %d posed %d crew %d person %d at %s"), i, A.bAlive ? 1 : 0, *A.Pos.ToCompactString(), *A.Target.ToCompactString(), (int32)A.State, Posed.Contains(i) ? 1 : 0, HutCrew.Contains(i) ? 1 : 0, A.Person, *PL);
}
static FAutoConsoleCommandWithWorldAndArgs GPTStartCheck(TEXT("pt.startcheck"), TEXT("pt.startcheck: per tribe - men, women, children, elders, pregnant, and the stores"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (W) if (UPTEcosystemSubsystem* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->StartCheckLog(); }));
void UPTEcosystemSubsystem::StartCheckLog()
{
	if (HumanSpecies == INDEX_NONE) return; const float Mat = Species[HumanSpecies]->MaturityDays;
	for (int32 t = 0; t < Tribes.Num(); ++t)
	{
		int32 M = 0, F = 0, K = 0, El = 0, Pg = 0; float MinA = 1e9f, MaxA = 0.f;
		for (const FPTAgent& A : Agents) if (A.bAlive && A.Tribe == t && A.Species == HumanSpecies)
		{
			const bool bEl = A.LifeDays > 0.f && A.AgeDays > A.LifeDays * 0.75f; MinA = FMath::Min(MinA, A.AgeDays / Mat); MaxA = FMath::Max(MaxA, A.AgeDays / Mat);
			if (A.AgeDays < Mat) ++K; else if (bEl) ++El; else if (A.bFemale) ++F; else ++M;
			if (A.Pregnant > 0.f) ++Pg;
		}
		const ETribe Tr = Tribes[t].Tribe;
		UE_LOG(LogTemp, Log, TEXT("[PTStartCheck] tribe %d men %d women %d kids %d elders %d pregnant %d age/mat %.2f-%.2f | food %d water %d poles %d hides %d grass %d wood %d stone %d"), t, M, F, K, El, Pg, MinA, MaxA,
			Res ? Res->GetAmount(Tr, EResourceType::Food) : -1, Res ? Res->GetAmount(Tr, EResourceType::Water) : -1, Res ? Res->GetAmount(Tr, EResourceType::Poles) : -1, Res ? Res->GetAmount(Tr, EResourceType::Hides) : -1,
			Res ? Res->GetAmount(Tr, EResourceType::Grass) : -1, Res ? Res->GetAmount(Tr, EResourceType::Wood) : -1, Res ? Res->GetAmount(Tr, EResourceType::Stone) : -1);
	}
}
