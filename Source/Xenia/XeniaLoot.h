#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaTypes.h"
#include "XeniaLoot.generated.h"

// A gun lying on the ground under a rarity-coloured light pillar. Server-rolled.
// In co-op every player gets their own drop (only relevant to its owner) - the co-op loot bonus.
UCLASS()
class XENIA_API AXeniaLootDrop : public AActor
{
	GENERATED_BODY()
public:
	AXeniaLootDrop();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Gun) FXeniaGun Gun;
	UPROPERTY(Replicated) TObjectPtr<class AXeniaCharacter> For;   // null = anyone

	// server: spawn one drop per living human (each with its own roll)
	static void DropFor(UWorld* W, const FVector& Loc, int32 MinRarity, int32 Luck, float Chance, const TCHAR* Why);
	static int32 LiveCount(UWorld* W);
private:
	UFUNCTION() void OnRep_Gun();
	void Build();
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> GunMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Pillar;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Light;
	float T = 0.f, PickT = 0.6f;
	bool bBuilt = false;
};
