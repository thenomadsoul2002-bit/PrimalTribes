// 20 Dec: universal click-to-inspect - every world object, resource node, prop, terrain and water feature opens the Ancient Cities inspector.
#include "PTEcosystemSubsystem.h"
#include "PTTimeSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/HitResult.h"
#include "LandscapeProxy.h"
#include "HAL/IConsoleManager.h"

extern int32 GPTSelDog;

namespace
{
	enum : uint8 { IK_None = 0, IK_Tree, IK_Rock, IK_Berry, IK_Herb, IK_Stockpile, IK_Crater, IK_Caravan, IK_Raft, IK_Prop, IK_Water, IK_Terrain, IK_Carcass, IK_Plant };

	struct FPTCand { float Score = 1e30f; uint8 Kind = 0; int32 Idx = INDEX_NONE; FVector Pos = FVector::ZeroVector; float Rad = 120.f; FString Mesh; };

	// distance from a vertical segment (base P, height H) to the view ray; returns the ray parameter
	bool SegHit(const FVector& O, const FVector& D, const FVector& P, float H, float Allow, float& OutT, float& OutDist)
	{
		float Best = 1e30f, BestT = 0.f;
		const int32 N = 6;
		for (int32 k = 0; k <= N; ++k)
		{
			const FVector Q = P + FVector(0, 0, H * k / N);
			const float T = FVector::DotProduct(Q - O, D); if (T < 0.f) continue;
			const float Dist = FVector::Dist(O + D * T, Q);
			if (Dist < Best) { Best = Dist; BestT = T; }
		}
		OutT = BestT; OutDist = Best; return Best < Allow;
	}

	FString SeasonName(const UPTTimeSubsystem* T)
	{
		static const TCHAR* S[4] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };
		return T ? S[FMath::Clamp((int32)T->GetSeason(), 0, 3)] : TEXT("Spring");
	}

	FString TribeName(int32 t)
	{
		static const TCHAR* N[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
		return FString::Printf(TEXT("%s Clan"), N[FMath::Clamp(t, 0, 3)]);
	}
}

void UPTEcosystemSubsystem::ClearInspectObj() { InspectObj.bActive = false; }

void UPTEcosystemSubsystem::ClearOtherSelectionsForInspect()
{
	Selected = INDEX_NONE; SelSet.Reset(); SelSite = INDEX_NONE; SelStore = INDEX_NONE; GPTSelDog = INDEX_NONE; FollowAgent = INDEX_NONE;
}

FString UPTEcosystemSubsystem::InspectMeshLabel(int32 ObsIdx) const
{
	if (const int32* F = TreeForest.Find(ObsIdx))
		if (Trees.IsValidIndex(*F) && ForestISK.IsValidIndex(Trees[*F].Kind) && ForestISK[Trees[*F].Kind] && ForestISK[Trees[*F].Kind]->GetSkinnedAsset())
			return ForestISK[Trees[*F].Kind]->GetSkinnedAsset()->GetPathName();
	if (TreeRef.IsValidIndex(ObsIdx) && TreeRef[ObsIdx].Key.IsValid() && TreeRef[ObsIdx].Key->GetStaticMesh())
		return TreeRef[ObsIdx].Key->GetStaticMesh()->GetPathName();
	return FString();
}

void UPTEcosystemSubsystem::FillInspectTree(int32 k)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = IK_Tree; I.RefIndex = k;
	const FVector P(TreeObs[k].X, TreeObs[k].Y, 0.f); bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk);
	I.Pos = FVector(P.X, P.Y, bOk ? G : GroundZ(P.X, P.Y));
	const FString M = InspectMeshLabel(k); const FString ML = M.ToLower();
	float Scale = FMath::Clamp(TreeObs[k].Z / 50.f, 0.6f, 1.6f);
	bool bFallen = false;
	if (const int32* F = TreeForest.Find(k)) if (Trees.IsValidIndex(*F)) { Scale = Trees[*F].Scale; bFallen = Trees[*F].FallT > 0.f; }
	FString Sp = TEXT("Woodland Tree");
	if (ML.Contains(TEXT("oak"))) Sp = TEXT("English Oak");
	else if (ML.Contains(TEXT("beech"))) Sp = TEXT("European Beech");
	else if (ML.Contains(TEXT("alder"))) Sp = TEXT("Black Alder");
	else if (ML.Contains(TEXT("hazel"))) Sp = TEXT("Common Hazel");
	else if (ML.Contains(TEXT("pine")) || ML.Contains(TEXT("spruce"))) Sp = TEXT("Pine");
	else if (ML.Contains(TEXT("birch"))) Sp = TEXT("Birch");
	else if (ML.Contains(TEXT("willow"))) Sp = TEXT("Willow");
	const bool bStump = ML.Contains(TEXT("stump"));
	I.Name = bStump ? TEXT("TREE STUMP") : bFallen ? FString::Printf(TEXT("FELLED %s"), *Sp.ToUpper()) : Sp.ToUpper();
	I.Subtitle = bStump ? TEXT("Old Stump & Roots") : ML.Contains(TEXT("hazel")) ? TEXT("Hazel Coppice") : TEXT("Woodland Tree");
	I.Radius = bStump ? 110.f : FMath::Clamp(150.f * Scale, 110.f, 260.f);
	const int32 Wood = bStump ? 2 : FMath::RoundToInt((ML.Contains(TEXT("beech")) ? 22.f : ML.Contains(TEXT("oak")) ? 18.f : ML.Contains(TEXT("hazel")) ? 7.f : 13.f) * Scale);
	const int32 Poles = bStump ? 0 : FMath::RoundToInt((ML.Contains(TEXT("hazel")) ? 6.f : 5.f) * Scale);
	I.Yields.Add({ TEXT("Wood"), FString::Printf(TEXT("~%d"), Wood) });
	if (Poles > 0) I.Yields.Add({ TEXT("Poles"), FString::Printf(TEXT("~%d"), Poles) });
	I.bHarvestable = !bStump;
	float RD = 0.f; if (RiverPts.Num()) NearestRiver(I.Pos, &RD);
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	const float DC = FVector::Dist2D(V, I.Pos) / 100.f;
	I.StateText = bStump ? TEXT("Cut stump - little wood left") : bFallen ? TEXT("Felled - trunk ready to haul") : TEXT("Standing - ready to chop");
	I.InfoText = FString::Printf(TEXT("%s. Mature trees give timber for huts, fires and tools; hazel gives straight poles for frames and racks. Right-click with people selected, or press Gather, to send a woodcutter."), *Sp);
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), DC));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m"), RD / 100.f));
	I.Extra.Add(FString::Printf(TEXT("Season: %s   |   Growth: %s"), *SeasonName(Time), Scale > 1.05f ? TEXT("Mature") : Scale < 0.8f ? TEXT("Young") : TEXT("Grown")));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), I.Pos.X / 100.f, I.Pos.Y / 100.f));
	I.DistCamp = DC;
}

void UPTEcosystemSubsystem::FillInspectRock(int32 k)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = IK_Rock; I.RefIndex = k;
	const FVector P(TreeObs[k].X, TreeObs[k].Y, 0.f); bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk);
	I.Pos = FVector(P.X, P.Y, bOk ? G : GroundZ(P.X, P.Y));
	const FString M = InspectMeshLabel(k); const FString ML = M.ToLower();
	const float R = FMath::Max(60.f, TreeObs[k].Z / 0.75f);
	I.Radius = FMath::Clamp(R + 40.f, 90.f, 320.f);
	const bool bBoulder = R > 130.f || ML.Contains(TEXT("boulder"));
	const bool bFlint = !bBoulder && ((k % 3) == 0 || ML.Contains(TEXT("flint")));
	I.Name = bFlint ? TEXT("FLINT OUTCROP") : bBoulder ? TEXT("MOSSY BOULDER") : TEXT("ROCK CLUSTER");
	I.Subtitle = bFlint ? TEXT("Mineral Deposit") : TEXT("Stone Deposit");
	const int32 Stone = FMath::RoundToInt(FMath::Clamp(R / 9.f, 4.f, 40.f));
	I.Yields.Add({ TEXT("Stone"), FString::Printf(TEXT("~%d"), Stone) });
	if (bFlint) I.Yields.Add({ TEXT("Flint"), FString::Printf(TEXT("~%d"), FMath::Max(2, Stone / 3)) });
	I.bHarvestable = true;
	float RD = 0.f; if (RiverPts.Num()) NearestRiver(I.Pos, &RD);
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, I.Pos) / 100.f;
	I.StateText = TEXT("Solid rock - ready to break");
	I.InfoText = bFlint ? TEXT("A flint-bearing rock. Toolmakers knap flint into blades, scrapers and axe heads, and stone builds hearths and foundations.")
		: TEXT("Stone for hearths, hut foundations, cairns and boiling stones. A toolmaker sent here breaks off usable stone.");
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), I.DistCamp));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m%s"), RD / 100.f, RD < 900.f ? TEXT(" (riverbank)") : TEXT("")));
	I.Extra.Add(FString::Printf(TEXT("Approx. size: %.1f m across"), R * 2.f / 100.f));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), I.Pos.X / 100.f, I.Pos.Y / 100.f));
}

void UPTEcosystemSubsystem::FillInspectPlant(uint8 Kind, int32 k, const FVector& P, const FString& Mesh)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = Kind; I.RefIndex = k; I.Pos = P;
	const int32 Se = Time ? FMath::Clamp((int32)Time->GetSeason(), 0, 3) : 0;
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, P) / 100.f;
	float RD = 0.f; if (RiverPts.Num()) NearestRiver(P, &RD);
	if (Kind == IK_Berry)
	{
		I.Name = TEXT("BERRY THICKET"); I.Subtitle = TEXT("Wild Forage"); I.Radius = 150.f;
		const bool bFruit = (Se == 1 || Se == 2);
		I.bHarvestable = bFruit;
		I.Yields.Add({ TEXT("Food"), bFruit ? TEXT("+12") : Se == 0 ? TEXT("+4") : TEXT("0") });
		I.StateText = bFruit ? FString::Printf(TEXT("Ripe berries (%s) - ready to pick"), *SeasonName(Time)) : Se == 0 ? TEXT("Flowering (Spring) - few berries yet") : TEXT("Dormant (Winter) - bare branches");
		I.InfoText = TEXT("Wild berry bushes around the camp. Gatherers pick them in summer and autumn; the fruit is eaten fresh or stored for winter.");
	}
	else if (Kind == IK_Herb)
	{
		I.Name = TEXT("HERB PATCH"); I.Subtitle = TEXT("Healing Plants"); I.Radius = 110.f;
		const bool bGrow = Se != 3;
		I.bHarvestable = bGrow;
		I.Yields.Add({ TEXT("Grass"), bGrow ? TEXT("+6 Herbs") : TEXT("0") });
		I.StateText = bGrow ? FString::Printf(TEXT("Growing (%s) - ready to gather"), *SeasonName(Time)) : TEXT("Dormant (Winter)");
		I.InfoText = TEXT("Medicinal herbs used by healers to treat wounds and fever, and burned in ritual.");
	}
	else
	{
		const FString ML = Mesh.ToLower();
		const bool bFern = ML.Contains(TEXT("fern")) || ML.Contains(TEXT("bracken"));
		const bool bSap = ML.Contains(TEXT("sapling"));
		I.Name = bFern ? TEXT("FERN THICKET") : bSap ? TEXT("YOUNG SAPLING") : ML.Contains(TEXT("rooibos")) ? TEXT("WILD ROOIBOS BUSH") : TEXT("WILD SHRUB");
		I.Subtitle = TEXT("Wild Plant"); I.Radius = 90.f;
		I.Yields.Add({ TEXT("Grass"), bFern ? TEXT("~3") : TEXT("~2") });
		I.bHarvestable = false;
		I.StateText = Se == 3 ? TEXT("Winter - browned") : FString::Printf(TEXT("Growing (%s)"), *SeasonName(Time));
		I.InfoText = bSap ? TEXT("A young tree that will grow into timber. Leave it to mature.") : TEXT("Undergrowth of the woodland and riverbanks. Useful bedding and thatch fibre, and cover for small game.");
	}
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), I.DistCamp));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m"), RD / 100.f));
	I.Extra.Add(FString::Printf(TEXT("Season: %s"), *SeasonName(Time)));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), P.X / 100.f, P.Y / 100.f));
}

void UPTEcosystemSubsystem::FillInspectStore(int32 s)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = IK_Stockpile; I.RefIndex = s;
	const FPTStore& St = Stores[s]; I.Pos = St.Pos; I.Radius = 150.f;
	I.Name = FString(PTStoreName(St.Kind)).ToUpper() + (St.bGround ? TEXT(" (LOOSE)") : TEXT(""));
	I.Subtitle = St.bGround ? TEXT("Dropped Resource Pile") : TEXT("Village Stockpile");
	static const TCHAR* RK[8] = { TEXT("Food"), TEXT("Wood"), TEXT("Stone"), TEXT("Hides"), TEXT("Food"), TEXT("Bone"), TEXT("Grass"), TEXT("Flint") };
	I.Yields.Add({ RK[FMath::Clamp(St.Kind, 0, 7)], FString::Printf(TEXT("%d / %d"), FMath::RoundToInt(St.Amount), FMath::RoundToInt(St.Cap)) });
	I.bHarvestable = false;
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, St.Pos) / 100.f;
	I.StateText = FString::Printf(TEXT("%s  |  %d%% full"), *TribeName(St.Tribe), FMath::RoundToInt(100.f * St.Amount / FMath::Max(1.f, St.Cap)));
	I.InfoText = St.bGround ? TEXT("Goods dropped on the ground. Haulers carry loose piles into the proper stores; food left outside spoils or is taken by scavengers.")
		: TEXT("A tribe store. Haulers bring gathered and hunted goods here; builders and crafters fetch materials from it.");
	I.Extra.Add(FString::Printf(TEXT("Owner: %s"), *TribeName(St.Tribe)));
	if (St.Kind == 0 || St.Kind == 4) I.Extra.Add(FString::Printf(TEXT("Smoked / dried: %d   |   Lost to spoilage: %d"), FMath::RoundToInt(St.Preserved), FMath::RoundToInt(St.Spoiled)));
	else I.Extra.Add(FString::Printf(TEXT("Lost to scavengers / decay: %d"), FMath::RoundToInt(St.Spoiled)));
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), I.DistCamp));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), St.Pos.X / 100.f, St.Pos.Y / 100.f));
}

void UPTEcosystemSubsystem::FillInspectSimple(uint8 Kind, const FVector& P, int32 Idx)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = Kind; I.RefIndex = Idx; I.Pos = P;
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, P) / 100.f;
	float RD = 0.f; if (RiverPts.Num()) NearestRiver(P, &RD);
	if (Kind == IK_Crater)
	{
		I.Name = TEXT("METEOR CRATER"); I.Subtitle = TEXT("Star-Metal Deposit"); I.Radius = 520.f;
		I.Yields.Add({ TEXT("Flint"), FString::Printf(TEXT("%d Ore"), MeteorOreRemaining) });
		I.bHarvestable = MeteorOreRemaining > 0;
		I.StateText = MeteorOreRemaining > 0 ? TEXT("Glowing crater - Star-Metal can be harvested") : TEXT("Worked out - no ore left");
		I.InfoText = TEXT("A fallen star left this scorched crater. Its Star-Metal ore is forged into Tier 4 Star-Metal weapons (+35% combat and hunt strength).");
	}
	else if (Kind == IK_Caravan)
	{
		I.Name = ActiveCaravan.Name.IsEmpty() ? (ActiveCaravan.bSlaver ? TEXT("SLAVER CARAVAN") : TEXT("MERCHANT CARAVAN")) : ActiveCaravan.Name.ToUpper();
		I.Subtitle = ActiveCaravan.bSlaver ? TEXT("Wandering Slaver Camp (Adults Only)") : TEXT("Wandering Merchant Camp"); I.Radius = 420.f;
		I.Yields.Add({ TEXT("Flint"), FString::Printf(TEXT("%d Tools"), ActiveCaravan.StockTools) });
		I.Yields.Add({ TEXT("Grass"), FString::Printf(TEXT("%d Herbs"), ActiveCaravan.StockHerbs) });
		I.Yields.Add({ TEXT("Hides"), FString::Printf(TEXT("%d"), ActiveCaravan.StockHides) });
		I.StateText = FString::Printf(TEXT("Camped - leaves in %.0f days"), ActiveCaravan.DaysLeft);
		I.InfoText = ActiveCaravan.bSlaver ? TEXT("Adult-only slaver traders. Dealing with them is done from the Tribes panel (Caravan Trade) and costs clan morale.")
			: TEXT("Travelling merchants. Buy and sell Tools, Herbs, Hides, Smoked Food and Exotic Goods from the Tribes panel (Caravan Trade).");
	}
	else if (Kind == IK_Raft)
	{
		I.Name = TEXT("RIVER RAFT"); I.Subtitle = TEXT("Lashed-Log Raft"); I.Radius = 190.f;
		I.Yields.Add({ TEXT("Wood"), TEXT("~10") });
		I.StateText = TEXT("Drifting downstream");
		I.InfoText = TEXT("A lashed-log raft carrying bundles along the river. Rafts let people cross deep water and move goods between banks.");
	}
	else if (Kind == IK_Carcass)
	{
		I.Name = TEXT("ANIMAL CARCASS"); I.Subtitle = TEXT("Butcherable Kill"); I.Radius = 150.f;
		const float Meat = Carcasses.IsValidIndex(Idx) ? Carcasses[Idx].Meat : 0.f;
		I.Yields.Add({ TEXT("Food"), FString::Printf(TEXT("~%d"), FMath::RoundToInt(Meat)) });
		I.Yields.Add({ TEXT("Hides"), TEXT("~2") });
		I.bHarvestable = Meat > 0.f;
		I.StateText = Meat > 0.f ? TEXT("Fresh - ready to butcher") : TEXT("Picked clean");
		I.InfoText = TEXT("A killed animal. Hunters and butchers carry the meat and hide back to the stores.");
	}
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), I.DistCamp));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m"), RD / 100.f));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), P.X / 100.f, P.Y / 100.f));
}

void UPTEcosystemSubsystem::FillInspectProp(const FVector& P, const FString& Mesh, float Rad)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj(); I.bActive = true; I.Kind = IK_Prop; I.Pos = P; I.Radius = FMath::Clamp(Rad, 70.f, 400.f);
	const FString ML = Mesh.ToLower();
	struct FPN { const TCHAR* Key; const TCHAR* Name; const TCHAR* Sub; const TCHAR* Info; };
	static const FPN Tab[] = {
		{ TEXT("dryingrack"), TEXT("DRYING RACK"), TEXT("Camp Prop"), TEXT("Meat and fish are hung here to dry and smoke for winter.") },
		{ TEXT("firewood"), TEXT("FIREWOOD STACK"), TEXT("Camp Prop"), TEXT("Split firewood kept dry beside the hearth.") },
		{ TEXT("spearsleaning"), TEXT("LEANING SPEARS"), TEXT("Camp Prop"), TEXT("Hunting spears stacked ready for the hunt.") },
		{ TEXT("toollayout"), TEXT("TOOL LAYOUT"), TEXT("Camp Prop"), TEXT("Stone tools, flakes and knapping gear laid out by the toolmakers.") },
		{ TEXT("basket"), TEXT("WOVEN BASKET"), TEXT("Camp Prop"), TEXT("A woven basket for berries, grain and small goods.") },
		{ TEXT("claypot"), TEXT("CLAY POT"), TEXT("Camp Prop"), TEXT("A fired clay pot for cooking or storing food and water.") },
		{ TEXT("vessel"), TEXT("STORAGE VESSELS"), TEXT("Camp Prop"), TEXT("Containers for water, grain and dried food.") },
		{ TEXT("gourd"), TEXT("GOURDS"), TEXT("Camp Prop"), TEXT("Dried gourds used as water flasks and bowls.") },
		{ TEXT("grave"), TEXT("BURIAL CAIRN"), TEXT("Sacred Site"), TEXT("Stones piled over a clan grave. The clan remembers its dead here.") },
		{ TEXT("skullstake") , TEXT("SKULL STAKE"), TEXT("Warning Marker"), TEXT("A skull raised on a stake to warn strangers away from the camp.") },
		{ TEXT("sitlog"), TEXT("SITTING LOG"), TEXT("Camp Prop"), TEXT("A log seat by the fire.") },
		{ TEXT("sitstone"), TEXT("SITTING STONE"), TEXT("Camp Prop"), TEXT("A stone seat by the fire.") },
		{ TEXT("hearth"), TEXT("HEARTH STONES"), TEXT("Camp Prop"), TEXT("Stones ringing a hearth.") },
		{ TEXT("bedding"), TEXT("HIDE BEDDING"), TEXT("Camp Prop"), TEXT("Sleeping hides and furs.") },
		{ TEXT("fence"), TEXT("WATTLE FENCE"), TEXT("Camp Prop"), TEXT("A woven wattle fence around the camp.") },
		{ TEXT("log"), TEXT("FALLEN LOG"), TEXT("Deadwood"), TEXT("Deadwood that can be split for firewood.") },
		{ TEXT("stump"), TEXT("TREE STUMP"), TEXT("Deadwood"), TEXT("The stump of a felled tree.") },
		{ TEXT("hide"), TEXT("HIDE"), TEXT("Camp Prop"), TEXT("Prepared animal hide.") },
		{ TEXT("bone"), TEXT("BONES"), TEXT("Camp Prop"), TEXT("Bones kept for tools, needles and ornaments.") },
		{ TEXT("totem"), TEXT("TOTEM"), TEXT("Sacred Prop"), TEXT("A carved clan marker.") },
		{ TEXT("rock") , TEXT("ROCK"), TEXT("Stone"), TEXT("Loose stone.") },
		{ TEXT("stone"), TEXT("STONE"), TEXT("Stone"), TEXT("Loose stone.") },
	};
	I.Name = TEXT("CAMP PROP"); I.Subtitle = TEXT("Village Object"); I.InfoText = TEXT("An object in or near the village.");
	for (const FPN& N : Tab) if (ML.Contains(N.Key)) { I.Name = N.Name; I.Subtitle = N.Sub; I.InfoText = N.Info; break; }
	I.StateText = TEXT("In place");
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, P) / 100.f;
	float RD = 0.f; if (RiverPts.Num()) NearestRiver(P, &RD);
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m"), I.DistCamp));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m"), RD / 100.f));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), P.X / 100.f, P.Y / 100.f));
}

void UPTEcosystemSubsystem::FillInspectGround(const FVector& HitP)
{
	FPTInspectObj& I = InspectObj; I = FPTInspectObj();
	bool bOk = false; float G = TraceGround(HitP.X, HitP.Y, bOk); if (!bOk) G = GroundZ(HitP.X, HitP.Y);
	FVector P(HitP.X, HitP.Y, G);
	float RD = 1e9f; FVector Rv = P; if (RiverPts.Num()) Rv = NearestRiver(P, &RD);
	const float Depth = WaterDepthAt(P, G);
	const bool bWater = Depth > 5.f || (RiverPts.Num() && RD < 260.f && G < Rv.Z + 5.f);
	I.bActive = true; I.Pos = P; I.Radius = 170.f;
	const float Gx = TraceGround(P.X + 150.f, P.Y, bOk), Gy = TraceGround(P.X, P.Y + 150.f, bOk);
	const float Slope = FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(FMath::Square(Gx - G) + FMath::Square(Gy - G)) / 150.f));
	const FVector V = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village : FVector::ZeroVector;
	I.DistCamp = FVector::Dist2D(V, P) / 100.f;
	float Elev = (G - (RiverPts.Num() ? Rv.Z : 0.f)) / 100.f;
	int32 NearTrees = 0; for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && TreeKind.IsValidIndex(k) && TreeKind[k] == 1 && FVector::DistSquared2D(FVector(TreeObs[k].X, TreeObs[k].Y, 0), P) < 1800.f * 1800.f) ++NearTrees;
	const int32 Se = Time ? FMath::Clamp((int32)Time->GetSeason(), 0, 3) : 0;
	if (bWater)
	{
		I.Kind = IK_Water; I.Pos.Z = FMath::Max(G, Rv.Z);
		const bool bFord = Depth < 60.f;
		I.Name = bFord ? TEXT("SHALLOW FORD") : TEXT("RIVER WATER"); I.Subtitle = bFord ? TEXT("River Crossing") : TEXT("Freshwater Stream");
		I.Yields.Add({ TEXT("Food"), TEXT("Fish") }); I.Yields.Add({ TEXT("Water"), TEXT("Fresh") });
		I.bHarvestable = false;
		I.StateText = FString::Printf(TEXT("Water depth %.1f m  |  %s"), Depth / 100.f, bFord ? TEXT("wadeable crossing") : TEXT("deep channel"));
		I.InfoText = TEXT("The river gives fresh drinking water and fish, and shapes where camps and paths can go. Rafts drift along it; fords are the safe places to cross.");
	}
	else
	{
		I.Kind = IK_Terrain;
		if (Slope > 16.f || Elev > 40.f) { I.Name = TEXT("HIGHLAND SLOPE"); I.Subtitle = TEXT("Rising Ground"); }
		else if (RD < 2500.f && Slope < 8.f) { I.Name = TEXT("FERTILE MEADOW"); I.Subtitle = TEXT("River Meadow"); }
		else if (NearTrees >= 3) { I.Name = TEXT("FOREST FLOOR"); I.Subtitle = TEXT("Woodland Ground"); }
		else { I.Name = TEXT("OPEN GRASSLAND"); I.Subtitle = TEXT("Dry Ground"); }
		const bool bBuild = Slope < 14.f && RD > 500.f;
		I.StateText = FString::Printf(TEXT("%s  |  slope %.0f deg"), bBuild ? TEXT("Buildable ground") : TEXT("Poor building ground"), Slope);
		I.Yields.Add({ TEXT("Grass"), Se == 3 ? TEXT("Low") : TEXT("Forage") });
		if (RD < 2500.f && Slope < 8.f) I.Yields.Add({ TEXT("Food"), Se == 3 ? TEXT("Frozen") : TEXT("Farming") });
		I.InfoText = TEXT("Open land. Flat, dry ground away from the river suits huts and stores; meadows near water suit grain plots; forest floor is rich in wood and game.");
	}
	I.Extra.Add(FString::Printf(TEXT("Elevation: %.1f m %s river level"), Elev, Elev >= 0.f ? TEXT("above") : TEXT("below")));
	I.Extra.Add(FString::Printf(TEXT("Distance to river: %.0f m"), RD / 100.f));
	I.Extra.Add(FString::Printf(TEXT("Distance from camp: %.0f m   |   Slope: %.0f deg"), I.DistCamp, Slope));
	I.Extra.Add(FString::Printf(TEXT("Season: %s   |   Nearby trees: %d"), *SeasonName(Time), NearTrees));
	I.Extra.Add(FString::Printf(TEXT("World position: %.0f, %.0f"), P.X / 100.f, P.Y / 100.f));
}

void UPTEcosystemSubsystem::InspectClick(const FVector& O, const FVector& Dir, bool bShift, bool bHasHit, const FVector& HitPos, UPrimitiveComponent* HitComp, int32 HitItem)
{
	const FVector D = Dir.GetSafeNormal();
	InspectObj.bActive = false;

	// ground point under the cursor (hit, or river/terrain plane)
	FVector GP = HitPos; bool bGP = bHasHit;
	if (!bGP && FMath::Abs(D.Z) > 0.01f) { const float Z0 = Tribes.IsValidIndex(UITribe) ? Tribes[UITribe].Village.Z : 0.f; GP = O + D * ((Z0 - O.Z) / D.Z); bGP = D.Z < 0.f; }

	// 1. villager
	{
		float Best = 250.f; int32 B = INDEX_NONE;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			const FPTAgent& A = Agents[i]; if (!A.bAlive || !IsPerson(i)) continue;
			float T, Dd; if (!SegHit(O, D, A.Pos, 170.f, Best, T, Dd)) continue;
			if (Dd < Best) { Best = Dd; B = i; }
		}
		if (B != INDEX_NONE)
		{
			ClearInspectObj();
			Selected = B; UITribe = Agents[B].Tribe; SelStore = INDEX_NONE; SelSite = INDEX_NONE; GPTSelDog = INDEX_NONE;
			if (bShift) { if (SelSet.Contains(B)) SelSet.Remove(B); else SelSet.Add(B); } else { SelSet.Reset(); SelSet.Add(B); }
			return;
		}
	}
	if (bShift) return;
	SelSet.Reset();
	// 2. camp dog
	{
		float Best = 150.f; int32 B = INDEX_NONE;
		for (int32 i = 0; i < Dogs.Num(); ++i) { if (!Dogs[i].bAlive) continue; float T, Dd; if (SegHit(O, D, Dogs[i].Pos, 70.f, Best, T, Dd) && Dd < Best) { Best = Dd; B = i; } }
		if (B != INDEX_NONE) { ClearInspectObj(); GPTSelDog = B; Selected = INDEX_NONE; SelStore = INDEX_NONE; SelSite = INDEX_NONE; return; }
	}
	// 3. wildlife / animal
	{
		float Best = 230.f, BT = 1e30f; int32 B = INDEX_NONE;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			const FPTAgent& A = Agents[i]; if (!A.bAlive || IsPerson(i)) continue;
			float T, Dd; if (!SegHit(O, D, A.Pos, 140.f, Best, T, Dd)) continue;
			if (T < BT) { BT = T; B = i; }
		}
		if (B != INDEX_NONE) { ClearInspectObj(); Selected = B; GPTSelDog = INDEX_NONE; SelStore = INDEX_NONE; SelSite = INDEX_NONE; return; }
	}
	Selected = INDEX_NONE; GPTSelDog = INDEX_NONE; SelStore = INDEX_NONE;
	// 4. building / construction site (screen-space-ish: ray near site centre)
	{
		int32 B = INDEX_NONE; float BD = 300.f;
		for (int32 s = 0; s < Sites.Num(); ++s) { float T, Dd; if (SegHit(O, D, Sites[s].Pos, 220.f, BD, T, Dd) && Dd < BD) { BD = Dd; B = s; } }
		if (B != INDEX_NONE) { SelSite = B; return; }
	}
	SelSite = INDEX_NONE;

	// how far along the ray the ground is: candidates behind the ground can't be clicked
	const float GroundT = bGP ? FVector::DotProduct(GP - O, D) : 1e30f;

	TArray<FPTCand> Sp, Gen;
	auto Add = [&](TArray<FPTCand>& L, uint8 Kind, int32 Idx, const FVector& P, float H, float Allow, float Rad, const FString& Mesh = FString())
	{
		float T, Dd; if (!SegHit(O, D, P, H, Allow, T, Dd)) return;
		if (T > GroundT + 250.f) return;
		FPTCand C; C.Score = Dd / FMath::Max(1.f, Allow) + T * 0.00002f; C.Kind = Kind; C.Idx = Idx; C.Pos = P; C.Rad = Rad; C.Mesh = Mesh; L.Add(C);
	};
	// 5. special world features
	if (bMeteorActive) Add(Sp, IK_Crater, 0, MeteorCraterPos, 120.f, 520.f, 520.f);
	if (ActiveCaravan.bActive) Add(Sp, IK_Caravan, 0, ActiveCaravan.Pos, 220.f, 420.f, 420.f);
	if (RaftLogISM) for (int32 i = 0; i < RaftLogISM->GetInstanceCount(); ++i) { FTransform T; if (RaftLogISM->GetInstanceTransform(i, T, true) && (i % 7) == 0) Add(Sp, IK_Raft, i, T.GetLocation() - FVector(0, 0, 10.f), 40.f, 200.f, 190.f); }
	for (int32 s = 0; s < Stores.Num(); ++s) Add(Sp, IK_Stockpile, s, Stores[s].Pos, 70.f, 170.f, 150.f);
	for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].Meat > 0.f) Add(Sp, IK_Carcass, c, Carcasses[c].Pos, 50.f, 170.f, 150.f);
	for (int32 b = 0; b < BerryPos.Num(); ++b) Add(Sp, IK_Berry, b, BerryPos[b], 90.f, 150.f, 150.f);
	for (int32 b = 0; b < HerbPos.Num(); ++b) Add(Sp, IK_Herb, b, HerbPos[b], 50.f, 100.f, 110.f);

	// 6. trees / rocks (data list, since foliage usually has no collision)
	for (int32 k = 0; k < TreeObs.Num(); ++k)
	{
		if (TreeObs[k].Z <= 0.f) continue;
		const FVector2D C(TreeObs[k].X, TreeObs[k].Y);
		const bool bTree = !TreeKind.IsValidIndex(k) || TreeKind[k] == 1;
		bool bOk = false; const float G = TraceGround(C.X, C.Y, bOk); if (!bOk) continue;
		const FVector Base(C.X, C.Y, G);
		if (bTree) Add(Gen, IK_Tree, k, Base, 1500.f, 230.f, 160.f);
		else Add(Gen, IK_Rock, k, Base, FMath::Max(60.f, TreeObs[k].Z), FMath::Max(110.f, TreeObs[k].Z / 0.75f + 50.f), 120.f);
	}
	for (int32 b = 0; b < BushPos.Num(); ++b) Add(Gen, IK_Plant, b, BushPos[b], 60.f, 90.f, 90.f);

	// hit component (collidable meshes / ISM instances)
	if (bHasHit && HitComp && !Cast<ALandscapeProxy>(HitComp->GetOwner()))
	{
		FString MN;
		if (const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(HitComp)) if (SM->GetStaticMesh()) MN = SM->GetStaticMesh()->GetPathName();
		if (!MN.IsEmpty() && HitComp->GetOwner() == Visuals)
		{
			FVector P = HitPos; float Rad = 100.f;
			if (const UInstancedStaticMeshComponent* IC = Cast<UInstancedStaticMeshComponent>(HitComp)) { FTransform T; if (HitItem >= 0 && IC->GetInstanceTransform(HitItem, T, true)) { P = T.GetLocation(); Rad = 80.f * T.GetScale3D().GetMax(); } }
			const FString ML = MN.ToLower();
			if (!(ML.Contains(TEXT("plane")) || ML.Contains(TEXT("decal")))) { FPTCand C; C.Score = -1.f; C.Kind = IK_Prop; C.Pos = P; C.Rad = Rad; C.Mesh = MN; Gen.Add(C); }
		}
	}

	const FPTCand* BestSp = nullptr; for (const FPTCand& C : Sp) if (!BestSp || C.Score < BestSp->Score) BestSp = &C;
	const FPTCand* BestGen = nullptr; for (const FPTCand& C : Gen) if (!BestGen || C.Score < BestGen->Score) BestGen = &C;
	// a special feature wins unless a tree/rock is clearly the thing right under the cursor and the feature is only near it
	const FPTCand* Pick = BestSp ? BestSp : BestGen;
	if (BestSp && BestGen && BestGen->Score < 0.35f && BestSp->Score > 0.6f) Pick = BestGen;

	// 7. props: scan the ecosystem visuals' small instanced props near the ground point
	FPTCand PropC; bool bProp = false;
	if (!Pick && bGP && Visuals)
	{
		TArray<UInstancedStaticMeshComponent*> Cs; Visuals->GetComponents(Cs);
		for (UInstancedStaticMeshComponent* C : Cs)
		{
			if (!C || !C->GetStaticMesh() || !C->IsVisible() || StoreISM.Contains(C)) continue;
			const FString MN = C->GetStaticMesh()->GetPathName(); const FString ML = MN.ToLower();
			if (ML.Contains(TEXT("plane")) || ML.Contains(TEXT("grass")) || ML.Contains(TEXT("fern")) || ML.Contains(TEXT("decal"))) continue;
			const FBoxSphereBounds MB = C->GetStaticMesh()->GetBounds();
			for (int32 i = 0; i < C->GetInstanceCount(); ++i)
			{
				FTransform T; if (!C->GetInstanceTransform(i, T, true)) continue;
				if (T.GetScale3D().GetMax() < 0.01f) continue;
				const FVector P = T.GetLocation(); if (FVector::DistSquared2D(P, GP) > 1500.f * 1500.f) continue;
				const float Rad = FMath::Max(40.f, (float)MB.BoxExtent.Size2D() * T.GetScale3D().GetMax() * 0.8f);
				const float H = FMath::Max(30.f, (float)MB.BoxExtent.Z * 2.f * T.GetScale3D().Z);
				float Tr, Dd; if (!SegHit(O, D, P, H, Rad + 30.f, Tr, Dd)) continue;
				const float Sc = Dd / (Rad + 30.f);
				if (!bProp || Sc < PropC.Score) { bProp = true; PropC.Score = Sc; PropC.Kind = IK_Prop; PropC.Pos = P; PropC.Rad = Rad; PropC.Mesh = MN; }
			}
		}
		TArray<UStaticMeshComponent*> Ss; Visuals->GetComponents(Ss);
		for (UStaticMeshComponent* C : Ss)
		{
			if (!C || C->IsA<UInstancedStaticMeshComponent>() || !C->GetStaticMesh() || !C->IsVisible()) continue;
			const FVector P = C->Bounds.Origin - FVector(0, 0, C->Bounds.BoxExtent.Z);
			if (FVector::DistSquared2D(P, GP) > 1500.f * 1500.f) continue;
			const float Rad = FMath::Max(40.f, (float)C->Bounds.BoxExtent.Size2D() * 0.8f);
			float Tr, Dd; if (!SegHit(O, D, P, FMath::Max(30.f, (float)C->Bounds.BoxExtent.Z * 2.f), Rad + 30.f, Tr, Dd)) continue;
			const float Sc = Dd / (Rad + 30.f);
			if (!bProp || Sc < PropC.Score) { bProp = true; PropC.Score = Sc; PropC.Kind = IK_Prop; PropC.Pos = P; PropC.Rad = Rad; PropC.Mesh = C->GetStaticMesh()->GetPathName(); }
		}
	}

	if (Pick)
	{
		switch (Pick->Kind)
		{
		case IK_Tree: FillInspectTree(Pick->Idx); break;
		case IK_Rock: FillInspectRock(Pick->Idx); break;
		case IK_Berry: case IK_Herb: FillInspectPlant(Pick->Kind, Pick->Idx, Pick->Pos, Pick->Mesh); break;
		case IK_Plant: FillInspectPlant(IK_Plant, Pick->Idx, Pick->Pos, InspectBushMesh(Pick->Idx)); break;
		case IK_Stockpile: FillInspectStore(Pick->Idx); break;
		case IK_Prop: FillInspectProp(Pick->Pos, Pick->Mesh, Pick->Rad); break;
		default: FillInspectSimple(Pick->Kind, Pick->Pos, Pick->Idx); break;
		}
	}
	else if (bProp) FillInspectProp(PropC.Pos, PropC.Mesh, PropC.Rad);
	else if (bGP) FillInspectGround(GP);
	InspectorTab = 0;
	if (InspectObj.bActive) UE_LOG(LogTemp, Log, TEXT("[PTInspect] click kind=%d name=%s at %s"), InspectObj.Kind, *InspectObj.Name, *InspectObj.Pos.ToCompactString());
}

FString UPTEcosystemSubsystem::InspectBushMesh(int32) const { return TEXT("shrub"); }

bool UPTEcosystemSubsystem::InspectGather()
{
	if (!InspectObj.bActive || !InspectObj.bHarvestable) return false;
	if (InspectObj.Kind == IK_Crater) { FString Out; return HarvestStarMetal(UITribe, Out); }
	return AutoOrderAt(InspectObj.Pos + FVector(0, 0, 5.f));
}

void UPTEcosystemSubsystem::InspectCycle(int32 Dir)
{
	if (!InspectObj.bActive) return;
	const uint8 K = InspectObj.Kind; const FVector P = InspectObj.Pos;
	// gather candidate positions of the same kind
	TArray<TPair<FVector, int32>> L;
	if (K == IK_Tree || K == IK_Rock) { for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && ((TreeKind.IsValidIndex(k) ? TreeKind[k] : 1) == (K == IK_Tree ? 1 : 2))) L.Add({ FVector(TreeObs[k].X, TreeObs[k].Y, 0), k }); }
	else if (K == IK_Berry) { for (int32 k = 0; k < BerryPos.Num(); ++k) L.Add({ BerryPos[k], k }); }
	else if (K == IK_Herb) { for (int32 k = 0; k < HerbPos.Num(); ++k) L.Add({ HerbPos[k], k }); }
	else if (K == IK_Stockpile) { for (int32 k = 0; k < Stores.Num(); ++k) L.Add({ Stores[k].Pos, k }); }
	if (L.Num() < 2) return;
	// order by angle around the current object: next nearest in that direction
	int32 Best = INDEX_NONE; float BD = 1e30f;
	for (int32 n = 0; n < L.Num(); ++n)
	{
		const float Dx = L[n].Key.X - P.X;
		if (FVector::DistSquared2D(L[n].Key, P) < 1.f) continue;
		if ((Dir > 0 && Dx <= 1.f) || (Dir < 0 && Dx >= -1.f)) continue;
		const float Dd = FVector::Dist2D(L[n].Key, P); if (Dd < BD) { BD = Dd; Best = n; }
	}
	if (Best == INDEX_NONE) { for (int32 n = 0; n < L.Num(); ++n) { const float Dx = L[n].Key.X - P.X; if ((Dir > 0 && Dx >= -1.f) || (Dir < 0 && Dx <= 1.f)) continue; if (FMath::Abs(Dx) > BD || Best == INDEX_NONE) { BD = FMath::Abs(Dx); Best = n; } } }
	if (Best == INDEX_NONE) return;
	const int32 k = L[Best].Value;
	if (K == IK_Tree) FillInspectTree(k); else if (K == IK_Rock) FillInspectRock(k); else if (K == IK_Berry || K == IK_Herb) FillInspectPlant(K, k, L[Best].Key, FString()); else if (K == IK_Stockpile) FillInspectStore(k);
	ViewPointAt(InspectObj.Pos + FVector(0, 0, 60.f), 1500.f, 900.f, 35.f, 60.f);
}

void UPTEcosystemSubsystem::SetupClickDemo(const FString& Mode)
{
	const int32 t = Tribes.IsValidIndex(UITribe) ? UITribe : 0;
	UIPanel = 0; ClearOtherSelectionsForInspect(); InspectObj.bActive = false; InspectorTab = 0;
	const FVector V = Tribes.IsValidIndex(t) ? Tribes[t].Village : FVector::ZeroVector;
	const FString M = Mode.ToLower();
	if (M.StartsWith(TEXT("tree")))
	{
		int32 B = INDEX_NONE; float BD = 1e30f;
		// prefer a tree at the woodland edge (few neighbours) so the trunk and selection ring are clearly visible
		for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && (!TreeKind.IsValidIndex(k) || TreeKind[k] == 1))
		{
			const FVector TP(TreeObs[k].X, TreeObs[k].Y, 0); const float Dd = FVector::Dist2D(TP, V); if (Dd < 1200.f || Dd > 9000.f) continue;
			int32 Nb = 0; for (int32 j = 0; j < TreeObs.Num(); ++j) if (j != k && TreeObs[j].Z > 0.f && (!TreeKind.IsValidIndex(j) || TreeKind[j] == 1) && FVector::DistSquared2D(FVector(TreeObs[j].X, TreeObs[j].Y, 0), TP) < 1100.f * 1100.f) ++Nb;
			float RD = 0.f; if (RiverPts.Num()) NearestRiver(TP, &RD);
			const float Sc = Dd + Nb * 900.f + (RD < 700.f ? 5000.f : 0.f);
			if (Sc < BD) { BD = Sc; B = k; }
		}
		if (B != INDEX_NONE)
		{
			FillInspectTree(B);
			// look from the camp side so the view is across open ground toward the tree
			const FVector ToCamp = (V - InspectObj.Pos).GetSafeNormal2D();
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-ToCamp.Y, -ToCamp.X));
			ViewPointAt(InspectObj.Pos, 2300.f, 950.f, Yaw, 380.f);
		}
	}
	else if (M.StartsWith(TEXT("rock")))
	{
		int32 B = INDEX_NONE; float BD = 1e30f;
		for (int32 k = 0; k < TreeObs.Num(); ++k) if (TreeObs[k].Z > 0.f && TreeKind.IsValidIndex(k) && TreeKind[k] == 2) { const float Dd = FVector::Dist2D(FVector(TreeObs[k].X, TreeObs[k].Y, 0), V); if (Dd < BD) { BD = Dd; B = k; } }
		if (B != INDEX_NONE) { FillInspectRock(B); ViewPointAt(InspectObj.Pos + FVector(250.f, 0.f, 40.f), 1300.f, 650.f, 30.f, 60.f); }
	}
	else if (M.StartsWith(TEXT("berry")) || M.StartsWith(TEXT("herb")))
	{
		const TArray<FVector>& L = M.StartsWith(TEXT("herb")) ? HerbPos : BerryPos;
		int32 B = INDEX_NONE; float BD = 1e30f;
		for (int32 k = 0; k < L.Num(); ++k) { const float Dd = FVector::Dist2D(L[k], V); if (Dd < BD) { BD = Dd; B = k; } }
		if (B != INDEX_NONE) { FillInspectPlant(M.StartsWith(TEXT("herb")) ? IK_Herb : IK_Berry, B, L[B], FString()); ViewPointAt(InspectObj.Pos + FVector(300.f, 0.f, 20.f), 1200.f, 650.f, 30.f, 40.f); }
		else if (BushPos.Num()) { FillInspectPlant(IK_Plant, 0, BushPos[0], TEXT("shrub")); }
	}
	else if (M.StartsWith(TEXT("water")) || M.StartsWith(TEXT("river")))
	{
		if (RiverPts.Num())
		{
			float RD; const FVector R = NearestRiver(V, &RD);
			FVector P = R; bool bOk = false; const float G = TraceGround(P.X, P.Y, bOk);
			P.Z = bOk ? G : R.Z - 50.f;
			FillInspectGround(P); InspectObj.Kind = IK_Water; InspectObj.Name = TEXT("RIVER WATER"); InspectObj.Subtitle = TEXT("Freshwater Stream");
			ViewPointAt(FVector(R.X, R.Y, R.Z) + FVector(900.f, 0.f, 0.f), 3600.f, 1900.f, 20.f, 0.f);
		}
	}
	else if (M.StartsWith(TEXT("store")))
	{
		for (int32 s = 0; s < Stores.Num(); ++s) if (Stores[s].Tribe == t) { FillInspectStore(s); ViewPointAt(InspectObj.Pos + FVector(300, 0, 20), 1200.f, 650.f, 30.f, 40.f); break; }
	}
	UE_LOG(LogTemp, Log, TEXT("[PTInspect] demo %s -> active=%d kind=%d name=%s yields=%d"), *Mode, InspectObj.bActive ? 1 : 0, InspectObj.Kind, *InspectObj.Name, InspectObj.Yields.Num());
}

static FAutoConsoleCommandWithWorldAndArgs GPTClickDemo(TEXT("pt.click.demo"), TEXT("pt.click.demo tree|rock|berry|herb|water|store: select a world object into the universal inspector"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupClickDemo(A.Num() ? A[0] : TEXT("tree")); }));
