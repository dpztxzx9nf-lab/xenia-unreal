#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaMatterTest.generated.h"

// v0.22 per-system checks for matter, support, fire, water, persistence and free-form building (-XeniaMatterTest).
// Logs "XeniaMatterTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaMatterTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaMatterTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float Wait = 0.f;
	int64 HoleI = -1, WallBase = -1, WallTop = -1, BrushI = -1, WoodI = -1;
	uint8 HoleWas = 0;
	// building: free-form placement, support, fire on pieces
	TWeakObjectPtr<class AXeniaPiece> F1, W1, W2, W3;
	float W3HP = 0.f;
	FVector GroundAt(const FVector& XY) const;
};

// v0.22 visual check (-XeniaMatterShots, with -RenderOffscreen): stages digging, a wall collapse, fire spreading to a
// wooden wall and a water flask putting it out, free-form building and a cave, and takes a HighResShot of each.
UCLASS()
class XENIA_API AXeniaMatterShots : public AActor
{
	GENERATED_BODY()
public:
	AXeniaMatterShots();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void View(const FVector& From, const FVector& To, float Fov = 75.f);
	void Shot(const TCHAR* Name);
	FVector Ground(float X, float Y) const;
	int32 Step = 0;
	float Wait = 0.f;
	FVector A = FVector::ZeroVector, B = FVector::ZeroVector;
	TArray<int64> Cells;
	TWeakObjectPtr<class AXeniaPiece> Wall;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
};
