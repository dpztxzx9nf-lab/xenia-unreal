#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPhysics.generated.h"

class UStaticMeshComponent;
class UPrimitiveComponent;
class ACharacter;
class UPhysicalMaterial;

// v0.10: Chaos helpers (UE 5.8's physics solver) and loose debris.
// Planet-center gravity, ocean buoyancy and drag, budgeted server-simulated chunks.
// See docs/planet.md (physics section).
namespace XeniaPhysics
{
	constexpr int32 MaxDebris = 24;          // shared 2 vCPU host budget
	constexpr int32 MaxSpawnPerSec = 6;
	constexpr float DebrisLife = 10.f;
	constexpr float GravityCm = 980.f;

	XENIA_API FVector GravityDir(const UWorld* W, const FVector& Loc);
	XENIA_API FVector PlanetCenter(const UWorld* W);
	XENIA_API void ApplyPawnGravity(ACharacter* Who);
	// Density in g/cm^3 (water = 1): sets buoyancy by Archimedes, so stone and ore sink and wood floats.
	XENIA_API void ApplyBodyForces(UPrimitiveComponent* Body, const FVector& Loc, float Radius, float Dt, float Density = 1.f);

	// v0.10 real materials: every loose body gets a physical material (friction, restitution, density) and a
	// mass from density x volume, with near-zero artificial damping, so nothing feels floaty or like jelly.
	enum EPhysMat : uint8 { PM_Dirt, PM_Stone, PM_Ore, PM_Metal, PM_Wood, PM_Glass, PM_Crystal, NumPhysMats };
	struct FMatProps { const TCHAR* Name; float Density; float Friction; float StaticFriction; float Restitution; };
	XENIA_API const FMatProps& Props(int32 M);
	XENIA_API UPhysicalMaterial* PhysMat(int32 M);         // one shared UPhysicalMaterial per kind
	XENIA_API int32 PhysMatOfVoxel(uint8 VoxelMat);
	XENIA_API float ApplyMaterial(UPrimitiveComponent* Body, int32 M, float VolumeCm3);   // returns the mass in kg
}

// A dug chunk or loose prop. Chaos rigid body, simulated on the server, movement replicated.
UCLASS()
class XENIA_API AXeniaDebris : public AActor
{
	GENERATED_BODY()
public:
	AXeniaDebris();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	static int32 LiveCount(const UWorld* W);
	static AXeniaDebris* SpawnChunk(UWorld* W, const FVector& At, uint8 Mat, const FVector& Impulse);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(ReplicatedUsing = OnRep_Mat) uint8 Mat = 1;
	UFUNCTION() void OnRep_Mat();
	float MassKg = 0.f;   // server, from the material (test / debug)
	// v0.21: a chunk of a broken world object. It lies around for a while; walk over it to pick it up (one ore of
	// this tier), or shove it around - it is a real Chaos body.
	void MakePickup(int32 Tier);
	void MakePickupMat(uint8 Mat);
	int32 YieldTier = -1;
	int32 YieldItem = 0;
	bool IsPickup() const { return YieldItem != 0 || YieldTier >= 0; }

private:
	void ApplyLook();
	void ApplyPhysics();
	float Life = XeniaPhysics::DebrisLife;
	float Density = 2.6f;
};
