#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaCamp.generated.h"

class AXeniaRattler; class AXeniaCharacter;

// A Rattler camp: a nest ringed with rocks (real cover), an Alpha and its pack.
// Server-side director: wakes the pack (proximity, gunfire, getting hurt), hands out roles
// (spitters take cover, half the biters flank), breaks the pack when the Alpha dies,
// pays out loot, and repopulates a cleared camp after a while.
UCLASS()
class XENIA_API AXeniaCamp : public AActor
{
	GENERATED_BODY()
public:
	AXeniaCamp();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) int32 CampIndex = 0;
	UPROPERTY(Replicated) bool bCleared = false;
	UPROPERTY(Replicated) bool bAlert = false;
	UPROPERTY(Replicated) bool bLeaderDead = false;
	UPROPERTY(Replicated) uint8 Alive = 0;

	void OnMemberHurt(AXeniaRattler* R, AXeniaCharacter* By);
	void OnMemberDied(AXeniaRattler* R, AXeniaCharacter* By);
	void HearNoise(const FVector& Loc, float Radius, AActor* Source);
	void Alert(AActor* Toward, const TCHAR* Why);
	bool CaveCanSee(const AActor* A) const;
	FVector Center() const { return GetActorLocation(); }
private:
	void BuildProps();
	void Populate();
	AXeniaRattler* SpawnMember(int32 Kind, const FVector2D& Offset);
	TArray<TWeakObjectPtr<AXeniaRattler>> Members;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Props;
	UPROPERTY() TObjectPtr<class UPointLightComponent> NestLight;
	float RespawnT = 0.f, ScanT = 0.f, PopulateT = 1.5f;
	bool bPropsBuilt = false;
	int32 PopHumans = 1;
};
