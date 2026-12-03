#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWorkshopTest.generated.h"

// v0.20 automated checks (-XeniaWorkshopTest): public workshops at the landing and at Gilder's Rest.
// Each has a Workbench, a Weapon bench and a Storage Crate. You can craft a better gun without
// claiming a plot, stash extras, take them back at the other workshop, and bank carried ore
// at the station. Logs "XeniaWorkshopTest PASS/FAIL <check> <detail>" and DONE.
UCLASS()
class XENIA_API AXeniaWorkshopTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWorkshopTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, StoreSlot = -1, BankBefore = 0;
	float T = 0.f, Wait = 0.f;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
};
