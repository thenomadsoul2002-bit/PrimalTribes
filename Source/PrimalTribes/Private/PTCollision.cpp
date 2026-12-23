// PrimalTribes S7 - obstacle avoidance and crowd separation for simulated agents (people and animals).
// Agents are simulated (not navmesh pawns), so collision is done here: every hut, building, fire pit, rack, rock-art slab,
// camp prop and tree trunk is a circle in a grid; walkers steer around circles ahead of them and are pushed out of any
// circle they overlap. People also keep a personal-space radius from each other (separation, like RVO).
#include "PTEcosystemSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

const TArray<FTransform>& PTStyleHutX(int32 k, float& OutR);
extern int32 GPTPathPlans, GPTPathFail;
#include "Algo/Reverse.h"
static FIntPoint PTCell(float X, float Y) { return FIntPoint(FMath::FloorToInt(X / 1000.f), FMath::FloorToInt(Y / 1000.f)); }

void UPTEcosystemSubsystem::RebuildObstacles()
{
	Obs.Reset(); ObsGrid.Reset();
	auto AddISM = [&](UInstancedStaticMeshComponent* C, float R, float RScaleByMesh)
	{
		if (!C) return; FTransform T;
		float MR = R;
		if (RScaleByMesh > 0.f && C->GetStaticMesh()) { const FVector E = C->GetStaticMesh()->GetBounds().BoxExtent; MR = FMath::Min(E.X, E.Y) * RScaleByMesh; }
		// S32: long thin things (drying racks, hide frames, log piles) got one circle the size of their short side, so people
		// walked through both ends. Lay a row of circles along the long axis instead.
		FVector Ext = C->GetStaticMesh() ? C->GetStaticMesh()->GetBounds().BoxExtent : FVector(R); const FVector Org = C->GetStaticMesh() ? C->GetStaticMesh()->GetBounds().Origin : FVector::ZeroVector;
		for (int32 i = 0; i < C->GetInstanceCount(); ++i) if (C->GetInstanceTransform(i, T, true))
		{
			const FVector S = T.GetScale3D(); const float EX = Ext.X * S.X, EY = Ext.Y * S.Y;
			if (RScaleByMesh > 0.f && FMath::Max(EX, EY) > 1.6f * FMath::Min(EX, EY) && FMath::Min(EX, EY) > 5.f)
			{
				const bool bX = EX >= EY; const FVector Ax = bX ? T.GetRotation().GetAxisX() : T.GetRotation().GetAxisY(); const float L = bX ? EX : EY, Rr = FMath::Max(22.f, FMath::Min(EX, EY) * RScaleByMesh);
				const FVector Cn = T.TransformPosition(Org); const int32 NC = FMath::Clamp(FMath::CeilToInt(2.f * L / (Rr * 1.4f)), 2, 24);
				for (int32 c = 0; c <= NC; ++c) { const FVector P = Cn + Ax * (L - Rr * 0.6f) * (2.f * c / NC - 1.f); Obs.Add(FVector(P.X, P.Y, Rr)); }
			}
			else Obs.Add(FVector(T.GetLocation().X, T.GetLocation().Y, MR * FMath::Max(S.X, S.Y)));
		}
	};
	AddISM(HutISM, 0.f, 0.85f);
	for (int32 k = 0; k < 4; ++k) AddISM(EraHutISM[k], 0.f, 0.85f);
	static const float BR[7] = { 0.f, 115.f, 0.f, 0.f, 60.f, 0.f, 0.f };
	for (int32 k = 0; k < 7; ++k) AddISM(BuildISM[k], BR[k], BR[k] > 0.f ? 0.f : 0.8f);
	AddISM(PropISM, 0.f, 0.7f);
	AddISM(HerbISM, 0.f, 0.7f);
	for (int32 t = 0; t < 4; ++t) AddISM(ArtISM[t], 0.f, 0.6f);
	for (int32 k = 0; k < 24; ++k) AddISM(CultISM[k], 0.f, 0.6f); // demo: totems, religion buildings, trophies are solid
	for (int32 k = 0; k < 4; ++k) { float HR = 0.f; const TArray<FTransform>& SX = PTStyleHutX(k, HR); for (const FTransform& T : SX) Obs.Add(FVector(T.GetLocation().X, T.GetLocation().Y, HR * 0.85f * T.GetScale3D().X)); } // demo: the per-tribe style huts (they replace a plain hut, so they were missing here)
	for (const FVector& F : FirePos) Obs.Add(FVector(F.X, F.Y, 115.f));
	Obs.Append(SiteSolids); // 16 Dec: palisade stakes, gate posts, standing stones, workshop posts
	// S32: wattle fences were not solid (people walked straight through them): each segment becomes a row of small circles
	for (const auto& KV : VFenceX) for (const FTransform& T : KV.Value)
	{
		const float Len = 300.f * T.GetScale3D().X; const FVector Ax = T.GetRotation().GetForwardVector(); const int32 NC = FMath::Max(2, FMath::CeilToInt(Len / 45.f));
		for (int32 c = 0; c <= NC; ++c) { const FVector P = T.GetLocation() + Ax * (Len * ((float)c / NC - 0.5f)); Obs.Add(FVector(P.X, P.Y, 28.f)); }
	}
	if (!bTreeObs)
	{
		bTreeObs = true; TreeObs.Reset(); TreeKind.Reset(); TreeRef.Reset(); BushPos.Reset();
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			TArray<UInstancedStaticMeshComponent*> Cs; It->GetComponents(Cs);
			for (UInstancedStaticMeshComponent* C : Cs)
			{
				if (!C || !C->GetStaticMesh() || StoreISM.Contains(C)) continue;
				const FString N = C->GetStaticMesh()->GetName();
				const FBoxSphereBounds B = C->GetStaticMesh()->GetBounds();
				{ static TSet<FString> Seen; if (!N.StartsWith(TEXT("Plane")) && !Seen.Contains(N)) { Seen.Add(N); UE_LOG(LogTemp, Log, TEXT("[PTCol] mesh %s ext %s inst %d owner %s"), *N, *B.BoxExtent.ToCompactString(), C->GetInstanceCount(), *It->GetName()); } }
				FTransform T0; const float Sz = (C->GetInstanceCount() > 0 && C->GetInstanceTransform(0, T0, true)) ? T0.GetScale3D().Z : 1.f;
				const bool bTree = *It != Visuals && B.BoxExtent.Z * Sz > 350.f && (N.Contains(TEXT("Tree")) || N.Contains(TEXT("tree")) || N.Contains(TEXT("Trunk")) || N.Contains(TEXT("Pine")) || N.Contains(TEXT("Oak")) || N.Contains(TEXT("Birch")) || N.Contains(TEXT("Beech")));
				const bool bRock = !bTree && *It != Visuals && !N.StartsWith(TEXT("Plane")) && !N.Contains(TEXT("shrub")) && B.BoxExtent.Z * Sz > 40.f && FMath::Min(B.BoxExtent.X, B.BoxExtent.Y) * Sz > 50.f;
				const bool bBush = !bTree && !bRock && B.BoxExtent.Z < 250.f && (N.Contains(TEXT("Bush")) || N.Contains(TEXT("Berry")) || N.Contains(TEXT("Shrub")) || N.Contains(TEXT("Hazel")));
				if (bBush) { FTransform T; for (int32 i = 0; i < C->GetInstanceCount(); ++i) if (C->GetInstanceTransform(i, T, true)) BushPos.Add(T.GetLocation()); continue; }
				if (!bTree && !bRock) continue;
				FTransform T;
				for (int32 i = 0; i < C->GetInstanceCount(); ++i) if (C->GetInstanceTransform(i, T, true))
				{
					const float S = FMath::Max(T.GetScale3D().X, T.GetScale3D().Y);
					TreeObs.Add(FVector(T.GetLocation().X, T.GetLocation().Y, bTree ? FMath::Clamp(45.f * S, 30.f, 90.f) : FMath::Min(B.BoxExtent.X, B.BoxExtent.Y) * 0.75f * S)); TreeKind.Add(bTree ? 1 : 2); TreeRef.Add(TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32>(C, i));
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[PTCol] tree/rock obstacles %d, bushes %d"), TreeObs.Num(), BushPos.Num());
	}
	Obs.Append(TreeObs);
	for (int32 i = 0; i < Obs.Num(); ++i)
	{
		const FVector& O = Obs[i]; const int32 Rc = FMath::CeilToInt((O.Z + 200.f) / 1000.f);
		const FIntPoint C0 = PTCell(O.X, O.Y);
		for (int32 dx = -Rc; dx <= Rc; ++dx) for (int32 dy = -Rc; dy <= Rc; ++dy) ObsGrid.FindOrAdd(FIntPoint(C0.X + dx, C0.Y + dy)).Add(i);
	}
}

static int32 GPTSteerLine = 1; static FAutoConsoleVariableRef CVPTSteerLine(TEXT("pt.steer.line"), GPTSteerLine, TEXT("17 Dec: 1 = only swerve for obstacles that are really in the walking line"));
// steer the wanted direction around obstacles ahead; Target inside an obstacle (entering a hut through its door) is allowed
void UPTEcosystemSubsystem::SteerAgent(FPTAgent& A, FVector& Dir, float BodyR)
{
	const TArray<int32>* L = ObsGrid.Find(PTCell(A.Pos.X, A.Pos.Y)); if (!L) return;
	FVector Push = FVector::ZeroVector;
	for (int32 i : *L)
	{
		const FVector& O = Obs[i]; const FVector2D C(O.X, O.Y);
		if (FVector2D::DistSquared(C, FVector2D(A.Target.X, A.Target.Y)) < FMath::Square(O.Z + 60.f)) continue; // destination is this obstacle
		FVector2D D = C - FVector2D(A.Pos.X, A.Pos.Y); const float Dd = D.Size(); const float R = O.Z + BodyR;
		if (Dd > R + 220.f || Dd < 1.f) continue;
		const FVector2D Dn = D / Dd; const float Ahead = Dn.X * Dir.X + Dn.Y * Dir.Y;
		if (Ahead <= 0.f) continue;
		if (GPTSteerLine && FMath::Abs(Dir.X * D.Y - Dir.Y * D.X) > R + 15.f) continue; // 17 Dec: it is not in the way (the walker passes it by): no swerve
		// side to pass on: keep turning the same way (no dithering)
		const float Side = (Dir.X * Dn.Y - Dir.Y * Dn.X) >= 0.f ? -1.f : 1.f;
		const FVector Tan(-Dn.Y * Side, Dn.X * Side, 0.f);
		const float W = FMath::Clamp(1.f - (Dd - R) / 220.f, 0.f, 1.f) * Ahead;
		Push += Tan * W * 1.6f - FVector(Dn.X, Dn.Y, 0.f) * W * 0.4f;
	}
	if (!Push.IsNearlyZero()) { FVector N = Dir + Push; N.Z = 0.f; if (N.Normalize()) Dir = N; }
}

void UPTEcosystemSubsystem::ResolveAgent(FPTAgent& A, float BodyR)
{
	const TArray<int32>* L = ObsGrid.Find(PTCell(A.Pos.X, A.Pos.Y)); if (!L) return;
	for (int32 i : *L)
	{
		const FVector& O = Obs[i];
		if (FVector2D::DistSquared(FVector2D(O.X, O.Y), FVector2D(A.Target.X, A.Target.Y)) < FMath::Square(O.Z + 60.f)) continue;
		FVector2D D(A.Pos.X - O.X, A.Pos.Y - O.Y); const float Dd = D.Size(); const float R = O.Z + BodyR;
		if (Dd >= R) continue;
		const FVector2D N = Dd > 1.f ? D / Dd : FVector2D(1.f, 0.f);
		A.Pos.X = O.X + N.X * R; A.Pos.Y = O.Y + N.Y * R;
	}
}

// crowd separation (people and animals near the camera): pairs closer than their two body radii are pushed apart
void UPTEcosystemSubsystem::SeparateAgents(float Dt)
{
	static TMap<FIntPoint, TArray<int32>> G; G.Reset(); // reuse buckets so the crowd pass does not allocate a new map every tick
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FPTAgent& A = Agents[i];
		if (!A.bAlive || !Species.IsValidIndex(A.Species) || !Species[A.Species] || Species[A.Species]->Movement == EPTMovement::Air) continue;
		if (FVector::DistSquared2D(A.Pos, CamPos) > 9000.f * 9000.f) continue;
		G.FindOrAdd(FIntPoint(FMath::FloorToInt(A.Pos.X / 200.f), FMath::FloorToInt(A.Pos.Y / 200.f))).Add(i);
	}
	for (auto& KV : G)
	{
		for (int32 dx = 0; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			if (dx == 0 && dy < 0) continue;
			const TArray<int32>* N = (dx == 0 && dy == 0) ? &KV.Value : G.Find(FIntPoint(KV.Key.X + dx, KV.Key.Y + dy));
			if (!N) continue;
			for (int32 a = 0; a < KV.Value.Num(); ++a) for (int32 b = (N == &KV.Value ? a + 1 : 0); b < N->Num(); ++b)
			{
				FPTAgent& P = Agents[KV.Value[a]]; FPTAgent& Q = Agents[(*N)[b]];
				if (Posed.Contains(KV.Value[a]) || Posed.Contains((*N)[b])) continue;
				if (!Species.IsValidIndex(P.Species) || !Species[P.Species] || !Species.IsValidIndex(Q.Species) || !Species[Q.Species]) continue;
				const float RP = FMath::Clamp(Species[P.Species]->BodySizeCm.Y * 0.5f * P.Scale, 25.f, 120.f), RQ = FMath::Clamp(Species[Q.Species]->BodySizeCm.Y * 0.5f * Q.Scale, 25.f, 120.f);
				FVector2D D(Q.Pos.X - P.Pos.X, Q.Pos.Y - P.Pos.Y); const float Dd = D.Size(); const float R = RP + RQ;
				if (Dd >= R) continue;
				if (P.Mother == (*N)[b] || Q.Mother == KV.Value[a]) continue; // babies carried / held close
				const FVector2D Nn = Dd > 1.f ? D / Dd : FVector2D(0.7f, 0.7f);
				const float Ov = (R - Dd) * FMath::Min(1.f, Dt * 8.f) * 0.5f;
				P.Pos.X -= Nn.X * Ov; P.Pos.Y -= Nn.Y * Ov; Q.Pos.X += Nn.X * Ov; Q.Pos.Y += Nn.Y * Ov;
			}
		}
	}
}

// demo collision proof: pt.col.check -> agents near the camera standing inside an obstacle (not their destination) and overlapping pairs
static FAutoConsoleCommandWithWorldAndArgs GPTColCheck(TEXT("pt.col.check"), TEXT("pt.col.check [radius cm]: log agents inside obstacles / overlapping each other near the camera"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
		E->ColCheck(Args.Num() ? FCString::Atof(*Args[0]) : 6000.f);
	}));
void UPTEcosystemSubsystem::ColCheck(float Rad)
{
		UPTEcosystemSubsystem* E = this;
		int32 N = 0, In = 0, Deep = 0, Pairs = 0; FString Ex;
		TArray<int32> Near;
		for (int32 i = 0; i < E->Agents.Num(); ++i)
		{
			const FPTAgent& A = E->Agents[i];
			if (!A.bAlive || E->Species[A.Species]->Movement == EPTMovement::Air) continue;
			if (FVector::DistSquared2D(A.Pos, E->CamPos) > Rad * Rad) continue;
			++N; Near.Add(i);
			for (const FVector& O : E->Obs)
			{
				if (FVector2D::DistSquared(FVector2D(O.X, O.Y), FVector2D(A.Target.X, A.Target.Y)) < FMath::Square(O.Z + 60.f)) continue;
				const float D = FVector2D::Distance(FVector2D(O.X, O.Y), FVector2D(A.Pos.X, A.Pos.Y));
				if (D < O.Z - 10.f) { ++In; if (D < O.Z * 0.6f) { ++Deep; if (Ex.Len() < 400) Ex += FString::Printf(TEXT(" [%d sp%d d%.0f r%.0f]"), i, A.Species, D, O.Z); } break; }
			}
		}
		for (int32 a = 0; a < Near.Num(); ++a) for (int32 b = a + 1; b < Near.Num(); ++b)
		{
			const FPTAgent& P = E->Agents[Near[a]]; const FPTAgent& Q = E->Agents[Near[b]];
			if (P.Mother == Near[b] || Q.Mother == Near[a]) continue;
			if (FVector::Dist2D(P.Pos, Q.Pos) < 25.f) ++Pairs;
		}
		UE_LOG(LogTemp, Log, TEXT("[PTColCheck] agents %d insideObstacle %d deep %d overlappingPairs(<25cm) %d obstacles %d%s"), N, In, Deep, Pairs, E->Obs.Num(), *Ex);
}

// S32: the wattle fence is solid now, so a walker whose straight line to the target crosses the ring away from a gap heads
// for the nearest gap first, walks through it, then on to the target (people were getting stuck against the fence).
void UPTEcosystemSubsystem::FenceRoute(const FPTAgent& A, FVector& Dir) const
{
	for (const auto& KV : VFenceRing)
	{
		const TArray<float>* G = VFenceGap.Find(KV.Key); if (!G || !G->Num()) continue;
		const FVector2D C(KV.Value.X, KV.Value.Y); const float RF = KV.Value.Z, GH = KV.Value.W;
		const FVector2D P(A.Pos.X, A.Pos.Y), T(A.Target.X, A.Target.Y);
		const float dP = FVector2D::Distance(P, C), dT = FVector2D::Distance(T, C);
		if ((dP < RF) == (dT < RF)) continue; // same side
		if (FMath::Abs(dP - RF) > 2500.f) continue;
		// where the straight line crosses the ring
		const FVector2D D = T - P; const float a = D.SizeSquared(); if (a < 1.f) continue;
		const FVector2D F = P - C; const float b = 2.f * FVector2D::DotProduct(F, D), cc = F.SizeSquared() - RF * RF; const float Disc = b * b - 4.f * a * cc; if (Disc < 0.f) continue;
		const float sq = FMath::Sqrt(Disc); float u = (-b - sq) / (2.f * a); if (u < 0.f || u > 1.f) u = (-b + sq) / (2.f * a);
		const FVector2D X = P + D * FMath::Clamp(u, 0.f, 1.f); const float XY = FMath::RadiansToDegrees(FMath::Atan2(X.Y - C.Y, X.X - C.X));
		float Best = 1e9f, BY = 0.f; for (float Gy : *G) { const float d = FMath::Abs(FMath::FindDeltaAngleDegrees(Gy, XY)); if (d < Best) { Best = d; BY = Gy; } }
		if (Best < GH * 0.6f) continue; // the line already goes through a gap
		const FVector2D Rd(FMath::Cos(FMath::DegreesToRadians(BY)), FMath::Sin(FMath::DegreesToRadians(BY)));
		const FVector2D Gp = C + Rd * RF; const float dG = FVector2D::Distance(P, Gp);
		// approach a point just this side of the gap, then step through to just the other side
		const FVector2D Aim = dG > 160.f ? C + Rd * (RF + (dP < RF ? -120.f : 120.f)) : C + Rd * (RF + (dP < RF ? 250.f : -250.f));
		FVector2D N = Aim - P; if (N.Normalize()) Dir = FVector(N.X, N.Y, 0.f);
		return;
	}
}
// ---------------------------------------------------------------------------------------------------------------------------
// S32 pathfinding: people plan a route round huts, fences, racks, trees and rocks instead of walking into them and steering.
// Grid A* (50 cm cells, 8 neighbours, no corner cutting) over the obstacle circles near the start and the goal, then the
// route is string-pulled to as few straight legs as the obstacles allow. A destination inside an obstacle (a hut door, the
// fire, a rack being worked at) stays reachable, the same rule the steering uses.
static float PTSegDist(const FVector2D& P, const FVector2D& Q, const FVector2D& C)
{
	const FVector2D D = Q - P; const float L = D.SizeSquared(); const float U = L > 1.f ? FMath::Clamp(FVector2D::DotProduct(C - P, D) / L, 0.f, 1.f) : 0.f;
	return FVector2D::Distance(C, P + D * U);
}
bool UPTEcosystemSubsystem::LineBlocked(const FVector2D& P, const FVector2D& Q, float BodyR, const FVector2D& Tgt) const
{
	const float Len = FVector2D::Distance(P, Q); const int32 NS = FMath::Max(1, FMath::CeilToInt(Len / 500.f));
	TSet<FIntPoint> SegCells; for (int32 s = 0; s <= NS; ++s) { const FVector2D X = P + (Q - P) * ((float)s / NS); SegCells.Add(PTCell(X.X, X.Y)); }
	for (const FIntPoint& C : SegCells) if (const TArray<int32>* L = ObsGrid.Find(C)) for (int32 i : *L)
	{
		const FVector& O = Obs[i]; const FVector2D Oc(O.X, O.Y);
		if (FVector2D::DistSquared(Oc, Tgt) < FMath::Square(O.Z + 60.f)) continue; // the destination itself
		if (FVector2D::DistSquared(Oc, P) < FMath::Square(O.Z + BodyR * 0.5f) && FVector2D::DistSquared(Oc, Q) > FVector2D::DistSquared(Oc, P)) continue; // already overlapping it and walking away: let them walk out (walking on into it is still blocked)
		if (PTSegDist(P, Q, Oc) < O.Z + BodyR * 0.9f) return true;
	}
	return false;
}
bool UPTEcosystemSubsystem::FindPath(const FVector2D& S, const FVector2D& G, float BodyR, TArray<FVector2D>& Out) const
{
	// S32: a second, tighter search when the first finds no way: people step between seats round the fire, close racks and stones
	for (int32 Pass = 0; Pass < 2; ++Pass) if (FindPathPass(S, G, BodyR, Out, Pass)) return true;
	return false;
}
bool UPTEcosystemSubsystem::FindPathPass(const FVector2D& S, const FVector2D& G, float BodyR, TArray<FVector2D>& Out, int32 Pass) const
{
	Out.Reset();
	FBox2D B(ForceInit); B += S; B += G; B = B.ExpandBy(1500.f);
	float Cell = 50.f; const float Ext = FMath::Max(B.GetSize().X, B.GetSize().Y);
	if (Ext / Cell > 320.f) Cell = Ext / 320.f;
	const int32 NX = FMath::CeilToInt(B.GetSize().X / Cell) + 1, NY = FMath::CeilToInt(B.GetSize().Y / Cell) + 1;
	TArray<uint8> Blk; Blk.SetNumZeroed(NX * NY);
	auto ToC = [&](const FVector2D& P) { return FIntPoint(FMath::Clamp(FMath::FloorToInt((P.X - B.Min.X) / Cell), 0, NX - 1), FMath::Clamp(FMath::FloorToInt((P.Y - B.Min.Y) / Cell), 0, NY - 1)); };
	auto ToW = [&](int32 x, int32 y) { return FVector2D(B.Min.X + (x + 0.5f) * Cell, B.Min.Y + (y + 0.5f) * Cell); };
	TSet<int32> Seen;
	const FIntPoint C0 = PTCell(B.Min.X, B.Min.Y), C1 = PTCell(B.Max.X, B.Max.Y);
	for (int32 cy = C0.Y; cy <= C1.Y; ++cy) for (int32 cx = C0.X; cx <= C1.X; ++cx) if (const TArray<int32>* L = ObsGrid.Find(FIntPoint(cx, cy))) for (int32 i : *L)
	{
		if (Seen.Contains(i)) continue; Seen.Add(i);
		const FVector& O = Obs[i]; const FVector2D Oc(O.X, O.Y);
		if (FVector2D::DistSquared(Oc, G) < FMath::Square(O.Z + 60.f)) continue;
		const float R = Pass ? O.Z * 0.8f + BodyR * 0.35f : O.Z + BodyR + 8.f; const FIntPoint A0 = ToC(Oc - FVector2D(R)), A1 = ToC(Oc + FVector2D(R));
		for (int32 y = A0.Y; y <= A1.Y; ++y) for (int32 x = A0.X; x <= A1.X; ++x) if (FVector2D::DistSquared(ToW(x, y), Oc) < R * R) Blk[y * NX + x] = 1;
	}
	const FIntPoint SC = ToC(S), GC = ToC(G);
	// standing inside an inflated circle: clear a small patch round the start so the search can leave it
	const int32 SR = Pass ? 2 : 1; for (int32 y = SC.Y - SR; y <= SC.Y + SR; ++y) for (int32 x = SC.X - SR; x <= SC.X + SR; ++x) if (x >= 0 && y >= 0 && x < NX && y < NY) Blk[y * NX + x] = 0;
	Blk[GC.Y * NX + GC.X] = 0;
	const int32 N = NX * NY; TArray<float> Gc; Gc.Init(1e30f, N); TArray<int32> Par; Par.Init(-1, N); TArray<uint8> Closed; Closed.SetNumZeroed(N);
	struct FN { int32 I; float F; }; TArray<FN> Open; auto Pred = [](const FN& a, const FN& b) { return a.F < b.F; };
	auto H = [&](int32 x, int32 y) { const float dx = FMath::Abs(x - GC.X), dy = FMath::Abs(y - GC.Y); return (dx + dy) + (1.4142f - 2.f) * FMath::Min(dx, dy); };
	const int32 SI = SC.Y * NX + SC.X, GI = GC.Y * NX + GC.X;
	Gc[SI] = 0.f; Open.HeapPush({ SI, H(SC.X, SC.Y) }, Pred);
	int32 Exp = 0; bool bFound = false;
	while (Open.Num() && Exp < 90000)
	{
		FN Cur; Open.HeapPop(Cur, Pred, EAllowShrinking::No); if (Closed[Cur.I]) continue; Closed[Cur.I] = 1; ++Exp;
		if (Cur.I == GI) { bFound = true; break; }
		const int32 cx = Cur.I % NX, cy = Cur.I / NX;
		for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx)
		{
			if (!dx && !dy) continue; const int32 x = cx + dx, y = cy + dy; if (x < 0 || y < 0 || x >= NX || y >= NY) continue;
			const int32 I = y * NX + x; if (Blk[I] || Closed[I]) continue;
			if (dx && dy && (Blk[cy * NX + x] || Blk[y * NX + cx])) continue; // no squeezing diagonally past a corner
			const float Ng = Gc[Cur.I] + ((dx && dy) ? 1.4142f : 1.f);
			if (Ng < Gc[I]) { Gc[I] = Ng; Par[I] = Cur.I; Open.HeapPush({ I, Ng + H(x, y) }, Pred); }
		}
	}
	if (!bFound) return false;
	TArray<FVector2D> Raw; for (int32 I = GI; I != -1 && I != SI; I = Par[I]) Raw.Add(ToW(I % NX, I / NX)); Algo::Reverse(Raw);
	if (Raw.Num()) Raw.Last() = G; else Raw.Add(G);
	// string-pull: from each corner go to the farthest point still in a clear straight line
	FVector2D From = S; int32 k = 0;
	while (k < Raw.Num())
	{
		int32 Far = k; for (int32 j = Raw.Num() - 1; j > k; --j) if (!LineBlocked(From, Raw[j], BodyR * 0.8f, G)) { Far = j; break; }
		Out.Add(Raw[Far]); From = Raw[Far]; k = Far + 1;
	}
	return true;
}
bool UPTEcosystemSubsystem::PathDir(int32 Ix, const FPTAgent& A, float BodyR, FVector& Dir)
{
	const FVector2D P(A.Pos), T(A.Target); const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (FVector2D::DistSquared(P, T) > FMath::Square(15000.f)) return false; // long trips over open country: steering is enough
	FPTPath* Pa = Paths.Find(Ix);
	const bool bSame = Pa && FVector2D::DistSquared(FVector2D(Pa->Tgt), T) < 80.f * 80.f;
	if (!bSame || (!Pa->Pts.Num() && Now - Pa->T > 1.0))
	{
		if (GFrameCounter != PathFrame) { PathFrame = GFrameCounter; PathBudget = 10; }
		if (!LineBlocked(P, T, BodyR, T)) { FPTPath& N = Paths.FindOrAdd(Ix); N.Tgt = A.Target; N.Pts.Reset(); N.Idx = 0; N.T = Now; return false; }
		if (PathBudget <= 0) return false; --PathBudget;
		FPTPath& N = Paths.FindOrAdd(Ix); N.Tgt = A.Target; N.Idx = 0; N.T = Now;
		if (!FindPath(P, T, BodyR, N.Pts)) { N.Pts.Reset(); ++GPTPathFail; return false; }
		++GPTPathPlans; Pa = &N;
	}
	if (!Pa || !Pa->Pts.Num()) return false;
	while (Pa->Idx < Pa->Pts.Num() - 1 && (FVector2D::DistSquared(P, Pa->Pts[Pa->Idx]) < 70.f * 70.f || !LineBlocked(P, Pa->Pts[Pa->Idx + 1], BodyR * 0.8f, T))) Pa->Idx++;
	if (Pa->Idx >= Pa->Pts.Num()) return false;
	FVector2D D = Pa->Pts[Pa->Idx] - P; if (!D.Normalize()) return false;
	Dir = FVector(D.X, D.Y, 0.f); return true;
}
int32 GPTPathPlans = 0, GPTPathFail = 0;
static FAutoConsoleCommand GPTPathStat(TEXT("pt.path.stat"), TEXT("log route plans and failures since last call"), FConsoleCommandDelegate::CreateLambda([]() { UE_LOG(LogTemp, Display, TEXT("[PTPath] plans %d, no route %d"), GPTPathPlans, GPTPathFail); GPTPathPlans = GPTPathFail = 0; }));
// 16 Dec: a work spot that falls inside a rack, hut wall, fence or tree can never be reached, so the worker walks on the spot
// or works from the wrong place: push the spot out of every obstacle it is in (a few rounds for spots between two of them).
FVector UPTEcosystemSubsystem::FreeSpot(const FVector& P, float R) const
{
	FVector Q = P;
	for (int32 It = 0; It < 4; ++It)
	{
		bool bMoved = false;
		const TArray<int32>* L = ObsGrid.Find(PTCell(Q.X, Q.Y)); if (!L) break;
		for (int32 i : *L)
		{
			const FVector& O = Obs[i]; FVector2D D(Q.X - O.X, Q.Y - O.Y); const float Dd = D.Size(), Need = O.Z + R;
			if (Dd >= Need || O.Z > 400.f) continue; // big circles are huts: their doors are meant to be walked into
			const FVector2D N = Dd > 1.f ? D / Dd : FVector2D(1.f, 0.f); Q.X = O.X + N.X * Need; Q.Y = O.Y + N.Y * Need; bMoved = true;
		}
		if (!bMoved) break;
	}
	return Q;
}
