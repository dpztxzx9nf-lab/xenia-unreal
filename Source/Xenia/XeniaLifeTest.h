#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaLifeTest.generated.h"

// v0.24 checks (-XeniaLifeTest): weather puts fire out, regions have their own ground, sky and cave
// life exists, creatures have needs, a loud noise draws a rattler, and FindSafeSpawn is real land.
// Logs "XeniaLifeTest PASS/FAIL <check> <detail>" and "XeniaLifeTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaLifeTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaLifeTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Lit0 = 0;
	float Wait = 0.f, Hunger0 = 0.f;
	FVector NoiseAt = FVector::ZeroVector, Rattler0 = FVector::ZeroVector;
	TWeakObjectPtr<class AXeniaRattler> Hunter;
};
