#include "PTPerson.h"
// Gideon 16 Dec: "where is the other buildings the religiouns the rutials" - the buildings the menu was missing.
// Each one is put together from real scanned / modelled meshes already in the game (bark logs, PolyHaven rocks and boulders,
// hides, bones, grass sheaves, sitting logs, tool layouts, skull stakes), laid out per building type. While a site is being
// built the parts appear one by one in build order (posts first, then beams, then covers), so the building takes shape.
#include "PTEcosystemSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

TMap<int32, int32> GPTPendingWed; // alliance brides on their way: bride -> groom
enum EPTPart : uint8 { PP_Log, PP_Menhir, PP_Stone, PP_Hide, PP_Bone, PP_Sheaf, PP_Spears, PP_Basket, PP_Tools, PP_Grave, PP_Fire, PP_Skull, PP_SitLog, PP_Boulder, PP_Bag, PP_Antler, PP_Firewood, PP_BloodHide, PP_RedStone };
static const TCHAR* GPTPartPath[PT_PARTS] = {
	TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"),
	TEXT("/Game/PrimalTribes/Environment/PolyHaven/rock_09/rock_09.rock_09"),
	TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"),
	TEXT("/Game/PrimalTribes/S8/SM_PT_HideFlat.SM_PT_HideFlat"),
	TEXT("/Game/PrimalTribes/S8/SM_PT_Bone.SM_PT_Bone"),
	TEXT("/Game/PrimalTribes/S8/SM_PT_GrassSheaf.SM_PT_GrassSheaf"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SpearsLeaning.SM_PTI_SpearsLeaning"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Basket_Tall.SM_PTI_Basket_Tall"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ToolLayout.SM_PTI_ToolLayout"),
	TEXT("/Game/PrimalTribes/S2/SM_PT_Grave.SM_PT_Grave"),
	TEXT("/Game/PrimalTribes/S2/SM_PT_FirePit.SM_PT_FirePit"),
	TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_SitLog.SM_PTI_SitLog"),
	TEXT("/Game/PrimalTribes/Environment/PolyHaven/boulder_01/boulder_01.boulder_01"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_HideBag.SM_PTI_HideBag"),
	TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_AntlerRack.SM_Trophy_AntlerRack"),
	TEXT("/Game/PrimalTribes/Interiors/SM_PTI_Firewood.SM_PTI_Firewood"),
	TEXT("/Game/PrimalTribes/S8/SM_PT_HideFlat.SM_PT_HideFlat"), // blood-soaked hide (red flesh material)
	TEXT("/Game/PrimalTribes/S8/stone_01.stone_01") }; // stones smeared with blood and ochre

static UStaticMesh* PTPartMesh(int32 k)
{
	static UStaticMesh* Cache[PT_PARTS] = {}; static bool bTried[PT_PARTS] = {};
	if (k < 0 || k >= PT_PARTS) return nullptr;
	if (!bTried[k])
	{
		bTried[k] = true; Cache[k] = LoadObject<UStaticMesh>(nullptr, GPTPartPath[k], nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Cache[k]) { FString P(GPTPartPath[k]); int32 D; if (P.FindLastChar(TEXT('.'), D)) { const FString Alt = P + TEXT("1"); const FString Base = P.Left(D); const FString Nm = P.Mid(D + 1) + TEXT("1"); Cache[k] = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s1.%s"), *Base, *Nm), nullptr, LOAD_NoWarn | LOAD_Quiet); (void)Alt; } }
		if (Cache[k]) { UE_LOG(LogTemp, Log, TEXT("[PTBld] part %d %s size %s origin %s"), k, *Cache[k]->GetName(), *(Cache[k]->GetBounds().BoxExtent * 2.f).ToCompactString(), *Cache[k]->GetBounds().Origin.ToCompactString()); }
		else { UE_LOG(LogTemp, Error, TEXT("[PTAudit] building part mesh %d missing: %s"), k, GPTPartPath[k]); }
	}
	return Cache[k];
}
// the picture on the build button and the placement fallback
UStaticMesh* PTRepMesh(int32 Type)
{
	switch (Type)
	{
	case PTB_FirePit: return PTPartMesh(PP_Fire);
	case PTB_Store0 + 0: return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S2/SM_PT_DryRack.SM_PT_DryRack"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	case PTB_Store0 + 1: return PTPartMesh(PP_Firewood);
	case PTB_Store0 + 2: return PTPartMesh(PP_Boulder);
	case PTB_Store0 + 3: return PTPartMesh(PP_Hide);
	case PTB_Store0 + 4: case PTB_FishingCamp: return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/SM_PT_Fish.SM_PT_Fish"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	case PTB_Store0 + 5: return PTPartMesh(PP_Bone);
	case PTB_Store0 + 6: return PTPartMesh(PP_Sheaf);
	case PTB_Store0 + 7: return PTPartMesh(PP_Spears);
	case PTB_RitualGround: return PTPartMesh(PP_Menhir);
	case PTB_Burial: return PTPartMesh(PP_Grave);
	case PTB_Palisade: case PTB_Gate: return PTPartMesh(PP_Log);
	case PTB_Workshop: return PTPartMesh(PP_Tools);
	case PTB_StoryCircle: return PTPartMesh(PP_SitLog);
	case PTB_ArtRock: return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S2/SM_PT_ArtRock.SM_PT_ArtRock"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	case PTB_DarkAltar: return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/SM_Trophy_BearSkull_Stake.SM_Trophy_BearSkull_Stake"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	case PTB_GrainPlot: return PTPartMesh(PP_Sheaf);
	case PTB_LivestockPen: return PTPartMesh(PP_Log);
	case PTB_PotteryKiln: return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ClayPot_Store.SM_PTI_ClayPot_Store"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	case PTB_RockArt: return PTPartMesh(PP_Menhir);
	default: return nullptr;
	}
}

// one piece of a building: mesh, where its foot stands (local cm: X across, Y forward, Z = height of its lowest point above the ground),
// its turn, and the size it should have in cm along the mesh's own X/Y/Z (0 = keep proportions from the other axes; all 0 = as modelled)
struct FPTPart { uint8 M; FVector P; FRotator R; FVector Size; float Solid; };
static void PTPartsOf(int32 Type, uint32 Seed, TArray<FPTPart>& O, int32 Te = 0)
{
	FRandomStream Rs((int32)Seed);
	auto Add = [&O](uint8 M, FVector P, FRotator R, FVector Sz, float Solid = 0.f) { O.Add({ M, P, R, Sz, Solid }); };
	auto Post = [&](float X, float Y, float H, float D, float Solid = 0.f, float Lean = 0.f) { Add(PP_Log, FVector(X, Y, -25.f), FRotator(90.f + Lean, 0.f, Rs.FRandRange(0.f, 360.f)), FVector(H + 25.f, D, D), Solid); }; // a log stood upright, its foot dug in
	auto Beam = [&](float X, float Y, float Z, float Yaw, float L, float D) { Add(PP_Log, FVector(X, Y, Z), FRotator(0.f, Yaw, Rs.FRandRange(0.f, 360.f)), FVector(L, D, D)); };
	auto Ring = [&](uint8 M, float R, int32 N, FVector Sz, float Gap = 0.f) { for (int32 k = 0; k < N; ++k) { const float A = (k + 0.5f) * 2.f * PI / N; if (Gap > 0.f && FMath::Abs(FMath::Sin(A * 0.5f)) < Gap) continue; Add(M, FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, -4.f), FRotator(Rs.FRandRange(-8.f, 8.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-8.f, 8.f)), Sz * Rs.FRandRange(0.8f, 1.2f)); } };
	switch (Type)
	{
	// --- stores: the store's contents (meat strips, logs, stones...) are drawn by StoresTick on top of these bases
	case PTB_Store0 + 0: case PTB_Store0 + 4: // meat / fish: StoresTick draws the rack; a hide laid under it, held down with stones
		Add(PP_Hide, FVector(0, 0, 0), FRotator(0, 0, 0), FVector(220.f, 150.f, 6.f));
		for (int32 c = 0; c < 4; ++c) Add(PP_Stone, FVector((c & 1 ? 1 : -1) * 100.f, (c & 2 ? 1 : -1) * 68.f, -2.f), FRotator(0, Rs.FRandRange(0.f, 360.f), 0), FVector(26.f, 0, 0));
		break;
	case PTB_Store0 + 1: // wood pile: two sleeper logs and four stakes holding the stack
		Beam(-40.f, 0.f, 0.f, 90.f, 170.f, 20.f); Beam(40.f, 0.f, 0.f, 90.f, 170.f, 20.f);
		for (int32 c = 0; c < 4; ++c) Post((c & 1 ? 1 : -1) * 40.f, (c & 2 ? 1 : -1) * 88.f, 135.f, 12.f);
		break;
	case PTB_Store0 + 2: case PTB_Store0 + 5: // stone cairn / bone pile: a ring of boulders keeps the pile together
		Ring(PP_Boulder, 140.f, 11, FVector(42.f, 38.f, 30.f));
		if (Type == PTB_Store0 + 5) Add(PP_Skull, FVector(0.f, -175.f, 0.f), FRotator(0, 180.f, 0), FVector(0, 0, 0), 15.f);
		break;
	case PTB_Store0 + 3: // hide store: a ridge shelter of poles and hides over the hide stacks (they run along X from 0 to 315)
		for (int32 c = 0; c < 4; ++c) Post(c & 1 ? 385.f : -70.f, (c & 2 ? 1 : -1) * 105.f, 95.f, 14.f, 14.f);
		Post(-70.f, 0.f, 215.f, 15.f, 14.f); Post(385.f, 0.f, 215.f, 15.f, 14.f); // ridge tent: low eaves, high ridge
		Beam(157.f, -105.f, 88.f, 0.f, 470.f, 12.f); Beam(157.f, 105.f, 88.f, 0.f, 470.f, 12.f); Beam(157.f, 0.f, 205.f, 0.f, 480.f, 14.f);
		for (int32 q = 0; q < 4; ++q) for (int32 sd = -1; sd <= 1; sd += 2) Add(PP_Hide, FVector(-40.f + q * 112.f + 56.f, sd * 52.f, 92.f), FRotator(0, 0, sd * -47.f), FVector(124.f, 160.f, 6.f));
		break;
	case PTB_Store0 + 6: // grass rick: a tall centre pole, a ring of stones
		Post(0.f, 0.f, 260.f, 15.f, 12.f); Ring(PP_Stone, 165.f, 14, FVector(28.f, 0, 0));
		break;
	case PTB_Store0 + 7: // tool store: a lean-to of hides over the spear rest and the laid-out tools
		Post(-110.f, -110.f, 170.f, 15.f, 14.f); Post(110.f, -110.f, 170.f, 15.f, 14.f); Beam(0.f, -110.f, 168.f, 0.f, 260.f, 13.f);
		for (int32 q = -1; q <= 1; ++q) Add(PP_Hide, FVector(q * 85.f, 40.f, 0.f), FRotator(0, 0, -48.f), FVector(95.f, 300.f, 6.f));
		Add(PP_SitLog, FVector(-60.f, -200.f, 0.f), FRotator(0, 10.f, 0), FVector::ZeroVector);
		break;
	case PTB_RitualGround: // a ring of standing stones round a fire, a skull stake facing the way in
		for (int32 k = 0; k < 9; ++k) { const float A = k * 2.f * PI / 9.f + 0.35f; const float H = Rs.FRandRange(150.f, 215.f); Add(PP_Menhir, FVector(FMath::Cos(A) * 540.f, FMath::Sin(A) * 540.f, -18.f), FRotator(Rs.FRandRange(-4.f, 4.f), FMath::RadiansToDegrees(A) + 90.f + Rs.FRandRange(-12.f, 12.f), Rs.FRandRange(-4.f, 4.f)), FVector(H * 0.42f, H * 0.3f, H), 34.f); }
		Add(PP_Fire, FVector(0, 0, 0), FRotator::ZeroRotator, FVector::ZeroVector);
		Add(PP_Skull, FVector(0.f, -640.f, 0.f), FRotator(0, 180.f, 0), FVector::ZeroVector, 15.f);
		for (int32 k = 0; k < 4; ++k) { const float A = k * PI * 0.5f + 0.8f; Add(PP_SitLog, FVector(FMath::Cos(A) * 300.f, FMath::Sin(A) * 300.f, 0.f), FRotator(0, FMath::RadiansToDegrees(A) + 90.f, 0), FVector::ZeroVector); }
		break;
	case PTB_Burial: // a low border of stones with a way in at the front, a tall marker stone and an antler rack at the back (the graves fill it)
		for (int32 k = 0; k < 44; ++k)
		{
			const float u = k / 44.f * 3200.f; FVector P; // walk the 1000 x 600 rectangle
			if (u < 1000.f) P = FVector(-500.f + u, 300.f, 0); else if (u < 1600.f) P = FVector(500.f, 300.f - (u - 1000.f), 0); else if (u < 2600.f) P = FVector(500.f - (u - 1600.f), -300.f, 0); else P = FVector(-500.f, -300.f + (u - 2600.f), 0);
			if (P.Y < -290.f && FMath::Abs(P.X) < 110.f) continue; // the way in
			Add(PP_Stone, FVector(P.X, P.Y, -3.f), FRotator(Rs.FRandRange(-10.f, 10.f), Rs.FRandRange(0.f, 360.f), 0), FVector(Rs.FRandRange(30.f, 42.f), 0, 0));
		}
		Add(PP_Menhir, FVector(0.f, 360.f, -20.f), FRotator(0, 0, 0), FVector(80.f, 55.f, 240.f), 40.f);
		Add(PP_Antler, FVector(170.f, 380.f, 0.f), FRotator(0, 180.f, 0), FVector::ZeroVector, 20.f);
		Add(PP_Bone, FVector(-150.f, 350.f, 0.f), FRotator(0, 30.f, 0), FVector::ZeroVector);
		// Milestone W: central stone burial cairn & timber funeral pyre stack
		for (int32 c = 0; c < 10; ++c) { const float A = c * (2.f * PI / 10.f); Add(PP_Stone, FVector(FMath::Cos(A) * 86.f, FMath::Sin(A) * 86.f, -2.f), FRotator(Rs.FRandRange(-8.f, 8.f), FMath::RadiansToDegrees(A), 0), FVector(38.f, 32.f, 26.f)); }
		for (int32 c = 0; c < 6; ++c) { const float A = c * (2.f * PI / 6.f) + 0.3f; Add(PP_Stone, FVector(FMath::Cos(A) * 44.f, FMath::Sin(A) * 44.f, 14.f), FRotator(Rs.FRandRange(-10.f, 10.f), FMath::RadiansToDegrees(A), 0), FVector(32.f, 28.f, 22.f)); }
		for (int32 l = 0; l < 6; ++l) { const float Off = -36.f + l * 14.4f; Add(PP_Log, FVector(0.f, Off, 22.f), FRotator(0.f, 0.f, 90.f), FVector(16.f, 16.f, 145.f)); }
		for (int32 l = 0; l < 5; ++l) { const float Off = -30.f + l * 15.f; Add(PP_Log, FVector(Off, 0.f, 36.f), FRotator(90.f, 0.f, 0.f), FVector(15.f, 15.f, 130.f)); }
		Add(PP_Fire, FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, FVector(95.f, 95.f, 0.f));
		break;
	case PTB_FirePit: // Piece-by-piece hearth: 0-40% = 10 hearth stones laid around ring; 40-85% = 8 kindling/firewood logs stacked in center; 85-100% = full hearth + animated M_PT_FireFlip flames
	{
		for (int32 k = 0; k < 10; ++k)
		{
			const float A = k * (2.f * PI / 10.f) + Rs.FRandRange(-0.08f, 0.08f);
			const float Rr = 72.f + Rs.FRandRange(-5.f, 5.f);
			Add(PP_Stone, FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, -4.f), FRotator(Rs.FRandRange(-8.f, 8.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-8.f, 8.f)), FVector(34.f + Rs.FRandRange(-4.f, 6.f), 28.f + Rs.FRandRange(-3.f, 5.f), 22.f + Rs.FRandRange(-3.f, 5.f)), 0.f);
		}
		for (int32 k = 0; k < 8; ++k)
		{
			const float A = k * (2.f * PI / 8.f) + 0.22f;
			const float Rr = 16.f + (k % 2) * 10.f;
			Add(PP_Log, FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, 4.f + (k / 4) * 10.f), FRotator(22.f + (k % 3) * 8.f, FMath::RadiansToDegrees(A) + 90.f, 0.f), FVector(16.f, 16.f, 78.f), 0.f);
		}
		break;
	}
	case PTB_Palisade: // Sharpened timber stake fence wall with braced horizontal crossbeams, lashed corner posts & defensive fire brazier/spikes
		for (int32 k = 0; k < 15; ++k) Post(-210.f + k * 30.f, Rs.FRandRange(-3.f, 3.f), Rs.FRandRange(255.f, 305.f), Rs.FRandRange(24.f, 30.f), k % 2 == 0 ? 20.f : 0.f, Rs.FRandRange(-2.f, 2.f));
		Post(-226.f, 6.f, 325.f, 38.f, 24.f, 0.f); Post(226.f, 6.f, 325.f, 38.f, 24.f, 0.f);
		Beam(0.f, 24.f, 68.f, 0.f, 465.f, 18.f); Beam(0.f, 24.f, 196.f, 0.f, 465.f, 18.f);
		Post(-150.f, 65.f, 215.f, 18.f, 0.f, -28.f); Post(150.f, 65.f, 215.f, 18.f, 0.f, -28.f);
		Add(PP_Spears, FVector(-140.f, -42.f, 0.f), FRotator(14.f, 180.f, 0.f), FVector(65.f, 65.f, 200.f));
		Add(PP_Spears, FVector(140.f, -42.f, 0.f), FRotator(14.f, 180.f, 0.f), FVector(65.f, 65.f, 200.f));
		Add(PP_Fire, FVector(0.f, 78.f, 0.f), FRotator::ZeroRotator, FVector(95.f, 95.f, 0.f));
		break;
	case PTB_Gate: // two heavy gate posts with a lintel and a bear skull over the way through, short stake runs either side
		Post(-150.f, 0.f, 340.f, 40.f, 26.f); Post(150.f, 0.f, 340.f, 40.f, 26.f);
		Beam(0.f, 0.f, 300.f, 0.f, 390.f, 30.f);
		Add(PP_Skull, FVector(0.f, -6.f, 330.f), FRotator(0, 180.f, 0), FVector::ZeroVector);
		for (int32 k = 0; k < 2; ++k) for (int32 sd = -1; sd <= 1; sd += 2) Post(sd * (180.f + k * 30.f), 0.f, Rs.FRandRange(250.f, 290.f), 27.f, 20.f);
		break;
	case PTB_Workshop: // an open lean-to: posts and beams, a hide roof, a stone anvil, tool layout, seat, basket, firewood
		Post(-200.f, -150.f, 225.f, 18.f, 15.f); Post(200.f, -150.f, 225.f, 18.f, 15.f); Post(-200.f, 150.f, 145.f, 16.f, 15.f); Post(200.f, 150.f, 145.f, 16.f, 15.f);
		Beam(0.f, -150.f, 210.f, 0.f, 450.f, 15.f); Beam(0.f, 150.f, 132.f, 0.f, 450.f, 15.f);
		for (int32 q = -1; q <= 1; ++q) Add(PP_Hide, FVector(q * 140.f, 0.f, 152.f), FRotator(0, 0, -15.f), FVector(150.f, 340.f, 6.f));
		Add(PP_Tools, FVector(10.f, -30.f, 0.f), FRotator(0, 0, 0), FVector::ZeroVector);
		Add(PP_Boulder, FVector(-120.f, 60.f, -8.f), FRotator(0, 25.f, 0), FVector(70.f, 60.f, 48.f), 32.f);
		Add(PP_SitLog, FVector(110.f, -95.f, 0.f), FRotator(0, 80.f, 0), FVector::ZeroVector);
		Add(PP_Basket, FVector(170.f, 95.f, 0.f), FRotator(0, 0, 0), FVector::ZeroVector);
		Add(PP_Firewood, FVector(-175.f, -60.f, 0.f), FRotator(0, 90.f, 0), FVector::ZeroVector);
		Add(PP_Bag, FVector(60.f, 110.f, 0.f), FRotator(0, 40.f, 0), FVector::ZeroVector);
		Add(PP_Spears, FVector(205.f, 120.f, 0.f), FRotator(0, 180.f, 0), FVector::ZeroVector);
		break;
	case PTB_StoryCircle: // a fire in a ring of sitting logs, an elder's stone seat
		Add(PP_Fire, FVector(0, 0, 0), FRotator::ZeroRotator, FVector::ZeroVector);
		for (int32 k = 0; k < 7; ++k) { const float A = k * 2.f * PI / 8.f + 0.2f; Add(PP_SitLog, FVector(FMath::Cos(A) * 310.f, FMath::Sin(A) * 310.f, 0.f), FRotator(0, FMath::RadiansToDegrees(A) + 90.f + Rs.FRandRange(-8.f, 8.f), 0), FVector::ZeroVector); }
		Add(PP_Boulder, FVector(FMath::Cos(-0.6f) * 320.f, FMath::Sin(-0.6f) * 320.f, -6.f), FRotator(0, 0, 0), FVector(70.f, 60.f, 42.f));
		Add(PP_Firewood, FVector(0.f, 420.f, 0.f), FRotator(0, 0, 0), FVector::ZeroVector);
		break;
	case PTB_DarkAltar: // 16 Dec (Gideon: "do the dark ones justice... make them epic with altars"): the altar of a dark faith, each in its own style
	{
		// the altar stone, a blood-soaked hide over it, blood-smeared stones and bones at its foot, the fire before it
		Add(PP_Boulder, FVector(0.f, 0.f, -12.f), FRotator(0, 0, 0), FVector(270.f, 150.f, 100.f), 115.f);
		Add(PP_BloodHide, FVector(0.f, 0.f, 82.f), FRotator(0, Rs.FRandRange(-6.f, 6.f), 0), FVector(200.f, 120.f, 6.f));
		Add(PP_BloodHide, FVector(-40.f, -60.f, 0.f), FRotator(0, 25.f, 0), FVector(170.f, 120.f, 6.f));
		for (int32 k = 0; k < 9; ++k) { const float A = PI + k * PI / 8.f; Add(PP_RedStone, FVector(FMath::Cos(A) * 190.f, FMath::Sin(A) * 130.f, -3.f), FRotator(Rs.FRandRange(-10.f, 10.f), Rs.FRandRange(0.f, 360.f), 0), FVector(Rs.FRandRange(22.f, 32.f), 0, 0)); }
		for (int32 k = 0; k < 14; ++k) Add(PP_Bone, FVector(Rs.FRandRange(-180.f, 180.f), Rs.FRandRange(-170.f, -90.f), 0.f), FRotator(Rs.FRandRange(-20.f, 20.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-20.f, 20.f)), FVector(Rs.FRandRange(40.f, 75.f), 0, 0));
		Add(PP_Fire, FVector(0.f, -330.f, 0.f), FRotator::ZeroRotator, FVector::ZeroVector);
		for (int32 sd = -1; sd <= 1; sd += 2) Add(PP_Fire, FVector(sd * 175.f, 130.f, 0.f), FRotator::ZeroRotator, FVector(70.f, 70.f, 0.f)); // two fire bowls flanking the altar
		{ // the captives' cage beside the altar: a pen of stakes lashed at the top, a hide thrown over one corner
			const float CX = -470.f, CY = -170.f, Hs = 95.f;
			for (int32 k = 0; k < 7; ++k) { const float o = -Hs + k * (2.f * Hs / 6.f); Post(CX + o, CY - Hs, 185.f, 11.f, 0.f, Rs.FRandRange(-2.f, 2.f)); Post(CX + o, CY + Hs, 185.f, 11.f, 0.f, Rs.FRandRange(-2.f, 2.f)); if (k > 0 && k < 6) { Post(CX - Hs, CY + o, 185.f, 11.f, 0.f, Rs.FRandRange(-2.f, 2.f)); Post(CX + Hs, CY + o, 185.f, 11.f, 0.f, Rs.FRandRange(-2.f, 2.f)); } }
			for (int32 sd = -1; sd <= 1; sd += 2) { Beam(CX, CY + sd * Hs, 175.f, 0.f, 2.f * Hs + 20.f, 10.f); Beam(CX + sd * Hs, CY, 175.f, 90.f, 2.f * Hs + 20.f, 10.f); }
			Add(PP_Hide, FVector(CX + 40.f, CY + 40.f, 180.f), FRotator(0, 20.f, 0), FVector(130.f, 110.f, 6.f));
		}
		// two tall standing stones behind the altar with a skull stake between them
		Add(PP_Menhir, FVector(-230.f, 190.f, -25.f), FRotator(0, 8.f, 3.f), FVector(95.f, 65.f, 360.f), 45.f); Add(PP_Menhir, FVector(230.f, 190.f, -25.f), FRotator(0, -8.f, -3.f), FVector(95.f, 65.f, 340.f), 45.f);
		Add(PP_Skull, FVector(0.f, 210.f, 0.f), FRotator(0, 180.f, 0), FVector(0.f, 0.f, 240.f), 15.f);
		// a ring of skull stakes round the whole place, open toward the fire
		for (int32 k = 0; k < 12; ++k) { const float A = -PI * 0.5f + 0.45f + k * (2.f * PI - 0.9f) / 11.f; Add(PP_Skull, FVector(FMath::Cos(A) * 620.f, FMath::Sin(A) * 620.f, 0.f), FRotator(0, FMath::RadiansToDegrees(A) + 90.f, 0), FVector(0.f, 0.f, Rs.FRandRange(150.f, 200.f)), 14.f); }
		switch (FMath::Clamp(Te, 0, 3))
		{
		case 0: // Cult of the Hungry Cave (Neanderthal): a cave mouth of huge boulders closing round the altar, bear skulls before it
			for (int32 k = 0; k < 7; ++k) { const float A = FMath::DegreesToRadians(15.f + k * 25.f); Add(PP_Boulder, FVector(FMath::Cos(A) * 470.f, FMath::Sin(A) * 400.f + 90.f, -30.f), FRotator(Rs.FRandRange(-8.f, 8.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-8.f, 8.f)), FVector(Rs.FRandRange(170.f, 220.f), Rs.FRandRange(150.f, 190.f), Rs.FRandRange(190.f, 250.f)), 95.f); }
			Add(PP_Boulder, FVector(0.f, 420.f, 170.f), FRotator(0, 90.f, 0), FVector(420.f, 170.f, 120.f)); // the lintel of the cave mouth
			for (int32 sd = -1; sd <= 1; sd += 2) Add(PP_Skull, FVector(sd * 160.f, -240.f, 0.f), FRotator(0, 180.f, 0), FVector::ZeroVector, 14.f);
			break;
		case 1: // Red Horn Brotherhood (Sapiens): horn racks in a half-ring behind the altar, a ring of blood-red stones
			for (int32 k = 0; k < 5; ++k) { const float A = FMath::DegreesToRadians(25.f + k * 32.5f); Add(PP_Antler, FVector(FMath::Cos(A) * 400.f, FMath::Sin(A) * 400.f, 0.f), FRotator(0, FMath::RadiansToDegrees(A) + 90.f, 0), FVector(0.f, 0.f, 260.f), 24.f); }
			for (int32 k = 0; k < 26; ++k) { const float A = k * 2.f * PI / 26.f; Add(PP_Stone, FVector(FMath::Cos(A) * 520.f, FMath::Sin(A) * 520.f, -4.f), FRotator(0, Rs.FRandRange(0.f, 360.f), 0), FVector(Rs.FRandRange(45.f, 60.f), 0, 0)); } // a ring of plain stones
			break;
		case 2: // Pale Leopard Cult (Denisovan): a walk of mammoth-rib arches leading to the altar, bone heaps either side
			for (int32 q = 0; q < 4; ++q) for (int32 sd = -1; sd <= 1; sd += 2) Add(q % 2 ? PP_Antler : PP_Skull, FVector(sd * 170.f, -480.f - q * 170.f, 0.f), FRotator(0, sd > 0 ? 270.f : 90.f, 0.f), FVector(0.f, 0.f, q % 2 ? 210.f : 190.f), 15.f); // an avenue of skulls and horns leading to the altar
			for (int32 sd = -1; sd <= 1; sd += 2) for (int32 k = 0; k < 16; ++k) Add(PP_Bone, FVector(sd * (300.f + Rs.FRandRange(-40.f, 40.f)), Rs.FRandRange(-60.f, 120.f), Rs.FRandRange(0.f, 30.f)), FRotator(Rs.FRandRange(-40.f, 40.f), Rs.FRandRange(0.f, 360.f), Rs.FRandRange(-40.f, 40.f)), FVector(Rs.FRandRange(35.f, 60.f), 0, 0));
			break;
		default: // The Swallowing Mouth (Floresiensis): a jaw of standing stones leaning in over the altar like teeth
			for (int32 k = 0; k < 14; ++k) { const float A = -PI * 0.5f + 0.5f + k * (2.f * PI - 1.f) / 13.f; const float H = Rs.FRandRange(230.f, 320.f); Add(PP_Menhir, FVector(FMath::Cos(A) * 430.f, FMath::Sin(A) * 430.f, -25.f), FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, -18.f), FVector(H * 0.32f, H * 0.24f, H), 32.f); }
			break;
		}
		break;
	}
	case PTB_ArtRock: // the painted rock itself is drawn with the tribe's art (ArtISM); round it lie the paint stones and an ochre bag
		Add(PP_Bag, FVector(120.f, -140.f, 0.f), FRotator(0, 20.f, 0), FVector::ZeroVector); Add(PP_Stone, FVector(70.f, -170.f, -2.f), FRotator(0, 0, 0), FVector(22.f, 0, 0)); Add(PP_Stone, FVector(-60.f, -160.f, -2.f), FRotator(0, 70.f, 0), FVector(18.f, 0, 0));
		break;
	case PTB_WolfKennel: // Timber kennel enclosure, hide roof shelter, bone scraps & dog hearth fire
	{
		for (int32 k = 0; k < 5; ++k) { const float x = -140.f + k * 70.f; Post(x, 120.f, 150.f, 12.f, 0.f, 0.f); Post(x, -120.f, 120.f, 11.f, 0.f, 0.f); }
		Post(-140.f, 0.f, 140.f, 12.f, 0.f, 0.f); Post(140.f, 0.f, 140.f, 12.f, 0.f, 0.f);
		Beam(0.f, 120.f, 145.f, 0.f, 300.f, 11.f); Beam(0.f, -120.f, 115.f, 0.f, 300.f, 10.f);
		Add(PP_Hide, FVector(0.f, 10.f, 138.f), FRotator(8.f, 0.f, 0.f), FVector(280.f, 220.f, 8.f));
		Add(PP_Fire, FVector(0.f, -210.f, 0.f), FRotator::ZeroRotator, FVector(80.f, 80.f, 0.f));
		for (int32 k = 0; k < 6; ++k) Add(PP_Bone, FVector(Rs.FRandRange(-90.f, 90.f), Rs.FRandRange(-80.f, 60.f), 0.f), FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), FVector(48.f, 0.f, 0.f));
		Add(PP_Firewood, FVector(190.f, -90.f, 0.f), FRotator(0.f, 35.f, 0.f), FVector::ZeroVector);
		break;
	}
	case PTB_CaptiveStockade: // Guarded timber stockade pen with crossbeams, leaning spears & watch fire
	{
		const float Hs = 165.f;
		for (int32 k = 0; k < 8; ++k) { const float o = -Hs + k * (2.f * Hs / 7.f); Post(o, -Hs, 220.f, 14.f, 0.f, 0.f); Post(o, Hs, 220.f, 14.f, 0.f, 0.f); if (k > 0 && k < 7) { Post(-Hs, o, 220.f, 14.f, 0.f, 0.f); Post(Hs, o, 220.f, 14.f, 0.f, 0.f); } }
		for (int32 sd = -1; sd <= 1; sd += 2) { Beam(0.f, sd * Hs, 195.f, 0.f, 2.f * Hs + 30.f, 12.f); Beam(sd * Hs, 0.f, 195.f, 90.f, 2.f * Hs + 30.f, 12.f); }
		Add(PP_Hide, FVector(-60.f, 60.f, 210.f), FRotator(0.f, 10.f, 0.f), FVector(180.f, 160.f, 8.f));
		Add(PP_Spears, FVector(Hs + 45.f, -Hs + 30.f, 0.f), FRotator(0.f, 20.f, 0.f), FVector::ZeroVector);
		Add(PP_Fire, FVector(0.f, -Hs - 110.f, 0.f), FRotator::ZeroRotator, FVector(90.f, 90.f, 0.f));
		break;
	}
	case PTB_RootCellar: // Stone-mounded cold storage cellar with boulder berm, timber lintel & grain baskets
	{
		for (int32 k = 0; k < 6; ++k) { const float A = FMath::DegreesToRadians(15.f + k * 30.f); Add(PP_Boulder, FVector(FMath::Cos(A) * 185.f, FMath::Sin(A) * 165.f, -15.f), FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), FVector(135.f, 120.f, 145.f), 75.f); }
		Post(-95.f, -110.f, 165.f, 16.f, 0.f, 0.f); Post(95.f, -110.f, 165.f, 16.f, 0.f, 0.f);
		Beam(0.f, -110.f, 160.f, 0.f, 230.f, 18.f);
		Add(PP_Hide, FVector(0.f, 10.f, 155.f), FRotator(-10.f, 0.f, 0.f), FVector(240.f, 220.f, 10.f));
		Add(PP_Basket, FVector(-65.f, -165.f, 0.f), FRotator(0.f, 15.f, 0.f), FVector::ZeroVector);
		Add(PP_Basket, FVector(70.f, -160.f, 0.f), FRotator(0.f, -20.f, 0.f), FVector::ZeroVector);
		Add(PP_Bag, FVector(0.f, -180.f, 0.f), FRotator(0.f, 40.f, 0.f), FVector::ZeroVector);
		break;
	}
	case PTB_Tannery: // Hide tanning racks, stone tool workbench, tool layouts & antler rack
	{
		Post(-140.f, 80.f, 185.f, 12.f, 0.f, 0.f); Post(140.f, 80.f, 185.f, 12.f, 0.f, 0.f);
		Beam(0.f, 80.f, 175.f, 0.f, 300.f, 11.f);
		Add(PP_Hide, FVector(-55.f, 80.f, 95.f), FRotator(85.f, 0.f, 0.f), FVector(120.f, 130.f, 6.f));
		Add(PP_Hide, FVector(65.f, 80.f, 95.f), FRotator(85.f, 0.f, 0.f), FVector(120.f, 130.f, 6.f));
		Add(PP_Boulder, FVector(-10.f, -70.f, -8.f), FRotator(0.f, 15.f, 0.f), FVector(160.f, 95.f, 68.f), 65.f);
		Add(PP_Tools, FVector(-10.f, -70.f, 66.f), FRotator(0.f, 10.f, 0.f), FVector::ZeroVector);
		Add(PP_Antler, FVector(165.f, -50.f, 0.f), FRotator(0.f, -35.f, 0.f), FVector(0.f, 0.f, 180.f), 20.f);
		Add(PP_SitLog, FVector(-10.f, -155.f, 0.f), FRotator(0.f, 0.f, 0.f), FVector::ZeroVector);
		break;
	}
	case PTB_Megalith: // Monumental ring of 6 standing menhir stones around a sacred altar & fire
	{
		for (int32 k = 0; k < 6; ++k)
		{
			const float A = k * 2.f * PI / 6.f;
			const float H = 310.f + (k % 2) * 55.f;
			Add(PP_Menhir, FVector(FMath::Cos(A) * 280.f, FMath::Sin(A) * 280.f, -20.f), FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, 0.f), FVector(95.f, 68.f, H), 48.f);
		}
		Add(PP_Boulder, FVector(0.f, 0.f, -10.f), FRotator(0.f, 0.f, 0.f), FVector(165.f, 125.f, 80.f), 75.f);
		Add(PP_Fire, FVector(0.f, -165.f, 0.f), FRotator::ZeroRotator, FVector(100.f, 100.f, 0.f));
		Add(PP_Antler, FVector(0.f, 165.f, 0.f), FRotator(0.f, 180.f, 0.f), FVector(0.f, 0.f, 210.f), 20.f);
		break;
	}
	case PTB_Watchtower: // Tall 4-leg timber lookout tower with elevated deck, canopy & leaning spears
	{
		const float S = 105.f;
		Post(-S, -S, 380.f, 16.f, 0.f, 0.f); Post(S, -S, 380.f, 16.f, 0.f, 0.f);
		Post(-S, S, 380.f, 16.f, 0.f, 0.f); Post(S, S, 380.f, 16.f, 0.f, 0.f);
		for (int32 sd = -1; sd <= 1; sd += 2)
		{
			Beam(0.f, sd * S, 240.f, 0.f, 2.f * S + 30.f, 14.f);
			Beam(sd * S, 0.f, 240.f, 90.f, 2.f * S + 30.f, 14.f);
			Beam(0.f, sd * S, 365.f, 0.f, 2.f * S + 30.f, 12.f);
			Beam(sd * S, 0.f, 365.f, 90.f, 2.f * S + 30.f, 12.f);
		}
		for (int32 k = -2; k <= 2; ++k) Beam(0.f, k * 42.f, 248.f, 0.f, 2.f * S + 20.f, 12.f);
		Add(PP_Hide, FVector(0.f, 0.f, 375.f), FRotator(0.f, 0.f, 0.f), FVector(240.f, 240.f, 10.f));
		Add(PP_Spears, FVector(S + 38.f, -S, 0.f), FRotator(0.f, 15.f, 0.f), FVector::ZeroVector);
		break;
	}
	case PTB_GrainPlot: // Tilled soil plot framed by wooden stakes with seasonal grain/grass rows
	{
		for (int32 k = 0; k < 6; ++k) { const float x = -200.f + k * 80.f; Post(x, -165.f, 72.f, 11.f); Post(x, 165.f, 72.f, 11.f); }
		for (int32 k = 1; k < 4; ++k) { const float y = -165.f + k * 82.f; Post(-200.f, y, 72.f, 11.f); Post(200.f, y, 72.f, 11.f); }
		Beam(0.f, -165.f, 48.f, 0.f, 415.f, 9.f); Beam(0.f, 165.f, 48.f, 0.f, 415.f, 9.f);
		Beam(-200.f, 0.f, 48.f, 90.f, 340.f, 9.f); Beam(200.f, 0.f, 48.f, 90.f, 340.f, 9.f);
		for (int32 r = -1; r <= 1; ++r) for (int32 c = -2; c <= 2; ++c) Add(PP_Sheaf, FVector(c * 72.f, r * 92.f, 4.f), FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), FVector(62.f, 62.f, 78.f));
		Add(PP_Basket, FVector(230.f, -120.f, 0.f), FRotator(0.f, 20.f, 0.f), FVector(60.f, 60.f, 88.f));
		Add(PP_Tools, FVector(235.f, -45.f, 0.f), FRotator(0.f, 90.f, 0.f), FVector(95.f, 70.f, 24.f));
	}
	break;
	case PTB_LivestockPen: // Fenced timber corral with water trough, hay mound & domesticated herd
	{
		for (int32 k = 0; k < 7; ++k) { const float x = -255.f + k * 85.f; Post(x, 200.f, 138.f, 16.f, 14.f); if (k != 3) Post(x, -200.f, 138.f, 16.f, 14.f); }
		for (int32 k = 1; k < 5; ++k) { const float y = -200.f + k * 80.f; Post(-255.f, y, 138.f, 16.f, 14.f); Post(255.f, y, 138.f, 16.f, 14.f); }
		Beam(0.f, 200.f, 55.f, 0.f, 520.f, 12.f); Beam(0.f, 200.f, 112.f, 0.f, 520.f, 12.f);
		Beam(-145.f, -200.f, 55.f, 0.f, 220.f, 12.f); Beam(145.f, -200.f, 55.f, 0.f, 220.f, 12.f);
		Beam(-145.f, -200.f, 112.f, 0.f, 220.f, 12.f); Beam(145.f, -200.f, 112.f, 0.f, 220.f, 12.f);
		Beam(-255.f, 0.f, 55.f, 90.f, 410.f, 12.f); Beam(-255.f, 0.f, 112.f, 90.f, 410.f, 12.f);
		Beam(255.f, 0.f, 55.f, 90.f, 410.f, 12.f); Beam(255.f, 0.f, 112.f, 90.f, 410.f, 12.f);
		Add(PP_Sheaf, FVector(-175.f, 125.f, 0.f), FRotator(0.f, 15.f, 0.f), FVector(120.f, 110.f, 92.f));
		Add(PP_Sheaf, FVector(-115.f, 140.f, 0.f), FRotator(0.f, 80.f, 0.f), FVector(105.f, 95.f, 82.f));
		Add(PP_SitLog, FVector(155.f, 130.f, 0.f), FRotator(0.f, 12.f, 0.f), FVector(140.f, 52.f, 44.f));
		Add(PP_Basket, FVector(190.f, -135.f, 0.f), FRotator(0.f, 40.f, 0.f), FVector(62.f, 62.f, 88.f));
	}
	break;
	case PTB_PotteryKiln: // Stone-and-clay domed hearth kiln with firewood, work stones & baskets
	{
		Ring(PP_Boulder, 108.f, 8, FVector(68.f, 68.f, 62.f), 0.30f);
		Add(PP_Fire, FVector(0.f, -15.f, 0.f), FRotator::ZeroRotator, FVector(125.f, 125.f, 48.f));
		Add(PP_Firewood, FVector(-148.f, -75.f, 0.f), FRotator(0.f, 25.f, 0.f), FVector(115.f, 75.f, 62.f));
		Add(PP_Basket, FVector(155.f, -65.f, 0.f), FRotator(0.f, -15.f, 0.f), FVector(65.f, 65.f, 92.f));
		Add(PP_SitLog, FVector(140.f, 85.f, 0.f), FRotator(0.f, 45.f, 0.f), FVector(120.f, 46.f, 42.f));
	}
	break;
	case PTB_RockArt: // Standing megalith sanctuary base, ochre pigment bags & twin torch posts
	{
		Ring(PP_Stone, 155.f, 8, FVector(48.f, 44.f, 34.f), 0.32f);
		Post(-165.f, -95.f, 165.f, 16.f, 10.f); Post(165.f, -95.f, 165.f, 16.f, 10.f);
		Add(PP_Bag, FVector(-110.f, -135.f, 0.f), FRotator(0.f, 22.f, 0.f), FVector(76.f, 68.f, 68.f));
		Add(PP_Bone, FVector(105.f, -140.f, 0.f), FRotator(0.f, -30.f, 0.f), FVector(58.f, 36.f, 24.f));
	}
	break;
	case PTB_FishingCamp: // Timber pier pilings & deck, hide canopy, drying rack, fishing spears & fish baskets
	{
		// Pier pilings (front & rear rows)
		for (int32 k = -1; k <= 1; ++k)
		{
			Post(k * 105.f, -120.f, 190.f, 14.f, 0.f, 0.f);
			Post(k * 105.f,  120.f, 175.f, 14.f, 0.f, 0.f);
		}
		// Planked log pier deck
		for (int32 k = -3; k <= 3; ++k) Beam(0.f, k * 36.f, 74.f, 0.f, 260.f, 13.f);
		// Side rails
		Beam(-110.f, 0.f, 78.f, 90.f, 250.f, 12.f);
		Beam( 110.f, 0.f, 78.f, 90.f, 250.f, 12.f);
		// Canopy ridge & hide roof over shore end
		Beam(0.f, -110.f, 185.f, 0.f, 240.f, 11.f);
		Beam(0.f,   10.f, 170.f, 0.f, 240.f, 11.f);
		Add(PP_Hide, FVector(0.f, -55.f, 182.f), FRotator(8.f, 0.f, 0.f), FVector(235.f, 155.f, 10.f));
		// Drying rack, fishing spears & fish baskets on pier
		Add(PP_Spears, FVector(125.f, -65.f, 75.f), FRotator(0.f, 20.f, 0.f), FVector::ZeroVector);
		Add(PP_Bag, FVector(-75.f, 55.f, 80.f), FRotator(0.f, 35.f, 0.f), FVector(62.f, 62.f, 54.f));
		Add(PP_Bag, FVector(-20.f, 70.f, 80.f), FRotator(0.f, -18.f, 0.f), FVector(54.f, 54.f, 48.f));
		Add(PP_Firewood, FVector(78.f, 55.f, 80.f), FRotator(0.f, 12.f, 0.f), FVector(72.f, 58.f, 42.f));
		break;
	}
	default: break;
	}
}

bool UPTEcosystemSubsystem::S2IsComposite(int32 Type) const { return Type == PTB_FirePit || (Type >= PTB_Store0 && Type < PTB_Num); }

void UPTEcosystemSubsystem::S2PartsInit()
{
	if (PartISM[0] || !Visuals) return;
	UMaterialInterface* GhostM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/S2/MI_Herb.MI_Herb"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 k = 0; k < PT_PARTS; ++k)
	{
		UStaticMesh* M = PTPartMesh(k); if (!M) continue;
		for (int32 g = 0; g < 2; ++g)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Visuals);
			C->SetupAttachment(Visuals->GetRootComponent()); C->SetStaticMesh(M); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetMobility(EComponentMobility::Movable);
			C->SetCullDistances(0, g ? 20000 : 60000); C->SetCastShadow(g == 0);
			if (g && GhostM) for (int32 s = 0; s < M->GetStaticMaterials().Num(); ++s) C->SetMaterial(s, GhostM);
			if (!g && (k == PP_BloodHide || k == PP_RedStone)) if (UMaterialInterface* BM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat"), nullptr, LOAD_NoWarn | LOAD_Quiet)) for (int32 s = 0; s < M->GetStaticMaterials().Num(); ++s) C->SetMaterial(s, BM); // raw red flesh: blood
			C->RegisterComponent(); C->SetWorldTransform(FTransform::Identity);
			(g ? GhostPartISM[k] : PartISM[k]) = C;
		}
	}
}

// the world transforms of a site's parts (only those already built unless bAll), and the solid circles people walk round
void UPTEcosystemSubsystem::S2SiteParts(const FPTSite& S, TArray<FTransform>* PX, TArray<FVector>* Solid, bool bAll)
{
	TArray<FPTPart> Parts; PTPartsOf(S.Type, (uint32)(S.Pos.X * 0.37f + S.Pos.Y * 1.13f), Parts, Tribes.IsValidIndex(S.Tribe) ? (int32)Tribes[S.Tribe].Tribe : 0);
	int32 N = bAll || S.bDone ? Parts.Num() : FMath::Clamp(FMath::CeilToInt(Parts.Num() * FMath::Clamp(S.Progress * 1.15f, 0.f, 1.f)), 0, Parts.Num());
	if (!bAll && !S.bDone && S.Type == PTB_FirePit && Parts.Num() >= 18)
	{
		if (S.Progress < 0.40f) N = FMath::Clamp(FMath::CeilToInt((S.Progress / 0.40f) * 10.f), 1, 10);
		else if (S.Progress < 0.85f) N = 10 + FMath::Clamp(FMath::CeilToInt(((S.Progress - 0.40f) / 0.45f) * 8.f), 1, 8);
		else N = Parts.Num();
	}
	const float BK = TribeBuildScale(S.Tribe); const FQuat SQ = FRotator(0.f, S.Yaw, 0.f).Quaternion();
	for (int32 i = 0; i < N; ++i)
	{
		const FPTPart& Pt = Parts[i]; UStaticMesh* M = PTPartMesh(Pt.M); if (!M) continue;
		const FVector Ext = M->GetBounds().BoxExtent, Org = M->GetBounds().Origin;
		FVector Sc(1.f); { float Sum = 0.f; int32 Nz = 0; for (int32 a = 0; a < 3; ++a) if (Pt.Size[a] > 0.f && Ext[a] > 0.1f) { Sum += Pt.Size[a] / (2.f * Ext[a]); ++Nz; } const float U = Nz ? Sum / Nz : 1.f; for (int32 a = 0; a < 3; ++a) Sc[a] = (Pt.Size[a] > 0.f && Ext[a] > 0.1f) ? Pt.Size[a] / (2.f * Ext[a]) : U; }
		Sc *= BK;
		const FQuat Q = SQ * Pt.R.Quaternion();
		float HZ = 0.f; for (int32 a = 0; a < 3; ++a) { FVector Ax(0.f); Ax[a] = 1.f; HZ += FMath::Abs(Q.RotateVector(Ax).Z) * Sc[a] * Ext[a]; } // half-height of the turned box
		FVector C = S.Pos + SQ.RotateVector(FVector(Pt.P.X, Pt.P.Y, 0.f) * BK);
		bool bOk = false; const float TZ = TraceGround(C.X, C.Y, bOk); C.Z = (bOk ? TZ : GroundZ(C.X, C.Y)) + Pt.P.Z * BK + HZ;
		const FVector L = C - Q.RotateVector(Sc * Org);
		if (PX) PX[Pt.M].Add(FTransform(Q, L, Sc));
		if (Solid && Pt.Solid > 0.f) Solid->Add(FVector(C.X, C.Y, Pt.Solid * BK));
	}
}

void UPTEcosystemSubsystem::S2GhostParts()
{
	if (!GhostPartISM[0] && !GhostPartISM[2]) return;
	TArray<FTransform> X[PT_PARTS];
	bool bValidGhost = true;
	if (PlaceType >= 0 && S2IsComposite(PlaceType) && Tribes.IsValidIndex(UITribe))
	{
		bValidGhost = IsPlacementValid(UITribe, PlaceType, GhostPos, nullptr);
		FPTSite G; G.Tribe = UITribe; G.Type = PlaceType; G.Pos = GhostPos; G.Pos.Z = GroundZ(GhostPos.X, GhostPos.Y); G.Yaw = (PlaceType >= PTB_Store0 && PlaceType <= PTB_StoreLast) ? 0.f : GhostYaw; G.bDone = true;
		S2SiteParts(G, X, nullptr, true);
	}
	static int32 LastGhostOk = -1;
	UMaterialInterface* GM = LoadObject<UMaterialInterface>(nullptr, bValidGhost ? TEXT("/Game/PrimalTribes/S2/MI_Herb.MI_Herb") : TEXT("/Game/PrimalTribes/Huts/MI_Meat.MI_Meat"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const bool bMatChg = (LastGhostOk != (bValidGhost ? 1 : 0)) && GM != nullptr;
	if (bMatChg) LastGhostOk = bValidGhost ? 1 : 0;
	for (int32 k = 0; k < PT_PARTS; ++k) if (GhostPartISM[k]) { if (bMatChg) { for (int32 s = 0; s < GhostPartISM[k]->GetNumMaterials(); ++s) GhostPartISM[k]->SetMaterial(s, GM); } if (GhostPartISM[k]->GetInstanceCount() == 0 && X[k].Num() == 0) continue; GhostPartISM[k]->ClearInstances(); if (X[k].Num()) GhostPartISM[k]->AddInstances(X[k], false, true); }
}

// a finished store building becomes a real store (haulers fill it, the camp takes from it)
void UPTEcosystemSubsystem::S2BuiltStores(float Dt)
{
	BuiltStoreT += Dt; if (BuiltStoreT < 2.f) return; BuiltStoreT = 0.f;
	for (auto It = GPTPendingWed.CreateIterator(); It; ++It) { const int32 Br = It.Key(), Gr = It.Value(); if (!Agents.IsValidIndex(Br) || !Agents.IsValidIndex(Gr) || !Agents[Br].bAlive || !Agents[Gr].bAlive || Agents[Br].Mate != Gr) { It.RemoveCurrent(); continue; } const int32 t = Agents[Gr].Tribe; if (!Tribes.IsValidIndex(t)) { It.RemoveCurrent(); continue; } if (Agents[Br].State != EPTCreatureState::Raid && FVector::Dist2D(Agents[Br].Pos, Agents[Gr].Pos) > 1500.f && FVector::Dist2D(Agents[Br].Pos, Tribes[t].Village) > 1500.f) { Agents[Br].Target = Tribes[t].Village; continue; } if (TSoc.IsValidIndex(t) && TSoc[t].Ritual == 0 && S2Rite(t, 4, Gr, Br)) It.RemoveCurrent(); } // 16 Dec: an alliance bride walks to her new tribe; the wedding waits for her
	{ extern int32 GPTStartFresh; if (!GPTStartFresh && bOldBuilt) for (int32 t = 0; t < Tribes.Num() && t < 4; ++t) if (Religion[t] == 2 && t != UITribe && S2SitePos(t, PTB_DarkAltar, FVector(1e9f)).X > 1e8f) { bool bHas = false; for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_DarkAltar) bHas = true; if (!bHas) { S2AutoBuild(t, true); RebuildObstacles(); UE_LOG(LogTemp, Log, TEXT("[PTBld] dark tribe %d raises its altar"), t); } } } // established dark camps already have their altar
	for (const FPTSite& S : Sites)
	{
		if (!S.bDone || S.Type < PTB_Store0 || S.Type > PTB_StoreLast) continue;
		const int32 K = S.Type - PTB_Store0; bool bHas = false;
		for (const FPTStore& St : Stores) if (St.Tribe == S.Tribe && St.Kind == K && !St.bGround && FVector::DistSquared2D(St.Pos, S.Pos) < 80.f * 80.f) { bHas = true; break; }
		if (!bHas) { AddStore(S.Tribe, K, S.Pos); UE_LOG(LogTemp, Log, TEXT("[PTBld] tribe %d store kind %d opened at %s"), S.Tribe, K, *S.Pos.ToCompactString()); }
	}
}

// graves go in the burial ground once the tribe has one: rows of mounds inside the stone border
FVector UPTEcosystemSubsystem::S2GraveSpot(int32 t, const FVector& Fallback) const
{
	for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_Burial && S.bDone)
	{
		int32 N = 0; for (const FVector& G : Graves) if (FVector::DistSquared2D(G, S.Pos) < 700.f * 700.f) ++N;
		const int32 Row = (N / 5) % 3, Col = N % 5; const float BK = TribeBuildScale(t);
		FVector P = S.Pos + FRotator(0, S.Yaw, 0).RotateVector(FVector(-360.f + Col * 180.f, 170.f - Row * 160.f, 0.f) * BK); return P; // the caller puts it on the ground
	}
	return Fallback;
}

// living world: camps put up their own stores, workshop, story circle, burial and ritual grounds as they grow (and established camps start with them)
void UPTEcosystemSubsystem::S2AutoBuild(int32 t, bool bFree)
{
	if (!Tribes.IsValidIndex(t) || !TSoc.IsValidIndex(t)) return;
	const FVector V = Tribes[t].Village; const int32 Te = (int32)Tribes[t].Tribe;
	auto Has = [&](int32 Ty) { for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == Ty) return true; return false; };
	const int32 H = bFree ? 99 : TSoc[t].Huts;
	struct FWant { int32 Type, Huts; float Ang, Dist; };
	const bool bDark = t >= 0 && t < 4 && Religion[t] == 2 && t != UITribe; // AI tribes of a dark faith raise their altar (the player builds their own)
	const FWant W[] = { { PTB_Workshop, 3, 200.f, 1900.f }, { PTB_StoryCircle, 4, 20.f, 1700.f }, { PTB_Burial, 5, 250.f, 3300.f }, { PTB_RitualGround, 6, 120.f, 3000.f }, { bDark ? PTB_DarkAltar : -1, 4, 300.f, 3600.f } };
	for (const FWant& Wn : W)
	{
		if (Wn.Type < 0 || H < Wn.Huts || Has(Wn.Type)) continue;
		// a clear patch near the wanted bearing: away from huts, sites and trees
		FVector Best = V; float BestS = -1e9f;
		for (int32 k = -4; k <= 4; ++k) for (float Dm : { 1.f, 1.18f })
		{
			const float A = FMath::DegreesToRadians(Wn.Ang + k * 14.f + Te * 23.f); const FVector C = V + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Wn.Dist * Dm * TribeBuildScale(t);
			float Md = 1e9f;
			const float Room = Wn.Type == PTB_DarkAltar ? 500.f : 0.f; // the altar's ring of skull stakes needs room
			for (const FPTSite& S : Sites) Md = FMath::Min(Md, FVector::Dist2D(S.Pos, C) - 350.f - Room);
			for (int32 h = 0; h < SocHutCount(t); ++h) Md = FMath::Min(Md, FVector::Dist2D(HutSpot(t, h), C) - 450.f - Room);
			for (const FVector& O : TreeObs) if (FVector::DistSquared2D(O, C) < 900.f * 900.f) Md = FMath::Min(Md, FVector::Dist2D(O, C) - O.Z);
			for (const FPTStore& St : Stores) if (St.Tribe == t) Md = FMath::Min(Md, FVector::Dist2D(St.Pos, C) - 250.f);
			float WD = 0.f; if (WaterDepthAt(C, GroundZ(C.X, C.Y)) > 10.f) Md -= 2000.f;
			const float Sc = FMath::Min(Md, 800.f) - FMath::Abs((float)k) * 20.f + WD; if (Sc > BestS) { BestS = Sc; Best = C; }
		}
		const float Yaw = (V - Best).GetSafeNormal2D().Rotation().Yaw - 90.f; // the open side / way in faces the camp
		PlaceSite(t, Wn.Type, Best, Yaw + (Wn.Type == PTB_Burial || Wn.Type == PTB_RitualGround || Wn.Type == PTB_DarkAltar ? 180.f : 0.f), bFree, bFree ? 1.f : 0.f);
		if (!bFree) return; // one new site at a time while the camp is growing
	}
}

void UPTEcosystemSubsystem::SetupInspectorDemo(const FString& Mode)
{
	const int32 t = Tribes.IsValidIndex(UITribe) ? UITribe : 0;
	UIPanel = 0; bFamTree = false; SelStore = INDEX_NONE;
	if (Mode.StartsWith(TEXT("b"), ESearchCase::IgnoreCase))
	{
		int32 Pick = INDEX_NONE;
		for (int32 i = 0; i < Sites.Num(); ++i)
			if (Sites[i].Tribe == t && (Sites[i].Type == PTB_Hut || Sites[i].Type == PTB_GrassHut)) { Pick = i; break; }
		if (Pick == INDEX_NONE)
		{
			const FVector Base = Tribes.IsValidIndex(t) ? Tribes[t].Village + FVector(460.f, -340.f, 0.f) : FVector::ZeroVector;
			PlaceSite(t, PTB_Hut, Base, 35.f, false, 0.68f);
			Pick = Sites.Num() - 1;
			if (Sites.IsValidIndex(Pick))
			{
				const FPTBuildDef& D = PTBuildDefs()[Sites[Pick].Type];
				const int32 TotalNeed = D.Wood + D.Stone + D.Poles + D.Hides + D.Grass;
				Sites[Pick].Got = FMath::Max(1, TotalNeed - FMath::Max(1, D.Grass / 2));
				Sites[Pick].Progress = 0.68f; Sites[Pick].bDone = false; Sites[Pick].Condition = 86.f;
			}
			S2RebuildSites();
		}
		SelSite = Pick; Selected = INDEX_NONE; SelSet.Reset(); InspectorTab = 0;
		if (Sites.IsValidIndex(Pick))
		{
			ViewPointAt(Sites[Pick].Pos + FVector(0.f, 0.f, 60.f), 880.f, 440.f, 42.f, 50.f);
			UE_LOG(LogTemp, Log, TEXT("[PTInspectorDemo] building site=%d type=%d got=%d prog=%.2f"), Pick, Sites[Pick].Type, Sites[Pick].Got, Sites[Pick].Progress);
		}
		return;
	}
	TArray<int32> TribePeople;
	for (int32 i = 0; i < Agents.Num() && i < Soc.Num(); ++i)
		if (Agents[i].bAlive && Agents[i].Tribe == t && FamHuman(i) && Soc[i].bInit) TribePeople.Add(i);
	int32 Pick = INDEX_NONE;
	for (int32 i : TribePeople) if (!FamChild(i) && !Agents[i].bFemale) { Pick = i; break; }
	if (Pick == INDEX_NONE && TribePeople.Num() > 0) Pick = TribePeople[0];
	if (Pick != INDEX_NONE)
	{
		int32 Mom = Agents[Pick].Mother, Dad = FamFather(Pick), Spouse = Agents[Pick].Mate;
		int32 Sib = INDEX_NONE, Kid = INDEX_NONE;
		for (int32 k : TribePeople)
		{
			if (k == Pick) continue;
			if (Spouse == INDEX_NONE && !FamChild(k) && Agents[k].bFemale != Agents[Pick].bFemale) { Spouse = k; Agents[Pick].Mate = k; Agents[k].Mate = Pick; }
			else if (Kid == INDEX_NONE && k != Spouse && FamChild(k)) { Kid = k; Agents[k].Mother = Agents[Pick].bFemale ? Pick : (Spouse != INDEX_NONE ? Spouse : Pick); if (Soc.IsValidIndex(k)) Soc[k].Father = Agents[Pick].bFemale ? Spouse : Pick; }
			else if (Mom == INDEX_NONE && k != Spouse && k != Kid && !FamChild(k) && Agents[k].bFemale) { Mom = k; Agents[Pick].Mother = k; }
			else if (Dad == INDEX_NONE && k != Spouse && k != Kid && k != Mom && !FamChild(k) && !Agents[k].bFemale) { Dad = k; if (Soc.IsValidIndex(Pick)) Soc[Pick].Father = k; }
			else if (Sib == INDEX_NONE && k != Spouse && k != Kid && k != Mom && k != Dad && Mom != INDEX_NONE) { Sib = k; Agents[k].Mother = Mom; if (Soc.IsValidIndex(k) && Dad != INDEX_NONE) Soc[k].Father = Dad; }
		}
		Selected = Pick; SelSet.Reset(); SelSet.Add(Pick); SelSite = INDEX_NONE; InspectorTab = 1;
		ViewPointAt(Agents[Pick].Pos + FVector(0.f, 0.f, 70.f), 740.f, 360.f, 35.f, 65.f);
		UE_LOG(LogTemp, Log, TEXT("[PTInspectorDemo] villager=%d name=%s mom=%d dad=%d mate=%d sib=%d kid=%d"), Pick, *Soc[Pick].Name, Mom, Dad, Spouse, Sib, Kid);
	}
}

void UPTEcosystemSubsystem::SetupFirePitDemo()
{
	const int32 t = Tribes.IsValidIndex(UITribe) ? UITribe : 0;
	UIPanel = 0; Selected = INDEX_NONE; SelSet.Reset(); SelSite = INDEX_NONE; SelStore = INDEX_NONE; bFamTree = false;
	const FVector V = Tribes.IsValidIndex(t) ? Tribes[t].Village : FVector::ZeroVector;
	const FVector Center = V + FVector(120.f, -1080.f, 0.f);
	const float Progs[3] = { 0.30f, 0.65f, 1.00f };
	for (int32 k = 0; k < 3; ++k)
	{
		FVector P = Center + FVector((k - 1) * 290.f, 0.f, 0.f);
		P.Z = GroundZ(P.X, P.Y);
		PlaceSite(t, PTB_FirePit, P, 0.f, true, Progs[k]);
		if (Sites.Num() > 0) { Sites.Last().Progress = Progs[k]; Sites.Last().bDone = (k == 2); Sites.Last().bPaused = (k < 2); }
	}
	S2RebuildSites();
	PlaceVillageGrass(true);
	ViewPointAt(Center + FVector(0.f, 0.f, 25.f), 680.f, 360.f, -90.f, 20.f);
	UE_LOG(LogTemp, Log, TEXT("[PTFirePitDemo] placed 3 staged Fire Pits (30%%/65%%/100%%) at %s, VPathDecals=%d"), *Center.ToCompactString(), VPathDecals.Num());
}

static FAutoConsoleCommandWithWorldAndArgs GPTInspectorDemo(TEXT("pt.inspector.demo"), TEXT("pt.inspector.demo villager|building: open Ancient Cities inspector demo"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) {
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupInspectorDemo(A.Num() ? A[0] : TEXT("villager"));
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTFirePitDemo(TEXT("pt.firepit.demo"), TEXT("pt.firepit.demo: place 3 Fire Pits at 30%, 65%, and 100% progress side-by-side"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) {
		if (UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) E->SetupFirePitDemo();
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTBldShow(TEXT("pt.bld.show"), TEXT("pt.bld.show <tribe> <type> [dist] [ang] [progress]: put up a building near the camp (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 2) return;
		E->DebugBuild(FCString::Atoi(*A[0]), FCString::Atoi(*A[1]), A.Num() > 2 ? FCString::Atof(*A[2]) : 1800.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f, A.Num() > 4 ? FCString::Atof(*A[4]) : 1.f); }));
static FAutoConsoleCommandWithWorldAndArgs GPTBldView(TEXT("pt.bld.view"), TEXT("pt.bld.view <tribe> <type> [dist] [height] [yaw]: look at a tribe's building of that type"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 2) return;
		const int32 t = FCString::Atoi(*A[0]), Ty = FCString::Atoi(*A[1]);
		for (const FPTSite& S : E->Sites) if (S.Tribe == t && S.Type == Ty)
		{
			UE_LOG(LogTemp, Log, TEXT("[PTBld] view tribe %d type %d at %s done %d prog %.2f"), t, Ty, *S.Pos.ToCompactString(), S.bDone ? 1 : 0, S.Progress);
			E->ViewPointAt(S.Pos, A.Num() > 2 ? FCString::Atof(*A[2]) : 1400.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 600.f, (A.Num() > 4 ? FCString::Atof(*A[4]) : 0.f) + S.Yaw - 90.f, 60.f); return;
		}
		UE_LOG(LogTemp, Warning, TEXT("[PTBld] tribe %d has no building of type %d"), t, Ty); }));

static FAutoConsoleCommandWithWorldAndArgs GPTBldDemo(TEXT("pt.bld.demolish"), TEXT("pt.bld.demolish <tribe> <type>: pull down that tribe's first building of the type and log its stores (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 2) return;
		const int32 t = FCString::Atoi(*A[0]), Ty = FCString::Atoi(*A[1]);
		for (int32 i = 0; i < E->Sites.Num(); ++i) if (E->Sites[i].Tribe == t && E->Sites[i].Type == Ty)
		{
			const FVector P = E->Sites[i].Pos; const bool bOk = E->PTDemolishSite(i);
			for (const FPTStore& S : E->Stores) if (S.Tribe == t && FVector::DistSquared2D(S.Pos, P) < 100.f * 100.f) UE_LOG(LogTemp, Log, TEXT("[PTBld] after demolish (%d): store kind %d ground %d amount %.0f"), bOk ? 1 : 0, S.Kind, S.bGround ? 1 : 0, S.Amount);
			return;
		}
	}));
// the fire before a dark altar: where blood rites and sacrifices are held
FVector UPTEcosystemSubsystem::S2AltarFire(int32 t, const FVector& Fallback, int32 Which) const
{
	for (const FPTSite& S : Sites) if (S.Tribe == t && S.Type == PTB_DarkAltar && S.bDone) { FVector P = S.Pos + FRotator(0, S.Yaw, 0).RotateVector((Which == 0 ? FVector(0.f, -330.f, 0.f) : Which == 3 ? FVector(-470.f, -170.f, 0.f) : FVector(Which == 1 ? -175.f : 175.f, 130.f, 0.f)) * TribeBuildScale(t)); P.Z = S.Pos.Z; return P; }
	return Fallback;
}
void UPTEcosystemSubsystem::DebugCaptive(int32 t, int32 N)
{
	if (!Tribes.IsValidIndex(t)) return;
	for (int32 i = 0; i < Agents.Num() && N > 0; ++i)
	{
		FPTAgent& C = Agents[i];
		if (C.Tribe == t || C.Tribe < 0 || C.bCaptive || !Soc.IsValidIndex(i) || !Soc[i].bInit || !IsEligibleAdultForCapture(i)) continue;
		CaptiveFrom.Add(i, C.Tribe); C.Tribe = t; C.bCaptive = true; C.Mate = INDEX_NONE; C.Pos = Tribes[t].Village + FVector(300.f + N * 60.f, 300.f, 0); C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y); C.Target = C.Pos; C.Fear = 100.f; --N;
		UE_LOG(LogTemp, Log, TEXT("[PTBld] captive %d given to tribe %d"), i, t);
	}
}
static FAutoConsoleCommandWithWorldAndArgs GPTCaptiveCmd(TEXT("pt.captive"), TEXT("pt.captive <tribe> [n]: that tribe takes n captives from its neighbours (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E && A.Num() > 0) E->DebugCaptive(FCString::Atoi(*A[0]), A.Num() > 1 ? FCString::Atoi(*A[1]) : 2); }));
void UPTEcosystemSubsystem::DebugTribeEvents(int32 N) { for (int32 k = 0; k < N; ++k) TribeEvents(); }
void UPTEcosystemSubsystem::DebugRelation(int32 a, int32 b, float V) { if (Tribes.IsValidIndex(a) && Tribes.IsValidIndex(b)) { Tribes[a].Relation[b] = V; Tribes[b].Relation[a] = V; UE_LOG(LogTemp, Log, TEXT("[PTBld] relation %d<->%d = %.0f"), a, b, V); } }
static FAutoConsoleCommandWithWorldAndArgs GPTRelCmd(TEXT("pt.relation"), TEXT("pt.relation <a> <b> <value -100..100>: set how two tribes feel about each other (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E && A.Num() > 2) E->DebugRelation(FCString::Atoi(*A[0]), FCString::Atoi(*A[1]), FCString::Atof(*A[2])); }));
static FAutoConsoleCommandWithWorldAndArgs GPTTECmd(TEXT("pt.tribeevents"), TEXT("pt.tribeevents <n>: run the between-tribe events (trade, raids, alliances) n times now (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E) E->DebugTribeEvents(A.Num() ? FCString::Atoi(*A[0]) : 1); }));
// 16 Dec: look at a tribe's captive guard (test): pt.guard.view <tribe> [dist] [height] [yaw]
static FAutoConsoleCommandWithWorldAndArgs GPTGuardView(TEXT("pt.guard.view"), TEXT("pt.guard.view <tribe> [dist] [height] [yaw]: camera on the man guarding that tribe's captives"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
{
	UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 1) return;
	extern TMap<int32, int32> GPTCapGuard; extern TMap<int32, FVector> GPTCapCentre; const int32 t = FCString::Atoi(*A[0]);
	const int32* G = GPTCapGuard.Find(t); if (!G || !E->GetAgents().IsValidIndex(*G)) { UE_LOG(LogTemp, Log, TEXT("[PTBld] tribe %d has no captive guard"), t); return; }
	const FVector P = E->GetAgents()[*G].Pos, C = GPTCapCentre.FindRef(t);
	const float Yaw = A.Num() > 3 ? FCString::Atof(*A[3]) : (C - P).Rotation().Yaw + 120.f;
	E->ViewPoint((P + C) * 0.5f, A.Num() > 1 ? FCString::Atof(*A[1]) : 700.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 250.f, Yaw);
	UE_LOG(LogTemp, Log, TEXT("[PTBld] guard %d of tribe %d, %.0f cm from the captives"), *G, t, FVector::Dist2D(P, C));
}));
// 16 Dec: a death in the tribe and the body taken care of by its faith (test): pt.funeral <tribe>
void UPTEcosystemSubsystem::DebugFuneral(int32 t)
{
	if (!Tribes.IsValidIndex(t)) return;
	const FVector V = Tribes[t].Village; int32 Who = INDEX_NONE, Bearer = INDEX_NONE; float BD = 1e18f;
	for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (!A.bAlive || A.Tribe != t || !IsPerson(i) || A.bCaptive || A.AgeDays < Species[A.Species]->MaturityDays) continue; const float D = FVector::DistSquared2D(A.Pos, V); if (D < BD) { BD = D; Who = i; } }
	if (Who == INDEX_NONE) return;
	const FVector At = Agents[Who].Pos; DebugKill(Who);
	int32 C = INDEX_NONE; BD = 1e18f; for (int32 c = 0; c < Carcasses.Num(); ++c) if (Carcasses[c].bAlive && Carcasses[c].Tribe == t) { const float D = FVector::DistSquared2D(Carcasses[c].Pos, At); if (D < BD) { BD = D; C = c; } }
	BD = 1e18f; for (int32 i = 0; i < Agents.Num(); ++i) { const FPTAgent& A = Agents[i]; if (i == Who || !A.bAlive || A.Tribe != t || !IsPerson(i) || A.bCaptive || A.AgeDays < Species[A.Species]->MaturityDays) continue; const float D = FVector::DistSquared2D(A.Pos, At); if (D < BD) { BD = D; Bearer = i; } }
	if (C == INDEX_NONE || Bearer == INDEX_NONE) return;
	Carcasses[C].bClaimed = true; FPTAgent& B = Agents[Bearer]; B.State = EPTCreatureState::Work; B.TargetCarcass = C; B.Target = Carcasses[C].Pos; Orders.Remove(Bearer);
	UE_LOG(LogTemp, Log, TEXT("[PTBld] funeral test: %d died, %d sees to the body (faith %d)"), Who, Bearer, Religion[FMath::Clamp(t, 0, 3)]);
}
static FAutoConsoleCommandWithWorldAndArgs GPTFuneralCmd(TEXT("pt.funeral"), TEXT("pt.funeral <tribe>: someone of that tribe dies and the body is seen to by its faith (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E && A.Num() > 0) E->DebugFuneral(FCString::Atoi(*A[0])); }));// 16 Dec: camera on the newest funeral pyre (test): pt.pyre.view [dist] [height] [yaw]
static FAutoConsoleCommandWithWorldAndArgs GPTPyreView(TEXT("pt.pyre.view"), TEXT("pt.pyre.view [dist] [height] [yaw]: camera on the newest burning funeral pyre"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
{
	UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; extern TArray<FVector4> GPTPyres; if (!E || !GPTPyres.Num()) { UE_LOG(LogTemp, Log, TEXT("[PTBld] no pyre burning")); return; }
	const FVector4 P = GPTPyres.Last(); E->ViewPoint(FVector(P.X, P.Y, P.Z), A.Num() > 0 ? FCString::Atof(*A[0]) : 900.f, A.Num() > 1 ? FCString::Atof(*A[1]) : 350.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 30.f);
	UE_LOG(LogTemp, Log, TEXT("[PTBld] pyre at %.0f %.0f"), P.X, P.Y);
}));
// 16 Dec: the trade screen (diplomacy): the player trades, gives gifts, offers alliance or declares a feud with another tribe.
// What they say back depends on how they feel about us (Relation), their faith and ours.
static const TCHAR* GPTDipNames[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
static float PTGoodsValue(int32 K) { static const float V[] = { 1.f, 1.2f, 2.f, 1.f, 3.f, 0.5f, 1.5f, 2.f, 1.f, 4.f, 6.f }; return K >= 0 && K < (int32)UE_ARRAY_COUNT(V) ? V[K] : 1.f; }
bool UPTEcosystemSubsystem::PlayerDiplo(int32 B, int32 Kind, int32 OK, int32 ON, int32 AK, int32 AN, FString& Out)
{
	const int32 A = UITribe; if (!Res || !Tribes.IsValidIndex(A) || !Tribes.IsValidIndex(B) || A == B) { Out = TEXT("No one to talk to."); return false; }
	float& RAB = Tribes[A].Relation[B]; float& RBA = Tribes[B].Relation[A]; const int32 FA = Religion[FMath::Clamp(A, 0, 3)], FB = Religion[FMath::Clamp(B, 0, 3)];
	const int64 Key = (int64)FMath::Min(A, B) * 16 + FMath::Max(A, B); const FString Them = GPTDipNames[FMath::Clamp(B, 0, 3)];
	auto Rel = [&](float D) { RAB = FMath::Clamp(RAB + D, -100.f, 100.f); RBA = FMath::Clamp(RBA + D, -100.f, 100.f); };
	if (Kind == 0) // trade
	{
		if (RBA < -30.f) { Out = FString::Printf(TEXT("The %s will not trade with us: there is bad blood between us."), *Them); return false; }
		if (FB == 0 && FA == 2 && RBA < 20.f) { Out = FString::Printf(TEXT("The %s turn away: they want nothing from a people of blood."), *Them); return false; }
		if (Res->GetAmount(Tribes[A].Tribe, (EResourceType)OK) < ON) { Out = TEXT("We do not have that much to offer."); return false; }
		if (Res->GetAmount(Tribes[B].Tribe, (EResourceType)AK) < AN) { Out = FString::Printf(TEXT("The %s do not have that much to give."), *Them); return false; }
		const float Give = ON * PTGoodsValue(OK) * (0.8f + RBA / 250.f + (FA == FB ? 0.1f : 0.f)), Want = AN * PTGoodsValue(AK);
		if (Want > Give) { Out = FString::Printf(TEXT("The %s laugh: that is not a fair trade. Offer more or ask for less."), *Them); return false; }
		if (!StartTrade(A, B)) { Out = TEXT("No one is free to carry the goods, or their camp is too far."); return false; }
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		for (auto& KV : Trips) if (KV.Value.From == A && KV.Value.To == B && KV.Value.T0 == Now) { KV.Value.OfferK = OK; KV.Value.OfferN = ON; KV.Value.AskK = AK; KV.Value.AskN = AN; }
		Rel(3.f); Out = FString::Printf(TEXT("The %s agree. Our traders set out with the goods."), *Them); return true;
	}
	if (Kind == 1) // gift: 20 food
	{
		if (!Res->RemoveResource(Tribes[A].Tribe, EResourceType::Food, 20)) { Out = TEXT("We do not have 20 food to give."); return false; }
		Res->AddResource(Tribes[B].Tribe, EResourceType::Food, 20); Rel(12.f);
		SocLog(A, FString::Printf(TEXT("We send a gift of 20 food to the %s."), *Them)); Out = FString::Printf(TEXT("The %s accept the gift gladly."), *Them); return true;
	}
	if (Kind == 2) // alliance
	{
		if (Allies.Contains(Key)) { Out = FString::Printf(TEXT("We are already allies of the %s."), *Them); return false; }
		if (RBA < 40.f) { Out = FString::Printf(TEXT("The %s do not trust us enough yet (needs good relations: trade and gifts help)."), *Them); return false; }
		if ((FA == 2) != (FB == 2) && RBA < 70.f) { Out = FString::Printf(TEXT("Our faiths are too far apart for the %s to stand with us."), *Them); return false; }
		Allies.Add(Key); Rel(20.f); SocLog(A, FString::Printf(TEXT("An alliance is sworn with the %s at the fire: we will stand together."), *Them)); if (TSoc.IsValidIndex(B)) SocLog(B, FString::Printf(TEXT("We swear an alliance with the %s."), GPTDipNames[FMath::Clamp(A, 0, 3)]));
		Out = FString::Printf(TEXT("The %s swear to stand with us."), *Them); return true;
	}
	if (Kind == 3) // feud
	{
		Allies.Remove(Key); Rel(-60.f); SocLog(A, FString::Printf(TEXT("We declare a feud with the %s. Their warriors will come; ours are ready."), *Them)); if (TSoc.IsValidIndex(B)) SocLog(B, FString::Printf(TEXT("The %s have declared a feud on us!"), GPTDipNames[FMath::Clamp(A, 0, 3)]));
		Out = FString::Printf(TEXT("A feud with the %s begins."), *Them); return true;
	}
	if (Kind == 4) // peace pact
	{
		if (RBA >= 10.f) { Out = FString::Printf(TEXT("We are already at peace with the %s."), *Them); return false; }
		if (Res->GetAmount(Tribes[A].Tribe, EResourceType::Food) < 25 || Res->GetAmount(Tribes[A].Tribe, EResourceType::Hides) < 10)
		{ Out = TEXT("Peace pact requires 25 Food and 10 Hides."); return false; }
		Res->RemoveResource(Tribes[A].Tribe, EResourceType::Food, 25); Res->RemoveResource(Tribes[A].Tribe, EResourceType::Hides, 10);
		Res->AddResource(Tribes[B].Tribe, EResourceType::Food, 25); Res->AddResource(Tribes[B].Tribe, EResourceType::Hides, 10);
		RAB = FMath::Max(RAB + 40.f, 10.f); RBA = FMath::Max(RBA + 40.f, 10.f);
		SocLog(A, FString::Printf(TEXT("We forged a peace pact with the %s."), *Them));
		Out = FString::Printf(TEXT("Peace pact sealed with the %s!"), *Them); return true;
	}
	if (Kind == 5) // demand tribute (resources or an adult captive)
	{
		if (TSoc.IsValidIndex(A) && B >= 0 && B < 4 && TSoc[A].TributeCooldown[B] > 0.f)
		{ Out = FString::Printf(TEXT("Tribute demand on cooldown (%.0f days)."), TSoc[A].TributeCooldown[B]); return false; }
		const int32 OurPop = TSoc.IsValidIndex(A) ? TSoc[A].Pop : 10;
		const int32 TheirPop = TSoc.IsValidIndex(B) ? TSoc[B].Pop : 10;
		if (TSoc.IsValidIndex(A) && B >= 0 && B < 4) TSoc[A].TributeCooldown[B] = 5.f;
		Rel(-18.f);
		if (OurPop >= TheirPop - 2 || RBA < -20.f)
		{
			Res->TransferResource(Tribes[B].Tribe, Tribes[A].Tribe, EResourceType::Food, 20);
			Res->TransferResource(Tribes[B].Tribe, Tribes[A].Tribe, EResourceType::Wood, 12);
			int32 TakenCap = INDEX_NONE;
			for (int32 ci = 0; ci < Agents.Num(); ++ci)
				if (Agents[ci].Tribe == B && !Agents[ci].bCaptive && IsEligibleAdultForCapture(ci)) { TakenCap = ci; break; }
			if (TakenCap != INDEX_NONE)
			{
				FPTAgent& C = Agents[TakenCap]; C.Tribe = (int8)A; C.bCaptive = true; C.Mate = INDEX_NONE;
				C.Pos = Tribes[A].Village + FVector(340.f, 220.f, 0.f); C.Pos.Z = GroundZ(C.Pos.X, C.Pos.Y); C.Target = C.Pos; C.Fear = 80.f;
				CaptiveFrom.Add(TakenCap, B);
				if (Soc.IsValidIndex(TakenCap)) { Soc[TakenCap].CaptiveStatus = EPTCaptiveStatus::Captive; Soc[TakenCap].OriginTribe = (int8)B; Soc[TakenCap].Obedience = 30.f; Soc[TakenCap].Unrest = 60.f; }
				if (TSoc.IsValidIndex(A)) TSoc[A].CaptiveCount++;
				Out = FString::Printf(TEXT("The %s yield tribute: +20 Food, +12 Wood & 1 adult captive!"), *Them);
			}
			else { Out = FString::Printf(TEXT("The %s pay tribute: +20 Food, +12 Wood."), *Them); }
			SocLog(A, Out); return true;
		}
		Out = FString::Printf(TEXT("The %s refuse our tribute demand! (-18 relation)"), *Them); return false;
	}
	if (Kind == 6) // ransom captive back to tribe B
	{
		for (int32 ci = 0; ci < Agents.Num(); ++ci)
		{
			if (!Agents[ci].bAlive || !Agents[ci].bCaptive || Agents[ci].Tribe != A) continue;
			const int32 Orig = (Soc.IsValidIndex(ci) && Soc[ci].OriginTribe >= 0) ? (int32)Soc[ci].OriginTribe : CaptiveFrom.FindRef(ci);
			if (Orig == B) return RansomCaptive(ci, Out);
		}
		Out = FString::Printf(TEXT("We hold no captives from the %s to ransom."), *Them); return false;
	}
	return false;
}
static FAutoConsoleCommandWithWorldAndArgs GPTDiploCmd(TEXT("pt.diplo"), TEXT("pt.diplo <tribe> <0 trade|1 gift|2 alliance|3 feud> [offerKind offerN askKind askN]: what the trade screen does (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 2) return;
		auto I = [&](int32 k, int32 D) { return A.Num() > k ? FCString::Atoi(*A[k]) : D; }; FString Out; const bool bOk = E->PlayerDiplo(I(0, 0), I(1, 0), I(2, 3), I(3, 20), I(4, 0), I(5, 10), Out); UE_LOG(LogTemp, Log, TEXT("[PTDiplo] %d: %s"), bOk ? 1 : 0, *Out); }));
// 17 Dec: who wears regalia: the chief, the healers, the shamans (witches when the tribe follows a dark faith)
int32 UPTEcosystemSubsystem::RankOf(int32 i) const
{
	if (!Agents.IsValidIndex(i) || !Agents[i].bAlive || Agents[i].bCaptive || !Soc.IsValidIndex(i) || !Soc[i].bInit || !TSoc.IsValidIndex(Agents[i].Tribe)) return 0;
	const int32 t = Agents[i].Tribe;
	if (TSoc[t].Chief == i) return 1;
	if (Soc[i].Job == EPTJob::Healer) return 2;
	if (Soc[i].Job == EPTJob::Shaman) return t >= 0 && t < 4 && Religion[t] == 2 ? 4 : 3;
	return 0;
}
static FAutoConsoleCommandWithWorldAndArgs GPTViewRank(TEXT("pt.view.rank"), TEXT("pt.view.rank <1 chief|2 healer|3 shaman|4 witch> [tribe=-1 any] [nth=0] [dist=190] [h=175] [yawoff=180]: close-up on a person of that rank"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || !A.Num()) return;
		auto F = [&](int32 k, float D) { return A.Num() > k ? FCString::Atof(*A[k]) : D; }; const int32 R = FCString::Atoi(*A[0]), T = (int32)F(1, -1.f); int32 Nth = (int32)F(2, 0.f);
		for (int32 i = 0; i < E->NumAgentsDbg(); ++i) { FPTAgent* Ag = E->DebugAgent(i); if (!Ag || E->RankOf(i) != R || (T >= 0 && Ag->Tribe != T)) continue; if (Nth-- > 0) continue;
			E->FollowAgent = -1; E->ViewPointAt(Ag->Pos, F(3, 190.f), F(4, 175.f), Ag->Yaw + F(5, 180.f), 150.f); { APTPerson* Pp = Cast<APTPerson>(E->PersonActorOf(i)); UE_LOG(LogTemp, Log, TEXT("[PTRank] viewing agent %d rank %d tribe %d actor %s rank %d prop %s vis %d at %s head %s"), i, R, Ag->Tribe, Pp ? *Pp->GetName() : TEXT("-"), Pp ? Pp->Rank : -1, Pp && Pp->RankProp ? *GetNameSafe(Pp->RankProp->GetStaticMesh()) : TEXT("-"), Pp && Pp->RankProp ? (int32)Pp->RankProp->IsVisible() : -1, Pp && Pp->RankProp ? *Pp->RankProp->GetComponentLocation().ToCompactString() : TEXT("-"), Pp && Pp->Body ? *Pp->Body->GetSocketLocation(TEXT("head")).ToCompactString() : TEXT("-")); } return; }
		UE_LOG(LogTemp, Log, TEXT("[PTRank] nobody of rank %d"), R); }));
static FAutoConsoleCommandWithWorldAndArgs GPTMakeRank(TEXT("pt.rank.make"), TEXT("pt.rank.make <tribe> <2 healer|9 shaman>: give an adult of that tribe the job now (test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || A.Num() < 2) return;
		const int32 T = FCString::Atoi(*A[0]); const EPTJob J = FCString::Atoi(*A[1]) == 2 ? EPTJob::Healer : EPTJob::Shaman;
		for (int32 i = 0; i < E->NumAgentsDbg(); ++i) { FPTAgent* Ag = E->DebugAgent(i); if (!Ag || !Ag->bAlive || Ag->Tribe != T || !E->IsPerson(i) || !E->Soc.IsValidIndex(i) || !E->Soc[i].bInit || E->RankOf(i) != 0 || E->Soc[i].Job == EPTJob::Child) continue;
			E->Soc[i].Job = J; UE_LOG(LogTemp, Log, TEXT("[PTRank] agent %d of tribe %d made %s"), i, T, J == EPTJob::Healer ? TEXT("healer") : TEXT("shaman")); return; } }));
// 17 Dec (Gideon: "make a leader hut that looks different"): once a camp has two finished huts, the one nearest the fire is the
// chief's lodge - built a quarter bigger, bear skulls on stakes either side of the door, the tribe's totem and an antler rack by it.
int32 UPTEcosystemSubsystem::ChiefHutSite(int32 t) const
{
	extern int32 GPTChiefLodge; if (!Tribes.IsValidIndex(t) || !GPTChiefLodge || SocHutCount(t) >= 2) return INDEX_NONE; // the camp's own first hut is the lodge once there are two
	int32 Best = INDEX_NONE, N = 0; float BD = 1e18f;
	for (int32 i = 0; i < Sites.Num(); ++i) { const FPTSite& S = Sites[i]; if (S.Tribe != t || (S.Type != PTB_Hut && S.Type != PTB_GrassHut) || !S.bDone) continue; ++N; const float D = FVector::DistSquared2D(S.Pos, Tribes[t].Village); if (D < BD) { BD = D; Best = i; } }
	return N >= 2 ? Best : INDEX_NONE;
}
float UPTEcosystemSubsystem::HutK(const FPTSite& S) const
{
	if ((S.Type != PTB_Hut && S.Type != PTB_GrassHut) || !S.bDone || !Sites.Num()) return 1.f; const int32 Si = (int32)(&S - Sites.GetData());
	return Sites.IsValidIndex(Si) && ChiefHutSite(S.Tribe) == Si ? 1.25f : 1.f;
}static FAutoConsoleCommandWithWorldAndArgs GPTViewLodge(TEXT("pt.view.lodge"), TEXT("pt.view.lodge <tribe> [dist=1500] [h=700] [yawoff=205]: look at the chief's lodge from its door side"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || !A.Num()) return;
		auto F = [&](int32 k, float D) { return A.Num() > k ? FCString::Atof(*A[k]) : D; }; const int32 t = FCString::Atoi(*A[0]); if (!E->GetTribes().IsValidIndex(t)) return;
		float Ang = 0.f, Sz = 1.3f; const FVector P = E->HutSpot(t, 0, &Ang, &Sz); const float Yw = (E->GetTribes()[t].Village - P).GetSafeNormal2D().Rotation().Yaw;
		E->ViewPointAt(P, F(1, 1500.f), F(2, 700.f), Yw + F(3, 205.f), 150.f); UE_LOG(LogTemp, Log, TEXT("[PTBld] lodge of tribe %d at %s (huts %d)"), t, *P.ToCompactString(), E->SocHutCount(t)); }));