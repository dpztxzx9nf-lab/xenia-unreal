#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWorld.h"
#include "XeniaFlora.generated.h"

class UHierarchicalInstancedStaticMeshComponent; class UMaterialInstanceDynamic; class UStaticMesh;

// Epic biomes (December 5, 2026): the plants of each biome, streamed in 128 m tiles around the local view and the
// players so the world can be dense (a jungle you push through, not a sphere every 130 m) without building the whole
// planet's plants at once. Every machine builds the same tiles from the same seeded rules; each plant is a real
// world object (UXeniaObjects): you can cut it, burn it and gather from it, and what is gone stays gone when the tile
// is built again. A plant made of two parts (trunk and canopy, stalk and cap) loses both together.
UCLASS()
class XENIA_API AXeniaFlora : public AActor
{
	GENERATED_BODY()
public:
	AXeniaFlora();
	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	static AXeniaFlora* Get(const UWorld* W);

	static constexpr float CellCm = 12800.f;   // one tile, 128 m
	// one kind of plant: up to two parts with matching instances (part 1 rides along with part 0)
	enum EPart : uint8 { M_Sphere, M_Cylinder, M_Cone, M_Cube, M_Crystal, M_Rock };
	struct FKind
	{
		const TCHAR* Name;
		uint8 ObjKind;             // XeniaObj::EKind of the gatherable part
		bool bBlock;               // people walk into it (trunks, stalks) or through it (ferns, reeds)
		uint8 Mesh0, Mesh1;        // Mesh1 == 255: one part
		FLinearColor Col0, Col1;
		float Glow0, Glow1;        // > 0: the part glows (emissive strength)
		float Cull;                // cm
	};
	struct FSpawn { int32 Kind; float Chance; };

	// tests and logs
	int32 NumCells() const { return Cells.Num(); }
	int32 NumInstances() const;
	int32 CountNear(const FVector& At, float R, uint8 ObjKind = 255) const;   // plants (gatherable parts) within R
	void BuildAround(const FVector& At, float R);   // build every tile within R now (tests, spawn)
	static const FKind& KindInfo(int32 K);
	static int32 NumKinds();
	static void SpawnsFor(EXeniaBiome B, TArray<FSpawn>& Out);

private:
	struct FCell { TArray<UHierarchicalInstancedStaticMeshComponent*> Parts; };
	TMap<FIntPoint, FCell> Cells;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Mats;   // one per kind and part
	TArray<UMaterialInstanceDynamic*> MatOf;                         // [kind * 2 + part]
	float ScanT = 0.f;
	bool bLeanServer = false;
	bool MakeMats();   // false until the asset hub is up (no tile is built before then)
	UStaticMesh* MeshOf(uint8 M) const;
	void BuildCell(const FIntPoint& C);
	void FreeCell(const FIntPoint& C);
	void Want(const FVector& At, float R, TSet<FIntPoint>& Out) const;
};
