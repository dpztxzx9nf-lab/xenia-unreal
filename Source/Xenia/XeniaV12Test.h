#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV12Test.generated.h"

// v0.12 automated checks (-XeniaV12Test -XeniaBootSecs=4, standalone, -userdir isolated): the Sleeping Bag and the
// respawn choice, the lost/kept death summary, starter ammo, raid alerts on join, gun feel (surfaces, layered shots,
// FOV punch), base pieces sitting on the ground or seabed (no floating crates), the squat drill, version.
// Logs "XeniaV12Test PASS/FAIL <check> <detail>" and "XeniaV12Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV12Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV12Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	FVector BagAt = FVector::ZeroVector;
};
