#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPvPTest.generated.h"

// v0.7 automated checks (-XeniaPvPTest, standalone, -userdir isolated; add -XeniaTelemetryTest to check the event log):
// open PvP (safe zone, stock damage, crits, kill feed, PvP bag loot), magazines on gun swaps (no free refill), the
// updater's version compare / release parsing / command line, telemetry file, frame rate limit.
// Logs "XeniaPvPTest PASS/FAIL <check> <detail>" and "XeniaPvPTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaPvPTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPvPTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	bool Place(class AActor* A, const FVector2D& XY);
	float Hit(class AXeniaCharacter* From, class AXeniaCharacter* To, float Amount, bool bHead);
	int32 Step = 0, Pass = 0, Fail = 0, KillsBefore = 0, CarryBefore = 0;
	float T = 0.f, Wait = 0.f;
	TWeakObjectPtr<class AXeniaCharacter> Dummy;
	TWeakObjectPtr<class AXeniaBag> Bag;
};
