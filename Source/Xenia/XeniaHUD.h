#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "XeniaHUD.generated.h"

UCLASS()
class XENIA_API AXeniaHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
private:
	void DrawCentered(const FString& S, float Y, UFont* F, float Scale, const FLinearColor& C);
	void DrawMapOverlay(class AXeniaCharacter* P, float S);
	void DrawNameTags(class AXeniaCharacter* P, float S);
	void DrawHurtArrow(class AXeniaCharacter* P, float S);
	void DrawBase(class AXeniaCharacter* P, float S);
	double SmoothMs = 0.0;
	float HelpT = 0.f;
	bool bWasSafe = true; float ZoneFlashT = 0.f;   // open PvP: entering / leaving the safe zone
};
