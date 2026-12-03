#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaGunTest.generated.h"

// v0.6 automated checks: -XeniaGunTest (standalone), then -XeniaGunVerify (a second run: settings came back from disk),
// and -XeniaGunNet (a client joined to a server: the server turns down empty-magazine fire).
// Logs "XeniaGunTest PASS/FAIL <check>" lines and "XeniaGunTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaGunTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaGunTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	bool bNet = false, bVerify = false;
	int32 ShotsAtStart = 0, SentAtStart = 0, TakenAtStart = 0, RoundsAtStart = 0;
	float Fov0 = 90.f;
};
