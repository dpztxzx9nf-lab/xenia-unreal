#pragma once
#include "CoreMinimal.h"
#include "XeniaTestSeq.h"
#include "GameFramework/Actor.h"
#include "XeniaSeaLifeTest.generated.h"

// v0.17 automated checks (-XeniaSeaLifeTest, standalone): the sea has life (schooling fish that flee, rays, sharks), you can hunt and harvest
// it (E, also from a boat), a Reefjaw threatens a boat driver and cannot catch a Sea Dart, and the Sea Dart is clearly faster than the
// skiff with the server's speed and boarding checks still on. Logs "XeniaSeaLifeTest PASS/FAIL <check> <detail>" and "XeniaSeaLifeTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaSeaLifeTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaSeaLifeTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, MeatBefore = 0, FishHerd = -1;
	float T = 0.f, Wait = 0.f, HpBefore = 0.f;
	FXeniaSeq Seq;
	FVector NetStart = FVector::ZeroVector, FishAt = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	TWeakObjectPtr<class AXeniaCreature> Fish, Jaw, Jaw2;
	TWeakObjectPtr<class AXeniaBuggy> Boat, Dart;
};
