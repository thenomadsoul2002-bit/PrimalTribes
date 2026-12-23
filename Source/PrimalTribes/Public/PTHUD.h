#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PTHUD.generated.h"

/** Game UI drawn on the canvas: top resource bar, selected person, research tree, build menu, chronicle. */
UCLASS()
class PRIMALTRIBES_API APTHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
	/** Draws the click feedback last, on top of every menu and panel. */
	virtual void PostRender() override;
private:
	void DrawClickFx();
	void Box(float X, float Y, float W, float H, const FLinearColor& C = FLinearColor(0.06f, 0.045f, 0.03f, 0.78f));
	void Txt(const FString& S, float X, float Y, const FLinearColor& C = FLinearColor(0.95f, 0.88f, 0.74f), float Scale = 1.f);
	void Bar(float X, float Y, float W, float V, const FLinearColor& C, const FString& Label);
	float UIScale() const;
	void DrawHowTo(bool bMenu);
	void TickIntroCredits();
	void DrawIntroSequence();
	void DrawCreditsScreen();
};
