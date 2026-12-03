#pragma once
#include "CoreMinimal.h"
#include "XeniaTestSeq.h"
#include "GameFramework/Actor.h"
#include "XeniaSkiffTest.generated.h"

// v0.16 automated checks (-XeniaSkiffTest, standalone): Rattlers keep out of the spawn safe zone (no bites, no hunting, a Rattler
// buried in the ground climbs back out), and the Sea Skiff: moored in open water, get in, drive, steer, brake, the shore stops it,
// get out, and the server refuses a teleport, a position on land and a boarding from far away.
// Logs "XeniaSkiffTest PASS/FAIL <check> <detail>" and "XeniaSkiffTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaSkiffTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaSkiffTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f, HpBefore = 0.f, FloorZ0 = 0.f;
	FXeniaSeq Seq;
	FVector NetStart = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	float BestYaw16 = 0.f;
	TWeakObjectPtr<class AXeniaRattler> Rat;
	TWeakObjectPtr<class AXeniaBuggy> Boat;
};
