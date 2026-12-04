#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWildlife.generated.h"

// v0.15 LIFE ON THE PLANET: wildlife with simple, readable behaviour.
//  - Grazers (Dunehorn, Glassback, Fen Strider) live in herds: they graze, wander, look up when you come near,
//    and the whole herd bolts from you, from gunshots and from predators.
//  - The Stalkhorn is a predator: it prowls, hunts grazers (and players outside the safe zone), eats its kill,
//    and comes for whoever shoots it. You can hear it growl before you see it.
//  - Anything you kill can be harvested (E): Raw Meat (eat it), Hide, Glass Shards and Stalkhorn Horns
//    (trade goods that bank at your plot as ore).
// The server simulates; creatures far from every player sleep. Clients smooth the replicated movement and animate.
// v0.17 THE SEA: Glintfin (silver schooling fish that skim away from boats), Lanternray (big glowing rays that glide and flee)
// and the Reefjaw (a shark: a dark fin in the water, it hunts swimmers and boat drivers and the sea's grazers).
// They are the same creature class as the land animals: same shooting, ramming, harvesting (E, also from a boat) and dormancy.
UENUM()
enum class EXeniaSpecies : uint8 { Dunehorn, Glassback, FenStrider, Stalkhorn, Glintfin, Lanternray, Reefjaw, Windkite, Gloomite, Num UMETA(Hidden) };

namespace XeniaWild
{
	struct FSpecies
	{
		const TCHAR* Name;
		bool bPredator;
		float HP, Walk, Run, Size, LegLen;
		FLinearColor Body, Belly, Accent;
		bool bGlowAccent;
		bool bSea;
		bool bSky;
		bool bCave;
	};
	XENIA_API const FSpecies& Species(EXeniaSpecies S);
	XENIA_API const TCHAR* Name(EXeniaSpecies S);
	XENIA_API float SeaOff(EXeniaSpecies S);   // how high above the waterline a sea creature rides
}

UCLASS()
class XENIA_API AXeniaCreature : public AActor
{
	GENERATED_BODY()
public:
	AXeniaCreature();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void PostNetReceiveLocationAndRotation() override;

	enum EState : uint8 { S_Graze, S_Wander, S_Alert, S_Flee, S_Hunt, S_Attack, S_Eat, S_Dead, S_Sleep };
	UPROPERTY(ReplicatedUsing = OnRep_Species) EXeniaSpecies Species = EXeniaSpecies::Dunehorn;
	UPROPERTY(Replicated) uint8 State = S_Graze;
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	UPROPERTY(Replicated) bool bHarvested = false;

	// server
	float Health = 100.f;
	int32 Herd = -1;
	FVector Home = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	FVector FleeFrom = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Prey;
	TWeakObjectPtr<AActor> Attacker;
	float StateT = 0.f, ThinkT = 0.f, AttackCd = 0.f, Speed = 0.f, GroundFix = 0.f, GroundT = 0.f, CallT = 0.f, ChaseT = 0.f, HerdSpookT = 0.f;
	int32 Bites = 0, Kills = 0;
	bool bActive = true;
	static constexpr float HarvestRange = 320.f;

	bool IsSea() const { return XeniaWild::Species(Species).bSea; }
	bool IsSky() const { return XeniaWild::Species(Species).bSky; }
	bool IsCave() const { return XeniaWild::Species(Species).bCave; }
	bool IsPredator() const { return XeniaWild::Species(Species).bPredator; }
	float Hunger = 35.f, Thirst = 20.f, Tired = 15.f;   // v0.24 needs, 0 sated .. 100 desperate
	void TickNeeds(float Dt, bool bActiveThink);
	const TCHAR* SpeciesName() const { return XeniaWild::Name(Species); }
	void Spook(const FVector& From, float Secs, bool bTellHerd);   // grazers: bolt away from From
	void Hunt(AActor* Target);                                     // predators
	void Harvest(class AXeniaCharacter* By);                       // server: give the loot
	void Die(AActor* Killer);
	void SetActive(bool b);
	float Radius() const;

private:
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<class UCapsuleComponent> Capsule;
	UPROPERTY() TObjectPtr<USceneComponent> Visual;
	UPROPERTY() TObjectPtr<USceneComponent> HeadPivot;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Legs;
	UPROPERTY() TObjectPtr<USceneComponent> TailPivot;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BodyMat;
	void Build();
	void BuildSea(class AXeniaAssetHub* Hub);
	void MoveSea(float Dt);
	void AnimateSea(float Dt);
	void ApplyShape();
	bool bBuilt = false;
	UFUNCTION() void OnRep_Species();
	UFUNCTION() void OnRep_Dead();
	void ThinkGrazer();
	void ThinkPredator();
	void MoveServer(float Dt);
	void Animate(float Dt);
	FVector PickWander() const;
	bool WetAt(const FVector& P) const;
	float FxT = 0.f, Phase = 0.f, VisSpeed = 0.f, HurtFlash = 0.f, DeadLean = 0.f, BiteAnim = 0.f;
	FVector NetTarget = FVector::ZeroVector, LastVisPos = FVector::ZeroVector; float NetYaw = 0.f; bool bHasNetTarget = false;
	UFUNCTION(NetMulticast, Unreliable) void MulticastCall(uint8 Kind);   // 0 herd call, 1 alarm, 2 growl, 3 bite
	UFUNCTION(NetMulticast, Unreliable) void MulticastHurt();
};

// Server-only: spawns the herds and predators, wakes creatures near players, hears gunshots, refills herds.
UCLASS()
class XENIA_API AXeniaWildlife : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWildlife();
	virtual void Tick(float Dt) override;
	static AXeniaWildlife* Get(const UWorld* W);
	static void SpawnAll(UWorld* W);
	void HearNoise(const FVector& At, float Radius, AActor* Source);
	void SpookHerd(int32 HerdIdx, const FVector& From, AXeniaCreature* Except);
	AXeniaCreature* SpawnOne(EXeniaSpecies S, const FVector& At, int32 HerdIdx);

	struct FHerd { EXeniaSpecies Species; FVector Home; FVector Center; int32 Want; float RespawnT; FString Where; };
	TArray<FHerd> Herds;
	TArray<TWeakObjectPtr<AXeniaCreature>> All;
	TArray<TWeakObjectPtr<class AXeniaCharacter>> Humans;    // refreshed twice a second
	int32 NumSpawned = 0, NumRespawned = 0;
	static int32 CountAlive(const UWorld* W, int32 Species = -1);
private:
	float ScanT = 0.f, HerdT = 0.f, RefillT = 0.f, SimT = 0.f;
};
