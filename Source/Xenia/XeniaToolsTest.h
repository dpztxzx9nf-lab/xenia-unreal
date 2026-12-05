#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaToolsTest.generated.h"

// Step 3 checks (-XeniaToolsTest): no starter kit (bare hands, no gun, no plasma tool), what bare hands can break,
// a Plasma Tool Mk I made by hand and upgraded to Mk IV (each Mk cuts harder matter, both arcs reach farther), the tool
// as a normal item that drops on death keeping its Mk,
// and a respawn with bare hands. Logs "XeniaToolsTest PASS/FAIL <check> <detail>" and "XeniaToolsTest DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaToolsTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaToolsTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float Wait = 1.f, T = 0.f;
	FVector Spot = FVector::ZeroVector;   // where the player stands; the cell under its feet is the test cell
	int64 Cell = -1;
	int32 Stone0 = 0;
	TWeakObjectPtr<class AXeniaBag> Bag;
};
