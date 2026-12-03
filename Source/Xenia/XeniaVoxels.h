#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaSave.h"
#include "XeniaVoxels.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class AXeniaCharacter;

// v0.9 starter dig site: a server-authoritative voxel mesa you mine with the beam.
// Edits are saved with the world and shared with every player. A full Voxel Plugin
// world is queued as polish (see docs/voxels.md).
UCLASS()
class XENIA_API AXeniaVoxelField : public AActor
{
	GENERATED_BODY()
public:
	AXeniaVoxelField();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	// world X/Y cells, Z up. 80 cm cells, a 32 x 32 x 19 m mesa.
	static constexpr int32 CellCm = 80;
	static constexpr int32 SX = 40;
	static constexpr int32 SY = 40;
	static constexpr int32 SZ = 24;
	static constexpr int32 Chunk = 16;
	static constexpr int32 MaxDigsPerSec = 8;
	static constexpr float UpdateRange = 8000.f;
	static constexpr int32 MeshBudget = 2;

	enum : uint8 { Air = 0, Dirt, Stone, Ferrite, Cobaltine, Emberite, Voidstone, NumMats };

	static AXeniaVoxelField* Get(const UWorld* W);
	void Setup(const FVector& InOrigin, int32 InSeed);
	void LoadSave(const FXeniaVoxelSave& S);
	void WriteSave(FXeniaVoxelSave& Out) const;

	bool TraceBeam(const FVector& Start, const FVector& Dir, float MaxDist, int32& OutIndex, FVector& OutHit, FVector& OutNormal, float& OutDist) const;
	bool ServerBeam(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, float Dt);
	bool DigIndex(int32 Index, AXeniaCharacter* Who, float Damage, bool bForce = false);

	uint8 At(int32 Index) const { return Cells.IsValidIndex(Index) ? Cells[Index] : (uint8)Air; }
	int32 CountMat(uint8 M) const;
	int32 NumEdits() const { return Edits.Num(); }
	int32 NoiseEvents = 0;
	FVector FieldOrigin() const { return OriginRep; }
	int32 FieldSeed() const { return SeedRep; }
	int32 IndexAtWorld(const FVector& W) const;
	FVector CellCenter(int32 I) const;
	FVector FieldCenter() const;
	bool IsNear(const FVector& W, float Range) const;
	static int32 OreTierOfVoxel(uint8 M);
	static int32 VoxelHP(uint8 M);
	static FLinearColor VoxelColor(uint8 M);

private:
	UPROPERTY(ReplicatedUsing = OnRep_Placed) uint8 bPlaced = 0;
	UPROPERTY(Replicated) int32 SeedRep = 0;
	UPROPERTY(Replicated) FVector OriginRep = FVector::ZeroVector;
	UPROPERTY(ReplicatedUsing = OnRep_Edits) TArray<FXeniaVoxelEdit> Edits;
	UFUNCTION() void OnRep_Placed();
	UFUNCTION() void OnRep_Edits();
	UFUNCTION(NetMulticast, Reliable) void MulticastCell(int32 Index, uint8 Mat);

	void Generate();
	void ApplyEditsFrom(int32 Start);
	void SetCell(int32 I, uint8 M, bool bRecord);
	void MarkChunkDirty(int32 I);
	void RemeshDirty(int32 Budget);
	void RemeshChunk(int32 CX, int32 CY, int32 CZ);
	void NotifyNoise(const FVector& At, AXeniaCharacter* Who, uint8 Mat);
	void PersistSoon();
	void BuildBeacon();
	int32 IXYZ(int32 X, int32 Y, int32 Z) const { return X + SX * (Y + SY * Z); }
	bool Coords(int32 I, int32& X, int32& Y, int32& Z) const;
	int32 ChunkId(int32 CX, int32 CY, int32 CZ) const;
	bool WorldToCell(const FVector& W, int32& X, int32& Y, int32& Z) const;

	TArray<uint8> Cells;
	TMap<int32, float> CellHP;
	TArray<int32> DirtyChunks;
	TMap<uint32, float> DigTokens;
	int32 AppliedEdits = 0;
	float PersistT = 0.f;
	bool bGenerated = false;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> ChunkMeshes;
	UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> MatMI;
};
