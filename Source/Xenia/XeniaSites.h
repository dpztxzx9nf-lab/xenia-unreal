#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaSites.generated.h"

class UInstancedStaticMeshComponent; class UPointLightComponent; class AXeniaCharacter;

// v0.18 hand-designed places. Each one is a single, clearly different set piece you can see from far away, walk into and loot:
//   0 The Marigold   - a wrecked ship on the southern sea with a pier (the pier is a dock for boats), a lantern on a broken mast
//   1 Gilder's Rest  - a small frontier town in the Ash Dunes: clinic, garage, diner, office and a water tower with a beacon
//   2 Echo Spire     - a tall black tower with a cyan beacon beside the landing, with a ramp that winds up to the top
// Built from instanced boxes with real collision, the same on the server and every client (like the Ashfall Vault), with
// loot that restocks, a discovery message, and a little life (a fire, a swinging lantern, a pulsing beacon).
UCLASS()
class XENIA_API AXeniaSite : public AActor
{
	GENERATED_BODY()
public:
	AXeniaSite();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) uint8 Kind = 0;
	UPROPERTY(Replicated) float FootDepth = 200.f;   // how far the foundation / keel reaches below the actor's origin
	UPROPERTY(Replicated) uint8 LiveGuards = 0;     // v0.19: how many posted defenders are still up (for the map)
	static constexpr int32 NumKinds = 3;
	static const TCHAR* KindName(int32 K);
	static const TCHAR* KindBlurb(int32 K);
	float Radius() const;                  // the discovery radius (cm)
	float TopHeight() const;               // the highest walkable point above the origin (cm)
	int32 LootSpawns = 0;
	int32 LootCount() const { return Loot.Num(); }
	int32 GuardCount() const;
	void AlertGuards(class AActor* Toward);
	void RefreshLiveGuards();
	void TestClearLoot();             // test only: take everything
	bool HasFound(const AXeniaCharacter* C) const { return Found.Contains(const_cast<AXeniaCharacter*>(C)); }
	static float RestockSecs;         // a picked-over place restocks after this long
	int32 NumBoxes = 0;
	FVector2D LastPlaceInfo = FVector2D::ZeroVector;   // server: (flatness, search ring) the spot was found with

	// server: place all the sites in the world (called once, after the terrain exists)
	static int32 SpawnAll(UWorld* W);
	static AXeniaSite* Find(const UWorld* W, int32 K);
	// DESIGN item 1: how far out a spot is, 0 within FarNear of the town (Gilder's Rest) up to 1 at FarFull and beyond.
	// Loot gets rarer and danger higher with it. 0 when there is no town (the menu, some tests).
	static float FarOut(const UWorld* W, const FVector& At);
	static constexpr float FarNear = 40000.f;    // 400 m
	static constexpr float FarFull = 360000.f;   // 3.6 km
private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Wall;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Tin;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Red;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glow;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	TArray<float> LightBase;
	TArray<TWeakObjectPtr<AActor>> Loot;
	TArray<TWeakObjectPtr<AXeniaCharacter>> Found;
	float LootT = 0.f, ScanT = 0.f, Anim = 0.f, SmokeT = 0.f;
	FVector FirePos = FVector::ZeroVector;
	void Build();
	void BuildWreck(); void BuildTown(); void BuildSpire();
	void BuildStreets();   // v0.24: extra free-form blocks using OSM-like street density
	void Plinth(float SX, float SY);
	void SpawnLoot();
	void SpawnGuards();
	void AddLight(const FVector& At, const FLinearColor& C, float I, float R);
	void B(UInstancedStaticMeshComponent* M, float X, float Y, float Z, float SX, float SY, float SZ, float Yaw = 0.f, float Pitch = 0.f, float Roll = 0.f);
	void Hut(float CX, float CY, float SX, float SY, float H, int32 DoorSide, float DoorW, UInstancedStaticMeshComponent* Walls, UInstancedStaticMeshComponent* RoofM);
};
