#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaOreNode.generated.h"

class UStaticMeshComponent; class UMaterialInstanceDynamic; class UPointLightComponent;

// Rock with glowing crystals. Shoot it or beam it to mine ore; regrows after a while.
UCLASS()
class XENIA_API AXeniaOreNode : public AActor
{
	GENERATED_BODY()
public:
	AXeniaOreNode();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) FLinearColor Tint = FLinearColor(0.1f, 0.9f, 1.0f);
	UPROPERTY(Replicated) int32 Seed = 0;
	UPROPERTY(Replicated) uint8 Tier = 0;   // Xenia::OreName: deeper = rarer
	bool IsDepleted() const { return bDepleted; }
private:
	UPROPERTY(Replicated) float Health = 300.f;
	UPROPERTY(ReplicatedUsing = OnRep_Depleted) bool bDepleted = false;
	UFUNCTION() void OnRep_Depleted();
	UFUNCTION(NetMulticast, Unreliable) void MulticastHit();
	UFUNCTION(NetMulticast, Reliable) void MulticastCrack();
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rock;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Crystals;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CrystalMat;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	TArray<FVector> BaseScale;
	float MaxHealth = 300.f, Bank = 0.f, Flash = 0.f, RegrowT = 0.f, HitSndT = 0.f;
};
