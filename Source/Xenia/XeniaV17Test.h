#pragma once
#include "CoreMinimal.h"
#include "XeniaTestSeq.h"
#include "GameFramework/Actor.h"
#include "XeniaV17Test.generated.h"

// v0.17 automated checks (-XeniaV17Test, standalone): the sea has life (schooling fish that flee, rays, sharks), you can hunt and harvest
// it (E, also from a boat), a Reefjaw threatens a boat driver and cannot catch a Sea Dart, and the Sea Dart is clearly faster than the
// skiff with the server's speed and boarding checks still on. Logs "XeniaV17Test PASS/FAIL <check> <detail>" and "XeniaV17Test DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaV17Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV17Test();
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
