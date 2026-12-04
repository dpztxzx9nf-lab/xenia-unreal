#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWaterTest.generated.h"

// v0.24 (-XeniaWaterTest, add -XeniaShots -XeniaTestQuit): the lagoon fills real low ground,
// meets the shore flush, shows depth, and has an underwater view. Saves shots to Saved/Screenshots
// and logs "XeniaWaterTest PASS/FAIL <check>" then "XeniaWaterTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaWaterTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWaterTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Shot = 0;
	float Wait = 0.f;
	TWeakObjectPtr<class ACameraActor> Cam;
};
