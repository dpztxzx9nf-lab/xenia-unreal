#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPlanet.generated.h"

class UProceduralMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

// Step 1: Curved planetary shell + real water + procedural biome props.
// All ground, caves, ore, water, and biomes come deterministically from XeniaWorld rules.
// No baked landing slice, no hardcoded coastlines, no hand-placed POIs.
UCLASS()
class XENIA_API AXeniaPlanet : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPlanet();
	virtual void BeginPlay() override;

	static AXeniaPlanet* Get(const UWorld* W);

	static constexpr float RadiusCm = 6400000.f;  // 64 km radius curved planet
	static constexpr float SeaLevelCm = 40.f;     // water surface datum at origin
	static constexpr float WadeDepth = 70.f;
	static constexpr float SwimDepth = 110.f;

	FVector PlanetCenter() const { return FVector(0.f, 0.f, -RadiusCm); }
	float SphereZ(float X, float Y, float Height) const { return SphereZAt(X, Y, Height); }
	static float SphereZAt(float X, float Y, float Height);   // pure: safe on any thread
	float SeaZ(float X, float Y) const { return SphereZ(X, Y, SeaLevelCm); }
	float LandZ(float X, float Y) const;
	float FloorZ(float X, float Y) const;
	float GroundZ(float X, float Y) const;
	bool ColumnHasWater(float X, float Y) const;
	float WaterDepthAt(const FVector& P) const;
	bool IsInWater(const FVector& P) const { return WaterDepthAt(P) > 1.f; }
	void RefreshWater();

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> WaterMesh;
	UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Landmarks;
	int32 LandmarkCount = 0;

	// Dry, walkable procedural spot near XY (searches outward)
	FVector DryLandNear(const FVector2D& XY, float MinAboveSea = 150.f) const;

private:
	void BuildAll();
	void BuildLandmarks();
	void BuildFlora();
	void BuildWater();
	void ApplyMat(UProceduralMeshComponent* Mesh, const FLinearColor& C, bool bGlow);

	int32 VertCount = 0;
};
