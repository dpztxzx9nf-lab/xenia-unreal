#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaDigTest.generated.h"

// v0.9 automated checks (-XeniaDigTest, standalone, -userdir isolated): voxel dig site (generate, beam-dig,
// ore items, persistence, rate limit, noise hook) and the ThinkCore join / accounts hostnames.
// Logs "XeniaDigTest PASS/FAIL <check> <detail>" and "XeniaDigTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaDigTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaDigTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	int64 Hole = -1, BeforeOre = 0, NoiseBefore = 0;
};
