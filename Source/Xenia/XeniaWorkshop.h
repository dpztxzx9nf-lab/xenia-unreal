#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWorkshop.generated.h"

class UInstancedStaticMeshComponent; class UPointLightComponent; class AXeniaCharacter; class AXeniaPiece;

// v0.20: a public workshop you can walk up to without claiming a plot. One at the landing, one at
// Gilder's Rest. Each has a Workbench, a Weapon bench and a Storage Crate under a tin lean-to, in
// the same outline style as the v0.14 world. Bring loot, craft something better, stash the rest.
UCLASS()
class XENIA_API AXeniaWorkshop : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWorkshop();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) uint8 Kind = 0;   // 0 landing, 1 Gilder's Rest
	int32 NumBoxes = 0;
	static constexpr int32 NumKinds = 2;
	static const TCHAR* KindName(int32 K);
	static const TCHAR* KindBlurb(int32 K);
	static AXeniaWorkshop* Find(const UWorld* W, int32 K);
	static int32 SpawnAll(UWorld* W);
	int32 StationCount() const;
	AXeniaPiece* StationOf(uint8 Type) const;
private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Wall;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Tin;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glow;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	TArray<float> LightBase;
	TArray<TWeakObjectPtr<AXeniaCharacter>> Found;
	float ScanT = 0.f, Anim = 0.f;
	void Build();
	void SpawnStations();
};
