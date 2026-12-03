#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV06Test.generated.h"

// v0.6 automated checks: -XeniaV06Test (standalone), then -XeniaV06Verify (a second run: settings came back from disk),
// and -XeniaV06Net (a client joined to a server: the server turns down empty-magazine fire).
// Logs "XeniaV06Test PASS/FAIL <check>" lines and "XeniaV06Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV06Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV06Test();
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
