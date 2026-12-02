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
	double SmoothMs = 0.0;
	float HelpT = 0.f;
};
