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
	bool IsSettled() const;
	AXeniaLootDrop();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Gun) FXeniaGun Gun;
	UPROPERTY(Replicated) TObjectPtr<class AXeniaCharacter> For;   // null = anyone
	UPROPERTY(ReplicatedUsing = OnRep_Gun) uint8 ItemKind = 0;      // v0.8: 0 = the gun above, else a Xenia::EItem (heal / gadget)
	UPROPERTY(Replicated) int32 ItemCount = 1;
	FXeniaItem Full;   // server: a player-dropped item keeps everything (gun roll, attachment, magazine, uid)

	// server: spawn one drop per living human (each with its own roll)
	static void DropFor(UWorld* W, const FVector& Loc, int32 MinRarity, int32 Luck, float Chance, const TCHAR* Why);
	static int32 LiveCount(UWorld* W);
	// v0.8: heals and gadgets drop too (only for players on real items). Chance per player.
	static void DropItemFor(UWorld* W, const FVector& Loc, float Chance, const TCHAR* Why);
	// DESIGN item 1: rarer loot farther from town (Far from AXeniaSite::FarOut): raises the rarity floor and adds luck
	static void FarRoll(float FarK, int32& MinRarity, int32& Luck) { MinRarity = FMath::Max(MinRarity, FMath::FloorToInt(FarK * 2.f + 0.25f)); Luck += FMath::RoundToInt(FarK * 3.f); }
	bool IsTickAsleep() const { return !IsActorTickEnabled(); }
	void ScanOverlaps();   // pickup from current overlaps (also used after a teleport in tests)
	void TryPickup(class AXeniaCharacter* P);   // v0.23: public, the player's proximity scan calls it
private:
	UFUNCTION() void OnRep_Gun();
	void Build();
	UFUNCTION() void OnBodyOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);
	UPROPERTY() TObjectPtr<class UBoxComponent> Body;
	UPROPERTY() TObjectPtr<USceneComponent> Pivot;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> GunMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Pillar;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Light;
	float T = 0.f, PickT = 0.6f, StillT = 0.f;
	bool bBuilt = false;
	bool bAwaitGround = false;   // lean server: no ground built under it yet, so it waits frozen instead of falling through
};
