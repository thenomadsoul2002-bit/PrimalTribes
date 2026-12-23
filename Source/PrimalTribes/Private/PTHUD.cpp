#include "PTHUD.h"
#include "PTEcosystemSubsystem.h"
#include "PTSettlementResourceSubsystem.h"
#include "PTTimeSubsystem.h"
#include "PTWeatherSubsystem.h"
#include "PTSpeciesData.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
const TCHAR* PTReligionName(int32 Te, int32 R); // PTCulture.cpp

// ===================== S31 UI kit v1: hide/leather art pack (helpers\ui v1), Cinzel + Source Sans 3, clickable widgets =====================
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
TArray<FBox2D> GPTUIRects; TArray<int32> GPTUIIds; // clickable HUD widgets this frame (read by APTPlayerController)
static TAutoConsoleVariable<int32> CVarPTUIDebug(TEXT("pt.ui.debug"), 0, TEXT("show the old debug text lines in the HUD"));
int32 GPTBuildTab = 0; static FAutoConsoleVariableRef CVPTBuildTab(TEXT("pt.buildtab"), GPTBuildTab, TEXT("open build bar category 0-7 (test)")); bool GPTChronOpen = false; bool GPTJobsOpen = false; bool GPTJobPick = false; bool GPTDemolish = false; int32 GPTDemoPend = -1;
// Milestone B (Ancient Cities-style UI): collapsible left people roster, top-center work-group bar, in-world stockpile pins, compact event pill
bool GPTRosterOpen = true; int32 GPTRosterPage = 0; bool GPTPinsOpen = true;
static int32 GPTUnreadChron = 0; static int32 GPTLastChronCount = -1;
static int32 GPTLastClickRoster = INDEX_NONE; static double GPTLastClickRosterT = -10.0;
static FAutoConsoleVariableRef CVPTRoster(TEXT("pt.ui.roster"), GPTRosterOpen, TEXT("show/hide left people roster portrait grid"));
static FAutoConsoleVariableRef CVPTPins(TEXT("pt.ui.pins"), GPTPinsOpen, TEXT("show/hide in-world camp stockpile pins"));
static int32 GPTDipSel = -1, GPTDipOf = 0, GPTDipOfN = 20, GPTDipAs = 1, GPTDipAsN = 15; static FString GPTDipMsg, GPTCapMsg, GPTFaithMsg, GPTClanMsg; // 16 Dec: trade screen state
float GPTUIMX = -1.f, GPTUIMY = -1.f; static FString GPTTip; static float GPTUIK = 0.75f; // art scale: art is drawn for 1440p, so 0.75 at 1080p
static FBox2D GPTMiniRect(ForceInit); static FBox2D GPTMiniWorld(ForceInit);
struct FPTToast { FString Text; float T0 = 0.f; int32 Kind = 0; FVector Pos = FVector::ZeroVector; int32 Agent = INDEX_NONE; int32 Tribe = -1; };
static TArray<FPTToast> GPTToasts; static TArray<FPTToast>* GPTToastLive = nullptr; static int32 GPTSeenChron[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static UTexture2D* PTUITex(const TCHAR* N)
{
	static TMap<FString, TWeakObjectPtr<UTexture2D>> Cache; const FString K(N);
	if (const TWeakObjectPtr<UTexture2D>* P = Cache.Find(K)) { if (P->IsValid()) return P->Get(); if (P->IsExplicitlyNull()) return nullptr; } // 17 Dec: a missing icon is looked up once, not every frame (was 2 blocking loads a frame)
	UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/V1/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!T) T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/%s%s.%s"), K.StartsWith(TEXT("T_Icon_")) ? TEXT("Icons/") : TEXT(""), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Cache.Add(K, T); return T;
}
static UFont* PTUIFont(int32 Which) // 0 body (Source Sans 3 Semibold), 1 bold body, 2 display (Cinzel Bold), 3 big title (Cinzel Black), 4 caption (Source Sans 3 Regular)
{
	static UFont* F[5] = { nullptr, nullptr, nullptr, nullptr, nullptr }; Which = FMath::Clamp(Which, 0, 4); if (F[Which]) return F[Which];
	static const TCHAR* N[5] = { TEXT("FF_SourceSans3_Semibold"), TEXT("FF_SourceSans3_Semibold"), TEXT("FF_Cinzel_Bold"), TEXT("FF_Cinzel_Black"), TEXT("FF_SourceSans3_Regular") };
	static const TCHAR* Fb[5] = { TEXT("FF_AlegreyaSans"), TEXT("FF_AlegreyaSansBold"), TEXT("FF_Cinzel"), TEXT("FF_Cinzel"), TEXT("FF_AlegreyaSans") };
	UFontFace* Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/Fonts/%s.%s"), N[Which], N[Which]), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Face) Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/UI/Fonts/%s.%s"), Fb[Which], Fb[Which]), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Face) return GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* Fn = NewObject<UFont>(GetTransientPackage()); Fn->AddToRoot(); Fn->FontCacheType = EFontCacheType::Runtime; Fn->LegacyFontSize = 24;
	Fn->CompositeFont.DefaultTypeface.Fonts.Add(FTypefaceEntry(TEXT("Regular"))); Fn->CompositeFont.DefaultTypeface.Fonts[0].Font = FFontData(Face);
	F[Which] = Fn; return Fn;
}
namespace PTUI
{
	static const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor(0xF0, 0xE6, 0xD0)), Gold = FLinearColor::FromSRGBColor(FColor(0xE3, 0x9A, 0x35)), Dim = FLinearColor::FromSRGBColor(FColor(0xB9, 0xA8, 0x83)),
		Red = FLinearColor::FromSRGBColor(FColor(0xE0, 0x5A, 0x40)), Green = FLinearColor::FromSRGBColor(FColor(0x9C, 0xC8, 0x5A)), Off = FLinearColor::FromSRGBColor(FColor(0x8A, 0x81, 0x74));
	struct FSl { const TCHAR* N; float L, T, R, B, W, H; };
	static const FSl* Slice(const TCHAR* N)
	{
		static const FSl S[] = { { TEXT("T_UI_Panel_MainHide"), 48, 48, 48, 48, 256, 256 }, { TEXT("T_UI_Panel_TooltipDark"), 24, 24, 24, 24, 128, 128 }, { TEXT("T_UI_Strip_TopBar"), 48, 0, 48, 0, 512, 120 },
			{ TEXT("T_UI_Strip_BuildBar"), 48, 0, 48, 0, 512, 160 }, { TEXT("T_UI_Plaque_Header"), 64, 24, 64, 24, 384, 96 }, { TEXT("T_UI_Divider_H"), 20, 0, 20, 0, 256, 16 }, { TEXT("T_UI_Divider_V"), 0, 20, 0, 20, 16, 256 },
			{ TEXT("T_UI_Panel_Toast"), 40, 40, 40, 40, 320, 96 }, { TEXT("T_UI_Slot_Icon"), 24, 24, 24, 24, 96, 96 }, { TEXT("T_UI_Frame_PoleMinimap"), 40, 40, 40, 40, 256, 256 },
			{ TEXT("T_UI_Btn_Large_Normal"), 24, 24, 24, 24, 256, 64 }, { TEXT("T_UI_Btn_Large_Hover"), 24, 24, 24, 24, 256, 64 }, { TEXT("T_UI_Btn_Large_Pressed"), 24, 24, 24, 24, 256, 64 }, { TEXT("T_UI_Btn_Large_Disabled"), 24, 24, 24, 24, 256, 64 },
			{ TEXT("T_UI_Btn_IconSq_Normal"), 16, 16, 16, 16, 64, 64 }, { TEXT("T_UI_Btn_IconSq_Hover"), 16, 16, 16, 16, 64, 64 }, { TEXT("T_UI_Btn_IconSq_Pressed"), 16, 16, 16, 16, 64, 64 }, { TEXT("T_UI_Btn_IconSq_Disabled"), 16, 16, 16, 16, 64, 64 },
			{ TEXT("T_UI_Btn_Tab_Normal"), 16, 16, 16, 0, 128, 40 }, { TEXT("T_UI_Btn_Tab_Hover"), 16, 16, 16, 0, 128, 40 }, { TEXT("T_UI_Btn_Tab_Pressed"), 16, 16, 16, 0, 128, 40 }, { TEXT("T_UI_Btn_Tab_Disabled"), 16, 16, 16, 0, 128, 40 },
			{ TEXT("T_UI_Bar_Frame"), 14, 14, 14, 14, 256, 32 }, { TEXT("T_UI_Bar_Fill_Green"), 6, 6, 6, 6, 128, 20 }, { TEXT("T_UI_Bar_Fill_Amber"), 6, 6, 6, 6, 128, 20 }, { TEXT("T_UI_Bar_Fill_Red"), 6, 6, 6, 6, 128, 20 },
			{ TEXT("T_UI_Bar_Fill_Blue"), 6, 6, 6, 6, 128, 20 }, { TEXT("T_UI_Bar_Fill_Ochre"), 6, 6, 6, 6, 128, 20 }, { TEXT("T_UI_Pill"), 28, 28, 28, 28, 128, 64 } };
		for (const FSl& X : S) if (FCString::Strcmp(X.N, N) == 0) return &X; return nullptr;
	}
	static const TCHAR* Legacy(const TCHAR* N)
	{
		if (!FCString::Strcmp(N, TEXT("T_UI_Panel"))) return TEXT("T_UI_Panel_MainHide");
		if (!FCString::Strcmp(N, TEXT("T_UI_Button"))) return TEXT("T_UI_Btn_Large_Normal");
		if (!FCString::Strcmp(N, TEXT("T_UI_ButtonHot"))) return TEXT("T_UI_Btn_Large_Hover");
		if (!FCString::Strcmp(N, TEXT("T_UI_Card"))) return TEXT("T_UI_Slot_Icon");
		return N;
	}
	static void Panel(AHUD& H, float X, float Y, float W, float Hh, float /*legacy corner*/, const TCHAR* TexN = TEXT("T_UI_Panel"), FLinearColor Tint = FLinearColor::White)
	{
		TexN = Legacy(TexN); UTexture2D* T = PTUITex(TexN); const FSl* S = Slice(TexN);
		if (!T) { H.DrawRect(FLinearColor(0.07f, 0.05f, 0.03f, 0.88f * Tint.A), X, Y, W, Hh); return; }
		if (!S) { H.DrawTexture(T, X, Y, W, Hh, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Translucent); return; }
		float l = S->L * GPTUIK, r = S->R * GPTUIK, t = S->T * GPTUIK, b = S->B * GPTUIK;
		if (S->T == 0 && S->B == 0) { const float k = Hh / S->H; l = S->L * k; r = S->R * k; } // 3-slice strips scale with their height
		if (S->L == 0 && S->R == 0) { const float k = W / S->W; t = S->T * k; b = S->B * k; }
		if (l + r > W) { const float k = W / (l + r); l *= k; r *= k; } if (t + b > Hh) { const float k = Hh / (t + b); t *= k; b *= k; }
		const float xs[4] = { X, X + l, X + W - r, X + W }, ys[4] = { Y, Y + t, Y + Hh - b, Y + Hh };
		const float us[4] = { 0.f, S->L / S->W, 1.f - S->R / S->W, 1.f }, vs[4] = { 0.f, S->T / S->H, 1.f - S->B / S->H, 1.f };
		for (int32 i = 0; i < 3; ++i) for (int32 j = 0; j < 3; ++j) if (xs[i + 1] > xs[i] + 0.01f && ys[j + 1] > ys[j] + 0.01f)
			H.DrawTexture(T, xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], us[i], vs[j], us[i + 1] - us[i], vs[j + 1] - vs[j], Tint, BLEND_Translucent);
	}
	static FString IconName(const TCHAR* N, float Sz)
	{
		static TMap<FString, FString> M; if (!M.Num()) {
			const TCHAR* P[][2] = { { TEXT("Food"), TEXT("res_food") }, { TEXT("Water"), TEXT("res_water") }, { TEXT("Wood"), TEXT("res_wood") }, { TEXT("Stone"), TEXT("res_stone") }, { TEXT("Flint"), TEXT("res_flint") },
				{ TEXT("Hides"), TEXT("res_hides") }, { TEXT("Poles"), TEXT("res_poles") }, { TEXT("Grass"), TEXT("res_grass") }, { TEXT("Bone"), TEXT("res_bone") }, { TEXT("Pop"), TEXT("pop_group") }, { TEXT("Kids"), TEXT("pop_child") },
				{ TEXT("Elders"), TEXT("pop_elder") }, { TEXT("Clear"), TEXT("weather_sun") }, { TEXT("Cloudy"), TEXT("weather_cloud") }, { TEXT("Rain"), TEXT("weather_rain") }, { TEXT("Storm"), TEXT("weather_storm") }, { TEXT("Fog"), TEXT("weather_fog") },
				{ TEXT("Wind"), TEXT("weather_wind") }, { TEXT("Snow"), TEXT("weather_snow") }, { TEXT("Night"), TEXT("time_night") }, { TEXT("Morale"), TEXT("need_morale") }, { TEXT("Warmth"), TEXT("need_warmth") }, { TEXT("Faith"), TEXT("need_faith") },
				{ TEXT("Health"), TEXT("need_health") }, { TEXT("Rest"), TEXT("need_rest") }, { TEXT("Alert"), TEXT("alert_warning") }, { TEXT("Birth"), TEXT("alert_birth") }, { TEXT("Death"), TEXT("alert_death") }, { TEXT("Raid"), TEXT("alert_raid") },
				{ TEXT("Predator"), TEXT("alert_predator") }, { TEXT("Speed1"), TEXT("act_build") } };
			for (auto& p : P) M.Add(p[0], p[1]); }
		FString B = M.Contains(N) ? M[N] : FString(N);
		if (B.StartsWith(TEXT("T_"))) return B; // explicit texture (old placeholder building icons, emblems, speed icons)
		return FString::Printf(TEXT("T_UI_%s_%d"), *B, Sz > 72.f ? 128 : 64);
	}
	static void Icon(AHUD& H, const TCHAR* N, float X, float Y, float Sz, FLinearColor Tint = FLinearColor::White)
	{
		UTexture2D* T = PTUITex(*IconName(N, Sz)); if (!T) T = PTUITex(*FString::Printf(TEXT("T_Icon_%s"), N));
		if (T) H.DrawTexture(T, X, Y, Sz, Sz, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Translucent);
		else H.DrawRect(FLinearColor(Tint.R * 0.6f, Tint.G * 0.5f, Tint.B * 0.3f, Tint.A), X + Sz * 0.2f, Y + Sz * 0.2f, Sz * 0.6f, Sz * 0.6f);
	}
	static FVector2D Size(AHUD& H, const FString& S, float Sc, int32 F = 0) { float w = 0, h = 0; H.GetTextSize(S, w, h, PTUIFont(F), Sc); return FVector2D(w, h); }
	static void Text(AHUD& H, const FString& S, float X, float Y, float Sc, FLinearColor C = Cream, int32 F = 0, int32 Align = 0) // Align 0 left, 1 centre, 2 right
	{
		if (S.IsEmpty()) return; if (Align) { const float w = Size(H, S, Sc, F).X; X -= Align == 1 ? w * 0.5f : w; }
		H.DrawText(S, FLinearColor(0.f, 0.f, 0.f, 0.65f * C.A), X + 1.5f, Y + 2.f, PTUIFont(F), Sc, false);
		H.DrawText(S, C, X, Y, PTUIFont(F), Sc, false);
	}
	static FString Clip(AHUD& H, const FString& S, float W, float Sc, int32 F = 0)
	{
		if (S.IsEmpty() || W <= 4.f || Size(H, S, Sc, F).X <= W) return S;
		FString Out = S;
		while (Out.Len() > 1 && Size(H, Out + TEXT("..."), Sc, F).X > W) Out.LeftChopInline(1);
		return Out + TEXT("...");
	}
	static void TextClip(AHUD& H, const FString& S, float X, float Y, float W, float Sc, FLinearColor C = Cream, int32 F = 0, int32 Align = 0)
	{
		Text(H, Clip(H, S, W, Sc, F), X, Y, Sc, C, F, Align);
	}
	static int32 WrapCount(AHUD& H, const FString& S, float W, float Sc, int32 F, int32 MaxLines)
	{
		TArray<FString> Wd; S.ParseIntoArray(Wd, TEXT(" "), true); if (!Wd.Num()) return 0;
		FString Ln; int32 N = 0;
		for (int32 i = 0; i < Wd.Num(); ++i)
		{
			const FString Piece = Size(H, Wd[i], Sc, F).X > W ? Clip(H, Wd[i], W, Sc, F) : Wd[i];
			const FString Try = Ln.IsEmpty() ? Piece : Ln + TEXT(" ") + Piece;
			if (Size(H, Try, Sc, F).X <= W || Ln.IsEmpty()) { Ln = Try; continue; }
			++N; if (N >= MaxLines) return MaxLines; Ln = Piece;
		}
		return Ln.IsEmpty() ? N : N + 1;
	}
	static int32 Wrap(AHUD& H, const FString& S, float X, float Y, float W, float Sc, FLinearColor C, int32 F, float LineH, int32 MaxLines) // returns lines drawn
	{
		TArray<FString> Wd; S.ParseIntoArray(Wd, TEXT(" "), true); FString Ln; int32 N = 0;
		for (int32 i = 0; i <= Wd.Num(); ++i)
		{
			FString Piece = (i < Wd.Num()) ? Wd[i] : FString();
			if (i < Wd.Num() && Size(H, Piece, Sc, F).X > W) Piece = Clip(H, Piece, W, Sc, F);
			const FString Try = i < Wd.Num() ? (Ln.IsEmpty() ? Piece : Ln + TEXT(" ") + Piece) : Ln;
			if (i < Wd.Num() && (Size(H, Try, Sc, F).X <= W || Ln.IsEmpty())) { Ln = Try; continue; }
			if (N == MaxLines - 1 && i < Wd.Num()) Ln = Clip(H, Ln, W, Sc, F);
			Text(H, Ln, X, Y + N * LineH, Sc, C, F); ++N; if (N >= MaxLines || i >= Wd.Num()) break; Ln = Piece;
		}
		return N;
	}
	static bool Hot(float X, float Y, float W, float Hh) { return GPTUIMX >= X && GPTUIMX <= X + W && GPTUIMY >= Y && GPTUIMY <= Y + Hh; }
	static void Hit(float X, float Y, float W, float Hh, int32 Id) { GPTUIRects.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + Hh))); GPTUIIds.Add(Id); }
	static bool Button(AHUD& H, float X, float Y, float W, float Hh, float s, const FString& Label, int32 Id, const TCHAR* IconN = nullptr, bool bOn = false, bool bEnabled = true, float TextSc = 0.85f)
	{
		const bool bHot = bEnabled && Hot(X, Y, W, Hh);
		const bool bCloseGlyph = IconN && Label.Equals(TEXT("X"), ESearchCase::IgnoreCase); // never draw both the close icon and an "X" letter
		const bool bSq = Label.IsEmpty() || bCloseGlyph;
		const TCHAR* St = !bEnabled ? TEXT("Disabled") : bOn ? TEXT("Pressed") : bHot ? TEXT("Hover") : TEXT("Normal");
		Panel(H, X, Y, W, Hh, 0.f, *FString::Printf(TEXT("T_UI_Btn_%s_%s"), bSq ? TEXT("IconSq") : TEXT("Large"), St));
		if (bEnabled && (bHot || bOn))
		{
			const FLinearColor Ac = bOn ? FLinearColor(0.92f, 0.68f, 0.26f, 0.92f) : FLinearColor(0.88f, 0.72f, 0.38f, 0.65f);
			H.DrawLine(X + 3.f * s, Y + 1.5f * s, X + W - 3.f * s, Y + 1.5f * s, Ac, 1.5f);
			H.DrawLine(X + 3.f * s, Y + Hh - 1.5f * s, X + W - 3.f * s, Y + Hh - 1.5f * s, Ac, bOn ? 2.2f : 1.5f);
		}
		const float Dn = bOn ? 1.5f * s : 0.f; const float Isz = Hh * (bSq ? 0.64f : 0.54f); float tx = X + W * 0.5f;
		if (IconN && bSq) Icon(H, IconN, X + (W - Isz) * 0.5f, Y + (Hh - Isz) * 0.5f + Dn, Isz, bEnabled ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f));
		else
		{
			float MaxLabW = W - 12.f * s;
			if (IconN) { const float pad = FMath::Min(10.f * s, W * 0.10f); Icon(H, IconN, X + pad, Y + (Hh - Isz) * 0.5f + Dn, Isz, bEnabled ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f)); tx = X + pad + Isz + (W - pad - Isz - 4.f * s) * 0.5f; MaxLabW = FMath::Max(8.f, W - pad - Isz - 10.f * s); }
			FString Lab = Label.ToUpper();
			float LabSc = TextSc * s;
			FVector2D Ts = Size(H, Lab, LabSc, 2);
			if (Ts.X > MaxLabW && Ts.X > 1.f) { LabSc *= MaxLabW / Ts.X; LabSc = FMath::Max(LabSc, 0.34f * s); Ts = Size(H, Lab, LabSc, 2); }
			if (Ts.X > MaxLabW) { Lab = Clip(H, Lab, MaxLabW, LabSc, 2); Ts = Size(H, Lab, LabSc, 2); }
			Text(H, Lab, tx, Y + (Hh - Ts.Y) * 0.5f + Dn, LabSc, bEnabled ? (bHot || bOn ? FLinearColor(1.f, 0.94f, 0.76f) : Cream) : Off, 2, 1);
		}
		if (bEnabled && Id >= 0) Hit(X, Y, W, Hh, Id);
		return bHot;
	}
	static void Meter(AHUD& H, float X, float Y, float W, float Hh, float V01, FLinearColor C, const TCHAR* Fill = nullptr)
	{
		V01 = FMath::Clamp(V01, 0.f, 1.f);
		if (!PTUITex(TEXT("T_UI_Bar_Frame"))) { H.DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), X, Y, W, Hh); H.DrawRect(C, X + 1.f, Y + 1.f, (W - 2.f) * V01, Hh - 2.f); return; }
		Panel(H, X, Y, W, Hh, 0.f, TEXT("T_UI_Bar_Frame"));
		const float in = Hh * 6.f / 32.f; const float fw = FMath::Max(in * 2.f, (W - 2.f * in) * V01);
		if (V01 > 0.005f) Panel(H, X + in, Y + in, fw, Hh - 2.f * in, 0.f, Fill ? Fill : V01 >= 0.6f ? TEXT("T_UI_Bar_Fill_Green") : V01 >= 0.3f ? TEXT("T_UI_Bar_Fill_Amber") : TEXT("T_UI_Bar_Fill_Red"));
	}
	static void Tooltip(AHUD& H, float s, float SW, float SH)
	{
		if (GPTTip.IsEmpty() || !FApp::HasFocus()) return; /* 17 Dec: no tooltip while the game window is in the background */
		TArray<FString> L; GPTTip.ParseIntoArray(L, TEXT("\n"));
		const float MaxTipW = FMath::Max(120.f, SW - 48.f);
		TArray<FString> DrawL; float w = 0.f;
		for (int32 k = 0; k < L.Num(); ++k)
		{
			const FString Src = k ? L[k] : L[k].ToUpper();
			const int32 Fnt = k ? 0 : 2;
			const float InnerW = MaxTipW - 34.f * s;
			if (Size(H, Src, 0.72f * s, Fnt).X <= InnerW) { DrawL.Add(Src); w = FMath::Max(w, Size(H, Src, 0.72f * s, Fnt).X); }
			else
			{
				TArray<FString> Wd; Src.ParseIntoArray(Wd, TEXT(" "), true); FString Ln;
				for (int32 i = 0; i <= Wd.Num(); ++i)
				{
					FString Piece = (i < Wd.Num()) ? Wd[i] : FString();
					if (i < Wd.Num() && Size(H, Piece, 0.72f * s, Fnt).X > InnerW) Piece = Clip(H, Piece, InnerW, 0.72f * s, Fnt);
					const FString Try = i < Wd.Num() ? (Ln.IsEmpty() ? Piece : Ln + TEXT(" ") + Piece) : Ln;
					if (i < Wd.Num() && (Size(H, Try, 0.72f * s, Fnt).X <= InnerW || Ln.IsEmpty())) { Ln = Try; continue; }
					DrawL.Add(Clip(H, Ln, InnerW, 0.72f * s, Fnt)); w = FMath::Max(w, Size(H, DrawL.Last(), 0.72f * s, Fnt).X);
					if (i >= Wd.Num()) break; Ln = Piece;
				}
			}
		}
		const float LineH = 23.f * s;
		const int32 MaxTipLines = FMath::Max(1, FMath::FloorToInt((SH - 40.f - 22.f * s) / FMath::Max(1.f, LineH)));
		if (DrawL.Num() > MaxTipLines) { DrawL.SetNum(MaxTipLines); DrawL.Last() = Clip(H, DrawL.Last() + TEXT(" ..."), MaxTipW - 34.f * s, 0.72f * s, DrawL.Num() == 1 ? 2 : 0); }
		const float W = FMath::Min(w + 34.f * s, SW - 16.f), Hh = DrawL.Num() * LineH + 22.f * s;
		float X = GPTUIMX + 18.f * s;
		float Y = (GPTUIMY > SH * 0.6f) ? (GPTUIMY - Hh - 12.f * s) : (GPTUIMY + 22.f * s);
		X = FMath::Clamp(X, 8.f, FMath::Max(8.f, SW - W - 8.f));
		Y = FMath::Clamp(Y, 8.f, FMath::Max(8.f, SH - Hh - 8.f));
		Panel(H, X, Y, W, Hh, 0.f, TEXT("T_UI_Panel_TooltipDark"));
		const FLinearColor TB(0.76f, 0.58f, 0.28f, 0.65f);
		H.DrawLine(X + 2.f, Y + 2.f, X + W - 2.f, Y + 2.f, TB, 1.2f);
		H.DrawLine(X + 2.f, Y + Hh - 2.f, X + W - 2.f, Y + Hh - 2.f, TB, 1.2f);
		for (int32 k = 0; k < DrawL.Num(); ++k) TextClip(H, DrawL[k], X + 16.f * s, Y + 10.f * s + k * 23.f * s, W - 28.f * s, 0.72f * s, k == 0 ? Gold : Cream, k == 0 ? 2 : 0);
	}
}

int32 GPTHoverDog = INDEX_NONE, GPTSelDog = INDEX_NONE; int32 GPTRenaming = 0; FString GPTRenameBuf; FVector GPTPuffPos = FVector::ZeroVector; float GPTPuffT = -10.f;
// click feedback (set by APTPlayerController on every mouse press): screen position, real time, kind 0 left/select, 1 right/order
FVector2D GPTClickPos = FVector2D::ZeroVector; double GPTClickT = -10.0; int32 GPTClickKind = 0;
void APTHUD::PostRender()
{
	Super::PostRender();
	if (Canvas) DrawClickFx();
}
// A knapped-flint "strike": a fast ochre ring flattened like a ripple on the ground, an inner flash and six chips flying out.
// Left click is warm ochre; a right-click order is green, matching the order marker. Lasts 0.45 s, eased out.
void APTHUD::DrawClickFx()
{
	const double Age = FPlatformTime::Seconds() - GPTClickT; const float Dur = 0.45f;
	if (Age < 0.0 || Age > Dur) return;
	const float u = (float)Age / Dur, e = 1.f - FMath::Pow(1.f - u, 3.f); // ease-out cubic
	const float s = UIScale(); const FVector2D C = GPTClickPos;
	const FLinearColor Base = GPTClickKind == 1 ? FLinearColor(0.55f, 1.f, 0.55f) : FLinearColor(1.f, 0.78f, 0.38f);
	auto Ring = [&](float R, float Squash, float Alpha, float Th)
	{
		FLinearColor Col = Base; Col.A = Alpha;
		for (int32 k = 0; k < 28; ++k)
		{
			const float a0 = k * 2.f * PI / 28.f, a1 = (k + 1) * 2.f * PI / 28.f;
			FCanvasLineItem L(FVector2D(C.X + FMath::Cos(a0) * R, C.Y + FMath::Sin(a0) * R * Squash), FVector2D(C.X + FMath::Cos(a1) * R, C.Y + FMath::Sin(a1) * R * Squash));
			L.SetColor(Col); L.LineThickness = Th; L.BlendMode = SE_BLEND_Translucent; Canvas->DrawItem(L);
		}
	};
	Ring((6.f + 26.f * e) * s, 0.6f, (1.f - u) * 0.95f, (3.f - 1.8f * u) * s);           // outer ripple
	Ring((3.f + 13.f * e) * s, 0.6f, (1.f - u) * 0.6f, 1.6f * s);                         // inner ripple
	if (u < 0.35f) { const float f = 1.f - u / 0.35f; Ring(3.f * s * f + 1.f, 0.6f, f, 4.f * s * f + 1.f); } // flash at the point
	FLinearColor Chip = Base; Chip.A = (1.f - u);
	for (int32 k = 0; k < 6; ++k)                                                          // flint chips
	{
		const float a = k * PI / 3.f + 0.35f; const FVector2D D(FMath::Cos(a), FMath::Sin(a) * 0.6f);
		const FVector2D P0 = C + D * (8.f + 22.f * e) * s, P1 = C + D * (12.f + 30.f * e) * s;
		FCanvasLineItem L(P0, P1); L.SetColor(Chip); L.LineThickness = 2.f * s; L.BlendMode = SE_BLEND_Translucent; Canvas->DrawItem(L);
	}
}
extern TMap<int32, FString> GPTDogNames;
static FString PTDogName(int32 d)
{
	if (const FString* N = GPTDogNames.Find(d)) return *N;
	static const TCHAR* DN[] = { TEXT("Ash"), TEXT("Brindle"), TEXT("Ember"), TEXT("Fang"), TEXT("Smoke"), TEXT("Tusk"), TEXT("Moss"), TEXT("Flint"), TEXT("Howl"), TEXT("Burr"), TEXT("Soot"), TEXT("Ochre") };
	return DN[d % UE_ARRAY_COUNT(DN)];
}
static void PTUIRenameBox(AHUD& H, float X, float Y, float W, float s, bool bHint = true)
{
	PTUI::Panel(H, X, Y, W, 44.f * s, 0.f, TEXT("T_UI_TextInput_Focused"));
	const bool bCaret = FMath::Fmod(H.GetWorld()->GetRealTimeSeconds(), 1.f) < 0.55f;
	PTUI::TextClip(H, GPTRenameBuf + (bCaret ? TEXT("|") : TEXT(" ")), X + 16.f * s, Y + 9.f * s, W - 28.f * s, 0.72f * s, PTUI::Cream, 0);
	(void)bHint;
}

#include "Kismet/GameplayStatics.h"

// ---- S33 live captures: building icons (each building mesh shot once, high above the camp) and a live portrait of the selected person
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/StrongObjectPtr.h"
#include "PTPerson.h"
static TWeakObjectPtr<AActor> GPTCapA; static TWeakObjectPtr<USceneCaptureComponent2D> GPTCap; static TWeakObjectPtr<UStaticMeshComponent> GPTCapMesh;
static TWeakObjectPtr<UPointLightComponent> GPTPortKey, GPTPortFill;
static TMap<int32, TStrongObjectPtr<UTextureRenderTarget2D>> GPTBldIco; static TStrongObjectPtr<UTextureRenderTarget2D> GPTPortRT; static uint64 GPTCapFrame = 0;
static TMap<int32, TStrongObjectPtr<UTextureRenderTarget2D>> GPTRosterPortRT; static TMap<int32, double> GPTRosterPortT;
static bool PTCapInit(UWorld* W)
{
	if (GPTCapA.IsValid() && GPTCapA->GetWorld() == W && GPTCap.IsValid()) return true;
	if (!W) return false; GPTBldIco.Reset(); GPTRosterPortRT.Reset(); GPTRosterPortT.Reset(); FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
	AActor* A = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP); if (!A) return false;
	UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(A); A->SetRootComponent(M); M->SetMobility(EComponentMobility::Movable); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->bVisibleInSceneCaptureOnly = true; M->RegisterComponent();
	USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(A); C->SetupAttachment(M); C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true);
	C->bCaptureEveryFrame = false; C->bCaptureOnMovement = false; C->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR; C->FOVAngle = 28.f; C->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	C->ShowFlags.SetAtmosphere(false); C->ShowFlags.SetFog(false); C->ShowFlags.SetVolumetricFog(false); C->ShowFlags.SetMotionBlur(false); C->ShowFlags.SetEyeAdaptation(false);
	C->PostProcessSettings.bOverride_AutoExposureMethod = true; C->PostProcessSettings.AutoExposureMethod = AEM_Manual; C->PostProcessSettings.bOverride_AutoExposureBias = true; C->PostProcessSettings.AutoExposureBias = 11.f; C->PostProcessBlendWeight = 1.f;
	C->RegisterComponent();
	auto MakePortLight = [&](const FLinearColor& Col, float Int) {
		UPointLightComponent* L = NewObject<UPointLightComponent>(A);
		L->SetupAttachment(M); L->SetUsingAbsoluteLocation(true); L->SetMobility(EComponentMobility::Movable);
		L->SetLightColor(Col); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(Int);
		L->SetAttenuationRadius(360.f); L->SetCastShadows(false); L->SetVisibility(false); L->RegisterComponent();
		return L;
	};
	GPTPortKey  = MakePortLight(FLinearColor(1.0f, 0.92f, 0.80f), 260.f);
	GPTPortFill = MakePortLight(FLinearColor(0.84f, 0.90f, 1.0f), 145.f);
	GPTCapA = A; GPTCap = C; GPTCapMesh = M; return true;
}
static UTextureRenderTarget2D* PTNewRT(int32 Sz) { UTextureRenderTarget2D* R = NewObject<UTextureRenderTarget2D>(); R->ClearColor = FLinearColor(0.14f, 0.10f, 0.065f, 1.f); R->InitAutoFormat(Sz, Sz); R->UpdateResourceImmediate(true); return R; }
static void PTCaptureLitPortrait(USceneCaptureComponent2D* C, APTPerson* P, USkeletalMeshComponent* Sk, UTextureRenderTarget2D* RT)
{
	if (!C || !P || !Sk || !RT) return;
	const FName HB = Sk->DoesSocketExist(TEXT("head")) ? FName(TEXT("head")) : NAME_None;
	const FVector H = HB != NAME_None ? Sk->GetSocketLocation(HB) + FVector(0, 0, 4.f) : P->GetActorLocation() + FVector(0, 0, 150.f);
	const FVector Fw = P->GetActorForwardVector().GetSafeNormal2D();
	const FVector Rt(-Fw.Y, Fw.X, 0.f);
	C->PostProcessSettings.AutoExposureBias = 12.1f;
	C->PostProcessSettings.bOverride_ColorGamma = true;
	C->PostProcessSettings.ColorGamma = FVector4(1.08f, 1.06f, 1.04f, 1.0f);
	C->SetWorldLocationAndRotation(H + Fw * 85.f + FVector(0, 0, 4.f), (-Fw).Rotation());
	if (GPTPortKey.IsValid()) { GPTPortKey->SetWorldLocation(H + Fw * 68.f - Rt * 42.f + FVector(0, 0, 34.f)); GPTPortKey->SetVisibility(true); }
	if (GPTPortFill.IsValid()) { GPTPortFill->SetWorldLocation(H + Fw * 74.f + Rt * 52.f + FVector(0, 0, 8.f)); GPTPortFill->SetVisibility(true); }
	C->ShowOnlyComponents.Reset(); C->ShowOnlyActors.Reset(); C->ShowOnlyActorComponents(P, true); C->TextureTarget = RT; C->CaptureScene();
	if (GPTPortKey.IsValid()) GPTPortKey->SetVisibility(false);
	if (GPTPortFill.IsValid()) GPTPortFill->SetVisibility(false);
	C->PostProcessSettings.AutoExposureBias = 11.f;
	C->PostProcessSettings.bOverride_ColorGamma = false;
}
static UTexture* PTBldIcon(UPTEcosystemSubsystem* E, int32 Type)
{
	if (TStrongObjectPtr<UTextureRenderTarget2D>* F = GPTBldIco.Find(Type)) return F->Get();
	if (!E || GFrameCounter == GPTCapFrame || !PTCapInit(E->GetWorld())) return nullptr; // one capture per frame
	UStaticMesh* SM = E->PTBuildMesh(Type); if (!SM) return nullptr; GPTCapFrame = GFrameCounter;
	UTextureRenderTarget2D* R = PTNewRT(160); const FVector L = E->CampPos(E->UITribe) + FVector(0, 0, 60000.f);
	GPTCapMesh->SetStaticMesh(SM); GPTCapMesh->SetWorldLocationAndRotation(L, FRotator::ZeroRotator);
	const FBoxSphereBounds Bo = SM->GetBounds(); const FVector Ce = L + Bo.Origin; const float Rr = FMath::Max(50.f, Bo.SphereRadius);
	const FRotator Rot(-28.f, 215.f, 0.f); USceneCaptureComponent2D* C = GPTCap.Get();
	C->SetWorldLocationAndRotation(Ce - Rot.Vector() * Rr / FMath::Tan(FMath::DegreesToRadians(C->FOVAngle * 0.5f)) * 1.05f, Rot);
	C->ShowOnlyComponents.Reset(); C->ShowOnlyActors.Reset(); C->ShowOnlyComponent(GPTCapMesh.Get()); C->TextureTarget = R; C->CaptureScene();
	GPTBldIco.Add(Type, TStrongObjectPtr<UTextureRenderTarget2D>(R)); return R;
}
static UTexture* PTPortrait(UPTEcosystemSubsystem* E, int32 Agent)
{
	if (!E || !PTCapInit(E->GetWorld())) return nullptr; static int32 LastA = -1; static double LastT = -10.0; const double Now = FPlatformTime::Seconds();
	if (!GPTPortRT.IsValid()) GPTPortRT.Reset(PTNewRT(192));
	if (Agent == LastA && Now - LastT < 0.2) return GPTPortRT.Get();
	APTPerson* P = nullptr; for (int32 i = 0; i < 512; ++i) { APTPerson* Q = E->DebugPerson(i); if (!Q) { if (i > 64) break; continue; } if (Q->AgentIndex == Agent && !Q->IsHidden()) { P = Q; break; } }
	if (!P) return LastA == Agent ? GPTPortRT.Get() : nullptr;
	USkeletalMeshComponent* Sk = P->FindComponentByClass<USkeletalMeshComponent>(); if (!Sk || GFrameCounter == GPTCapFrame) return LastA == Agent ? GPTPortRT.Get() : nullptr;
	GPTCapFrame = GFrameCounter; LastA = Agent; LastT = Now;
	PTCaptureLitPortrait(GPTCap.Get(), P, Sk, GPTPortRT.Get());
	return GPTPortRT.Get();
}
static UTexture* PTRosterPortrait(UPTEcosystemSubsystem* E, int32 Agent)
{
	if (!E || !PTCapInit(E->GetWorld())) return nullptr;
	const double Now = FPlatformTime::Seconds();
	TStrongObjectPtr<UTextureRenderTarget2D>* Existing = GPTRosterPortRT.Find(Agent);
	const double* PrevT = GPTRosterPortT.Find(Agent);
	if (Existing && Existing->IsValid() && PrevT && (Now - *PrevT) < 14.0) return Existing->Get();
	if (GFrameCounter == GPTCapFrame) return (Existing && Existing->IsValid()) ? Existing->Get() : nullptr;
	APTPerson* P = nullptr;
	for (int32 i = 0; i < 512; ++i) { APTPerson* Q = E->DebugPerson(i); if (!Q) { if (i > 64) break; continue; } if (Q->AgentIndex == Agent && !Q->IsHidden()) { P = Q; break; } }
	if (!P) return (Existing && Existing->IsValid()) ? Existing->Get() : nullptr;
	USkeletalMeshComponent* Sk = P->FindComponentByClass<USkeletalMeshComponent>();
	if (!Sk) return (Existing && Existing->IsValid()) ? Existing->Get() : nullptr;
	GPTCapFrame = GFrameCounter;
	UTextureRenderTarget2D* RT = (Existing && Existing->IsValid()) ? Existing->Get() : PTNewRT(96);
	if (!Existing || !Existing->IsValid()) GPTRosterPortRT.Add(Agent, TStrongObjectPtr<UTextureRenderTarget2D>(RT));
	GPTRosterPortT.Add(Agent, Now);
	PTCaptureLitPortrait(GPTCap.Get(), P, Sk, RT);
	return RT;
}
#include "Sound/SoundBase.h"
void PTUISound(UWorld* W, int32 Kind) // 0 click, 1 hover, 2 open, 3 confirm, 4 toast, 5 build, 6 demolish, 7 drum, 8 dog
{
	extern void PTTrackAudio(const TCHAR* Key);
	static const TCHAR* Paths[9] = {
		TEXT("/Game/PrimalTribes/Audio/SW_PT_UIClick.SW_PT_UIClick"),
		TEXT("/Game/PrimalTribes/UI/Sounds/S_UI_Hover.S_UI_Hover"),
		TEXT("/Game/PrimalTribes/UI/Sounds/S_UI_Open.S_UI_Open"),
		TEXT("/Game/PrimalTribes/UI/Sounds/S_UI_Confirm.S_UI_Confirm"),
		TEXT("/Game/PrimalTribes/Audio/SW_PT_UIToast.SW_PT_UIToast"),
		TEXT("/Game/PrimalTribes/Audio/SW_PT_BuildPlace.SW_PT_BuildPlace"),
		TEXT("/Game/PrimalTribes/Audio/SW_PT_Demolish.SW_PT_Demolish"),
		TEXT("/Game/PrimalTribes/Audio/SW_PT_RitualDrum.SW_PT_RitualDrum"),
		TEXT("/Game/PrimalTribes/Audio/SW_PT_DogBark.SW_PT_DogBark")
	};
	static TWeakObjectPtr<USoundBase> C[9];
	Kind = FMath::Clamp(Kind, 0, 8);
	if (!C[Kind].IsValid()) C[Kind] = LoadObject<USoundBase>(nullptr, Paths[Kind], nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (W && C[Kind].IsValid())
	{
		const float Vol = Kind == 1 ? 0.32f : Kind == 4 ? 0.55f : Kind >= 5 ? 0.85f : 0.58f;
		UGameplayStatics::PlaySound2D(W, C[Kind].Get(), Vol);
		if (Kind == 0) PTTrackAudio(TEXT("ui_click"));
		else if (Kind == 4) PTTrackAudio(TEXT("ui_toast"));
		else if (Kind == 5) PTTrackAudio(TEXT("build"));
		else if (Kind == 6) PTTrackAudio(TEXT("demolish"));
		else if (Kind == 7) PTTrackAudio(TEXT("drum"));
		else if (Kind == 8) PTTrackAudio(TEXT("dog"));
	}
}

extern TMap<int32, uint8> GPTPinJob; extern int32 GPTJobAdj[8][12];
extern float GPTTeenWork;
static void PTComputeJobTargets(const UPTEcosystemSubsystem* E, int32 t, int32 OutHave[12], int32 OutWant[12])
{
	for (int32 k = 0; k < 12; ++k) { OutHave[k] = 0; OutWant[k] = 0; }
	if (!E || !E->TSoc.IsValidIndex(t) || !E->GetTribes().IsValidIndex(t)) return;
	const FPTTribeSoc& TS = E->TSoc[t]; const ETribe Tr = E->GetTribes()[t].Tribe;
	const UPTSpeciesData* HD = E->GetHumanData(); const float Mat = HD ? FMath::Max(1.f, HD->MaturityDays) : 100.f;
	const TArray<FPTAgent>& Ag = E->GetAgents();
	int32 Workers = 0, Adults = 0, Kids = 0, Hurt = 0;
	for (int32 i = 0; i < Ag.Num(); ++i)
	{
		const FPTAgent& A = Ag[i];
		if (!A.bAlive || A.Tribe != t || !E->Soc.IsValidIndex(i) || !E->Soc[i].bInit || !E->FamHuman(i)) continue;
		if (A.AgeDays < Mat * 0.6f) { ++Kids; continue; }
		if (A.AgeDays < Mat * GPTTeenWork) continue;
		++Workers; if (A.AgeDays >= Mat) { ++Adults; if (A.Wounds > 25.f || E->Soc[i].Injury) ++Hurt; }
		const int32 J = FMath::Clamp((int32)E->Soc[i].Job, 0, 11); OutHave[J]++;
	}
	float W[12] = { 0, 0.22f, 0.22f, 0.10f, 0.10f, 0.08f, 0.05f, 0.08f, Kids ? 0.07f : 0.f, 0.04f, 0, 0 };
	if (TS.Priority == 1) { W[1] += 0.12f; W[5] += 0.06f; W[4] -= 0.04f; }
	if (TS.Priority == 2) { W[1] += 0.15f; W[2] += 0.2f; W[3] -= 0.05f; W[4] -= 0.06f; W[5] -= 0.04f; }
	if (TS.Priority == 3) { W[3] += 0.05f; W[4] += 0.05f; }
	if (TS.Priority == 4) { W[6] += 0.06f; W[9] += 0.04f; }
	if (Tr == ETribe::Neanderthal) W[1] += 0.08f; if (Tr == ETribe::Sapiens) W[3] += 0.05f; if (Tr == ETribe::Floresiensis) W[2] += 0.08f;
	UPTSettlementResourceSubsystem* Res = E->GetRes(); UPTTimeSubsystem* Tm = E->GetTime();
	const int32 Food = Res ? Res->GetAmount(Tr, EResourceType::Food) : 100;
	const int32 Hides = Res ? Res->GetAmount(Tr, EResourceType::Hides) : 50;
	const int32 Wood = Res ? Res->GetAmount(Tr, EResourceType::Wood) : 50;
	const bool bWinter = Tm && Tm->GetSeason() == ESeason::Winter;
	const float PerHead = Food / FMath::Max(1.f, (float)FMath::Max(1, TS.Pop));
	if (PerHead < 3.f) { W[1] += 0.10f; W[2] += 0.12f; W[4] -= 0.04f; }
	else if (Hides < TS.Pop && bWinter) { W[1] += 0.06f; W[5] += 0.08f; }
	else if (Wood < 20) { W[4] += 0.08f; }
	if (Hurt >= 2) W[6] += 0.06f;
	float WS = 0.f; for (int32 k = 1; k < 10; ++k) { W[k] = FMath::Max(0.f, W[k]); WS += W[k]; }
	if (WS > 0.001f) for (int32 k = 1; k < 10; ++k) OutWant[k] = FMath::Max(k == 1 || k == 2 ? 1 : 0, FMath::RoundToInt(W[k] / WS * Workers));
	OutWant[9] = FMath::Min(OutWant[9], 1); if (Adults >= 6) OutWant[9] = FMath::Max(OutWant[9], 1);
	if (t >= 0 && t < 8) for (int32 k = 1; k < 10; ++k) OutWant[k] = FMath::Max(0, OutWant[k] + GPTJobAdj[t][k]);
}
static FAutoConsoleCommandWithWorldAndArgs GPTUIOpenCmd(TEXT("pt.ui.open"), TEXT("pt.ui.open <jobs|chron|research|faith|tribes|captives|clan|jobpick|none>: open a HUD panel"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* Wld) { const FString W = A.Num() ? A[0].ToLower() : FString(); GPTJobsOpen = W == TEXT("jobs"); GPTChronOpen = W == TEXT("chron"); GPTJobPick = W == TEXT("jobpick"); if (UPTEcosystemSubsystem* E = Wld ? Wld->GetSubsystem<UPTEcosystemSubsystem>() : nullptr) { if (W == TEXT("research")) E->UIPanel = 1; else if (W == TEXT("chron")) E->UIPanel = 3; else if (W == TEXT("faith")) E->UIPanel = 4; else if (W == TEXT("tribes")) E->UIPanel = 6; else if (W == TEXT("captives")) E->UIPanel = 7; else if (W == TEXT("clan")) E->UIPanel = 8; else E->UIPanel = 0; } }));
static FAutoConsoleCommandWithWorldAndArgs GPTUIToastCmd(TEXT("pt.ui.toast"), TEXT("pt.ui.toast <kind 0-6> <text>: show an event toast (tests)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { FPTToast To; To.Kind = A.Num() ? FCString::Atoi(*A[0]) : 0; for (int32 k = 1; k < A.Num(); ++k) To.Text += (k > 1 ? TEXT(" ") : TEXT("")) + A[k]; To.T0 = W ? W->GetRealTimeSeconds() : 0.f; GPTToasts.Add(To); }));
extern int32 GPTPausePage;
static FAutoConsoleCommandWithWorldAndArgs GPTUITestCmd(TEXT("pt.ui.test"), TEXT("pt.ui.test <rename NAME|typing|opts|pause>: UI test hooks"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E || !A.Num()) return; const FString K = A[0];
	if (K == TEXT("rename") && A.Num() > 1 && E->Soc.IsValidIndex(E->Selected)) { E->Soc[E->Selected].Name = A[1]; GPTRenaming = 0; }
	else if (K == TEXT("typing") && E->Soc.IsValidIndex(E->Selected)) { GPTRenaming = 1; GPTRenameBuf = E->Soc[E->Selected].Name + TEXT("a"); }
	else if (K == TEXT("opts")) { E->UIMode = 3; GPTPausePage = 1; }
	else if (K == TEXT("dog")) { GPTSelDog = 0; }
	else if (K == TEXT("tribes")) { E->UIPanel = 6; GPTDipSel = A.Num() > 1 ? FCString::Atoi(*A[1]) : -1; } // 16 Dec: trade screen, optionally with a tribe picked
	else if (K == TEXT("demolish")) { GPTDemolish = true; GPTDemoPend = -1; for (int32 i = 0; i < E->Sites.Num(); ++i) if (E->Sites[i].Tribe == E->UITribe) { GPTDemoPend = i; break; } }
	else if (K == TEXT("demolishyes")) { if (E->Sites.IsValidIndex(GPTDemoPend)) E->PTDemolishSite(GPTDemoPend); GPTDemoPend = -1; GPTDemolish = false; }
	else if (K == TEXT("select")) { for (int32 i = 0; i < E->GetAgents().Num(); ++i) if (E->GetAgents()[i].bAlive && E->GetAgents()[i].Tribe == E->UITribe && E->FamHuman(i) && E->Soc.IsValidIndex(i) && E->Soc[i].bInit) { E->Selected = i; E->SelSet.Reset(); E->SelSet.Add(i); E->SelStore = INDEX_NONE; break; } }
	else if (K == TEXT("store")) { for (int32 i = 0; i < E->Stores.Num(); ++i) if (E->Stores[i].Tribe == E->UITribe && !E->Stores[i].bGround) { E->SelStore = i; E->Selected = INDEX_NONE; E->SelSet.Reset(); break; } }
	else if (K == TEXT("pause")) { E->UIMode = 3; GPTPausePage = 0; } }));
bool PTUIOver(float X, float Y) { for (const FBox2D& R : GPTUIRects) if (R.IsInside(FVector2D(X, Y))) return true; return false; }
bool PTUIConsume(UPTEcosystemSubsystem* E, float X, float Y) // the click hit a HUD widget: run it and swallow the click
{
	int32 Id = INDEX_NONE; for (int32 k = 0; k < GPTUIRects.Num(); ++k) if (GPTUIRects[k].IsInside(FVector2D(X, Y))) Id = GPTUIIds[k];
	if (Id == INDEX_NONE || !E) return false;
	UPTTimeSubsystem* Tm = E->GetTime(); const int32 t = E->UITribe;
	PTUISound(E->GetWorld(), (Id == 200 || (Id >= 211 && Id <= 213)) ? 2 : 0);
	if (Id >= 700 && Id < 760) { E->PlaceType = Id - 700; E->bGhostLock = false; GPTDemolish = false; UE_LOG(LogTemp, Log, TEXT("[PTBuild] placing type %d"), Id - 700); return true; }
	if (Id == 210) { GPTDemolish = !GPTDemolish; GPTDemoPend = -1; E->PlaceType = -1; return true; }
	if (Id == 221) { GPTDemoPend = -1; return true; }
	if (Id == 220) { if (E->Sites.IsValidIndex(GPTDemoPend)) { E->PTDemolishSite(GPTDemoPend); PTUISound(E->GetWorld(), 3); } GPTDemoPend = -1; GPTDemolish = false; return true; }
	if (Id >= 1000 && Id < 1000 + E->Sites.Num()) { GPTDemoPend = Id - 1000; return true; }
	if (Id == 303 && E->Soc.IsValidIndex(E->Selected)) { GPTRenaming = 1; GPTRenameBuf = E->Soc[E->Selected].Name; return true; }
	if (Id == 257 && E->Sites.IsValidIndex(E->SelSite)) { E->PTDemolishSite(E->SelSite); PTUISound(E->GetWorld(), 3); return true; }
	if (Id == 304 && E->TSoc.IsValidIndex(t)) { static const TCHAR* CN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") }; GPTRenaming = 3; GPTRenameBuf = !E->TSoc[t].CustomClanName.IsEmpty() ? E->TSoc[t].CustomClanName : FString::Printf(TEXT("%s Clan"), CN[FMath::Clamp((int32)E->GetTribes()[t].Tribe, 0, 3)]); return true; }
	if (Id == 305 && GPTSelDog != INDEX_NONE) { GPTRenaming = 2; GPTRenameBuf = PTDogName(GPTSelDog); return true; }
	if (Id == 306) { GPTSelDog = INDEX_NONE; GPTRenaming = 0; return true; }
	if (Id == 250) { GPTRosterOpen = !GPTRosterOpen; return true; }
	if (Id == 251) { GPTRosterPage = FMath::Max(0, GPTRosterPage - 1); return true; }
	if (Id == 252) { GPTRosterPage++; return true; }
	if (Id == 253) { GPTPinsOpen = !GPTPinsOpen; return true; }
	if (Id == 254) { E->SelStore = INDEX_NONE; return true; }
	if (Id == 255) { E->SelSite = INDEX_NONE; return true; }
	if (Id == 256 && E->Sites.IsValidIndex(E->SelSite))
	{
		FPTSite& St = E->Sites[E->SelSite]; St.bRepairing = true;
		E->SocLogAt(t, FString::Printf(TEXT("Builders dispatched to repair %s."), PTBuildDefs().IsValidIndex(St.Type) ? PTBuildDefs()[St.Type].Name : TEXT("building")), St.Pos);
		return true;
	}
	if (Id == 258) { E->FollowAgent = INDEX_NONE; return true; }
	if (Id >= 560 && Id <= 562)
	{
		E->SquadFormation = Id - 560;
		if (E->SelSet.Num() >= 2)
		{
			FVector Cent = FVector::ZeroVector; int32 Cnt = 0;
			for (int32 sid : E->SelSet) if (E->GetAgents().IsValidIndex(sid)) { Cent += E->GetAgents()[sid].Pos; ++Cnt; }
			if (Cnt > 0) E->IssueSquadOrder(E->SquadMode == 2 ? 2 : 0, Cent / (float)Cnt);
		}
		return true;
	}
	if (Id >= 565 && Id <= 568)
	{
		const int32 Mode = Id - 565;
		E->SquadMode = Mode;
		if (Mode == 2 || Mode == 3) E->IssueSquadOrder(Mode, FVector::ZeroVector);
		return true;
	}
	if (Id == 202)
	{
		GPTUnreadChron = 0;
		for (int32 k = E->Events.Num() - 1; k >= 0; --k)
		{
			const auto& Ev = E->Events[k];
			if (Ev.Tribe != t) continue;
			if (E->GetAgents().IsValidIndex(Ev.Agent) && E->GetAgents()[Ev.Agent].bAlive) { E->FollowAgent = Ev.Agent; if (E->GetAgents()[Ev.Agent].Tribe == t) { E->Selected = Ev.Agent; E->SelSet.Reset(); E->SelSet.Add(Ev.Agent); } }
			if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) Pn->SetActorLocation(FVector(Ev.Pos.X, Ev.Pos.Y, Pn->GetActorLocation().Z));
			return true;
		}
		if (E->GetTribes().IsValidIndex(t)) if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { const FVector V = E->GetTribes()[t].Village; Pn->SetActorLocation(FVector(V.X, V.Y, Pn->GetActorLocation().Z)); }
		return true;
	}
	if (Id >= 10000 && Id < 20000)
	{
		const int32 AgIdx = Id - 10000;
		if (E->GetAgents().IsValidIndex(AgIdx))
		{
			const double Now = FPlatformTime::Seconds();
			const bool bDouble = (E->Selected == AgIdx) || (GPTLastClickRoster == AgIdx && (Now - GPTLastClickRosterT) < 0.55);
			E->Selected = AgIdx; E->SelSet.Reset(); E->SelSet.Add(AgIdx); GPTSelDog = INDEX_NONE; E->SelStore = INDEX_NONE; E->SelSite = INDEX_NONE; GPTJobPick = false;
			if (bDouble)
			{
				E->FollowAgent = AgIdx;
				if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn())
					Pn->SetActorLocation(FVector(E->GetAgents()[AgIdx].Pos.X, E->GetAgents()[AgIdx].Pos.Y, Pn->GetActorLocation().Z));
			}
			GPTLastClickRoster = AgIdx; GPTLastClickRosterT = Now;
		}
		return true;
	}
	if (Id >= 20000 && Id < 30000)
	{
		const int32 StIdx = Id - 20000;
		if (E->Stores.IsValidIndex(StIdx)) { E->SelStore = StIdx; E->Selected = INDEX_NONE; E->SelSet.Reset(); GPTSelDog = INDEX_NONE; }
		return true;
	}
	if (Id >= 600 && Id < 600 + 4096) { GPTSelDog = Id - 600; E->Selected = INDEX_NONE; E->SelSet.Reset(); return true; }
	if (Id == 100) { if (Tm && Tm->GetGameSpeed() > 0.f) Tm->TogglePause(); }
	else if (Id >= 101 && Id <= 103) { if (Tm) { if (Tm->GetGameSpeed() <= 0.f) Tm->TogglePause(); Tm->SetGameSpeed(Id == 101 ? 1.f : Id == 102 ? 3.f : 8.f); } }
	else if (Id >= 110 && Id <= 117) { GPTBuildTab = Id - 110; }
	else if (Id == 200) { GPTUnreadChron = 0; const bool bOpen = !(E->UIPanel == 3 || GPTChronOpen); E->UIPanel = bOpen ? 3 : 0; GPTChronOpen = bOpen; GPTJobsOpen = false; }
	else if (Id == 211) { E->UIPanel = E->UIPanel == 1 ? 0 : 1; GPTChronOpen = false; GPTJobsOpen = false; }
	else if (Id == 212) { E->UIPanel = E->UIPanel == 4 ? 0 : 4; GPTChronOpen = false; GPTJobsOpen = false; }
	else if (Id >= 870 && Id <= 872) { if (t >= 0 && t < 4 && E->Religion[t] != Id - 870) { E->SetReligion(t, Id - 870); PTUISound(E->GetWorld(), 3); } } // 17 Dec: faith screen
	else if (Id == 213) { GPTJobsOpen = !GPTJobsOpen; if (GPTJobsOpen) { E->UIPanel = 0; GPTChronOpen = false; } }
	else if (Id == 217) { E->UIPanel = E->UIPanel == 6 ? 0 : 6; GPTDipMsg.Empty(); GPTChronOpen = false; GPTJobsOpen = false; }
	else if (Id == 218) { E->UIPanel = E->UIPanel == 7 ? 0 : 7; GPTCapMsg.Empty(); GPTChronOpen = false; GPTJobsOpen = false; }
	else if (Id == 219) { E->UIPanel = E->UIPanel == 8 ? 0 : 8; GPTClanMsg.Empty(); GPTChronOpen = false; GPTJobsOpen = false; }
	else if (Id == 224) { E->bMigratePickMode = !E->bMigratePickMode; if (E->bMigratePickMode) { E->PlaceType = -1; GPTDemolish = false; } }
	else if (Id == 945) { const bool bOk = E->CallBigHunt(t, GPTClanMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 940) { const bool bOk = E->MediateDisputes(t, GPTClanMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 941) { const bool bOk = E->ArrangeClanFeast(t, GPTClanMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 942) { const bool bOk = E->TameCampDog(t, (uint8)(E->Dogs.Num() % 3), GPTClanMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 307 && GPTSelDog != INDEX_NONE) { E->CycleDogRole(GPTSelDog, GPTClanMsg); PTUISound(E->GetWorld(), 3); }
	else if (Id >= 50000 && Id < 55000) { E->CycleDogRole(Id - 50000, GPTClanMsg); PTUISound(E->GetWorld(), 3); }
	else if (Id >= 880 && Id <= 882) { E->SetCaptivePolicy(t, (EPTCaptivePolicy)(Id - 880), GPTCapMsg); PTUISound(E->GetWorld(), 3); }
	else if (Id == 883) { const bool bOk = E->DeployGuardSweep(t, GPTCapMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 884) { const bool bOk = E->FreeAllCaptives(t, GPTCapMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 900 && Id <= 904) { const bool bOk = E->SetSpiritPath(t, (uint8)(Id - 900), GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 910 && Id <= 915) { const bool bOk = E->UnlockTenet(t, Id - 910, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 920 && Id <= 925) { const bool bOk = E->InvokeRitual(t, Id - 920, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 930) { const bool bOk = E->DarkStartSacrifice(t, INDEX_NONE, false, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); if (bOk) E->UIPanel = 0; } // 19 Dec: dark faith rites (adults only); the panel closes so the altar rite is seen
	else if (Id == 931) { const bool bOk = E->DarkBloodMoonRite(t, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 932) { const bool bOk = E->DarkRaiseSkullStakes(t, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 933) { if (t >= 0 && t < 4 && E->Religion[t] != 2) { E->SetReligion(t, 2); GPTFaithMsg = TEXT("The tribe turns to the dark faith. Raise an altar of blood to feed it."); } PTUISound(E->GetWorld(), 3); }
	else if (Id >= 970 && Id <= 975) { const bool bOk = E->CaravanTrade(t, Id - 970, GPTDipMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 950 || Id == 951) { const bool bOk = E->CaravanTrade(t, 10 + (Id - 950), GPTDipMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 955) { const bool bOk = E->HarvestStarMetal(t, GPTDipMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 956) { const bool bOk = E->ForgeStarMetalWeapon(t, GPTDipMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 960) { const int32 Rv = (E->GetTribes().IsValidIndex(GPTDipSel) && GPTDipSel != t) ? GPTDipSel : ((t + 1) % FMath::Max(1, E->GetTribes().Num())); const bool bOk = E->LaunchChieftainDuel(t, Rv, GPTDipMsg, false); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 961) { const int32 Rv = (E->GetTribes().IsValidIndex(GPTDipSel) && GPTDipSel != t) ? GPTDipSel : ((t + 1) % FMath::Max(1, E->GetTribes().Num())); const bool bOk = E->LaunchWarbandRaid(t, Rv, GPTDipMsg, false); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 962) { const bool bOk = E->HoldSeasonalFestival(t, GPTFaithMsg, false); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 963) { const uint8 NextB = E->TSoc.IsValidIndex(t) ? (uint8)((E->TSoc[t].ActiveAncestralBoon % 3) + 1) : 1; const bool bOk = E->InvokeAncestralBoon(t, NextB, GPTFaithMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 30000 && Id < 35000) { E->CycleCaptiveLabor(Id - 30000, GPTCapMsg); PTUISound(E->GetWorld(), 3); }
	else if (Id >= 35000 && Id < 40000) { const bool bOk = E->IntegrateCaptive(Id - 35000, GPTCapMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 40000 && Id < 45000) { const bool bOk = E->RansomCaptive(Id - 40000, GPTCapMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 45000 && Id < 50000) { const bool bOk = E->FreeCaptive(Id - 45000, GPTCapMsg); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id >= 800 && Id < 840) { const int32 b = (Id - 800) / 10, k = (Id - 800) % 10; if (k == 0) GPTDipSel = GPTDipSel == b ? -1 : b; else { FString Out; const bool bOk = E->PlayerDiplo(b, k, 0, 0, 0, 0, Out); GPTDipMsg = Out; PTUISound(E->GetWorld(), bOk ? 3 : 0); } }
	else if (Id >= 850 && Id <= 857) { const int32 k = Id - 850; int32& Kd = k < 4 ? GPTDipOf : GPTDipAs; int32& N = k < 4 ? GPTDipOfN : GPTDipAsN; switch (k % 4) { case 0: Kd = (Kd + 8) % 9; break; case 1: Kd = (Kd + 1) % 9; break; case 2: N = FMath::Max(5, N - 5); break; default: N = FMath::Min(200, N + 5); break; } }
	else if (Id == 860 && E->GetTribes().IsValidIndex(GPTDipSel)) { static const int32 TK[9] = { 3, 0, 1, 2, 4, 6, 7, 8, 9 }; FString Out; const bool bOk = E->PlayerDiplo(GPTDipSel, 0, TK[GPTDipOf], GPTDipOfN, TK[GPTDipAs], GPTDipAsN, Out); GPTDipMsg = Out; PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 214) E->SetPaused(true);
	else if (Id == 215) E->bHowTo = !E->bHowTo; else if (Id == 216 && E->GetTribes().IsValidIndex(t)) { if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { E->FollowAgent = INDEX_NONE; const FVector V = E->GetTribes()[t].Village; Pn->SetActorLocation(FVector(V.X, V.Y, Pn->GetActorLocation().Z)); } } /* home: camera back over your camp */
	else if (Id >= 230 && Id < 240 && GPTToasts.IsValidIndex(Id - 230)) // S32: Go there
	{
		const FPTToast& To = GPTToasts[Id - 230];
		if (E->GetAgents().IsValidIndex(To.Agent) && E->GetAgents()[To.Agent].bAlive) { E->FollowAgent = To.Agent; if (E->GetAgents()[To.Agent].Tribe == t) { E->Selected = To.Agent; E->SelSet.Reset(); E->SelSet.Add(To.Agent); } }
		if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { if (!(E->GetAgents().IsValidIndex(To.Agent) && E->GetAgents()[To.Agent].bAlive)) E->FollowAgent = INDEX_NONE; Pn->SetActorLocation(FVector(To.Pos.X, To.Pos.Y, Pn->GetActorLocation().Z)); }
		UE_LOG(LogTemp, Log, TEXT("[PTEvent] go there: agent %d at (%.0f,%.0f)"), To.Agent, To.Pos.X, To.Pos.Y);
	}
	else if (Id == 300) E->FollowAgent = E->FollowAgent == E->Selected ? INDEX_NONE : E->Selected;
	else if (Id == 301) GPTJobPick = !GPTJobPick;
	else if (Id == 302) { E->InspectorTab = (E->InspectorTab == 1 ? 0 : 1); E->bFamTree = false; }
	else if (Id >= 350 && Id <= 352) { E->InspectorTab = Id - 350; GPTJobPick = false; }
	else if (Id == 360 || Id == 361) // Cycle < / > selected villager, building, or dog
	{
		const int32 Dir = (Id == 361) ? 1 : -1;
		if (E->GetAgents().IsValidIndex(E->Selected) && E->IsPerson(E->Selected))
		{
			TArray<int32> List; const auto& Ag = E->GetAgents();
			for (int32 i = 0; i < Ag.Num(); ++i) if (Ag[i].bAlive && Ag[i].Tribe == t && E->FamHuman(i) && E->Soc.IsValidIndex(i) && E->Soc[i].bInit) List.Add(i);
			if (List.Num() > 0) { const int32 Cur = List.IndexOfByKey(E->Selected); const int32 Nxt = List[(Cur >= 0 ? (Cur + Dir + List.Num()) % List.Num() : 0)]; E->Selected = Nxt; E->SelSet.Reset(); E->SelSet.Add(Nxt); E->SelSite = INDEX_NONE; GPTSelDog = INDEX_NONE; }
		}
		else if (E->Sites.IsValidIndex(E->SelSite))
		{
			TArray<int32> List;
			for (int32 i = 0; i < E->Sites.Num(); ++i) if (E->Sites[i].Tribe == t) List.Add(i);
			if (List.Num() > 0) { const int32 Cur = List.IndexOfByKey(E->SelSite); E->SelSite = List[(Cur >= 0 ? (Cur + Dir + List.Num()) % List.Num() : 0)]; }
		}
		else if (E->InspectObj.bActive && E->Selected == INDEX_NONE && E->SelSite == INDEX_NONE) { E->InspectCycle(Dir); }
		else if (E->Dogs.IsValidIndex(GPTSelDog))
		{
			TArray<int32> List;
			for (int32 i = 0; i < E->Dogs.Num(); ++i) if (E->Dogs[i].bAlive && E->Dogs[i].Tribe == t) List.Add(i);
			if (List.Num() > 0) { const int32 Cur = List.IndexOfByKey(GPTSelDog); GPTSelDog = List[(Cur >= 0 ? (Cur + Dir + List.Num()) % List.Num() : 0)]; }
		}
	}
	else if (Id == 371 && E->InspectObj.bActive) { const bool bOk = E->InspectGather(); PTUISound(E->GetWorld(), bOk ? 3 : 0); }
	else if (Id == 372 && E->InspectObj.bActive) { E->InspectorTab = E->InspectorTab == 1 ? 0 : 1; }
	else if (Id == 362) // Center camera on selected object
	{
		FVector Tgt = FVector::ZeroVector; bool bHas = false;
		if (E->InspectObj.bActive) { Tgt = E->InspectObj.Pos; bHas = true; }
		if (E->GetAgents().IsValidIndex(E->Selected)) { Tgt = E->GetAgents()[E->Selected].Pos; bHas = true; }
		else if (E->Sites.IsValidIndex(E->SelSite)) { Tgt = E->Sites[E->SelSite].Pos; bHas = true; }
		else if (E->Dogs.IsValidIndex(GPTSelDog)) { Tgt = E->Dogs[GPTSelDog].Pos; bHas = true; }
		if (bHas) if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { E->FollowAgent = INDEX_NONE; Pn->SetActorLocation(FVector(Tgt.X, Tgt.Y, Pn->GetActorLocation().Z)); }
	}
	else if (Id == 363) // Favorite / Pin toggle
	{
		if (E->InspectObj.bActive) E->InspectObj.bPinned = !E->InspectObj.bPinned;
		if (E->GetAgents().IsValidIndex(E->Selected)) { if (E->FavAgents.Contains(E->Selected)) E->FavAgents.Remove(E->Selected); else E->FavAgents.Add(E->Selected); }
		else if (E->Sites.IsValidIndex(E->SelSite)) { if (E->FavSites.Contains(E->SelSite)) E->FavSites.Remove(E->SelSite); else E->FavSites.Add(E->SelSite); }
	}
	else if (Id == 364 && E->Sites.IsValidIndex(E->SelSite)) // Pause building construction/work
	{
		E->Sites[E->SelSite].bPaused = !E->Sites[E->SelSite].bPaused;
	}
	else if (Id == 369) // Close unified inspector
	{
		E->ClearInspectObj();
		E->Selected = INDEX_NONE; E->SelSet.Reset(); E->SelSite = INDEX_NONE; E->SelStore = INDEX_NONE; GPTSelDog = INDEX_NONE; E->bFamTree = false; GPTJobPick = false; GPTRenaming = 0;
	}
	else if (Id == 398) { E->bHowTo = false; }
	else if (Id == 399) { E->UIPanel = 0; GPTChronOpen = false; GPTJobsOpen = false; E->bFamTree = false; GPTDemoPend = -1; GPTRenaming = 0; }
	else if (Id == 329) { GPTPinJob.Remove(E->Selected); GPTJobPick = false; }
	else if (Id >= 331 && Id <= 339 && E->Soc.IsValidIndex(E->Selected) && !E->FamChild(E->Selected))
	{
		const int32 J = Id - 330; GPTPinJob.Add(E->Selected, (uint8)J); E->Soc[E->Selected].Job = (EPTJob)J; GPTJobPick = false;
	}
	else if (Id == 400 && GPTMiniRect.bIsValid)
	{
		const FVector2D U = (FVector2D(X, Y) - GPTMiniRect.Min) / GPTMiniRect.GetSize(); const FVector2D W = GPTMiniWorld.Min + U * GPTMiniWorld.GetSize();
		if (APlayerController* PC = E->GetWorld()->GetFirstPlayerController()) if (APawn* Pn = PC->GetPawn()) { E->FollowAgent = INDEX_NONE; Pn->SetActorLocation(FVector(W.X, W.Y, Pn->GetActorLocation().Z)); }
	}
	else if (Id >= 502 && Id <= 519 && t >= 0 && t < 8) { const int32 J = (Id - 500) / 2; GPTJobAdj[t][J] = FMath::Clamp(GPTJobAdj[t][J] + ((Id & 1) ? 1 : -1), -6, 6); }
	else if (Id == 520 && t >= 0 && t < 8) { for (int32 j = 0; j < 12; ++j) GPTJobAdj[t][j] = 0; }
	else if (Id == 380 || Id == 381 || Id == 382 || Id == 383) { extern bool PTIntroHandleClick(int32 Id); PTIntroHandleClick(Id); }
	return true;
}

// S14: the first unfinished site: construction stage and materials delivered / needed
static FString PTSiteSummary(const UPTEcosystemSubsystem* E, int32 t)
{
	for (const FPTSite& X : E->Sites) if (X.Tribe == t && !X.bDone && PTBuildDefs().IsValidIndex(X.Type))
	{
		const FPTBuildDef& D = PTBuildDefs()[X.Type]; const int32 Need = D.Wood + D.Stone + D.Hides + D.Grass + D.Poles;
		static const TCHAR* SN[4] = { TEXT("site"), TEXT("frame"), TEXT("thatching"), TEXT("done") };
		return FString::Printf(TEXT("(%s: %s %d%%, materials %d/%d%s)"), D.Name, SN[FMath::Clamp(X.Stage, 0, 3)], (int32)(X.Progress * 100.f), X.Got, Need, X.bWaiting ? TEXT(" WAITING") : TEXT(""));
	}
	return FString();
}
static TAutoConsoleVariable<int32> CVarPTShowFps(TEXT("pt.showfps"), 0, TEXT("Show an fps readout in the HUD"));
static UTexture2D* PTTitleTex() { return LoadObject<UTexture2D>(nullptr, TEXT("/Game/PrimalTribes/FX/T_PT_Title.T_PT_Title"), nullptr, LOAD_NoWarn | LOAD_Quiet); }

void APTHUD::DrawHowTo(bool bMenu)
{
	const float s = UIScale();
	const float SW = Canvas->ClipX, SH = Canvas->ClipY;
	const float Pad = 32.f * s, CloseSz = 36.f * s, KeySc = 0.78f * s, DescSc = 0.74f * s, FootSc = 0.66f * s;
	static const TCHAR* Rows[][2] = {
		{ TEXT("W A S D  /  screen edge"), TEXT("Pan the camera") }, { TEXT("Mouse wheel"), TEXT("Zoom") }, { TEXT("Q / E,  middle-drag"), TEXT("Rotate") },
		{ TEXT("Left-click"), TEXT("Select a person (needs, family, life story)") }, { TEXT("B"), TEXT("Build menu: click an item, click the ground (X rotates, right-click cancels)") },
		{ TEXT("R"), TEXT("Research tree and eras") }, { TEXT("C"), TEXT("Tribe chronicle") }, { TEXT("T"), TEXT("Switch the tribe you watch") },
		{ TEXT("1 / 2 / 3"), TEXT("Game speed") }, { TEXT("Space"), TEXT("Pause time") }, { TEXT("Esc"), TEXT("Menu (resume, main menu, quit)") }, { TEXT("F1"), TEXT("Show this help again") }, { TEXT("I"), TEXT("Hut roofs off / on (look inside the homes)") },
		{ TEXT("~  pt.attack croc villager"), TEXT("Console: crocodile ambush at the river (or deer; add 1 1 to escape)") } };
	const int32 NRows = UE_ARRAY_COUNT(Rows);
	float KeyCol = 0.f;
	for (int32 i = 0; i < NRows; ++i) KeyCol = FMath::Max(KeyCol, PTUI::Size(*this, Rows[i][0], KeySc, 0).X);
	KeyCol += 28.f * s;
	float W = FMath::Min(SW - 40.f * s, FMath::Max(820.f * s, Pad + KeyCol + 460.f * s + Pad));
	W = FMath::Min(W, SW - 40.f * s);
	const float DescW = FMath::Max(160.f * s, W - Pad - KeyCol - Pad);
	const float LineH = 22.f * s, RowGap = 10.f * s;
	float BodyH = 0.f;
	for (int32 i = 0; i < NRows; ++i)
	{
		const int32 Lines = FMath::Max(1, PTUI::WrapCount(*this, Rows[i][1], DescW, DescSc, 0, 3));
		BodyH += FMath::Max(LineH, Lines * LineH) + RowGap;
	}
	const FString Foot = bMenu ? FString(TEXT("Click to go back")) : FString(TEXT("Your people live on their own: they hunt, build, research, pray and fight. Guide them. Click or press any key to start."));
	const int32 FootLines = FMath::Max(1, PTUI::WrapCount(*this, Foot, W - Pad * 2.f, FootSc, 0, 3));
	const float FootH = FootLines * 20.f * s + 16.f * s;
	float H = 78.f * s + BodyH + FootH + 18.f * s;
	H = FMath::Min(H, SH - 36.f * s);
	float X = bMenu ? FMath::Min(SW * 0.42f, SW - W - 20.f * s) : (SW - W) * 0.5f;
	X = FMath::Clamp(X, 16.f * s, FMath::Max(16.f * s, SW - W - 16.f * s));
	float Y = FMath::Clamp((SH - H) * 0.5f, 16.f * s, FMath::Max(16.f * s, SH - H - 16.f * s));
	Box(X, Y, W, H, FLinearColor(0.05f, 0.035f, 0.02f, 0.92f)); PTUI::Hit(X, Y, W, H, 0);
	PTUI::TextClip(*this, TEXT("How to play"), X + Pad, Y + 18.f * s, W - Pad - CloseSz - 28.f * s, 1.15f * s, FLinearColor(1.f, 0.82f, 0.5f), 2);
	PTUI::Button(*this, X + W - CloseSz - 14.f * s, Y + 12.f * s, CloseSz, CloseSz, s, FString(), 398, TEXT("ui_close"));
	float y = Y + 72.f * s;
	for (int32 i = 0; i < NRows; ++i)
	{
		PTUI::TextClip(*this, Rows[i][0], X + Pad, y, KeyCol - 16.f * s, KeySc, FLinearColor(1.f, 0.9f, 0.6f), 0);
		const int32 Lines = PTUI::Wrap(*this, Rows[i][1], X + Pad + KeyCol, y, DescW, DescSc, FLinearColor(0.92f, 0.88f, 0.8f), 0, LineH, 3);
		y += FMath::Max(LineH, Lines * LineH) + RowGap;
	}
	PTUI::Wrap(*this, Foot, X + Pad, Y + H - FootH, W - Pad * 2.f, FootSc, FLinearColor(0.75f, 0.72f, 0.65f), 0, 20.f * s, 3);
	if (bMenu) // credits for CC BY 4.0 assets (all others are original, CC0 or project-owned; full list in ASSET_LICENSES.csv)
	{
		static const TCHAR* Cr[] = { TEXT("Cranium with injuries - 260727 by Historiska (Swedish History Museum), CC BY 4.0"), TEXT("Wooly Mammoth Skull by JackalopeODDsENDs, CC BY 4.0"),
			TEXT("Komodo Dragon Skull Cast by Wesleyan University, CC BY 4.0"), TEXT("Red deer antler by tuliii, CC BY 4.0"), TEXT("Nile Crocodile (Crocodylus niloticus) Animated by Animal Animator, CC BY 4.0"), TEXT("Woolly mammoth and calf models by Vinish Kapoor (Vinish.Dev), CC BY 4.0"), TEXT("Mammoth with baby scan by 3dhdscan, CC BY 4.0"), TEXT("Licence: https://creativecommons.org/licenses/by/4.0/") , TEXT("Rainbow Trout - Redband by eb78 (E.A.Cornell), CC BY 4.0"), TEXT("Robin_ Bird by Assets_Animated, CC BY 4.0 (songbird, raven, vulture)"), TEXT("Great blue heron by faerbogdan99 / Fayer Wildlife 3D, CC BY 4.0") };
		const int32 NCr = UE_ARRAY_COUNT(Cr); const float CX = 30.f * s, CW = FMath::Max(300.f * s, FMath::Min(X - 50.f * s, SW * 0.38f));
		float CH = 48.f * s; for (int32 i = 0; i < NCr; ++i) CH += FMath::Max(1, PTUI::WrapCount(*this, Cr[i], CW - 36.f * s, 0.52f * s, 0, 2)) * 18.f * s + 4.f * s;
		const float CY = FMath::Max(16.f * s, SH - CH - 20.f * s);
		if (CY + CH > SH - 8.f * s) CH = FMath::Max(48.f * s, SH - 8.f * s - CY);
		Box(CX, CY, CW, CH, FLinearColor(0.05f, 0.035f, 0.02f, 0.92f));
		PTUI::Text(*this, TEXT("Credits"), CX + 16.f * s, CY + 8.f * s, 0.78f * s, FLinearColor(1.f, 0.82f, 0.5f), 2);
		float cy = CY + 40.f * s; for (int32 i = 0; i < NCr; ++i) { const int32 Ln = PTUI::Wrap(*this, Cr[i], CX + 18.f * s, cy, CW - 36.f * s, 0.52f * s, FLinearColor(0.85f, 0.82f, 0.75f), 0, 18.f * s, 2); cy += FMath::Max(1, Ln) * 18.f * s + 4.f * s; }
	}
}

float APTHUD::UIScale() const { return Canvas ? FMath::Clamp(FMath::Min(Canvas->ClipY / 1080.f, (Canvas->ClipX / 1920.f) * 1.15f), 0.62f, 2.5f) : 1.f; }

static const TCHAR* GPTTribeN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };

void APTHUD::Box(float X, float Y, float W, float H, const FLinearColor& C) { PTUI::Panel(*this, X, Y, W, H, 18.f * UIScale(), TEXT("T_UI_Panel"), FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(C.A / 0.78f, 0.6f, 1.f))); }
void APTHUD::Txt(const FString& S, float X, float Y, const FLinearColor& C, float Scale) { PTUI::Text(*this, S, X, Y, Scale * UIScale() * 0.74f, C, 0); }
void APTHUD::Bar(float X, float Y, float W, float V, const FLinearColor& C, const FString& Label)
{
	const float s = UIScale(); float x = X;
	if (!Label.IsEmpty()) { PTUI::Icon(*this, *Label, X, Y - 4.f * s, 22.f * s); x += 26.f * s; }
	PTUI::Meter(*this, x, Y, W - (x - X), 15.f * s, V / 100.f, C);
	if (!Label.IsEmpty()) PTUI::Text(*this, FString::Printf(TEXT("%s %d"), *Label, FMath::RoundToInt(V)), x + 6.f * s, Y - 2.f * s, 0.6f * s, PTUI::Cream, 1);
}


// ---- S31 options (v1.1 controls): presets incl. ULTRA, resolution, window mode, vsync, frame cap, upscaler/AA, shadows, view distance, motion blur, volume, FPS; two columns
extern int32 GPTHasGame, GPTPausePage, GPTOptQuality, GPTOptVol, GPTOptWindowed; bool PTHasAnySave(); bool PTCanSave(); void PTOptLoad(); FString PTOptValue(int32 Row); float PTOptSlider(int32 Row);
static void DrawOptionRows(AHUD& H, float X, float& y, float W, float s, TArray<FBox2D>& Rows, int32 Hover)
{
	PTOptLoad();
	struct FRw { const TCHAR* L; const TCHAR* Ic; int32 Ty; }; // 0 cycle, 1 check, 2 slider, 3 link, 4 back
	static const FRw R[] = { { TEXT("Graphics preset"), TEXT("weather_sun"), 0 }, { TEXT("Resolution"), TEXT("ui_map"), 0 }, { TEXT("Window mode"), TEXT("weather_cloud"), 0 }, { TEXT("VSync"), TEXT("time_daynight"), 1 },
		{ TEXT("Frame cap"), TEXT("act_research"), 0 }, { TEXT("Upscaler / AA"), TEXT("ui_search"), 0 }, { TEXT("Shadows"), TEXT("time_night"), 0 }, { TEXT("Foliage"), TEXT("res_berries"), 0 },
		{ TEXT("Post-Process"), TEXT("weather_sun"), 0 }, { TEXT("Effects"), TEXT("weather_storm"), 0 }, { TEXT("View distance"), TEXT("weather_fog"), 0 }, { TEXT("Anti-Aliasing"), TEXT("ui_search"), 0 },
		{ TEXT("Motion blur"), TEXT("weather_wind"), 1 }, { TEXT("Master volume"), TEXT("alert_warning"), 2 }, { TEXT("FPS counter"), TEXT("act_build"), 1 },
#if PT_NVIDIA
		{ TEXT("NVIDIA DLSS"), TEXT("ui_search"), 0 }, { TEXT("Ray Reconstruction"), TEXT("weather_sun"), 0 }, { TEXT("Frame Generation"), TEXT("act_research"), 0 }, { TEXT("NVIDIA Reflex"), TEXT("time_daynight"), 0 },
#endif
		{ TEXT("Controls"), TEXT("ui_settings"), 3 }, { TEXT("Back"), nullptr, 4 } };
	const int32 N = UE_ARRAY_COUNT(R); const float CW = (W - 30.f * s) * 0.5f, RH = 44.f * s; const float Y0 = y;
	for (int32 k = 0; k < N; ++k)
	{
		const int32 PC = (N + 1) / 2; const int32 col = k < PC ? 0 : 1; const float x = X + col * (CW + 30.f * s), yy = Y0 + (col ? k - PC : k) * (RH + 5.f * s);
		const int32 Row = Rows.Num(); const bool bH = Row == Hover;
		if (R[k].Ty == 4) { Rows.Add(FBox2D(FVector2D(x, yy + 4.f * s), FVector2D(x + 220.f * s, yy + 52.f * s))); PTUI::Panel(H, x, yy + 4.f * s, 220.f * s, 48.f * s, 0.f, bH ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal")); PTUI::Text(H, TEXT("BACK"), x + 110.f * s, yy + 15.f * s, 0.72f * s, PTUI::Cream, 2, 1); continue; }
		Rows.Add(FBox2D(FVector2D(x, yy), FVector2D(x + CW, yy + RH))); if (bH) H.DrawRect(FLinearColor(0.8f, 0.54f, 0.17f, 0.12f), x, yy, CW, RH);
		PTUI::Icon(H, R[k].Ic, x + 4.f * s, yy + 11.f * s, 30.f * s); PTUI::TextClip(H, R[k].L, x + 42.f * s, yy + 14.f * s, FMath::Max(40.f * s, CW - 258.f * s), 0.64f * s, PTUI::Cream, 0);
		const FString V = PTOptValue(k);
		if (R[k].Ty == 0) { const float dx = x + CW - 246.f * s, dw = 236.f * s; PTUI::Panel(H, dx, yy + 5.f * s, dw, 42.f * s, 0.f, bH ? TEXT("T_UI_Dropdown_Closed_Hover") : TEXT("T_UI_Dropdown_Closed_Normal")); PTUI::TextClip(H, V, dx + 16.f * s, yy + 14.f * s, dw - 52.f * s, 0.6f * s, PTUI::Cream, 0);
			if (UTexture2D* Ar = PTUITex(TEXT("T_UI_Dropdown_Arrow_Down"))) H.DrawTexture(Ar, dx + dw - 32.f * s, yy + 20.f * s, 20.f * s, 14.f * s, 0, 0, 1, 1, FLinearColor::White, BLEND_Translucent); }
		else if (R[k].Ty == 1) { const bool bOn = V == TEXT("On"); if (UTexture2D* Cb = PTUITex(bOn ? (bH ? TEXT("T_UI_Checkbox_On_Hover") : TEXT("T_UI_Checkbox_On")) : (bH ? TEXT("T_UI_Checkbox_Off_Hover") : TEXT("T_UI_Checkbox_Off")))) H.DrawTexture(Cb, x + CW - 50.f * s, yy + 8.f * s, 36.f * s, 36.f * s, 0, 0, 1, 1, FLinearColor::White, BLEND_Translucent); }
		else if (R[k].Ty == 2) { const float tx = x + CW - 246.f * s, tw = 212.f * s, ty = yy + 18.f * s; const float v = PTOptSlider(k);
			PTUI::Panel(H, tx, ty, tw, 16.f * s, 0.f, TEXT("T_UI_Slider_Track")); if (v > 0.01f) PTUI::Panel(H, tx + 4.f * s, ty + 4.f * s, (tw - 8.f * s) * v, 8.f * s, 0.f, TEXT("T_UI_Slider_Fill"));
			if (UTexture2D* Th = PTUITex(bH ? TEXT("T_UI_Slider_Thumb_Hover") : TEXT("T_UI_Slider_Thumb_Normal"))) H.DrawTexture(Th, tx + 4.f * s + (tw - 8.f * s) * v - 14.f * s, ty - 6.f * s, 28.f * s, 28.f * s, 0, 0, 1, 1, FLinearColor::White, BLEND_Translucent);
			PTUI::Text(H, V, tx - 10.f * s, yy + 14.f * s, 0.56f * s, PTUI::Dim, 0, 2); }
		else PTUI::Text(H, TEXT("View keys  >"), x + CW - 14.f * s, yy + 14.f * s, 0.6f * s, bH ? PTUI::Gold : PTUI::Dim, 0, 2);
	}
	y = Y0 + ((N + 1) / 2) * (RH + 8.f * s);
}

FString PTSaveInfo(const FString& Slot);
static void DrawSlotRows(AHUD& H, float X, float& y, float W, float s, TArray<FBox2D>& Rows, int32 Hover, bool bSave)
{ // S31 save / load slot list
	static const TCHAR* SL[4] = { TEXT("autosave"), TEXT("slot1"), TEXT("slot2"), TEXT("slot3") }; static const TCHAR* SN[4] = { TEXT("Autosave"), TEXT("Slot 1"), TEXT("Slot 2"), TEXT("Slot 3") };
	for (int32 k = bSave ? 1 : 0; k < 4; ++k)
	{
		const FString Info = PTSaveInfo(SL[k]); const bool bOn = bSave || !Info.IsEmpty(); const int32 Row = Rows.Num(); Rows.Add(FBox2D(FVector2D(X, y), FVector2D(X + W, y + 62.f * s))); const bool bH = Row == Hover && bOn;
		PTUI::Panel(H, X, y, W, 62.f * s, 0.f, !bOn ? TEXT("T_UI_Btn_Large_Disabled") : bH ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal"));
		PTUI::Icon(H, bSave ? TEXT("ui_save") : TEXT("ui_load"), X + 14.f * s, y + 13.f * s, 36.f * s, bOn ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f));
		PTUI::TextClip(H, FString(SN[k]).ToUpper(), X + 60.f * s, y + 8.f * s, W - 76.f * s, 0.62f * s, bOn ? (bH ? FLinearColor(1.f, 0.92f, 0.7f) : PTUI::Cream) : PTUI::Off, 2);
		PTUI::TextClip(H, Info.IsEmpty() ? FString(TEXT("Empty")) : Info, X + 60.f * s, y + 34.f * s, W - 76.f * s, 0.5f * s, PTUI::Dim, 4);
		y += 70.f * s;
	}
	const float bw = 220.f * s; const int32 Row = Rows.Num(); Rows.Add(FBox2D(FVector2D(X, y + 6.f * s), FVector2D(X + bw, y + 56.f * s)));
	PTUI::Panel(H, X, y + 6.f * s, bw, 50.f * s, 0.f, Row == Hover ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal")); PTUI::Text(H, TEXT("BACK"), X + bw * 0.5f, y + 18.f * s, 0.75f * s, PTUI::Cream, 2, 1); y += 66.f * s;
}
static void DrawControlsPage(AHUD& H, float SW, float SH, float s, TArray<FBox2D>& Rows, int32 Hover)
{ // ---- S31 keys (v1.1 keybind slots; read-only list for now)
	const float W = FMath::Min(980.f * s, SW - 40.f * s), HH = FMath::Min(640.f * s, SH - 40.f * s), X = (SW - W) * 0.5f, Y = (SH - HH) * 0.5f;
	H.DrawRect(FLinearColor(0, 0, 0, 0.5f), 0, 0, SW, SH);
	PTUI::Panel(H, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); const float PW = 330.f * s; PTUI::Panel(H, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
	PTUI::Text(H, TEXT("Controls"), X + W * 0.5f, Y - 14.f * s, 0.8f * s, PTUI::Cream, 2, 1);
	static const TCHAR* K[][2] = { { TEXT("Move camera"), TEXT("W A S D") }, { TEXT("Rotate camera"), TEXT("Q / E") }, { TEXT("Zoom"), TEXT("Mouse wheel") }, { TEXT("Select / place"), TEXT("Left mouse") }, { TEXT("Order / cancel"), TEXT("Right mouse") },
		{ TEXT("Box select"), TEXT("Drag left mouse") }, { TEXT("Follow person"), TEXT("F") }, { TEXT("Family tree"), TEXT("Y") }, { TEXT("Build bar"), TEXT("B") }, { TEXT("Research"), TEXT("R") }, { TEXT("Chronicle"), TEXT("C") },
		{ TEXT("Faith"), TEXT("G") }, { TEXT("Next tribe"), TEXT("T") }, { TEXT("Photo Mode"), TEXT("H") }, { TEXT("Help"), TEXT("F1") }, { TEXT("Pause"), TEXT("Space") }, { TEXT("Speed x1 / x3 / x8"), TEXT("1 / 2 / 3") }, { TEXT("Menu"), TEXT("Esc") } };
	const int32 N = UE_ARRAY_COUNT(K); const int32 Half = (N + 1) / 2;
	for (int32 i = 0; i < N; ++i)
	{
		const float cx = X + 50.f * s + (i / Half) * (W - 100.f * s) * 0.5f, cy = Y + 60.f * s + (i % Half) * 52.f * s;
		const float SlotW = FMath::Min(190.f * s, (W - 100.f * s) * 0.5f - 16.f * s);
		const float SlotX = cx + FMath::Max(120.f * s, (W - 100.f * s) * 0.5f - SlotW - 8.f * s);
		PTUI::TextClip(H, K[i][0], cx, cy + 10.f * s, FMath::Max(40.f * s, SlotX - cx - 8.f * s), 0.64f * s, PTUI::Cream, 0);
		PTUI::Panel(H, SlotX, cy, SlotW, 42.f * s, 0.f, TEXT("T_UI_Keybind_Slot_Normal")); PTUI::TextClip(H, K[i][1], SlotX + SlotW * 0.5f, cy + 10.f * s, SlotW - 12.f * s, 0.6f * s, PTUI::Cream, 0, 1);
	}
	PTUI::Text(H, TEXT("Key rebinding comes in a later update."), X + 50.f * s, Y + HH - 60.f * s, 0.56f * s, PTUI::Dim, 4);
	const float bw = 200.f * s, bx = X + W - bw - 40.f * s, by = Y + HH - 76.f * s; const int32 k = Rows.Num(); Rows.Add(FBox2D(FVector2D(bx, by), FVector2D(bx + bw, by + 50.f * s)));
	PTUI::Panel(H, bx, by, bw, 50.f * s, 0.f, k == Hover ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal")); PTUI::Text(H, TEXT("BACK"), bx + bw * 0.5f, by + 12.f * s, 0.75f * s, PTUI::Cream, 2, 1);
}

void APTHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	GPTUIK = 0.75f * UIScale(); { static int32 LastSel = -2; if (APTHUD* Me = this) { UPTEcosystemSubsystem* E0 = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (E0 && E0->Selected != LastSel) { LastSel = E0->Selected; GPTJobPick = false; if (GPTRenaming == 1) GPTRenaming = 0; if (E0->Selected != INDEX_NONE) GPTSelDog = INDEX_NONE; } } }
	GPTUIRects.Reset(); GPTUIIds.Reset(); GPTTip.Reset(); if (APlayerController* PC0 = GetOwningPlayerController()) { if (!PC0->GetMousePosition(GPTUIMX, GPTUIMY)) { GPTUIMX = GPTUIMY = -1.f; } }
	UPTEcosystemSubsystem* E = GetWorld() ? GetWorld()->GetSubsystem<UPTEcosystemSubsystem>() : nullptr;
	if (E && E->UIMode <= 1) { /* front end handled below */ }
	if (!E || (!E->bShowUI && E->UIMode >= 2) || !E->TSoc.IsValidIndex(E->UITribe) || !E->GetTribes().IsValidIndex(E->UITribe)) return;
	TickIntroCredits();
	extern bool GPTIntroOpen, GPTCreditsOpen;
	extern bool PTIntroWantsMenu(); extern void PTIntroClearMenuReturn();
	if (PTIntroWantsMenu() && E->UIMode == 0) { PTIntroClearMenuReturn(); E->EnterMenu(); }

	{
		const float s0 = UIScale(); const float W0 = Canvas->ClipX, H0 = Canvas->ClipY;
		UFont* Big = GEngine ? GEngine->GetLargeFont() : nullptr;
		auto Center = [&](const FString& S, float Y, float Sc, const FLinearColor& C, UFont* F)
		{ float tw = 0, th = 0; GetTextSize(S, tw, th, F, Sc * s0); DrawText(S, C, (W0 - tw) * 0.5f, Y, F, Sc * s0, false); };
		if (E->UIMode >= 2 && CVarPTShowFps.GetValueOnGameThread() > 0)
		{
			static float SmFps = 60.f; const float Dt = FApp::GetDeltaTime(); if (Dt > 0.f) SmFps = FMath::Lerp(SmFps, 1.f / Dt, 0.05f);
			DrawRect(FLinearColor(0, 0, 0, 0.55f), W0 - 230 * s0, 64 * s0, 210 * s0, 44 * s0);
			DrawText(FString::Printf(TEXT("%.0f fps"), SmFps), SmFps >= 45.f ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.7f, 0.4f), W0 - 215 * s0, 70 * s0, GEngine->GetMediumFont(), 1.6f * s0, false);
		}
		if (E->UIMode == 0 && GPTIntroOpen)
		{
			DrawIntroSequence();
			if (GPTCreditsOpen) DrawCreditsScreen();
			return;
		}
		if (E->UIMode == 0)
		{
			DrawRect(FLinearColor(0, 0, 0, 1), 0, 0, W0, H0 * 0.1f); DrawRect(FLinearColor(0, 0, 0, 1), 0, H0 * 0.9f, W0, H0 * 0.1f);
			const TArray<FPTIntroShot>& S = PTIntroShots(); float T0 = 0.f; for (int32 k = 0; k < E->IntroShot && k < S.Num(); ++k) T0 += S[k].Dur;
			if (S.IsValidIndex(E->IntroShot))
			{
				const FPTIntroShot& Sh = S[E->IntroShot]; const float u = E->IntroT - T0;
				const float A = FMath::Clamp(FMath::Min(u / 1.2f, (Sh.Dur - u) / 1.0f), 0.f, 1.f);
				if (E->IntroT < 1.5f) DrawRect(FLinearColor(0, 0, 0, 1.f - E->IntroT / 1.5f), 0, 0, W0, H0);
				const bool bTitle = FCString::Strcmp(Sh.Title, TEXT("PRIMAL TRIBES")) == 0;
				UTexture2D* TT = bTitle ? PTTitleTex() : nullptr;
				if (TT)
				{
					const float TA = FMath::Clamp(FMath::Min(u / 2.5f, (Sh.Dur - u) / 1.8f), 0.f, 1.f);
					const float Sc = 1.f + 0.025f * u; const float TW = W0 * 0.66f * Sc, TH = TW * 0.25f;
					const float Pulse = 0.85f + 0.15f * FMath::Sin(u * 1.6f);
					DrawTexture(TT, (W0 - TW) * 0.5f, H0 * 0.42f - TH * 0.5f, TW, TH, 0.f, 0.f, 1.f, 1.f, FLinearColor(Pulse, Pulse, Pulse, TA), BLEND_Translucent);
				}
				else if (Sh.Title[0]) Center(Sh.Title, bTitle ? H0 * 0.36f : H0 * 0.72f, bTitle ? 3.2f : 1.9f, FLinearColor(1.f, 0.86f, 0.6f, A), Big);
				if (Sh.Line[0]) Center(Sh.Line, bTitle ? H0 * 0.60f : H0 * 0.80f, 1.25f, FLinearColor(0.95f, 0.92f, 0.85f, A), GEngine->GetMediumFont());
			}
			Center(TEXT("Press any key or click to skip"), H0 * 0.94f, 0.85f, FLinearColor(0.7f, 0.66f, 0.6f, 0.8f), GEngine->GetMediumFont());
			if (GPTCreditsOpen) DrawCreditsScreen();
			return;
		}
		if (E->UIMode == 1)
		{
			const float s = s0; const float SW = W0, SH = H0; E->MenuRows.Reset();
			auto MBtn = [&](float X, float Y, float W, float H, const FString& Label, const FString& Sub, bool bOn, const TCHAR* Ic, const FString& Tip, float Sz)
			{
				const int32 k = E->MenuRows.Num(); E->MenuRows.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
				const bool bHot = k == E->MenuHover && bOn;
				PTUI::Panel(*this, X, Y, W, H, 14.f * s, bHot ? TEXT("T_UI_ButtonHot") : TEXT("T_UI_Button"), bOn ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f, 0.85f));
				float tx = X + 22.f * s; if (Ic) { PTUI::Icon(*this, Ic, X + 14.f * s, Y + (H - 30.f * s) * 0.5f, 30.f * s, bOn ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f)); tx = X + 56.f * s; }
				PTUI::TextClip(*this, Label, tx, Y + (Sub.IsEmpty() ? (H - 30.f * s * Sz) * 0.5f : 8.f * s), W - (tx - X) - 16.f * s, Sz * s, bOn ? (bHot ? FLinearColor(1.f, 0.9f, 0.62f) : PTUI::Cream) : PTUI::Dim, 2);
				if (!Sub.IsEmpty()) PTUI::TextClip(*this, Sub, tx, Y + H - 26.f * s, W - (tx - X) - 16.f * s, 0.6f * s, PTUI::Dim, 0);
				if (!Tip.IsEmpty() && PTUI::Hot(X, Y, W, H)) GPTTip = Tip;
			};
			auto Title = [&](float X, float Y, float W)
			{
				if (UTexture2D* TT = PTTitleTex()) DrawTexture(TT, X, Y, W, W * 0.25f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
				else PTUI::Text(*this, TEXT("PRIMAL TRIBES"), X + W * 0.5f, Y + 20.f * s, 2.4f * s, PTUI::Gold, 2, 1);
			};
			const float LX = 56.f * s, LW = 520.f * s;
			if (E->MenuPage == 1)
			{
				DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, 0.45f), 0, 0, SW, SH);
				PTUI::Text(*this, TEXT("Choose your people"), SW * 0.5f, 60.f * s, 1.5f * s, PTUI::Gold, 2, 1);
				PTUI::TextClip(*this, TEXT("Each tribe starts with 15 people, a little food and enough to raise two huts and a fire."), SW * 0.5f, 120.f * s, SW - 80.f * s, 0.75f * s, PTUI::Cream, 0, 1);
				struct FCard { const TCHAR* Nm; const TCHAR* Por; const TCHAR* Tag; const TCHAR* T1; const TCHAR* T2; const TCHAR* T3; const TCHAR* Tot; };
				static const FCard Cd[4] = {
					{ TEXT("Neanderthal"), TEXT("T_Portrait_Neanderthal"), TEXT("Stocky hunters of the cold valleys"), TEXT("+ Strong in the hunt and in a fight"), TEXT("+ Thick furs, shrug off the cold"), TEXT("- Slow to pick up new tools"), TEXT("Totem: the Bear") },
					{ TEXT("Sapiens"), TEXT("T_Portrait_Sapiens"), TEXT("Restless makers and painters"), TEXT("+ Better tools, faster knowledge"), TEXT("+ Rock art lifts the spirit"), TEXT("- Thin furs, feel the cold"), TEXT("Totem: the Sun Stag") },
					{ TEXT("Denisovan"), TEXT("T_Portrait_Denisovan"), TEXT("Hardy people of the high snows"), TEXT("+ At home in cold and mountains"), TEXT("+ Skilled herb healers"), TEXT("- Grow slowly in number"), TEXT("Totem: the Snow Leopard") },
					{ TEXT("Floresiensis"), TEXT("T_Portrait_Floresiensis"), TEXT("Small forest folk of the islands"), TEXT("+ Quiet and hard to spot"), TEXT("+ Need less food"), TEXT("- Weak in open battle"), TEXT("Totem: the Forest") } };
				const float CW = FMath::Min(340.f * s, (SW - 140.f * s) / 4.f - 24.f * s), CH = FMath::Min(560.f * s, SH - 170.f * s - 100.f * s); float cx = (SW - 4.f * CW - 3.f * 24.f * s) * 0.5f; const float cy = 170.f * s;
				for (int32 k = 0; k < 4; ++k)
				{
					E->MenuRows.Add(FBox2D(FVector2D(cx, cy - 8.f * s), FVector2D(cx + CW, cy + CH))); const bool bHot = E->MenuHover == k; // includes the 8 px lift of the hovered card
					PTUI::Panel(*this, cx, cy - (bHot ? 8.f * s : 0.f), CW, CH, 20.f * s, bHot ? TEXT("T_UI_ButtonHot") : TEXT("T_UI_Card"));
					const float y0 = cy - (bHot ? 8.f * s : 0.f); const float PH = CW - 36.f * s;
					if (UTexture2D* P = PTUITex(Cd[k].Por)) DrawTexture(P, cx + 18.f * s, y0 + 18.f * s, CW - 36.f * s, PH, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Opaque);
					else { DrawRect(FLinearColor(0.08f, 0.06f, 0.04f, 1.f), cx + 18.f * s, y0 + 18.f * s, CW - 36.f * s, PH); PTUI::Icon(*this, TEXT("Pop"), cx + CW * 0.5f - 48.f * s, y0 + 18.f * s + PH * 0.5f - 48.f * s, 96.f * s, FLinearColor(1, 1, 1, 0.5f)); }
					float ty = y0 + PH + 28.f * s;
					PTUI::TextClip(*this, Cd[k].Nm, cx + CW * 0.5f, ty, CW - 24.f * s, 1.05f * s, PTUI::Gold, 2, 1); ty += 40.f * s;
					PTUI::TextClip(*this, Cd[k].Tag, cx + CW * 0.5f, ty, CW - 24.f * s, 0.62f * s, PTUI::Cream, 0, 1); ty += 30.f * s;
					PTUI::TextClip(*this, Cd[k].T1, cx + 22.f * s, ty, CW - 36.f * s, 0.6f * s, PTUI::Green, 0); ty += 24.f * s;
					PTUI::TextClip(*this, Cd[k].T2, cx + 22.f * s, ty, CW - 36.f * s, 0.6f * s, PTUI::Green, 0); ty += 24.f * s;
					PTUI::TextClip(*this, Cd[k].T3, cx + 22.f * s, ty, CW - 36.f * s, 0.6f * s, FLinearColor(1.f, 0.6f, 0.45f), 0); ty += 30.f * s;
					PTUI::TextClip(*this, Cd[k].Tot, cx + CW * 0.5f, ty, CW - 24.f * s, 0.62f * s, PTUI::Dim, 1, 1);
					cx += CW + 24.f * s;
				}
				MBtn(SW * 0.5f - 120.f * s, cy + CH + 30.f * s, 240.f * s, 52.f * s, TEXT("Back"), FString(), true, nullptr, FString(), 0.85f);
			}
			else if (E->MenuPage == 3)
			{
				// 17 Dec: faith first (players missed it half-way down), wider panel so nothing runs over the edge; the MBtn order stays 0 start, 1 random, 2-4 faith, 5 back
				const float PLW = FMath::Min(640.f * s, SW * 0.42f); PTUI::Panel(*this, LX - 20.f * s, 30.f * s, PLW + 40.f * s, SH - 60.f * s, 22.f * s);
				const int32 tk = E->TribeOfKind(E->PickKind); const int32 Te = E->TribeTe(tk); const int32 Rl = E->Religion[tk];
				PTUI::Text(*this, TEXT("Found your camp"), LX, 52.f * s, 1.2f * s, PTUI::Gold, 2);
				PTUI::Text(*this, TEXT("1.  Choose your faith"), LX, 118.f * s, 0.85f * s, PTUI::Gold, 2);
				static const TCHAR* Blurb[3] = { TEXT("Good: the sick heal faster, more children, fewer raids"), TEXT("Neutral: elders teach, knowledge grows faster"), TEXT("Dark: blood rites, raids, captives sacrificed at the altar") };
				const float FY0 = 160.f * s, FH = 80.f * s, FG = 88.f * s;
				const float SY = FY0 + 3.f * FG + 24.f * s; // step 2 starts below the faiths
				PTUI::Text(*this, TEXT("2.  Choose where to camp"), LX, SY, 0.85f * s, PTUI::Gold, 2);
				PTUI::TextClip(*this, TEXT("Wheel to zoom, right-drag or WASD to pan, middle-drag to turn."), LX, SY + 44.f * s, PLW, 0.6f * s, PTUI::Cream);
				PTUI::TextClip(*this, TEXT("Click the land to put your camp there."), LX, SY + 68.f * s, PLW, 0.6f * s, PTUI::Cream);
				PTUI::TextClip(*this, E->bPickValid ? FString(TEXT("Good spot")) : E->PickWhy, LX, SY + 98.f * s, PLW, 0.66f * s, E->bPickValid ? PTUI::Green : PTUI::Red, 1);
				MBtn(LX, SY + 134.f * s, PLW, 58.f * s, E->bPickValid ? TEXT("Found the camp here") : TEXT("Pick a valid spot first"), FString(), E->bPickValid, TEXT("Fire"), FString(), 0.9f);
				MBtn(LX, SY + 200.f * s, PLW, 50.f * s, TEXT("Random spot"), FString(), true, TEXT("Wind"), FString(), 0.78f);
				float fy = FY0; for (int32 r = 0; r < 3; ++r)
				{
					MBtn(LX, fy, PLW, FH, PTReligionName(Te, r), Blurb[r], true, TEXT("Faith"), FString(), 0.82f);
					if (r == Rl) { const FLinearColor Gc = r == 2 ? FLinearColor(0.85f, 0.12f, 0.08f) : PTUI::Gold; DrawRect(Gc, LX, fy, PLW, 3.f * s); DrawRect(Gc, LX, fy + FH - 3.f * s, PLW, 3.f * s); DrawRect(Gc, LX, fy, 6.f * s, FH); DrawRect(Gc, LX + PLW - 3.f * s, fy, 3.f * s, FH); PTUI::Text(*this, TEXT("CHOSEN"), LX + PLW - 18.f * s, fy + 10.f * s, 0.5f * s, Gc, 2, 2); }
					fy += FG;
				}
				MBtn(LX, SY + 266.f * s, 200.f * s, 48.f * s, TEXT("Back"), FString(), true, nullptr, FString(), 0.8f);
				const FVector Sc = Project(E->PickSpot + FVector(0, 0, 200.f));
				if (Sc.Z > 0.f)
				{
					const FLinearColor MC = E->bPickValid ? FLinearColor(0.35f, 1.f, 0.35f, 0.95f) : FLinearColor(1.f, 0.3f, 0.25f, 0.95f);
					DrawRect(MC, Sc.X - 3 * s, Sc.Y - 40 * s, 6 * s, 40 * s); DrawRect(MC, Sc.X - 3 * s, Sc.Y - 40 * s, 30 * s, 16 * s);
					PTUI::TextClip(*this, E->PickWhy, FMath::Clamp(Sc.X + 14.f * s, 8.f, SW - 220.f * s), FMath::Clamp(Sc.Y - 10.f * s, 8.f, SH - 28.f * s), 210.f * s, 0.7f * s, MC, 1);
				}
			}
			else
			{ // S31 main menu after the art-pack mockup: carved logo, centred hide panel, the four peoples below
				DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.38f), 0, 0, SW, SH);
				const bool bMain = E->MenuPage == 0; float LogoH = 0.f;
				if (UTexture2D* Lg = PTUITex(TEXT("T_UI_Logo_PrimalTribes_1024")))
				{ const float Ar = Lg->GetSizeY() > 0 ? (float)Lg->GetSizeX() / Lg->GetSizeY() : 1.f; LogoH = FMath::Min((bMain ? 400.f : 230.f) * s, SH * (bMain ? 0.34f : 0.22f)); const float LW2 = FMath::Min(LogoH * Ar, SW - 48.f * s); LogoH = LW2 / FMath::Max(0.1f, Ar); DrawTexture(Lg, (SW - LW2) * 0.5f, 18.f * s, LW2, LogoH, 0, 0, 1, 1, FLinearColor::White, BLEND_Translucent); }
				else { Title((SW - 520.f * s) * 0.5f, 40.f * s, 520.f * s); LogoH = 150.f * s; }
				const float PW = 500.f * s, PX = (SW - PW) * 0.5f, PY = 18.f * s + LogoH - (bMain ? 40.f * s : 10.f * s);
				const float BW = 420.f * s, BX = (SW - BW) * 0.5f; float y = PY + 56.f * s;
				const TCHAR* Head = bMain ? TEXT("Main Menu") : E->MenuPage == 4 ? TEXT("Options") : E->MenuPage == 6 ? TEXT("Load Game") : TEXT("Credits");
				const float PH = FMath::Min(SH - 70.f * s, bMain ? 6.f * 62.f * s + 80.f * s : E->MenuPage == 4 ? (PT_NVIDIA ? 11.f : 9.f) * 50.f * s + 96.f * s : E->MenuPage == 6 ? 4.f * 70.f * s + 130.f * s : 380.f * s);
				const float PWx = FMath::Min(SW - 80.f * s, E->MenuPage == 4 ? 1160.f * s : E->MenuPage == 6 ? 640.f * s : PW), PXx = (SW - PWx) * 0.5f;
				PTUI::Panel(*this, PXx, PY, PWx, PH, 0.f, TEXT("T_UI_Panel_MainHide"));
				const float HW = 300.f * s; PTUI::Panel(*this, (SW - HW) * 0.5f, PY - 22.f * s, HW, 56.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
				PTUI::Text(*this, Head, SW * 0.5f, PY - 11.f * s, 0.72f * s, PTUI::Gold, 2, 1);
				if (bMain)
				{
					const bool bSave = PTHasAnySave();
					auto MB = [&](const TCHAR* L, bool bOn, const FString& Tip) { MBtn(BX, y, BW, 52.f * s, L, FString(), bOn, nullptr, Tip, 0.85f); y += 62.f * s; };
					MB(TEXT("New Game"), true, TEXT("Choose a tribe and found a new camp"));
					MB(TEXT("Continue"), GPTHasGame || bSave, GPTHasGame ? TEXT("Back to your tribe") : bSave ? TEXT("Load the newest save") : TEXT("No game in progress yet"));
					MB(TEXT("Load Game"), bSave, bSave ? TEXT("Pick a saved game") : TEXT("No saved games yet"));
					MB(TEXT("Settings"), true, TEXT("Graphics, sound and controls"));
					MB(TEXT("Credits"), true, FString());
					MB(TEXT("Quit"), true, FString());
					// the four peoples
					const float EY = FMath::Min(PY + PH + 26.f * s, SH - 168.f * s); PTUI::Text(*this, TEXT("Choose your people"), SW * 0.5f, EY, 0.6f * s, PTUI::Cream, 2, 1);
					static const TCHAR* EN[4] = { TEXT("T_UI_Emblem_neanderthal_128"), TEXT("T_UI_Emblem_sapiens_128"), TEXT("T_UI_Emblem_denisovan_128"), TEXT("T_UI_Emblem_floresiensis_128") };
					static const TCHAR* NN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
					const float ES = FMath::Min(92.f * s, (SH - EY - 78.f * s)), Gap = FMath::Min(120.f * s, (SW - 80.f * s) / 4.f - ES); float ex = SW * 0.5f - 1.5f * (ES + Gap) - ES * 0.5f;
					for (int32 k = 0; k < 4; ++k)
					{
						const int32 Row = E->MenuRows.Num(); E->MenuRows.Add(FBox2D(FVector2D(ex - 20.f * s, EY + 30.f * s), FVector2D(ex + ES + 20.f * s, EY + 30.f * s + ES + 34.f * s))); const bool bH = E->MenuHover == Row;
						if (bH) DrawRect(FLinearColor(0.8f, 0.54f, 0.17f, 0.18f), ex - 6.f * s, EY + 26.f * s, ES + 12.f * s, ES + 8.f * s);
						PTUI::Icon(*this, EN[k], ex, EY + 30.f * s, ES, bH ? FLinearColor::White : FLinearColor(0.85f, 0.85f, 0.85f));
						PTUI::TextClip(*this, NN[k], ex + ES * 0.5f, EY + 36.f * s + ES, ES + Gap - 8.f * s, 0.58f * s, bH ? PTUI::Gold : PTUI::Cream, 2, 1);
						if (bH) GPTTip = FString::Printf(TEXT("%s\nStart a new game as the %s"), NN[k], NN[k]);
						ex += ES + Gap;
					}
					PTUI::Text(*this, TEXT("(c) PrimalTribes"), 20.f * s, SH - 34.f * s, 0.5f * s, PTUI::Dim, 4);
					PTUI::Text(*this, TEXT("Early Access - v0.3"), SW - 20.f * s, SH - 34.f * s, 0.5f * s, PTUI::Dim, 4, 2);
				}
				else if (E->MenuPage == 6) { y = PY + 50.f * s; DrawSlotRows(*this, PXx + 40.f * s, y, PWx - 80.f * s, s, E->MenuRows, E->MenuHover, false); }
				else if (E->MenuPage == 4) { y = PY + 50.f * s; DrawOptionRows(*this, PXx + 40.f * s, y, PWx - 80.f * s, s, E->MenuRows, E->MenuHover); }
				else if (E->MenuPage == 5)
				{
					y = PY + 52.f * s;
					static const TCHAR* Cr[] = { TEXT("A game for Gideon"), TEXT("Design and direction: Gideon"), TEXT("Built with Unreal Engine 5"), TEXT("Fonts: Cinzel, Source Sans 3 (SIL OFL 1.1)"), TEXT("Models and sounds: free CC0 / CC-BY assets,"), TEXT("each author in ASSET_LICENSES.csv"), TEXT("MetaHuman characters by Epic Games") };
					for (const TCHAR* C : Cr) { PTUI::Text(*this, C, SW * 0.5f, y, 0.62f * s, PTUI::Cream, 0, 1); y += 32.f * s; }
					MBtn((SW - 220.f * s) * 0.5f, y + 12.f * s, 220.f * s, 50.f * s, TEXT("Back"), FString(), true, nullptr, FString(), 0.8f);
				}
			}
			if (E->MenuPage == 2) { E->MenuRows.Reset(); DrawControlsPage(*this, SW, SH, s, E->MenuRows, E->MenuHover); }
			PTUI::Tooltip(*this, s, SW, SH);
			if (GPTIntroOpen) DrawIntroSequence();
			if (GPTCreditsOpen) DrawCreditsScreen();
			return;
		}
	}
	const float s = UIScale(); const float SW = Canvas->ClipX, SH = Canvas->ClipY; const float L = 22.f * s;
	// Milestone E: Clean Photo Mode (H key or pt.photo) — hides all HUD chrome except a subtle exit hint
	if (E->bPhotoMode)
	{
		const float PW = 290.f * s, PH = 28.f * s, PX = (SW - PW) * 0.5f, PY = SH - 42.f * s;
		DrawRect(FLinearColor(0.04f, 0.03f, 0.02f, 0.48f), PX, PY, PW, PH);
		PTUI::TextClip(*this, TEXT("Photo Mode  -  Press H to exit"), SW * 0.5f, PY + 4.f * s, PW - 16.f * s, 0.50f * s, FLinearColor(0.95f, 0.90f, 0.78f, 0.85f), 4, 1);
		return;
	}
	const int32 t = E->UITribe; const FPTTribeSoc& TS = E->TSoc[t]; const ETribe Tr = E->GetTribes()[t].Tribe;
	UPTSettlementResourceSubsystem* R = E->GetRes(); UPTTimeSubsystem* Tm = E->GetTime();
	auto Am = [&](EResourceType X) { return R ? R->GetAmount(Tr, X) : 0; };
	// ---- S31 top bar (art pack v1): clan, resources, population, tribe mood, season/day/time, weather, speed
	static const TCHAR* Seas[] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };
	const FString Chief = E->Soc.IsValidIndex(TS.Chief) ? E->Soc[TS.Chief].Name : FString(TEXT("none"));
	const float Hr = Tm ? Tm->GetTimeOfDay() : 12.f;
	static const TCHAR* EmbN[4] = { TEXT("T_UI_Emblem_neanderthal_128"), TEXT("T_UI_Emblem_sapiens_128"), TEXT("T_UI_Emblem_denisovan_128"), TEXT("T_UI_Emblem_floresiensis_128") };
	{
		// ---- UI v2 top bar: every group sits in its own glass capsule, sized from its measured text, so nothing can overlap
		const float BH = 120.f * GPTUIK, PH = 50.f * s, PY = 8.f * s, CY = PY + PH * 0.5f; // CY = centre line of the bar content
		PTUI::Panel(*this, 0.f, 0.f, SW, BH, 0.f, TEXT("T_UI_Strip_TopBar"));
		auto Pill = [&](float X, float W) { PTUI::Panel(*this, X, PY, W, PH, 0.f, TEXT("T_UI_Pill")); };
		const float Gap = 8.f * s;
		// clan: medallion + name (click to rename clan)
		const FString ClanS = !TS.CustomClanName.IsEmpty() ? TS.CustomClanName : FString::Printf(TEXT("%s Clan"), GPTTribeN[(int32)Tr]);
		const FString EraS = FString::Printf(TEXT("%s era  -  Year %d"), PTEraName(TS.Era), Tm ? FMath::Max(1, Tm->GetYear()) : 1);
		const float NameSc = 0.82f * s, NameX = 76.f * s;
		const float MaxClanW = FMath::Clamp(SW * 0.16f, 120.f * s, 260.f * s);
		const float NameW = FMath::Min(MaxClanW, FMath::Max(PTUI::Size(*this, ClanS, NameSc, 2).X, PTUI::Size(*this, EraS, 0.58f * s, 4).X));
		const float ClanEnd = NameX + NameW + 24.f * s;
		Pill(34.f * s, ClanEnd - 34.f * s);
		PTUI::Icon(*this, EmbN[FMath::Clamp((int32)Tr, 0, 3)], 8.f * s, CY - 31.f * s, 62.f * s);
		if (GPTRenaming == 3) PTUIRenameBox(*this, NameX, CY - 22.f * s, FMath::Max(180.f * s, NameW + 24.f * s), s);
		else { PTUI::TextClip(*this, ClanS, NameX, CY - 21.f * s, NameW, NameSc, PTUI::Cream, 2); PTUI::TextClip(*this, EraS, NameX + 1.f * s, CY + 3.f * s, NameW, 0.58f * s, PTUI::Gold, 4); PTUI::Hit(4.f * s, PY, ClanEnd, PH, 304); }
		if (PTUI::Hot(4.f * s, PY, ClanEnd, PH)) GPTTip = FString::Printf(TEXT("%s (click to rename)\nChief: %s\nEra %d: %s   Knowledge %d\n%s"), *ClanS, *Chief, TS.Era, PTEraName(TS.Era), (int32)TS.Knowledge, *TS.PriorityText);
		struct FRc { const TCHAR* Ic; EResourceType R; const TCHAR* Name; const TCHAR* Use; };
		static const FRc Rs[] = { { TEXT("Food"), EResourceType::Food, TEXT("Food"), TEXT("Meat, fish and plants. Eaten every day; spoils in the heat.") }, { TEXT("Water"), EResourceType::Water, TEXT("Water"), TEXT("Carried from the river. Drunk every day.") },
			{ TEXT("Wood"), EResourceType::Wood, TEXT("Wood"), TEXT("Firewood and building timber.") }, { TEXT("Stone"), EResourceType::Stone, TEXT("Stone"), TEXT("Hearths, weights and walls.") }, { TEXT("Flint"), EResourceType::Flint, TEXT("Flint"), TEXT("Knapped into blades, scrapers and spear points.") },
			{ TEXT("Hides"), EResourceType::Hides, TEXT("Hides"), TEXT("From hunted animals. Tents, clothing and covers.") }, { TEXT("Bone"), EResourceType::Bone, TEXT("Bone"), TEXT("Tools, needles and mammoth-bone huts.") },
			{ TEXT("Poles"), EResourceType::Poles, TEXT("Poles"), TEXT("Cut saplings for hut frames and racks.") }, { TEXT("Grass"), EResourceType::Grass, TEXT("Grass"), TEXT("Long grass bundles for thatch and bedding.") } };
		// resources capsule
		const float NumSc = 0.72f * s, Ic = 30.f * s, MinNum = PTUI::Size(*this, TEXT("000"), NumSc, 0).X;
		float ResW = 14.f * s; for (const FRc& Rc : Rs) ResW += Ic + 4.f * s + FMath::Max(MinNum, PTUI::Size(*this, FString::FromInt(Am(Rc.R)), NumSc, 0).X) + 12.f * s;
		float x = ClanEnd + Gap; Pill(x, ResW + 4.f * s); x += 14.f * s;
		for (const FRc& Rc : Rs)
		{
			const int32 V = Am(Rc.R); const float nw = FMath::Max(MinNum, PTUI::Size(*this, FString::FromInt(V), NumSc, 0).X); const float cw = Ic + 4.f * s + nw + 12.f * s;
			PTUI::Icon(*this, Rc.Ic, x, CY - Ic * 0.5f, Ic);
			PTUI::Text(*this, FString::FromInt(V), x + Ic + 4.f * s, CY - 11.f * s, NumSc, V <= 0 ? PTUI::Red : PTUI::Cream, 0);
			if (PTUI::Hot(x, PY, cw, PH)) GPTTip = FString::Printf(TEXT("%s\n%d in the stores\n%s"), Rc.Name, V, Rc.Use);
			x += cw;
		}
		x += 4.f * s + Gap;
		// people + mood capsule
		int32 Eld = 0, Ad = 0; for (int32 i = 0; i < E->GetAgents().Num(); ++i) { const FPTAgent& Q = E->GetAgents()[i]; if (Q.bAlive && Q.Tribe == t && E->FamHuman(i) && !Q.bCaptive) { if (E->FamChild(i)) continue; if (E->FamElder(i)) ++Eld; else ++Ad; } }
		const FString PopS = FString::FromInt(TS.Pop), PopSub = FString::Printf(TEXT("%d/%d/%d"), Ad, TS.Kids, Eld);
		const float PopW = 14.f * s + 36.f * s + 6.f * s + FMath::Max(PTUI::Size(*this, PopS, 0.78f * s, 0).X, PTUI::Size(*this, PopSub, 0.5f * s, 4).X) + 16.f * s;
		// the right-hand capsules (speed, season/clock/weather) are measured first so the mood meters shrink to whatever room is left
		const int32 SeR = Tm ? FMath::Clamp((int32)Tm->GetSeason(), 0, 3) : 0; const float HrR = Hr;
		const UPTWeatherSubsystem* WxR = E->GetWeather();
		const FString EvTagR = (WxR && WxR->IsDrought()) ? TEXT(" - Drought") : (WxR && WxR->IsFlood()) ? TEXT(" - Flood") : (WxR && WxR->GetAurora() > 0.25f) ? TEXT(" - Aurora") : TEXT("");
		const FString SeasonR = FString(Seas[SeR]) + EvTagR;
		const FString ClockR = FString::Printf(TEXT("Day %d  -  %02d:%02d   %.0f C"), Tm ? Tm->GetDayIndex() + 1 : 0, (int32)HrR, (int32)((HrR - (int32)HrR) * 60.f), Tm ? Tm->GetTemperatureC() : 0.f);
		const float RightW = (4.f * 38.f * s + 3.f * 4.f * s + 20.f * s) + 10.f * s + (14.f * s + 38.f * s + 8.f * s + FMath::Max(PTUI::Size(*this, SeasonR, 0.72f * s, 2).X, PTUI::Size(*this, ClockR, 0.56f * s, 4).X) + 12.f * s + 66.f * s + 8.f * s);
		const float Room = (SW - 12.f * s - RightW - Gap) - (x + PopW + 8.f * s);
		const float MW = Room >= 120.f * s ? FMath::Clamp(Room / 3.f, 40.f * s, 86.f * s) : 0.f; // hide mood meters before they collide with the right capsules
		Pill(x, PopW + (MW > 0.f ? 3.f * MW + 8.f * s : 8.f * s));
		const float px0 = x; x += 14.f * s;
		PTUI::Icon(*this, TEXT("Pop"), x, CY - 18.f * s, 36.f * s); PTUI::Text(*this, PopS, x + 42.f * s, CY - 20.f * s, 0.78f * s, PTUI::Cream, 0);
		PTUI::Text(*this, PopSub, x + 42.f * s, CY + 3.f * s, 0.5f * s, PTUI::Dim, 4);
		if (PTUI::Hot(px0, PY, PopW, PH)) GPTTip = FString::Printf(TEXT("Population %d\nAdults %d / children %d / elders %d\nHuts %d"), TS.Pop, Ad, TS.Kids, Eld, TS.Huts);
		x = px0 + PopW;
		auto Mini = [&](const TCHAR* IcN, float V, const TCHAR* Tip, const TCHAR* Fill)
		{
			PTUI::Icon(*this, IcN, x, CY - 14.f * s, 28.f * s); const float mw = MW - 38.f * s; if (mw >= 8.f * s) PTUI::Meter(*this, x + 31.f * s, CY - 6.f * s, mw, 12.f * s, V / 100.f, FLinearColor::White, Fill);
			if (PTUI::Hot(x, PY, MW, PH)) GPTTip = FString::Printf(TEXT("%s %d\n%s"), IcN, (int32)V, Tip); x += MW;
		};
		if (MW > 0.f)
		{
			Mini(TEXT("Morale"), TS.Morale, TEXT("Food, warmth, faith and losses all move it. Low morale slows work."), nullptr);
			Mini(TEXT("Warmth"), TS.Warmth, TEXT("Fires, huts and clothing keep the tribe warm."), nullptr);
			Mini(TEXT("Faith"), TS.Faith, TEXT("Shrines, rituals and the shaman raise it."), TEXT("T_UI_Bar_Fill_Ochre"));
		}
		// right side, from the screen edge inward: speed, weather, season/clock
		const bool bPaused = Tm && Tm->GetGameSpeed() <= 0.f; const float Sp = Tm ? Tm->GetGameSpeed() : 1.f;
		const float bs = 38.f * s, bg = 4.f * s; const float SpW = 4.f * bs + 3.f * bg + 20.f * s;
		float rx = SW - 12.f * s - SpW; Pill(rx, SpW);
		const bool bAct[4] = { bPaused, !bPaused && Sp > 0.f && Sp < 2.f, !bPaused && Sp >= 2.f && Sp < 5.f, !bPaused && Sp >= 5.f };
		static const TCHAR* SpN[4] = { TEXT("pause"), TEXT("1x"), TEXT("2x"), TEXT("3x") };
		for (int32 k = 0; k < 4; ++k)
		{
			const float bx = rx + 10.f * s + k * (bs + bg), by = CY - bs * 0.5f; const bool bH = PTUI::Hot(bx, by, bs, bs);
			PTUI::Panel(*this, bx, by, bs, bs, 0.f, bAct[k] ? TEXT("T_UI_Btn_IconSq_Pressed") : bH ? TEXT("T_UI_Btn_IconSq_Hover") : TEXT("T_UI_Btn_IconSq_Normal"));
			PTUI::Icon(*this, *FString::Printf(TEXT("T_UI_Speed_%s%s_64"), SpN[k], bAct[k] ? TEXT("_Active") : TEXT("")), bx + bs * 0.18f, by + bs * 0.18f, bs * 0.64f);
			PTUI::Hit(bx, by, bs, bs, 100 + k);
		}
		if (PTUI::Hot(rx, PY, SpW, PH)) GPTTip = TEXT("Game speed\nPause, normal, fast (x3), fastest (x8)\nKeys: Space pauses, 1-3 set the speed");
		static const TCHAR* WIc[] = { TEXT("Clear"), TEXT("Cloudy"), TEXT("Rain"), TEXT("Storm"), TEXT("Fog"), TEXT("Wind"), TEXT("Snow"), TEXT("Snow") };
		static const TCHAR* WNm[] = { TEXT("Clear"), TEXT("Cloudy"), TEXT("Rain"), TEXT("Thunderstorm"), TEXT("Fog"), TEXT("Windy"), TEXT("Snow"), TEXT("Blizzard") };
		const int32 Wi = E->GetWeather() ? FMath::Clamp((int32)E->GetWeather()->GetWeather(), 0, 7) : 0; const bool bNight = Tm && Tm->IsNight();
		const int32 Se = Tm ? FMath::Clamp((int32)Tm->GetSeason(), 0, 3) : 0; static const TCHAR* SeI[4] = { TEXT("season_spring"), TEXT("season_summer"), TEXT("season_autumn"), TEXT("season_winter") };
		const UPTWeatherSubsystem* WxB = E->GetWeather();
		const FString EvTag = (WxB && WxB->IsDrought()) ? TEXT(" - Drought") : (WxB && WxB->IsFlood()) ? TEXT(" - Flood") : (WxB && WxB->GetAurora() > 0.25f) ? TEXT(" - Aurora") : TEXT("");
		const FString SeasonTitle = FString(Seas[Se]) + EvTag;
		const FString ClockS = FString::Printf(TEXT("Day %d  -  %02d:%02d   %.0f C"), Tm ? Tm->GetDayIndex() + 1 : 0, (int32)Hr, (int32)((Hr - (int32)Hr) * 60.f), Tm ? Tm->GetTemperatureC() : 0.f);
		const float TxtW = FMath::Max(PTUI::Size(*this, SeasonTitle, 0.72f * s, 2).X, PTUI::Size(*this, ClockS, 0.56f * s, 4).X);
		const float WW = 14.f * s + 38.f * s + 8.f * s + TxtW + 12.f * s + 66.f * s + 8.f * s; // season icon, text, weather + day/night icons
		rx -= Gap + WW; Pill(rx, WW);
		float wx = rx + 14.f * s;
		PTUI::Icon(*this, SeI[Se], wx, CY - 19.f * s, 38.f * s);
		PTUI::TextClip(*this, SeasonTitle, wx + 46.f * s, CY - 21.f * s, TxtW, 0.72f * s, (WxB && WxB->IsDrought()) ? PTUI::Gold : (WxB && WxB->GetAurora() > 0.25f) ? PTUI::Green : PTUI::Cream, 2);
		PTUI::TextClip(*this, ClockS, wx + 46.f * s, CY + 3.f * s, TxtW, 0.56f * s, PTUI::Dim, 4);
		wx += 46.f * s + TxtW + 12.f * s;
		PTUI::Icon(*this, (Wi == 0 && bNight) ? TEXT("Night") : WIc[Wi], wx, CY - 17.f * s, 34.f * s);
		PTUI::Icon(*this, bNight ? TEXT("Night") : TEXT("time_daynight"), wx + 34.f * s, CY - 15.f * s, 30.f * s);
		if (PTUI::Hot(wx, PY, 70.f * s, PH)) GPTTip = FString::Printf(TEXT("%s\n%.0f C, %s"), WNm[Wi], Tm ? Tm->GetTemperatureC() : 0.f, bNight ? TEXT("night") : TEXT("day"));
		if (CVarPTUIDebug.GetValueOnGameThread() > 0)
			Txt(FString::Printf(TEXT("Tools %d   Clothing %d   Herbs %d   Dogs %d   |   Sites %d %s   |   %s"), (int32)TS.Tools, (int32)TS.Clothing, (int32)TS.Herbs, TS.Dogs,
				E->Sites.FilterByPredicate([t](const FPTSite& X) { return X.Tribe == t && !X.bDone; }).Num(), *PTSiteSummary(E, t), *TS.PriorityText), 12.f * s, BH + 6.f * s, FLinearColor(0.85f, 0.8f, 0.6f), 0.85f);
	}
	// ---- Milestone X: Unified Zero-Overlap Layout Flags
	const bool bAnyModalOpen = (E->UIPanel == 1 || E->UIPanel == 3 || E->UIPanel == 4 || E->UIPanel == 6 || E->UIPanel == 7 || E->UIPanel == 8 || GPTChronOpen || GPTJobsOpen);
	const bool bHasInspectorAny = (E->SelSet.Num() <= 1 && E->GetAgents().IsValidIndex(E->Selected)) || E->Sites.IsValidIndex(E->SelSite) || E->Dogs.IsValidIndex(GPTSelDog) || E->InspectObj.bActive;
	const float TopBarBottom = 120.f * GPTUIK;
	const float BottomBarH = 160.f * GPTUIK;
	const float BottomQuickY = SH - BottomBarH - 40.f * s;
	const float LeftPanelsRight = bHasInspectorAny ? ((GPTRosterOpen ? 269.f : 14.f) + 372.f + 14.f) * s : (GPTRosterOpen ? 269.f * s : 160.f * s);
	const float RightToastsLeft = SW - 456.f * s;

	// ---- Milestone B/X: Top-center Work-Group Bar (cleanly bounded between left panels and right toasts; hidden behind modals)
	if (E->UIMode == 2 && !bAnyModalOpen)
	{
		int32 Have[12], Want[12]; PTComputeJobTargets(E, t, Have, Want);
		struct FWG { int32 Job; const TCHAR* Icon; const TCHAR* Short; };
		static const FWG Groups[] = {
			{ 1, TEXT("act_hunt"), TEXT("Hunters") },
			{ 2, TEXT("act_gather"), TEXT("Gatherers") },
			{ 4, TEXT("act_build"), TEXT("Builders") },
			{ 3, TEXT("res_tools"), TEXT("Toolmakers") },
			{ 5, TEXT("res_fur"), TEXT("Hide workers") },
			{ 7, TEXT("act_defend"), TEXT("Guards") },
			{ 6, TEXT("need_health"), TEXT("Healers") },
			{ 9, TEXT("need_faith"), TEXT("Shaman") }
		};
		const int32 NG = UE_ARRAY_COUNT(Groups);
		const float SlotW = 68.f * s, BarH = 56.f * s, PadX = 10.f * s;
		const float BarW = NG * SlotW + 2.f * PadX;
		const float IdealX = (SW - BarW) * 0.5f;
		const float SafeMaxX = FMath::Max(LeftPanelsRight, RightToastsLeft - BarW);
		const float BarX = FMath::Clamp(IdealX, LeftPanelsRight, SafeMaxX);
		const float BarY = TopBarBottom + 6.f * s;
		PTUI::Panel(*this, BarX, BarY, BarW, BarH, 0.f, TEXT("T_UI_Panel_TooltipDark"), FLinearColor(1.f, 1.f, 1.f, 0.94f));
		DrawLine(BarX + 4.f * s, BarY + 1.5f * s, BarX + BarW - 4.f * s, BarY + 1.5f * s, FLinearColor(0.76f, 0.58f, 0.28f, 0.45f), 1.2f);
		PTUI::Hit(BarX, BarY, BarW, BarH, 0);
		for (int32 g = 0; g < NG; ++g)
		{
			const int32 J = Groups[g].Job;
			const float gx = BarX + PadX + g * SlotW;
			const int32 Adj = (t >= 0 && t < 8) ? GPTJobAdj[t][J] : 0;
			const bool bHotSlot = PTUI::Hot(gx + 2.f * s, BarY + 3.f * s, SlotW - 4.f * s, BarH - 6.f * s);
			if (bHotSlot) DrawRect(FLinearColor(0.9f, 0.72f, 0.35f, 0.16f), gx + 2.f * s, BarY + 3.f * s, SlotW - 4.f * s, BarH - 6.f * s);
			if (g > 0) DrawLine(gx, BarY + 8.f * s, gx, BarY + BarH - 8.f * s, FLinearColor(0.75f, 0.62f, 0.42f, 0.25f), 1.f);
			const float IcoSz = 24.f * s;
			PTUI::Icon(*this, Groups[g].Icon, gx + (SlotW - IcoSz) * 0.5f, BarY + 4.f * s, IcoSz);
			const FLinearColor NumCol = Adj != 0 ? PTUI::Gold : (Have[J] < Want[J] ? FLinearColor(1.f, 0.78f, 0.46f) : PTUI::Cream);
			const FString Cnt = FString::Printf(TEXT("%d/%d"), Have[J], Want[J]);
			PTUI::TextClip(*this, Cnt, gx + SlotW * 0.5f, BarY + 28.f * s, SlotW - 38.f * s, 0.48f * s, NumCol, 0, 1);
			// compact - / + buttons flanking the count
			const float bw = 16.f * s, bh = 16.f * s, by = BarY + 34.f * s;
			const float bxL = gx + 3.f * s, bxR = gx + SlotW - bw - 3.f * s;
			const bool bCanMinus = Adj > -6, bCanPlus = Adj < 6;
			const bool bHotL = bCanMinus && PTUI::Hot(bxL, by, bw, bh);
			const bool bHotR = bCanPlus && PTUI::Hot(bxR, by, bw, bh);
			DrawRect(bHotL ? FLinearColor(0.55f, 0.38f, 0.18f, 0.92f) : FLinearColor(0.18f, 0.13f, 0.08f, 0.88f), bxL, by, bw, bh);
			DrawRect(bHotR ? FLinearColor(0.55f, 0.38f, 0.18f, 0.92f) : FLinearColor(0.18f, 0.13f, 0.08f, 0.88f), bxR, by, bw, bh);
			PTUI::Text(*this, TEXT("-"), bxL + bw * 0.5f, by - 3.f * s, 0.50f * s, bCanMinus ? PTUI::Cream : PTUI::Off, 0, 1);
			PTUI::Text(*this, TEXT("+"), bxR + bw * 0.5f, by - 3.f * s, 0.50f * s, bCanPlus ? PTUI::Cream : PTUI::Off, 0, 1);
			if (bCanMinus) PTUI::Hit(bxL, by, bw, bh, 500 + J * 2);
			if (bCanPlus) PTUI::Hit(bxR, by, bw, bh, 501 + J * 2);
			if (bHotSlot) GPTTip = FString::Printf(TEXT("%s\nAssigned: %d   Target: %d (%s)\nClick - / + to rebalance; chief applies quotas at dawn."), Groups[g].Short, Have[J], Want[J], Adj == 0 ? TEXT("auto") : *FString::Printf(TEXT("%+d"), Adj));
		}
	}
	// Milestone E/X: Follow-a-Life clean exit pill (non-overlapping below status banner lane)
	if (!bAnyModalOpen && E->FollowAgent != INDEX_NONE && E->GetAgents().IsValidIndex(E->FollowAgent) && E->GetAgents()[E->FollowAgent].bAlive)
	{
		const FString FNm = E->Soc.IsValidIndex(E->FollowAgent) && E->Soc[E->FollowAgent].bInit ? E->Soc[E->FollowAgent].Name : FString(TEXT("Villager"));
		const bool bHasTopBanner = GPTDemolish || E->PlaceType >= 0 || E->bMigratePickMode;
		const float FW = 286.f * s, FH = 34.f * s, FX = (SW - FW) * 0.5f, FY = TopBarBottom + (bHasTopBanner ? 114.f : 68.f) * s;
		PTUI::Panel(*this, FX, FY, FW, FH, 0.f, TEXT("T_UI_Panel_TooltipDark"), FLinearColor(1.f, 1.f, 1.f, 0.94f));
		PTUI::Hit(FX, FY, FW, FH, 0);
		PTUI::TextClip(*this, FString::Printf(TEXT("Following %s"), *FNm), FX + 14.f * s, FY + 6.f * s, FW - 118.f * s, 0.54f * s, PTUI::Gold, 2);
		PTUI::Button(*this, FX + FW - 96.f * s, FY + 4.f * s, 88.f * s, 26.f * s, s, TEXT("Exit Follow"), 258, nullptr, false, true, 0.46f);
	}
	// ---- S7 + Milestone E: crisp gold drag box, glowing ground selection rings, Squad Command Bar, stores
	if (E->bDragBox) { const FVector2D A0 = E->DragA, B0 = E->DragB; DrawRect(FLinearColor(0.95f, 0.80f, 0.32f, 0.14f), FMath::Min(A0.X, B0.X), FMath::Min(A0.Y, B0.Y), FMath::Abs(B0.X - A0.X), FMath::Abs(B0.Y - A0.Y)); const FLinearColor GC(1.f, 0.86f, 0.34f, 0.95f); DrawLine(A0.X, A0.Y, B0.X, A0.Y, GC, 2.f); DrawLine(B0.X, A0.Y, B0.X, B0.Y, GC, 2.f); DrawLine(B0.X, B0.Y, A0.X, B0.Y, GC, 2.f); DrawLine(A0.X, B0.Y, A0.X, A0.Y, GC, 2.f); }
	{
		APlayerController* PC = GetOwningPlayerController();
		// Glowing ground selection rings under every selected unit
		for (int32 i : E->SelSet) if (E->GetAgents().IsValidIndex(i) && PC)
		{
			const FVector BaseP = E->GetAgents()[i].Pos + FVector(0.f, 0.f, 8.f);
			const int32 Segs = 16; const float Rad = 54.f, RadOut = 64.f;
			FVector2D PrevIn = FVector2D::ZeroVector, PrevOut = FVector2D::ZeroVector; bool bHasPrev = false;
			for (int32 k = 0; k <= Segs; ++k)
			{
				const float Ang = 2.f * PI * (float)k / (float)Segs;
				const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0.f);
				FVector2D PIn = FVector2D::ZeroVector, POut = FVector2D::ZeroVector;
				const bool bOk = PC->ProjectWorldLocationToScreen(BaseP + Dir * Rad, PIn) && PC->ProjectWorldLocationToScreen(BaseP + Dir * RadOut, POut);
				if (bOk && bHasPrev)
				{
					DrawLine(PrevOut.X, PrevOut.Y, POut.X, POut.Y, FLinearColor(1.f, 0.78f, 0.22f, 0.42f), 4.f);
					DrawLine(PrevIn.X, PrevIn.Y, PIn.X, PIn.Y, FLinearColor(1.f, 0.90f, 0.38f, 0.96f), 2.2f);
				}
				PrevIn = PIn; PrevOut = POut; bHasPrev = bOk;
			}
			FVector2D SP; if (PC->ProjectWorldLocationToScreen(E->GetAgents()[i].Pos + FVector(0, 0, 200.f), SP)) { if (const FPTOrder* O = E->Orders.Find(i)) Txt(O->Phase == 1 ? TEXT("hauling") : PTOrderName(O->Type), SP.X + 8 * s, SP.Y - 10 * s, FLinearColor(1, 0.9f, 0.6f), 0.78f); }
		}
		if (E->MarkT > 0.f && PC) { FVector2D SP; if (PC->ProjectWorldLocationToScreen(E->MarkPos, SP)) { const float r = (8.f + 14.f * (1.5f - E->MarkT)) * s; DrawLine(SP.X - r, SP.Y, SP.X + r, SP.Y, FLinearColor(0.5f, 1, 0.5f), 2.f); DrawLine(SP.X, SP.Y - r * 0.6f, SP.X, SP.Y + r * 0.6f, FLinearColor(0.5f, 1, 0.5f), 2.f); } }
		// Milestone E: Compact RTS Squad Command Bar when 2+ units are selected
		if (E->SelSet.Num() >= 2)
		{
			const float SBW = 560.f * s, SBH = 84.f * s;
			const float SBX = (SW - SBW) * 0.5f, SBY = SH - 160.f * GPTUIK - SBH - 56.f * s;
			PTUI::Panel(*this, SBX, SBY, SBW, SBH, 0.f, TEXT("T_UI_Panel_TooltipDark"), FLinearColor(1.f, 1.f, 1.f, 0.96f));
			PTUI::Hit(SBX, SBY, SBW, SBH, 0);
			PTUI::TextClip(*this, FString::Printf(TEXT("WARBAND  (%d SELECTED)"), E->SelSet.Num()), SBX + 16.f * s, SBY + 9.f * s, 250.f * s, 0.56f * s, PTUI::Gold, 2);
			static const TCHAR* FormN[3] = { TEXT("Line"), TEXT("Wedge"), TEXT("Ring") };
			for (int32 f = 0; f < 3; ++f)
				PTUI::Button(*this, SBX + 278.f * s + f * 90.f * s, SBY + 6.f * s, 84.f * s, 28.f * s, s, FormN[f], 560 + f, nullptr, E->SquadFormation == f, true, 0.48f);
			static const TCHAR* OrdN[4] = { TEXT("Move"), TEXT("Attack-Move"), TEXT("Guard Camp"), TEXT("Raid Rival") };
			const float OW = 128.f * s;
			for (int32 o = 0; o < 4; ++o)
				PTUI::Button(*this, SBX + 14.f * s + o * (OW + 6.f * s), SBY + 42.f * s, OW, 32.f * s, s, OrdN[o], 565 + o, nullptr, E->SquadMode == o, true, 0.48f);
		}
		if (E->HoverOrder > 0) Txt(FString::Printf(TEXT("Right-click: %s"), PTOrderName(E->HoverOrder)), 14.f * s, SH - 64.f * s, FLinearColor(0.7f, 1.f, 0.7f));
		auto StoreLine = [&](int32 K) { return FMath::RoundToInt(E->StoreTotal(t, K)); };
		float Loose = 0.f; for (const FPTStore& X : E->Stores) if (X.Tribe == t && X.bGround) Loose += X.Amount;
		if (CVarPTUIDebug.GetValueOnGameThread() > 0) Txt(FString::Printf(TEXT("Stored: food %d  wood %d  stone/flint %d  hides %d   |   loose on the ground %d (spoils / gets scavenged)"), StoreLine(0), StoreLine(1), StoreLine(2), StoreLine(3), FMath::RoundToInt(Loose)), 12.f * s, SH - 116.f * s, FLinearColor(0.8f, 0.9f, 0.7f), 0.9f);
		static const TCHAR* StoreIco[8] = { TEXT("res_meat"), TEXT("res_wood"), TEXT("res_stone"), TEXT("res_hides"), TEXT("res_fish"), TEXT("res_bone"), TEXT("res_grass"), TEXT("res_tools") };
		// ---- Milestone B: In-world Camp Stockpile Pins (Ancient Cities style, distance-faded & de-overlapped)
		if (GPTPinsOpen && PC && E->UIMode == 2 && E->UIPanel == 0 && !GPTJobsOpen && !GPTChronOpen && !E->bFamTree && !GPTDemolish)
		{
			const FVector CamLoc = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : (PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector);
			struct FPinDraw { int32 Idx; FVector2D Sp; float Dist; float Alpha; };
			TArray<FPinDraw> Pins;
			const float SafeMinX = GPTRosterOpen ? 270.f * s : 24.f * s;
			const float SafeMaxX = SW - 290.f * s;
			const float SafeMinY = 166.f * s;
			const float SafeMaxY = SH - 178.f * s;
			for (int32 si = 0; si < E->Stores.Num(); ++si)
			{
				const FPTStore& St = E->Stores[si];
				if (St.Tribe != t) continue;
				if (St.bGround && St.Amount < 5.f) continue;
				const float Dist = FVector::Dist(CamLoc, St.Pos);
				if (Dist > 5800.f) continue;
				FVector2D Sp;
				if (!PC->ProjectWorldLocationToScreen(St.Pos + FVector(0, 0, 145.f), Sp)) continue;
				if (Sp.X < SafeMinX || Sp.X > SafeMaxX || Sp.Y < SafeMinY || Sp.Y > SafeMaxY) continue;
				const float Alpha = Dist < 3600.f ? 1.f : FMath::Clamp(1.f - (Dist - 3600.f) / 2200.f, 0.f, 1.f);
				if (Alpha > 0.08f) Pins.Add({ si, Sp, Dist, Alpha });
			}
			Pins.Sort([](const FPinDraw& A, const FPinDraw& B) { return A.Dist < B.Dist; });
			TArray<FBox2D> Placed;
			const float PW = 72.f * s, PH = 28.f * s;
			for (const FPinDraw& P : Pins)
			{
				const FPTStore& St = E->Stores[P.Idx];
				const float BaseY = P.Sp.Y;
				float px = P.Sp.X - PW * 0.5f, py = P.Sp.Y - PH - 8.f * s;
				for (int32 tries = 0; tries < 6; ++tries)
				{
					FBox2D Cand(FVector2D(px, py), FVector2D(px + PW, py + PH));
					bool bHit = false;
					for (const FBox2D& Ex : Placed) if (Ex.Intersect(Cand)) { bHit = true; break; }
					if (!bHit) break;
					py -= (PH + 4.f * s);
				}
				if (py < SafeMinY) continue;
				Placed.Add(FBox2D(FVector2D(px, py), FVector2D(px + PW, py + PH)));
				const bool bSel = (E->SelStore == P.Idx);
				const bool bHov = PTUI::Hot(px, py, PW, PH);
				const float A = P.Alpha;
				// subtle vertical drop stem
				DrawLine(P.Sp.X, py + PH, P.Sp.X, FMath::Min(BaseY, py + PH + 18.f * s), FLinearColor(0.85f, 0.72f, 0.45f, 0.55f * A), 1.5f * s);
				PTUI::Panel(*this, px, py, PW, PH, 0.f, TEXT("T_UI_Panel_TooltipDark"), FLinearColor(bSel ? 1.15f : 1.f, bSel ? 1.05f : 1.f, 1.f, (bHov || bSel ? 0.98f : 0.88f) * A));
				if (bSel || bHov) DrawRect(FLinearColor(0.9f, 0.72f, 0.35f, 0.22f * A), px + 2.f * s, py + 2.f * s, PW - 4.f * s, PH - 4.f * s);
				PTUI::Icon(*this, StoreIco[FMath::Clamp(St.Kind, 0, 7)], px + 6.f * s, py + 4.f * s, 20.f * s, FLinearColor(1, 1, 1, A));
				const int32 Amt = FMath::RoundToInt(St.Amount);
				const FLinearColor CntCol = Amt <= 0 ? FLinearColor(0.6f, 0.55f, 0.48f, A) : (St.Amount >= St.Cap * 0.85f ? FLinearColor(PTUI::Gold.R, PTUI::Gold.G, PTUI::Gold.B, A) : FLinearColor(PTUI::Cream.R, PTUI::Cream.G, PTUI::Cream.B, A));
				PTUI::TextClip(*this, FString::FromInt(Amt), px + PW - 8.f * s, py + 3.f * s, PW - 32.f * s, 0.52f * s, CntCol, 0, 2);
				// thin fill bar along bottom edge
				const float Fill01 = FMath::Clamp(St.Amount / FMath::Max(1.f, St.Cap), 0.f, 1.f);
				DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), px + 5.f * s, py + PH - 4.f * s, PW - 10.f * s, 2.5f * s);
				if (Fill01 > 0.01f) DrawRect(FLinearColor(0.88f, 0.65f, 0.26f, 0.9f * A), px + 5.f * s, py + PH - 4.f * s, (PW - 10.f * s) * Fill01, 2.5f * s);
				PTUI::Hit(px, py, PW, PH, 20000 + P.Idx);
				if (bHov) GPTTip = FString::Printf(TEXT("%s%s\nStored: %d / %d   Lost: %d\nClick to inspect stockpile"), PTStoreName(St.Kind), St.bGround ? TEXT(" (loose pile)") : TEXT(""), Amt, FMath::RoundToInt(St.Cap), FMath::RoundToInt(St.Spoiled));
			}
		}
		if (E->Stores.IsValidIndex(E->SelStore))
		{
			const FPTStore& St = E->Stores[E->SelStore];
			const bool bFoodSt = (St.Kind == 0 || St.Kind == 4);
			const int32 PresN = FMath::RoundToInt(FMath::Clamp(St.Preserved, 0.f, St.Amount));
			const int32 FreshN = FMath::Max(0, FMath::RoundToInt(St.Amount) - PresN);
			const float W = 408.f * s, HH = 196.f * s, X = GPTRosterOpen ? 268.f * s : 20.f * s, Y = SH - 160.f * GPTUIK - HH - 48.f * s;
			PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
			PTUI::Panel(*this, X + 18.f * s, Y + 18.f * s, 46.f * s, 46.f * s, 0.f, TEXT("T_UI_Slot_Icon"));
			PTUI::Icon(*this, StoreIco[FMath::Clamp(St.Kind, 0, 7)], X + 24.f * s, Y + 24.f * s, 34.f * s);
			PTUI::TextClip(*this, FString::Printf(TEXT("%s%s"), PTStoreName(St.Kind), St.bGround ? TEXT(" (loose)") : TEXT("")), X + 74.f * s, Y + 16.f * s, W - 128.f * s, 0.62f * s, PTUI::Gold, 2);
			PTUI::TextClip(*this, FString::Printf(TEXT("%s  -  %s Clan  (%d / %d)"), PTStoreCategory(St.Kind), GPTTribeN[FMath::Clamp(St.Tribe, 0, 3)], FMath::RoundToInt(St.Amount), FMath::RoundToInt(St.Cap)), X + 74.f * s, Y + 42.f * s, W - 128.f * s, 0.50f * s, PTUI::Cream, 0);
			PTUI::Button(*this, X + W - 46.f * s, Y + 14.f * s, 32.f * s, 32.f * s, s, FString(), 254, TEXT("ui_close"));
			PTUI::Meter(*this, X + 20.f * s, Y + 74.f * s, W - 40.f * s, 22.f * s, St.Amount / FMath::Max(1.f, St.Cap), PTUI::Gold, TEXT("T_UI_Bar_Fill_Amber"));
			if (bFoodSt && St.Cap > 1.f && PresN > 0)
				DrawRect(FLinearColor(0.32f, 0.78f, 0.42f, 0.85f), X + 23.f * s, Y + 77.f * s, (W - 46.f * s) * FMath::Clamp((float)PresN / St.Cap, 0.f, 1.f), 16.f * s);
			if (bFoodSt)
			{
				PTUI::TextClip(*this, FString::Printf(TEXT("Fresh: %d    |    Smoked / Dried: %d"), FreshN, PresN), X + 22.f * s, Y + 104.f * s, W - 44.f * s, 0.54f * s, PTUI::Green, 0);
				const float TempNow = E->GetTime() ? E->GetTime()->GetTemperatureC() : 16.f;
				const TCHAR* SpNote = St.bGround ? TEXT("Exposed on ground — haul to store!") : (TempNow > 22.f ? TEXT("Summer heat: fresh spoils fast — smoking active") : TempNow < 4.f ? TEXT("Winter chill: slow spoilage — smoked lasts winter") : TEXT("Smoking / drying preserves fresh food"));
				PTUI::TextClip(*this, SpNote, X + 22.f * s, Y + 130.f * s, W - 44.f * s, 0.48f * s, PTUI::Cream, 4);
			}
			else
			{
				PTUI::TextClip(*this, FString::Printf(TEXT("Typed sorting: %s"), PTStoreCategory(St.Kind)), X + 22.f * s, Y + 104.f * s, W - 44.f * s, 0.54f * s, PTUI::Cream, 0);
				PTUI::TextClip(*this, TEXT("Protected from food spoilage"), X + 22.f * s, Y + 130.f * s, W - 44.f * s, 0.48f * s, PTUI::Green, 4);
			}
			PTUI::TextClip(*this, FString::Printf(TEXT("Lost to spoilage / scavengers: %d"), FMath::RoundToInt(St.Spoiled)), X + 22.f * s, Y + 158.f * s, W - 44.f * s, 0.48f * s, PTUI::Dim, 4);
		}
		// Milestone E: Building Info Panel (Condition % wear bar & automatic Builder maintenance)
		if (false && E->Sites.IsValidIndex(E->SelSite))
		{
			const FPTSite& BS = E->Sites[E->SelSite];
			const TArray<FPTBuildDef>& BDs = PTBuildDefs();
			const TCHAR* BName = BDs.IsValidIndex(BS.Type) ? BDs[BS.Type].Name : TEXT("Structure");
			const int32 CondPct = FMath::RoundToInt(FMath::Clamp(BS.Condition, 0.f, 100.f));
			const float W = 408.f * s, HH = 226.f * s, X = GPTRosterOpen ? 268.f * s : 20.f * s, Y = SH - 160.f * GPTUIK - HH - 48.f * s;
			PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
			PTUI::Panel(*this, X + 18.f * s, Y + 18.f * s, 46.f * s, 46.f * s, 0.f, TEXT("T_UI_Slot_Icon"));
			PTUI::Icon(*this, TEXT("act_build"), X + 24.f * s, Y + 24.f * s, 34.f * s);
			PTUI::Text(*this, BName, X + 74.f * s, Y + 16.f * s, 0.64f * s, PTUI::Gold, 2);
			PTUI::Text(*this, FString::Printf(TEXT("%s Clan  -  %s"), GPTTribeN[FMath::Clamp(BS.Tribe, 0, 3)], BS.bDone ? TEXT("Built Structure") : TEXT("Under Construction")), X + 74.f * s, Y + 42.f * s, 0.50f * s, PTUI::Cream, 0);
			PTUI::Button(*this, X + W - 46.f * s, Y + 14.f * s, 32.f * s, 32.f * s, s, FString(), 255, TEXT("ui_close"));
			const TCHAR* BarFill = CondPct >= 70 ? TEXT("T_UI_Bar_Fill_Green") : CondPct >= 40 ? TEXT("T_UI_Bar_Fill_Amber") : nullptr;
			PTUI::Meter(*this, X + 20.f * s, Y + 76.f * s, W - 40.f * s, 22.f * s, FMath::Clamp(BS.Condition / 100.f, 0.f, 1.f), FLinearColor::White, BarFill);
			PTUI::Text(*this, FString::Printf(TEXT("Condition: %d%%"), CondPct), X + 22.f * s, Y + 104.f * s, 0.56f * s, CondPct >= 70 ? PTUI::Green : CondPct >= 40 ? PTUI::Gold : PTUI::Red, 0);
			const TCHAR* MNote = BS.bRepairing ? TEXT("Maintenance: Builders repairing (wood / thatch)") : (CondPct < 78 ? TEXT("Maintenance: Worn by weather — builders queued") : TEXT("Maintenance: Sturdy — weather wear active"));
			PTUI::TextClip(*this, MNote, X + 22.f * s, Y + 130.f * s, W - 44.f * s, 0.48f * s, BS.bRepairing ? PTUI::Gold : PTUI::Cream, 4);
			PTUI::Text(*this, TEXT("Storms & winter speed up decay"), X + 22.f * s, Y + 152.f * s, 0.46f * s, PTUI::Dim, 4);
			PTUI::Button(*this, X + 22.f * s, Y + 180.f * s, 152.f * s, 30.f * s, s, TEXT("Demolish (50%)"), 257, TEXT("act_demolish"), false, BS.Tribe == t, 0.44f); PTUI::Button(*this, X + W - 136.f * s, Y + 180.f * s, 116.f * s, 30.f * s, s, TEXT("Repair Now"), 256, nullptr, BS.bRepairing, BS.bDone && CondPct < 99, 0.46f);
		}
	}
	// ---- selected person
	const TArray<FPTAgent>& Ag = E->GetAgents();
	E->RelRows.Reset(); E->RelIds.Reset();
	// S14: family tree panel (generations, mixed lineage marked, dead greyed with cause, every box clickable)
	if (false && E->bFamTree && Ag.IsValidIndex(E->Selected))
	{
		const int32 Me = E->Selected; const FPTAgent& A0 = Ag[Me];
		const float W = 640.f * s, X = SW - W - 14.f * s, Y = 70.f * s, RH = 19.f * s; float y = Y + 10.f * s;
		Box(X, Y, W, 560.f * s);
		Txt(FString::Printf(TEXT("Family tree of %s   %s"), *E->FamName(Me), *E->FamLineage(Me)), X + 12 * s, y, FLinearColor(1.f, 0.8f, 0.45f), 1.05f); y += RH * 1.5f;
		auto MotherOf = [&](int32 i) { return Ag.IsValidIndex(i) ? Ag[i].Mother : INDEX_NONE; };
		auto FatherOf = [&](int32 i) { return Ag.IsValidIndex(i) ? E->FamFather(i) : INDEX_NONE; };
		auto Row = [&](const TCHAR* Gen, const TArray<int32>& Ids)
		{
			Txt(Gen, X + 12 * s, y, FLinearColor(0.9f, 0.75f, 0.5f), 0.9f); y += RH;
			if (!Ids.Num()) { Txt(TEXT("    -"), X + 12 * s, y, FLinearColor(0.5f, 0.5f, 0.5f), 0.85f); y += RH; return; }
			float x = X + 24 * s; int32 n = 0;
			for (int32 id : Ids) if (Ag.IsValidIndex(id))
			{
				const bool bDead = !Ag[id].bAlive; const FString Mix = E->FamLineage(id);
				FString T = E->FamName(id) + (Mix.IsEmpty() ? FString() : TEXT(" *")) + (bDead ? FString(TEXT(" +")) : FString());
				const float w = 150.f * s;
				DrawRect(bDead ? FLinearColor(0.15f, 0.15f, 0.15f, 0.8f) : id == Me ? FLinearColor(0.45f, 0.3f, 0.1f, 0.85f) : FLinearColor(0.25f, 0.18f, 0.1f, 0.85f), x, y, w - 6 * s, RH);
				Txt(T.Left(18), x + 4 * s, y + 1 * s, bDead ? FLinearColor(0.55f, 0.55f, 0.55f) : FLinearColor(0.95f, 0.9f, 0.8f), 0.8f);
				E->RelRows.Add(FBox2D(FVector2D(x, y), FVector2D(x + w - 6 * s, y + RH))); E->RelIds.Add(id);
				x += w; if (++n % 4 == 0) { x = X + 24 * s; y += RH + 2 * s; }
			}
			y += RH + 6 * s;
		};
		const int32 Mo = MotherOf(Me), Fa = FatherOf(Me);
		TArray<int32> GP; for (int32 p : { Mo, Fa }) if (Ag.IsValidIndex(p)) { if (Ag.IsValidIndex(MotherOf(p))) GP.Add(MotherOf(p)); if (Ag.IsValidIndex(FatherOf(p))) GP.Add(FatherOf(p)); }
		TArray<int32> PA; if (Ag.IsValidIndex(Mo)) PA.Add(Mo); if (Ag.IsValidIndex(Fa)) PA.Add(Fa);
		TArray<int32> Gen0; Gen0.Add(Me); if (Ag.IsValidIndex(A0.Mate)) Gen0.Add(A0.Mate);
		for (int32 k = 0; k < Ag.Num(); ++k) if (k != Me && Ag.IsValidIndex(Mo) && Ag[k].Mother == Mo && Gen0.Num() < 8) Gen0.Add(k);
		TArray<int32> Kids; for (int32 k = 0; k < Ag.Num(); ++k) if ((Ag[k].Mother == Me || (E->Soc.IsValidIndex(k) && E->Soc[k].Father == Me)) && Kids.Num() < 8) Kids.Add(k);
		TArray<int32> GK; for (int32 c : Kids) for (int32 k = 0; k < Ag.Num(); ++k) if ((Ag[k].Mother == c || (E->Soc.IsValidIndex(k) && E->Soc[k].Father == c)) && GK.Num() < 8) GK.Add(k);
		Row(TEXT("Grandparents"), GP); Row(TEXT("Parents"), PA); Row(TEXT("Self, mate, siblings"), Gen0); Row(TEXT("Children"), Kids); Row(TEXT("Grandchildren"), GK);
		Txt(TEXT("* mixed-species lineage    + dead (grey)    click a box to go to them"), X + 12 * s, y, FLinearColor(0.7f, 0.65f, 0.55f), 0.8f); y += RH;
		// tribe-wide lineage: how many living people carry mixed blood
		int32 Mixed = 0, Alive = 0; for (int32 k = 0; k < Ag.Num(); ++k) if (Ag[k].bAlive && Ag[k].Tribe == A0.Tribe && E->Soc.IsValidIndex(k) && E->Soc[k].bInit) { ++Alive; if (!E->FamLineage(k).IsEmpty()) ++Mixed; }
		Txt(FString::Printf(TEXT("Tribe lineage: %d of %d living people have mixed-species parents."), Mixed, Alive), X + 12 * s, y, FLinearColor(0.85f, 0.8f, 0.7f), 0.85f);
	}
	// ---- S31 interaction polish: hover ring + name, pulsing ochre selection ring with a click pop, placement dust puff, dog selection
	{
		APlayerController* PCx = GetOwningPlayerController(); const float Tn = GetWorld()->GetRealTimeSeconds();
		auto Ring = [&](const FVector& C, float R, FLinearColor Col, float Th)
		{ FVector2D Prev; bool bPrev = false; for (int32 k = 0; k <= 40; ++k) { const float A = k / 40.f * 2.f * PI; FVector2D Sp; const FVector P = C + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 8.f);
			const bool bOk = PCx && PCx->ProjectWorldLocationToScreen(P, Sp); if (bOk && bPrev) DrawLine(Prev.X, Prev.Y, Sp.X, Sp.Y, Col, Th); Prev = Sp; bPrev = bOk; } };
		auto Feet = [&](const FVector& P) { FVector F = P; F.Z = E->PTGroundZ(P.X, P.Y); return F; };
		// hover: nearest person / animal / dog under the cursor (near agents only)
		GPTHoverDog = INDEX_NONE; int32 HovA = INDEX_NONE; float Best = 38.f * s;
		if (PCx && GPTUIMX >= 0.f && !PTUIOver(GPTUIMX, GPTUIMY))
		{
			for (int32 i = 0; i < Ag.Num(); ++i) { const FPTAgent& Q = Ag[i]; if (!Q.bAlive || !Q.bNear) continue; FVector2D Sp; if (!PCx->ProjectWorldLocationToScreen(Q.Pos + FVector(0, 0, 80.f), Sp)) continue; const float D = FVector2D::Distance(Sp, FVector2D(GPTUIMX, GPTUIMY)); if (D < Best) { Best = D; HovA = i; } }
			for (int32 d = 0; d < E->Dogs.Num(); ++d) { const FPTDog& Dg = E->Dogs[d]; if (!Dg.bAlive) continue; FVector2D Sp; if (!PCx->ProjectWorldLocationToScreen(Dg.Pos + FVector(0, 0, 40.f), Sp)) continue; const float D = FVector2D::Distance(Sp, FVector2D(GPTUIMX, GPTUIMY)); if (D < Best) { Best = D; GPTHoverDog = d; HovA = INDEX_NONE; } }
		}
		FString HovName; FVector HovPos;
		if (HovA != INDEX_NONE)
		{
			const FPTAgent& Q = Ag[HovA]; HovPos = Q.Pos;
			if (E->FamHuman(HovA)) HovName = E->Soc.IsValidIndex(HovA) && E->Soc[HovA].bInit ? FString::Printf(TEXT("%s  -  %s"), *E->Soc[HovA].Name, GPTTribeN[FMath::Clamp((int32)Q.Tribe, 0, 3)]) : FString(TEXT("Person"));
			else if (const UPTSpeciesData* SD = E->GetSpeciesData(Q.Species)) HovName = SD->DisplayName.IsEmpty() ? SD->SpeciesId.ToString() : SD->DisplayName.ToString();
		}
		else if (GPTHoverDog != INDEX_NONE) { HovPos = E->Dogs[GPTHoverDog].Pos; HovName = PTDogName(GPTHoverDog) + TEXT("  -  dog"); }
		float HovRad = GPTHoverDog != INDEX_NONE ? 55.f : 65.f;
		if (HovName.IsEmpty() && PCx && GPTUIMX >= 0.f && !PTUIOver(GPTUIMX, GPTUIMY))
		{
			float BestW = 46.f * s;
			for (int32 si = 0; si < E->Stores.Num(); ++si)
			{
				const FPTStore& St = E->Stores[si]; FVector2D Sp;
				if (!PCx->ProjectWorldLocationToScreen(St.Pos + FVector(0, 0, 50.f), Sp)) continue;
				const float D = FVector2D::Distance(Sp, FVector2D(GPTUIMX, GPTUIMY));
				if (D < BestW) { BestW = D; HovPos = St.Pos; HovName = FString::Printf(TEXT("%s  (%d / %d)"), PTStoreName(St.Kind), FMath::RoundToInt(St.Amount), FMath::RoundToInt(St.Cap)); HovRad = 95.f; }
			}
			for (int32 bi = 0; bi < E->Sites.Num(); ++bi)
			{
				const FPTSite& Bi = E->Sites[bi]; if (!PTBuildDefs().IsValidIndex(Bi.Type)) continue;
				FVector2D Sp; if (!PCx->ProjectWorldLocationToScreen(Bi.Pos + FVector(0, 0, 100.f), Sp)) continue;
				const float D = FVector2D::Distance(Sp, FVector2D(GPTUIMX, GPTUIMY));
				if (D < BestW) { BestW = D; HovPos = Bi.Pos; HovName = Bi.bDone ? FString(PTBuildDefs()[Bi.Type].Name) : FString::Printf(TEXT("%s (building %.0f%%)"), PTBuildDefs()[Bi.Type].Name, FMath::Clamp(Bi.Progress * 100.f, 0.f, 100.f)); HovRad = 135.f; }
			}
		}
		if (HovName.IsEmpty() && E->HoverDemoSite != INDEX_NONE && E->Sites.IsValidIndex(E->HoverDemoSite))
		{
			const FPTSite& Bi = E->Sites[E->HoverDemoSite];
			if (PTBuildDefs().IsValidIndex(Bi.Type)) { HovPos = Bi.Pos; HovName = FString::Printf(TEXT("%s  -  Click to inspect"), PTBuildDefs()[Bi.Type].Name); HovRad = 155.f; }
		}
		if (!HovName.IsEmpty())
		{
			const FVector HF = Feet(HovPos);
			Ring(HF, HovRad, FLinearColor(1.f, 0.94f, 0.74f, 0.85f), 2.4f * s);
			Ring(HF, HovRad * 0.86f, FLinearColor(1.f, 0.88f, 0.55f, 0.42f), 1.4f * s);
			FVector2D Sp; if (PCx && PCx->ProjectWorldLocationToScreen(HovPos + FVector(0, 0, 200.f), Sp)) { const float w = FMath::Min(SW - 24.f * s, PTUI::Size(*this, HovName, 0.55f * s).X + 28.f * s); const float hx = FMath::Clamp(Sp.X, w * 0.5f + 8.f, SW - w * 0.5f - 8.f); const float hy = FMath::Clamp(Sp.Y - 34.f * s, 8.f, SH - 40.f * s); PTUI::Panel(*this, hx - w * 0.5f, hy, w, 32.f * s, 0.f, TEXT("T_UI_Panel_TooltipDark")); PTUI::TextClip(*this, HovName, hx, hy + 6.f * s, w - 16.f * s, 0.55f * s, PTUI::Cream, 0, 1); }
			if (GPTHoverDog != INDEX_NONE) PTUI::Hit(GPTUIMX - 4.f, GPTUIMY - 4.f, 8.f, 8.f, 600 + GPTHoverDog);
		}
		if (E->PlaceType >= 0 && PTBuildDefs().IsValidIndex(E->PlaceType))
		{
			FString Why; const bool bOk = E->IsPlacementValid(E->UITribe, E->PlaceType, E->GhostPos, &Why);
			const FLinearColor Grn(0.18f, 0.95f, 0.38f, 0.92f), Red(0.96f, 0.22f, 0.18f, 0.92f);
			const FVector GF = Feet(E->GhostPos);
			Ring(GF, 195.f, bOk ? Grn : Red, 3.2f * s); Ring(GF, 165.f, bOk ? FLinearColor(0.18f, 0.95f, 0.38f, 0.45f) : FLinearColor(0.96f, 0.22f, 0.18f, 0.45f), 1.6f * s);
			FVector2D GSp; if (PCx && PCx->ProjectWorldLocationToScreen(E->GhostPos + FVector(0, 0, 220.f), GSp))
			{
				const FString Tag = bOk ? FString::Printf(TEXT("VALID: %s"), PTBuildDefs()[E->PlaceType].Name) : FString::Printf(TEXT("BLOCKED: %s"), *Why);
				const float tw = FMath::Min(SW - 24.f * s, PTUI::Size(*this, Tag, 0.56f * s).X + 26.f * s);
				const float gx = FMath::Clamp(GSp.X, tw * 0.5f + 8.f, SW - tw * 0.5f - 8.f), gy = FMath::Clamp(GSp.Y - 34.f * s, 8.f, SH - 40.f * s);
				PTUI::Panel(*this, gx - tw * 0.5f, gy, tw, 32.f * s, 0.f, TEXT("T_UI_Panel_TooltipDark"));
				PTUI::TextClip(*this, Tag, gx, gy + 6.f * s, tw - 16.f * s, 0.56f * s, bOk ? Grn : Red, 2, 1);
			}
			if (E->bPlacementDemoDual)
			{
				const FVector BF = Feet(E->BlockedGhostPos);
				Ring(BF, 195.f, Red, 3.2f * s); Ring(BF, 165.f, FLinearColor(0.96f, 0.22f, 0.18f, 0.45f), 1.6f * s);
				FVector2D BSp; if (PCx && PCx->ProjectWorldLocationToScreen(E->BlockedGhostPos + FVector(0, 0, 220.f), BSp))
				{
					const FString BTag = FString::Printf(TEXT("BLOCKED: %s"), *E->BlockedGhostReason);
					const float bw = FMath::Min(SW - 24.f * s, PTUI::Size(*this, BTag, 0.56f * s).X + 26.f * s);
					const float bx = FMath::Clamp(BSp.X, bw * 0.5f + 8.f, SW - bw * 0.5f - 8.f), by = FMath::Clamp(BSp.Y - 34.f * s, 8.f, SH - 40.f * s);
					PTUI::Panel(*this, bx - bw * 0.5f, by, bw, 32.f * s, 0.f, TEXT("T_UI_Panel_TooltipDark"));
					PTUI::TextClip(*this, BTag, bx, by + 6.f * s, bw - 16.f * s, 0.56f * s, Red, 2, 1);
				}
			}
			// Milestone X: Bottom placement hint consolidated into the non-overlapping top-center Placement Banner (zero clash with bottom Quick Bar)
		}
		// selection ring (person or dog) with a pop on new selection
		static int32 LastSelKey = -99; static float SelT0 = 0.f; const int32 SelKey = E->Selected != INDEX_NONE ? E->Selected : (GPTSelDog != INDEX_NONE ? 100000 + GPTSelDog : -1);
		if (SelKey != LastSelKey) { LastSelKey = SelKey; SelT0 = Tn; }
		FVector SelPos; bool bSel = false;
		if (Ag.IsValidIndex(E->Selected) && Ag[E->Selected].bAlive) { SelPos = Ag[E->Selected].Pos; bSel = true; }
		else if (E->Dogs.IsValidIndex(GPTSelDog) && E->Dogs[GPTSelDog].bAlive) { SelPos = E->Dogs[GPTSelDog].Pos; bSel = true; }
		if (bSel)
		{
			const float Pop = FMath::Max(0.f, 1.f - (Tn - SelT0) / 0.25f); const float RR = 72.f + 6.f * FMath::Sin(Tn * 4.f) + 40.f * Pop;
			const FLinearColor Och = FLinearColor::FromSRGBColor(FColor(0xCC, 0x8A, 0x2B)); const FVector F = Feet(SelPos);
			Ring(F, RR, FLinearColor(Och.R, Och.G, Och.B, 0.95f), 3.f * s); Ring(F, RR * 0.82f, FLinearColor(Och.R, Och.G, Och.B, 0.45f), 1.5f * s);
		}
		if (!bSel && E->InspectObj.bActive)
		{ // 20 Dec: subtle ground ring around the clicked world object
			const FLinearColor Och = FLinearColor::FromSRGBColor(FColor(0xCC, 0x8A, 0x2B)); const FVector F = Feet(E->InspectObj.Pos); const float RR = E->InspectObj.Radius + 4.f * FMath::Sin(Tn * 4.f);
			Ring(F, RR, FLinearColor(Och.R, Och.G, Och.B, 0.9f), 3.f * s); Ring(F, RR * 0.86f, FLinearColor(Och.R, Och.G, Och.B, 0.4f), 1.5f * s);
		}
		// placement dust puff
		if (Tn - GPTPuffT < 0.9f) { const float u = (Tn - GPTPuffT) / 0.9f; const FVector F = Feet(GPTPuffPos); for (int32 r = 0; r < 3; ++r) Ring(F, 120.f + 380.f * u + r * 40.f, FLinearColor(0.82f, 0.72f, 0.55f, (1.f - u) * (0.7f - r * 0.2f)), (5.f - r) * s); }
	}
	// ---- S31 dog panel (tamed wolves become camp dogs): name (click to rename), tribe, age, who it follows
	if (false && E->Dogs.IsValidIndex(GPTSelDog) && E->Selected == INDEX_NONE)
	{
		const FPTDog& Dg = E->Dogs[GPTSelDog]; const float W = 400.f * s, HH = 250.f * s, X = 20.f * s, Y = SH - 128.f * s - HH - 24.f * s;
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = 300.f * s, PX = X + (W - PW) * 0.5f; PTUI::Panel(*this, PX, Y - 26.f * s, PW, 64.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		if (GPTRenaming == 2) PTUIRenameBox(*this, PX + 30.f * s, Y - 16.f * s, PW - 60.f * s, s);
		else { PTUI::Text(*this, PTDogName(GPTSelDog), X + W * 0.5f, Y - 16.f * s, 0.95f * s, PTUI::Cream, 3, 1); PTUI::Hit(PX, Y - 26.f * s, PW, 64.f * s, 305); if (PTUI::Hot(PX, Y - 26.f * s, PW, 64.f * s)) GPTTip = TEXT("Rename\nClick, type a name, Enter"); }
		PTUI::Text(*this, FString::Printf(TEXT("Camp dog  -  %s"), E->GetTribes().IsValidIndex(Dg.Tribe) ? GPTTribeN[FMath::Clamp((int32)E->GetTribes()[Dg.Tribe].Tribe, 0, 3)] : TEXT("")), X + W * 0.5f, Y + 44.f * s, 0.56f * s, PTUI::Dim, 4, 1);
		float y = Y + 80.f * s;
		PTUI::Text(*this, FString::Printf(TEXT("Age: %d days"), (int32)Dg.Age), X + 30.f * s, y, 0.62f * s, PTUI::Cream); y += 28.f * s;
		PTUI::Text(*this, FString::Printf(TEXT("Follows: %s"), E->Soc.IsValidIndex(Dg.Follow) && E->Soc[Dg.Follow].bInit ? *E->Soc[Dg.Follow].Name : TEXT("the camp")), X + 30.f * s, y, 0.62f * s, PTUI::Cream); y += 28.f * s;
		PTUI::Text(*this, !Dg.bAlive ? TEXT("Status: Dead") : Dg.bWarning ? TEXT("Status: WARNING — predator near!") : TEXT("Status: Loyal — guarding camp"), X + 30.f * s, y, 0.58f * s, !Dg.bAlive || Dg.bWarning ? PTUI::Red : PTUI::Green); y += 28.f * s;
		PTUI::Text(*this, FString::Printf(TEXT("Role: %s  (Loyalty %d%%)"), PTDogRoleName(Dg.Role), FMath::RoundToInt(Dg.Loyalty)), X + 30.f * s, y, 0.56f * s, PTUI::Gold); PTUI::Button(*this, X + 182.f * s, Y + HH - 62.f * s, 128.f * s, 42.f * s, s, TEXT("Cycle Role"), 307, nullptr, false, true, 0.52f); PTUI::Button(*this, X + 24.f * s, Y + HH - 62.f * s, 150.f * s, 42.f * s, s, TEXT("Rename"), 305, nullptr, GPTRenaming == 2, true, 0.62f); PTUI::Button(*this, X + W - 174.f * s, Y + HH - 62.f * s, 150.f * s, 42.f * s, s, TEXT("Close"), 306, nullptr, false, true, 0.62f);
	}
	// ---- Milestone B: Left-side People Roster Portrait Grid (collapsible, Ancient Cities style)
	if (E->UIMode == 2 && !E->bFamTree)
	{
		TArray<int32> Members;
		for (int32 i = 0; i < Ag.Num(); ++i)
			if (Ag[i].bAlive && Ag[i].Tribe == t && E->FamHuman(i) && E->Soc.IsValidIndex(i) && E->Soc[i].bInit) Members.Add(i);
		Members.Sort([&](int32 A, int32 B) {
			if (A == TS.Chief) return true; if (B == TS.Chief) return false;
			const bool kA = E->FamChild(A), kB = E->FamChild(B);
			if (kA != kB) return !kA;
			const int32 jA = (int32)E->Soc[A].Job, jB = (int32)E->Soc[B].Job;
			return jA != jB ? jA < jB : A < B;
		});
		const float RX = 12.f * s, RY = TopBarBottom + 8.f * s;
		if (!GPTRosterOpen)
		{
			const float CW = 140.f * s, CH = 36.f * s;
			PTUI::Button(*this, RX, RY, CW, CH, s, FString::Printf(TEXT("Tribe (%d) >"), Members.Num()), 250, TEXT("pop_group"), false, true, 0.52f);
			if (PTUI::Hot(RX, RY, CW, CH)) GPTTip = TEXT("People Roster\nExpand your tribe\'s portrait grid");
		}
		else
		{
			const int32 Cols = 4;
			const float Tile = 52.f * s, Gap = 5.f * s, Pad = 11.f * s;
			const float RW = 2.f * Pad + Cols * Tile + (Cols - 1) * Gap;
			const float HeaderH = 38.f * s, FooterH = 30.f * s;
			const float MaxPanelH = FMath::Max(180.f * s, BottomQuickY - 10.f * s - RY);
			const int32 MaxRows = FMath::Clamp(FMath::FloorToInt((MaxPanelH - HeaderH - FooterH) / (Tile + Gap)), 2, 10);
			const int32 PerPage = Cols * MaxRows;
			const int32 NumPages = FMath::Max(1, (Members.Num() + PerPage - 1) / PerPage);
			GPTRosterPage = FMath::Clamp(GPTRosterPage, 0, NumPages - 1);
			const int32 StartIdx = GPTRosterPage * PerPage;
			const int32 EndIdx = FMath::Min(Members.Num(), StartIdx + PerPage);
			const int32 VisCount = EndIdx - StartIdx;
			const int32 Rows = FMath::Max(1, (VisCount + Cols - 1) / Cols);
			const float RH = HeaderH + Rows * (Tile + Gap) + (NumPages > 1 ? FooterH : 10.f * s);
			PTUI::Panel(*this, RX, RY, RW, RH, 0.f, TEXT("T_UI_Panel_MainHide"), FLinearColor(1.f, 1.f, 1.f, 0.95f));
			PTUI::Hit(RX, RY, RW, RH, 0);
			// Header + top-right X close button
			PTUI::Icon(*this, TEXT("pop_group"), RX + 12.f * s, RY + 8.f * s, 22.f * s);
			PTUI::TextClip(*this, FString::Printf(TEXT("TRIBE (%d)"), Members.Num()), RX + 38.f * s, RY + 9.f * s, RW - 78.f * s, 0.56f * s, PTUI::Gold, 2);
			PTUI::Button(*this, RX + RW - 32.f * s, RY + 7.f * s, 24.f * s, 24.f * s, s, TEXT("<"), 250, nullptr, false, true, 0.56f);
			if (PTUI::Hot(RX + RW - 32.f * s, RY + 7.f * s, 24.f * s, 24.f * s)) GPTTip = TEXT("Collapse roster");
			DrawLine(RX + 10.f * s, RY + HeaderH - 4.f * s, RX + RW - 10.f * s, RY + HeaderH - 4.f * s, FLinearColor(0.75f, 0.62f, 0.42f, 0.35f), 1.f);
			static const TCHAR* RJI[12] = { TEXT("pop_group"), TEXT("act_hunt"), TEXT("act_gather"), TEXT("res_tools"), TEXT("act_build"), TEXT("res_fur"), TEXT("need_health"), TEXT("act_defend"), TEXT("pop_child"), TEXT("need_faith"), TEXT("pop_child"), TEXT("act_assign") };
			const UPTSpeciesData* HD = E->GetHumanData(); const float Mat = HD ? FMath::Max(1.f, HD->MaturityDays) : 100.f;
			for (int32 idx = StartIdx; idx < EndIdx; ++idx)
			{
				const int32 AgIdx = Members[idx];
				const FPTAgent& Q = Ag[AgIdx]; const FPTSoc& S = E->Soc[AgIdx];
				const int32 Local = idx - StartIdx, Col = Local % Cols, Row = Local / Cols;
				const float tx = RX + Pad + Col * (Tile + Gap), ty = RY + HeaderH + Row * (Tile + Gap);
				const bool bSel = (E->Selected == AgIdx), bChief = (TS.Chief == AgIdx), bHot = PTUI::Hot(tx, ty, Tile, Tile);
				PTUI::Panel(*this, tx, ty, Tile, Tile, 0.f, bSel ? TEXT("T_UI_Btn_IconSq_Pressed") : bHot ? TEXT("T_UI_Btn_IconSq_Hover") : TEXT("T_UI_Slot_Icon"));
				const bool bKid = E->FamChild(AgIdx), bEld = E->FamElder(AgIdx), bTeen = !bKid && Q.AgeDays < Mat;
				const int32 Yrs = FMath::RoundToInt(Q.AgeDays < Mat ? Q.AgeDays / Mat * 16.f : FMath::Min(70.f, 16.f + 44.f * (Q.AgeDays - Mat) / FMath::Max(1.f, Q.LifeDays - Mat)));
				const TCHAR* FallIco = bKid ? (Yrs < 2 ? TEXT("pop_baby") : TEXT("pop_child")) : bEld ? TEXT("pop_elder") : Q.bFemale ? TEXT("pop_woman") : TEXT("pop_man");
				if (UTexture* PT = PTRosterPortrait(E, AgIdx))
					DrawTexture(PT, tx + 4.f * s, ty + 4.f * s, Tile - 8.f * s, Tile - 8.f * s, 0, 0, 1, 1);
				else
					PTUI::Icon(*this, FallIco, tx + 6.f * s, ty + 6.f * s, Tile - 12.f * s);
				if (bSel)
				{
					const FLinearColor SelC = PTUI::Gold;
					DrawLine(tx + 1, ty + 1, tx + Tile - 1, ty + 1, SelC, 2.f * s); DrawLine(tx + Tile - 1, ty + 1, tx + Tile - 1, ty + Tile - 1, SelC, 2.f * s);
					DrawLine(tx + Tile - 1, ty + Tile - 1, tx + 1, ty + Tile - 1, SelC, 2.f * s); DrawLine(tx + 1, ty + Tile - 1, tx + 1, ty + 1, SelC, 2.f * s);
				}
				// Top-left age / chief badge
				const TCHAR* AgeTag = bChief ? TEXT("C") : bEld ? TEXT("E") : bKid ? TEXT("K") : bTeen ? TEXT("T") : nullptr;
				if (AgeTag)
				{
					const FLinearColor TagBg = bChief ? FLinearColor(0.55f, 0.36f, 0.08f, 0.92f) : FLinearColor(0.08f, 0.06f, 0.04f, 0.85f);
					const FLinearColor TagFg = bChief ? FLinearColor(1.f, 0.9f, 0.45f) : bKid ? FLinearColor(0.65f, 0.88f, 1.f) : PTUI::Cream;
					DrawRect(TagBg, tx + 3.f * s, ty + 3.f * s, 14.f * s, 14.f * s);
					PTUI::Text(*this, AgeTag, tx + 10.f * s, ty + 1.f * s, 0.40f * s, TagFg, 2, 1);
				}
				// Top-right health/mood indicator dot
				const bool bCrit = (Q.Health < 45.f || Q.Wounds > 25.f || S.Injury != 0);
				const bool bWarn = !bCrit && (Q.Hunger > 72.f || Q.Thirst > 72.f || S.Morale < 38.f);
				const FLinearColor DotC = bCrit ? PTUI::Red : bWarn ? PTUI::Gold : PTUI::Green;
				DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.85f), tx + Tile - 12.f * s, ty + 3.f * s, 9.f * s, 9.f * s);
				DrawRect(DotC, tx + Tile - 11.f * s, ty + 4.f * s, 7.f * s, 7.f * s);
				// Bottom-right tiny role/job badge
				const int32 JIdx = FMath::Clamp((int32)S.Job, 0, 11);
				DrawRect(FLinearColor(0.07f, 0.05f, 0.03f, 0.88f), tx + Tile - 20.f * s, ty + Tile - 20.f * s, 18.f * s, 18.f * s);
				PTUI::Icon(*this, RJI[JIdx], tx + Tile - 19.f * s, ty + Tile - 19.f * s, 16.f * s);
				PTUI::Hit(tx, ty, Tile, Tile, 10000 + AgIdx);
				if (bHot) GPTTip = FString::Printf(TEXT("%s%s  -  %s\nAge %d   Health %.0f%%   Mood %.0f%%\nClick to select  |  Click again to follow"), *S.Name, bChief ? TEXT(" (Chief)") : TEXT(""), PTJobName(S.Job), Yrs, Q.Health, S.Morale);
			}
			if (NumPages > 1)
			{
				const float fy = RY + RH - FooterH + 2.f * s;
				PTUI::Button(*this, RX + 12.f * s, fy, 42.f * s, 22.f * s, s, TEXT("<"), 251, nullptr, false, GPTRosterPage > 0, 0.50f);
				PTUI::Text(*this, FString::Printf(TEXT("%d / %d"), GPTRosterPage + 1, NumPages), RX + RW * 0.5f, fy + 1.f * s, 0.48f * s, PTUI::Dim, 4, 1);
				PTUI::Button(*this, RX + RW - 54.f * s, fy, 42.f * s, 22.f * s, s, TEXT(">"), 252, nullptr, false, GPTRosterPage < NumPages - 1, 0.50f);
			}
		}
	}

	// ---- UNIFIED ANCIENT CITIES SELECTION INSPECTOR SIDEBAR (Villagers, Buildings, Camp Dogs & Animals)
	{
		const bool bHasVillager = (E->SelSet.Num() <= 1 && Ag.IsValidIndex(E->Selected) && E->IsPerson(E->Selected) && E->Soc.IsValidIndex(E->Selected) && E->Soc[E->Selected].bInit);
		const bool bHasAnimal   = (!bHasVillager && E->SelSet.Num() <= 1 && Ag.IsValidIndex(E->Selected) && !E->IsPerson(E->Selected));
		const bool bHasBuilding = (!bHasVillager && !bHasAnimal && E->Sites.IsValidIndex(E->SelSite));
		const bool bHasDog      = (!bHasVillager && !bHasAnimal && !bHasBuilding && E->Dogs.IsValidIndex(GPTSelDog));
		const bool bHasWorld    = (!bHasVillager && !bHasAnimal && !bHasBuilding && !bHasDog && E->InspectObj.bActive); // 20 Dec universal click-to-inspect
		if (bHasVillager || bHasBuilding || bHasDog || bHasAnimal || bHasWorld)
		{
			const float W = 372.f * s;
			const float X = GPTRosterOpen ? 269.f * s : 14.f * s;
			const float Y = TopBarBottom + 8.f * s;
			const float HH = FMath::Clamp((BottomQuickY - 10.f * s) - Y, 480.f * s, 760.f * s);
			// Milestone X: Cohesive warm obsidian-slate & ochre-gold Ancient Cities palette
			const FLinearColor BgCol(0.055f, 0.047f, 0.038f, 0.95f);
			const FLinearColor CardCol(0.105f, 0.090f, 0.072f, 0.96f);
			const FLinearColor CardHdr(0.076f, 0.064f, 0.050f, 0.98f);
			const FLinearColor BdrCol(0.46f, 0.36f, 0.22f, 0.84f);
			const FLinearColor HiBdr(0.86f, 0.64f, 0.28f, 0.95f);
			const FLinearColor DimTxt(0.76f, 0.69f, 0.58f, 1.f);
			const FLinearColor LitTxt(0.96f, 0.92f, 0.84f, 1.f);

			auto DrawBorder = [&](float bx, float by, float bw, float bh, FLinearColor col, float th = 1.f)
			{
				DrawLine(bx, by, bx + bw, by, col, th);
				DrawLine(bx + bw, by, bx + bw, by + bh, col, th);
				DrawLine(bx + bw, by + bh, bx, by + bh, col, th);
				DrawLine(bx, by + bh, bx, by, col, th);
			};
			auto DrawCard = [&](float cx, float cy, float cw, float ch, const TCHAR* Title)
			{
				DrawRect(CardCol, cx, cy, cw, ch);
				DrawRect(CardHdr, cx, cy, cw, 24.f * s);
				DrawBorder(cx, cy, cw, ch, FLinearColor(0.40f, 0.31f, 0.19f, 0.82f), 1.f);
				if (Title && Title[0]) PTUI::Text(*this, Title, cx + 10.f * s, cy + 3.f * s, 0.48f * s, PTUI::Gold, 2);
			};
			auto DrawGender = [&](float gx, float gy, float r, bool bFem)
			{
				const FLinearColor Wc(0.96f, 0.97f, 0.99f, 0.98f);
				DrawRect(FLinearColor(0.05f, 0.06f, 0.07f, 0.72f), gx - r - 3.f * s, gy - r - 3.f * s, (r + 3.f * s) * 2.f, (r + 4.f * s) * 2.f);
				for (int32 k = 0; k < 14; ++k)
				{
					const float a0 = k * 2.f * PI / 14.f, a1 = (k + 1) * 2.f * PI / 14.f;
					DrawLine(gx + FMath::Cos(a0) * r, gy + FMath::Sin(a0) * r, gx + FMath::Cos(a1) * r, gy + FMath::Sin(a1) * r, Wc, 1.8f * s);
				}
				if (bFem)
				{
					DrawLine(gx, gy + r, gx, gy + r + 7.f * s, Wc, 1.8f * s);
					DrawLine(gx - 4.f * s, gy + r + 4.f * s, gx + 4.f * s, gy + r + 4.f * s, Wc, 1.8f * s);
				}
				else
				{
					const float d = r * 0.707f, ax = gx + d + 5.5f * s, ay = gy - d - 5.5f * s;
					DrawLine(gx + d, gy - d, ax, ay, Wc, 1.8f * s);
					DrawLine(ax, ay, ax - 4.5f * s, ay, Wc, 1.8f * s);
					DrawLine(ax, ay, ax, ay + 4.5f * s, Wc, 1.8f * s);
				}
			};
			auto DrawArc = [&](float cx, float cy, float r, float frac, FLinearColor col, float th)
			{
				const int32 Segs = 32;
				const int32 N = FMath::Clamp(FMath::RoundToInt(Segs * FMath::Clamp(frac, 0.f, 1.f)), 0, Segs);
				for (int32 k = 0; k < Segs; ++k)
				{
					const float a0 = -PI * 0.5f + k * 2.f * PI / Segs, a1 = -PI * 0.5f + (k + 1) * 2.f * PI / Segs;
					DrawLine(cx + FMath::Cos(a0) * r, cy + FMath::Sin(a0) * r, cx + FMath::Cos(a1) * r, cy + FMath::Sin(a1) * r, k < N ? col : FLinearColor(0.24f, 0.27f, 0.30f, 0.85f), th);
				}
			};

			// Outer warm obsidian frame with drop shadow & top ochre-gold accent hairline
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.42f), X + 4.f * s, Y + 5.f * s, W, HH);
			DrawRect(BgCol, X, Y, W, HH);
			DrawBorder(X, Y, W, HH, BdrCol, 1.4f);
			DrawLine(X + 2.f * s, Y + 1.5f * s, X + W - 2.f * s, Y + 1.5f * s, HiBdr, 2.f);
			PTUI::Hit(X, Y, W, HH, 0);

			// Top-left tribe crest + gold star if favorite/chief
			const bool bIsFav = bHasVillager ? (E->FavAgents.Contains(E->Selected) || (E->TSoc.IsValidIndex(t) && E->TSoc[t].Chief == E->Selected)) : bHasBuilding ? E->FavSites.Contains(E->SelSite) : bHasWorld ? E->InspectObj.bPinned : false;
			PTUI::Icon(*this, TEXT("pop_group"), X + 14.f * s, Y + 14.f * s, 30.f * s, FLinearColor(0.75f, 0.80f, 0.86f, 0.92f));
			if (bIsFav) DrawRect(FLinearColor(0.95f, 0.82f, 0.24f, 1.f), X + 36.f * s, Y + 12.f * s, 9.f * s, 9.f * s);

			// Single close control lives on the bottom action bar (id 369) so the header never draws a second X.

			// Header center: <  [Portrait / Building Thumb]  >
			const float PortSz = 84.f * s;
			const float PortX = X + (W - PortSz) * 0.5f;
			const float PortY = Y + 14.f * s;
			// Cycle < and > arrows
			{
				const float axL = PortX - 38.f * s, axR = PortX + PortSz + 10.f * s, ay = PortY + 26.f * s, as = 28.f * s;
				const bool hL = PTUI::Hot(axL, ay, as, as), hR = PTUI::Hot(axR, ay, as, as);
				PTUI::Text(*this, TEXT("<"), axL + as * 0.5f, ay, 0.78f * s, hL ? FLinearColor::White : DimTxt, 2, 1); PTUI::Hit(axL, ay, as, as, 360);
				PTUI::Text(*this, TEXT(">"), axR + as * 0.5f, ay, 0.78f * s, hR ? FLinearColor::White : DimTxt, 2, 1); PTUI::Hit(axR, ay, as, as, 361);
			}

			const float TabY = Y + 138.f * s;
			const float TabH = 34.f * s;
			const float BodyY = TabY + TabH + 10.f * s;
			const float FootH = 54.f * s;
			const float FootY = Y + HH - FootH;
			const float BodyH = FootY - BodyY - 8.f * s;

			// ==================== 1. VILLAGER INSPECTOR ====================
			if (bHasVillager)
			{
				const int32 Me = E->Selected; const FPTAgent& A = Ag[Me]; const FPTSoc& P = E->Soc[Me];
				const UPTSpeciesData* HD = E->GetHumanData(); const float Mat = HD ? FMath::Max(1.f, HD->MaturityDays) : 100.f;
				const int32 Years = FMath::RoundToInt(A.AgeDays < Mat ? A.AgeDays / Mat * 16.f : FMath::Min(78.f, 16.f + 56.f * (A.AgeDays - Mat) / FMath::Max(1.f, A.LifeDays - Mat)));
				const bool bKid = E->FamChild(Me), bEld = E->FamElder(Me);
				const TCHAR* FallPor = bKid ? (Years < 2 ? TEXT("pop_baby") : TEXT("pop_child")) : bEld ? TEXT("pop_elder") : A.bFemale ? TEXT("pop_woman") : TEXT("pop_man");

				// Portrait + gender badge + olive category circle
				DrawRect(FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), PortX, PortY, PortSz, PortSz);
				if (UTexture* PT = PTPortrait(E, Me)) DrawTexture(PT, PortX + 2.f * s, PortY + 2.f * s, PortSz - 4.f * s, PortSz - 4.f * s, 0, 0, 1, 1);
				else if (UTexture* RP = PTRosterPortrait(E, Me)) DrawTexture(RP, PortX + 2.f * s, PortY + 2.f * s, PortSz - 4.f * s, PortSz - 4.f * s, 0, 0, 1, 1);
				else PTUI::Icon(*this, FallPor, PortX + 6.f * s, PortY + 6.f * s, PortSz - 12.f * s);
				DrawBorder(PortX, PortY, PortSz, PortSz, BdrCol, 1.f);
				DrawGender(PortX + 13.f * s, PortY + PortSz - 14.f * s, 6.f * s, A.bFemale);
				if (!A.bAlive) PTUI::Icon(*this, TEXT("alert_death"), PortX + PortSz - 24.f * s, PortY + 4.f * s, 20.f * s);

				// Olive category emblem left of close button
				{
					const float ex = X + W - 76.f * s, ey = Y + 14.f * s, es = 30.f * s;
					DrawRect(FLinearColor(0.56f, 0.62f, 0.30f, 0.92f), ex, ey, es, es);
					DrawBorder(ex, ey, es, es, FLinearColor(0.76f, 0.82f, 0.48f, 0.9f), 1.f);
					PTUI::Icon(*this, TEXT("res_wood"), ex + 4.f * s, ey + 4.f * s, es - 8.f * s);
				}

				// Centered Name + Age (click name to rename)
				if (GPTRenaming == 1) PTUIRenameBox(*this, X + 60.f * s, PortY + PortSz + 6.f * s, W - 120.f * s, s, false);
				else
				{
					const FString NameAge = P.Injury > 0 ? FString::Printf(TEXT("%s   %d  [%s]"), *P.Name, Years, UPTEcosystemSubsystem::InjuryName(P.Injury)) : FString::Printf(TEXT("%s   %d"), *P.Name, Years);
					PTUI::TextClip(*this, NameAge, X + W * 0.5f, PortY + PortSz + 6.f * s, W - 48.f * s, 0.64f * s, P.Injury > 0 ? FLinearColor(0.98f, 0.52f, 0.36f, 1.f) : LitTxt, 2, 1);
					PTUI::Hit(X + 60.f * s, PortY + PortSz + 4.f * s, W - 120.f * s, 28.f * s, 303);
				}

				// 3 Tabs: Profile (0) | Family (1) | Info (2)
				const int32 Tab = FMath::Clamp(E->InspectorTab, 0, 2);
				static const TCHAR* VTabs[3] = { TEXT("Profile"), TEXT("Family"), TEXT("Info") };
				const float TW = W / 3.f;
				for (int32 ti = 0; ti < 3; ++ti)
				{
					const float tx = X + ti * TW;
					const bool bOn = (Tab == ti), bH = PTUI::Hot(tx, TabY, TW, TabH);
					if (bOn)
					{
						DrawRect(FLinearColor(0.16f, 0.13f, 0.09f, 0.96f), tx, TabY, TW, TabH);
						DrawLine(tx, TabY, tx + TW, TabY, HiBdr, 1.5f);
						DrawRect(HiBdr, tx + 4.f * s, TabY + TabH - 3.f * s, TW - 8.f * s, 3.f * s);
					}
					else
					{
						if (bH) DrawRect(FLinearColor(0.12f, 0.10f, 0.08f, 0.72f), tx, TabY, TW, TabH);
						DrawLine(tx, TabY + TabH, tx + TW, TabY + TabH, BdrCol, 1.2f);
					}
					PTUI::Text(*this, VTabs[ti], tx + TW * 0.5f, TabY + 7.f * s, 0.52f * s, bOn ? PTUI::Gold : (bH ? LitTxt : DimTxt), bOn ? 2 : 0, 1);
					PTUI::Hit(tx, TabY, TW, TabH, 350 + ti);
				}

				const float Pad = 12.f * s;
				const float CW = W - Pad * 2.f;

				if (Tab == 1)
				{
					// ===== TAB 1: FAMILY TREE (Exact match to Gideon's Screenshot 1!) =====
					const int32 Mo = Ag[Me].Mother;
					const int32 Fa = E->FamFather(Me);
					const int32 Mate = Ag[Me].Mate;
					TArray<int32> Parents;
					if (Ag.IsValidIndex(Mo)) Parents.Add(Mo);
					if (Ag.IsValidIndex(Fa) && Fa != Mo) Parents.Add(Fa);
					TArray<int32> Couple;
					if (Ag.IsValidIndex(Mate)) Couple.Add(Mate);
					TArray<int32> Sibs;
					for (int32 k = 0; k < Ag.Num() && Sibs.Num() < 4; ++k)
						if (k != Me && E->FamHuman(k) && ((Ag.IsValidIndex(Mo) && Ag[k].Mother == Mo) || (Ag.IsValidIndex(Fa) && E->FamFather(k) == Fa)))
							Sibs.Add(k);
					TArray<int32> Prog;
					for (int32 k = 0; k < Ag.Num() && Prog.Num() < 4; ++k)
						if (k != Me && E->FamHuman(k) && (Ag[k].Mother == Me || E->FamFather(k) == Me))
							Prog.Add(k);

					auto DrawRelTile = [&](float rx, float ry, float rsz, int32 RelId)
					{
						const FPTAgent& RA = Ag[RelId];
						const bool bDead = !RA.bAlive;
						const bool bHov = PTUI::Hot(rx, ry, rsz, rsz + 18.f * s);
						DrawRect(bHov ? FLinearColor(0.22f, 0.25f, 0.28f, 0.96f) : FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), rx, ry, rsz, rsz);
						const FLinearColor Tint = bDead ? FLinearColor(0.75f, 0.75f, 0.78f, 0.88f) : FLinearColor::White;
						if (UTexture* RT = PTRosterPortrait(E, RelId))
							DrawTexture(RT, rx + 2.f * s, ry + 2.f * s, rsz - 4.f * s, rsz - 4.f * s, 0, 0, 1, 1, Tint);
						else
						{
							const bool rKid = E->FamChild(RelId), rEld = E->FamElder(RelId);
							const TCHAR* rIco = rKid ? TEXT("pop_child") : rEld ? TEXT("pop_elder") : RA.bFemale ? TEXT("pop_woman") : TEXT("pop_man");
							PTUI::Icon(*this, rIco, rx + 6.f * s, ry + 6.f * s, rsz - 12.f * s, Tint);
						}
						DrawBorder(rx, ry, rsz, rsz, bHov ? PTUI::Gold : FLinearColor(0.30f, 0.33f, 0.37f, 0.9f), bHov ? 1.5f : 1.f);
						DrawGender(rx + 11.f * s, ry + rsz - 12.f * s, 5.f * s, RA.bFemale);
						if (bDead)
						{
							DrawRect(FLinearColor(0.08f, 0.08f, 0.09f, 0.82f), rx + rsz - 22.f * s, ry + 2.f * s, 20.f * s, 20.f * s);
							PTUI::Icon(*this, TEXT("alert_death"), rx + rsz - 21.f * s, ry + 3.f * s, 18.f * s);
						}
						const FString RName = E->Soc.IsValidIndex(RelId) && E->Soc[RelId].bInit ? E->Soc[RelId].Name : TEXT("Kin");
						PTUI::TextClip(*this, RName, rx + rsz * 0.5f, ry + rsz + 2.f * s, rsz + 8.f * s, 0.42f * s, bDead ? DimTxt : LitTxt, 0, 1);
						PTUI::Hit(rx, ry, rsz, rsz + 18.f * s, 10000 + RelId);
						if (bHov) GPTTip = FString::Printf(TEXT("%s%s\nClick to inspect"), *RName, bDead ? TEXT(" (Deceased)") : TEXT(""));
					};

					const float Row1H = 128.f * s, Row2H = 128.f * s, Row3H = 128.f * s, GapY = 12.f * s;
					const float GapX = 10.f * s;
					const float ParW = (CW - GapX) * 0.58f;
					const float CplW = CW - GapX - ParW;
					const float TileSz = 68.f * s;

					// Top row: Parents (left) + Couple (right)
					DrawCard(X + Pad, BodyY, ParW, Row1H, TEXT("Parents"));
					if (Parents.Num() == 0) PTUI::Text(*this, TEXT("Unknown parents"), X + Pad + 14.f * s, BodyY + 58.f * s, 0.48f * s, DimTxt, 0);
					else for (int32 i = 0; i < Parents.Num() && i < 2; ++i) DrawRelTile(X + Pad + 12.f * s + i * (TileSz + 10.f * s), BodyY + 32.f * s, TileSz, Parents[i]);

					DrawCard(X + Pad + ParW + GapX, BodyY, CplW, Row1H, TEXT("Couple"));
					if (Couple.Num() == 0) PTUI::Text(*this, TEXT("Unpaired"), X + Pad + ParW + GapX + 14.f * s, BodyY + 58.f * s, 0.48f * s, DimTxt, 0);
					else DrawRelTile(X + Pad + ParW + GapX + (CplW - TileSz) * 0.5f, BodyY + 32.f * s, TileSz, Couple[0]);

					// Middle row: Siblings
					const float SibY = BodyY + Row1H + GapY;
					DrawCard(X + Pad, SibY, CW, Row2H, TEXT("Siblings"));
					if (Sibs.Num() == 0) PTUI::Text(*this, TEXT("No siblings"), X + Pad + 14.f * s, SibY + 58.f * s, 0.48f * s, DimTxt, 0);
					else for (int32 i = 0; i < Sibs.Num(); ++i) DrawRelTile(X + Pad + 12.f * s + i * (TileSz + 12.f * s), SibY + 32.f * s, TileSz, Sibs[i]);

					// Bottom row: Progeny
					const float PrgY = SibY + Row2H + GapY;
					DrawCard(X + Pad, PrgY, CW, Row3H, TEXT("Progeny"));
					if (Prog.Num() == 0) PTUI::Text(*this, TEXT("No progeny"), X + Pad + 14.f * s, PrgY + 58.f * s, 0.48f * s, DimTxt, 0);
					else for (int32 i = 0; i < Prog.Num(); ++i) DrawRelTile(X + Pad + 12.f * s + i * (TileSz + 12.f * s), PrgY + 32.f * s, TileSz, Prog[i]);
				}
				else if (Tab == 0)
				{
					// ===== TAB 0: PROFILE (Activity, Job, Needs, Equipment) =====
					const FString JobS = P.Job == EPTJob::Apprentice ? FString::Printf(TEXT("Apprentice %s"), PTJobName(P.MentorJob)) : FString(PTJobName(P.Job));
					FString Now;
					if (P.Gath) Now = FString::Printf(TEXT("At the %s"), UPTEcosystemSubsystem::GatherName(P.Gath));
					else switch (A.State)
					{
						case EPTCreatureState::Rest: Now = A.Energy < 60.f ? TEXT("Sleeping in family hut") : TEXT("Resting"); break;
						case EPTCreatureState::Flee: Now = TEXT("Fleeing danger!"); break;
						case EPTCreatureState::Hunt: case EPTCreatureState::Attack: Now = TEXT("Hunting / Fighting"); break;
						case EPTCreatureState::Work: Now = FString::Printf(TEXT("Working (%s)"), PTJobName(P.Job)); break;
						default: Now = A.Carry > 0 ? TEXT("Hauling supplies") : FString::Printf(TEXT("Around camp (%s)"), *JobS); break;
					}
					DrawCard(X + Pad, BodyY, CW, 112.f * s, TEXT("Status & Role"));
					PTUI::TextClip(*this, Now, X + Pad + 12.f * s, BodyY + 32.f * s, CW - 24.f * s, 0.50f * s, LitTxt, 0);
					PTUI::TextClip(*this, FString::Printf(TEXT("Job: %s   |   %s"), *JobS, GPTTribeN[FMath::Clamp((int32)A.Tribe, 0, 3)]), X + Pad + 12.f * s, BodyY + 54.f * s, CW - 24.f * s, 0.46f * s, DimTxt, 0);
					PTUI::Button(*this, X + Pad + 12.f * s, BodyY + 76.f * s, 140.f * s, 26.f * s, s, TEXT("Assign Job"), 301, nullptr, GPTJobPick, A.bAlive && !bKid, 0.44f);
					if (E->TSoc.IsValidIndex(A.Tribe) && E->TSoc[A.Tribe].StarMetalWeapons > 0 && !bKid)
						PTUI::TextClip(*this, TEXT("Star-Metal Gear (+35%)"), X + Pad + 162.f * s, BodyY + 80.f * s, CW - 178.f * s, 0.44f * s, FLinearColor(0.55f, 0.88f, 1.f, 1.f), 0);

					// Needs card
					const float NY = BodyY + 124.f * s;
					DrawCard(X + Pad, NY, CW, 186.f * s, TEXT("Vitals & Needs"));
					struct FN { const TCHAR* Lb; float V; FLinearColor Col; };
					const float WarmV = E->TSoc.IsValidIndex(A.Tribe) ? FMath::Clamp(E->TSoc[A.Tribe].Warmth, 0.f, 100.f) : 80.f;
					const FN Bars[4] = {
						{ TEXT("Health"), FMath::Clamp(A.Health, 0.f, 100.f), FLinearColor(0.32f, 0.78f, 0.42f, 1.f) },
						{ TEXT("Satiety"), FMath::Clamp(100.f - A.Hunger, 0.f, 100.f), FLinearColor(0.88f, 0.68f, 0.24f, 1.f) },
						{ TEXT("Warmth"), WarmV, FLinearColor(0.92f, 0.48f, 0.22f, 1.f) },
						{ TEXT("Morale"), FMath::Clamp(P.Morale, 0.f, 100.f), FLinearColor(0.40f, 0.72f, 0.94f, 1.f) }
					};
					for (int32 bi = 0; bi < 4; ++bi)
					{
						const float by = NY + 34.f * s + bi * 36.f * s;
						PTUI::Text(*this, Bars[bi].Lb, X + Pad + 12.f * s, by, 0.46f * s, LitTxt, 0);
						PTUI::Text(*this, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Bars[bi].V)), X + Pad + CW - 12.f * s, by, 0.46f * s, DimTxt, 0, 2);
						DrawRect(FLinearColor(0.06f, 0.07f, 0.08f, 0.95f), X + Pad + 12.f * s, by + 18.f * s, CW - 24.f * s, 9.f * s);
						DrawRect(Bars[bi].Col, X + Pad + 12.f * s, by + 18.f * s, (CW - 24.f * s) * (Bars[bi].V / 100.f), 9.f * s);
					}

					// Job picker popover beside inspector if toggled
					if (GPTJobPick && A.bAlive && !bKid)
					{
						const uint8* Pin = GPTPinJob.Find(Me);
						const float JW = 210.f * s, JH = 10 * 34.f * s + 44.f * s;
						const float JX = FMath::Min(X + W + 8.f * s, SW - JW - 12.f * s), JY = FMath::Clamp(BodyY, TopBarBottom + 8.f * s, SH - JH - 12.f * s);
						DrawRect(BgCol, JX, JY, JW, JH); DrawBorder(JX, JY, JW, JH, BdrCol, 1.f); PTUI::Hit(JX, JY, JW, JH, 0);
						PTUI::Text(*this, TEXT("Assign Job"), JX + JW * 0.5f, JY + 10.f * s, 0.54f * s, PTUI::Gold, 2, 1);
						float jy = JY + 38.f * s;
						PTUI::Button(*this, JX + 12.f * s, jy, JW - 24.f * s, 30.f * s, s, TEXT("Chief decides"), 329, nullptr, !Pin, true, 0.44f); jy += 34.f * s;
						for (int32 j = 1; j <= 9; ++j) { PTUI::Button(*this, JX + 12.f * s, jy, JW - 24.f * s, 30.f * s, s, PTJobName((EPTJob)j), 330 + j, nullptr, Pin && *Pin == j, true, 0.44f); jy += 34.f * s; }
					}
				}
				else
				{
					// ===== TAB 2: BONDS & INFO =====
					DrawCard(X + Pad, BodyY, CW, 175.f * s, TEXT("Clan Bonds"));
					float by = BodyY + 32.f * s;
					int32 Shown = 0;
					for (const FPTBond& B : P.Bonds)
					{
						if (Shown >= 5 || !E->Soc.IsValidIndex(B.Other) || !E->Soc[B.Other].bInit) continue;
						PTUI::TextClip(*this, FString::Printf(TEXT("%s  —  %s (%+.0f)"), *E->Soc[B.Other].Name, PTBondTypeName(B.Type), B.Affinity), X + Pad + 12.f * s, by, CW - 24.f * s, 0.46f * s, B.Affinity >= 0.f ? LitTxt : PTUI::Red, 0);
						by += 24.f * s; ++Shown;
					}
					if (Shown == 0) PTUI::Text(*this, TEXT("No strong clan bonds recorded yet"), X + Pad + 12.f * s, by, 0.46f * s, DimTxt, 0);

					const float INY = BodyY + 187.f * s;
					DrawCard(X + Pad, INY, CW, FMath::Max(140.f * s, BodyH - 190.f * s), TEXT("Traits & Life Notes"));
					float iy = INY + 32.f * s;
					const FString Lin = E->FamLineage(Me);
					PTUI::TextClip(*this, FString::Printf(TEXT("Lineage: %s"), Lin.IsEmpty() ? GPTTribeN[FMath::Clamp((int32)A.Tribe, 0, 3)] : *Lin), X + Pad + 12.f * s, iy, CW - 24.f * s, 0.46f * s, LitTxt, 0); iy += 22.f * s;
					PTUI::TextClip(*this, FString::Printf(TEXT("Trait: %s   |   Respect: %.0f"), PTTrait2Name(P.Trait2), P.Respect), X + Pad + 12.f * s, iy, CW - 24.f * s, 0.46f * s, DimTxt, 0); iy += 24.f * s;
					for (int32 si = FMath::Max(0, P.Story.Num() - 4); si < P.Story.Num(); ++si)
					{
						PTUI::TextClip(*this, FString::Printf(TEXT("- %s"), *P.Story[si]), X + Pad + 12.f * s, iy, CW - 24.f * s, 0.42f * s, DimTxt, 0);
						iy += 20.f * s;
					}
				}
			}
			// ==================== 2. BUILDING / CONSTRUCTION SITE INSPECTOR ====================
			else if (bHasBuilding)
			{
				const FPTSite& BS = E->Sites[E->SelSite];
				const TArray<FPTBuildDef>& BDs = PTBuildDefs();
				const FPTBuildDef& BD = BDs.IsValidIndex(BS.Type) ? BDs[BS.Type] : BDs[0];
				const int32 CondPct = FMath::RoundToInt(FMath::Clamp(BS.Condition, 0.f, 100.f));
				const int32 ProgPct = FMath::RoundToInt(FMath::Clamp(BS.bDone ? 100.f : BS.Progress * 100.f, 0.f, 100.f));

				// Building 3D thumbnail in header
				DrawRect(FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), PortX, PortY, PortSz, PortSz);
				if (UTexture* BT = PTBldIcon(E, BS.Type)) DrawTexture(BT, PortX + 2.f * s, PortY + 2.f * s, PortSz - 4.f * s, PortSz - 4.f * s, 0, 0, 1, 1);
				else PTUI::Icon(*this, TEXT("act_build"), PortX + 10.f * s, PortY + 10.f * s, PortSz - 20.f * s);
				DrawBorder(PortX, PortY, PortSz, PortSz, BdrCol, 1.f);

				// Centered Building Name
				PTUI::TextClip(*this, BD.Name, X + W * 0.5f, PortY + PortSz + 6.f * s, W - 48.f * s, 0.66f * s, LitTxt, 2, 1);

				// 2 Tabs: Overview (0) | Info (1) — exact match to Screenshot 2
				const int32 Tab = FMath::Clamp(E->InspectorTab, 0, 1);
				static const TCHAR* BTabs[2] = { TEXT("Overview"), TEXT("Info") };
				const float TW = W * 0.5f;
				for (int32 ti = 0; ti < 2; ++ti)
				{
					const float tx = X + ti * TW;
					const bool bOn = (Tab == ti), bH = PTUI::Hot(tx, TabY, TW, TabH);
					if (bOn)
					{
						DrawRect(FLinearColor(0.16f, 0.13f, 0.09f, 0.96f), tx, TabY, TW, TabH); DrawRect(HiBdr, tx + 4.f * s, TabY + TabH - 3.f * s, TW - 8.f * s, 3.f * s);
						DrawLine(tx, TabY, tx + TW, TabY, HiBdr, 1.5f);
						DrawLine(tx, TabY, tx, TabY + TabH, HiBdr, 1.2f);
						DrawLine(tx + TW, TabY, tx + TW, TabY + TabH, HiBdr, 1.2f);
					}
					else DrawLine(tx, TabY + TabH, tx + TW, TabY + TabH, HiBdr, 1.2f);
					PTUI::Text(*this, BTabs[ti], tx + TW * 0.5f, TabY + 7.f * s, 0.52f * s, bOn || bH ? LitTxt : DimTxt, bOn ? 2 : 0, 1);
					PTUI::Hit(tx, TabY, TW, TabH, 350 + ti);
				}

				const float Pad = 12.f * s;
				const float CW = W - Pad * 2.f;

				if (Tab == 0)
				{
					// ===== STATE CARD (Exact match to Screenshot 2!) =====
					const float StateH = 152.f * s;
					DrawCard(X + Pad, BodyY, CW, StateH, TEXT("State"));
					const float RingX = X + Pad + 44.f * s, RingY = BodyY + 64.f * s, RingR = 24.f * s;
					const float RingFrac = BS.bDone ? (BS.Condition / 100.f) : BS.Progress;
					const FLinearColor RingCol = BS.bPaused ? FLinearColor(0.55f, 0.65f, 0.80f, 1.f) : BS.bDone ? FLinearColor(0.38f, 0.76f, 0.48f, 1.f) : FLinearColor(0.40f, 0.72f, 0.92f, 1.f);
					DrawArc(RingX, RingY, RingR, RingFrac, RingCol, 4.f * s);
					PTUI::Text(*this, BS.bPaused ? TEXT("Zzz") : BS.bDone ? FString::Printf(TEXT("%d%%"), CondPct) : FString::Printf(TEXT("%d%%"), ProgPct), RingX, RingY - 8.f * s, 0.44f * s, LitTxt, 2, 1);

					const TCHAR* StStr = BS.bPaused ? TEXT("Paused") : BS.bRepairing ? TEXT("Repairing...") : !BS.bDone ? TEXT("Under Construction") : CondPct < 75 ? TEXT("Needs Repair") : TEXT("Active & Operational");
					PTUI::TextClip(*this, StStr, X + Pad + 84.f * s, BodyY + 42.f * s, CW - 100.f * s, 0.54f * s, LitTxt, 2);
					PTUI::TextClip(*this, FString::Printf(TEXT("%s Clan   |   Condition %d%%   |   Build %d%%"), GPTTribeN[FMath::Clamp(BS.Tribe, 0, 3)], CondPct, ProgPct), X + Pad + 84.f * s, BodyY + 68.f * s, CW - 100.f * s, 0.44f * s, DimTxt, 0);

					// Blue home status badge + Repair & Demolish buttons
					DrawRect(FLinearColor(0.28f, 0.58f, 0.78f, 0.92f), X + Pad + 16.f * s, BodyY + 108.f * s, 26.f * s, 26.f * s);
					PTUI::Icon(*this, TEXT("act_build"), X + Pad + 19.f * s, BodyY + 111.f * s, 20.f * s);
					PTUI::Button(*this, X + Pad + 56.f * s, BodyY + 106.f * s, 118.f * s, 30.f * s, s, TEXT("Repair"), 256, nullptr, BS.bRepairing, BS.bDone && CondPct < 99, 0.44f);
					PTUI::Button(*this, X + Pad + 182.f * s, BodyY + 106.f * s, 152.f * s, 30.f * s, s, TEXT("Demolish (50%)"), 257, TEXT("act_demolish"), false, BS.Tribe == t, 0.42f);

					// ===== CONSTITUTION CARD (Material tiles with have / need counts — exact match to Screenshot 2!) =====
					const float ConY = BodyY + StateH + 14.f * s;
					const float ConH = 128.f * s;
					DrawCard(X + Pad, ConY, CW, ConH, TEXT("Constitution"));
					struct FMatTile { const TCHAR* Name; const TCHAR* Ico; int32 Need; int32 Have; };
					TArray<FMatTile> Mats;
					auto AddM = [&](const TCHAR* Nm, const TCHAR* Ic, int32 Need) { if (Need > 0) Mats.Add({ Nm, Ic, Need, 0 }); };
					AddM(TEXT("Wood"),  TEXT("res_wood"),  BD.Wood);
					AddM(TEXT("Stone"), TEXT("res_stone"), BD.Stone);
					AddM(TEXT("Poles"), TEXT("res_poles"), BD.Poles);
					AddM(TEXT("Hides"), TEXT("res_hides"), BD.Hides);
					AddM(TEXT("Grass"), TEXT("res_grass"), BD.Grass);
					int32 RemGot = BS.bDone ? 999999 : BS.Got;
					for (FMatTile& M : Mats) { M.Have = FMath::Min(M.Need, RemGot); RemGot = FMath::Max(0, RemGot - M.Have); }
					if (Mats.Num() == 0) PTUI::Text(*this, TEXT("No materials required"), X + Pad + 14.f * s, ConY + 56.f * s, 0.46f * s, DimTxt, 0);
					else
					{
						const float SlotW = FMath::Min(64.f * s, (CW - 16.f * s) / Mats.Num());
						for (int32 mi = 0; mi < Mats.Num(); ++mi)
						{
							const float mx = X + Pad + 10.f * s + mi * SlotW;
							const float my = ConY + 34.f * s;
							PTUI::Icon(*this, Mats[mi].Ico, mx + (SlotW - 42.f * s) * 0.5f, my, 42.f * s);
							const bool bFull = Mats[mi].Have >= Mats[mi].Need;
							PTUI::Text(*this, FString::Printf(TEXT("%d / %d"), Mats[mi].Have, Mats[mi].Need), mx + SlotW * 0.5f, my + 48.f * s, 0.44f * s, bFull ? LitTxt : PTUI::Gold, 0, 1);
							PTUI::Text(*this, Mats[mi].Name, mx + SlotW * 0.5f, my + 66.f * s, 0.36f * s, DimTxt, 0, 1);
						}
					}
				}
				else
				{
					// ===== BUILDING TAB 1: INFO =====
					DrawCard(X + Pad, BodyY, CW, 210.f * s, TEXT("Structure Info"));
					float iy = BodyY + 34.f * s;
					PTUI::Text(*this, FString::Printf(TEXT("Era Required: Era %d"), BD.Era), X + Pad + 12.f * s, iy, 0.48f * s, LitTxt, 0); iy += 26.f * s;
					const TCHAR* Bonus =
						BS.Type == PTB_FirePit ? TEXT("Warmth hearth, cooking & tribe gathering") :
						BS.Type == PTB_GrainPlot ? TEXT("+10 to +18 Food/day (Spring - Autumn)") :
						BS.Type == PTB_LivestockPen ? TEXT("+8 Food/day & +3 Hides/day year-round") :
						BS.Type == PTB_PotteryKiln ? TEXT("-50% Food spoilage & +4 Preserved Food/day") :
						BS.Type == PTB_Palisade ? TEXT("+15% Camp Defense (stacks up to +45%)") :
						BS.Type == PTB_RockArt ? TEXT("+4 Faith/day & +4 Knowledge/day") :
						TEXT("Supports tribe survival, shelter & craft");
					PTUI::TextClip(*this, Bonus, X + Pad + 12.f * s, iy, CW - 24.f * s, 0.46f * s, PTUI::Gold, 0); iy += 28.f * s;
					PTUI::TextClip(*this, TEXT("Storms & winter wear down condition over time."), X + Pad + 12.f * s, iy, CW - 24.f * s, 0.44f * s, DimTxt, 0);
				}
			}
			// ==================== 3. CAMP DOG INSPECTOR ====================
			else if (bHasDog)
			{
				const FPTDog& Dg = E->Dogs[GPTSelDog];
				DrawRect(FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), PortX, PortY, PortSz, PortSz);
				PTUI::Icon(*this, TEXT("alert_predator"), PortX + 12.f * s, PortY + 12.f * s, PortSz - 24.f * s, PTUI::Gold);
				DrawBorder(PortX, PortY, PortSz, PortSz, BdrCol, 1.f);
				if (GPTRenaming == 2) PTUIRenameBox(*this, X + 60.f * s, PortY + PortSz + 6.f * s, W - 120.f * s, s, false);
				else { PTUI::TextClip(*this, PTDogName(GPTSelDog), X + W * 0.5f, PortY + PortSz + 6.f * s, W - 48.f * s, 0.66f * s, LitTxt, 2, 1); PTUI::Hit(X + 60.f * s, PortY + PortSz + 4.f * s, W - 120.f * s, 28.f * s, 305); }

				const float Pad = 12.f * s, CW = W - Pad * 2.f;
				DrawCard(X + Pad, BodyY, CW, 190.f * s, TEXT("Camp Dog"));
				PTUI::TextClip(*this, FString::Printf(TEXT("Role: %s   |   Loyalty: %d%%"), PTDogRoleName(Dg.Role), FMath::RoundToInt(Dg.Loyalty)), X + Pad + 12.f * s, BodyY + 34.f * s, CW - 24.f * s, 0.48f * s, LitTxt, 0);
				PTUI::TextClip(*this, FString::Printf(TEXT("Health: %d%%   |   Age: %d days"), FMath::RoundToInt(Dg.Health), (int32)Dg.Age), X + Pad + 12.f * s, BodyY + 60.f * s, CW - 24.f * s, 0.46f * s, DimTxt, 0);
				PTUI::TextClip(*this, !Dg.bAlive ? TEXT("Status: Deceased") : Dg.bWarning ? TEXT("Status: WARNING — predator nearby!") : TEXT("Status: Loyal — guarding camp"), X + Pad + 12.f * s, BodyY + 86.f * s, CW - 24.f * s, 0.46f * s, Dg.bWarning ? PTUI::Red : PTUI::Green, 0);
				PTUI::Button(*this, X + Pad + 12.f * s, BodyY + 124.f * s, 165.f * s, 32.f * s, s, TEXT("Cycle Dog Role"), 307, nullptr, false, Dg.bAlive, 0.46f);
			}
			// ==================== 4. WILD / DOMESTICATED ANIMAL INSPECTOR ====================
			else if (bHasAnimal)
			{
				const FPTAgent& A = Ag[E->Selected];
				const UPTSpeciesData* SD = E->GetSpeciesData(A.Species);
				const FString SpName = SD ? (SD->DisplayName.IsEmpty() ? SD->SpeciesId.ToString() : SD->DisplayName.ToString()) : TEXT("Wildlife");
				DrawRect(FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), PortX, PortY, PortSz, PortSz);
				PTUI::Icon(*this, TEXT("alert_predator"), PortX + 12.f * s, PortY + 12.f * s, PortSz - 24.f * s);
				DrawBorder(PortX, PortY, PortSz, PortSz, BdrCol, 1.f);
				PTUI::TextClip(*this, SpName, X + W * 0.5f, PortY + PortSz + 6.f * s, W - 48.f * s, 0.66f * s, LitTxt, 2, 1);

				const float Pad = 12.f * s, CW = W - Pad * 2.f;
				DrawCard(X + Pad, BodyY, CW, 165.f * s, TEXT("Creature Status"));
				PTUI::TextClip(*this, FString::Printf(TEXT("Health: %d%%   |   Energy: %d%%"), FMath::RoundToInt(A.Health), FMath::RoundToInt(A.Energy)), X + Pad + 12.f * s, BodyY + 34.f * s, CW - 24.f * s, 0.48f * s, LitTxt, 0);
				PTUI::TextClip(*this, FString::Printf(TEXT("Age: %.0f days   |   %s"), A.AgeDays, A.bFemale ? TEXT("Female") : TEXT("Male")), X + Pad + 12.f * s, BodyY + 62.f * s, CW - 24.f * s, 0.46f * s, DimTxt, 0);
				PTUI::Text(*this, A.bAlive ? TEXT("Wild Fauna") : TEXT("Carcass"), X + Pad + 12.f * s, BodyY + 90.f * s, 0.46f * s, A.bAlive ? PTUI::Green : PTUI::Red, 0);
			}

			// ==================== 5. WORLD OBJECT INSPECTOR (trees, rocks, plants, stockpiles, crater, caravans, rafts, props, terrain & water) ====================
			else if (bHasWorld)
			{
				const FPTInspectObj& IO = E->InspectObj;
				auto IcoFor = [](const FString& N) -> const TCHAR*
				{
					if (N == TEXT("Wood")) return TEXT("res_wood"); if (N == TEXT("Poles")) return TEXT("res_poles"); if (N == TEXT("Stone")) return TEXT("res_stone");
					if (N == TEXT("Flint")) return TEXT("res_flint"); if (N == TEXT("Hides")) return TEXT("res_hides"); if (N == TEXT("Grass")) return TEXT("res_grass");
					if (N == TEXT("Bone")) return TEXT("res_bone"); if (N == TEXT("Water")) return TEXT("res_water"); return TEXT("res_food");
				};
				const TCHAR* HeadIco = (IO.Kind == 1) ? TEXT("res_wood") : (IO.Kind == 2) ? TEXT("res_stone") : (IO.Kind == 10) ? TEXT("res_water") : (IO.Kind == 5) ? TEXT("res_food") : (IO.Kind == 6) ? TEXT("res_flint") : (IO.Kind == 3 || IO.Kind == 4 || IO.Kind == 13) ? TEXT("res_grass") : TEXT("res_poles");
				DrawRect(FLinearColor(0.09f, 0.10f, 0.11f, 0.95f), PortX, PortY, PortSz, PortSz);
				PTUI::Icon(*this, HeadIco, PortX + 12.f * s, PortY + 12.f * s, PortSz - 24.f * s);
				DrawBorder(PortX, PortY, PortSz, PortSz, BdrCol, 1.f);
				{
					const float ex = X + W - 76.f * s, ey = Y + 14.f * s, es = 30.f * s;
					DrawRect(FLinearColor(0.56f, 0.62f, 0.30f, 0.92f), ex, ey, es, es);
					DrawBorder(ex, ey, es, es, FLinearColor(0.76f, 0.82f, 0.48f, 0.9f), 1.f);
					PTUI::Icon(*this, HeadIco, ex + 4.f * s, ey + 4.f * s, es - 8.f * s);
				}
				if (IO.bPinned) DrawRect(FLinearColor(0.95f, 0.82f, 0.24f, 1.f), X + 36.f * s, Y + 12.f * s, 9.f * s, 9.f * s);
				PTUI::TextClip(*this, IO.Name, X + W * 0.5f, PortY + PortSz + 4.f * s, W - 48.f * s, 0.64f * s, LitTxt, 2, 1);
				PTUI::TextClip(*this, IO.Subtitle, X + W * 0.5f, PortY + PortSz + 24.f * s, W - 48.f * s, 0.44f * s, DimTxt, 0, 1);

				const int32 Tab = FMath::Clamp(E->InspectorTab, 0, 1);
				static const TCHAR* WTabs[2] = { TEXT("Overview"), TEXT("Info") };
				const float TW = W * 0.5f;
				for (int32 ti = 0; ti < 2; ++ti)
				{
					const float tx = X + ti * TW;
					const bool bOn = (Tab == ti), bH = PTUI::Hot(tx, TabY, TW, TabH);
					if (bOn) { DrawRect(FLinearColor(0.16f, 0.13f, 0.09f, 0.96f), tx, TabY, TW, TabH); DrawRect(HiBdr, tx + 4.f * s, TabY + TabH - 3.f * s, TW - 8.f * s, 3.f * s); DrawLine(tx, TabY, tx + TW, TabY, HiBdr, 1.5f); DrawLine(tx, TabY, tx, TabY + TabH, HiBdr, 1.2f); DrawLine(tx + TW, TabY, tx + TW, TabY + TabH, HiBdr, 1.2f); }
					else DrawLine(tx, TabY + TabH, tx + TW, TabY + TabH, HiBdr, 1.2f);
					PTUI::Text(*this, WTabs[ti], tx + TW * 0.5f, TabY + 7.f * s, 0.52f * s, bOn || bH ? LitTxt : DimTxt, bOn ? 2 : 0, 1);
					PTUI::Hit(tx, TabY, TW, TabH, 350 + ti);
				}
				const float Pad = 12.f * s, CW = W - Pad * 2.f;
				if (Tab == 0)
				{
					const float StateH = 150.f * s;
					DrawCard(X + Pad, BodyY, CW, StateH, TEXT("State"));
					const float RingX = X + Pad + 44.f * s, RingY = BodyY + 66.f * s, RingR = 24.f * s;
					const bool bGood = IO.bHarvestable || IO.Kind == 10 || IO.Kind == 11 || IO.Kind == 9 || IO.Kind == 5 || IO.Kind == 7 || IO.Kind == 8;
					DrawArc(RingX, RingY, RingR, bGood ? 1.f : 0.25f, bGood ? FLinearColor(0.38f, 0.76f, 0.48f, 1.f) : FLinearColor(0.75f, 0.62f, 0.30f, 1.f), 4.f * s);
					PTUI::Icon(*this, HeadIco, RingX - 14.f * s, RingY - 14.f * s, 28.f * s);
					// status text (wrapped to two lines if long)
					{
						FString L1 = IO.StateText, L2;
						const float MaxW = CW - 96.f * s;
						if (PTUI::Size(*this, L1, 0.48f * s).X > MaxW) { int32 Cut = L1.Find(TEXT(" - ")); if (Cut == INDEX_NONE) Cut = L1.Find(TEXT(" | ")); if (Cut != INDEX_NONE) { L2 = L1.Mid(Cut + 3); L1 = L1.Left(Cut); } }
						PTUI::TextClip(*this, L1, X + Pad + 84.f * s, BodyY + (L2.IsEmpty() ? 44.f : 34.f) * s, MaxW, 0.48f * s, LitTxt, 0);
						if (!L2.IsEmpty()) PTUI::TextClip(*this, L2, X + Pad + 84.f * s, BodyY + 54.f * s, MaxW, 0.44f * s, LitTxt, 0);
					}
					PTUI::TextClip(*this, FString::Printf(TEXT("%s   |   %.0f m from camp"), *IO.Subtitle, IO.DistCamp), X + Pad + 84.f * s, BodyY + 76.f * s, CW - 100.f * s, 0.42f * s, DimTxt, 0);
					if (IO.bHarvestable)
						PTUI::Button(*this, X + Pad + 84.f * s, BodyY + 104.f * s, 170.f * s, 30.f * s, s, IO.Kind == 6 ? TEXT("Harvest Star-Metal") : IO.Kind == 1 ? TEXT("Send Woodcutter") : TEXT("Send Gatherer"), 371, nullptr, false, true, 0.44f);
					else
						PTUI::TextClip(*this, IO.Kind == 10 ? TEXT("Fishing & fresh water") : IO.Kind == 11 ? TEXT("Terrain") : TEXT("Not harvestable right now"), X + Pad + 84.f * s, BodyY + 108.f * s, CW - 100.f * s, 0.42f * s, DimTxt, 0);

					const float ConY = BodyY + StateH + 14.f * s;
					const float ConH = 128.f * s;
					DrawCard(X + Pad, ConY, CW, ConH, IO.Kind == 5 ? TEXT("Stored") : (IO.Kind == 10 || IO.Kind == 11) ? TEXT("Resources & Use") : TEXT("Yields"));
					if (IO.Yields.Num() == 0) PTUI::Text(*this, TEXT("No harvestable resources"), X + Pad + 14.f * s, ConY + 56.f * s, 0.46f * s, DimTxt, 0);
					else
					{
						const float SlotW = FMath::Min(110.f * s, (CW - 16.f * s) / IO.Yields.Num());
						const float X0 = X + Pad + (CW - SlotW * IO.Yields.Num()) * 0.5f;
						for (int32 mi = 0; mi < IO.Yields.Num(); ++mi)
						{
							const float mx = X0 + mi * SlotW, my = ConY + 34.f * s;
							PTUI::Icon(*this, IcoFor(IO.Yields[mi].Key), mx + (SlotW - 42.f * s) * 0.5f, my, 42.f * s);
							PTUI::Text(*this, IO.Yields[mi].Value, mx + SlotW * 0.5f, my + 48.f * s, 0.46f * s, PTUI::Gold, 2, 1);
							PTUI::Text(*this, IO.Yields[mi].Key, mx + SlotW * 0.5f, my + 66.f * s, 0.38f * s, DimTxt, 0, 1);
						}
					}
				}
				else
				{
					const float CardH = FMath::Min(BodyH, 330.f * s);
					DrawCard(X + Pad, BodyY, CW, CardH, TEXT("Details"));
					float iy = BodyY + 34.f * s;
					// word-wrap the description
					{
						TArray<FString> Words; IO.InfoText.ParseIntoArray(Words, TEXT(" "), true); FString Line;
						for (const FString& Wd : Words)
						{
							const FString Try = Line.IsEmpty() ? Wd : Line + TEXT(" ") + Wd;
							if (PTUI::Size(*this, Try, 0.45f * s).X > CW - 24.f * s && !Line.IsEmpty()) { PTUI::TextClip(*this, Line, X + Pad + 12.f * s, iy, CW - 24.f * s, 0.45f * s, LitTxt, 0); iy += 21.f * s; Line = Wd; }
							else Line = Try;
						}
						if (!Line.IsEmpty()) { PTUI::TextClip(*this, Line, X + Pad + 12.f * s, iy, CW - 24.f * s, 0.45f * s, LitTxt, 0); iy += 21.f * s; }
					}
					iy += 8.f * s;
					for (const FString& XL : IO.Extra) { PTUI::TextClip(*this, XL, X + Pad + 12.f * s, iy, CW - 24.f * s, 0.44f * s, DimTxt, 0); iy += 22.f * s; }
				}
			}
			// ==================== BOTTOM ACTION BAR (5 square bordered buttons matching BOTH screenshots!) ====================
			{
				const float BtnSz = 36.f * s, Gap = 8.f * s;
				const float TotW = 5.f * BtnSz + 4.f * Gap;
				const float StartX = X + (W - TotW) * 0.5f;
				const float BY = FootY + (FootH - BtnSz) * 0.5f;
				struct FActBtn { const TCHAR* Lb; int32 Id; bool bActive; bool bRed; const TCHAR* Tip; };
				const bool bFollowOn = (bHasVillager || bHasAnimal) && E->FollowAgent == E->Selected;
				const bool bPauseOn  = bHasBuilding && E->Sites[E->SelSite].bPaused;
				const FActBtn Acts[5] = {
					{ TEXT("+"), 362, false, false, TEXT("Center Camera") },
					{ TEXT("*"), 363, bIsFav, false, TEXT("Favorite / Pin") },
					{ bHasWorld ? TEXT("G") : bHasBuilding ? TEXT("||") : TEXT("O"), bHasWorld ? 371 : bHasBuilding ? 364 : 300, bHasBuilding ? bPauseOn : bFollowOn, false, bHasWorld ? TEXT("Gather / Harvest") : bHasBuilding ? TEXT("Pause / Resume") : TEXT("Follow Camera") },
					{ bHasWorld ? TEXT("i") : bHasBuilding ? TEXT("R") : TEXT("N"), bHasWorld ? 372 : bHasBuilding ? 256 : (bHasDog ? 305 : 303), false, false, bHasWorld ? TEXT("Info") : bHasBuilding ? TEXT("Repair") : TEXT("Rename") },
					{ TEXT("X"), 369, false, true, TEXT("Close Inspector") }
				};
				for (int32 ai = 0; ai < 5; ++ai)
				{
					const float ax = StartX + ai * (BtnSz + Gap);
					const bool bHov = PTUI::Hot(ax, BY, BtnSz, BtnSz);
					const FLinearColor Fill = Acts[ai].bRed
						? (bHov ? FLinearColor(0.68f, 0.14f, 0.12f, 0.96f) : FLinearColor(0.16f, 0.11f, 0.11f, 0.94f))
						: (Acts[ai].bActive ? FLinearColor(0.32f, 0.24f, 0.12f, 0.96f) : bHov ? FLinearColor(0.22f, 0.18f, 0.12f, 0.96f) : FLinearColor(0.12f, 0.10f, 0.08f, 0.94f));
					DrawRect(Fill, ax, BY, BtnSz, BtnSz);
					DrawBorder(ax, BY, BtnSz, BtnSz, Acts[ai].bRed ? FLinearColor(0.86f, 0.24f, 0.20f, 0.95f) : (Acts[ai].bActive ? PTUI::Gold : BdrCol), 1.2f);
					const FLinearColor TC = Acts[ai].bRed ? FLinearColor(0.95f, 0.28f, 0.22f, 1.f) : (Acts[ai].bActive ? PTUI::Gold : LitTxt);
					PTUI::Text(*this, Acts[ai].Lb, ax + BtnSz * 0.5f, BY + 7.f * s, 0.56f * s, TC, 2, 1);
					PTUI::Hit(ax, BY, BtnSz, BtnSz, Acts[ai].Id);
					if (bHov) GPTTip = Acts[ai].Tip;
				}
			}
		}
	}

	if (false && E->SelSet.Num() <= 1 && Ag.IsValidIndex(E->Selected) && E->Soc.IsValidIndex(E->Selected) && E->Soc[E->Selected].bInit && !E->bFamTree)
	{ // ---- legacy person panel disabled (art pack v1): plaque, portrait, facts, 8 need bars, actions
		const int32 Me = E->Selected; const FPTAgent& A = Ag[Me]; const FPTSoc& P = E->Soc[Me];
		const UPTSpeciesData* HD = E->GetHumanData(); const float Mat = HD ? FMath::Max(1.f, HD->MaturityDays) : 100.f;
		const int32 Years = FMath::RoundToInt(A.AgeDays < Mat ? A.AgeDays / Mat * 16.f : FMath::Min(70.f, 16.f + 44.f * (A.AgeDays - Mat) / FMath::Max(1.f, A.LifeDays - Mat))); const bool bKid = E->FamChild(Me), bEld = E->FamElder(Me);
		const FString Kind = bKid ? (Years < 2 ? TEXT("Baby") : A.bFemale ? TEXT("Girl") : TEXT("Boy")) : bEld ? (A.bFemale ? TEXT("Elder woman") : TEXT("Elder man")) : (A.bFemale ? TEXT("Adult woman") : TEXT("Adult man"));
		const TCHAR* Por = bKid ? (Years < 2 ? TEXT("pop_baby") : TEXT("pop_child")) : bEld ? TEXT("pop_elder") : A.bFemale ? TEXT("pop_woman") : TEXT("pop_man");
		const int32 Tb = FMath::Clamp((int32)A.Tribe, 0, 3);
		const uint8 Gt = P.Gath; FString Now;
		if (Gt) Now = FString::Printf(TEXT("At the %s"), UPTEcosystemSubsystem::GatherName(Gt));
		else if (P.SocAct) { static const TCHAR* SA[] = { TEXT(""), TEXT("Sitting with family"), TEXT("Talking"), TEXT("Hugging"), TEXT("Greeting"), TEXT("Playing"), TEXT("Grooming"), TEXT("Being groomed"), TEXT("Grieving"), TEXT("Eating"), TEXT("Drumming"), TEXT("Dancing"), TEXT("Telling a story"), TEXT("Fighting"), TEXT("Cheering"), TEXT("Praying"), TEXT("Watching") }; Now = P.SocAct < UE_ARRAY_COUNT(SA) ? SA[P.SocAct] : TEXT("With others"); }
		else switch (A.State)
		{
			case EPTCreatureState::Rest: Now = A.Energy < 60.f ? TEXT("Sleeping in the family hut") : TEXT("Resting"); break;
			case EPTCreatureState::Flee: Now = TEXT("Fleeing danger!"); break;
			case EPTCreatureState::Hunt: case EPTCreatureState::Attack: case EPTCreatureState::Circle: case EPTCreatureState::Ambush: Now = TEXT("Hunting"); break;
			case EPTCreatureState::Drink: Now = TEXT("Drinking at the water"); break;
			case EPTCreatureState::Graze: Now = TEXT("Eating from the stores"); break;
			case EPTCreatureState::EatCarcass: Now = TEXT("Butchering a kill"); break;
			case EPTCreatureState::Work: Now = FString::Printf(TEXT("Working (%s)"), PTJobName(P.Job)); break;
			case EPTCreatureState::Raid: Now = TEXT("On a raid"); break;
			default: Now = A.Carry > 0 ? TEXT("Hauling food to the stores") : P.Job == EPTJob::Child ? TEXT("Playing near camp") : P.Job == EPTJob::Gatherer ? TEXT("Gathering") : P.Job == EPTJob::Hunter ? TEXT("Looking for game") : FString::Printf(TEXT("About camp (%s)"), PTJobName(P.Job)); break;
		}
		const float Mo = P.Morale; const TCHAR* Mood = Mo >= 75.f ? TEXT("Happy") : Mo >= 50.f ? TEXT("Content") : Mo >= 30.f ? TEXT("Uneasy") : TEXT("Miserable");
		const bool bHasExtraLine = true;
		const float W = 440.f * s, HH = (bHasExtraLine ? 476.f : 452.f) * s, X = GPTRosterOpen ? 268.f * s : 20.f * s, Y = FMath::Max(166.f * s, SH - 160.f * GPTUIK - HH - 46.f * s);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide"));
		PTUI::Hit(X, Y, W, HH, 0);
		const float PW = 330.f * s; PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 64.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		if (GPTRenaming == 1) PTUIRenameBox(*this, X + (W - PW) * 0.5f + 30.f * s, Y - 16.f * s, PW - 60.f * s, s);
		else { PTUI::Text(*this, P.Name + (E->TSoc[A.Tribe].Chief == Me ? TEXT(" (Chief)") : TEXT("")), X + W * 0.5f, Y - 16.f * s, 0.95f * s, PTUI::Cream, 3, 1); PTUI::Hit(X + (W - PW) * 0.5f, Y - 26.f * s, PW, 64.f * s, 303); if (PTUI::Hot(X + (W - PW) * 0.5f, Y - 26.f * s, PW, 64.f * s)) GPTTip = TEXT("Rename\nClick, type a new name, Enter"); }
		const FString JobS = P.Job == EPTJob::Apprentice ? FString::Printf(TEXT("Apprentice %s"), PTJobName(P.MentorJob)) : FString(PTJobName(P.Job));
		PTUI::Text(*this, FString::Printf(TEXT("%s  -  %s  -  %s"), *JobS, *Kind, GPTTribeN[Tb]), X + W * 0.5f, Y + 44.f * s, 0.56f * s, PTUI::Dim, 4, 1);
		// portrait
		const float PX = X + 26.f * s, PY = Y + 76.f * s, PS = 112.f * s;
		PTUI::Panel(*this, PX, PY, PS, PS, 0.f, TEXT("T_UI_Slot_Icon")); if (UTexture* PT = PTPortrait(E, Me)) DrawTexture(PT, PX + 6.f * s, PY + 6.f * s, PS - 12.f * s, PS - 12.f * s, 0, 0, 1, 1); else PTUI::Icon(*this, Por, PX + 8.f * s, PY + 8.f * s, PS - 16.f * s);
		static const TCHAR* EmbS[4] = { TEXT("T_UI_Emblem_neanderthal_128"), TEXT("T_UI_Emblem_sapiens_128"), TEXT("T_UI_Emblem_denisovan_128"), TEXT("T_UI_Emblem_floresiensis_128") };
		PTUI::Icon(*this, EmbS[Tb], PX + PS - 30.f * s, PY + PS - 30.f * s, 36.f * s);
		// facts
		float fy = PY + 2.f * s; const float FX = PX + PS + 20.f * s, VX = FX + 68.f * s;
		auto Fact = [&](const TCHAR* K, const FString& V, FLinearColor C) { PTUI::Text(*this, K, FX, fy, 0.56f * s, PTUI::Dim, 4); PTUI::Text(*this, V.Left(30), VX, fy - 1.f * s, 0.62f * s, C, 0); fy += 25.f * s; };
		Fact(TEXT("Age"), FString::FromInt(Years) + (bEld ? TEXT("  (Elder)") : TEXT("")) + (A.bAlive ? TEXT("") : TEXT("  (dead)")), bEld ? PTUI::Gold : PTUI::Cream);
		Fact(TEXT("Traits"), FString::Printf(TEXT("%s / %s"), PTPersonalityName(P.Trait), PTTrait2Name(P.Trait2)), PTUI::Cream);
		Fact(TEXT("Task"), A.bCaptive ? FString::Printf(TEXT("%s (%s)"), PTCaptiveStatusName(P.CaptiveStatus), PTCaptiveLaborName(P.AssignedLabor)) : Now, A.bCaptive ? PTUI::Gold : PTUI::Cream);
		Fact(TEXT("Tool"), bKid ? TEXT("None") : FString::Printf(TEXT("%s (%d%%)"), PTToolTierName(P.ToolTier), FMath::RoundToInt(P.ToolDurability)), P.ToolDurability < 25.f ? PTUI::Red : PTUI::Gold);
		const int32 Jx = (int32)(P.Job == EPTJob::Apprentice ? P.MentorJob : P.Job);
		Fact(TEXT("Skill"), FString::Printf(TEXT("Lv %d (%d%%)  Rep %d"), E->GetSkillLevel(Me, Jx), FMath::RoundToInt(P.Skill[FMath::Clamp(Jx, 0, 11)] * 100.f), (int32)P.Respect), PTUI::Cream);
		// 8 need bars (full = good)
		const FPTTribeSoc& MT = E->TSoc[A.Tribe];
		struct FNd { const TCHAR* Ic; const TCHAR* N; float V; const TCHAR* Fill; };
		const FNd Nd[8] = { { TEXT("need_hunger"), TEXT("Hunger"), 100.f - A.Hunger, nullptr }, { TEXT("need_social"), TEXT("Social"), FMath::Clamp(40.f + P.Respect * 0.6f + (P.SocAct ? 20.f : 0.f), 0.f, 100.f), nullptr },
			{ TEXT("need_thirst"), TEXT("Thirst"), 100.f - A.Thirst, TEXT("T_UI_Bar_Fill_Blue") }, { TEXT("need_faith"), TEXT("Faith"), MT.Faith, TEXT("T_UI_Bar_Fill_Ochre") },
			{ TEXT("need_warmth"), TEXT("Warmth"), MT.Warmth, nullptr }, { TEXT("need_health"), TEXT("Health"), A.Health - A.Wounds * 0.5f, nullptr },
			{ TEXT("need_rest"), TEXT("Rest"), A.Energy, nullptr }, { TEXT("need_morale"), TEXT("Morale"), P.Morale, nullptr } };
		const float NY = PY + PS + 22.f * s, CW2 = (W - 52.f * s) * 0.5f;
		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.35f), X + 26.f * s, NY - 10.f * s, W - 52.f * s, 1.5f * s);
		for (int32 k = 0; k < 8; ++k)
		{
			const float nx = X + 26.f * s + (k % 2) * CW2, ny = NY + (k / 2) * 36.f * s;
			PTUI::Icon(*this, Nd[k].Ic, nx, ny, 28.f * s); PTUI::Text(*this, Nd[k].N, nx + 32.f * s, ny + 3.f * s, 0.56f * s, PTUI::Cream, 4);
			const float v = FMath::Clamp(Nd[k].V, 0.f, 100.f); PTUI::Meter(*this, nx + 98.f * s, ny + 6.f * s, CW2 - 110.f * s, 18.f * s, v / 100.f, FLinearColor::White, (v < 30.f) ? nullptr : Nd[k].Fill);
			if (PTUI::Hot(nx, ny, CW2, 32.f * s)) GPTTip = FString::Printf(TEXT("%s %d / 100\n%s"), Nd[k].N, (int32)v, k == 1 ? TEXT("Time with family and friends, and the respect of the tribe") : k == 3 || k == 4 ? TEXT("Shared by the whole tribe") : TEXT("Full is good; low bars need care"));
		}
		// family line
		int32 NK = 0; for (int32 k = 0; k < Ag.Num(); ++k) if (Ag[k].bAlive && Ag[k].Mother == Me) ++NK;
		const FString MaN = E->Soc.IsValidIndex(A.Mate) && E->Soc[A.Mate].bInit ? E->Soc[A.Mate].Name : FString(TEXT("none"));
		const FString FrN = E->Soc.IsValidIndex(P.Friend) && E->Soc[P.Friend].bInit ? E->Soc[P.Friend].Name : FString(TEXT("none"));
		const FString RvS = (E->Soc.IsValidIndex(P.Grudge) && E->Soc[P.Grudge].bInit) ? FString::Printf(TEXT("  Rival: %s"), *E->Soc[P.Grudge].Name) : FString();
		const float LY = NY + 4.f * 36.f * s + 2.f * s;
		PTUI::Text(*this, FString::Printf(TEXT("Mate: %s   Friend: %s   Kids: %d%s"), *MaN, *FrN, NK, *RvS).Left(68), X + 26.f * s, LY, 0.52f * s, PTUI::Dim, 4);
		if (A.bCaptive)
			PTUI::Text(*this, FString::Printf(TEXT("Captive: Obedience %d%%  Unrest %d%%  %s"), FMath::RoundToInt(P.Obedience), FMath::RoundToInt(P.Unrest), P.bUnderGuard ? TEXT("[Guarded]") : TEXT("[Unguarded]")), X + 26.f * s, LY + 22.f * s, 0.48f * s, PTUI::Gold, 0);
		else if (!bKid && P.Disability > 0)
			PTUI::Text(*this, FString::Printf(TEXT("Veteran: %s (shifted to craft/camp role)"), UPTEcosystemSubsystem::DisabilityName(P.Disability)), X + 26.f * s, LY + 22.f * s, 0.50f * s, FLinearColor(1.f, 0.62f, 0.35f), 0);
		else if (bEld)
			PTUI::Text(*this, TEXT("Elder Wisdom Aura: boosts youth learning & tribe mood"), X + 26.f * s, LY + 22.f * s, 0.50f * s, PTUI::Gold, 0);
		else if (!bKid && P.bVeteran)
			PTUI::Text(*this, TEXT("Battle Veteran: scarred survivor (+Respect)"), X + 26.f * s, LY + 22.f * s, 0.50f * s, PTUI::Gold, 0);

		else
			PTUI::Text(*this, FString::Printf(TEXT("Morale: Shl %+.0f  Food %+.0f  Wrm %+.0f  Fth %+.0f  Saf %+.0f"), MT.MoraleShelter, MT.MoraleFood, MT.MoraleWarmth, MT.MoraleFaith, MT.MoraleSafety), X + 26.f * s, LY + 22.f * s, 0.44f * s, PTUI::Dim, 4);		// actions
		const float BY = Y + HH - 62.f * s; const float B1 = 120.f * s;
		PTUI::Button(*this, X + 24.f * s, BY, B1, 42.f * s, s, TEXT("Follow"), 300, nullptr, E->FollowAgent == Me, A.bAlive, 0.62f);
		PTUI::Button(*this, X + 30.f * s + B1, BY, B1, 42.f * s, s, TEXT("Family"), 302, nullptr, false, true, 0.62f);
		PTUI::Button(*this, X + 36.f * s + 2.f * B1, BY, W - 60.f * s - 2.f * B1, 42.f * s, s, TEXT("Assign Job"), 301, nullptr, GPTJobPick, A.bAlive && !bKid, 0.62f);
		if (GPTJobPick && A.bAlive && !bKid)
		{ // job picker: pins this person to a job (the chief stops moving them)
			const uint8* Pin = GPTPinJob.Find(Me);
			const float JX = X + W + 10.f * s, JW = 230.f * s; const float JH = 10 * 40.f * s + 56.f * s; const float JY = FMath::Max(130.f * s, BY + 42.f * s - JH);
			PTUI::Panel(*this, JX, JY, JW, JH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(JX, JY, JW, JH, 0);
			PTUI::Text(*this, TEXT("Assign job"), JX + JW * 0.5f, JY + 16.f * s, 0.7f * s, PTUI::Gold, 2, 1);
			float jy = JY + 46.f * s;
			PTUI::Button(*this, JX + 16.f * s, jy, JW - 32.f * s, 36.f * s, s, TEXT("Chief decides"), 329, nullptr, !Pin, true, 0.5f); jy += 40.f * s;
			for (int32 j = 1; j <= 9; ++j) { PTUI::Button(*this, JX + 16.f * s, jy, JW - 32.f * s, 36.f * s, s, PTJobName((EPTJob)j), 330 + j, nullptr, Pin && *Pin == j, true, 0.5f); jy += 40.f * s; }
		}
	}
	// ---- Milestone X: subtle focus backdrop behind any open management modal
	if (bAnyModalOpen) DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, 0.44f), 0.f, TopBarBottom, SW, SH - TopBarBottom - BottomBarH);
	const float SafeModalTop = TopBarBottom + 36.f * s;
	const float SafeModalBot = BottomQuickY - 12.f * s;
	// ---- research / build panels
	if (E->UIPanel == 1)
	{
		// 17 Dec: research screen in the hide-panel style. Research is automatic (toolmakers, shamans and elders add knowledge every day); this shows what is being learned, how far along, and what each era opens up
		const TArray<FPTTech>& T = PTTechs(); const TArray<FPTBuildDef>& BD = PTBuildDefs();
		const float W = FMath::Min(1240.f * s, SW - 60.f * s), X = (SW - W) * 0.5f, HH = FMath::Min(640.f * s, SafeModalBot - SafeModalTop), Y = SafeModalTop + FMath::Max(0.f, (SafeModalBot - SafeModalTop - HH) * 0.35f);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(420.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header")); PTUI::TextClip(*this, TEXT("Research and eras"), X + W * 0.5f, Y - 10.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 56.f * s, Y + 14.f * s, 40.f * s, 40.f * s, s, FString(), 399, TEXT("ui_close"));
		float y = Y + 54.f * s;
		if (TS.Tech < T.Num())
		{
			const FPTTech& C = T[TS.Tech]; const float Fr = C.Cost > 0 ? FMath::Clamp(TS.Knowledge / C.Cost, 0.f, 1.f) : 1.f;
			PTUI::TextClip(*this, FString::Printf(TEXT("Now learning:  %s"), C.Name), X + 48.f * s, y, W - 120.f * s, 0.72f * s, PTUI::Gold, 2);
			const float MetW = FMath::Min(560.f * s, W * 0.48f);
			PTUI::Meter(*this, X + 48.f * s, y + 44.f * s, MetW, 22.f * s, Fr, PTUI::Gold, TEXT("T_UI_Bar_Fill_Ochre"));
			PTUI::TextClip(*this, FString::Printf(TEXT("%d of %d knowledge  (%d%%)"), (int32)TS.Knowledge, (int32)C.Cost, (int32)(Fr * 100.f)), X + 56.f * s + MetW, y + 44.f * s, W - MetW - 120.f * s, 0.54f * s, PTUI::Cream, 4);
		}
		else PTUI::Text(*this, TEXT("Every discovery has been made."), X + 48.f * s, y, 0.72f * s, PTUI::Gold, 2);
		PTUI::Wrap(*this, FString::Printf(TEXT("Era: %s.  Your people learn on their own: toolmakers, shamans and elders add knowledge every day - more of them means faster discoveries."), PTEraName(TS.Era)), X + 48.f * s, y + 80.f * s, W - 96.f * s, 0.5f * s, PTUI::Dim, 4, 18.f * s, 2);
		y += 124.f * s;
		const float CW = (W - 96.f * s) / 4.f;
		for (int32 e = 1; e <= 4; ++e)
		{
			const float CX = X + 48.f * s + (e - 1) * CW; float cy = y; const bool bReached = e <= TS.Era;
			PTUI::Text(*this, FString::Printf(TEXT("Era %d"), e), CX, cy, 0.5f * s, bReached ? PTUI::Gold : PTUI::Off, 4); cy += 22.f * s;
			PTUI::TextClip(*this, PTEraName(e), CX, cy, CW - 18.f * s, 0.62f * s, bReached ? PTUI::Cream : PTUI::Off, 2); cy += 36.f * s;
			for (int32 k = 0; k < T.Num(); ++k) if (T[k].Era == e)
			{
				if (cy + 34.f * s > Y + HH - 16.f * s) break;
				const bool bDone = k < TS.Tech, bCur = k == TS.Tech; const float RW = CW - 18.f * s, RHh = 34.f * s;
				const FLinearColor C = bDone ? PTUI::Green : bCur ? PTUI::Gold : PTUI::Off;
				DrawRect(FLinearColor(C.R * 0.22f, C.G * 0.22f, C.B * 0.22f, 0.85f), CX, cy, RW, RHh);
				if (bCur) { DrawRect(PTUI::Gold, CX, cy, 4.f * s, RHh); if (T[k].Cost > 0) DrawRect(FLinearColor(0.85f, 0.6f, 0.15f, 0.9f), CX, cy + RHh - 4.f * s, RW * FMath::Clamp(TS.Knowledge / T[k].Cost, 0.f, 1.f), 4.f * s); }
				PTUI::TextClip(*this, FString::Printf(TEXT("%s%s"), bDone ? TEXT("+ ") : bCur ? TEXT("> ") : TEXT(""), T[k].Name), CX + 12.f * s, cy + 6.f * s, RW - 20.f * s, 0.52f * s, bDone || bCur ? PTUI::Cream : PTUI::Off, 4);
				if (PTUI::Hot(CX, cy, RW, RHh)) GPTTip = FString::Printf(TEXT("%s\n%s"), T[k].Name, bDone ? TEXT("Known") : bCur ? *FString::Printf(TEXT("Being learned: %d of %d knowledge"), (int32)TS.Knowledge, (int32)T[k].Cost) : *FString::Printf(TEXT("Needs %d knowledge, after the ones before it"), (int32)T[k].Cost));
				cy += RHh + 6.f * s;
			}
			FString Un; for (int32 b = 0; b < BD.Num(); ++b) if (BD[b].Era == e) { FString Nm(BD[b].Name); Nm.ReplaceInline(TEXT("Spirit totem / shrine"), TEXT("Shrine")); Un += (Un.IsEmpty() ? TEXT("") : TEXT(", ")) + Nm; }
			if (!Un.IsEmpty() && cy + 24.f * s < Y + HH - 12.f * s) { cy += 6.f * s; PTUI::Text(*this, TEXT("Opens:"), CX, cy, 0.46f * s, bReached ? PTUI::Gold : PTUI::Off, 4); const int32 OpenLines = FMath::Clamp(FMath::FloorToInt((Y + HH - 16.f * s - (cy + 20.f * s)) / (19.f * s)), 1, 5); PTUI::Wrap(*this, Un, CX, cy + 20.f * s, CW - 22.f * s, 0.46f * s, bReached ? PTUI::Dim : PTUI::Off, 4, 19.f * s, OpenLines); }
		}
	}
	else if (E->UIPanel == 2 && false)
	{
		const TArray<FPTBuildDef>& B = PTBuildDefs();
		const float W = 560.f * s, X = SW - W - 14.f * s, Y = 70.f * s, RH = 30.f * s;
		Box(X, Y, W, (86.f + 30.f * B.Num()) * s);
		Txt(FString::Printf(TEXT("Build - era %d (%s)"), TS.Era, PTEraName(TS.Era)), X + 12 * s, Y + 8 * s, FLinearColor(1.f, 0.8f, 0.45f), 1.1f);
		Txt(TEXT("Click an item, then click the ground. Right-click cancels."), X + 12 * s, Y + 34 * s, FLinearColor(0.75f, 0.7f, 0.6f), 0.85f);
		E->BuildRows.SetNum(B.Num());
		float y = Y + 60 * s;
		for (int32 k = 0; k < B.Num(); ++k)
		{
			const FPTBuildDef& b = B[k];
			const bool bEra = b.Era <= TS.Era && (k != PTB_Kennel || E->HasTech(t, TEXT("Wolf taming"))) && (k != PTB_DarkAltar || (t >= 0 && t < 4 && E->Religion[t] == 2));
			const bool bOk = bEra && E->CanAfford(t, k);
			if (E->PlaceType == k) DrawRect(FLinearColor(0.35f, 0.5f, 0.2f, 0.7f), X + 6 * s, y - 2 * s, W - 12 * s, RH - 2 * s);
			Txt(FString::Printf(TEXT("%s  %s   poles %d  grass %d  wood %d  stone %d  hides %d %s"), bOk ? TEXT("+") : TEXT("x"), b.Name, b.Poles, b.Grass, b.Wood, b.Stone, b.Hides, !bEra ? (k == PTB_Kennel ? TEXT(" (needs Wolf taming)") : *FString::Printf(TEXT(" (era %d)"), b.Era)) : bOk ? TEXT("") : TEXT(" (site waits for deliveries)")),
				X + 14 * s, y + 3 * s, bOk ? FLinearColor(0.92f, 0.9f, 0.78f) : FLinearColor(0.5f, 0.46f, 0.42f));
			E->BuildRows[k] = FBox2D(FVector2D(X, y), FVector2D(X + W, y + RH));
			y += RH;
		}
	}
	E->FaithRows.Reset();
	if (E->UIPanel == 4) // Advanced Faith & Religion Panel (Spirit Paths, Doctrines/Tenets, Active Rituals, Omens & Heresy)
	{
		const bool bDarkFaith = t >= 0 && t < 4 && E->Religion[t] == 2; // 19 Dec: dark faith gets its own rites row
		const float W = FMath::Min(1120.f * s, SW - 60.f * s), HH = FMath::Min((bDarkFaith ? 768.f : 740.f) * s, SafeModalBot - SafeModalTop), X = (SW - W) * 0.5f, Y = SafeModalTop;
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(400.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		PTUI::TextClip(*this, TEXT("Faith & Religion"), X + W * 0.5f, Y - 10.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 56.f * s, Y + 14.f * s, 40.f * s, 40.f * s, s, FString(), 399, TEXT("ui_close"));

		// Top Status Strip: Devotion, Faith, Heresy, Omen, Active Ritual Buff
		int32 Shamans = 0;
		for (int32 i = 0; i < Ag.Num() && i < E->Soc.Num(); ++i)
			if (Ag[i].bAlive && Ag[i].Tribe == t && !Ag[i].bCaptive && E->Soc[i].Job == EPTJob::Shaman) ++Shamans;
		const float SY = Y + 48.f * s;
		PTUI::TextClip(*this, FString::Printf(TEXT("Devotion: %d"), FMath::FloorToInt(TS.Devotion)), X + 32.f * s, SY, 148.f * s, 0.62f * s, PTUI::Gold, 2);
		PTUI::TextClip(*this, FString::Printf(TEXT("Shamans: %d"), Shamans), X + 185.f * s, SY + 2.f * s, 110.f * s, 0.52f * s, PTUI::Cream, 4);
		PTUI::Text(*this, TEXT("Faith"), X + 305.f * s, SY + 2.f * s, 0.50f * s, PTUI::Dim, 4);
		PTUI::Meter(*this, X + 358.f * s, SY + 4.f * s, 120.f * s, 16.f * s, FMath::Clamp(TS.Faith / 100.f, 0.f, 1.f), PTUI::Gold, TEXT("T_UI_Bar_Fill_Ochre"));
		PTUI::Text(*this, FString::Printf(TEXT("Heresy %d%%"), FMath::RoundToInt(TS.Heresy)), X + 494.f * s, SY + 2.f * s, 0.50f * s, TS.Heresy > 50.f ? PTUI::Red : PTUI::Green, 4);
		PTUI::Meter(*this, X + 595.f * s, SY + 4.f * s, 100.f * s, 16.f * s, FMath::Clamp(TS.Heresy / 100.f, 0.f, 1.f), PTUI::Red, TS.Heresy > 50.f ? nullptr : TEXT("T_UI_Bar_Fill_Green"));
		PTUI::TextClip(*this, FString::Printf(TEXT("Omen: %s (%.0fd)"), PTOmenName(TS.ActiveOmen), FMath::Max(0.f, TS.OmenDaysLeft)), X + FMath::Min(712.f * s, W - 200.f * s), SY + 2.f * s, FMath::Max(80.f * s, W - 744.f * s), 0.50f * s, PTUI::Gold, 4);
		const FString BuffStr = TS.ActiveBuff > 0 ? FString::Printf(TEXT("Active Rite: %s (%.0fd)"), PTRitualName(TS.ActiveBuff - 1), TS.ActiveBuffDaysLeft) : FString(TEXT("Active Rite: None"));
		PTUI::TextClip(*this, FString::Printf(TEXT("%s   |   %s"), *BuffStr, PTOmenDesc(TS.ActiveOmen)), X + 32.f * s, SY + 28.f * s, W - 64.f * s, 0.46f * s, PTUI::Dim, 4);

		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), X + 28.f * s, SY + 54.f * s, W - 56.f * s, 1.5f * s);

		const float Gap = 18.f * s, CY0 = SY + 64.f * s;
		const float ColW = FMath::Min(340.f * s, (W - 64.f * s - 2.f * Gap) / 3.f);
		const float C1 = X + 32.f * s, C2 = C1 + ColW + Gap, C3 = C2 + ColW + Gap;
		const float FaithFoot = (bDarkFaith ? 242.f : 142.f) * s;
		const float ColBot = Y + HH - FaithFoot;
		const float PathRH = FMath::Clamp((ColBot - (CY0 + 28.f * s)) / 5.f, 52.f * s, 80.f * s);
		const float TenRH = FMath::Clamp((ColBot - (CY0 + 28.f * s)) / 6.f, 48.f * s, 67.f * s);

		// Column 1: Spirit Paths (5 Pantheons)
		PTUI::Text(*this, TEXT("SPIRIT PATH (PANTHEON)"), C1, CY0, 0.54f * s, PTUI::Gold, 2);
		float y1 = CY0 + 28.f * s;
		for (int32 p = 0; p < 5; ++p)
		{
			const bool bCur = (TS.SpiritPath == (uint8)p);
			const float RH = PathRH;
			const bool bHot = PTUI::Hot(C1, y1, ColW, RH - 6.f * s);
			PTUI::Panel(*this, C1, y1, ColW, RH - 6.f * s, 0.f, bCur ? TEXT("T_UI_Btn_Large_Pressed") : bHot ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal"));
			if (bCur) DrawRect(PTUI::Gold, C1 + 6.f * s, y1 + 8.f * s, 5.f * s, RH - 22.f * s);
			PTUI::TextClip(*this, PTSpiritPathName((uint8)p), C1 + 18.f * s, y1 + 8.f * s, ColW - (bCur ? 86.f : 30.f) * s, 0.56f * s, bCur ? PTUI::Gold : PTUI::Cream, 2);
			if (bCur) PTUI::Text(*this, TEXT("ACTIVE"), C1 + ColW - 14.f * s, y1 + 10.f * s, 0.44f * s, PTUI::Green, 2, 2);
			PTUI::Wrap(*this, PTSpiritPathDesc((uint8)p), C1 + 18.f * s, y1 + 34.f * s, ColW - 30.f * s, 0.43f * s, PTUI::Dim, 4, 16.f * s, RH > 70.f * s ? 2 : 1);
			PTUI::Hit(C1, y1, ColW, RH - 6.f * s, 900 + p);
			y1 += RH;
		}

		// Column 2: Doctrines / Tenets (6 Unlockable)
		PTUI::Text(*this, TEXT("DOCTRINES & TENETS"), C2, CY0, 0.54f * s, PTUI::Gold, 2);
		float y2 = CY0 + 28.f * s;
		for (int32 k = 0; k < 6; ++k)
		{
			const bool bHas = E->HasTenet(t, k);
			const int32 Cost = PTTenetCost(k);
			const bool bCan = !bHas && TS.Devotion >= Cost;
			const float RH = TenRH;
			const bool bHot = PTUI::Hot(C2, y2, ColW, RH - 5.f * s);
			PTUI::Panel(*this, C2, y2, ColW, RH - 5.f * s, 0.f, bHas ? TEXT("T_UI_Btn_Large_Pressed") : bHot ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal"));
			if (bHas) DrawRect(PTUI::Green, C2 + 6.f * s, y2 + 6.f * s, 5.f * s, RH - 17.f * s);
			PTUI::TextClip(*this, PTTenetName(k), C2 + 16.f * s, y2 + 6.f * s, ColW - 92.f * s, 0.52f * s, bHas ? PTUI::Green : PTUI::Cream, 2);
			PTUI::Text(*this, bHas ? TEXT("UNLOCKED") : FString::Printf(TEXT("%d Dev"), Cost), C2 + ColW - 12.f * s, y2 + 8.f * s, 0.44f * s, bHas ? PTUI::Green : (bCan ? PTUI::Gold : PTUI::Red), 2, 2);
			PTUI::Wrap(*this, PTTenetDesc(k), C2 + 16.f * s, y2 + 28.f * s, ColW - 26.f * s, 0.41f * s, PTUI::Dim, 4, 15.f * s, RH > 60.f * s ? 2 : 1);
			PTUI::Hit(C2, y2, ColW, RH - 5.f * s, 910 + k);
			y2 += RH;
		}

		// Column 3: Active Rituals & Seasonal Festivals (6 Triggerable)
		PTUI::Text(*this, TEXT("RITUALS & FESTIVALS"), C3, CY0, 0.54f * s, PTUI::Gold, 2);
		float y3 = CY0 + 28.f * s;
		for (int32 k = 0; k < 6; ++k)
		{
			const float CD = TS.RitualCooldown[k];
			const float RH = TenRH;
			const bool bHot = PTUI::Hot(C3, y3, ColW, RH - 5.f * s);
			PTUI::Panel(*this, C3, y3, ColW, RH - 5.f * s, 0.f, CD > 0.f ? TEXT("T_UI_Btn_Large_Disabled") : bHot ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal"));
			PTUI::TextClip(*this, PTRitualName(k), C3 + 14.f * s, y3 + 6.f * s, ColW - 118.f * s, 0.52f * s, CD > 0.f ? PTUI::Dim : PTUI::Cream, 2);
			PTUI::TextClip(*this, CD > 0.f ? FString::Printf(TEXT("CD %.0fd"), CD) : PTRitualCostText(k), C3 + ColW - 12.f * s, y3 + 8.f * s, 100.f * s, 0.42f * s, CD > 0.f ? PTUI::Red : PTUI::Gold, 4, 2);
			PTUI::Wrap(*this, PTRitualDesc(k), C3 + 14.f * s, y3 + 28.f * s, ColW - 24.f * s, 0.41f * s, PTUI::Dim, 4, 15.f * s, RH > 60.f * s ? 2 : 1);
			PTUI::Hit(C3, y3, ColW, RH - 5.f * s, 920 + k);
			y3 += RH;
		}

		{
			const float DY = Y + HH - (bDarkFaith ? 162.f : 62.f) * s;
			DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), X + 28.f * s, DY - 10.f * s, W - 56.f * s, 1.5f * s);
			if (bDarkFaith)
			{
				const FString Rel = PTReligionName(E->GetTribes().IsValidIndex(t) ? (int32)E->GetTribes()[t].Tribe : 0, 2);
				PTUI::Text(*this, FString::Printf(TEXT("DARK FAITH RITES  -  %s"), *Rel), X + 32.f * s, DY, 0.54f * s, PTUI::Red, 2);
				const float Fury = E->DarkCombatFury(t);
				if (Fury > 0.f) PTUI::Text(*this, TEXT("Combat fury +20%"), X + W - 32.f * s, DY + 2.f * s, 0.46f * s, PTUI::Red, 2, 2);
				static const TCHAR* DN[3] = { TEXT("Blood Sacrifice"), TEXT("Blood Moon Rite"), TEXT("Raise Skull Stakes") };
				static const TCHAR* DD[3] = { TEXT("An adult captive is bound on the altar: invocation, the ritual strike, blood and a new skull."), TEXT("Call the crimson Blood Moon omen. The cult chants and the warriors burn with +20% combat fury."), TEXT("Raise dark trophy stakes round the altar: devotion rises and heresy is crushed.") };
				const float BW = (W - 64.f * s - 2.f * 18.f * s) / 3.f, BH = 108.f * s, BY = DY + 26.f * s;
				for (int32 k = 0; k < 3; ++k)
				{
					const float BX = X + 32.f * s + k * (BW + 18.f * s);
					const bool bHot = PTUI::Hot(BX, BY, BW, BH);
					PTUI::Panel(*this, BX, BY, BW, BH, 0.f, bHot ? TEXT("T_UI_Btn_Large_Hover") : TEXT("T_UI_Btn_Large_Normal"));
					DrawRect(PTUI::Red, BX + 6.f * s, BY + 8.f * s, 5.f * s, BH - 16.f * s);
					PTUI::TextClip(*this, DN[k], BX + 16.f * s, BY + 8.f * s, BW - 28.f * s, 0.52f * s, PTUI::Cream, 2);
					const float DescW = BW - 28.f * s;
					const float DescSc = 0.40f * s;
					const int32 DescLines = FMath::Clamp(PTUI::WrapCount(*this, DD[k], DescW, DescSc, 4, 4), 1, 4);
					PTUI::Wrap(*this, DD[k], BX + 16.f * s, BY + 32.f * s, DescW, DescSc, PTUI::Dim, 4, 15.f * s, DescLines);
					PTUI::Hit(BX, BY, BW, BH, 930 + k);
				}
			}
			else
			{
				const float BW = 300.f * s, BH = 40.f * s, BX = X + W - 32.f * s - BW;
				PTUI::Button(*this, BX, DY, BW, BH, s, TEXT("Turn to the Dark Faith"), 933, TEXT("need_faith"), false, true, 0.48f);
				if (PTUI::Hot(BX, DY, BW, BH)) GPTTip = TEXT("Turn to the Dark Faith\nBlood rites, the altar of blood and the dark rites.");
				PTUI::TextClip(*this, TEXT("The tribe does not follow a dark faith."), X + 32.f * s, DY + 10.f * s, FMath::Max(80.f * s, BX - X - 48.f * s), 0.46f * s, PTUI::Dim, 4);
			}
		}
		{
			const float FY = Y + HH - (bDarkFaith ? 234.f : 134.f) * s;
			DrawRect(FLinearColor(0.18f, 0.13f, 0.07f, 0.76f), X + 28.f * s, FY, W - 56.f * s, 54.f * s);
			static const TCHAR* BoonN[4] = { TEXT("None"), TEXT("Winter Warmth (Cold Protection)"), TEXT("Hunt Luck (+20% Hunt/Combat)"), TEXT("Bountiful Harvest (+25% Food)") };
			const uint8 CurB = FMath::Min<uint8>(TS.ActiveAncestralBoon, 3);
			PTUI::Text(*this, FString::Printf(TEXT("Festivals & Ancestral Boons%s"), TS.FestivalDaysLeft > 0.f ? TEXT("   -   Festival Active!") : TEXT("")), X + 42.f * s, FY + 6.f * s, 0.48f * s, PTUI::Gold, 2);
			PTUI::TextClip(*this, FString::Printf(TEXT("Active Boon: %s"), BoonN[CurB]), X + 42.f * s, FY + 30.f * s, FMath::Max(80.f * s, W - 500.f * s), 0.44f * s, PTUI::Cream, 4);
			PTUI::Button(*this, X + W - 438.f * s, FY + 8.f * s, 190.f * s, 38.f * s, s, TEXT("Hold Festival"), 962, nullptr, false, true, 0.46f);
			PTUI::Button(*this, X + W - 238.f * s, FY + 8.f * s, 196.f * s, 38.f * s, s, TEXT("Invoke Ancestral Boon"), 963, nullptr, false, true, 0.44f);
		}
		if (!GPTFaithMsg.IsEmpty())
			PTUI::TextClip(*this, GPTFaithMsg, X + W * 0.5f, Y + HH - 26.f * s, W - 80.f * s, 0.50f * s, PTUI::Gold, 4, 1);
	}
	if (E->UIPanel == 7) // Dedicated Captives & Thralls Management Panel (strictly adult-only)
	{
		const float W = FMath::Min(1080.f * s, SW - 60.f * s), HH = FMath::Min(640.f * s, SafeModalBot - SafeModalTop), X = (SW - W) * 0.5f, Y = SafeModalTop + FMath::Max(0.f, (SafeModalBot - SafeModalTop - HH) * 0.35f);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(420.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		PTUI::TextClip(*this, TEXT("Captives & Thralls"), X + W * 0.5f, Y - 10.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 56.f * s, Y + 14.f * s, 40.f * s, 40.f * s, s, FString(), 399, TEXT("ui_close"));

		// Gather adult captives for this tribe
		TArray<int32> CapList;
		for (int32 i = 0; i < Ag.Num() && i < E->Soc.Num(); ++i)
			if (Ag[i].bAlive && Ag[i].bCaptive && Ag[i].Tribe == t && E->Soc[i].bInit) CapList.Add(i);

		// Top Summary Bar
		const float SY = Y + 48.f * s;
		PTUI::TextClip(*this, FString::Printf(TEXT("Adult Captives: %d"), CapList.Num()), X + 32.f * s, SY + 4.f * s, 190.f * s, 0.58f * s, PTUI::Gold, 2);
		PTUI::TextClip(*this, FString::Printf(TEXT("Guard Coverage %d%%"), FMath::RoundToInt(TS.GuardCoverage)), X + 228.f * s, SY + 4.f * s, 150.f * s, 0.50f * s, PTUI::Cream, 4);
		PTUI::Meter(*this, X + 382.f * s, SY + 6.f * s, FMath::Min(120.f * s, W * 0.12f), 16.f * s, FMath::Clamp(TS.GuardCoverage / 100.f, 0.f, 1.f), PTUI::Green, TEXT("T_UI_Bar_Fill_Green"));
		const FLinearColor RC = TS.RevoltRisk >= 60.f ? PTUI::Red : TS.RevoltRisk >= 30.f ? PTUI::Gold : PTUI::Green;
		PTUI::TextClip(*this, FString::Printf(TEXT("Revolt Risk %d%%"), FMath::RoundToInt(TS.RevoltRisk)), X + 512.f * s, SY + 4.f * s, 130.f * s, 0.50f * s, RC, 4);
		PTUI::Meter(*this, X + 646.f * s, SY + 6.f * s, FMath::Min(110.f * s, FMath::Max(40.f * s, W - 240.f * s - 646.f * s - 16.f * s)), 16.f * s, FMath::Clamp(TS.RevoltRisk / 100.f, 0.f, 1.f), RC, TS.RevoltRisk < 30.f ? TEXT("T_UI_Bar_Fill_Green") : TS.RevoltRisk < 60.f ? TEXT("T_UI_Bar_Fill_Ochre") : nullptr);
		PTUI::Button(*this, X + W - 228.f * s, SY - 4.f * s, 196.f * s, 36.f * s, s, TS.bGuardSweepActive ? TEXT("Guards Active") : TEXT("Deploy Guards"), 883, nullptr, TS.bGuardSweepActive, true, 0.48f);

		// Policy Selector Row
		const float PY = SY + 46.f * s, PolW = (W - 88.f * s) / 3.f;
		static const TCHAR* PolT[3] = { TEXT("Harsh (+35% output, high unrest)"), TEXT("Balanced (steady servitude)"), TEXT("Lenient (builds loyalty -> Integrate)") };
		for (int32 p = 0; p < 3; ++p)
		{
			const bool bOn = ((int32)TS.CaptivePolicy == p);
			PTUI::Button(*this, X + 32.f * s + p * (PolW + 12.f * s), PY, PolW, 40.f * s, s, PolT[p], 880 + p, nullptr, bOn, true, 0.44f);
		}

		// Table Headers
		const float HY = PY + 54.f * s;
		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), X + 28.f * s, HY - 6.f * s, W - 56.f * s, 1.5f * s);
		const float CapInner = W - 64.f * s;
		const float ColName = X + 36.f * s, ColOrig = X + 36.f * s + CapInner * 0.20f, ColOb = X + 36.f * s + CapInner * 0.34f, ColUn = X + 36.f * s + CapInner * 0.46f;
		const float ColLab = X + 36.f * s + CapInner * 0.58f, ColAct = X + 36.f * s + CapInner * 0.74f;
		const float LabW = FMath::Max(88.f * s, CapInner * 0.15f), ActW = FMath::Max(58.f * s, (X + W - 36.f * s - ColAct - 8.f * s) / 3.f);
		PTUI::Text(*this, TEXT("CAPTIVE / STATUS"), ColName, HY, 0.46f * s, PTUI::Gold, 2);
		PTUI::Text(*this, TEXT("ORIGIN"), ColOrig, HY, 0.46f * s, PTUI::Gold, 2);
		PTUI::Text(*this, TEXT("OBEDIENCE"), ColOb, HY, 0.46f * s, PTUI::Gold, 2);
		PTUI::Text(*this, TEXT("UNREST"), ColUn, HY, 0.46f * s, PTUI::Gold, 2);
		PTUI::Text(*this, TEXT("ASSIGNED LABOR"), ColLab, HY, 0.46f * s, PTUI::Gold, 2);
		PTUI::Text(*this, TEXT("ACTIONS"), ColAct, HY, 0.46f * s, PTUI::Gold, 2);

		float ry = HY + 28.f * s;
		const float RowH = 56.f * s;
		const int32 MaxRows = FMath::Min(CapList.Num(), 6);
		static const TCHAR* OrigN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
		for (int32 r = 0; r < MaxRows; ++r)
		{
			const int32 Idx = CapList[r];
			const FPTSoc& CS = E->Soc[Idx];
			DrawRect(FLinearColor(0.08f, 0.06f, 0.05f, (r % 2 == 0) ? 0.55f : 0.35f), X + 28.f * s, ry, W - 56.f * s, RowH - 6.f * s);
			const FString StTag = FString::Printf(TEXT("%s (%s)%s"), *CS.Name, PTCaptiveStatusName(CS.CaptiveStatus), CS.bUnderGuard ? TEXT(" [G]") : TEXT(""));
			PTUI::TextClip(*this, StTag, ColName, ry + 14.f * s, ColOrig - ColName - 8.f * s, 0.48f * s, PTUI::Cream, 0);
			const int32 OT = FMath::Clamp((int32)CS.OriginTribe, 0, 3);
			PTUI::TextClip(*this, OrigN[OT], ColOrig, ry + 14.f * s, ColOb - ColOrig - 8.f * s, 0.46f * s, PTUI::Dim, 4);
			PTUI::Meter(*this, ColOb, ry + 10.f * s, FMath::Min(110.f * s, ColUn - ColOb - 10.f * s), 14.f * s, FMath::Clamp(CS.Obedience / 100.f, 0.f, 1.f), PTUI::Green, TEXT("T_UI_Bar_Fill_Green"));
			PTUI::Text(*this, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(CS.Obedience)), ColOb, ry + 28.f * s, 0.40f * s, PTUI::Dim, 4);
			PTUI::Meter(*this, ColUn, ry + 10.f * s, FMath::Min(110.f * s, ColLab - ColUn - 10.f * s), 14.f * s, FMath::Clamp(CS.Unrest / 100.f, 0.f, 1.f), PTUI::Red, CS.Unrest < 40.f ? TEXT("T_UI_Bar_Fill_Ochre") : nullptr);
			PTUI::Text(*this, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(CS.Unrest)), ColUn, ry + 28.f * s, 0.40f * s, CS.Unrest > 60.f ? PTUI::Red : PTUI::Dim, 4);
			PTUI::Button(*this, ColLab, ry + 8.f * s, LabW, 34.f * s, s, PTCaptiveLaborName(CS.AssignedLabor), 30000 + Idx, nullptr, false, true, 0.44f);
			PTUI::Button(*this, ColAct, ry + 8.f * s, ActW, 34.f * s, s, TEXT("Integrate"), 35000 + Idx, nullptr, false, CS.Obedience >= 65.f, 0.42f);
			PTUI::Button(*this, ColAct + ActW + 4.f * s, ry + 8.f * s, ActW, 34.f * s, s, TEXT("Ransom"), 40000 + Idx, nullptr, false, true, 0.42f);
			PTUI::Button(*this, ColAct + 2.f * (ActW + 4.f * s), ry + 8.f * s, ActW, 34.f * s, s, TEXT("Free"), 45000 + Idx, nullptr, false, true, 0.42f);
			ry += RowH;
		}
		if (CapList.Num() == 0)
		{
			PTUI::Wrap(*this, TEXT("No adult captives currently held. Capture rival raiders in battle or demand tribute in Tribes Diplomacy."), X + 40.f * s, ry + 52.f * s, W - 80.f * s, 0.54f * s, PTUI::Dim, 4, 20.f * s, 2);
		}

		// Footer
		const float FY = Y + HH - 60.f * s;
		PTUI::TextClip(*this, FString::Printf(TEXT("Freed: %d   |   Integrated: %d   |   Escaped: %d   |   Revolts Quelled: %d"), TS.CaptivesFreed, TS.CaptivesIntegrated, TS.CaptivesEscaped, TS.RevoltsQuelled), X + 32.f * s, FY + 8.f * s, W - 230.f * s, 0.46f * s, PTUI::Dim, 4);
		PTUI::Button(*this, X + W - 180.f * s, FY, 140.f * s, 36.f * s, s, TEXT("Free All"), 884, nullptr, false, CapList.Num() > 0, 0.46f);
		if (!GPTCapMsg.IsEmpty())
			PTUI::TextClip(*this, GPTCapMsg, X + W * 0.5f, FY - 24.f * s, W - 80.f * s, 0.48f * s, PTUI::Gold, 4, 1);
	}
	if (E->UIPanel == 8) // Clan Relationships, Domesticated Dogs & New Buildings Panel (zero overlap with Inspector)
	{
		const bool bInspVis = (E->SelSet.Num() <= 1 && Ag.IsValidIndex(E->Selected) && E->Soc.IsValidIndex(E->Selected) && E->Soc[E->Selected].bInit && !E->bFamTree) || E->Sites.IsValidIndex(E->SelSite) || E->Dogs.IsValidIndex(GPTSelDog) || E->InspectObj.bActive;
		const float InspRight = (GPTRosterOpen ? 269.f : 14.f) * s + 372.f * s;
		const float MinX8 = bInspVis ? (InspRight + 16.f * s) : 20.f * s;
		const float W = FMath::Min(1100.f * s, SW - MinX8 - 20.f * s), HH = FMath::Min(650.f * s, SafeModalBot - SafeModalTop), X = bInspVis ? MinX8 : (SW - W) * 0.5f, Y = SafeModalTop + FMath::Max(0.f, (SafeModalBot - SafeModalTop - HH) * 0.35f);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(440.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		PTUI::TextClip(*this, TEXT("Clan Bonds & Camp Dogs"), X + W * 0.5f, Y - 10.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 56.f * s, Y + 14.f * s, 40.f * s, 40.f * s, s, FString(), 399, TEXT("ui_close"));

		const float ColW = (W - 84.f * s) * 0.5f, C1 = X + 30.f * s, C2 = C1 + ColW + 24.f * s, YTop = Y + 48.f * s;
		const float kSc = ColW / (508.f * s);

		// ---- LEFT COLUMN: Clan Relationships & Bonds ----
		int32 Focus = E->Selected;
		if (!Ag.IsValidIndex(Focus) || !Ag[Focus].bAlive || Ag[Focus].Tribe != t || !E->Soc.IsValidIndex(Focus) || !E->Soc[Focus].bInit)
		{
			Focus = INDEX_NONE;
			for (int32 i = 0; i < Ag.Num() && i < E->Soc.Num(); ++i)
				if (Ag[i].bAlive && Ag[i].Tribe == t && !Ag[i].bCaptive && !E->FamChild(i) && E->Soc[i].bInit) { Focus = i; break; }
		}
		int32 Pairs = 0, Court = 0, Friends = 0, Disputes = 0;
		for (int32 i = 0; i < Ag.Num() && i < E->Soc.Num(); ++i)
		{
			if (!Ag[i].bAlive || Ag[i].Tribe != t || !E->Soc[i].bInit) continue;
			for (const FPTBond& B : E->Soc[i].Bonds)
			{
				if (B.Type == EPTBondType::Partner) ++Pairs;
				else if (B.Type == EPTBondType::Courting) ++Court;
				else if (B.Type == EPTBondType::Friend || B.Type == EPTBondType::CloseAlly) ++Friends;
				else if (B.Type == EPTBondType::Rival || B.Type == EPTBondType::BloodFeud) ++Disputes;
			}
		}
		PTUI::Text(*this, TEXT("CLAN RELATIONSHIPS"), C1, YTop, 0.58f * s, PTUI::Gold, 2);
		PTUI::TextClip(*this, FString::Printf(TEXT("Partners: %d   Courting: %d   Friends: %d   Disputes: %d"), FMath::Max(0, Pairs / 2), Court, Friends, Disputes), C1, YTop + 26.f * s, ColW, 0.44f * s, PTUI::Dim, 4);
		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), C1, YTop + 50.f * s, ColW, 1.5f * s);

		float y1 = YTop + 60.f * s;
		if (Focus != INDEX_NONE)
		{
			const FPTSoc& FS = E->Soc[Focus];
			const FString MateS = (Ag.IsValidIndex(Ag[Focus].Mate) && E->Soc.IsValidIndex(Ag[Focus].Mate)) ? E->Soc[Ag[Focus].Mate].Name : FString(TEXT("Unpartnered"));
			PTUI::TextClip(*this, FString::Printf(TEXT("%s (%s)  -  Partner: %s"), *FS.Name, PTJobName(FS.Job), *MateS), C1, y1, ColW, 0.52f * s, PTUI::Cream, 2);
			y1 += 26.f * s;
			if (FS.GriefDays > 0.f)
			{
				PTUI::Text(*this, FString::Printf(TEXT("Mourning %s (%.0fd remaining)"), *FS.GriefFor, FS.GriefDays), C1, y1, 0.46f * s, PTUI::Red, 4);
				y1 += 22.f * s;
			}
			const int32 MaxB = FMath::Min(FS.Bonds.Num(), 6);
			for (int32 k = 0; k < MaxB; ++k)
			{
				const FPTBond& B = FS.Bonds[k];
				const FString ONm = E->Soc.IsValidIndex(B.Other) && E->Soc[B.Other].bInit ? E->Soc[B.Other].Name : FString(TEXT("Clan member"));
				const bool bNeg = (B.Type == EPTBondType::Rival || B.Type == EPTBondType::BloodFeud || B.Affinity < 0.f);
				const FLinearColor BC = (B.Type == EPTBondType::Partner || B.Type == EPTBondType::Courting) ? PTUI::Gold : bNeg ? PTUI::Red : PTUI::Green;
				DrawRect(FLinearColor(0.08f, 0.06f, 0.05f, (k % 2 == 0) ? 0.55f : 0.35f), C1, y1, ColW, 48.f * s);
				PTUI::TextClip(*this, ONm, C1 + 10.f * s, y1 + 12.f * s, 148.f * s * kSc, 0.48f * s, PTUI::Cream, 0);
				PTUI::TextClip(*this, PTBondTypeName(B.Type), C1 + 165.f * s * kSc, y1 + 12.f * s, 120.f * s * kSc, 0.44f * s, BC, 2);
				PTUI::Meter(*this, C1 + 295.f * s * kSc, y1 + 15.f * s, 128.f * s * kSc, 16.f * s, FMath::Clamp((B.Affinity + 100.f) / 200.f, 0.f, 1.f), BC, bNeg ? nullptr : TEXT("T_UI_Bar_Fill_Green"));
				PTUI::Text(*this, FString::Printf(TEXT("%+d"), FMath::RoundToInt(B.Affinity)), C1 + 436.f * s * kSc, y1 + 12.f * s, 0.44f * s, BC, 4);
				y1 += 52.f * s;
			}
			if (MaxB == 0)
				PTUI::Text(*this, TEXT("Bonds grow organically as adults work and gather by the fire."), C1, y1 + 20.f * s, 0.48f * s, PTUI::Dim, 4);
		}
		const float AY = Y + HH - 96.f * s, HalfBtn = (ColW - 12.f * s) * 0.5f;
		const float ThirdBtn = (ColW - 16.f * s) / 3.f;
		PTUI::Button(*this, C1, AY, ThirdBtn, 40.f * s, s, TEXT("Mediate"), 940, nullptr, false, true, 0.44f);
		PTUI::Button(*this, C1 + ThirdBtn + 8.f * s, AY, ThirdBtn, 40.f * s, s, TEXT("Feast (15F)"), 941, nullptr, false, true, 0.44f);
		PTUI::Button(*this, C1 + (ThirdBtn + 8.f * s) * 2.f, AY, ThirdBtn, 40.f * s, s, TEXT("Hunt Herd"), 945, nullptr, false, true, 0.44f);

		// ---- RIGHT COLUMN: Domesticated Dogs & New Buildings ----
		int32 NHunt = 0, NWatch = 0, NHearth = 0; E->CountDogsByRole(t, NHunt, NWatch, NHearth);
		const int32 TotalD = NHunt + NWatch + NHearth, CapD = E->GetDogCap(t);
		PTUI::TextClip(*this, FString::Printf(TEXT("DOMESTICATED DOGS (%d / %d)"), TotalD, CapD), C2, YTop, FMath::Max(80.f * s, ColW - 156.f * s), 0.56f * s, PTUI::Gold, 2);
		PTUI::TextClip(*this, FString::Printf(TEXT("Hunting: %d   Watchdog: %d   Hearth: %d"), NHunt, NWatch, NHearth), C2, YTop + 26.f * s, ColW, 0.44f * s, PTUI::Dim, 4);
		PTUI::Button(*this, C2 + ColW - 148.f * s, YTop - 4.f * s, 148.f * s, 36.f * s, s, TEXT("Tame Dog (10F)"), 942, nullptr, false, TotalD < CapD, 0.43f);
		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), C2, YTop + 50.f * s, ColW, 1.5f * s);

		float y2 = YTop + 60.f * s;
		int32 ShownD = 0;
		for (int32 d = 0; d < E->Dogs.Num() && ShownD < 5; ++d)
		{
			const FPTDog& Dg = E->Dogs[d]; if (!Dg.bAlive || Dg.Tribe != t) continue;
			DrawRect(FLinearColor(0.08f, 0.06f, 0.05f, (ShownD % 2 == 0) ? 0.55f : 0.35f), C2, y2, ColW, 50.f * s);
			PTUI::TextClip(*this, PTDogName(d), C2 + 10.f * s, y2 + 13.f * s, 90.f * s * kSc, 0.48f * s, PTUI::Cream, 2);
			PTUI::Text(*this, FString::Printf(TEXT("Loy %d%%"), FMath::RoundToInt(Dg.Loyalty)), C2 + 105.f * s * kSc, y2 + 14.f * s, 0.42f * s, PTUI::Green, 4);
			PTUI::Button(*this, C2 + 205.f * s * kSc, y2 + 7.f * s, 195.f * s * kSc, 34.f * s, s, PTDogRoleName(Dg.Role), 50000 + d, nullptr, false, true, 0.42f);
			const TCHAR* RTag = Dg.Role == 1 ? TEXT("+12% Grd") : Dg.Role == 2 ? TEXT("+3 Mor") : TEXT("+4 Hunt");
			PTUI::TextClip(*this, RTag, C2 + ColW - 8.f * s, y2 + 14.f * s, 78.f * s, 0.41f * s, PTUI::Gold, 4, 2);
			y2 += 54.f * s; ++ShownD;
		}
		if (ShownD == 0)
			PTUI::TextClip(*this, TEXT("No camp dogs yet. Build a Wolf Kennel or click Tame Dog."), C2, y2 + 18.f * s, ColW, 0.46f * s, PTUI::Dim, 4);

		// Camp Buildings Overview Box at bottom of right column
		const float BY0 = Y + HH - 178.f * s;
		DrawRect(FLinearColor(0.89f, 0.84f, 0.71f, 0.3f), C2, BY0, ColW, 1.5f * s);
		PTUI::Text(*this, TEXT("SPECIALIZED CAMP BUILDINGS"), C2, BY0 + 8.f * s, 0.48f * s, PTUI::Gold, 2);
		PTUI::TextClip(*this, FString::Printf(TEXT("Wolf Kennels: %d (+3 dog cap)   Stockades: %d (+25%% grd)"), E->CountBuildings(t, PTB_WolfKennel), E->CountBuildings(t, PTB_CaptiveStockade)), C2, BY0 + 34.f * s, ColW, 0.41f * s, PTUI::Cream, 4);
		PTUI::TextClip(*this, FString::Printf(TEXT("Root Cellars: %d (-70%% spoil)   Tanneries: %d (+tools/hides)"), E->CountBuildings(t, PTB_RootCellar), E->CountBuildings(t, PTB_Tannery)), C2, BY0 + 56.f * s, ColW, 0.41f * s, PTUI::Cream, 4);
		PTUI::TextClip(*this, FString::Printf(TEXT("Megaliths: %d  Watchtowers: %d  Fishing Camps: %d (+6F)"), E->CountBuildings(t, PTB_Megalith), E->CountBuildings(t, PTB_Watchtower), E->CountBuildings(t, PTB_FishingCamp)), C2, BY0 + 78.f * s, ColW, 0.40f * s, PTUI::Cream, 4);

		if (!GPTClanMsg.IsEmpty())
			PTUI::TextClip(*this, GPTClanMsg, X + W * 0.5f, Y + HH - 36.f * s, W - 80.f * s, 0.48f * s, PTUI::Gold, 4, 1);
	}
	if (E->UIPanel == 6) // 16 Dec: the trade screen - other tribes, how they feel about us, trade, gifts, alliance, feud
	{
		static const int32 TK[9] = { 3, 0, 1, 2, 4, 6, 7, 8, 9 }; static const TCHAR* TKN[9] = { TEXT("Food"), TEXT("Wood"), TEXT("Stone"), TEXT("Flint"), TEXT("Hides"), TEXT("Bone"), TEXT("Fat"), TEXT("Feathers"), TEXT("Teeth & claws") };
		static const TCHAR* TrN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
		UPTSettlementResourceSubsystem* RS = E->GetRes();
		const bool bHasCaravan = E->ActiveCaravan.bActive;
		const bool bHasStar = E->bMeteorActive || (E->TSoc.IsValidIndex(t) && (E->TSoc[t].StarMetalOre > 0 || E->TSoc[t].StarMetalWeapons > 0));
		const float W = FMath::Min(1040.f * s, SW - 60.f * s), X = (SW - W) * 0.5f; const int32 NT = FMath::Min(E->GetTribes().Num(), 4);
		const float RH = 88.f * s;
		const float CaravanH = bHasCaravan ? (E->ActiveCaravan.bSlaver ? 138.f * s : 148.f * s) : 0.f;
		const float StarH = bHasStar ? 62.f * s : 0.f;
		const float WarH = 60.f * s;
		float HH = 104.f * s + (NT - 1) * RH + (E->GetTribes().IsValidIndex(GPTDipSel) ? 200.f * s : 0.f) + WarH + CaravanH + StarH + 54.f * s;
		HH = FMath::Min(HH, SafeModalBot - SafeModalTop);
		const float Y = FMath::Clamp(SafeModalTop, SafeModalTop, FMath::Max(SafeModalTop, SafeModalBot - HH));
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(420.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header")); PTUI::TextClip(*this, TEXT("Tribes - trade and diplomacy"), X + W * 0.5f, Y - 10.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 56.f * s, Y + 14.f * s, 40.f * s, 40.f * s, s, FString(), 399, TEXT("ui_close"));
		float y = Y + 56.f * s;
		for (int32 b = 0; b < NT; ++b)
		{
			if (b == t) continue; if (y + RH > Y + HH - 48.f * s) break; const FPTTribeState& TB = E->GetTribes()[b]; const float Rel = TB.Relation[t];
			const bool bAlly = E->Allies.Contains((int64)FMath::Min(t, b) * 16 + FMath::Max(t, b));
			const FString Mood = bAlly ? TEXT("Allies") : Rel > 40.f ? TEXT("Friendly") : Rel > 10.f ? TEXT("At ease") : Rel > -15.f ? TEXT("Wary") : Rel > -50.f ? TEXT("Hostile") : TEXT("Blood feud");
			const FLinearColor MC = bAlly || Rel > 10.f ? FLinearColor(0.6f, 0.9f, 0.5f) : Rel > -15.f ? PTUI::Gold : FLinearColor(1.f, 0.45f, 0.35f);
			if (GPTDipSel == b) DrawRect(FLinearColor(0.35f, 0.25f, 0.1f, 0.5f), X + 14.f * s, y - 4.f * s, W - 28.f * s, RH - 6.f * s);
			PTUI::TextClip(*this, FString::Printf(TEXT("%s"), TrN[FMath::Clamp((int32)TB.Tribe, 0, 3)]), X + 28.f * s, y, 210.f * s, 0.68f * s, PTUI::Cream, 2);
			PTUI::TextClip(*this, PTReligionName((int32)TB.Tribe, E->Religion[FMath::Clamp(b, 0, 3)]), X + 28.f * s, y + 24.f * s, 210.f * s, 0.5f * s, PTUI::Dim, 4);
			const float DipMeterX = X + FMath::Min(250.f * s, W * 0.24f);
			PTUI::Meter(*this, DipMeterX, y + 8.f * s, FMath::Min(150.f * s, W * 0.14f), 18.f * s, (Rel + 100.f) / 200.f, PTUI::Gold, bAlly || Rel > 10.f ? TEXT("T_UI_Bar_Fill_Green") : Rel > -15.f ? TEXT("T_UI_Bar_Fill_Ochre") : nullptr);
			const int32 HeldFrom = E->CountCaptivesFrom(t, b);
			const uint8 BPath = E->TSoc.IsValidIndex(b) ? E->TSoc[b].SpiritPath : 0;
			const float BX = X + W - 7.f * 80.f * s - 18.f * s, BW = 74.f * s;
			const FString PathS = FString::Printf(TEXT("Path: %s"), PTSpiritPathName(BPath));
			const FString CapS = FString::Printf(TEXT("Captives held: %d"), HeldFrom);
			const float PathX = X + 28.f * s;
			const float CapX = PathX + PTUI::Size(*this, PathS, 0.44f * s, 4).X + 20.f * s;
			PTUI::Text(*this, PathS, PathX, y + 46.f * s, 0.44f * s, HeldFrom > 0 ? PTUI::Gold : PTUI::Dim, 4);
			PTUI::Text(*this, CapS, CapX, y + 46.f * s, 0.44f * s, HeldFrom > 0 ? PTUI::Gold : PTUI::Dim, 4);
			PTUI::TextClip(*this, FString::Printf(TEXT("%s (%+d)"), *Mood, (int32)Rel), X + 28.f * s, y + 66.f * s, 210.f * s, 0.48f * s, MC, 4);
			static const TCHAR* BN[7] = { TEXT("Trade"), TEXT("Gift"), TEXT("Ally"), TEXT("Peace"), TEXT("Tribute"), TEXT("Ransom"), TEXT("Feud") };
			static const int32 BK[7] = { 0, 1, 2, 4, 5, 6, 3 };
			for (int32 k = 0; k < 7; ++k) { const float bx = BX + k * (BW + 6.f * s); PTUI::Button(*this, bx, y + 6.f * s, BW, 38.f * s, s, BN[k], 800 + b * 10 + BK[k], nullptr, BK[k] == 0 && GPTDipSel == b, (BK[k] != 6 || HeldFrom > 0), 0.42f); }
			y += RH;
		}
		if (E->GetTribes().IsValidIndex(GPTDipSel) && GPTDipSel != t)
		{
			const ETribe Tb = E->GetTribes()[GPTDipSel].Tribe; GPTDipOf = (GPTDipOf + 9) % 9; GPTDipAs = (GPTDipAs + 9) % 9;
			PTUI::Text(*this, FString::Printf(TEXT("Trade with the %s"), TrN[FMath::Clamp((int32)Tb, 0, 3)]), X + 28.f * s, y, 0.62f * s, PTUI::Gold, 2); y += 40.f * s;
			auto Row = [&](const TCHAR* L, int32 Kd, int32 N, int32 Have, int32 IdB, const TCHAR* Who) {
				PTUI::Text(*this, L, X + 28.f * s, y + 8.f * s, 0.56f * s, PTUI::Cream, 4);
				PTUI::Button(*this, X + 150.f * s, y, 40.f * s, 38.f * s, s, TEXT("<"), IdB, nullptr, false, true, 0.5f); PTUI::Text(*this, TKN[Kd], X + 290.f * s, y + 8.f * s, 0.56f * s, PTUI::Cream, 4, 1); PTUI::Button(*this, X + 390.f * s, y, 40.f * s, 38.f * s, s, TEXT(">"), IdB + 1, nullptr, false, true, 0.5f);
				PTUI::Button(*this, X + 460.f * s, y, 40.f * s, 38.f * s, s, TEXT("-"), IdB + 2, nullptr, false, true, 0.5f); PTUI::Text(*this, FString::Printf(TEXT("%d"), N), X + 545.f * s, y + 8.f * s, 0.6f * s, PTUI::Gold, 2, 1); PTUI::Button(*this, X + 590.f * s, y, 40.f * s, 38.f * s, s, TEXT("+"), IdB + 3, nullptr, false, true, 0.5f);
				PTUI::Text(*this, FString::Printf(TEXT("(%s have %d)"), Who, Have), X + 650.f * s, y + 10.f * s, 0.48f * s, PTUI::Dim, 4); y += 46.f * s; };
			Row(TEXT("We give"), GPTDipOf, GPTDipOfN, RS ? RS->GetAmount(Tr, (EResourceType)TK[GPTDipOf]) : 0, 850, TEXT("we"));
			Row(TEXT("We ask"), GPTDipAs, GPTDipAsN, RS ? RS->GetAmount(Tb, (EResourceType)TK[GPTDipAs]) : 0, 854, TEXT("they"));
			PTUI::Button(*this, X + (W - 190.f * s) * 0.5f, y + 4.f * s, 190.f * s, 50.f * s, s, TEXT("Propose"), 860, nullptr, false, true, 0.6f);
			y += 62.f * s;
		}
		{
			DrawRect(FLinearColor(0.20f, 0.11f, 0.08f, 0.72f), X + 18.f * s, y, W - 36.f * s, WarH - 8.f * s);
			const int32 PalN = E->CountBuildings(t, PTB_Palisade);
			const int32 PalPct = FMath::RoundToInt(E->PalisadeDefenseBonus(t) * 100.f);
			PTUI::TextClip(*this, FString::Printf(TEXT("Warfare & Duels (Adults Only)  |  Palisades: %d (+%d%% Def)"), PalN, PalPct), X + 30.f * s, y + 14.f * s, W - 430.f * s, 0.48f * s, PTUI::Cream, 2);
			PTUI::Button(*this, X + W - 394.f * s, y + 7.f * s, 180.f * s, 38.f * s, s, TEXT("Chieftain Duel"), 960, nullptr, false, true, 0.45f);
			PTUI::Button(*this, X + W - 204.f * s, y + 7.f * s, 174.f * s, 38.f * s, s, TEXT("Warband Raid"), 961, nullptr, false, true, 0.45f);
			y += WarH;
		}
		if (bHasCaravan)
		{
			const FPTCaravan& Cv = E->ActiveCaravan;
			DrawRect(FLinearColor(Cv.bSlaver ? 0.24f : 0.16f, Cv.bSlaver ? 0.08f : 0.14f, 0.07f, 0.68f), X + 18.f * s, y, W - 36.f * s, CaravanH - 8.f * s);
			const FString CvTitle = Cv.bSlaver
				? FString::Printf(TEXT("%s  (ADULTS ONLY  |  %.1f days left)"), *Cv.Name, Cv.DaysLeft)
				: FString::Printf(TEXT("%s  (Visiting near camp  |  %.1f days left)"), *Cv.Name, Cv.DaysLeft);
			PTUI::TextClip(*this, CvTitle, X + 30.f * s, y + 10.f * s, W - 60.f * s, 0.58f * s, Cv.bSlaver ? FLinearColor(1.f, 0.58f, 0.42f) : PTUI::Gold, 2);
			if (!Cv.bSlaver)
			{
				const float BW = FMath::Min(312.f * s, (W - 60.f * s - 32.f * s) / 3.f), BH2 = 38.f * s, BX0 = X + 30.f * s, Gap = 16.f * s;
				const int32 OreN = E->TSoc.IsValidIndex(t) ? E->TSoc[t].StarMetalOre : 0;
				PTUI::Button(*this, BX0, y + 44.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Tools +3 (20 Food) [%d]"), Cv.StockTools), 970, nullptr, false, Cv.StockTools > 0, 0.44f);
				PTUI::Button(*this, BX0 + (BW + Gap), y + 44.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Herbs +6 (15 Food) [%d]"), Cv.StockHerbs), 971, nullptr, false, Cv.StockHerbs > 0, 0.44f);
				PTUI::Button(*this, BX0 + 2.f * (BW + Gap), y + 44.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Hides +10 (18 Wood) [%d]"), Cv.StockHides), 972, nullptr, false, Cv.StockHides > 0, 0.44f);
				PTUI::Button(*this, BX0, y + 90.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Smoked Food +25 (10 Hides)")), 973, nullptr, false, Cv.StockSmokedFood > 0, 0.44f);
				PTUI::Button(*this, BX0 + (BW + Gap), y + 90.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Exotic Goods (25F, 8H) [%d]"), Cv.StockExotic), 974, nullptr, false, Cv.StockExotic > 0, 0.44f);
				PTUI::Button(*this, BX0 + 2.f * (BW + Gap), y + 90.f * s, BW, BH2, s, FString::Printf(TEXT("Sell Star-Metal Ore (+80F,+25H) [%d]"), OreN), 975, nullptr, false, OreN > 0, 0.42f);
			}
			else
			{
				const float BW = FMath::Min(468.f * s, (W - 80.f * s) * 0.5f), BH2 = 42.f * s, BX0 = X + 30.f * s;
				const int32 AdultCaps = E->TSoc.IsValidIndex(t) ? E->TSoc[t].CaptiveCount : 0;
				PTUI::Button(*this, BX0, y + 44.f * s, BW, BH2, s, FString::Printf(TEXT("Buy Adult Thrall (30 Food, 10 Hides)  [Avail: %d]"), Cv.ThrallsForSale), 950, nullptr, false, Cv.ThrallsForSale > 0, 0.46f);
				PTUI::Button(*this, BX0 + BW + 20.f * s, y + 44.f * s, BW, BH2, s, FString::Printf(TEXT("Sell Adult Captive (+55F, +18H, +4T)  [Held: %d]"), AdultCaps), 951, nullptr, false, AdultCaps > 0, 0.46f);
				if (E->Religion[FMath::Clamp(t, 0, 3)] == 0)
					PTUI::Text(*this, TEXT("Good-faith notice: trading with slavers lowers Faith & Morale (-8 Faith, -6 Morale). Adults only."), X + 30.f * s, y + 96.f * s, 0.44f * s, FLinearColor(1.f, 0.62f, 0.45f), 4);
				else
					PTUI::Text(*this, TEXT("Strictly adult captives & workers only (children are never bought, sold, or enslaved)."), X + 30.f * s, y + 96.f * s, 0.44f * s, PTUI::Dim, 4);
			}
			y += CaravanH;
		}
		if (bHasStar && E->TSoc.IsValidIndex(t))
		{
			const FPTTribeSoc& TS6 = E->TSoc[t];
			DrawRect(FLinearColor(0.09f, 0.14f, 0.22f, 0.68f), X + 18.f * s, y, W - 36.f * s, StarH - 8.f * s);
			PTUI::Text(*this, FString::Printf(TEXT("Star-Metal Forge:  Ore %d  |  Weapons %d  |  Tool Tier: %s%s"), TS6.StarMetalOre, TS6.StarMetalWeapons, PTToolTierName(TS6.TribeToolTier), TS6.StarMetalWeapons > 0 ? TEXT(" (+35% Combat/Hunt)") : TEXT("")), X + 30.f * s, y + 14.f * s, 0.46f * s, FLinearColor(0.55f, 0.88f, 1.f), 2);
			PTUI::Button(*this, X + W - 376.f * s, y + 8.f * s, 166.f * s, 36.f * s, s, FString::Printf(TEXT("Harvest Ore (%d)"), E->MeteorOreRemaining), 955, nullptr, false, E->bMeteorActive && E->MeteorOreRemaining > 0, 0.42f);
			PTUI::Button(*this, X + W - 198.f * s, y + 8.f * s, 168.f * s, 36.f * s, s, TEXT("Forge Weapon (2 Ore)"), 956, nullptr, false, TS6.StarMetalOre >= 2, 0.42f);
			y += StarH;
		}
		if (!GPTDipMsg.IsEmpty()) PTUI::TextClip(*this, GPTDipMsg, X + W * 0.5f, Y + HH - 40.f * s, W - 80.f * s, 0.52f * s, PTUI::Gold, 4, 1);
	}	// ---- S31 bottom (art pack v1): build bar with 8 categories, building tiles with costs, Demolish / Assign Jobs / Research
	{
		const TArray<FPTBuildDef>& B = PTBuildDefs(); E->BuildRows.SetNum(B.Num()); for (FBox2D& R0 : E->BuildRows) R0 = FBox2D();
		static const TCHAR* CatN[8] = { TEXT("Housing"), TEXT("Food"), TEXT("Storage"), TEXT("Crafting"), TEXT("Defence"), TEXT("Religion"), TEXT("Culture"), TEXT("Decor") };
		static const TCHAR* CatI[8] = { TEXT("cat_housing"), TEXT("cat_food"), TEXT("cat_storage"), TEXT("cat_crafting"), TEXT("cat_defence"), TEXT("cat_religion"), TEXT("cat_culture"), TEXT("cat_decoration") };
		auto TabOf = [](int32 k) { if (k >= PTB_Store0 && k <= PTB_StoreLast) return 2; switch (k) { case PTB_Hut: case PTB_GrassHut: case PTB_Healer: return 0; case PTB_FirePit: case PTB_DryRack: case PTB_FishingCamp: case PTB_GrainPlot: case PTB_LivestockPen: return 1; case PTB_RootCellar: return 2; case PTB_HideFrame: case PTB_Workshop: case PTB_Tannery: case PTB_PotteryKiln: return 3; case PTB_Kennel: case PTB_Palisade: case PTB_Gate: case PTB_CaptiveStockade: case PTB_Watchtower: return 4; case PTB_StoryCircle: case PTB_ArtRock: case PTB_WolfKennel: return 6; default: return 5; } };
		auto IconOf = [](int32 k) { switch (k) { case PTB_Hut: return TEXT("T_Icon_Hut"); case PTB_GrassHut: return TEXT("T_Icon_GrassHut"); case PTB_Healer: return TEXT("T_Icon_Healer"); case PTB_FirePit: return TEXT("T_Icon_Fire"); case PTB_DryRack: return TEXT("T_Icon_Rack"); case PTB_HideFrame: case PTB_Tannery: return TEXT("T_Icon_Frame"); case PTB_Shrine: case PTB_RitualGround: case PTB_Burial: case PTB_Megalith: case PTB_RockArt: return TEXT("T_Icon_Shrine"); case PTB_Kennel: case PTB_WolfKennel: return TEXT("T_Icon_Kennel"); case PTB_Store0: case PTB_Store0 + 4: case PTB_RootCellar: case PTB_FishingCamp: case PTB_LivestockPen: return TEXT("T_Icon_Food"); case PTB_Store0 + 1: case PTB_Palisade: case PTB_Gate: case PTB_CaptiveStockade: case PTB_Watchtower: return TEXT("T_Icon_Wood"); case PTB_Store0 + 2: case PTB_ArtRock: return TEXT("T_Icon_Stone"); case PTB_Store0 + 3: return TEXT("T_Icon_Hides"); case PTB_Store0 + 5: return TEXT("T_Icon_Bone"); case PTB_Store0 + 6: case PTB_GrainPlot: return TEXT("T_Icon_Grass"); case PTB_Store0 + 7: case PTB_Workshop: return TEXT("T_Icon_Flint"); default: return TEXT("T_Icon_Fire"); } };
		int32 CatCount[8] = {}; for (int32 k = 0; k < B.Num(); ++k) CatCount[TabOf(k)]++;
		const float BH = 160.f * GPTUIK, Y0 = SH - BH; PTUI::Panel(*this, 0.f, Y0, SW, BH, 0.f, TEXT("T_UI_Strip_BuildBar")); PTUI::Hit(0.f, Y0 + 14.f * s, SW, BH, 0);
		// Milestone X: Clean two-lane bottom dock — active category tab aligned on the Quick Bar baseline (zero overlap with Roster/Inspector or Supplies Pill)
		const float QuickH = 34.f * s, QuickY = Y0 - QuickH - 6.f * s;
		const FString TabL = FString(CatN[GPTBuildTab]).ToUpper(); const float TabW = PTUI::Size(*this, TabL, 0.54f * s, 2).X + 44.f * s;
		PTUI::Panel(*this, 16.f * s, QuickY + 2.f * s, TabW, 32.f * s, 0.f, TEXT("T_UI_Btn_Tab_Pressed"));
		PTUI::Text(*this, TabL, 16.f * s + TabW * 0.5f, QuickY + 8.f * s, 0.54f * s, PTUI::Gold, 2, 1);
		// categories
		float x = 18.f * s; const float cy = Y0 + 26.f * s;
		for (int32 c = 0; c < 8; ++c)
		{
			const bool bAny = CatCount[c] > 0, bSel = GPTBuildTab == c, bH = bAny && PTUI::Hot(x, cy, 60.f * s, 74.f * s);
			PTUI::Panel(*this, x + 6.f * s, cy, 48.f * s, 48.f * s, 0.f, bSel ? TEXT("T_UI_Btn_IconSq_Pressed") : !bAny ? TEXT("T_UI_Btn_IconSq_Disabled") : bH ? TEXT("T_UI_Btn_IconSq_Hover") : TEXT("T_UI_Btn_IconSq_Normal"));
			PTUI::Icon(*this, CatI[c], x + 12.f * s, cy + 6.f * s, 36.f * s, bAny ? FLinearColor::White : FLinearColor(0.45f, 0.45f, 0.45f));
			PTUI::TextClip(*this, CatN[c], x + 30.f * s, cy + 52.f * s, 58.f * s, 0.46f * s, bSel ? PTUI::Gold : bAny ? PTUI::Cream : PTUI::Off, 4, 1);
			if (bAny) PTUI::Hit(x, cy, 60.f * s, 74.f * s, 110 + c);
			if (PTUI::Hot(x, cy, 60.f * s, 74.f * s)) GPTTip = bAny ? FString::Printf(TEXT("%s\n%d building type(s)"), CatN[c], CatCount[c]) : FString::Printf(TEXT("%s\nNothing to build here yet"), CatN[c]);
			x += 62.f * s;
		}
		x += 10.f * s; PTUI::Panel(*this, x, Y0 + 22.f * s, 8.f * s, BH - 36.f * s, 0.f, TEXT("T_UI_Divider_V")); x += 22.f * s;
		const float TileW = FMath::Clamp((SW - 2.f * 196.f * s - 64.f * s - x) / FMath::Max(1, CatCount[GPTBuildTab]) - 6.f * s, 72.f * s, 150.f * s); // shrink tiles so a full category never runs into Demolish / Assign / Research
		for (int32 k = 0; k < B.Num(); ++k)
		{
			if (TabOf(k) != GPTBuildTab) continue; const FPTBuildDef& b = B[k];
			const bool bEra = b.Era <= TS.Era && (k != PTB_Kennel || E->HasTech(t, TEXT("Wolf taming"))) && (k != PTB_DarkAltar || (t >= 0 && t < 4 && E->Religion[t] == 2));
			const bool bOk = bEra && E->CanAfford(t, k); const bool bSel = E->PlaceType == k; const float TW = TileW; const bool bHot = PTUI::Hot(x, cy - 4.f * s, TW, 84.f * s);
			const float Sz = 46.f * s, ix = x + (TW - Sz) * 0.5f;
			PTUI::Panel(*this, ix, cy - 4.f * s, Sz, Sz, 0.f, bSel ? TEXT("T_UI_Btn_IconSq_Pressed") : !bEra ? TEXT("T_UI_Btn_IconSq_Disabled") : bHot ? TEXT("T_UI_Btn_IconSq_Hover") : TEXT("T_UI_Slot_Icon"));
			if (UTexture* BI = PTBldIcon(E, k)) DrawTexture(BI, ix + 4.f * s, cy, Sz - 8.f * s, Sz - 8.f * s, 0, 0, 1, 1, bEra ? FLinearColor::White : FLinearColor(0.4f, 0.4f, 0.4f)); else PTUI::Icon(*this, IconOf(k), ix + 7.f * s, cy + 3.f * s, Sz - 14.f * s, bEra ? FLinearColor::White : FLinearColor(0.45f, 0.45f, 0.45f));
			if (!bEra) PTUI::Icon(*this, TEXT("ui_lock"), ix + Sz - 20.f * s, cy + Sz - 24.f * s, 22.f * s);
			FString Nm(b.Name); Nm.ReplaceInline(TEXT("Spirit totem / shrine"), TEXT("Shrine"));
			FString Cost; auto C1 = [&](int32 V, const TCHAR* N) { if (V > 0) Cost += FString::Printf(TEXT("%s%d %s"), Cost.IsEmpty() ? TEXT("") : TEXT(" - "), V, N); };
			C1(b.Poles, TEXT("poles")); C1(b.Hides, TEXT("hides")); C1(b.Grass, TEXT("grass")); C1(b.Wood, TEXT("wood")); C1(b.Stone, TEXT("stone"));
			PTUI::TextClip(*this, Nm, x + TW * 0.5f, cy + Sz - 3.f * s, TW - 4.f * s, 0.5f * s, bEra ? (bOk ? PTUI::Cream : FLinearColor(1.f, 0.75f, 0.5f)) : PTUI::Off, 0, 1);
			{ FString C1s = Cost.IsEmpty() ? FString(TEXT("free")) : Cost, C2s; if (PTUI::Size(*this, C1s, 0.42f * s, 4).X > TW) { int32 Cut = C1s.Len() / 2; int32 Sp = C1s.Find(TEXT(" - "), ESearchCase::CaseSensitive, ESearchDir::FromStart, Cut - 6); if (Sp > 0) { C2s = C1s.Mid(Sp + 3); C1s = C1s.Left(Sp); } }
			  const FLinearColor CC = bOk ? PTUI::Dim : FLinearColor(0.85f, 0.55f, 0.4f); PTUI::TextClip(*this, C1s, x + TW * 0.5f, cy + Sz + 13.f * s, TW - 4.f * s, 0.42f * s, CC, 4, 1); PTUI::TextClip(*this, C2s, x + TW * 0.5f, cy + Sz + 26.f * s, TW - 4.f * s, 0.42f * s, CC, 4, 1); }
			if (bEra) { E->BuildRows[k] = FBox2D(FVector2D(x, cy - 4.f * s), FVector2D(x + TW, cy + 80.f * s)); PTUI::Hit(x, cy - 4.f * s, TW, 84.f * s, 700 + k); } // the bar background (id 0) swallowed clicks on the buttons
			if (bHot) GPTTip = FString::Printf(TEXT("%s\nCost: %s\n%s"), *Nm, Cost.IsEmpty() ? TEXT("free") : *Cost, !bEra ? (k == PTB_Kennel ? TEXT("Needs the Wolf taming discovery") : k == PTB_DarkAltar ? TEXT("Only a tribe of a dark faith raises an altar of blood") : k == PTB_DarkAltar ? TEXT("Only a tribe of a dark faith raises an altar of blood") : *FString::Printf(TEXT("Unlocks in era %d"), b.Era)) : bOk ? TEXT("Click, then click the ground to place") : TEXT("Not enough materials yet: builders will wait for them"));
			x += TW + 6.f * s;
		}
		// actions (right)
		const float AW = 196.f * s, AX = SW - 2.f * AW - 34.f * s;
		PTUI::Panel(*this, AX - 20.f * s, Y0 + 22.f * s, 8.f * s, BH - 36.f * s, 0.f, TEXT("T_UI_Divider_V"));
		PTUI::Button(*this, AX, cy - 2.f * s, AW, 42.f * s, s, TEXT("Demolish"), 210, TEXT("act_demolish"), GPTDemolish, true, 0.55f);
		if (PTUI::Hot(AX, cy - 2.f * s, AW, 42.f * s)) GPTTip = TEXT("Demolish\nPull down a building or cancel a site. Half the delivered materials come back.");
		PTUI::Button(*this, AX + AW + 10.f * s, cy - 2.f * s, AW, 42.f * s, s, TEXT("Assign Jobs"), 213, TEXT("act_assign"), GPTJobsOpen, true, 0.55f);
		PTUI::Button(*this, AX, cy + 46.f * s, AW, 42.f * s, s, TEXT("Research"), 211, TEXT("act_research"), E->UIPanel == 1, true, 0.55f);
		// Milestone X: Upper lane of bottom dock — dynamically sized Quick Buttons (zero text overflow) + Supplies Pill cleanly left of Minimap
		const float MiniLeft = SW - 340.f * GPTUIK - 70.f * s;
		const float QGap = 6.f * s;
		const FString CapLabel = TS.CaptiveCount > 0 ? FString::Printf(TEXT("Captives (%d)"), TS.CaptiveCount) : FString(TEXT("Captives"));
		const FString MigLabel = E->bMigratePickMode ? TEXT("Pick Site...") : TEXT("Migrate");
		const float TribesW = 108.f * s, FaithW = 104.f * s, CapW = (TS.CaptiveCount > 0 ? 136.f : 118.f) * s, ClanW = 138.f * s, MigW = 114.f * s;
		const float TribesX = FMath::Min(AX - TribesW - 12.f * s, MiniLeft - TribesW - 10.f * s);
		const float FaithX = TribesX - FaithW - QGap;
		const float CapX = FaithX - CapW - QGap;
		const float ClanX = CapX - ClanW - QGap;
		const float MigX = ClanX - MigW - QGap;
		PTUI::Button(*this, TribesX, QuickY, TribesW, QuickH, s, TEXT("Tribes"), 217, TEXT("act_trade"), E->UIPanel == 6, true, 0.48f); if (PTUI::Hot(TribesX, QuickY, TribesW, QuickH)) GPTTip = TEXT("Tribes\nTrade, gifts, alliances, peace, tribute and captive ransom.");
		PTUI::Button(*this, FaithX, QuickY, FaithW, QuickH, s, TEXT("Faith"), 212, TEXT("need_faith"), E->UIPanel == 4, true, 0.48f); if (PTUI::Hot(FaithX, QuickY, FaithW, QuickH)) GPTTip = TEXT("Faith\nSpirit Path, Doctrines, Rituals, Omens and Heresy (G).");
		PTUI::Button(*this, CapX, QuickY, CapW, QuickH, s, *CapLabel, 218, TEXT("pop_group"), E->UIPanel == 7, true, 0.45f); if (PTUI::Hot(CapX, QuickY, CapW, QuickH)) GPTTip = TEXT("Captives & Thralls\nManage adult captives, policies, labor, guards, integration and ransom.");
		PTUI::Button(*this, ClanX, QuickY, ClanW, QuickH, s, TEXT("Clan & Dogs"), 219, TEXT("pop_group"), E->UIPanel == 8, true, 0.45f); if (PTUI::Hot(ClanX, QuickY, ClanW, QuickH)) GPTTip = TEXT("Clan Bonds & Camp Dogs\nView relationships, mediate disputes, hold feasts and manage camp dogs.");
		PTUI::Button(*this, MigX, QuickY, MigW, QuickH, s, *MigLabel, 224, TEXT("act_move"), E->bMigratePickMode, true, 0.46f); if (PTUI::Hot(MigX, QuickY, MigW, QuickH)) GPTTip = TEXT("Pack Camp & Migrate\nPack camp supplies and move the whole tribe to a new riverbank or valley site (Esc/Right-click cancels).");
		// Compact crafted/camp supplies strip (Smoked Food, Tools, Clothing, Herbs, Dogs, Huts, Sites) neatly left of Migrate button
		{
			const int32 ActiveSites = E->Sites.FilterByPredicate([t](const FPTSite& X) { return X.Tribe == t && !X.bDone; }).Num();
			struct FSup { const TCHAR* Ic; int32 Val; const TCHAR* Tip; };
			const int32 SmokedFood = FMath::RoundToInt(E->TotalPreservedFood(t));
			const FSup Sups[] = {
				{ TEXT("res_food"), SmokedFood, TEXT("Smoked & Dried Food\nPreserved food that resists spoilage and lasts through winter.") },
				{ TEXT("res_tools"), (int32)TS.Tools, TEXT("Tools\nKnapped flint & bone tools used for hunting, chopping and crafting.") },
				{ TEXT("res_fur"), (int32)TS.Clothing, TEXT("Clothing\nSewn hide & fur garments that protect against winter cold.") },
				{ TEXT("need_health"), (int32)TS.Herbs, TEXT("Herbs\nMedicinal plants used by healers to tend wounds and sickness.") },
				{ TEXT("pop_group"), TS.Dogs, TEXT("Camp Dogs\nTamed wolves guarding camp and helping hunters.") },
				{ TEXT("cat_housing"), TS.Huts, TEXT("Huts\nFinished dwellings sheltering your tribe.") },
				{ TEXT("act_build"), ActiveSites, TEXT("Build Sites\nStructures currently under construction.") }
			};
			const float StepW = 58.f * s, PillW = 7 * StepW + 16.f * s, PillH = QuickH;
			const float TabRight = 16.f * s + TabW + 12.f * s;
			const float PillX = FMath::Max(TabRight, (MigX - PillW) - 10.f * s);
			if (PillX + PillW <= MigX - 6.f * s)
			{
				PTUI::Panel(*this, PillX, QuickY, PillW, PillH, 0.f, TEXT("T_UI_Pill"));
				PTUI::Hit(PillX, QuickY, PillW, PillH, 0);
				float sx = PillX + 10.f * s;
				for (int32 q = 0; q < 7; ++q)
				{
					PTUI::Icon(*this, Sups[q].Ic, sx, QuickY + 6.f * s, 21.f * s);
					PTUI::TextClip(*this, FString::FromInt(Sups[q].Val), sx + 24.f * s, QuickY + 6.f * s, StepW - 28.f * s, 0.52f * s, q == 0 ? PTUI::Green : PTUI::Cream, 0);
					if (PTUI::Hot(sx - 2.f * s, QuickY + 2.f * s, StepW - 2.f * s, PillH - 4.f * s)) GPTTip = Sups[q].Tip;
					sx += StepW;
				}
			}
		}
		PTUI::Button(*this, AX + AW + 10.f * s, cy + 46.f * s, AW, 42.f * s, s, TEXT("Chronicle"), 200, TEXT("time_calendar"), E->UIPanel == 3 || GPTChronOpen, true, 0.55f);
		// Milestone X: Single clean Top-Center Status Banner Lane (below Work-Group Bar, zero collision with Top Bar or Bottom Dock)
		if (!bAnyModalOpen)
		{
			const float BannerY = TopBarBottom + 68.f * s, BannerH = 40.f * s;
			if (GPTDemolish)
			{
				const FString Ds = TEXT("DEMOLISH MODE  -  Click a red-marked building to tear down  |  Right-click or Esc to cancel");
				const float w = FMath::Min(SW - 120.f * s, PTUI::Size(*this, Ds, 0.56f * s, 2).X + 44.f * s), bx = (SW - w) * 0.5f;
				PTUI::Panel(*this, bx, BannerY, w, BannerH, 0.f, TEXT("T_UI_Panel_TooltipDark"));
				DrawLine(bx + 3.f * s, BannerY + 1.5f * s, bx + w - 3.f * s, BannerY + 1.5f * s, PTUI::Red, 2.f);
				PTUI::TextClip(*this, Ds, SW * 0.5f, BannerY + 10.f * s, w - 28.f * s, 0.56f * s, PTUI::Red, 2, 1);
			}
			else if (E->bMigratePickMode)
			{
				const FString Ms = TEXT("CAMP MIGRATION  -  Left-click a dry valley or riverbank site  |  Right-click or Esc to cancel");
				const float w = FMath::Min(SW - 120.f * s, PTUI::Size(*this, Ms, 0.56f * s, 2).X + 44.f * s), bx = (SW - w) * 0.5f;
				PTUI::Panel(*this, bx, BannerY, w, BannerH, 0.f, TEXT("T_UI_Panel_TooltipDark"));
				DrawLine(bx + 3.f * s, BannerY + 1.5f * s, bx + w - 3.f * s, BannerY + 1.5f * s, PTUI::Gold, 2.f);
				PTUI::TextClip(*this, Ms, SW * 0.5f, BannerY + 10.f * s, w - 28.f * s, 0.56f * s, PTUI::Gold, 2, 1);
			}
			else if (E->PlaceType >= 0 && B.IsValidIndex(E->PlaceType))
			{
				FString Why; const bool bOk = E->IsPlacementValid(E->UITribe, E->PlaceType, E->GhostPos, &Why);
				const FString Ps = bOk
					? FString::Printf(TEXT("PLACING %s  -  Left-click to place  |  Q/E or R to rotate  |  Right-click / Esc to cancel"), *FString(B[E->PlaceType].Name).ToUpper())
					: FString::Printf(TEXT("CANNOT PLACE %s: %s  |  Move cursor or Esc to cancel"), *FString(B[E->PlaceType].Name).ToUpper(), *Why);
				const float w = FMath::Min(SW - 120.f * s, PTUI::Size(*this, Ps, 0.56f * s, 2).X + 44.f * s), bx = (SW - w) * 0.5f;
				const FLinearColor StCol = bOk ? PTUI::Green : PTUI::Red;
				PTUI::Panel(*this, bx, BannerY, w, BannerH, 0.f, TEXT("T_UI_Panel_TooltipDark"));
				DrawLine(bx + 3.f * s, BannerY + 1.5f * s, bx + w - 3.f * s, BannerY + 1.5f * s, StCol, 2.f);
				PTUI::TextClip(*this, Ps, SW * 0.5f, BannerY + 10.f * s, w - 28.f * s, 0.56f * s, StCol, 2, 1);
			}
		}
	}
	// ---- S33 demolish mode: red markers over this tribe's buildings, click one, confirm
	if (GPTDemolish && E->UIMode == 2)
	{
		const float CY = Canvas->ClipY, CX = Canvas->ClipX; const float Pulse = 0.6f + 0.4f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.f);
		for (int32 i = 0; i < E->Sites.Num(); ++i)
		{
			const FPTSite& X = E->Sites[i]; if (X.Tribe != E->UITribe || !PTBuildDefs().IsValidIndex(X.Type)) continue;
			const FVector P = Project(X.Pos + FVector(0, 0, 150.f)); if (P.Z <= 0.f || P.X < 0 || P.Y < 0 || P.X > CX || P.Y > CY) continue;
			const float DR = 46.f * s; const bool bH = PTUI::Hot(P.X - DR, P.Y - DR, 2 * DR, 2 * DR) || GPTDemoPend == i;
			const FLinearColor C(0.85f, 0.15f, 0.08f, bH ? 0.95f : 0.55f * Pulse + 0.2f);
			for (int32 k = 0; k < 24; ++k) { const float a0 = k * PI / 12.f, a1 = (k + 1) * PI / 12.f; FCanvasLineItem DL(FVector2D(P.X + FMath::Cos(a0) * DR, P.Y + FMath::Sin(a0) * DR * 0.55f), FVector2D(P.X + FMath::Cos(a1) * DR, P.Y + FMath::Sin(a1) * DR * 0.55f)); DL.SetColor(C); DL.LineThickness = bH ? 4.f : 2.5f; Canvas->DrawItem(DL); }
			PTUI::Icon(*this, TEXT("act_demolish"), P.X - 14.f * s, P.Y - 52.f * s, 28.f * s);
			if (bH) PTUI::Text(*this, FString::Printf(TEXT("%s%s"), PTBuildDefs()[X.Type].Name, X.bDone ? TEXT("") : TEXT(" (site)")), P.X, P.Y + 30.f * s, 0.6f * s, PTUI::Cream, 0, 1);
			PTUI::Hit(P.X - DR, P.Y - DR, 2 * DR, 2 * DR, 1000 + i);
		}
		if (E->Sites.IsValidIndex(GPTDemoPend))
		{
			const FPTSite& X = E->Sites[GPTDemoPend]; const float W = 560.f * s, H = 210.f * s, X0 = (CX - W) * 0.5f, Y0 = CY * 0.36f;
			PTUI::Panel(*this, X0, Y0, W, H, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X0, Y0, W, H, 222);
			PTUI::Button(*this, X0 + W - 46.f * s, Y0 + 12.f * s, 34.f * s, 34.f * s, s, FString(), 221, TEXT("ui_close"));
			PTUI::TextClip(*this, FString::Printf(TEXT("Pull down the %s?"), PTBuildDefs()[X.Type].Name), X0 + W * 0.5f, Y0 + 30.f * s, W - 80.f * s, 0.85f * s, PTUI::Cream, 2, 1);
			PTUI::TextClip(*this, TEXT("Half of the delivered materials go back to the stores."), X0 + W * 0.5f, Y0 + 82.f * s, W - 48.f * s, 0.6f * s, PTUI::Dim, 4, 1);
			PTUI::Button(*this, X0 + 50.f * s, Y0 + 130.f * s, 210.f * s, 48.f * s, s, TEXT("Demolish"), 220, TEXT("act_demolish"), false, true, 0.6f);
			PTUI::Button(*this, X0 + W - 260.f * s, Y0 + 130.f * s, 210.f * s, 48.f * s, s, TEXT("Keep it"), 221, nullptr, false, true, 0.6f);
		}
	}
	// ---- S31 event toasts top-right (new chronicle lines), red alerts for raids and predators
	{
		// S32: fed by the world event feed: everything in your tribe, plus raids, attacks, trades, rituals, births, deaths and
		// marriages in every other tribe. Each toast is clickable: the camera goes there (and follows whoever it is about).
		const float Now = GetWorld()->GetRealTimeSeconds();
		static int32 LastSerial = -1;
		if (LastSerial < 0) LastSerial = E->EventSerial; // no flood of old news on load
		for (const UPTEcosystemSubsystem::FPTEvent& Ev : E->Events)
		{
			if (Ev.Serial <= LastSerial) continue;
			const bool bMine = Ev.Tribe == t; if (!bMine) continue; // user: only your own tribe, or what touches it (raids on you, trade with you, attacks on your people are all logged to your tribe)
			static const TCHAR* TN[4] = { TEXT("Neanderthal"), TEXT("Sapiens"), TEXT("Denisovan"), TEXT("Floresiensis") };
			FPTToast To; To.Text = bMine ? Ev.Text : FString::Printf(TEXT("%s: %s"), (Ev.Tribe >= 0 && Ev.Tribe < 4) ? TN[Ev.Tribe] : TEXT("Wild"), *Ev.Text);
			To.T0 = Now; To.Kind = Ev.Kind; To.Pos = Ev.Pos; To.Agent = Ev.Agent; To.Tribe = Ev.Tribe; GPTToasts.Add(To); PTUISound(GetWorld(), 4);
		}
		LastSerial = E->EventSerial;
		GPTToastLive = &GPTToasts;		auto Life = [](const FPTToast& To) { return (To.Kind == 1 || To.Kind == 2) ? 16.f : 10.f; };
		GPTToasts.RemoveAll([&](const FPTToast& To) { return Now - To.T0 > Life(To); }); while (GPTToasts.Num() > 4) GPTToasts.RemoveAt(0);
		static const TCHAR* KT[10] = { TEXT("News"), TEXT("Raiders!"), TEXT("Attack!"), TEXT("A child was born"), TEXT("Death"), TEXT("Fire!"), TEXT("Sickness"), TEXT("Trade"), TEXT("Ritual"), TEXT("Mates") };
		static const TCHAR* KI[10] = { TEXT("alert_warning"), TEXT("alert_raid"), TEXT("alert_predator"), TEXT("alert_birth"), TEXT("alert_death"), TEXT("alert_fire"), TEXT("alert_sickness"), TEXT("alert_warning"), TEXT("alert_warning"), TEXT("alert_birth") };
		const float MiniFS = 340.f * GPTUIK, MiniTop = SH - 160.f * GPTUIK - MiniFS + 6.f * s;
		const float MaxToastBottom = MiniTop - 36.f * s - 16.f * s; // strictly above Event Pill & Minimap
		const float TW = 436.f * s, TH = 82.f * s; float ty = TopBarBottom + 8.f * s;
		for (int32 k = GPTToasts.Num() - 1; k >= 0; --k)
		{
			if (ty + TH > MaxToastBottom) break;
			const FPTToast& To = GPTToasts[k]; const float Age = Now - To.T0; const float A = FMath::Clamp(FMath::Min(Age / 0.3f, Life(To) - Age), 0.f, 1.f);
			const bool bAlert = To.Kind == 1 || To.Kind == 2; const float X = SW - TW - 16.f * s + (1.f - FMath::Clamp(Age / 0.3f, 0.f, 1.f)) * 60.f * s;
			PTUI::Panel(*this, X, ty, TW, TH, 0.f, TEXT("T_UI_Panel_Toast"), FLinearColor(1.f, 1.f, 1.f, A));
			if (bAlert && FMath::Fmod(Age, 0.8f) < 0.4f && Age < 4.f) DrawRect(FLinearColor(0.66f, 0.12f, 0.08f, 0.22f * A), X + 8.f * s, ty + 8.f * s, TW - 16.f * s, TH - 16.f * s);
			PTUI::Panel(*this, X + 14.f * s, ty + 14.f * s, 58.f * s, 58.f * s, 0.f, TEXT("T_UI_Slot_Icon"), FLinearColor(1, 1, 1, A));
			PTUI::Icon(*this, KI[FMath::Clamp(To.Kind, 0, 9)], X + 19.f * s, ty + 19.f * s, 48.f * s, FLinearColor(1, 1, 1, A));
			{ const FString G = TEXT("GO THERE >"); const FVector2D Gs = PTUI::Size(*this, G, 0.46f * s, 2);
			  PTUI::TextClip(*this, FString(KT[FMath::Clamp(To.Kind, 0, 9)]).ToUpper(), X + 84.f * s, ty + 13.f * s, TW - 84.f * s - Gs.X - 28.f * s, 0.50f * s, bAlert ? FLinearColor(1.f, 0.45f, 0.32f, A) : FLinearColor(PTUI::Gold.R, PTUI::Gold.G, PTUI::Gold.B, A), 2);
			  PTUI::Wrap(*this, To.Text, X + 84.f * s, ty + 36.f * s, TW - 104.f * s, 0.5f * s, FLinearColor(0.94f, 0.9f, 0.82f, A), 4, 19.f * s, 2);
			  const bool bHov = PTUI::Hot(X, ty, TW, TH);
			  PTUI::Text(*this, G, X + TW - Gs.X - 18.f * s, ty + 13.f * s, 0.46f * s, bHov ? FLinearColor(1.f, 0.92f, 0.7f, A) : FLinearColor(0.75f, 0.68f, 0.55f, 0.8f * A), 2);
			  if (A > 0.2f) PTUI::Hit(X, ty, TW, TH, 230 + k); }
			ty += TH + 6.f * s;
		}
	}
	// ---- S31 minimap bottom-right with the pole frame; side buttons; click to move the camera
	{
		const float FS = 340.f * GPTUIK, FX = SW - FS - 14.f * s, FY = SH - 160.f * GPTUIK - FS + 6.f * s, In = 26.f * GPTUIK;
		const float MX = FX + In, MY = FY + In, MS = FS - 2.f * In;
		DrawRect(FLinearColor::FromSRGBColor(FColor(0x4B, 0x5A, 0x34)), MX, MY, MS, MS);
		FBox2D WB = E->GetBounds(); // fit the map to the river and the villages so it is readable
		{ FBox2D Fit(ForceInit); for (const FPTTribeState& Tt : E->GetTribes()) Fit += FVector2D(Tt.Village); const TArray<FVector>& RP = E->GetRiverPts(); for (int32 i = 0; i < RP.Num(); i += 4) Fit += FVector2D(RP[i]);
		  if (Fit.bIsValid) { const FVector2D Cn = Fit.GetCenter(); const float Hf = FMath::Max(Fit.GetExtent().GetMax() * 1.15f, 20000.f); WB = FBox2D(Cn - FVector2D(Hf), Cn + FVector2D(Hf)); } }
		GPTMiniRect = FBox2D(FVector2D(MX, MY), FVector2D(MX + MS, MY + MS)); GPTMiniWorld = WB;
		auto W2M = [&](const FVector& P) { const FVector2D Sz = WB.GetSize(); return FVector2D(MX + (P.X - WB.Min.X) / FMath::Max(1.f, (float)Sz.X) * MS, MY + (P.Y - WB.Min.Y) / FMath::Max(1.f, (float)Sz.Y) * MS); };
		auto In2 = [&](const FVector2D& Q) { return Q.X >= MX && Q.Y >= MY && Q.X <= MX + MS && Q.Y <= MY + MS; };
		{ const TArray<FVector>& RP = E->GetRiverPts(); const int32 St = FMath::Max(1, RP.Num() / 300); for (int32 i = St; i < RP.Num(); i += St) { const FVector2D A0 = W2M(RP[i - St]), B0 = W2M(RP[i]); if (In2(A0) && In2(B0)) DrawLine(A0.X, A0.Y, B0.X, B0.Y, FLinearColor::FromSRGBColor(FColor(0x4C, 0x7F, 0xA0)), 4.f * s); } }
		int32 Dots = 0; for (int32 i = 0; i < E->GetAgents().Num() && Dots < 400; ++i) { const FPTAgent& Q = E->GetAgents()[i]; if (!Q.bAlive || Q.Tribe != t || !E->FamHuman(i)) continue; const FVector2D M = W2M(Q.Pos); if (In2(M)) { DrawRect(FLinearColor(0.95f, 0.85f, 0.6f, 0.9f), M.X - 1.f * s, M.Y - 1.f * s, 2.f * s, 2.f * s); ++Dots; } }
		static const FLinearColor TC[4] = { FLinearColor(0.75f, 0.35f, 0.2f), FLinearColor(0.95f, 0.75f, 0.3f), FLinearColor(0.5f, 0.75f, 0.95f), FLinearColor(0.45f, 0.8f, 0.4f) };
		for (int32 k = 0; k < E->GetTribes().Num(); ++k) { const FVector2D M = W2M(E->GetTribes()[k].Village); if (!In2(M)) continue; const float r = (k == t ? 6.f : 4.5f) * s; DrawRect(FLinearColor(0, 0, 0, 0.7f), M.X - r - 1.f, M.Y - r - 1.f, 2.f * r + 2.f, 2.f * r + 2.f); DrawRect(TC[FMath::Clamp((int32)E->GetTribes()[k].Tribe, 0, 3)], M.X - r, M.Y - r, 2.f * r, 2.f * r); }
		if (APlayerController* PCm = GetOwningPlayerController()) if (APawn* Pm = PCm->GetPawn())
		{ const FVector2D M = W2M(Pm->GetActorLocation()); const float r = FMath::Max(6.f * s, 9000.f / FMath::Max(1.f, (float)WB.GetSize().X) * MS); if (In2(M)) { const FLinearColor Wc(1, 1, 1, 0.9f); DrawLine(M.X - r, M.Y - r, M.X + r, M.Y - r, Wc, 1.5f * s); DrawLine(M.X - r, M.Y + r, M.X + r, M.Y + r, Wc, 1.5f * s); DrawLine(M.X - r, M.Y - r, M.X - r, M.Y + r, Wc, 1.5f * s); DrawLine(M.X + r, M.Y - r, M.X + r, M.Y + r, Wc, 1.5f * s); } }
		PTUI::Panel(*this, FX, FY, FS, FS, 0.f, TEXT("T_UI_Frame_PoleMinimap"));
		PTUI::Hit(MX, MY, MS, MS, 400); if (PTUI::Hot(MX, MY, MS, MS)) GPTTip = TEXT("Map\nClick to move the camera. Squares are the four camps; yours is the biggest.");
		const float bs = 42.f * s; float by = FY + 20.f * s;
		PTUI::Button(*this, FX - bs - 6.f * s, by, bs, bs, s, FString(), 212, TEXT("need_faith"), E->UIPanel == 4); if (PTUI::Hot(FX - bs - 6.f * s, by, bs, bs)) GPTTip = TEXT("Faith\nRituals, the shaman and your gods (G)"); by += bs + 6.f * s;
		PTUI::Button(*this, FX - bs - 6.f * s, by, bs, bs, s, FString(), 214, TEXT("ui_settings"), false); if (PTUI::Hot(FX - bs - 6.f * s, by, bs, bs)) GPTTip = TEXT("Menu\nSave, load, options (Esc)"); by += bs + 6.f * s;
		PTUI::Button(*this, FX - bs - 6.f * s, by, bs, bs, s, FString(), 215, TEXT("ui_search"), E->bHowTo); if (PTUI::Hot(FX - bs - 6.f * s, by, bs, bs)) GPTTip = TEXT("Help\nHow to play (F1)"); by += bs + 6.f * s;
		PTUI::Button(*this, FX - bs - 6.f * s, by, bs, bs, s, FString(), 216, TEXT("Hut"), false); if (PTUI::Hot(FX - bs - 6.f * s, by, bs, bs)) GPTTip = TEXT("Home\nTake the camera back to your camp"); by += bs + 6.f * s;
		PTUI::Button(*this, FX - bs - 6.f * s, by, bs, bs, s, FString(), 253, TEXT("cat_storage"), GPTPinsOpen); if (PTUI::Hot(FX - bs - 6.f * s, by, bs, bs)) GPTTip = TEXT("Stockpile Pins\nToggle in-world camp stockpile labels");
		// ---- Milestone B: Compact Bottom-Right Event Pill (above minimap, Ancient Cities style)
		{
			const int32 CurChron = TS.Chronicle.Num();
			if (GPTLastChronCount < 0) GPTLastChronCount = CurChron;
			else if (CurChron > GPTLastChronCount) { if (!(E->UIPanel == 3 || GPTChronOpen)) GPTUnreadChron += (CurChron - GPTLastChronCount); GPTLastChronCount = CurChron; }
			else if (CurChron < GPTLastChronCount) GPTLastChronCount = CurChron;
			if (E->UIPanel == 3 || GPTChronOpen) GPTUnreadChron = 0;
			const float EPW = FS + bs + 6.f * s, EPH = 36.f * s, EPX = FX - bs - 6.f * s, EPY = FY - EPH - 6.f * s;
			const bool bHotEP = PTUI::Hot(EPX, EPY, EPW - 34.f * s, EPH);
			PTUI::Panel(*this, EPX, EPY, EPW, EPH, 0.f, TEXT("T_UI_Panel_TooltipDark"), FLinearColor(1.f, 1.f, 1.f, bHotEP ? 0.98f : 0.90f));
			PTUI::Icon(*this, GPTUnreadChron > 0 ? TEXT("alert_warning") : TEXT("time_calendar"), EPX + 8.f * s, EPY + 6.f * s, 24.f * s);
			FString Latest = CurChron > 0 ? TS.Chronicle.Last() : FString(TEXT("All quiet in camp"));
			PTUI::TextClip(*this, Latest, EPX + 36.f * s, EPY + 8.f * s, EPW - (GPTUnreadChron > 0 ? 100.f : 72.f) * s, 0.46f * s, GPTUnreadChron > 0 ? PTUI::Cream : PTUI::Dim, 4);
			if (GPTUnreadChron > 0)
			{
				const FString Badge = FString::Printf(TEXT("%d"), FMath::Min(99, GPTUnreadChron));
				const float bx = EPX + EPW - 56.f * s, by2 = EPY + 7.f * s;
				DrawRect(FLinearColor(0.75f, 0.25f, 0.14f, 0.95f), bx, by2, 22.f * s, 22.f * s);
				PTUI::Text(*this, Badge, bx + 11.f * s, by2 + 1.f * s, 0.46f * s, PTUI::Cream, 2, 1);
			}
			PTUI::Hit(EPX, EPY, EPW - 32.f * s, EPH, 200);
			// Quick jump-to-latest-event button on right end of pill
			const float jx = EPX + EPW - 30.f * s, jy = EPY + 5.f * s;
			const bool bHotJ = PTUI::Hot(jx, jy, 24.f * s, 26.f * s);
			DrawRect(bHotJ ? FLinearColor(0.55f, 0.38f, 0.18f, 0.9f) : FLinearColor(0.18f, 0.13f, 0.08f, 0.85f), jx, jy, 24.f * s, 26.f * s);
			PTUI::Text(*this, TEXT(">"), jx + 12.f * s, jy + 1.f * s, 0.56f * s, bHotJ ? PTUI::Gold : PTUI::Cream, 2, 1);
			PTUI::Hit(jx, jy, 24.f * s, 26.f * s, 202);
			if (bHotEP) GPTTip = FString::Printf(TEXT("Chronicle (%d unread)\n%s\nClick to open Chronicle"), GPTUnreadChron, CurChron > 0 ? *TS.Chronicle.Last() : TEXT("No events yet"));
			else if (bHotJ) GPTTip = TEXT("Jump to Latest Event\nCentre the camera on the newest tribe event");
		}
	}
	// ---- S31 chronicle log (opened from the bar or C)
	if (E->UIPanel == 3 || GPTChronOpen)
	{
		const TArray<FString>& C = TS.Chronicle; const float W = FMath::Min(760.f * s, SW - 60.f * s), HH = FMath::Min(600.f * s, SafeModalBot - SafeModalTop), X = (SW - W) * 0.5f, Y = SafeModalTop + FMath::Max(0.f, (SafeModalBot - SafeModalTop - HH) * 0.35f);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(380.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		PTUI::TextClip(*this, FString::Printf(TEXT("Chronicle of the %s"), GPTTribeN[(int32)Tr]), X + W * 0.5f, Y - 14.f * s, PW - 24.f * s, 0.72f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 62.f * s, Y + 16.f * s, 40.f * s, 40.f * s, s, FString(), 200, TEXT("ui_close"));
		float y = Y + 56.f * s; const int32 N = 22;
		for (int32 k = FMath::Max(0, C.Num() - N); k < C.Num(); ++k) { PTUI::TextClip(*this, C[k], X + 36.f * s, y, W - 72.f * s, 0.56f * s, k == C.Num() - 1 ? PTUI::Cream : PTUI::Dim, 4); y += 23.f * s; }
	}
	// ---- S31 jobs panel: how many of each job the chief should aim for (applied each dawn)
	if (GPTJobsOpen)
	{
		int32 Have[12] = {}; int32 Ad = 0; for (int32 i = 0; i < Ag.Num() && i < E->Soc.Num(); ++i) if (Ag[i].bAlive && Ag[i].Tribe == t && E->Soc[i].bInit && E->FamHuman(i) && !E->FamChild(i) && !Ag[i].bCaptive) { Have[FMath::Clamp((int32)E->Soc[i].Job, 0, 11)]++; ++Ad; }
		const float W = 560.f * s, HH = FMath::Min(9 * 44.f * s + 156.f * s, SafeModalBot - SafeModalTop), X = (SW - W) * 0.5f, Y = SafeModalTop + FMath::Max(0.f, (SafeModalBot - SafeModalTop - HH) * 0.35f);
		PTUI::Panel(*this, X, Y, W, HH, 0.f, TEXT("T_UI_Panel_MainHide")); PTUI::Hit(X, Y, W, HH, 0);
		const float PW = FMath::Min(330.f * s, W - 120.f * s); PTUI::Panel(*this, X + (W - PW) * 0.5f, Y - 26.f * s, PW, 62.f * s, 0.f, TEXT("T_UI_Plaque_Header"));
		PTUI::TextClip(*this, TEXT("Assign Jobs"), X + W * 0.5f, Y - 14.f * s, PW - 24.f * s, 0.75f * s, PTUI::Cream, 2, 1);
		PTUI::Button(*this, X + W - 62.f * s, Y + 16.f * s, 40.f * s, 40.f * s, s, FString(), 213, TEXT("ui_close"));
		PTUI::TextClip(*this, FString::Printf(TEXT("%d adults. Ask the chief for more or fewer of a job; changes happen at dawn."), Ad), X + 34.f * s, Y + 52.f * s, W - 68.f * s, 0.5f * s, PTUI::Dim, 4);
		float y = Y + 86.f * s;
		static const TCHAR* JI[10] = { TEXT(""), TEXT("act_hunt"), TEXT("act_gather"), TEXT("res_tools"), TEXT("act_build"), TEXT("res_fur"), TEXT("need_health"), TEXT("act_defend"), TEXT("pop_child"), TEXT("need_faith") };
		for (int32 j = 1; j <= 9; ++j)
		{
			PTUI::Icon(*this, JI[j], X + 32.f * s, y, 34.f * s); PTUI::TextClip(*this, PTJobName((EPTJob)j), X + 74.f * s, y + 5.f * s, 160.f * s, 0.62f * s, PTUI::Cream, 0);
			PTUI::Text(*this, FString::FromInt(Have[j]), X + 250.f * s, y + 5.f * s, 0.66f * s, PTUI::Cream, 0, 1);
			const int32 Adj = (t >= 0 && t < 8) ? GPTJobAdj[t][j] : 0;
			PTUI::Button(*this, X + 300.f * s, y, 40.f * s, 36.f * s, s, TEXT("-"), 500 + j * 2, nullptr, false, Adj > -6, 0.7f);
			PTUI::Text(*this, Adj == 0 ? FString(TEXT("auto")) : FString::Printf(TEXT("%+d"), Adj), X + 380.f * s, y + 6.f * s, 0.58f * s, Adj == 0 ? PTUI::Dim : PTUI::Gold, 0, 1);
			PTUI::Button(*this, X + 420.f * s, y, 40.f * s, 36.f * s, s, TEXT("+"), 501 + j * 2, nullptr, false, Adj < 6, 0.7f);
			y += 44.f * s;
		}
		PTUI::Button(*this, X + 34.f * s, y + 8.f * s, 200.f * s, 40.f * s, s, TEXT("All auto"), 520, nullptr, false, true, 0.55f);
	}
	{ static int32 LastHov = -1; int32 Hv = -1; for (int32 k = 0; k < GPTUIRects.Num(); ++k) if (GPTUIIds[k] > 0 && GPTUIRects[k].IsInside(FVector2D(GPTUIMX, GPTUIMY))) Hv = GPTUIIds[k]; if (Hv != LastHov) { if (Hv > 0 && Hv < 600) PTUISound(GetWorld(), 1); LastHov = Hv; } }
	PTUI::Tooltip(*this, s, SW, SH);
	if (GPTIntroOpen)
	{
		DrawIntroSequence();
		if (GPTCreditsOpen) DrawCreditsScreen();
		return;
	}
	if (E->bHowTo && !GPTCreditsOpen) DrawHowTo(false);
	if (E->UIMode == 3)
	{
		DrawRect(FLinearColor(0, 0, 0, 0.55f), 0, 0, SW, SH); E->MenuRows.Reset();
		auto MBtn = [&](float X, float Y, float W, float H, const FString& Label, const FString& Sub, bool bOn, const TCHAR* Ic, const FString& Tip, float Sz)
		{
			const int32 k = E->MenuRows.Num(); E->MenuRows.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H))); const bool bHot = k == E->MenuHover && bOn;
			PTUI::Panel(*this, X, Y, W, H, 14.f * s, bHot ? TEXT("T_UI_ButtonHot") : TEXT("T_UI_Button"), bOn ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f, 0.85f));
			float tx = X + 22.f * s; if (Ic) { PTUI::Icon(*this, Ic, X + 14.f * s, Y + (H - 30.f * s) * 0.5f, 30.f * s, bOn ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f)); tx = X + 56.f * s; }
			PTUI::TextClip(*this, Label, tx, Y + (H - 30.f * s * Sz) * 0.5f, W - (tx - X) - 16.f * s, Sz * s, bOn ? (bHot ? FLinearColor(1.f, 0.9f, 0.62f) : PTUI::Cream) : PTUI::Dim, 2);
			if (!Tip.IsEmpty() && PTUI::Hot(X, Y, W, H)) GPTTip = Tip;
		};
		const bool bOpt = GPTPausePage == 1; const float W = FMath::Min(SW - 80.f * s, (bOpt ? 1140.f : 460.f) * s), X = (SW - W) * 0.5f; const float H = FMath::Min(SH - 70.f * s, bOpt ? (PT_NVIDIA ? 680.f : 560.f) * s : 620.f * s); float y = (SH - H) * 0.5f;
		PTUI::Panel(*this, X - 30.f * s, y - 20.f * s, W + 60.f * s, H + 40.f * s, 22.f * s);
		PTUI::TextClip(*this, GPTPausePage == 2 ? TEXT("Save Game") : GPTPausePage == 3 ? TEXT("Load Game") : bOpt ? TEXT("Options") : TEXT("Paused"), SW * 0.5f, y, W - 24.f * s, 1.4f * s, PTUI::Gold, 2, 1); y += 70.f * s;
		if (GPTPausePage == 2 || GPTPausePage == 3) DrawSlotRows(*this, X, y, W, s, E->MenuRows, E->MenuHover, GPTPausePage == 2);
		else if (bOpt) DrawOptionRows(*this, X, y, W, s, E->MenuRows, E->MenuHover);
		else
		{
			const bool bSave = PTHasAnySave();
			MBtn(X, y, W, 48.f * s, TEXT("Resume"), FString(), true, TEXT("Speed1"), FString(), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Save Game"), FString(), PTCanSave(), TEXT("Rest"), PTCanSave() ? TEXT("Save to a new slot") : TEXT("Saving is not ready yet"), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Load Game"), FString(), bSave, TEXT("Rest"), bSave ? TEXT("Pick a saved game") : TEXT("No saved games yet"), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Options"), FString(), true, TEXT("Wind"), FString(), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Credits"), FString(), true, TEXT("Faith"), TEXT("Creators, engine and asset attributions"), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Replay Intro"), FString(), true, TEXT("Fire"), TEXT("Watch the Stone Age intro sequence again"), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Main Menu"), FString(), true, TEXT("Hut"), TEXT("Your tribe keeps living; Continue brings you back"), 0.9f); y += 54.f * s;
			MBtn(X, y, W, 48.f * s, TEXT("Quit"), FString(), true, TEXT("Death"), FString(), 0.9f);
		}
		PTUI::Tooltip(*this, s, SW, SH);
	}
	if (GPTIntroOpen) DrawIntroSequence();
	if (GPTCreditsOpen) DrawCreditsScreen();
}

// S32 audit: list every mesh near a tribe's camp (placeholder / default material check)
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
static FAutoConsoleCommandWithWorldAndArgs GPTAuditCmd(TEXT("pt.audit"), TEXT("pt.audit <tribe> [radius=3000]: log meshes near the camp, flag engine shapes/default materials"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
{
	UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return; const int32 t = A.Num() ? FCString::Atoi(*A[0]) : 1; const float Rad = A.Num() > 1 ? FCString::Atof(*A[1]) : 3000.f;
	const FVector C = E->CampPos(t); TMap<FString, int32> Seen;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* M = *It; if (!M || M->GetWorld() != W || !M->IsRegistered() || !M->GetStaticMesh() || !M->IsVisible()) continue;
		auto One = [&](const FTransform& T)
		{
			if (FVector::Dist2D(T.GetLocation(), C) > Rad) return;
			FString Mats; for (int32 i = 0; i < M->GetNumMaterials(); ++i) { UMaterialInterface* Mi = M->GetMaterial(i); Mats += Mi ? Mi->GetName() + TEXT(",") : TEXT("NULL,"); }
			const FString Mesh = M->GetStaticMesh()->GetPathName(); const FVector Sz = M->GetStaticMesh()->GetBounds().BoxExtent * 2.f * T.GetScale3D();
			const bool bBad = Mesh.StartsWith(TEXT("/Engine/")) || Mats.Contains(TEXT("WorldGrid")) || Mats.Contains(TEXT("DefaultMaterial")) || Mats.Contains(TEXT("BasicShapeMaterial")) || Mats.Contains(TEXT("NULL")) || Mesh.Contains(TEXT("/PH_")) || Mats.Contains(TEXT("MI_PH_"));
			const FString K = Mesh + TEXT("|") + Mats + TEXT("|") + M->GetOwner()->GetName() + TEXT(".") + M->GetName();
			int32& N = Seen.FindOrAdd(K); if (N++ == 0) UE_LOG(LogTemp, Log, TEXT("[PTAudit]%s %s mats=%s comp=%s.%s size=%s at=%s"), bBad ? TEXT(" BAD") : TEXT(""), *Mesh, *Mats, *M->GetOwner()->GetName(), *M->GetName(), *Sz.ToCompactString(), *(T.GetLocation() - C).ToCompactString());
		};
		if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(M)) { for (int32 i = 0; i < I->GetInstanceCount(); ++i) { FTransform T; I->GetInstanceTransform(i, T, true); One(T); } }
		else One(M->GetComponentTransform());
	}
	for (auto& P : Seen) if (P.Value > 1) UE_LOG(LogTemp, Log, TEXT("[PTAudit] x%d %s"), P.Value, *P.Key.Left(160));
}));

