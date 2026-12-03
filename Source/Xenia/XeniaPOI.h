#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPOI.generated.h"

class UInstancedStaticMeshComponent; class UPointLightComponent; class AXeniaPortal;

// v0.11 points of interest. Everything is built from instanced cubes (one draw call per material, real collision),
// the same on the server and every client, so there are no assets to cook.
namespace XeniaKit
{
	// add a box (centre, full size, rotation) as an instance
	XENIA_API void Box(UInstancedStaticMeshComponent* M, const FVector& C, const FVector& Size, const FRotator& R = FRotator::ZeroRotator);
	// a straight ramp from A (bottom) to B (top), Width wide
	XENIA_API void Ramp(UInstancedStaticMeshComponent* M, const FVector& A, const FVector& B, float Width);
	XENIA_API UInstancedStaticMeshComponent* MakeIsm(AActor* Owner, const TCHAR* Name, const FLinearColor& Col, bool bGlow, bool bCollide);
}

// The hero point of interest: the Ashfall Vault. Two floors, a stair, a secret crawl duct and a floor hatch into the
// vault core, four ways out (front door, back door, upper windows, the duct) and the hidden portal in the core.
UCLASS()
class XENIA_API AXeniaVault : public AActor
{
	GENERATED_BODY()
public:
	AXeniaVault();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	static AXeniaVault* Get(const UWorld* W);
	static constexpr float HalfX = 2000.f;
	static constexpr float HalfY = 1500.f;
	static constexpr float FloorH = 450.f;
	static constexpr float Wall = 40.f;
	FVector CoreCenter() const;          // world
	FVector DuctMouth() const;           // world: the outside end of the secret duct
	TArray<FVector> Exits() const;       // world: front door, back door, duct, upper window
	int32 NumBoxes() const;
	int32 LootSpawns = 0;
	TWeakObjectPtr<AXeniaPortal> Portal;
private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Stone;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Metal;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Trim;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	TArray<TWeakObjectPtr<AActor>> Loot;
	float LootT = 0.f;
	void Build();
	void SpawnLoot();
};

// The modular kit for the smaller ruins scattered over the map (four shapes, one loot drop each).
UCLASS()
class XENIA_API AXeniaRuinKit : public AActor
{
	GENERATED_BODY()
public:
	AXeniaRuinKit();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) uint8 Kind = 0;   // 0 gatehouse, 1 collapsed hall, 2 watch post, 3 sunken court
	static constexpr int32 NumKinds = 4;
	static const TCHAR* KindName(int32 K);
private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Stone;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Trim;
	void Build();
};
