#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaTypes.h"
#include "XeniaBag.generated.h"

// The loot capsule (v0.8; the v0.7 "bag"): what you were carrying when you went down - unbanked ore, and on real items
// everything outside the insured slot 1. Glows where you fell for BagSeconds (marked on your map); walk over it to get
// it back. Killed by another player: whoever opens it takes it. Nobody comes: it seals and goes home to your
// Storage Crate. The banked base stockpile is never at risk.
UCLASS()
class XENIA_API AXeniaBag : public AActor
{
	GENERATED_BODY()
public:
	AXeniaBag();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	static constexpr float BagSeconds = 300.f;

	UPROPERTY(Replicated) int32 Ore[4] = { 0, 0, 0, 0 };
	UPROPERTY(Replicated) int32 NumGuns = 0;
	UPROPERTY(Replicated) FString OwnerName;
	UPROPERTY(Replicated) float ExpireAt = 0.f;   // server world time
	TArray<FXeniaGun> Guns;                        // server
	UPROPERTY(Replicated) TArray<FXeniaItem> Items;   // real items (v0.8; replicated in v0.10 so the open-capsule screen can list them)
	UPROPERTY(Replicated) int32 NumItems = 0;
	FString OwnerAccount;                          // server: where it goes home to when it seals
	TWeakObjectPtr<class AXeniaCharacter> Owner;   // server
	UPROPERTY(Replicated) bool bPvPDrop = false;   // the owner was killed by another player: anyone can take the ore (guns still go home)

	int32 Value() const;
	void SealAndReturn();   // nobody opened it in time: back to the owner's Storage Crate (online or not)
	void GiveItems(class AXeniaCharacter* To);
	FString Contents() const;
	// v0.10: capsules open with E (no more walk-over pickup). Ownership: your own capsule, or one from a player killed
	// by another player (PvP), can be opened by anyone allowed; a friend can TAKE ALL on yours to carry it back to you.
	bool CanTakeOne(const class AXeniaCharacter* P, FString& Why) const;
	void TakeAll(class AXeniaCharacter* P);
	void TakeOne(class AXeniaCharacter* P, int32 Index);
	bool IsEmptyNow() const;
private:
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Sack;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Knot;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Pillar;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Light;
	float T = 0.f, PickT = 1.f;
	bool bBuilt = false;
	void Build();
};
