#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaGuardsTest.generated.h"

// v0.19 automated checks (-XeniaGuardsTest): posted guards at The Marigold, Gilder's Rest and the Echo Spire.
// They exist at each place, stay out of the spawn safe zone, aggro when you walk in, can be fought, and
// loot is still there after the fight. A discover line and the map mark a place as guarded. Logs
// "XeniaGuardsTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaGuardsTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaGuardsTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, SiteI = 0, Phase = 0;
	float T = 0.f, Wait = 0.f, PhaseT = 0.f;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
};
