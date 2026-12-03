#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWorldTest.generated.h"

// v0.21: swimming and exiting water, including every ruin and site in or near water, and the real world
// (world objects: mine, break, chunks to pick up, blasts, save, regrowth)
// (-XeniaWorldTest). Logs "XeniaWorldTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaWorldTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWorldTest();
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
	// v0.21 world objects
	TWeakObjectPtr<class UInstancedStaticMeshComponent> ObjC;
	int32 ObjI = -1, Ore0 = 0;
	FVector ObjAt = FVector::ZeroVector, LootGround = FVector::ZeroVector;
	TWeakObjectPtr<AActor> LootA, LootB;
	int32 ChunkTries = 0;
};
