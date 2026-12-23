#include "PTPlayerController.h"
#include "PTTimeSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PTEcosystemSubsystem.h"
#include "PTRTSCameraPawn.h"
#include "InputCoreTypes.h"

APTPlayerController::APTPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	DefaultMouseCursor = EMouseCursor::Default;
	// The pause menu (UIMode 3) is driven from PlayerTick. While the game is paused the engine only calls PlayerTick when this is set,
	// so without it the pause menu ignored every click, hover and Escape and the game stayed locked in pause.
	bShouldPerformFullTickWhenPaused = true;
}

void APTPlayerController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	// hide engine status lines (e.g. 'Preparing SoundWaves') that overlapped the person panel
	ConsoleCommand(TEXT("DisableAllScreenMessages"), true);
}

bool PTUIOver(float X, float Y); bool PTUIConsume(class UPTEcosystemSubsystem* E, float X, float Y); // PTHUD.cpp (S31 UI)
extern bool GPTChronOpen, GPTJobsOpen, GPTDemolish, GPTJobPick; extern int32 GPTSelDog;
extern int32 GPTRenaming, GPTSelDog; extern FString GPTRenameBuf; extern TMap<int32, FString> GPTDogNames; extern FVector GPTPuffPos; extern float GPTPuffT; void PTUISound(UWorld* W, int32 Kind);
void APTPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	// game UI input: click to select a villager, R/B/C panels, T cycles the viewed tribe
	if (UWorld* TickWorld = GetWorld()) if (UPTEcosystemSubsystem* E = TickWorld->GetSubsystem<UPTEcosystemSubsystem>())
	{
		{ // S31 cursors (art pack v1.1 hardware cursors): build axe while placing, hand over HUD widgets and menu buttons
			float cx = 0.f, cy = 0.f; const bool bM = GetMousePosition(cx, cy); EMouseCursor::Type Cu = EMouseCursor::Default;
			if (E->UIMode == 2) { if (E->PlaceType >= 0) Cu = E->CanAfford(E->UITribe, E->PlaceType) ? EMouseCursor::Crosshairs : EMouseCursor::SlashedCircle; else if (bM && PTUIOver(cx, cy)) Cu = EMouseCursor::Hand; }
			else if (E->MenuHover >= 0) Cu = EMouseCursor::Hand;
			CurrentMouseCursor = Cu;
			// click feedback ripple (drawn by APTHUD::DrawClickFx on top of everything, in menus and in play)
			extern FVector2D GPTClickPos; extern double GPTClickT; extern int32 GPTClickKind;
			const APTRTSCameraPawn* CP0 = Cast<APTRTSCameraPawn>(GetPawn());
			const bool bL = WasInputKeyJustPressed(EKeys::LeftMouseButton), bR = WasInputKeyJustReleased(EKeys::RightMouseButton) && !(CP0 && CP0->bRightDragged); // no ripple after a right-drag pan
			if (bM && (bL || bR)) { GPTClickPos = FVector2D(cx, cy); GPTClickT = FPlatformTime::Seconds(); GPTClickKind = bR ? 1 : 0; }
		}
		if (GPTRenaming && E->UIMode == 2) // S31 rename: type a name, Enter confirms, Esc cancels (camera keys are blocked while typing)
		{
			APawn* Pn = GetPawn(); if (Pn) Pn->DisableInput(this);
			const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
			static TArray<FKey> Let; if (!Let.Num()) for (int32 k = 0; k < 26; ++k) Let.Add(FKey(FName(*FString::Chr(TEXT('A') + k))));
			for (int32 k = 0; k < 26; ++k) if (WasInputKeyJustPressed(Let[k]) && GPTRenameBuf.Len() < 18) { const bool bCap = bShift || GPTRenameBuf.IsEmpty() || GPTRenameBuf.EndsWith(TEXT(" ")); GPTRenameBuf.AppendChar((bCap ? TEXT('A') : TEXT('a')) + k); }
			if (WasInputKeyJustPressed(EKeys::SpaceBar) && GPTRenameBuf.Len() < 18) GPTRenameBuf.AppendChar(TEXT(' '));
			if (WasInputKeyJustPressed(EKeys::Hyphen) && GPTRenameBuf.Len() < 18) GPTRenameBuf.AppendChar(TEXT('-'));
			if (WasInputKeyJustPressed(EKeys::BackSpace) && GPTRenameBuf.Len()) GPTRenameBuf.RemoveAt(GPTRenameBuf.Len() - 1);
			const bool bEnter = WasInputKeyJustPressed(EKeys::Enter), bEsc = WasInputKeyJustPressed(EKeys::Escape);
			if (bEnter) { const FString Nm = GPTRenameBuf.TrimStartAndEnd(); if (!Nm.IsEmpty()) { if (GPTRenaming == 1 && E->Soc.IsValidIndex(E->Selected)) E->Soc[E->Selected].Name = Nm; else if (GPTRenaming == 2 && GPTSelDog != INDEX_NONE) GPTDogNames.Add(GPTSelDog, Nm); else if (GPTRenaming == 3 && E->TSoc.IsValidIndex(E->UITribe)) E->TSoc[E->UITribe].CustomClanName = Nm; PTUISound(GetWorld(), 3); } }
			if (bEnter || bEsc) { GPTRenaming = 0; if (Pn) Pn->EnableInput(this); }
			return;
		}
		// ---- front end: intro, menus, help, pause (reads the player's real input)
		{
			static TArray<FKey> AllKeys; if (AllKeys.Num() == 0) { EKeys::GetAllKeys(AllKeys); AllKeys.RemoveAll([](const FKey& K) { return K.IsAxis1D() || K.IsAxis2D() || K.IsAxis3D() || K.IsTouch() || K.IsGamepadKey(); }); }
			bool bAny = false; for (const FKey& K : AllKeys) if (WasInputKeyJustPressed(K)) { bAny = true; break; }
			float HX = 0.f, HY = 0.f; const bool bM = GetMousePosition(HX, HY);
			E->MenuHover = -1; if (bM) for (int32 k = 0; k < E->MenuRows.Num(); ++k) if (E->MenuRows[k].IsInside(FVector2D(HX, HY))) E->MenuHover = k;
			const bool bClick = WasInputKeyJustPressed(EKeys::LeftMouseButton);
			extern bool GPTIntroOpen, GPTCreditsOpen;
			extern void PTIntroClose(); extern void PTCreditsClose(); extern void PTCreditsNudge(float Delta);
			extern bool PTIntroWantsMenu(); extern void PTIntroClearMenuReturn();
			if (GPTIntroOpen)
			{
				const bool bSkip = WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::SpaceBar) || WasInputKeyJustPressed(EKeys::Enter);
				if (bSkip) PTIntroClose();
				else if (bClick && bM) PTUIConsume(E, HX, HY);
				if (PTIntroWantsMenu() && E->UIMode == 0) { PTIntroClearMenuReturn(); E->EnterMenu(); }
				return;
			}
			if (GPTCreditsOpen)
			{
				if (WasInputKeyJustPressed(EKeys::Escape)) PTCreditsClose();
				else if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) PTCreditsNudge(-48.f);
				else if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) PTCreditsNudge(48.f);
				else if (bClick && bM) PTUIConsume(E, HX, HY);
				return;
			}
			if (E->UIMode == 0) { if (bAny) E->FrontClick(0); return; }
			if (E->UIMode == 1)
			{
				if (WasInputKeyJustPressed(EKeys::Escape) && E->MenuPage != 0) E->MenuPage = 0;
				else if (E->MenuPage == 2 && bAny) E->MenuPage = 0;
				else if (bClick && E->MenuHover >= 0) E->FrontClick(E->MenuHover);
				else if (bClick && bM && E->MenuPage == 3) { FHitResult Hit; if (GetHitResultAtScreenPosition(FVector2D(HX, HY), ECC_Visibility, false, Hit)) E->TryPickSpot(Hit.Location); } // demo: click the land to place the camp
				return;
			}
			if (E->UIMode == 3)
			{
				if (WasInputKeyJustPressed(EKeys::Escape) && E->bMigratePickMode) { E->bMigratePickMode = false; } else if (WasInputKeyJustPressed(EKeys::Escape)) E->SetPaused(false);
				else if (bClick && E->MenuHover >= 0) E->FrontClick(E->MenuHover);
				return;
			}
			if (E->bHowTo) { if (bAny) E->bHowTo = false; return; }
			if (WasInputKeyJustPressed(EKeys::F1)) E->bHowTo = true;
			if (WasInputKeyJustPressed(EKeys::H)) { E->bPhotoMode = !E->bPhotoMode; return; }
			if (WasInputKeyJustPressed(EKeys::I) && GEngine) GEngine->Exec(GetWorld(), TEXT("pt.roofs")); // demo: look inside the furnished huts
			if (WasInputKeyJustPressed(EKeys::Escape))
			{
				if (GPTIntroOpen) { PTIntroClose(); }
				else if (GPTCreditsOpen) { PTCreditsClose(); }
				else if (E->bPhotoMode) { E->bPhotoMode = false; }
				else if (E->bMigratePickMode) { E->bMigratePickMode = false; }
				else if (E->PlaceType >= 0) { E->PlaceType = -1; E->bGhostLock = false; E->bPlacementDemoDual = false; }
				else if (GPTDemolish) { GPTDemolish = false; }
				else if (GPTJobPick) { GPTJobPick = false; }
				else if (E->UIPanel != 0 || GPTChronOpen || GPTJobsOpen) { E->UIPanel = 0; GPTChronOpen = false; GPTJobsOpen = false; }
				else if (E->Selected != INDEX_NONE || E->SelSet.Num() || E->SelStore != INDEX_NONE || E->SelSite != INDEX_NONE || GPTSelDog != INDEX_NONE || E->InspectObj.bActive)
				{
					E->Selected = INDEX_NONE; E->SelSet.Reset(); E->SelStore = INDEX_NONE; E->SelSite = INDEX_NONE; GPTSelDog = INDEX_NONE; E->FollowAgent = INDEX_NONE; E->ClearInspectObj();
				}
				else E->SetPaused(true);
				return;
			}
		}
		float MX = 0.f, MY = 0.f; const bool bMouse = GetMousePosition(MX, MY);
		if (E->PlaceType >= 0 && !E->bGhostLock && bMouse)
		{
			FHitResult Hit;
			if (GetHitResultAtScreenPosition(FVector2D(MX, MY), ECC_Visibility, false, Hit)) E->GhostPos = Hit.Location;
		}
		const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
		auto OverHUD = [&](float X, float Y) { if (PTUIOver(X, Y)) return true; for (const FBox2D& R : E->BuildRows) if (R.bIsValid && R.IsInside(FVector2D(X, Y))) return true; for (const FBox2D& R : E->RelRows) if (R.bIsValid && R.IsInside(FVector2D(X, Y))) return true; for (const FBox2D& R : E->FaithRows) if (R.bIsValid && R.IsInside(FVector2D(X, Y))) return true; return false; };
		// right click: cancel placement, or give the selected people an order (context from what is under the cursor).
		// Fires on release so a right-drag can pan the camera instead (Ancient Cities style) without issuing an order.
		const APTRTSCameraPawn* CamP = Cast<APTRTSCameraPawn>(GetPawn());
		auto PickWorld = [&](FVector& P) -> bool { FVector O, D; if (DeprojectScreenPositionToWorld(MX, MY, O, D) && E->PickTreeRay(O, D, P)) return true; FHitResult Hit; if (GetHitResultAtScreenPosition(FVector2D(MX, MY), ECC_Visibility, false, Hit)) { P = Hit.Location; return true; } return false; }; // 16 Dec: a tree under the cursor wins over the ground behind it
		if (WasInputKeyJustReleased(EKeys::RightMouseButton) && !(CamP && CamP->bRightDragged))
		{
			if (E->bMigratePickMode) { E->bMigratePickMode = false; } else if (E->PlaceType >= 0) { E->PlaceType = -1; E->bGhostLock = false; }
			else if (bMouse && !(E->SelSet.Num() || E->Selected != INDEX_NONE) && !OverHUD(MX, MY)) { FVector P; if (PickWorld(P)) E->AutoOrderAt(P); } // 16 Dec: nobody selected: the nearest fitting person goes
			else if (bMouse && (E->SelSet.Num() || E->Selected != INDEX_NONE) && !OverHUD(MX, MY))
			{
				FHitResult Hit;
				FVector TP; FVector O0, D0; if (DeprojectScreenPositionToWorld(MX, MY, O0, D0) && E->PickTreeRay(O0, D0, TP)) E->IssueOrder(TP); else if (GetHitResultAtScreenPosition(FVector2D(MX, MY), ECC_Visibility, false, Hit)) E->IssueOrder(Hit.Location);
				else { FVector O, D; if (DeprojectScreenPositionToWorld(MX, MY, O, D) && FMath::Abs(D.Z) > 0.05f) { const float Z = E->GetAgents().IsValidIndex(E->Selected) ? E->GetAgents()[E->Selected].Pos.Z : 0.f; E->IssueOrder(O + D * ((Z - O.Z) / D.Z)); } }
			}
		}
		// hover cursor: shows what a right click would do
		E->HoverOrder = -1; // (the cursor chosen at the top of PlayerTick - hand over HUD buttons, build/invalid while placing - is kept unless an order hover below replaces it)
		if (bMouse && E->PlaceType < 0 && !OverHUD(MX, MY))
		{
			FVector HP;
			if (PickWorld(HP))
			{
				const bool bNoSel = !(E->SelSet.Num() || E->Selected != INDEX_NONE);
				int32 OA, OX; int32 T = E->ClassifyAt(HP, OA, OX); if (bNoSel && T != 1 && T != 5 && T != 2) T = 0; E->HoverOrder = T;
				CurrentMouseCursor = (T == 3 || T == 4) ? EMouseCursor::Crosshairs : T == 0 ? EMouseCursor::Default : EMouseCursor::Hand;
			}
		}
		// left click / drag box selection; shift adds
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && bMouse && !PTUIConsume(E, MX, MY))
		{
			int32 Row = INDEX_NONE;
			for (int32 k = 0; k < E->BuildRows.Num(); ++k) if (E->BuildRows[k].bIsValid && E->BuildRows[k].IsInside(FVector2D(MX, MY))) Row = k;
			{ int32 FH = INDEX_NONE; for (int32 k = 0; k < E->FaithRows.Num(); ++k) if (E->FaithRows[k].bIsValid && E->FaithRows[k].IsInside(FVector2D(MX, MY))) FH = k; if (FH != INDEX_NONE) { E->SetReligion(E->UITribe, FH); Row = -2; } }
			int32 RelHit = INDEX_NONE; for (int32 k = 0; k < E->RelRows.Num(); ++k) if (E->RelRows[k].bIsValid && E->RelRows[k].IsInside(FVector2D(MX, MY))) RelHit = k; // S14: clicking a relative
			if (RelHit != INDEX_NONE && E->RelIds.IsValidIndex(RelHit)) E->FamJump(E->RelIds[RelHit]);
			else if (Row == -2) {}
			else if (Row != INDEX_NONE) { E->PlaceType = Row; E->bGhostLock = false; }
			else if (E->bMigratePickMode) { FVector MP; if (PickWorld(MP)) { FString Out; E->StartCampMigration(E->UITribe, MP, Out, false); E->bMigratePickMode = false; PTUISound(GetWorld(), 7); } }
			else if (E->PlaceType >= 0) { FString Why; if (!E->IsPlacementValid(E->UITribe, E->PlaceType, E->GhostPos, &Why)) { UE_LOG(LogTemp, Log, TEXT("[PTPlace] blocked: %s"), *Why); PTUISound(GetWorld(), 1); } else if (E->PlaceSite(E->UITribe, E->PlaceType, E->GhostPos, E->GhostYaw)) { E->PlaceType = -1; E->bPlacementDemoDual = false; GPTPuffPos = E->GhostPos; GPTPuffT = GetWorld()->GetRealTimeSeconds(); PTUISound(GetWorld(), 5); } }
			else { bDragging = true; DragA = FVector2D(MX, MY); }
		}
		if (bDragging && bMouse) { E->DragA = DragA; E->DragB = FVector2D(MX, MY); E->bDragBox = FVector2D::Distance(DragA, E->DragB) > 10.f; }
		if (bDragging && WasInputKeyJustReleased(EKeys::LeftMouseButton))
		{
			bDragging = false; E->bDragBox = false;
			const FBox2D Box(FVector2D(FMath::Min(DragA.X, MX), FMath::Min(DragA.Y, MY)), FVector2D(FMath::Max(DragA.X, MX), FMath::Max(DragA.Y, MY)));
			if (FVector2D::Distance(DragA, FVector2D(MX, MY)) > 10.f)
			{
				TArray<FVector> Ids; const TArray<FPTAgent>& Ag = E->GetAgents();
				for (int32 i = 0; i < Ag.Num(); ++i) if (E->IsPerson(i) && Ag[i].Tribe == E->UITribe && !E->FamChild(i)) { FVector2D SP; if (ProjectWorldLocationToScreen(Ag[i].Pos + FVector(0, 0, 90.f), SP) && Box.IsInside(SP)) Ids.Add(FVector(i, 0, 0)); }
				E->SelectBox(Ids, E->UITribe, bShift);
				E->ClearInspectObj(); if (E->SelSet.Num()) { E->SelStore = INDEX_NONE; E->SelSite = INDEX_NONE; }
			}
			else
			{
				FVector O, D;
				if (DeprojectScreenPositionToWorld(MX, MY, O, D))
				{
					// 20 Dec: universal click-to-inspect (villager > dog > animal > building > special features > trees/rocks/plants > props > terrain/water)
					FHitResult WH; const bool bWH = GetHitResultAtScreenPosition(FVector2D(MX, MY), ECC_Visibility, true, WH);
					E->InspectClick(O, D, bShift, bWH, WH.Location, WH.GetComponent(), WH.Item);
				}
			}
		}
		if (WasInputKeyJustPressed(EKeys::Y) && E->Selected != INDEX_NONE) { E->InspectorTab = (E->InspectorTab == 1 ? 0 : 1); E->bFamTree = false; } // Unified Ancient Cities Inspector Family Tree tab
		if (WasInputKeyJustPressed(EKeys::F)) E->FollowAgent = E->FollowAgent == INDEX_NONE ? E->Selected : INDEX_NONE;
		if (E->PlaceType >= 0 && WasInputKeyJustPressed(EKeys::X)) E->GhostYaw += 45.f;
		if (WasInputKeyJustPressed(EKeys::R)) E->UIPanel = E->UIPanel == 1 ? 0 : 1;
		if (WasInputKeyJustPressed(EKeys::B)) E->UIPanel = E->UIPanel == 2 ? 0 : 2;
		if (WasInputKeyJustPressed(EKeys::C)) E->UIPanel = E->UIPanel == 3 ? 0 : 3;
		if (WasInputKeyJustPressed(EKeys::G)) E->UIPanel = E->UIPanel == 4 ? 0 : 4; // demo: faith panel
		if (WasInputKeyJustPressed(EKeys::T)) E->UITribe = (E->UITribe + 1) % FMath::Max(1, E->TSoc.Num());
	}

#if !UE_BUILD_SHIPPING
	if (!bShowDebugClock || !GEngine) return;
	const UPTTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UPTTimeSubsystem>() : nullptr;
	if (!Time) return;

	static const TCHAR* SeasonNames[] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };
	static const TCHAR* TierNames[] = { TEXT("Hot"), TEXT("Mild"), TEXT("Cold") };
	const float Hours = Time->GetTimeOfDay();
	const int32 H = FMath::FloorToInt(Hours);
	const int32 Mi = FMath::FloorToInt((Hours - H) * 60.f);
	const FString Text = FString::Printf(TEXT("Year %d  %s  Day %d  %02d:%02d   %.1f C  (outfits: %s)   speed x%.0f%s"),
		Time->GetYear(), SeasonNames[(int32)Time->GetSeason()], Time->GetDayIndex() + 1, H, Mi,
		Time->GetTemperatureC(), TierNames[(int32)Time->GetOutfitTier()], Time->GetGameSpeed(),
		Time->GetGameSpeed() <= 0.f ? TEXT(" [PAUSED]") : TEXT(""));
	GEngine->AddOnScreenDebugMessage(9001, 0.f, FColor(255, 230, 190), Text);
#endif
}
