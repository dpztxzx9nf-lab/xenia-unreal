#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaTypes.h"
#include "XeniaBag.generated.h"

// What you were carrying when you went down: ore you hadn't banked at your base yet and guns looted since.
// Lies where you fell under a light pillar for BagSeconds; walk over it to get everything back.
// The banked base stockpile is never at risk.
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
	TWeakObjectPtr<class AXeniaCharacter> Owner;   // server
	UPROPERTY(Replicated) bool bPvPDrop = false;   // the owner was killed by another player: anyone can take the ore (guns still go home)

	int32 Value() const;
	FString Contents() const;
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
