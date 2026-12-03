#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPlacesTest.generated.h"

// v0.18 automated checks (-XeniaPlacesTest, standalone): the three hand-designed places (the Marigold wreck and pier, Gilder's Rest, Echo Spire)
// exist in the right kinds of spot, can really be walked into (the test character walks the ramps, doors and the pier), have their own loot
// that gets picked up and restocks, announce themselves, and replicate to a client. Logs "XeniaPlacesTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaPlacesTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPlacesTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Leg = 0, Wp = 0, LootBefore = 0, BagTotal = 0;
	float T = 0.f, Wait = 0.f, LegT = 0.f, StuckT = 0.f, JumpT = 0.f;
	FVector LastP = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
};
