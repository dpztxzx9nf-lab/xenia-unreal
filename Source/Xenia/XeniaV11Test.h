#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV11Test.generated.h"

// v0.11 automated checks (-XeniaV11Test -XeniaBootSecs=4, standalone, -userdir isolated): the loot run (rocket launch,
// a raid, a fake launch, the portal), smoke blocking a turret, the tripwire mine, weapon-part tradeoffs, hit info,
// the death screen, the lamp, the dark, no players on the map / no tags through walls, the updater's runner path, version.
// Logs "XeniaV11Test PASS/FAIL <check> <detail>" and "XeniaV11Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV11Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV11Test();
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
