#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaCaveTest.generated.h"

// -XeniaCaveTest: walks into a real procedural cave on foot. Searches outward from the landing for a cave mouth in the
// matter field, finds a walkable path (floor + headroom, through air cells) from open sky to a covered spot at least 8 m
// under the land, walks it with ordinary movement input (no teleports after the start), checks the game knows it is
// underground, mines the cave wall, then walks back out to the sky.
// Logs "XeniaCaveTest PASS/FAIL <check> <detail>" and "XeniaCaveTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaCaveTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaCaveTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	bool SearchSome(int32 Budget);              // look at a few more columns for a cave mouth; true when a path was found
	bool PathFrom(const FVector& Mouth);        // walkable path from open sky down into the cave under Mouth
	bool Follow(const TArray<FVector>& Pts, float Dt, int32& Idx);   // steer along the points; true at the end
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f, StepT = 0.f, StuckT = 0.f, TraceT = 0.f;
	bool bSettling = false, bReachedGoal = false;
	FVector StuckFrom = FVector::ZeroVector;
	float SearchR = 0.f, SearchA = 0.f;
	int32 Columns = 0, Mouths = 0;
	TArray<FVector> Path;   // feet positions, sky first
	TArray<FVector> Back;
	int32 Wp = 0;
	FVector Goal = FVector::ZeroVector, Start = FVector::ZeroVector;
	int64 WallCell = -1;
	bool bFeetCell = false;
	float MaxShove = 0.f;
	bool bThin = false;                         // a one-cell-thick cave floor with open air under it, seen next to the path
	FVector ThinFloor = FVector::ZeroVector;
	int32 EditsBefore = 0, YieldBefore = 0;
};
