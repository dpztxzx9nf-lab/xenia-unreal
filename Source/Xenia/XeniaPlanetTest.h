#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPlanetTest.generated.h"

// v0.10 automated checks (-XeniaPlanetTest, standalone, -userdir isolated): curved planet and horizon,
// ocean (depth, wade, upright swim), first-hour POIs (ruin loot, mountain pass, mesa shaft), version.
// Logs "XeniaPlanetTest PASS/FAIL <check> <detail>" and "XeniaPlanetTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaPlanetTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPlanetTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	// epic biomes: -XeniaShots tours one spot deep in each biome and saves a screenshot of it
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	TArray<FVector> ShotAt, ShotLook; TArray<FString> ShotName; TArray<bool> ShotNight; int32 ShotI = 0;
};
