#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaMatterTest.generated.h"

// v0.22 per-system checks for matter, support, fire and persistence (-XeniaMatterTest).
// Logs "XeniaMatterTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaMatterTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaMatterTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float Wait = 0.f;
	int32 HoleI = -1, WallBase = -1, WallTop = -1, BrushI = -1, WoodI = -1;
	uint8 HoleWas = 0;
};
