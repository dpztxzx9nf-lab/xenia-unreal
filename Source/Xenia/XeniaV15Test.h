#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV15Test.generated.h"

// v0.15 automated checks (-XeniaV15Test, standalone): traps keep knowing their owner after a respawn or rejoin, and
// LIFE ON THE PLANET: herds everywhere (the right species per region), grazers graze and bolt from players and
// gunshots, a Stalkhorn hunts and kills a grazer, attacks a player and turns on whoever shoots it, carcasses
// harvest into meat / hide / horn, meat heals, hide banks as ore, and far-away animals sleep.
// Logs "XeniaV15Test PASS/FAIL <check> <detail>" and "XeniaV15Test DONE pass=N fail=M".
UCLASS()
class XENIA_API AXeniaV15Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV15Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Shot = 0;
	float T = 0.f, Wait = 0.f, PollT = 0.f, HpBefore = 0.f, DistBefore = 0.f;
	bool bHunted = false;
	FVector TrapSpot = FVector::ZeroVector, FleeP = FVector::ZeroVector;
	TArray<FVector> Before;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	TWeakObjectPtr<class AXeniaCharacter> Dummy;
	TWeakObjectPtr<class AXeniaTurret> Turret;
	TWeakObjectPtr<class AXeniaMine> Mine;
	TWeakObjectPtr<class AXeniaCreature> Pred, Prey;
};
