// PrimalTribes S3 - intro cinematic, main menu, how-to overlay, pause menu.
#include "PTEcosystemSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTSpeciesData.h"
#include "Misc/ScopeExit.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/World.h"
#include "PTRTSCameraPawn.h"
#include "PTPerson.h"
#include "PTCreature.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"

const TArray<FPTIntroShot>& PTIntroShots()
{
	static TArray<FPTIntroShot> S = {
		{ 4, 1, 9.f,  TEXT("PRIMAL TRIBES"), TEXT("") },
		{ 0, -1, 5.f,  TEXT(""), TEXT("Long before the first cities, the land belonged to many kinds of people.") },
		{ 1, 0, 7.f,  TEXT("The Neanderthals"), TEXT("Strong and fur-clad. They follow the Great Bear.") },
		{ 1, 1, 7.f,  TEXT("The Sapiens"), TEXT("Clever hands, restless minds. They follow the Sun Stag.") },
		{ 2, -1, 6.f, TEXT(""), TEXT("Every day is a hunt.") },
		{ 3, -1, 6.f, TEXT(""), TEXT("And every night belongs to the wolves.") },
		{ 1, 2, 7.f,  TEXT("The Denisovans"), TEXT("Masters of cold and mountain. They follow the Snow Leopard.") },
		{ 1, 3, 7.f,  TEXT("The Floresiensis"), TEXT("Small, quiet, unseen in the forest. They follow the Forest Dragon.") },
		{ 4, 0, 7.f, TEXT("PRIMAL TRIBES"), TEXT("Four peoples. One land. Only the strong endure.") } };
	return S;
}

int32 UPTEcosystemSubsystem::TribeOfKind(int32 Kind) const
{
	for (int32 t = 0; t < Tribes.Num(); ++t) if ((int32)Tribes[t].Tribe == Kind) return t;
	return FMath::Clamp(Kind, 0, FMath::Max(0, Tribes.Num() - 1));
}

extern int32 GPTStartFresh;
const TCHAR* PTReligionName(int32 Te, int32 R);

// ---- S31: menu state, options and new-game reload
#include "GameFramework/GameUserSettings.h"
#include "Misc/App.h"
int32 GPTOptAA = 4, GPTOptMB = 0;
int32 GPTHasGame = 0, GPTPausePage = 0, GPTOptQuality = -1, GPTOptVol = 100, GPTOptWindowed = 0, GPTNewGameReload = 0;
bool PTHasAnySave();
bool PTCanSave();
static bool GPTOptSaved = false; static bool GPTNvDLSSSaved = false; /* 17 Dec: no saved DLSS choice yet = pick by screen size */
extern int32 GPTNvDLSS, GPTNvRR, GPTNvFG, GPTNvRfx;
void PTOptLoad()
{
	static bool bDone = false; if (bDone) return; bDone = true;
	int32 V = 100; GConfig->GetInt(TEXT("PrimalTribes"), TEXT("Volume"), V, GGameUserSettingsIni); GPTOptVol = FMath::Clamp(V, 0, 100); FApp::SetVolumeMultiplier(GPTOptVol / 100.f);
	if (UGameUserSettings* U = UGameUserSettings::GetGameUserSettings()) { GPTOptQuality = U->GetOverallScalabilityLevel(); int32 Qv = -9; GConfig->GetInt(TEXT("PrimalTribes"), TEXT("Quality"), Qv, GGameUserSettingsIni); if (Qv >= 0) GPTOptQuality = Qv; else if (GPTOptQuality < 0 || GPTOptQuality > 4) GPTOptQuality = 2; GPTOptSaved = Qv >= 0; GConfig->GetInt(TEXT("PrimalTribes"), TEXT("AA"), GPTOptAA, GGameUserSettingsIni); GPTNvDLSSSaved = GConfig->GetInt(TEXT("PrimalTribes"), TEXT("NvDLSS"), GPTNvDLSS, GGameUserSettingsIni); GConfig->GetInt(TEXT("PrimalTribes"), TEXT("NvRR"), GPTNvRR, GGameUserSettingsIni); GConfig->GetInt(TEXT("PrimalTribes"), TEXT("NvFG"), GPTNvFG, GGameUserSettingsIni); GConfig->GetInt(TEXT("PrimalTribes"), TEXT("NvReflex"), GPTNvRfx, GGameUserSettingsIni); GConfig->GetInt(TEXT("PrimalTribes"), TEXT("MotionBlur"), GPTOptMB, GGameUserSettingsIni); GPTOptWindowed = U->GetFullscreenMode() == EWindowMode::Windowed ? 1 : 0; }
}

#include "Kismet/KismetSystemLibrary.h"

// ---- S32 NVIDIA (DLSS 4.5 plugin, Streamline): Super Resolution + DLAA, Ray Reconstruction, Frame Generation / MFG, Reflex. Falls back to "Not supported" on other GPUs.
int32 GPTNvDLSS = 1, GPTNvRR = 1, GPTNvFG = 0, GPTNvRfx = 1; // 16 Dec: default DLAA + Ray Reconstruction on RTX
#if PT_NVIDIA
#include "DLSSLibrary.h"
static const UDLSSMode GPTNvModes[6] = { UDLSSMode::Off, UDLSSMode::DLAA, UDLSSMode::Quality, UDLSSMode::Balanced, UDLSSMode::Performance, UDLSSMode::UltraPerformance };
static const TCHAR* GPTNvModeN[6] = { TEXT("Off"), TEXT("DLAA"), TEXT("Quality"), TEXT("Balanced"), TEXT("Performance"), TEXT("Ultra Perf.") };
static const TCHAR* GPTNvFGN[5] = { TEXT("Off"), TEXT("2X"), TEXT("3X (MFG)"), TEXT("4X (MFG)"), TEXT("Dynamic MFG") };
static const TCHAR* GPTNvRN[3] = { TEXT("Off"), TEXT("On"), TEXT("On + Boost") };
#if PT_NV_FG
#include "StreamlineLibraryDLSSG.h"
static const EStreamlineDLSSGMode GPTNvFGM[5] = { EStreamlineDLSSGMode::Off, EStreamlineDLSSGMode::On2X, EStreamlineDLSSGMode::On3X, EStreamlineDLSSGMode::On4X, EStreamlineDLSSGMode::OnDynamic };
static bool PTFgSup() { return UStreamlineLibraryDLSSG::IsDLSSGSupported(); }
static bool PTFgModeSup(int32 n) { return UStreamlineLibraryDLSSG::IsDLSSGModeSupported(GPTNvFGM[n]); }
static void PTFgSet(int32 n) { UStreamlineLibraryDLSSG::SetDLSSGMode(GPTNvFGM[n]); }
#else
static bool PTFgSup() { return false; } static bool PTFgModeSup(int32) { return false; } static void PTFgSet(int32) {}
#endif
#if PT_NV_REFLEX
#include "StreamlineLibraryReflex.h"
static const EStreamlineReflexMode GPTNvRM[3] = { EStreamlineReflexMode::Off, EStreamlineReflexMode::Enabled, EStreamlineReflexMode::Boost };
static bool PTRfxSup() { return UStreamlineLibraryReflex::IsReflexSupported(); }
static bool PTRfxModeSup(int32 n) { return UStreamlineLibraryReflex::IsReflexModeSupported(GPTNvRM[n]); }
static void PTRfxSet(int32 n) { UStreamlineLibraryReflex::SetReflexMode(GPTNvRM[n]); }
#elif PT_ENG_REFLEX
#include "ReflexBlueprint.h" // 16 Dec: the engine's own Reflex (NVAPI) when Streamline is off
static bool PTRfxSup() { return UReflexBlueprintLibrary::GetReflexAvailable(); } static bool PTRfxModeSup(int32) { return true; } static void PTRfxSet(int32 n) { UReflexBlueprintLibrary::SetReflexMode(n == 0 ? EReflexMode::Disabled : n == 1 ? EReflexMode::Enabled : EReflexMode::EnabledPlusBoost); }
#else
static bool PTRfxSup() { return false; } static bool PTRfxModeSup(int32) { return false; } static void PTRfxSet(int32) {}
#endif
static void PTNvApply()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("ptnonv"))) { UE_LOG(LogTemp, Log, TEXT("[PTNv] skipped (-ptnonv)")); return; }
	UE_LOG(LogTemp, Log, TEXT("[PTNv] apply begin"));
	UObject* WC = nullptr; if (GEngine) for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.World() && (C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE)) { WC = C.World(); break; }
	if (!GPTNvDLSSSaved && GPTNvDLSS == 1 && GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport && GEngine->GameViewport->Viewport->GetSizeXY().Y > 1200) { GPTNvDLSS = 2; UE_LOG(LogTemp, Log, TEXT("[PTNv] first start on a %dx%d screen: DLSS Quality (DLAA costs too much above 1080p; change it in Options)"), GEngine->GameViewport->Viewport->GetSizeXY().X, GEngine->GameViewport->Viewport->GetSizeXY().Y); } /* 17 Dec perf */
	if (UDLSSLibrary::IsDLSSSupported()) { const UDLSSMode Md = GPTNvModes[FMath::Clamp(GPTNvDLSS, 0, 5)]; if (Md == UDLSSMode::Off || UDLSSLibrary::IsDLSSModeSupported(Md)) { if (Md != UDLSSMode::Off && GEngine) GEngine->Exec(nullptr, TEXT("r.AntiAliasingMethod 4")); UDLSSLibrary::SetDLSSMode(WC, Md); } }
	if (UDLSSLibrary::IsDLSSRRSupported()) UDLSSLibrary::EnableDLSSRR(GPTNvRR && GPTNvDLSS > 0);
	if (PTFgSup()) { const int32 Fm = FMath::Clamp(GPTNvFG, 0, 4); if (PTFgModeSup(Fm)) PTFgSet(Fm); }
	if (PTRfxSup()) PTRfxSet(FMath::Clamp(GPTNvRfx, 0, 2));
	UE_LOG(LogTemp, Log, TEXT("[PTNv] DLSS sup=%d mode=%d RR sup=%d on=%d FG sup=%d mode=%d Reflex sup=%d mode=%d"), UDLSSLibrary::IsDLSSSupported(), GPTNvDLSS, UDLSSLibrary::IsDLSSRRSupported(), GPTNvRR, PTFgSup(), GPTNvFG, PTRfxSup(), GPTNvRfx);
}
static FString PTNvValue(int32 k)
{
	switch (k)
	{
		case 0: return UDLSSLibrary::IsDLSSSupported() ? GPTNvModeN[FMath::Clamp(GPTNvDLSS, 0, 5)] : TEXT("Not supported");
		case 1: return UDLSSLibrary::IsDLSSRRSupported() ? (GPTNvRR ? (GPTNvDLSS > 0 ? TEXT("On") : TEXT("On (needs DLSS)")) : TEXT("Off")) : TEXT("Not supported");
		case 2: return PTFgSup() ? GPTNvFGN[FMath::Clamp(GPTNvFG, 0, 4)] : TEXT("Not supported");
		case 3: return PTRfxSup() ? GPTNvRN[FMath::Clamp(GPTNvRfx, 0, 2)] : TEXT("Not supported");
	}
	return FString();
}
static void PTNvClick(int32 k)
{
	if (k == 0 && UDLSSLibrary::IsDLSSSupported()) { for (int32 i = 1; i <= 6; ++i) { const int32 n = (GPTNvDLSS + i) % 6; if (n == 0 || UDLSSLibrary::IsDLSSModeSupported(GPTNvModes[n])) { GPTNvDLSS = n; break; } } if (GPTNvDLSS == 0 && GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("r.AntiAliasingMethod %d"), GPTOptAA)); }
	if (k == 1 && UDLSSLibrary::IsDLSSRRSupported()) GPTNvRR = !GPTNvRR;
	if (k == 2 && PTFgSup()) { for (int32 i = 1; i <= 5; ++i) { const int32 n = (GPTNvFG + i) % 5; if (PTFgModeSup(n)) { GPTNvFG = n; break; } } }
	if (k == 3 && PTRfxSup()) { for (int32 i = 1; i <= 3; ++i) { const int32 n = (GPTNvRfx + i) % 3; if (PTRfxModeSup(n)) { GPTNvRfx = n; break; } } }
}
#else
static void PTNvApply() {}
static FString PTNvValue(int32) { return FString(); }
static void PTNvClick(int32) {}
#endif
static void PTOptApply() // re-applied after the start-up cvars
{
	if (!GEngine) return; UWorld* W = nullptr;
	{ static bool bOnce = false; if (!bOnce) { bOnce = true; if (GPTOptSaved) if (UGameUserSettings* U0 = UGameUserSettings::GetGameUserSettings()) U0->ApplyNonResolutionSettings(); } } // the saved per-group settings win over the start-up sg defaults
	GEngine->Exec(W, *FString::Printf(TEXT("r.AntiAliasingMethod %d"), GPTOptAA));
	GEngine->Exec(W, *FString::Printf(TEXT("r.MotionBlurQuality %d"), GPTOptMB ? 4 : 0)); GEngine->Exec(W, *FString::Printf(TEXT("r.DefaultFeature.MotionBlur %d"), GPTOptMB ? 1 : 0));
	if (UGameUserSettings* U = UGameUserSettings::GetGameUserSettings())
	{
		const int32 ShQ = FMath::Clamp(U->GetShadowQuality(), 0, 4);
		const int32 FoQ = FMath::Clamp(U->GetFoliageQuality(), 0, 4);
		const int32 PpQ = FMath::Clamp(U->GetPostProcessingQuality(), 0, 4);
		const int32 EfQ = FMath::Clamp(U->GetVisualEffectQuality(), 0, 4);
		const int32 VdQ = FMath::Clamp(U->GetViewDistanceQuality(), 0, 4);
		const int32 AaQ = FMath::Clamp(U->GetAntiAliasingQuality(), 0, 4);
		GEngine->Exec(W, *FString::Printf(TEXT("sg.ShadowQuality %d"), ShQ));
		GEngine->Exec(W, *FString::Printf(TEXT("sg.FoliageQuality %d"), FoQ));
		GEngine->Exec(W, *FString::Printf(TEXT("sg.PostProcessQuality %d"), PpQ));
		GEngine->Exec(W, *FString::Printf(TEXT("sg.EffectsQuality %d"), EfQ));
		GEngine->Exec(W, *FString::Printf(TEXT("sg.ViewDistanceQuality %d"), VdQ));
		GEngine->Exec(W, *FString::Printf(TEXT("sg.AntiAliasingQuality %d"), AaQ));
		GEngine->Exec(W, *FString::Printf(TEXT("foliage.DensityScale %.2f"), FoQ == 0 ? 0.35f : FoQ == 1 ? 0.6f : FoQ == 2 ? 0.8f : 1.0f));
		GEngine->Exec(W, *FString::Printf(TEXT("r.ViewDistanceScale %.2f"), VdQ == 0 ? 0.6f : VdQ == 1 ? 0.8f : VdQ == 2 ? 1.0f : VdQ == 3 ? 1.25f : 1.6f));
		if (ShQ >= 4) GEngine->Exec(W, TEXT("r.Shadow.MaxResolution 4096"));
	}
	if (GPTOptQuality >= 3) GEngine->Exec(W, *FString::Printf(TEXT("sg.GlobalIlluminationQuality %d"), GPTOptQuality >= 4 ? 4 : 3));
	if (GPTOptQuality >= 4) { GEngine->Exec(W, TEXT("r.ScreenPercentage 100")); GEngine->Exec(W, TEXT("grass.DensityScale 1.0")); GEngine->Exec(W, TEXT("r.Lumen.ScreenProbeGather.ScreenTraces.HZBTraversal.FullResDepth 1")); }
	PTNvApply();
}
FString PTOptValue(int32 Row)
{
	UGameUserSettings* U = UGameUserSettings::GetGameUserSettings(); static const TCHAR* Q[5] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("ULTRA") };
	switch (Row)
	{
		case 0: return GPTOptQuality >= 0 && GPTOptQuality < 5 ? Q[GPTOptQuality] : TEXT("Custom");
		case 1: { const FIntPoint P = U ? U->GetScreenResolution() : FIntPoint(0, 0); return FString::Printf(TEXT("%d x %d"), P.X, P.Y); }
		case 2: { const EWindowMode::Type M = U ? U->GetFullscreenMode() : EWindowMode::Windowed; return M == EWindowMode::Fullscreen ? TEXT("Fullscreen") : M == EWindowMode::WindowedFullscreen ? TEXT("Borderless") : TEXT("Windowed"); }
		case 3: return U && U->IsVSyncEnabled() ? TEXT("On") : TEXT("Off");
		case 4: { const float L = U ? U->GetFrameRateLimit() : 0.f; return L <= 0.f ? FString(TEXT("Unlimited")) : FString::Printf(TEXT("%d fps"), (int32)L); }
		case 5: return GPTOptAA == 4 ? TEXT("TSR (best)") : GPTOptAA == 2 ? TEXT("TAA") : GPTOptAA == 1 ? TEXT("FXAA") : TEXT("Off");
		case 6: { const int32 L = U ? U->GetShadowQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 7: { const int32 L = U ? U->GetFoliageQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 8: { const int32 L = U ? U->GetPostProcessingQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 9: { const int32 L = U ? U->GetVisualEffectQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 10: { const int32 L = U ? U->GetViewDistanceQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 11: { const int32 L = U ? U->GetAntiAliasingQuality() : 2; return L >= 0 && L < 5 ? Q[L] : TEXT("Custom"); }
		case 12: return GPTOptMB ? TEXT("On") : TEXT("Off");
		case 13: return FString::Printf(TEXT("%d%%"), GPTOptVol);
		case 14: { IConsoleVariable* F = IConsoleManager::Get().FindConsoleVariable(TEXT("pt.showfps")); return F && F->GetInt() ? TEXT("On") : TEXT("Off"); }
		case 15: case 16: case 17: case 18: return PTNvValue(Row - 15);
	}
	return FString();
}
float PTOptSlider(int32 Row) { return Row == 13 ? GPTOptVol / 100.f : 0.f; }
static int32 PTOptionsClick(int32 Row, float Rel) // 0 handled, 1 controls, 2 back; Rel = click position along the slider (0..1)
{
	PTOptLoad(); UGameUserSettings* U = UGameUserSettings::GetGameUserSettings(); auto Save = [&]() { if (U) { U->ApplySettings(false); U->SaveSettings(); } GConfig->SetInt(TEXT("PrimalTribes"), TEXT("Quality"), GPTOptQuality, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("AA"), GPTOptAA, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("MotionBlur"), GPTOptMB, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("Volume"), GPTOptVol, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("NvDLSS"), GPTNvDLSS, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("NvRR"), GPTNvRR, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("NvFG"), GPTNvFG, GGameUserSettingsIni); GConfig->SetInt(TEXT("PrimalTribes"), TEXT("NvReflex"), GPTNvRfx, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); PTOptApply(); };
	switch (Row)
	{
		case 0: GPTOptQuality = (GPTOptQuality < 0 ? 2 : GPTOptQuality + 1) % 5; if (U) U->SetOverallScalabilityLevel(GPTOptQuality >= 4 ? 4 : GPTOptQuality); Save(); return 0;
		case 1: if (U) { TArray<FIntPoint> L; UKismetSystemLibrary::GetSupportedFullscreenResolutions(L); if (L.Num()) { const FIntPoint C = U->GetScreenResolution(); int32 I = L.IndexOfByKey(C); I = (I + 1) % L.Num(); U->SetScreenResolution(L[I]); U->ApplyResolutionSettings(false); Save(); } } return 0;
		case 2: if (U) { const EWindowMode::Type M = U->GetFullscreenMode(); U->SetFullscreenMode(M == EWindowMode::Fullscreen ? EWindowMode::WindowedFullscreen : M == EWindowMode::WindowedFullscreen ? EWindowMode::Windowed : EWindowMode::Fullscreen); GPTOptWindowed = U->GetFullscreenMode() == EWindowMode::Windowed; U->ApplyResolutionSettings(false); Save(); } return 0;
		case 3: if (U) { U->SetVSyncEnabled(!U->IsVSyncEnabled()); Save(); } return 0;
		case 4: if (U) { static const float Caps[6] = { 30.f, 60.f, 90.f, 120.f, 144.f, 0.f }; int32 I = 5; for (int32 k = 0; k < 6; ++k) if (FMath::IsNearlyEqual(U->GetFrameRateLimit(), Caps[k])) I = k; U->SetFrameRateLimit(Caps[(I + 1) % 6]); Save(); } return 0;
		case 5: GPTOptAA = GPTOptAA == 4 ? 2 : GPTOptAA == 2 ? 1 : GPTOptAA == 1 ? 0 : 4; Save(); return 0;
		case 6: if (U) { U->SetShadowQuality((U->GetShadowQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 7: if (U) { U->SetFoliageQuality((U->GetFoliageQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 8: if (U) { U->SetPostProcessingQuality((U->GetPostProcessingQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 9: if (U) { U->SetVisualEffectQuality((U->GetVisualEffectQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 10: if (U) { U->SetViewDistanceQuality((U->GetViewDistanceQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 11: if (U) { U->SetAntiAliasingQuality((U->GetAntiAliasingQuality() + 1) % 5); GPTOptQuality = -1; Save(); } return 0;
		case 12: GPTOptMB = !GPTOptMB; Save(); return 0;
		case 13: GPTOptVol = (Rel > -0.08f && Rel < 1.08f) ? FMath::RoundToInt(FMath::Clamp(Rel, 0.f, 1.f) * 20.f) * 5 : (GPTOptVol <= 0 ? 100 : GPTOptVol - 25); FApp::SetVolumeMultiplier(GPTOptVol / 100.f); Save(); return 0;
		case 14: if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(TEXT("pt.showfps"))) C->Set(C->GetInt() ? 0 : 1); return 0;
#if PT_NVIDIA
		case 15: case 16: case 17: case 18: PTNvClick(Row - 15); Save(); return 0;
		case 19: return 1;
#else
		case 15: return 1;
#endif
	}
	return 2;
}

static float PTRowRel(UWorld* W, const TArray<FBox2D>& Rows, int32 Button) // where along the options slider the click landed
{
	APlayerController* P = W ? W->GetFirstPlayerController() : nullptr; float mx = 0.f, my = 0.f;
	if (!P || !Rows.IsValidIndex(Button) || !P->GetMousePosition(mx, my)) return -1.f;
	const FBox2D& R = Rows[Button]; const float sc = (R.Max.Y - R.Min.Y) / 54.f; const float x0 = R.Max.X - 246.f * sc, x1 = R.Max.X - 34.f * sc;
	return (mx - x0) / FMath::Max(1.f, x1 - x0);
}
// ---- S31 loading screen (art pack v1.1) for map loads: New Game from a running game, loading a save
#include "MoviePlayer.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SThrobber.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"
static FSlateBrush GPTLoadBrush;
static void PTPreLoadMap(const FString& Map)
{
	if (IsRunningDedicatedServer() || !IsMoviePlayerEnabled()) return;
	UTexture2D* T = LoadObject<UTexture2D>(nullptr, TEXT("/Game/PrimalTribes/UI/V1/T_UI_LoadingScreen_2560x1440.T_UI_LoadingScreen_2560x1440"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!T) return; T->AddToRoot();
	GPTLoadBrush.SetResourceObject(T); GPTLoadBrush.ImageSize = FVector2D(2560.f, 1440.f); GPTLoadBrush.DrawAs = ESlateBrushDrawType::Image;
	static const TCHAR* Tips[] = { TEXT("Tip: keep a fire burning through the winter nights, or the cold will take the old and the weak."), TEXT("Tip: drying racks double how long meat keeps."),
		TEXT("Tip: the crocodile waits where the herds come to drink. Keep your people away from the deep bank."), TEXT("Tip: Assign Jobs lets you ask the chief for more hunters or gatherers."), TEXT("Tip: shrines and the shaman keep faith strong; a faithful tribe holds together.") };
	const FString Tip = Tips[FMath::RandRange(0, (int32)UE_ARRAY_COUNT(Tips) - 1)];
	FLoadingScreenAttributes L; L.bAutoCompleteWhenLoadingCompletes = true; L.MinimumLoadingScreenDisplayTime = 1.5f; L.bWaitForManualStop = false;
	L.WidgetLoadingScreen = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[ SNew(SImage).Image(&GPTLoadBrush) ] ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 150.f))[ SNew(STextBlock).Text(FText::FromString(Tip)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 20)).ColorAndOpacity(FLinearColor(0.94f, 0.9f, 0.82f)).ShadowOffset(FVector2D(1.5f, 2.f)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 80.f))[ SNew(SThrobber) ];
	GetMoviePlayer()->SetupLoadingScreen(L);
}
bool PTHasAnySave(); bool PTCanSave(); FString PTNewestSave();
static void PTLoadNewest(UPTEcosystemSubsystem* E) { const FString S = PTNewestSave(); if (!S.IsEmpty()) E->PTLoadSlot(S); }
static const TCHAR* GPTSlotN[4] = { TEXT("autosave"), TEXT("slot1"), TEXT("slot2"), TEXT("slot3") };
static bool PTLoadMenuClick(UPTEcosystemSubsystem* E, int32 B) { if (B >= 0 && B < 4) { E->PTLoadSlot(GPTSlotN[B]); return true; } return false; }
void UPTEcosystemSubsystem::FrontTick(float Dt)
{
	UWorld* W = GetWorld(); if (!W || Tribes.Num() == 0) return;
	if (!bFrontInit)
	{
		bFrontInit = true;
		bool bSkip = false; FParse::Bool(FCommandLine::Get(), TEXT("PTSkipIntro="), bSkip);
		if (FParse::Param(FCommandLine::Get(), TEXT("PTSkipIntro"))) bSkip = true;
		// 21 Dec: the startup movie trailer replaces the old boot intro (flythrough + text overlay); a normal launch goes straight to the main menu.
		// -PTSkipIntro keeps its old meaning for captures and automation (straight into play).
		UIMode = bSkip ? 2 : 0; IntroT = 0.f;
		{ extern void PTIntroNotifyLaunch(bool bSkip); PTIntroNotifyLaunch(bSkip); }
		GPTHasGame = 0; GPTPausePage = 0; PTOptLoad();
		{ static bool bLoadReg = false; if (!bLoadReg) { bLoadReg = true; FCoreUObjectDelegates::PreLoadMap.AddStatic(&PTPreLoadMap); } }
		if (GEngine) { GEngine->Exec(W, TEXT("r.MotionBlurQuality 0")); GEngine->Exec(W, TEXT("r.DefaultFeature.MotionBlur 0")); GEngine->Exec(W, TEXT("wp.Runtime.BlockOnSlowStreaming 1")); GEngine->Exec(W, TEXT("sg.GlobalIlluminationQuality 2")); GEngine->Exec(W, TEXT("sg.ShadowQuality 2")); GEngine->Exec(W, TEXT("sg.ReflectionQuality 2")); GEngine->Exec(W, TEXT("r.SkeletalMeshLODRadiusScale 2")); }
		PTOptApply(); // S31: the player options win over the start-up defaults
		if (!bSkip)
		{
			EnterMenu();
			if (Time) Time->SetTimeOfDay(6.9f);
			if (USoundBase* Dr = S2Snd(TEXT("drums"))) FrontMusic = UGameplayStatics::CreateSound2D(W, Dr, 0.55f, 0.9f, 0.f, nullptr, true, false);
			if (FrontMusic) FrontMusic->Play();
		}
	}
	{ static double LastAuto = FPlatformTime::Seconds(); if (UIMode != 2 || !GPTHasGame) LastAuto = FPlatformTime::Seconds(); else if (FPlatformTime::Seconds() - LastAuto > 240.0) { LastAuto = FPlatformTime::Seconds(); PTSaveSlot(TEXT("autosave")); } } // S31 autosave every 4 minutes of play
	if (GPTNewGameReload && UIMode != 1) { GPTNewGameReload = 0; EnterMenu(); MenuPage = 1; } // S31: New Game from a running game reloads the map, then opens the tribe cards
	FireTick(Dt);
	FamilyTick(Dt);
	if (UIMode == 0)
	{
		extern bool GPTIntroOpen; extern bool PTIntroWantsMenu(); extern void PTIntroClearMenuReturn();
		if (PTIntroWantsMenu()) { PTIntroClearMenuReturn(); EnterMenu(); return; }
		IntroT += Dt;
		const TArray<FPTIntroShot>& S = PTIntroShots(); float T0 = 0.f; int32 k = 0;
		while (k < S.Num() && IntroT > T0 + S[k].Dur) { T0 += S[k].Dur; ++k; }
		if (k >= S.Num()) { if (GPTIntroOpen && S.Num()) { k = S.Num() - 1; T0 = 0.f; for (int32 i = 0; i < k; ++i) T0 += S[i].Dur; IntroT = T0 + S[k].Dur * 0.5f; } else { EnterMenu(); return; } }
		if (k != IntroShot || IntroT < Dt * 2.f) { if (APlayerController* PC = W->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { const FPTIntroShot& N = S[k]; if (N.Kind == 1 || N.Kind == 4) { FVector V = Tribes[TribeOfKind(N.Tribe)].Village; V.Z = GroundZ(V.X, V.Y); Pn->SetActorLocation(V); } } }
		IntroShot = k; const float u = (IntroT - T0) / S[k].Dur; const FPTIntroShot& Sh = S[k];
		if (Sh.Kind == 0 && RiverPts.Num() > 4)
		{ // fly along the river valley
			const float f = FMath::Clamp((IntroT / 60.f), 0.f, 1.f) * (RiverPts.Num() - 2) * 0.35f + RiverPts.Num() * 0.3f;
			const int32 i0 = FMath::Clamp((int32)f, 0, RiverPts.Num() - 2); const FVector P = FMath::Lerp(RiverPts[i0], RiverPts[i0 + 1], f - i0);
			const FVector Dir = (RiverPts[i0 + 1] - RiverPts[i0]).GetSafeNormal2D();
			ViewPointAt(P + Dir * 3000.f, 6000.f, 2600.f, Dir.Rotation().Yaw + 20.f, 200.f);
		}
		else if (Sh.Kind == 4)
		{ // golden-hour pull-back over a camp with people
			const int32 t = TribeOfKind(Sh.Tribe);
			ViewPointAt(Tribes[t].Village, 1300.f + 1400.f * u, 780.f + 620.f * u, 150.f + t * 40.f + 20.f * u, 120.f);
		}
		else if (Sh.Kind == 1)
		{
			const int32 t = TribeOfKind(Sh.Tribe);
			ViewPointAt(Tribes[t].Village, 2800.f - 500.f * u, 1700.f, 30.f + t * 70.f + u * 25.f, 100.f);
		}
		else if (Sh.Kind == 2)
		{
			int32 H = INDEX_NONE; for (int32 i = 0; i < Agents.Num() && H == INDEX_NONE; ++i) if (Agents[i].bAlive && Agents[i].Species == HumanSpecies && (Agents[i].State == EPTCreatureState::Hunt || Agents[i].State == EPTCreatureState::Attack)) H = i;
			if (H != INDEX_NONE) ViewPointAt(Agents[H].Pos, 900.f, 350.f, Agents[H].Yaw + 150.f + u * 30.f, 100.f);
			else ViewSpecies(TEXT("Deer"), 1100.f, 350.f, 0);
		}
		else if (Sh.Kind == 3)
		{
			if (!bIntroHowl) { bIntroHowl = true; if (USoundBase* Hw = S2Snd(TEXT("wolf_howl"))) UGameplayStatics::PlaySound2D(W, Hw, 0.9f); }
			ViewSpecies(TEXT("Wolf"), 900.f + 300.f * u, 300.f, 0);
		}
		return;
	}
	if (UIMode == 1)
	{
		MenuT += Dt;
		if (MenuPage == 3) // camp-site picker: the free camera roams the whole map (wheel, right-drag, WASD, edges); click the land anywhere
		{
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) if (PC->GetViewTarget() != Pn)
			{
				ReleaseView(); FVector L = PickSpot; L.Z = GroundZ(L.X, L.Y); Pn->SetActorLocation(L);
				if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->UseFreeCamera(); CP->SetZoom(12000.f, true); }
			}
			return;
		}
		const int32 t = TribeOfKind(MenuPage == 1 && MenuHover >= 0 ? MenuHover : 1);
		ViewPointAt(Tribes[t].Village, 3600.f, 2200.f, 40.f + MenuT * 1.5f, 150.f);
	}
}

void UPTEcosystemSubsystem::EnterMenu()
{
	UIMode = 1; MenuPage = 0; MenuT = 0.f;
	if (Time && !GPTHasGame) Time->SetTimeOfDay(17.2f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetPause(false);
	if (!FrontMusic) if (USoundBase* Dr = S2Snd(TEXT("drums"))) FrontMusic = UGameplayStatics::CreateSound2D(GetWorld(), Dr, 0.45f, 0.9f, 0.f, nullptr, true, false);
	if (FrontMusic && !FrontMusic->IsPlaying()) FrontMusic->Play();
}

void UPTEcosystemSubsystem::StartPlay(int32 Kind)
{
	const int32 t = TribeOfKind(Kind);
	UITribe = t; UIMode = 2; Selected = INDEX_NONE; UIPanel = 0;
	ReleaseView();
	if (Time) Time->SetTimeOfDay(8.f);
	if (FrontMusic) FrontMusic->FadeOut(2.f, 0.f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetPause(false);
		if (APawn* Pn = PC->GetPawn())
		{
			FVector V = Tribes[t].Village; V.Z = GroundZ(V.X, V.Y); Pn->SetActorLocation(V);
			if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->UseFreeCamera(); CP->SetActorRotation(FRotator(0.f, 35.f, 0.f)); CP->SetZoom(2600.f, true); } // free camera: wheel down to eye level
		}
	}
	bool bSeen = false; GConfig->GetBool(TEXT("PrimalTribes"), TEXT("HowToSeen"), bSeen, GGameUserSettingsIni);
	bHowTo = !bSeen;
	if (!bSeen) { GConfig->SetBool(TEXT("PrimalTribes"), TEXT("HowToSeen"), true, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
	SocLog(t, TEXT("You take charge of the tribe."));
	GPTHasGame = 1; GPTPausePage = 0;
}

void UPTEcosystemSubsystem::SetPaused(bool bP)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetPause(bP);
	UIMode = bP ? 3 : 2;
	GPTPausePage = 0;
}

// returns true when the click was used by the front end
bool UPTEcosystemSubsystem::FrontClick(int32 Button)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (Button < 0) return false;
	{ void PTUISound(UWorld* W, int32 Kind); PTUISound(GetWorld(), 0); }
	if (UIMode == 0) { EnterMenu(); return true; }
	if (UIMode == 1)
	{
		if (MenuPage == 2) { MenuPage = 0; return true; } // controls page: any click goes back
		if (MenuPage == 0) // New, Continue, Load, Options, Credits, Quit
		{
			if (Button == 0) { if (GPTHasGame) { GPTNewGameReload = 1; UGameplayStatics::OpenLevel(GetWorld(), FName(*UGameplayStatics::GetCurrentLevelName(GetWorld()))); } else MenuPage = 1; }
			else if (Button == 1) { if (GPTHasGame) { UIMode = 2; ReleaseView(); if (FrontMusic) FrontMusic->FadeOut(1.5f, 0.f); } else if (PTHasAnySave()) PTLoadNewest(this); }
			else if (Button == 2) { if (PTHasAnySave()) MenuPage = 6; }
			else if (Button == 3) MenuPage = 4;
			else if (Button == 4) { extern void PTCreditsOpen(); PTCreditsOpen(); }
			else if (Button == 5) UKismetSystemLibrary::QuitGame(GetWorld(), PC, EQuitPreference::Quit, false);
			else if (Button >= 6 && Button <= 9) { if (GPTHasGame) { GPTNewGameReload = 1; UGameplayStatics::OpenLevel(GetWorld(), FName(*UGameplayStatics::GetCurrentLevelName(GetWorld()))); } else if (GPTStartFresh) { PickKind = Button - 6; MenuPage = 3; RandomCampSpot(TribeOfKind(PickKind)); } else StartPlay(Button - 6); }
			return true;
		}
		if (MenuPage == 4) { const int32 R = PTOptionsClick(Button, PTRowRel(GetWorld(), MenuRows, Button)); if (R == 1) MenuPage = 2; else if (R == 2) MenuPage = 0; return true; }
		if (MenuPage == 5) { MenuPage = 0; return true; }
		if (MenuPage == 6) { if (!PTLoadMenuClick(this, Button)) MenuPage = 0; return true; }
		if (MenuPage == 1) { if (Button < 4) { if (GPTStartFresh) { PickKind = Button; MenuPage = 3; RandomCampSpot(TribeOfKind(Button)); } else StartPlay(Button); } else MenuPage = 0; return true; }
		if (MenuPage == 3) // camp site + faith: 0 start here, 1 random spot, 2-4 faith, 5 back
		{
			const int32 t = TribeOfKind(PickKind);
			if (Button == 0) { if (bPickValid) { RelocateTribe(t, PickSpot); StartPlay(PickKind); } }
			else if (Button == 1) RandomCampSpot(t);
			else if (Button >= 2 && Button <= 4) SetReligion(t, Button - 2);
			else MenuPage = 1;
			return true;
		}
	}
	if (UIMode == 3)
	{
		if (GPTPausePage == 1) { const int32 R = PTOptionsClick(Button, PTRowRel(GetWorld(), MenuRows, Button)); if (R == 1) { GPTPausePage = 0; SetPaused(false); bHowTo = true; } else if (R == 2) GPTPausePage = 0; return true; }
		if (GPTPausePage == 2) { if (Button >= 0 && Button < 3) { PTSaveSlot(GPTSlotN[Button + 1]); } GPTPausePage = 0; return true; }
		if (GPTPausePage == 3) { if (Button >= 0 && Button < 4) PTLoadSlot(GPTSlotN[Button]); else GPTPausePage = 0; return true; }
		if (Button == 0) SetPaused(false);
		else if (Button == 1) GPTPausePage = 2;
		else if (Button == 2) { if (PTHasAnySave()) GPTPausePage = 3; }
		else if (Button == 3) GPTPausePage = 1;
		else if (Button == 4) { extern void PTCreditsOpen(); PTCreditsOpen(); }
		else if (Button == 5) { extern void PTIntroNotifyReplay(); SetPaused(false); PTIntroNotifyReplay(); }
		else if (Button == 6) { SetPaused(false); EnterMenu(); }
		else if (Button == 7) UKismetSystemLibrary::QuitGame(GetWorld(), PC, EQuitPreference::Quit, false);
		return true;
	}
	return false;
}

static UPTEcosystemSubsystem* FEco(UWorld* W) { return W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; }
static FAutoConsoleCommandWithWorldAndArgs GFEMode(TEXT("pt.ui.mode"), TEXT("pt.ui.mode <0 intro|1 menu|2 play|3 pause> [menu page 0 main|1 tribes|2 controls]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { extern void PTIntroDismissForAutomation(); PTIntroDismissForAutomation(); if (auto* E = FEco(W)) { const int32 M = A.Num() ? FCString::Atoi(*A[0]) : 1; if (M == 1) { E->EnterMenu(); if (A.Num() > 1) E->MenuPage = FCString::Atoi(*A[1]); } else if (M == 3) E->SetPaused(true); else if (M == 2) E->SetPaused(false); else { E->UIMode = 0; E->IntroT = 0.f; } } }));
static FAutoConsoleCommandWithWorldAndArgs GFEIntroT(TEXT("pt.intro.t"), TEXT("pt.intro.t <seconds>: jump the intro"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = FEco(W)) { E->UIMode = 0; E->IntroT = A.Num() ? FCString::Atof(*A[0]) : 0.f; } }));
static FAutoConsoleCommandWithWorldAndArgs GFEPlay(TEXT("pt.play"), TEXT("pt.play <0 Neanderthal|1 Sapiens|2 Denisovan|3 Floresiensis> [howto 0|1]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { extern void PTIntroDismissForAutomation(); PTIntroDismissForAutomation(); if (auto* E = FEco(W)) { E->StartPlay(A.Num() ? FCString::Atoi(*A[0]) : 1); if (A.Num() > 1) E->bHowTo = FCString::Atoi(*A[1]) != 0; } }));


// S4/S10: camp fires - charred-log teepee on an ash bed, glowing coals, flipbook flame cards, sparks, heat haze, flickering light, smoke
#include "Components/InstancedStaticMeshComponent.h"
static TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> GPTFireDeco;
static TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> GPTFireLogMID, GPTCoalMID;
static float GPTFireRoll = 90.f, GPTFireScale = 1.f;
static FAutoConsoleVariableRef CVPTFireRoll(TEXT("pt.fire.roll"), GPTFireRoll, TEXT("flame card roll fix (deg)"));
static FAutoConsoleVariableRef CVPTFireScale(TEXT("pt.fire.scale"), GPTFireScale, TEXT("flame card size multiplier"));
static UMaterialInterface* PTFxMat(const TCHAR* N) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/FX/S10/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); }
extern int32 GPTStartFresh;
static TArray<float> GPTFireK; // per fire: the owning tribe's build scale (Floresiensis fires are built to their size)
static void PTScaleAbout(USceneComponent* C, const FVector& Pv, float K)
{
	if (!C || K == 1.f) return;
	C->SetWorldLocation(Pv + (C->GetComponentLocation() - Pv) * K); C->SetWorldScale3D(C->GetComponentScale() * K);
}
void UPTEcosystemSubsystem::FireTick(float Dt)
{
	if (!Visuals) return;
	FireT += Dt; FireScan -= Dt;
	static const int32 NFl = 7, NSm = 4, NSp = 14, NPer = 1 + NFl + NSm + NSp + 1;
	if (FireScan <= 0.f)
	{
		FireScan = 2.f;
		TArray<FVector> P;
		auto AddP = [&P](const FVector& X) { for (const FVector& Q : P) if (FVector::DistSquared2D(Q, X) < 200.f * 200.f) return; P.Add(X); };
		for (int32 t = 0; t < Tribes.Num() && !GPTStartFresh; ++t) { FVector X = S2SitePos(t, PTB_FirePit, Tribes[t].Village + FVector(150.f, -250.f, 0)); { bool bOkF = false; const float TZ = TraceGround(X.X, X.Y, bOkF); X.Z = bOkF ? TZ : GroundZ(X.X, X.Y); } AddP(X); } // S24: real ground (the coarse grid put the Floresiensis fire 6.6 m up: the "hanging pole")
		for (const FPTSite& S : Sites) if (S.Type == PTB_FirePit && S.bDone) AddP(S.Pos);
		for (int32 t = 0; t < Tribes.Num(); ++t) for (int32 w = 0; w < 3; ++w) { FVector X = S2AltarFire(t, FVector(1e9f), w); if (X.X < 1e8f) { bool bOkF = false; const float TZ = TraceGround(X.X, X.Y, bOkF); X.Z = bOkF ? TZ : GroundZ(X.X, X.Y); AddP(X); } } // the fire before the dark altar
		{ extern TArray<FVector4> GPTPyres; const double Nw = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0; GPTPyres.RemoveAll([Nw](const FVector4& Py) { return Py.W < Nw; }); for (const FVector4& Py : GPTPyres) { FVector X(Py.X, Py.Y, Py.Z); bool bOkF = false; const float TZ = TraceGround(X.X, X.Y, bOkF); X.Z = bOkF ? TZ : GroundZ(X.X, X.Y); AddP(X); } } // 16 Dec: funeral pyres burn for a while
		for (const FPTSite& S : Sites) if ((S.Type == PTB_StoryCircle || S.Type == PTB_RitualGround) && S.bDone) { FVector X = S.Pos; bool bOkF = false; const float TZ = TraceGround(X.X, X.Y, bOkF); X.Z = bOkF ? TZ : GroundZ(X.X, X.Y); AddP(X); } // 16 Dec: the story circle and ritual ground have a lit fire
		if (P != FirePos)
		{
			for (USceneComponent* C : FireComps) if (C) C->DestroyComponent();
			FireComps.Reset(); FirePos = P;
			for (TWeakObjectPtr<UInstancedStaticMeshComponent>& D : GPTFireDeco) if (D.IsValid()) D->DestroyComponent();
			GPTFireDeco.Reset(); GPTFireLogMID.Reset(); GPTCoalMID.Reset();
			UStaticMesh* LogM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UStaticMesh* StM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/S8/stone_01.stone_01"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UStaticMesh* PlaneM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UMaterialInterface* CharM = PTFxMat(TEXT("M_PT_Charred")); UMaterialInterface* AshM = PTFxMat(TEXT("M_PT_Ash"));
			UMaterialInterface* FlipM = PTFxMat(TEXT("M_PT_FireFlip")); UMaterialInterface* SparkM = PTFxMat(TEXT("M_PT_Spark")); UMaterialInterface* HazeM = PTFxMat(TEXT("M_PT_HeatHaze"));
			UMaterialInterface* SMt = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_Smoke.M_PT_Smoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UStaticMesh* Puff = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/FX/SM_PT_SmokePuff.SM_PT_SmokePuff"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			auto NewISM = [this](UStaticMesh* Ms, UMaterialInterface* Mt, bool bShadow) {
				UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(Visuals); I->SetupAttachment(Visuals->GetRootComponent()); I->SetStaticMesh(Ms);
				I->SetMobility(EComponentMobility::Movable); I->SetCollisionEnabled(ECollisionEnabled::NoCollision); I->SetCastShadow(bShadow); if (Mt) for (int32 s = 0; s < FMath::Max(1, Ms->GetStaticMaterials().Num()); ++s) I->SetMaterial(s, Mt);
				I->RegisterComponent(); I->SetWorldTransform(FTransform::Identity); GPTFireDeco.Add(I); return I; };
			GPTFireK.SetNum(FirePos.Num());
			for (int32 f = 0; f < FirePos.Num(); ++f)
			{
				FRandomStream Rs(f * 131 + 7); const FVector Pos = FirePos[f];
				{ const int32 Tn = TribeNear(Pos); GPTFireK[f] = Tn != INDEX_NONE ? TribeBuildScale(Tn) : 1.f; extern TArray<FVector4> GPTPyres; for (const FVector4& Py : GPTPyres) if (FVector::DistSquared2D(FVector(Py.X, Py.Y, 0.f), Pos) < 150.f * 150.f) GPTFireK[f] *= 1.9f; } // a funeral pyre burns big
				const int32 FirstDeco = GPTFireDeco.Num();
				ON_SCOPE_EXIT
				{ // shrink this fire's logs, ash and coals around its centre
					const float K = GPTFireK[f]; if (K == 1.f) return;
					for (int32 d = FirstDeco; d < GPTFireDeco.Num(); ++d) if (UInstancedStaticMeshComponent* I = GPTFireDeco[d].Get())
					{
						for (int32 i = 0; i < I->GetInstanceCount(); ++i) { FTransform T; if (I->GetInstanceTransform(i, T, true)) { T.SetLocation(Pos + (T.GetLocation() - Pos) * K); T.SetScale3D(T.GetScale3D() * K); I->UpdateInstanceTransform(i, T, true, false, true); } }
						I->MarkRenderStateDirty();
					}
				};
				UStaticMesh* SphM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet); UMaterialInterface* MoundM = PTFxMat(TEXT("M_PT_AshMound"));
				if (SphM && MoundM)
				{ // S11: uneven low mound of grey-black ash: overlapping flattened blobs, highest in the middle
					UInstancedStaticMeshComponent* A = NewISM(SphM, MoundM, false);
					// S12: a low bed of ash (2-3 cm), not a dome: a thin core plus small flat patches that break up the rim
					A->AddInstance(FTransform(FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), Pos + FVector(0, 0, -1.3f), FVector(1.1f, 0.98f, 0.05f)), true);
					for (int32 b = 0; b < 11; ++b)
					{
						const float An = b * (360.f / 11.f) + Rs.FRandRange(-15.f, 15.f), R = Rs.FRandRange(30.f, 52.f);
						const FVector O = FRotator(0.f, An, 0.f).Vector() * R;
						A->AddInstance(FTransform(FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), Pos + O + FVector(0, 0, -0.8f), FVector(Rs.FRandRange(0.18f, 0.38f), Rs.FRandRange(0.14f, 0.3f), Rs.FRandRange(0.022f, 0.035f))), true);
					}
				}
				else if (PlaneM && AshM) { UInstancedStaticMeshComponent* A = NewISM(PlaneM, AshM, false); A->AddInstance(FTransform(FRotator(0.f, Rs.FRandRange(0.f, 360.f), 0.f), Pos + FVector(0, 0, 1.5f), FVector(1.7f, 1.55f, 1.f)), true); }
				if (LogM)
				{
					// S12: bark logs (the log's own bark material) with charred, glowing sleeves over their inner ends
					UMaterialInstanceDynamic* LM = CharM ? UMaterialInstanceDynamic::Create(CharM, Visuals) : nullptr;
					if (LM) { LM->SetVectorParameterValue(TEXT("FireC"), FLinearColor(Pos.X, Pos.Y, Pos.Z + 12.f, 0.f)); LM->SetScalarParameterValue(TEXT("EmberR"), 34.f); GPTFireLogMID.Add(LM); }
					UInstancedStaticMeshComponent* LI = NewISM(LogM, nullptr, true);
					UInstancedStaticMeshComponent* CI = NewISM(LogM, LM, true);
					const FVector LE = LogM->GetBounds().BoxExtent * 2.f; const float LS = 78.f / FMath::Max(1.f, LE.X);
					const float Half = 39.f;
					for (int32 l = 0; l < 7; ++l)
					{ // teepee: logs lean inward, tips crossing over the centre
						const float Yw = l * (360.f / 7.f) + Rs.FRandRange(-14.f, 14.f); const FVector Dir = FRotator(0.f, Yw, 0.f).Vector();
						const float Pt = 46.f + (l % 3) * 7.f + Rs.FRandRange(-3.f, 3.f); const float Sx = Rs.FRandRange(0.85f, 1.05f); const float Skew = ((l % 2) ? 1.f : -1.f) * Rs.FRandRange(9.f, 15.f);
						const float Hx = Half * Sx * FMath::Cos(FMath::DegreesToRadians(Pt)), Hz = Half * Sx * FMath::Sin(FMath::DegreesToRadians(Pt));
						const FRotator LR(Pt, Yw + 180.f + Skew, Rs.FRandRange(0.f, 360.f)); const FVector LC = Pos + Dir * (Hx - 3.f) + FVector(0, 0, Hz + 1.f);
						LI->AddInstance(FTransform(LR, LC, FVector(LS * Sx, LS * 0.62f, LS * 0.62f)), true);
						// charred sleeve: last 40% of the log toward the fire (the log's +X end points at the centre), a hair thicker
						CI->AddInstance(FTransform(LR, LC + LR.Vector() * (Half * Sx * 0.62f), FVector(LS * Sx * 0.4f, LS * 0.65f, LS * 0.65f)), true);
					}
					for (int32 l = 0; l < 3; ++l)
					{ // a few half-burnt logs fallen loose into the coals
						const float Yw = Rs.FRandRange(0.f, 360.f); const FVector Dir = FRotator(0.f, Yw, 0.f).Vector();
						CI->AddInstance(FTransform(FRotator(Rs.FRandRange(-6.f, -2.f), Yw + 180.f + Rs.FRandRange(-30.f, 30.f), Rs.FRandRange(0.f, 360.f)), Pos + Dir * 36.f + FVector(0, 0, 5.f), FVector(LS * Rs.FRandRange(0.5f, 0.7f), LS * 0.6f, LS * 0.6f)), true);
					}
				}
				if (StM && CharM)
				{ // coals: charred lumps glowing in the ash
					UMaterialInstanceDynamic* CoalM = UMaterialInstanceDynamic::Create(CharM, Visuals); // coals glow all over, not just near the centre
					if (CoalM) { CoalM->SetVectorParameterValue(TEXT("FireC"), FLinearColor(Pos.X, Pos.Y, Pos.Z, 0.f)); CoalM->SetScalarParameterValue(TEXT("EmberR"), 400.f); GPTCoalMID.Add(CoalM); }
					UInstancedStaticMeshComponent* EI = NewISM(StM, CoalM ? (UMaterialInterface*)CoalM : CharM, false);
					const float ES = 10.f / FMath::Max(1.f, StM->GetBounds().BoxExtent.GetMax() * 2.f);
					UInstancedStaticMeshComponent* BI = NewISM(StM, CharM, false); // cold charcoal bits further out
					for (int32 e = 0; e < 40; ++e)
					{
						const float R = e < 18 ? Rs.FRandRange(0.f, 34.f) : Rs.FRandRange(30.f, 58.f), An = Rs.FRandRange(0.f, 2.f * PI);
						(e < 18 ? EI : BI)->AddInstance(FTransform(FRotator(Rs.FRandRange(0.f, 360.f), Rs.FRandRange(0.f, 360.f), 0.f), Pos + FVector(FMath::Cos(An) * R, FMath::Sin(An) * R, 1.2f), FVector(ES * Rs.FRandRange(0.5f, 1.3f)) * FVector(1.f, 1.f, 0.6f)), true);
					}
				}
			}
			for (const FVector& Pos : FirePos)
			{
				UPointLightComponent* L = NewObject<UPointLightComponent>(Visuals);
				L->SetupAttachment(Visuals->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
				L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(60.f); L->SetLightColor(FLinearColor(1.f, 0.48f, 0.15f));
				L->SetAttenuationRadius(1800.f); L->SetCastShadows(false); L->SetSourceRadius(25.f); L->RegisterComponent(); L->SetWorldLocation(Pos + FVector(0, 0, 70.f));
				FireComps.Add(L);
				for (int32 k = 1; k < NPer; ++k)
				{
					const bool bFl = k <= NFl, bSm = k > NFl && k <= NFl + NSm, bHz = k == NPer - 1;
					UStaticMesh* Ms = bSm ? Puff : PlaneM; UMaterialInterface* Mt = bFl ? FlipM : bSm ? SMt : bHz ? HazeM : SparkM;
					if (!Ms || !Mt) { FireComps.Add(nullptr); continue; }
					UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Visuals);
					C->SetupAttachment(Visuals->GetRootComponent()); C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(Ms);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); C->SetCullDistance(14000.f);
					if (bFl || bSm) { UMaterialInstanceDynamic* MD = UMaterialInstanceDynamic::Create(Mt, C); C->SetMaterial(0, MD); } else C->SetMaterial(0, Mt);
					C->RegisterComponent(); FireComps.Add(C);
				}
			}
		}
	}
	const float H = Time ? Time->GetTimeOfDay() : 12.f; const bool bNight = H < 6.5f || H > 18.5f;
	for (TWeakObjectPtr<UMaterialInstanceDynamic>& LM : GPTFireLogMID) if (LM.IsValid())
		LM->SetScalarParameterValue(TEXT("EmberGlow"), (bNight ? 2.2f : 1.6f) * (0.8f + 0.2f * FMath::Sin(FireT * 2.3f) * FMath::Sin(FireT * 3.7f + 1.f)));
	for (TWeakObjectPtr<UMaterialInstanceDynamic>& CM : GPTCoalMID) if (CM.IsValid())
		CM->SetScalarParameterValue(TEXT("EmberGlow"), (bNight ? 9.f : 5.f) * (0.75f + 0.25f * FMath::Sin(FireT * 1.7f + 0.5f) * FMath::Sin(FireT * 2.9f)));
	for (int32 f = 0; f < FirePos.Num(); ++f)
	{
		const FVector Pos = FirePos[f]; const float ph0 = f * 1.7f;
		const bool bNear = FVector::DistSquared(Pos, CamPos) < 16000.f * 16000.f;
		FVector ToCam = CamPos - Pos; ToCam.Z = 0.f; ToCam = ToCam.GetSafeNormal(); if (ToCam.IsNearlyZero()) ToCam = FVector::ForwardVector;
		// Plane mesh normal is +Z: stand it up facing the camera with its X axis pointing down so the flame's base (texture bottom) sits on the logs
		const FRotator Face = (FRotationMatrix::MakeFromZX(ToCam, FVector(0, 0, -1)).ToQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(GPTFireRoll))).Rotator();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, ToCam);
		for (int32 k = 0; k < NPer; ++k)
		{
			USceneComponent* C = FireComps.IsValidIndex(f * NPer + k) ? FireComps[f * NPer + k].Get() : nullptr; if (!C) continue;
			C->SetVisibility(bNear);
			if (k == 0)
			{
				UPointLightComponent* L = Cast<UPointLightComponent>(C);
				const float fl = 0.72f + 0.14f * FMath::Sin(FireT * 13.f + ph0) + 0.09f * FMath::Sin(FireT * 29.f + ph0 * 2.f) + 0.05f * FMath::Sin(FireT * 47.f);
				L->SetIntensity(70.f * fl); L->SetWorldLocation(Pos + FVector(3.f * FMath::Sin(FireT * 7.f), 3.f * FMath::Cos(FireT * 9.f), 110.f + 6.f * fl)); continue;
			}
			UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C); if (!M) continue;
			if (k <= NFl)
			{ // flipbook flame cards: a tall central tongue and four smaller ones, each on its own frame and rate
				const int32 i = k - 1;
				static const float CH[7] = { 1.15f, 0.8f, 0.72f, 0.6f, 0.55f, 0.42f, 0.38f }, CW[7] = { 0.5f, 0.38f, 0.36f, 0.32f, 0.3f, 0.26f, 0.24f }, CL[7] = { 0.f, -11.f, 12.f, -21.f, 22.f, -6.f, 7.f }, CD[7] = { 0.f, 4.f, -3.f, -8.f, 6.f, 14.f, -14.f };
				const float Ht = CH[i] * (0.9f + 0.1f * FMath::Sin(FireT * (3.f + i) + i)) * GPTFireScale, Wd = CW[i] * GPTFireScale;
				const FVector At = Pos + Side * CL[i] + ToCam * CD[i] + FVector(0, 0, 4.f + Ht * 50.f);
				M->SetWorldTransform(FTransform(Face, At, FVector(Wd, Ht, 1.f)));
				if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0)))
				{
					const int32 Fr = ((int32)(FireT * (22.f + i * 3.f)) + i * 13 + f * 7) & 63;
					D->SetScalarParameterValue(TEXT("FX"), (float)(Fr % 8)); D->SetScalarParameterValue(TEXT("FY"), (float)(Fr / 8));
					D->SetScalarParameterValue(TEXT("Glow"), (bNight ? 2.6f : 5.f) * (0.85f + 0.15f * FMath::Sin(FireT * 11.f + i)));
				}
			}
			else if (k <= NFl + NSm)
			{
				const int32 i = k - NFl - 1; const float life = 6.f; const float ph = FMath::Fmod(FireT + i * life / 4.f + ph0, life) / life;
				const float s = 0.25f + 0.9f * ph;
				const FVector Drift = FVector(0.6f, 0.35f, 0.f) * (ph * ph * 260.f);
				M->SetWorldTransform(FTransform(FRotator::ZeroRotator, Pos + Drift * 0.6f + FVector(0, 0, 120.f + ph * 380.f), FVector(s)));
				if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0))) D->SetScalarParameterValue(TEXT("Op"), 0.10f * (1.f - ph) * FMath::Min(1.f, ph * 5.f));
				M->SetVisibility(bNear && !bNight);
			}
			else if (k < NPer - 1)
			{ // sparks: hot specks that rise, wander and wink out
				const int32 i = k - NFl - NSm - 1; const float life = 1.4f + 0.5f * FMath::Frac(i * 0.37f);
				const float tt = FireT + i * 0.41f + ph0; const float ph = FMath::Fmod(tt, life) / life; const int32 cyc = (int32)(tt / life);
				FRandomStream Rs(cyc * 97 + i * 13 + f);
				const FVector Dir(Rs.FRandRange(-1.f, 1.f), Rs.FRandRange(-1.f, 1.f), 0.f);
				const FVector Wob(FMath::Sin(tt * 9.f + i) * 6.f, FMath::Cos(tt * 7.f + i) * 6.f, 0.f);
				const float sz = 0.035f * (1.f - ph * 0.7f) * (Rs.FRand() < 0.3f ? 1.6f : 1.f);
				M->SetWorldTransform(FTransform(Face, Pos + FVector(0, 0, 40.f + ph * Rs.FRandRange(180.f, 320.f)) + Dir * (10.f + ph * 50.f) + Wob * ph, FVector(sz)));
				M->SetVisibility(bNear && ph < 0.92f);
			}
			else
			{ // heat haze card above the flames
				M->SetWorldTransform(FTransform(Face, Pos + ToCam * 10.f + FVector(0, 0, 150.f * GPTFireScale), FVector(1.2f, 1.8f, 1.f) * GPTFireScale));
			}
			PTScaleAbout(M, Pos, GPTFireK.IsValidIndex(f) ? GPTFireK[f] : 1.f); // flames, smoke and sparks at the fire's size
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GFETod(TEXT("pt.tod"), TEXT("pt.tod <hours>: set the time of day"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (W) if (UPTTimeSubsystem* T = W->GetSubsystem<UPTTimeSubsystem>()) T->SetTimeOfDay(A.Num() ? FCString::Atof(*A[0]) : 12.f); }));
static FAutoConsoleCommandWithWorldAndArgs GFEArt(TEXT("pt.view.art"), TEXT("pt.view.art <tribe index> [dist] [height] [yaw offset]: look at the first rock-art slab"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = FEco(W)) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; if (!E->GetTribes().IsValidIndex(t)) return;
		const FVector V = E->GetTribes()[t].Village; FVector P = V + FVector(FMath::Cos(2.4f), FMath::Sin(2.4f), 0) * 2300.f;
		const float Yaw = FMath::RadiansToDegrees(2.4f) + 180.f + (A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f);
		E->ViewPointAt(P, A.Num() > 1 ? FCString::Atof(*A[1]) : 700.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 180.f, Yaw, 120.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GFECult(TEXT("pt.view.culture"), TEXT("pt.view.culture <tribe index> [dist] [height] [yaw]: look at the camp totem / trophies"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = FEco(W)) { const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; if (!E->GetTribes().IsValidIndex(t)) return;
		const FVector P = E->GetTribes()[t].Village + FVector(300.f, -100.f, 0.f);
		E->ViewPointAt(P, A.Num() > 1 ? FCString::Atof(*A[1]) : 1500.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 450.f, A.Num() > 3 ? FCString::Atof(*A[3]) : 200.f, 150.f); } }));
static FAutoConsoleCommandWithWorldAndArgs GFEEdge(TEXT("pt.edgepan"), TEXT("pt.edgepan <0|1>: screen-edge camera panning"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (W) if (APlayerController* PC = W->GetFirstPlayerController()) if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(PC->GetPawn())) CP->bEdgePan = A.Num() ? FCString::Atoi(*A[0]) != 0 : true; }));

// ===================== S31 save / load (slots + autosave). Core state: time, resources, tribe progress, every person (names incl. renames, jobs, needs, age, family), buildings, dogs (+ names), job orders
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "PTSettlementResourceSubsystem.h"
extern TMap<int32, uint8> GPTPinJob; extern int32 GPTJobAdj[8][12];
TMap<int32, FString> GPTDogNames;
static const int32 PTSaveMagic = 0x50545331, PTSaveVer = 4;
static FString PTSavePath(const FString& Slot) { return FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".ptsav")); }
FString PTSaveInfo(const FString& Slot) // "Sapiens - Day 12, Year 1 - 14 Dec 11:20" or empty
{
	TArray<uint8> B; if (!FFileHelper::LoadFileToArray(B, *PTSavePath(Slot))) return FString();
	FMemoryReader R(B); int32 Mg = 0, Ve = 0; FString Info; R << Mg << Ve; if (Mg != PTSaveMagic) return FString(); R << Info; return Info;
}
bool PTHasAnySave() { static const TCHAR* S[] = { TEXT("autosave"), TEXT("slot1"), TEXT("slot2"), TEXT("slot3") }; for (const TCHAR* X : S) if (IFileManager::Get().FileExists(*PTSavePath(X))) return true; return false; }
bool PTCanSave() { return true; }
FString PTNewestSave() { FString Best; FDateTime BT = FDateTime::MinValue(); static const TCHAR* S[] = { TEXT("autosave"), TEXT("slot1"), TEXT("slot2"), TEXT("slot3") };
	for (const TCHAR* X : S) { const FDateTime T = IFileManager::Get().GetTimeStamp(*PTSavePath(X)); if (T > BT && IFileManager::Get().FileExists(*PTSavePath(X))) { BT = T; Best = X; } } return Best; }

template <typename AR> static void PTSerAll(UPTEcosystemSubsystem* E, AR& A, TArray<FPTAgent>& Ag, TArray<FPTSoc>& So, TArray<FPTTribeState>& Tr, TArray<FPTTribeSoc>& TS, TArray<FPTSite>& Si, TArray<FPTDog>& Do, int32* Rel, int32& UITribe, bool bLoading)
{
	// people
	int32 N = Ag.Num(); A << N;
	if (bLoading)
	{
		if (N < 0 || N > 20000) { A.SetError(); return; }
		Ag.SetNum(N); So.SetNum(N); // shrink or grow so leftover agents from the previous session cannot keep simulating
	}
	for (int32 i = 0; i < N; ++i)
	{
		FPTAgent& G = Ag[i]; int32 Sp = G.Species; int8 Tb = G.Tribe; uint8 Ro = G.Role; bool bAl = G.bAlive, bF = G.bFemale, bC = G.bCaptive;
		A << Sp << Tb << Ro << bAl << G.Pos << G.Yaw << G.Hunger << G.Thirst << G.Energy << G.Health << G.AgeDays << G.LifeDays << bF << G.Mate << G.Mother << G.Pregnant << bC << G.Wounds << G.Carry;
		A << G.Genes.Size << G.Genes.Strength << G.Genes.Speed << G.Genes.Fertility; for (int32 k = 0; k < 4; ++k) A << G.TribeMix[k];
		if (bLoading)
		{
			G.Species = Sp; G.Tribe = Tb; G.Role = Ro; G.bAlive = bAl; G.bFemale = bF; G.bCaptive = bC;
			G.Target = G.Pos; G.TargetAgent = INDEX_NONE; G.TargetCarcass = INDEX_NONE; G.Speed = 0.f;
			G.Person = INDEX_NONE; G.Creature = INDEX_NONE; G.Group = INDEX_NONE; G.State = EPTCreatureState::Wander; G.StateTime = 0.f;
			if (!E->GetSpeciesData(Sp)) G.bAlive = false;
		}
		FPTSoc& S = So[i]; uint8 Jb = (uint8)S.Job, Mj = (uint8)S.MentorJob;
		A << S.bInit << S.bWasAlive << S.Name << Jb << Mj << S.Respect << S.Morale << S.Story << S.Father << S.Injury << S.InjuryDays << S.Mentor; for (int32 k = 0; k < 12; ++k) A << S.Skill[k];
		if (bLoading)
		{
			S.Job = (EPTJob)Jb; S.MentorJob = (EPTJob)Mj; S.bAnnounced = true; S.SocAct = 0; S.Gath = 0; S.SocWith = INDEX_NONE; S.Site = INDEX_NONE;
			S.Ritual = 0; S.Friend = INDEX_NONE; S.CourtWith = INDEX_NONE; S.Court = 0; S.SocLeft = 0.f;
			S.CaptiveStatus = G.bCaptive ? EPTCaptiveStatus::Captive : EPTCaptiveStatus::Free;
			if (E->FamChild(i)) { S.Injury = 0; S.InjuryDays = 0.f; G.bCaptive = false; S.CaptiveStatus = EPTCaptiveStatus::Free; }
		}
	}
	// tribes
	int32 NT = TS.Num(); A << NT;
	if (bLoading)
	{
		if (NT < 0 || NT > 16) { A.SetError(); return; }
		if (TS.Num() < NT) TS.SetNum(NT);
		if (Tr.Num() < NT) Tr.SetNum(NT);
	}
	NT = FMath::Min(NT, TS.Num());
	for (int32 t = 0; t < NT; ++t)
	{
		FPTTribeSoc& T = TS[t]; A << T.Era << T.Tech << T.Chief << T.Huts << T.Pop << T.Kids << T.Knowledge << T.Morale << T.Warmth << T.Tools << T.Clothing << T.Herbs << T.Faith << T.Dogs << T.Art << T.bHutPaid << T.HutStep << T.HutProg << T.Chronicle << T.Spirit << T.CustomClanName;
		if (Tr.IsValidIndex(t)) { FPTTribeState& R = Tr[t]; A << R.Village << R.Births << R.Deaths << R.Burials; for (int32 k = 0; k < 4; ++k) A << R.Relation[k]; }
		if (t < 4) A << Rel[t];
		for (int32 j = 0; j < 12; ++j) A << GPTJobAdj[t][j];
		// resources
		UPTSettlementResourceSubsystem* Res = E->GetRes(); const ETribe Et = Tr.IsValidIndex(t) ? Tr[t].Tribe : ETribe::Sapiens;
		for (int32 r = 0; r < 12; ++r) { int32 V = Res ? Res->GetAmount(Et, (EResourceType)r) : 0; A << V;
			if (bLoading && Res) { const int32 C = Res->GetAmount(Et, (EResourceType)r); if (V > C) Res->AddResource(Et, (EResourceType)r, V - C); else if (V < C) Res->RemoveResource(Et, (EResourceType)r, C - V); } }
	}
	// buildings
	int32 NS = Si.Num(); A << NS; if (bLoading) Si.SetNum(NS);
	for (FPTSite& S : Si) A << S.Tribe << S.Type << S.Pos << S.Yaw << S.Progress << S.bDone << S.Got << S.bWaiting << S.Stage;
	// dogs
	int32 ND = Do.Num(); A << ND; if (bLoading) Do.SetNum(ND);
	for (FPTDog& D : Do) { A << D.Tribe << D.Follow << D.Pos << D.Yaw << D.Age << D.bAlive; if (bLoading) D.Target = D.Pos; }
	A << GPTDogNames << GPTPinJob << UITribe;
}
bool UPTEcosystemSubsystem::PTSaveSlot(const FString& Slot)
{
	FBufferArchive B; int32 Mg = PTSaveMagic, Ve = PTSaveVer; B << Mg << Ve;
	const int32 t = UITribe; static const TCHAR* TN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
	FString Info = FString::Printf(TEXT("%s - Day %d, Year %d - %s"), Tribes.IsValidIndex(t) ? TN[FMath::Clamp((int32)Tribes[t].Tribe, 0, 3)] : TEXT("?"), Time ? Time->GetDayIndex() + 1 : 0, Time ? Time->GetYear() : 1, *FDateTime::Now().ToString(TEXT("%d %b %H:%M")));
	B << Info;
	float ToD = Time ? Time->GetTimeOfDay() : 9.f; int32 Day = Time ? Time->GetDayIndex() : 0, Yr = Time ? Time->GetYear() : 1; uint8 Se = Time ? (uint8)Time->GetSeason() : 1;
	B << ToD << Day << Yr << Se;
	PTSerAll(this, B, Agents, Soc, Tribes, TSoc, Sites, Dogs, Religion, UITribe, false);
	int32 SmN = TSoc.Num(); B << SmN;
	for (int32 k = 0; k < SmN; ++k) { B << TSoc[k].StarMetalOre << TSoc[k].StarMetalWeapons << TSoc[k].TribeToolTier; }
	B << bMeteorActive << MeteorCraterPos << MeteorOreRemaining;
	for (int32 k = 0; k < SmN; ++k) { B << TSoc[k].ActiveAncestralBoon << TSoc[k].FestivalDaysLeft << TSoc[k].LastFestivalKind; }
	for (int32 k = 0; k < SmN; ++k) { B << TSoc[k].SickCount << TSoc[k].CuredCount << TSoc[k].HonoredDead << TSoc[k].RemediesBrewed; }
	const bool bOk = FFileHelper::SaveArrayToFile(B, *PTSavePath(Slot));
	UE_LOG(LogTemp, Log, TEXT("[PTSave] %s %s (%d bytes)"), *Slot, bOk ? TEXT("saved") : TEXT("FAILED"), B.Num());
	return bOk;
}
bool UPTEcosystemSubsystem::PTLoadSlot(const FString& Slot)
{
	TArray<uint8> Bytes; if (!FFileHelper::LoadFileToArray(Bytes, *PTSavePath(Slot))) return false;
	FMemoryReader R(Bytes); int32 Mg = 0, Ve = 0; FString Info; R << Mg << Ve; if (Mg != PTSaveMagic || Ve < 1 || Ve > PTSaveVer) return false; R << Info;
	float ToD = 9.f; int32 Day = 0, Yr = 1; uint8 Se = 1; R << ToD << Day << Yr << Se;
	if (Time)
	{
		if (FIntProperty* P = FindFProperty<FIntProperty>(Time->GetClass(), TEXT("DayIndex"))) P->SetPropertyValue_InContainer(Time, Day);
		if (FIntProperty* P = FindFProperty<FIntProperty>(Time->GetClass(), TEXT("Year"))) P->SetPropertyValue_InContainer(Time, Yr);
		if (FProperty* P = Time->GetClass()->FindPropertyByName(TEXT("Season"))) *P->ContainerPtrToValuePtr<uint8>(Time) = Se;
		Time->SetTimeOfDay(ToD);
	}
	PTSerAll(this, R, Agents, Soc, Tribes, TSoc, Sites, Dogs, Religion, UITribe, true);
	int32 SmN = TSoc.Num();
	if (Ve >= 2 && !R.IsError()) {
		R << SmN;
		for (int32 k = 0; k < SmN; ++k) { int32 Ore = 0, Wep = 0; uint8 Tier = 0; R << Ore << Wep << Tier; if (TSoc.IsValidIndex(k)) { TSoc[k].StarMetalOre = Ore; TSoc[k].StarMetalWeapons = Wep; TSoc[k].TribeToolTier = Tier; } }
		R << bMeteorActive << MeteorCraterPos << MeteorOreRemaining;
	}
	if (Ve >= 3 && !R.IsError()) {
		for (int32 k = 0; k < SmN; ++k) { uint8 Bn = 0, Fk = 0; float Fd = 0.f; R << Bn << Fd << Fk; if (TSoc.IsValidIndex(k)) { TSoc[k].ActiveAncestralBoon = Bn; TSoc[k].FestivalDaysLeft = Fd; TSoc[k].LastFestivalKind = Fk; } }
	}
	if (Ve >= 4 && !R.IsError()) {
		for (int32 k = 0; k < SmN; ++k) { int32 Sk = 0, Cu = 0, Hd = 0, Rb = 0; R << Sk << Cu << Hd << Rb; if (TSoc.IsValidIndex(k)) { TSoc[k].SickCount = Sk; TSoc[k].CuredCount = Cu; TSoc[k].HonoredDead = Hd; TSoc[k].RemediesBrewed = Rb; } }
	}
	if (R.IsError()) { UE_LOG(LogTemp, Warning, TEXT("[PTSave] %s read error"), *Slot); return false; }
	// drop transient play-state that is not in the v4 blob, then rebind pooled actors from the loaded agents
	Selected = INDEX_NONE; SelSet.Reset(); PlaceType = -1; FollowAgent = INDEX_NONE;
	{ extern bool GPTJobPick, GPTChronOpen, GPTJobsOpen, GPTDemolish; extern int32 GPTSelDog; GPTJobPick = false; GPTChronOpen = false; GPTJobsOpen = false; GPTDemolish = false; GPTSelDog = INDEX_NONE; }
	Orders.Reset(); Fetch.Reset(); HutFetch.Reset(); HutCrew.Reset(); EatUntil.Reset(); MealHeld.Reset();
	Trips.Reset(); Allies.Reset(); Posed.Reset(); Scripted.Reset(); Paths.Reset();
	ClearInspectObj(); bPhotoMode = false; SquadMode = 0; SquadFormation = 0; UIPanel = 0;
	SelSite = INDEX_NONE; SelStore = INDEX_NONE; InspectObj.bActive = false;
	bMigratePickMode = false; bDragBox = false; HoverOrder = -1;
	ActiveCaravan = FPTCaravan(); ActiveDisaster = 0; DisasterTimeLeft = 0.f; QuakeShakeLeft = 0.f;
	bDuelActive = false; DuelTimeLeft = 0.f; bFestivalActive = false; FestivalAnimTimeLeft = 0.f;
	for (FPTStore& St : Stores) St.bClaimed = false;
	for (FPTTribeSoc& TS : TSoc)
	{
		TS.Ritual = 0; TS.RitualLeft = 0.f; TS.RitualClock = 0.f; TS.RitualVictim = INDEX_NONE; TS.bVictimDone = false;
		TS.Gather = 0; TS.GatherLeft = 0.f; TS.GatherClock = 0.f; TS.GatherLead = INDEX_NONE; TS.GatherN = 0;
		TS.ActiveOmen = 0; TS.OmenDaysLeft = 0.f; TS.ActiveBuff = 0; TS.ActiveBuffDaysLeft = 0.f;
	}
	for (APTPerson* Pp : PersonPool) if (Pp) { Pp->AgentIndex = INDEX_NONE; Pp->SetActorHiddenInGame(true); }
	for (APTCreature* Cr : CreaturePool) if (Cr) { Cr->AgentIndex = INDEX_NONE; Cr->SetActorHiddenInGame(true); }
	CorpsePersons.Reset();
	FreeAgents.Reset(); for (int32 i = 0; i < Agents.Num(); ++i) if (!Agents[i].bAlive) FreeAgents.Add(i);
	AdvInit();
	{
		const float Mat = (HumanSpecies != INDEX_NONE && Species.IsValidIndex(HumanSpecies) && Species[HumanSpecies]) ? FMath::Max(1.f, Species[HumanSpecies]->MaturityDays) : 100.f;
		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			if (Agents[i].bAlive && Agents[i].Species == HumanSpecies && (Agents[i].AgeDays < Mat || FamChild(i)))
			{
				if (Agents[i].bCaptive) { Agents[i].bCaptive = false; CaptiveFrom.Remove(i); }
				if (Soc.IsValidIndex(i)) { Soc[i].CaptiveStatus = EPTCaptiveStatus::Free; Soc[i].Injury = 0; Soc[i].InjuryDays = 0.f; }
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[PTSave] %s loaded sanitize childViolations=%d"), *Slot, VerifyNoChildCaptives());
	bHutsDirty = true; S2RebuildSites();
	UE_LOG(LogTemp, Log, TEXT("[PTSave] %s loaded: %s"), *Slot, *Info);
	// into play at the loaded tribe's camp
	UIMode = 2; GPTHasGame = 1; GPTPausePage = 0; ReleaseView(); if (FrontMusic) FrontMusic->FadeOut(1.5f, 0.f);
	if (UWorld* Wld = GetWorld()) if (APlayerController* PC = Wld->GetFirstPlayerController()) { PC->SetPause(false); if (APawn* Pn = PC->GetPawn()) if (Tribes.IsValidIndex(UITribe)) { FVector V = Tribes[UITribe].Village; V.Z = GroundZ(V.X, V.Y); Pn->SetActorLocation(V); if (APTRTSCameraPawn* CP = Cast<APTRTSCameraPawn>(Pn)) { CP->SetActorRotation(FRotator(0.f, 35.f, 0.f)); CP->SetZoom(2600.f, true); } } }
	return true;
}
static FAutoConsoleCommandWithWorldAndArgs GPTSaveCmd(TEXT("pt.save"), TEXT("pt.save <slot>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (W) if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->PTSaveSlot(A.Num() ? A[0] : FString(TEXT("slot1"))); }));
static FAutoConsoleCommandWithWorldAndArgs GPTLoadCmd(TEXT("pt.load"), TEXT("pt.load <slot>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (W) if (auto* E = W->GetSubsystem<UPTEcosystemSubsystem>()) E->PTLoadSlot(A.Num() ? A[0] : FString(TEXT("slot1"))); }));

static FAutoConsoleCommand GPTOptClickCmd(TEXT("pt.ui.optclick"), TEXT("pt.ui.optclick <row> [rel]: click an options row (tests)"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (!A.Num()) return; PTOptionsClick(FCString::Atoi(*A[0]), A.Num() > 1 ? FCString::Atof(*A[1]) : -1.f);
	UGameUserSettings* U = UGameUserSettings::GetGameUserSettings(); UE_LOG(LogTemp, Log, TEXT("[PTOpt] row %s -> preset %s | res %s | mode %s | shadows %s | view %s | aa %s"), *A[0], *PTOptValue(0), *PTOptValue(1), *PTOptValue(2), *PTOptValue(6), *PTOptValue(7), *PTOptValue(5)); }));
static FAutoConsoleCommandWithWorldAndArgs GPTOptionsDemoCmd(TEXT("pt.options.demo"), TEXT("Open expanded per-option graphics settings overlay without pausing simulation"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (auto* E = FEco(W)) { PTOptLoad(); PTOptApply(); E->UIMode = 3; GPTPausePage = 1; UE_LOG(LogTemp, Log, TEXT("[PTOptions] demo opened (Shadows=%s Foliage=%s PostProcess=%s Effects=%s ViewDist=%s AA=%s)"), *PTOptValue(6), *PTOptValue(7), *PTOptValue(8), *PTOptValue(9), *PTOptValue(10), *PTOptValue(11)); } }));
static FAutoConsoleCommand GPTOptDumpCmd(TEXT("pt.ui.optdump"), TEXT("log current options"), FConsoleCommandDelegate::CreateLambda([]() { PTOptLoad(); UE_LOG(LogTemp, Log, TEXT("[PTOpt] now preset %s | res %s | mode %s | shadows %s | view %s | aa %s | sg.Shadow %d"), *PTOptValue(0), *PTOptValue(1), *PTOptValue(2), *PTOptValue(6), *PTOptValue(7), *PTOptValue(5), IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"))->GetInt()); }));
