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
	// v0.11 no wallhacks: the map shows only you; a name tag needs line of sight, 30 m and no smoke in between
	static bool ShowOnMap(const class AXeniaCharacter* Viewer, const class AXeniaCharacter* Other) { return Other && Other == Viewer; }
	static bool TagVisible(const UWorld* W, const FVector& CamLoc, const class AXeniaCharacter* Viewer, const class AXeniaCharacter* Other);
private:
	void DrawCentered(const FString& S, float Y, UFont* F, float Scale, const FLinearColor& C);
	void DrawWorldMap(class AXeniaCharacter* P, float S);
	void DrawMapOverlay(class AXeniaCharacter* P, float S);
	void DrawNameTags(class AXeniaCharacter* P, float S);
	void DrawHurtArrow(class AXeniaCharacter* P, float S);
	void DrawDeathRules(class AXeniaCharacter* P, float S, float A);
	void DrawBase(class AXeniaCharacter* P, float S);
	double SmoothMs = 0.0;
	float HelpT = 0.f;
	// v0.13: "entering <region>" banner
	FString AreaNow;
	float AreaT = 99.f;
	float AreaCheckT = 0.f;
	bool bWasSafe = true; float ZoneFlashT = 0.f;   // open PvP: entering / leaving the safe zone
};
