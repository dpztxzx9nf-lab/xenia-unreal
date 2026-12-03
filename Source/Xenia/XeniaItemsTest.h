#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaItemsTest.generated.h"

// v0.8 automated checks (-XeniaItemsTest, standalone, -userdir isolated): real items (starter kit, hotbar, stacking,
// backpack full), heals / shield / grenade, new-player protection, the loot capsule (everything carried drops, PvP loot, sealing
// home), Storage Crate + Gear Bench, gun magazines on hotbar swaps, the item log, RPC rate limit and admin commands.
// Logs "XeniaItemsTest PASS/FAIL <check> <detail>" and "XeniaItemsTest DONE pass=N fail=M"; -XeniaTestQuit exits afterwards.
UCLASS()
class XENIA_API AXeniaItemsTest : public AActor
{
	GENERATED_BODY()
public:
	AXeniaItemsTest();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	bool Place(class AActor* A, const FVector2D& XY);
	float Hit(class AXeniaCharacter* From, class AXeniaCharacter* To, float Amount);
	int32 CountKind(const class AXeniaCharacter* C, uint8 Kind) const;
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f, HpBefore = 0.f;
	TWeakObjectPtr<class AXeniaCharacter> Dummy;
	TWeakObjectPtr<class AXeniaBag> Bag;
};
