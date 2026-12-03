#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV21Test.generated.h"

// v0.21: swimming and exiting water, including every ruin and site in or near water
// (-XeniaV21Test). Logs "XeniaV21Test PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaV21Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV21Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	void CollectWaterPlaces();
	int32 Step = 0, Pass = 0, Fail = 0, PlaceI = 0;
	float T = 0.f, Wait = 0.f;
	FVector ProbeStart = FVector::ZeroVector;
	TArray<FVector> Places;
	TArray<FString> PlaceNames;
};
