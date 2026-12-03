#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPlanet.generated.h"

class UProceduralMeshComponent;

// v0.10: a spherical-cap home world around the existing Z-up landing patch.
// The sphere's centre sits RadiusCm under the origin, so the tangent there is still Z-up.
// See docs/planet.md.
UCLASS()
class XENIA_API AXeniaPlanet : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPlanet();
	virtual void BeginPlay() override;

	static AXeniaPlanet* Get(const UWorld* W);

	// 16 km first radius (path to ~64 km is in docs/planet.md)
	static constexpr float RadiusCm = 1600000.f;
	static constexpr float SeaLevelCm = 40.f;     // water surface height at the origin
	static constexpr float CoastY = -4000.f;      // coastline, south of the landing site
	static constexpr float BeachWidth = 800.f;
	static constexpr float BasinDepth = 550.f;    // how far the near seabed drops
	static constexpr float InnerFlat = 15000.f;   // existing slice stays in charge inside this radius
	static constexpr float CapRange = 280000.f;   // far ring of the curved cap (2.8 km)
	static constexpr float WadeDepth = 70.f;
	static constexpr float SwimDepth = 110.f;

	// first-hour places (world XY, cm)
	static FVector2D RuinXY() { return FVector2D(-8000.f, -6000.f); }   // v0.10: the deepest real water in the southern lagoon of the slice
	static FVector2D PassXY() { return FVector2D(200.f, 10000.f); }
	static FVector MesaMouth() { return FVector(4800.f, 150.f, 40.f); }
	static const TCHAR* MesaName() { return TEXT("Mesa Shaft"); }

	FVector PlanetCenter() const { return FVector(0.f, 0.f, -RadiusCm); }
	float SphereZ(float X, float Y, float Height) const;
	float SeaZ(float X, float Y) const { return SphereZ(X, Y, SeaLevelCm); }
	float LandZ(float X, float Y) const;
	float FloorZ(float X, float Y) const;   // what you actually stand on (the baked slice terrain where it is, else the planet)
	float WaterDepthAt(const FVector& P) const;
	bool IsInWater(const FVector& P) const { return WaterDepthAt(P) > 1.f; }
	FVector RuinLootAt() const { return RuinLoot; }
	FVector PassCenter() const { return PassAt; }
	FVector ShaftMouth() const { return ShaftMouthAt; }
	bool IsInShaft(const FVector& P) const;

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> LandMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> WaterMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> BasinMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> PassMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> ShaftMesh;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> RuinMesh;

private:
	void BuildAll();
	void BuildCap();
	void BuildWater();
	void BuildBasin();
	void BuildPass();
	void BuildShaft();
	void BuildRuin();
	void SpawnRuinLoot();
	void ApplyMat(UProceduralMeshComponent* Mesh, const FLinearColor& C, bool bGlow);

	FVector RuinLoot = FVector::ZeroVector;
	FVector PassAt = FVector::ZeroVector;
	FVector ShaftMouthAt = FVector::ZeroVector;
	int32 VertCount = 0;
};
