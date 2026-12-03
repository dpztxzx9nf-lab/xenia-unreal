#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV09Test.generated.h"

// v0.9 automated checks (-XeniaV09Test, standalone, -userdir isolated): voxel dig site (generate, beam-dig,
// ore items, persistence, rate limit, noise hook) and the ThinkCore join / accounts hostnames.
// Logs "XeniaV09Test PASS/FAIL <check> <detail>" and "XeniaV09Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV09Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV09Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	int32 Hole = -1, BeforeOre = 0, NoiseBefore = 0;
};
