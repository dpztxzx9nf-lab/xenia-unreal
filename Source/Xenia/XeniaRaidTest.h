#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaRaidTest.generated.h"

// v0.11 automated checks (-XeniaRaidTest -XeniaBootSecs=4, standalone, -userdir isolated): the loot run (rocket launch,
// a raid, a fake launch, the portal), smoke blocking a turret, the tripwire mine, weapon-part tradeoffs, hit info,
// the death screen, the lamp, the dark, no players on the map / no tags through walls, the updater's runner path, version.
// Logs "XeniaRaidTest PASS/FAIL <check> <detail>" and "XeniaRaidTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaRaidTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaRaidTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	void Put(class AActor* A, const FVector& At);
	int32 Step = 0, Pass = 0, Fail = 0, ShotsBefore = 0, LaunchesBefore = 0;
	float T = 0.f, Wait = 0.f, HpBefore = 0.f;
	TWeakObjectPtr<class AXeniaCharacter> Dummy;
	TWeakObjectPtr<class AXeniaTurret> Turret;
	TWeakObjectPtr<class AXeniaMine> Mine;
};
