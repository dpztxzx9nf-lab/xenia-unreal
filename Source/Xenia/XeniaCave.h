#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaCave.generated.h"

class UStaticMeshComponent; class UPointLightComponent; class UMaterialInstanceDynamic;

namespace XeniaCaves
{
	// 1 when a point is under a cave ceiling (an upward trace hits the cave mesh), else 0
	XENIA_API float CaveFactor(const UWorld* W, const FVector& P);
	// depth (cm) of a point below the terrain surface above it
	XENIA_API float DepthBelowSurface(const UWorld* W, const FVector& P);
	// true when P is in the underground layer (more than 3 m of rock or ground above it)
	inline bool Underground(const UWorld* W, const FVector& P) { return DepthBelowSurface(W, P) > 300.f; }
	// floor under a point that is inside a cave (traces down from just above it)
	XENIA_API bool CaveFloor(const UWorld* W, const FVector& P, FVector& Out);
	// index of the cave whose chambers/tunnel are closest, -1 if far from every cave
	XENIA_API int32 NearestCave(const FVector& P, float MaxDist = 4000.f);
	// spawn the local (non-replicated) crystal lights and updrafts once per world
	XENIA_API void SpawnDecor(UWorld* W);
	// local player only: dim the sky light and fog as you go underground (B = 0 outside .. 1 in a cave)
	XENIA_API void ApplyAmbience(UWorld* W, float B, float Night = 0.f, float Dark = 0.f);   // B: underground blend, Night: Rattler night (raids), Dark: real night
	// v0.11 day and night: 0 day .. 1 full night (a 48-minute day with 14 minutes of night)
	XENIA_API float DarkOf(const UWorld* W);
	extern XENIA_API float ForceDark;   // tests: >= 0 forces the darkness
	constexpr float DayLength = 2880.f, NightLength = 840.f;
}

// Local-only dressing for one cave: glowing crystal clusters with lights along the tunnels and in the chambers,
// plus the updraft vent that carries you back up a dug shaft. Spawned on every machine, never replicated.
UCLASS()
class XENIA_API AXeniaCaveDecor : public AActor
{
	GENERATED_BODY()
public:
	AXeniaCaveDecor();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	int32 CaveIndex = 0;
private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> VentMat;
	TArray<float> LightBase;
	FVector Vent = FVector::ZeroVector; float VentH = 0.f; bool bVent = false;
	TMap<TWeakObjectPtr<class ACharacter>, float> Lifted;
};

// A cracked crust over a shaft. Beam it (or shoot it) to break through to the deeper pocket.
// Reseals a few minutes after everyone has left.
UCLASS()
class XENIA_API AXeniaDigPlug : public AActor
{
	GENERATED_BODY()
public:
	AXeniaDigPlug();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) float Radius = 250.f;
	UPROPERTY(Replicated) float Health = 700.f;
	UPROPERTY(ReplicatedUsing = OnRep_Broken) bool bBroken = false;
	float MaxHealth = 700.f;
private:
	UFUNCTION() void OnRep_Broken();
	UFUNCTION(NetMulticast, Reliable) void MulticastBreak();
	UFUNCTION(NetMulticast, Unreliable) void MulticastHit();
	void Build();
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Slab;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Glints;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	float ResealT = 0.f, HitSndT = 0.f, Flash = 0.f;
	bool bBuilt = false;
};
