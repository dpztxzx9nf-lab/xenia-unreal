#pragma once
#include "CoreMinimal.h"
#include "XeniaTestSeq.h"
#include "GameFramework/Actor.h"
#include "XeniaV14Test.generated.h"

// v0.14 automated checks (-XeniaV14Test, standalone): the whole-world map builds, the Salt Flats palette turns to
// white salt, Dune Buggies are parked at the landing and in every region, and a buggy drives (forward, steers,
// brakes, follows the ground), floats on the open sea, refuses an impossible position from a client, and lets the
// driver in and out cleanly. Logs "XeniaV14Test PASS/FAIL <check> <detail>" and "XeniaV14Test DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaV14Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV14Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Shot = 0;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	float T = 0.f, Wait = 0.f;
	FXeniaSeq Seq;
	FVector Home = FVector::ZeroVector, NetStart = FVector::ZeroVector;
	TWeakObjectPtr<class AXeniaBuggy> NetB;
};
