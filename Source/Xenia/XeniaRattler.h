#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "XeniaRattler.generated.h"

class UStaticMeshComponent; class UMaterialInstanceDynamic; class UPointLightComponent;

// Six-legged critter with an armored carapace, crystal spines and a glowing rattle tail.
// Paths around rocks on the navmesh, lunges and bites.
UCLASS()
class XENIA_API AXeniaRattler : public ACharacter
{
	GENERATED_BODY()
public:
	AXeniaRattler();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	float Health = 90.f;
	UPROPERTY(Replicated) bool bChasing = false;
private:
	UFUNCTION(NetMulticast, Unreliable) void MulticastHurt();
	UFUNCTION(NetMulticast, Reliable) void MulticastDie();
	UFUNCTION(NetMulticast, Unreliable) void MulticastBite();
	class AXeniaCharacter* PickTarget(float& OutDist) const;
	UStaticMeshComponent* Part(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Loc, const FVector& Scale, const FRotator& Rot, UMaterialInterface* Mat);
	void Chase(class AXeniaCharacter* P, float Dist, float Dt);

	UPROPERTY() TObjectPtr<USceneComponent> Visual;
	UPROPERTY() TObjectPtr<class UNavigationInvokerComponent> NavInvoker;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Hips;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Tail;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BodyMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMat;
	TArray<float> HipYaw;

	float Phase = 0.f, AttackCd = 0.f, Flash = 0.f, WanderT = 0.f, Lunge = 0.f, RepathT = 0.f, HurtSndT = 0.f;
	FVector WanderDir = FVector::ForwardVector;
	bool bBuilt = false, bAggro = false, bDirect = false;
};
