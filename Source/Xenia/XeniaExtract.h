#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaTypes.h"
#include "XeniaExtract.generated.h"

class AXeniaCharacter; class UStaticMeshComponent; class UPointLightComponent; class UAudioComponent; class UMaterialInstanceDynamic;

// v0.11 the loot run: you only keep what you get home. See docs/loot-run.md.
// A haul is what a player carries out: ore (carried + ore items) and everything in the backpack. The hotbar stays with you.
USTRUCT()
struct FXeniaHaul
{
	GENERATED_BODY()
	UPROPERTY() TArray<int32> Ore;
	UPROPERTY() TArray<FXeniaItem> Items;
	bool IsEmpty() const;
	int32 Value() const;
	FString Text() const;
};

namespace XeniaHaul
{
	XENIA_API FXeniaHaul Peek(const AXeniaCharacter* P);                 // what TakeFrom would take
	XENIA_API FXeniaHaul TakeFrom(AXeniaCharacter* P);                   // server: strips the haul off the player
	XENIA_API void Deliver(AXeniaCharacter* To, const FXeniaHaul& H, const FString& Msg);   // server: banked ore + items into the crate
	XENIA_API float BootSeconds(const FXeniaHaul& H, int32 Seed);         // 60..120 s (bigger hauls take longer)
	XENIA_API bool IsHumanAlive(const AXeniaCharacter* C);
	XENIA_API FVector DrySpot(UWorld* W, const FVector2D& Want, float& OutZ);   // a dry, fairly flat spot near Want (planet floor)
}

// Smoke from a smoke grenade: a thick cloud nobody (turrets included) can see through. Every machine builds the puffs.
namespace Xenia { FString TrapOwnerKey(const class AXeniaCharacter* C); }

UCLASS()
class XENIA_API AXeniaSmoke : public AActor
{
	GENERATED_BODY()
public:
	AXeniaSmoke();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	static constexpr float Life = 14.f;
	static constexpr float Radius = 600.f;
	static bool BlocksSight(const UWorld* W, const FVector& A, const FVector& B);
	static int32 NumLive(const UWorld* W);
	float Age = 0.f;
private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Puffs;
	TArray<FVector> PuffOff; TArray<float> PuffSize;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Mats;
};

// A tripwire mine: arms after 3 s, clicks, then blows on anyone but its owner (players only outside the safe zone).
UCLASS()
class XENIA_API AXeniaMine : public AActor
{
	GENERATED_BODY()
public:
	AXeniaMine();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	TWeakObjectPtr<AXeniaCharacter> Placer;
	FString PlacerKey;   // v0.15: who placed it, by account (or name offline), so it still knows its owner after a respawn or rejoin
	void SetPlacer(AXeniaCharacter* C);
	AXeniaCharacter* PlacerNow() const;   // the placer's current body, if they're in the world
	static constexpr float Trigger = 250.f;
	static constexpr float Blast = 420.f;
	static constexpr float Damage = 85.f;
	static constexpr float ArmTime = 3.f;
	float T = 0.f, FuseT = -1.f; bool bBlown = false;
	void Blow();
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UPointLightComponent> Blink;
	UFUNCTION(NetMulticast, Unreliable) void MulticastClick();
	UFUNCTION(NetMulticast, Unreliable) void MulticastBoom(FVector_NetQuantize At);
};

// A sentry turret: shoots anyone else it can see within 25 m (never through smoke) for 75 s.
UCLASS()
class XENIA_API AXeniaTurret : public AActor
{
	GENERATED_BODY()
public:
	AXeniaTurret();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	TWeakObjectPtr<AXeniaCharacter> Placer;
	FString PlacerKey;   // v0.15: who placed it, by account (or name offline), so it still knows its owner after a respawn or rejoin
	void SetPlacer(AXeniaCharacter* C);
	AXeniaCharacter* PlacerNow() const;   // the placer's current body, if they're in the world
	UPROPERTY(Replicated) float AimYaw = 0.f;
	float HP = 150.f, T = 0.f, ShotT = 0.f;
	int32 Shots = 0;
	static constexpr float Range = 2500.f;
	static constexpr float Life = 75.f;
	static constexpr float ShotDamage = 9.f;
	static constexpr float ShotEvery = 0.35f;
	AActor* PickTarget() const;
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Legs;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Barrel;
	UPROPERTY() TObjectPtr<UPointLightComponent> Eye;
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantize From, FVector_NetQuantize To);
};

UENUM()
enum class EPadPhase : uint8 { Idle, Booting, Liftoff, Abandoned };

// A rocket pad: load your haul, the engines boot for 60-120 s (loud, and the smoke column is seen from across the map),
// hold the pad until liftoff. Whoever holds the pad at liftoff gets the rocket and what's aboard.
UCLASS()
class XENIA_API AXeniaRocketPad : public AActor
{
	GENERATED_BODY()
public:
	AXeniaRocketPad();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) uint8 PadIndex = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Phase) EPadPhase Phase = EPadPhase::Idle;
	UPROPERTY(Replicated) float BootLeft = 0.f;
	UPROPERTY(Replicated) float BootTotal = 0.f;
	UPROPERTY(Replicated) FString LaunchedBy;
	UPROPERTY(Replicated) bool bContested = false;
	UPROPERTY(Replicated) float LiftT = 0.f;
	static constexpr float HoldRadius = 1500.f;
	static constexpr float UseRange = 900.f;
	static const TCHAR* PadName(int32 I);
	static FVector2D PadXY(int32 I);
	static constexpr int32 NumPads = 2;

	// server
	TWeakObjectPtr<AXeniaCharacter> Launcher;
	FXeniaHaul Cargo;
	bool bFake = false;      // never replicated: nobody can tell a decoy from a real launch
	float ContestT = 0.f, NoiseScanT = 0.f;
	TMap<TWeakObjectPtr<AXeniaCharacter>, float> StillT;
	FString Op(AXeniaCharacter* P, uint8 Which, bool& bOk);   // 0 load + launch, 1 fake launch, 2 claim an abandoned rocket
	void Resolve();
	int32 Launches = 0;
	FString LastWinner;      // tests
	int32 LastValue = 0;
	bool OnPad(const AXeniaCharacter* C) const;
	FString StatusText() const;
private:
	void Build();
	void SetBootFx(bool bOn);
	UFUNCTION() void OnRep_Phase();
	UFUNCTION(NetMulticast, Unreliable) void MulticastCamperNoise(FVector_NetQuantize At);
	UFUNCTION(NetMulticast, Unreliable) void MulticastBeep(int32 Secs);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Deck;
	UPROPERTY() TObjectPtr<USceneComponent> RocketRoot;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RocketParts;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Flame;
	UPROPERTY() TObjectPtr<UPointLightComponent> Engine;
	UPROPERTY() TObjectPtr<UPointLightComponent> DeckLight;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Puffs;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PuffMats;
	UPROPERTY() TObjectPtr<UAudioComponent> Roar;
	float FxT = 0.f, BeepAt = 0.f, LocalLift = 0.f;
	int32 LastBeep = -1;
	bool bFxOn = false;
};

// The hidden portal in the vault core: 6 s to open, then you and your haul are home. Loud when it opens.
UCLASS()
class XENIA_API AXeniaPortal : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPortal();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) float Charge = 0.f;     // 0..1 while someone opens it
	static constexpr float OpenTime = 6.f;
	static constexpr float UseRange = 300.f;
	static FVector HomeFor(const AXeniaCharacter* P);   // Step 2: your bedroll, else the town workshop (no landing any more)
	TWeakObjectPtr<AXeniaCharacter> User;
	float UserHealth = 0.f;
	int32 Uses = 0;
	FString Start(AXeniaCharacter* P, bool& bOk);
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	UFUNCTION(NetMulticast, Unreliable) void MulticastOpen(FVector_NetQuantize At);
};

// v0.12 A Sleeping Bag: your own respawn point out in the world. One per player (placing a new one moves it). Anyone can
// shoot it to pieces in PvP. Saved on the server, so it is still there after a restart.
UCLASS()
class XENIA_API AXeniaBedroll : public AActor
{
	GENERATED_BODY()
public:
	AXeniaBedroll();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	UPROPERTY(Replicated) FString OwnerName;
	FString OwnerId;                                  // server: account id (or name on a listen game)
	float HP = 80.f;
	static AXeniaBedroll* Find(const UWorld* W, const FString& Id);
	static AXeniaBedroll* Place(AXeniaCharacter* By, const FVector& At, float Yaw, FString& Why);   // server
	static void SpawnSaved(UWorld* W);                // server start: put every saved bag back
	static FString KeyOf(const AXeniaCharacter* C);
	static constexpr float MinPadDist = 5000.f;       // not on a rocket pad (no spawn-camping a launch)
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Pillow;
};

XENIA_API void XeniaBedrollSync(AXeniaCharacter* C);   // v0.12 server: refresh a player's bag marker (join / respawn)
