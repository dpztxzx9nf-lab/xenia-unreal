#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaStreamTest.generated.h"

// -XeniaStreamTest: crosses new land fast and watches the frame time. The player runs (8 m/s) and then goes at
// vehicle speed (30 m/s) in a straight line for about 1.3 km, so new ground columns stream in all the way.
// Fails if any frame takes over 33 ms, if one column costs the game thread 4 ms or more, or if the player is ever
// without ground under them. Logs "XeniaStreamTest PASS/FAIL <check> <detail>" and "XeniaStreamTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaStreamTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaStreamTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	void Finish();
	int32 Step = 0, Pass = 0, Fail = 0, Hop = 0, FarStands = 0;
	float T = 0.f, MoveT = 0.f, Dist = 0.f, SampleT = 0.f, StopT = 0.f;
	FVector Start = FVector::ZeroVector, Dir = FVector::ForwardVector, Here = FVector::ZeroVector;
	TArray<float> Frames;
	float WorstMs = 0.f, WorstAt = 0.f;
	int32 Over = 0, Samples = 0, NoGround = 0, NotLoaded = 0;
	FString FirstNoGround;
};
