#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV10Test.generated.h"

// v0.10 automated checks (-XeniaV10Test, standalone, -userdir isolated): curved planet and horizon,
// ocean (depth, wade, upright swim), first-hour POIs (ruin loot, mountain pass, mesa shaft), version.
// Logs "XeniaV10Test PASS/FAIL <check> <detail>" and "XeniaV10Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV10Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV10Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
};
