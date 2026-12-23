// Stone Age intro sequence and credits screen. Procedural Canvas drawing only (no extra .uasset imports).
#include "PTHUD.h"
#include "PTEcosystemSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreMisc.h"
#include "UObject/UObjectGlobals.h"

bool GPTIntroOpen = false;
bool GPTCreditsOpen = false;
bool GPTIntroHoldBeat = false;
int32 GPTIntroBeat = 0;
float GPTIntroT = 0.f;
float GPTCreditsScroll = 0.f;
float GPTCreditsContentH = 0.f;
float GPTCreditsViewH = 0.f;
bool GPTCreditsHoverBody = false;
static bool GPTIntroReturnMenu = false;
static bool GPTIntroPlayedLaunch = false;
static double GPTIntroLastReal = -1.0;
static double GPTCreditsLastReal = -1.0;

static const float GPTIntroBeatDur = 4.8f;
static const float GPTIntroFade = 0.70f;
static const int32 GPTIntroSkipId = 380;
static const int32 GPTCreditsCloseId = 381;
static const int32 GPTIntroSwallowId = 382;
static const int32 GPTCreditsSwallowId = 383;

void PTIntroClose();
void PTCreditsClose();
void PTIntroOpen(int32 BeatHold);
void PTCreditsOpen();
void PTIntroDismissForAutomation();
bool PTIntroIsOpen() { return GPTIntroOpen; }
bool PTCreditsIsOpen() { return GPTCreditsOpen; }

static UFont* GPTIntroFont(int32 Which)
{
	static UFont* F[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
	Which = FMath::Clamp(Which, 0, 4);
	if (F[Which]) return F[Which];
	static const TCHAR* N[5] = { TEXT("FF_SourceSans3_Semibold"), TEXT("FF_SourceSans3_Semibold"), TEXT("FF_Cinzel_Bold"), TEXT("FF_Cinzel_Black"), TEXT("FF_SourceSans3_Regular") };
	static const TCHAR* Fb[5] = { TEXT("FF_AlegreyaSans"), TEXT("FF_AlegreyaSansBold"), TEXT("FF_Cinzel"), TEXT("FF_Cinzel"), TEXT("FF_AlegreyaSans") };
	UFontFace* Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/Fonts/%s.%s"), N[Which], N[Which]), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Face) Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/Fonts/%s.%s"), Fb[Which], Fb[Which]), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Face) return GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* Fn = NewObject<UFont>(GetTransientPackage());
	Fn->AddToRoot();
	Fn->FontCacheType = EFontCacheType::Runtime;
	Fn->LegacyFontSize = 24;
	Fn->CompositeFont.DefaultTypeface.Fonts.Add(FTypefaceEntry(TEXT("Regular")));
	Fn->CompositeFont.DefaultTypeface.Fonts[0].Font = FFontData(Face);
	F[Which] = Fn;
	return Fn;
}

static FVector2D GPTIntroTextSize(AHUD& H, const FString& S, float Sc, int32 Font)
{
	float W = 0.f, Hh = 0.f;
	H.GetTextSize(S, W, Hh, GPTIntroFont(Font), Sc);
	return FVector2D(W, Hh);
}

static void GPTIntroText(AHUD& H, const FString& S, float X, float Y, float Sc, const FLinearColor& C, int32 Font, int32 Align)
{
	if (S.IsEmpty()) return;
	if (Align)
	{
		const float W = GPTIntroTextSize(H, S, Sc, Font).X;
		X -= Align == 1 ? W * 0.5f : W;
	}
	H.DrawText(S, FLinearColor(0.f, 0.f, 0.f, 0.70f * C.A), X + 1.5f, Y + 2.f, GPTIntroFont(Font), Sc, false);
	H.DrawText(S, C, X, Y, GPTIntroFont(Font), Sc, false);
}

static FString GPTIntroClip(AHUD& H, const FString& S, float W, float Sc, int32 Font)
{
	if (S.IsEmpty() || W <= 4.f || GPTIntroTextSize(H, S, Sc, Font).X <= W) return S;
	FString Out = S;
	while (Out.Len() > 1 && GPTIntroTextSize(H, Out + TEXT("..."), Sc, Font).X > W) Out.LeftChopInline(1);
	return Out + TEXT("...");
}

static void GPTIntroWrapLines(AHUD& H, const FString& S, float W, float Sc, int32 Font, TArray<FString>& Out)
{
	TArray<FString> Wd;
	S.ParseIntoArray(Wd, TEXT(" "), true);
	FString Ln;
	for (int32 i = 0; i < Wd.Num(); ++i)
	{
		FString Piece = GPTIntroTextSize(H, Wd[i], Sc, Font).X > W ? GPTIntroClip(H, Wd[i], W, Sc, Font) : Wd[i];
		const FString Try = Ln.IsEmpty() ? Piece : Ln + TEXT(" ") + Piece;
		if (GPTIntroTextSize(H, Try, Sc, Font).X <= W || Ln.IsEmpty()) { Ln = Try; continue; }
		Out.Add(Ln);
		Ln = Piece;
	}
	if (!Ln.IsEmpty()) Out.Add(Ln);
}

static void GPTIntroHit(float X, float Y, float W, float Hh, int32 Id)
{
	extern TArray<FBox2D> GPTUIRects;
	extern TArray<int32> GPTUIIds;
	GPTUIRects.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + Hh)));
	GPTUIIds.Add(Id);
}

static bool GPTIntroHot(float X, float Y, float W, float Hh)
{
	extern float GPTUIMX, GPTUIMY;
	return GPTUIMX >= X && GPTUIMX <= X + W && GPTUIMY >= Y && GPTUIMY <= Y + Hh;
}

static void GPTIntroCorners(AHUD& H, float X, float Y, float W, float Hh, float Len, float Th, const FLinearColor& C)
{
	H.DrawLine(X, Y, X + Len, Y, C, Th);
	H.DrawLine(X, Y, X, Y + Len, C, Th);
	H.DrawLine(X + W, Y, X + W - Len, Y, C, Th);
	H.DrawLine(X + W, Y, X + W, Y + Len, C, Th);
	H.DrawLine(X, Y + Hh, X + Len, Y + Hh, C, Th);
	H.DrawLine(X, Y + Hh, X, Y + Hh - Len, C, Th);
	H.DrawLine(X + W, Y + Hh, X + W - Len, Y + Hh, C, Th);
	H.DrawLine(X + W, Y + Hh, X + W, Y + Hh - Len, C, Th);
}

static void GPTIntroSparks(AHUD& H, float SW, float SH, float Time, float Alpha)
{
	const float CX = SW * 0.5f, CY = SH * 0.78f;
	for (int32 i = 0; i < 42; ++i)
	{
		const float Seed = (float)i * 17.13f;
		const float Life = FMath::Fmod(Time * (0.18f + 0.07f * FMath::Frac(Seed * 0.37f)) + FMath::Frac(Seed * 0.11f), 1.f);
		const float Drift = FMath::Sin(Time * 1.7f + Seed) * (18.f + 22.f * FMath::Frac(Seed * 0.23f));
		const float X = CX + (FMath::Frac(Seed * 0.61f) - 0.5f) * SW * 0.42f + Drift;
		const float Y = CY - Life * SH * 0.42f;
		const float Sz = (1.4f + 2.4f * FMath::Frac(Seed * 0.49f)) * (1.f - Life * 0.45f);
		const float A = Alpha * (1.f - Life) * (0.35f + 0.55f * FMath::Frac(Seed * 0.19f));
		H.DrawRect(FLinearColor(1.f, 0.62f + 0.22f * FMath::Frac(Seed), 0.18f, A), X, Y, Sz, Sz * 1.6f);
	}
}

void PTIntroOpen(int32 BeatHold)
{
	GPTCreditsOpen = false;
	GPTIntroOpen = true;
	GPTIntroT = 0.f;
	GPTIntroLastReal = FPlatformTime::Seconds();
	if (BeatHold >= 0 && BeatHold <= 3)
	{
		GPTIntroHoldBeat = true;
		GPTIntroBeat = BeatHold;
		GPTIntroT = GPTIntroFade + 0.35f;
	}
	else
	{
		GPTIntroHoldBeat = false;
		GPTIntroBeat = 0;
	}
	UE_LOG(LogTemp, Log, TEXT("[PTIntro] open beat=%d hold=%d"), GPTIntroBeat, GPTIntroHoldBeat ? 1 : 0);
}

void PTIntroClose()
{
	if (!GPTIntroOpen) return;
	GPTIntroOpen = false;
	GPTIntroHoldBeat = false;
	GPTIntroT = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[PTIntro] closed"));
}

bool PTIntroWantsMenu()
{
	return GPTIntroReturnMenu && !GPTIntroOpen;
}

void PTIntroClearMenuReturn()
{
	GPTIntroReturnMenu = false;
}

void PTCreditsOpen()
{
	PTIntroClose();
	GPTCreditsOpen = true;
	GPTCreditsScroll = 0.f;
	GPTCreditsLastReal = FPlatformTime::Seconds();
	GPTCreditsHoverBody = false;
	UE_LOG(LogTemp, Log, TEXT("[PTCredits] open"));
}

void PTCreditsClose()
{
	if (!GPTCreditsOpen) return;
	GPTCreditsOpen = false;
	GPTCreditsHoverBody = false;
	UE_LOG(LogTemp, Log, TEXT("[PTCredits] closed"));
}

void PTIntroDismissForAutomation()
{
	if (GPTIntroOpen)
	{
		GPTIntroReturnMenu = false;
		PTIntroClose();
		UE_LOG(LogTemp, Log, TEXT("[PTIntro] dismissed for automation"));
	}
}

void PTIntroNotifyLaunch(bool bSkip)
{
	// 21 Dec: the approved Stone Age trailer plays as the engine Startup Movie (Config/DefaultGame.ini, MoviePlayerSettings),
	// so the old 4-beat text overlay no longer opens on boot. It stays available from Pause > Replay Intro and pt.ui.intro.
	GPTIntroPlayedLaunch = true;
	GPTIntroReturnMenu = false;
	UE_LOG(LogTemp, Log, TEXT("[PTIntro] boot text overlay disabled (startup movie plays the trailer); skipFlag=%d"), bSkip ? 1 : 0);
}

void PTIntroNotifyReplay()
{
	GPTIntroReturnMenu = false;
	PTIntroOpen(-1);
}

void PTCreditsNudge(float Delta)
{
	const float MaxS = FMath::Max(0.f, GPTCreditsContentH - GPTCreditsViewH);
	GPTCreditsScroll = FMath::Clamp(GPTCreditsScroll + Delta, 0.f, MaxS);
}

bool PTIntroHandleClick(int32 Id)
{
	if (Id == GPTIntroSkipId || Id == GPTIntroSwallowId)
	{
		if (Id == GPTIntroSkipId) PTIntroClose();
		return GPTIntroOpen || Id == GPTIntroSkipId;
	}
	if (Id == GPTCreditsCloseId) { PTCreditsClose(); return true; }
	if (Id == GPTCreditsSwallowId) return true;
	return false;
}

void APTHUD::TickIntroCredits()
{
	UWorld* W = GetWorld();
	if (!W) return;
	const double Now = FPlatformTime::Seconds();
	if (GPTIntroOpen)
	{
		const float Dt = GPTIntroLastReal < 0.0 ? 0.f : (float)FMath::Clamp(Now - GPTIntroLastReal, 0.0, 0.1);
		GPTIntroLastReal = Now;
		if (!GPTIntroHoldBeat)
		{
			GPTIntroT += Dt;
			const float Total = GPTIntroBeatDur * 4.f;
			if (GPTIntroT >= Total)
			{
				PTIntroClose();
			}
			else GPTIntroBeat = FMath::Clamp((int32)(GPTIntroT / GPTIntroBeatDur), 0, 3);
		}
	}
	if (GPTCreditsOpen)
	{
		const float Dt = GPTCreditsLastReal < 0.0 ? 0.f : (float)FMath::Clamp(Now - GPTCreditsLastReal, 0.0, 0.1);
		GPTCreditsLastReal = Now;
		if (!GPTCreditsHoverBody)
		{
			const float MaxS = FMath::Max(0.f, GPTCreditsContentH - GPTCreditsViewH);
			GPTCreditsScroll = FMath::Min(MaxS, GPTCreditsScroll + 26.f * UIScale() * Dt);
			if (MaxS > 1.f && GPTCreditsScroll >= MaxS - 0.5f) GPTCreditsScroll = MaxS;
		}
	}
}

void APTHUD::DrawIntroSequence()
{
	if (!GPTIntroOpen || !Canvas) return;
	const float s = UIScale();
	const float SW = Canvas->ClipX, SH = Canvas->ClipY;
	const float LocalT = GPTIntroHoldBeat ? GPTIntroT : FMath::Fmod(GPTIntroT, GPTIntroBeatDur);
	float Fade = 1.f;
	if (!GPTIntroHoldBeat)
	{
		Fade = FMath::Clamp(FMath::Min(LocalT / GPTIntroFade, (GPTIntroBeatDur - LocalT) / GPTIntroFade), 0.f, 1.f);
		if (GPTIntroBeat == 3 && LocalT > GPTIntroBeatDur - GPTIntroFade)
			Fade = FMath::Clamp((GPTIntroBeatDur - LocalT) / GPTIntroFade, 0.f, 1.f);
	}
	else Fade = FMath::Clamp(GPTIntroT / 0.45f, 0.f, 1.f);

	DrawRect(FLinearColor(0.035f, 0.032f, 0.030f, 0.62f * Fade + 0.18f), 0, 0, SW, SH);
	for (int32 i = 0; i < 10; ++i)
	{
		const float u = (float)i / 10.f;
		const float Band = SH * 0.055f;
		DrawRect(FLinearColor(0.02f, 0.018f, 0.016f, 0.10f + 0.07f * u), 0, i * Band * 0.35f, SW, Band);
		DrawRect(FLinearColor(0.02f, 0.018f, 0.016f, 0.10f + 0.07f * u), 0, SH - (i + 1) * Band * 0.35f, SW, Band);
		DrawRect(FLinearColor(0.02f, 0.018f, 0.016f, 0.08f + 0.06f * u), i * SW * 0.018f, 0, SW * 0.03f, SH);
		DrawRect(FLinearColor(0.02f, 0.018f, 0.016f, 0.08f + 0.06f * u), SW - (i + 1) * SW * 0.018f, 0, SW * 0.03f, SH);
	}
	const float GlowH = SH * 0.38f;
	for (int32 i = 0; i < 12; ++i)
	{
		const float u = (float)i / 12.f;
		DrawRect(FLinearColor(0.72f, 0.32f, 0.08f, (0.045f + 0.05f * (1.f - u)) * Fade), SW * 0.18f, SH - GlowH + u * GlowH, SW * 0.64f, GlowH / 12.f + 1.f);
	}
	GPTIntroSparks(*this, SW, SH, (float)FPlatformTime::Seconds(), Fade);

	const float Pad = 46.f * s;
	GPTIntroCorners(*this, Pad, Pad, SW - Pad * 2.f, SH - Pad * 2.f, 54.f * s, 2.2f * s, FLinearColor(0.86f, 0.64f, 0.28f, 0.88f * Fade));
	DrawLine(SW * 0.28f, SH * 0.30f, SW * 0.72f, SH * 0.30f, FLinearColor(0.86f, 0.64f, 0.28f, 0.55f * Fade), 1.4f * s);
	DrawLine(SW * 0.28f, SH * 0.70f, SW * 0.72f, SH * 0.70f, FLinearColor(0.86f, 0.64f, 0.28f, 0.55f * Fade), 1.4f * s);

	const FLinearColor Gold(0.93f, 0.74f, 0.34f, Fade);
	const FLinearColor Cream(0.96f, 0.92f, 0.84f, Fade);
	const FLinearColor Dim(0.78f, 0.70f, 0.56f, Fade);
	const float TitleW = SW - 160.f * s;

	if (GPTIntroBeat == 0)
	{
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("GIDEON JOUBERT PRESENTS"), TitleW, 1.35f * s, 2), SW * 0.5f, SH * 0.44f, 1.35f * s, Gold, 2, 1);
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("a hearth-fire tale of the first peoples"), TitleW, 0.72f * s, 4), SW * 0.5f, SH * 0.52f, 0.72f * s, Dim, 4, 1);
	}
	else if (GPTIntroBeat == 1)
	{
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("PRIMAL TRIBES"), TitleW, 2.35f * s, 3), SW * 0.5f, SH * 0.40f, 2.35f * s, Gold, 3, 1);
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("A Realistic Stone Age City-Builder"), TitleW, 0.92f * s, 2), SW * 0.5f, SH * 0.52f, 0.92f * s, Cream, 2, 1);
	}
	else if (GPTIntroBeat == 2)
	{
		TArray<FString> Lines;
		GPTIntroWrapLines(*this, TEXT("The ice is retreating. Along the river valley the first hearth fires take hold, while mammoths and rival clans watch from beyond the ridge."), TitleW, 0.92f * s, 0, Lines);
		float y = SH * 0.42f;
		const float LoreBot = SH * 0.68f;
		for (const FString& Ln : Lines)
		{
			if (y + 28.f * s > LoreBot) break;
			GPTIntroText(*this, GPTIntroClip(*this, Ln, TitleW, 0.92f * s, 0), SW * 0.5f, y, 0.92f * s, Cream, 0, 1);
			y += 34.f * s;
		}
	}
	else
	{
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("Gather flint. Guard the fire."), TitleW, 1.15f * s, 2), SW * 0.5f, SH * 0.42f, 1.15f * s, Gold, 2, 1);
		GPTIntroText(*this, GPTIntroClip(*this, TEXT("Shape a tribe that endures."), TitleW, 1.15f * s, 2), SW * 0.5f, SH * 0.50f, 1.15f * s, Cream, 2, 1);
	}

	const float DotY = SH - 78.f * s;
	const float DotR = 5.5f * s;
	for (int32 i = 0; i < 4; ++i)
	{
		const float DX = SW * 0.5f + (i - 1.5f) * 22.f * s;
		const bool bOn = i == GPTIntroBeat;
		DrawRect(bOn ? FLinearColor(0.93f, 0.74f, 0.34f, Fade) : FLinearColor(0.45f, 0.38f, 0.28f, 0.70f * Fade), DX - DotR, DotY - DotR, DotR * 2.f, DotR * 2.f);
	}

	const float BW = 168.f * s, BH = 40.f * s, BX = SW - BW - 36.f * s, BY = SH - BH - 28.f * s;
	const bool bHot = GPTIntroHot(BX, BY, BW, BH);
	DrawRect(bHot ? FLinearColor(0.42f, 0.28f, 0.12f, 0.94f) : FLinearColor(0.10f, 0.08f, 0.06f, 0.90f), BX, BY, BW, BH);
	DrawLine(BX, BY, BX + BW, BY, FLinearColor(0.86f, 0.64f, 0.28f, 0.90f), 1.4f);
	DrawLine(BX, BY + BH, BX + BW, BY + BH, FLinearColor(0.86f, 0.64f, 0.28f, 0.90f), 1.4f);
	GPTIntroText(*this, GPTIntroClip(*this, TEXT("SKIP INTRO"), BW - 16.f * s, 0.62f * s, 2), BX + BW * 0.5f, BY + 8.f * s, 0.62f * s, bHot ? Gold : Cream, 2, 1);
	GPTIntroHit(0.f, 0.f, SW, SH, GPTIntroSwallowId);
	GPTIntroHit(BX, BY, BW, BH, GPTIntroSkipId);
}

struct FGPTCreditsRow
{
	int32 Kind; // 0 title, 1 subtitle, 2 heading, 3 body, 4 dim, 5 footer
	const TCHAR* Text;
};

static const FGPTCreditsRow GPTCreditsRows[] = {
	{ 0, TEXT("PRIMAL TRIBES") },
	{ 1, TEXT("Realistic Stone Age City-Builder") },
	{ 2, TEXT("Creator & Creative Direction") },
	{ 3, TEXT("Gideon Joubert") },
	{ 2, TEXT("Engine & Technology") },
	{ 3, TEXT("Unreal Engine 5.9 (Epic Games)") },
	{ 4, TEXT("MetaHuman characters, grooms and animation by Epic Games, rendered in Unreal Engine") },
	{ 4, TEXT("Quixel Megascans and Megaplants by Quixel / Epic Games (Fab Standard License, Unreal Engine projects)") },
	{ 4, TEXT("Animal Variety Pack by Protofactor Inc, published free by Epic Games") },
	{ 2, TEXT("Open-Source & Asset Attributions") },
	{ 3, TEXT("Required credits (CC BY 4.0)") },
	{ 4, TEXT("Woolly mammoth and mammoth calf models by Vinish Kapoor (Vinish.Dev), licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("Mammoth with baby by 3dhdscan (https://sketchfab.com/3dhdscan), licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/ - modified (cut, decimated, rigged)") },
	{ 4, TEXT("Cranium with injuries - 260727 by Historiska (Swedish History Museum), licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("Wooly Mammoth Skull by JackalopeODDsENDs, licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("Komodo Dragon Skull Cast by Wesleyan University, licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("Red deer antler by tuliii, licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("This work is based on \"Nile Crocodile (Crocodylus niloticus) Animated\" by Animal Animator, licensed under CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/") },
	{ 4, TEXT("Rainbow Trout - Redband by eb78 (E.A.Cornell), Sketchfab, CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/ (modified)") },
	{ 4, TEXT("Robin_ Bird by Assets_Animated, Sketchfab, CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/ (modified; songbird, raven, vulture)") },
	{ 4, TEXT("Great blue heron by faerbogdan99 / Fayer Wildlife 3D, Sketchfab, CC BY 4.0 - https://creativecommons.org/licenses/by/4.0/ (modified)") },
	{ 4, TEXT("Bison - animal by Brian Trepanier, CC Attribution 4.0 (CC-BY)") },
	{ 4, TEXT("Horse Rig by CreativeMachine, CC Attribution 4.0 (CC-BY)") },
	{ 4, TEXT("Black-Maned Male Lion - Rigged & Animated by Animal Animator, CC Attribution 4.0 (CC-BY)") },
	{ 4, TEXT("Panther Rigged by sidarthmenon, CC Attribution 4.0 (CC-BY)") },
	{ 4, TEXT("Realistic Animated Bear 3D Model by WildMesh 3D, CC Attribution 4.0 (CC-BY)") },
	{ 3, TEXT("Fonts (SIL Open Font License 1.1)") },
	{ 4, TEXT("Cinzel by Natanael Gama, SIL Open Font License 1.1") },
	{ 4, TEXT("Source Sans 3 by Adobe (Paul D. Hunt), SIL Open Font License 1.1") },
	{ 4, TEXT("Alegreya Sans by Huerta Tipografica, SIL Open Font License 1.1") },
	{ 3, TEXT("Courtesy credits (CC0)") },
	{ 4, TEXT("Environment models and textures from Poly Haven contributors, CC0 1.0") },
	{ 4, TEXT("Leather, fabric and rope texture sets from ambientCG (Lennart Demes / ambientCG.com), CC0 1.0") },
	{ 4, TEXT("Recorded ambience and work sounds from freesound.org contributors, CC0 1.0") },
	{ 4, TEXT("Cave bear skull scan by Virtual Museums of Malopolska, CC0 1.0") },
	{ 3, TEXT("Original work") },
	{ 4, TEXT("Huts, culture props, interiors, combat gear, UI art, and procedural audio made for PrimalTribes") },
	{ 4, TEXT("Full per-asset licence notes are recorded in ASSET_LICENSES.csv") },
	{ 5, TEXT("Thank You for Playing") },
};

void APTHUD::DrawCreditsScreen()
{
	if (!GPTCreditsOpen || !Canvas) return;
	const float s = UIScale();
	const float SW = Canvas->ClipX, SH = Canvas->ClipY;
	DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, 0.62f), 0, 0, SW, SH);

	const float W = FMath::Min(860.f * s, SW - 48.f * s);
	const float HH = FMath::Min(SH - 56.f * s, 820.f * s);
	const float X = (SW - W) * 0.5f;
	const float Y = (SH - HH) * 0.5f;
	const FLinearColor Bg(0.055f, 0.047f, 0.038f, 0.96f);
	const FLinearColor Bdr(0.46f, 0.36f, 0.22f, 0.84f);
	const FLinearColor Hi(0.86f, 0.64f, 0.28f, 0.95f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.42f), X + 4.f * s, Y + 5.f * s, W, HH);
	DrawRect(Bg, X, Y, W, HH);
	DrawLine(X, Y, X + W, Y, Bdr, 1.4f);
	DrawLine(X + W, Y, X + W, Y + HH, Bdr, 1.4f);
	DrawLine(X + W, Y + HH, X, Y + HH, Bdr, 1.4f);
	DrawLine(X, Y + HH, X, Y, Bdr, 1.4f);
	DrawLine(X + 2.f * s, Y + 1.5f * s, X + W - 2.f * s, Y + 1.5f * s, Hi, 2.f);
	GPTIntroCorners(*this, X + 10.f * s, Y + 10.f * s, W - 20.f * s, HH - 20.f * s, 22.f * s, 1.6f * s, FLinearColor(0.86f, 0.64f, 0.28f, 0.70f));

	GPTIntroText(*this, GPTIntroClip(*this, TEXT("CREDITS"), W - 96.f * s, 1.05f * s, 2), X + W * 0.5f, Y + 18.f * s, 1.05f * s, FLinearColor(0.93f, 0.74f, 0.34f, 1.f), 2, 1);

	const float CloseSz = 32.f * s;
	const float CX = X + W - CloseSz - 16.f * s, CY = Y + 14.f * s;
	const bool bCloseHot = GPTIntroHot(CX, CY, CloseSz, CloseSz);
	DrawRect(bCloseHot ? FLinearColor(0.68f, 0.16f, 0.14f, 0.95f) : FLinearColor(0.16f, 0.12f, 0.09f, 0.94f), CX, CY, CloseSz, CloseSz);
	DrawLine(CX, CY, CX + CloseSz, CY, bCloseHot ? FLinearColor(0.95f, 0.38f, 0.32f, 1.f) : Bdr, 1.f);
	DrawLine(CX + CloseSz, CY, CX + CloseSz, CY + CloseSz, bCloseHot ? FLinearColor(0.95f, 0.38f, 0.32f, 1.f) : Bdr, 1.f);
	DrawLine(CX + CloseSz, CY + CloseSz, CX, CY + CloseSz, bCloseHot ? FLinearColor(0.95f, 0.38f, 0.32f, 1.f) : Bdr, 1.f);
	DrawLine(CX, CY + CloseSz, CX, CY, bCloseHot ? FLinearColor(0.95f, 0.38f, 0.32f, 1.f) : Bdr, 1.f);
	GPTIntroText(*this, TEXT("X"), CX + CloseSz * 0.5f, CY + 4.f * s, 0.62f * s, bCloseHot ? FLinearColor::White : FLinearColor(0.92f, 0.35f, 0.30f, 1.f), 2, 1);

	const float BodyX = X + 36.f * s;
	const float BodyY = Y + 64.f * s;
	const float BodyW = W - 72.f * s;
	const float BodyH = HH - 108.f * s;
	GPTCreditsViewH = BodyH;
	GPTCreditsHoverBody = GPTIntroHot(X, BodyY, W, BodyH);

	DrawRect(FLinearColor(0.04f, 0.034f, 0.028f, 0.55f), BodyX - 8.f * s, BodyY, BodyW + 16.f * s, BodyH);

	struct FDrawLn { FString Text; int32 Kind; float Sc; int32 Font; float H; };
	TArray<FDrawLn> Lines;
	const int32 NRows = UE_ARRAY_COUNT(GPTCreditsRows);
	for (int32 i = 0; i < NRows; ++i)
	{
		const FGPTCreditsRow& R = GPTCreditsRows[i];
		const float Sc = R.Kind == 0 ? 1.15f * s : R.Kind == 1 ? 0.70f * s : R.Kind == 2 ? 0.72f * s : R.Kind == 5 ? 0.88f * s : 0.56f * s;
		const int32 Font = (R.Kind == 0 || R.Kind == 2 || R.Kind == 5) ? 2 : R.Kind == 1 ? 4 : 0;
		TArray<FString> Wrap;
		GPTIntroWrapLines(*this, R.Text, BodyW, Sc, Font, Wrap);
		if (!Wrap.Num()) Wrap.Add(R.Text);
		const float LineH = (R.Kind == 0 ? 36.f : R.Kind == 2 ? 28.f : R.Kind == 5 ? 32.f : 22.f) * s;
		if (R.Kind == 2 || R.Kind == 5) Lines.Add({ FString(), 9, 0.f, 0, 10.f * s });
		for (const FString& Ln : Wrap) Lines.Add({ Ln, R.Kind, Sc, Font, LineH });
		if (R.Kind == 0 || R.Kind == 1) Lines.Add({ FString(), 9, 0.f, 0, 8.f * s });
	}
	float ContentH = 12.f * s;
	for (const FDrawLn& L : Lines) ContentH += L.H;
	ContentH += 18.f * s;
	GPTCreditsContentH = ContentH;
	const float MaxS = FMath::Max(0.f, ContentH - BodyH);
	GPTCreditsScroll = FMath::Clamp(GPTCreditsScroll, 0.f, MaxS);

	float y = BodyY + 8.f * s - GPTCreditsScroll;
	for (const FDrawLn& L : Lines)
	{
		const float y2 = y + L.H;
		if (L.Kind != 9 && y2 > BodyY && y < BodyY + BodyH)
		{
			const FLinearColor C = L.Kind == 0 || L.Kind == 2 || L.Kind == 5 ? FLinearColor(0.93f, 0.74f, 0.34f, 1.f)
				: L.Kind == 4 ? FLinearColor(0.78f, 0.70f, 0.56f, 1.f) : FLinearColor(0.96f, 0.92f, 0.84f, 1.f);
			const int32 Align = (L.Kind == 0 || L.Kind == 1 || L.Kind == 5) ? 1 : 0;
			const float TX = Align ? BodyX + BodyW * 0.5f : BodyX;
			// A line scrolled partly past the top is no longer shoved down to BodyY (that pinned the PRIMAL TRIBES title
			// under the rows that followed it); a line that starts just above the body top simply draws into the empty gap under the CREDITS header.
			const float DrawY = y;
			if (DrawY + L.H > BodyY + 1.f && DrawY + 4.f < BodyY + BodyH)
				GPTIntroText(*this, GPTIntroClip(*this, L.Text, BodyW, L.Sc, L.Font), TX, DrawY, L.Sc, C, L.Font, Align);
		}
		y += L.H;
	}

	if (MaxS > 1.f)
	{
		const float TrackX = X + W - 18.f * s, TrackY = BodyY, TrackH = BodyH;
		DrawRect(FLinearColor(0.12f, 0.10f, 0.08f, 0.85f), TrackX, TrackY, 5.f * s, TrackH);
		const float ThumbH = FMath::Max(28.f * s, TrackH * (BodyH / ContentH));
		const float ThumbY = TrackY + (TrackH - ThumbH) * (GPTCreditsScroll / MaxS);
		DrawRect(FLinearColor(0.86f, 0.64f, 0.28f, 0.90f), TrackX, ThumbY, 5.f * s, ThumbH);
	}

	GPTIntroText(*this, GPTIntroClip(*this, TEXT("Mouse wheel to scroll   -   Esc or X to close"), W - 48.f * s, 0.46f * s, 4), X + W * 0.5f, Y + HH - 28.f * s, 0.46f * s, FLinearColor(0.70f, 0.62f, 0.50f, 1.f), 4, 1);

	GPTIntroHit(0.f, 0.f, SW, SH, GPTCreditsSwallowId);
	GPTIntroHit(X, Y, W, HH, GPTCreditsSwallowId);
	GPTIntroHit(CX, CY, CloseSz, CloseSz, GPTCreditsCloseId);
}

static FAutoConsoleCommandWithWorldAndArgs GPTIntroCmd(
	TEXT("pt.ui.intro"),
	TEXT("pt.ui.intro [0|1] open/restart or dismiss; pt.ui.intro beat <0-3> holds a beat for capture"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (A.Num() == 0) { GPTIntroReturnMenu = false; PTIntroOpen(-1); return; }
		const FString K = A[0].ToLower();
		if (K == TEXT("0") && A.Num() == 1) { GPTIntroReturnMenu = false; PTIntroClose(); return; }
		if (K == TEXT("1") && A.Num() == 1) { GPTIntroReturnMenu = false; PTIntroOpen(-1); return; }
		if (K == TEXT("beat") && A.Num() > 1) { GPTIntroReturnMenu = false; PTIntroOpen(FMath::Clamp(FCString::Atoi(*A[1]), 0, 3)); return; }
		if (A.Num() == 1 && (K == TEXT("2") || K == TEXT("3"))) { GPTIntroReturnMenu = false; PTIntroOpen(FCString::Atoi(*K)); return; }
		GPTIntroReturnMenu = false;
		PTIntroOpen(-1);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTCreditsCmd(
	TEXT("pt.ui.credits"),
	TEXT("pt.ui.credits [0|1]: open or close the credits screen"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		const int32 V = A.Num() ? FCString::Atoi(*A[0]) : 1;
		if (V == 0) PTCreditsClose();
		else PTCreditsOpen();
	}));

class FGPTIntroAutoDismissExec : public FSelfRegisteringExec
{
public:
	virtual bool Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Ar) override
	{
		if (!Cmd) return false;
		FString S(Cmd);
		S.TrimStartInline();
		if (!S.StartsWith(TEXT("pt."))) return false;
		if (S.StartsWith(TEXT("pt.ui.intro"))) return false;
		PTIntroDismissForAutomation();
		if (InWorld) if (UPTEcosystemSubsystem* Eco = InWorld->GetSubsystem<UPTEcosystemSubsystem>()) if (Eco->UIMode == 0) Eco->EnterMenu();
		return false;
	}
};
static FGPTIntroAutoDismissExec GPTIntroAutoDismissExec;
