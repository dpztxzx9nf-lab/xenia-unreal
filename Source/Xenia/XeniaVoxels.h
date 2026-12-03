#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaSave.h"
#include "XeniaMatter.h"
#include "XeniaVoxels.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class AXeniaCharacter;

// v0.22: diggable matter in chunks. The first fully real area is around the landing.
// Server-authoritative; edits persist by area and are shared with every player.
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

	// 80 cm cells, a 102.4 x 102.4 x 32 m real area centered on the landing.
	static constexpr int32 CellCm = 80;
	static constexpr int32 SX = 128;
	static constexpr int32 SY = 128;
	static constexpr int32 SZ = 40;
	static constexpr int32 Chunk = 16;
	static constexpr int32 Area = 16;          // save tiles (cells)
	static constexpr int32 MaxDigsPerSec = 8;
	static constexpr float UpdateRange = 8000.f;
	static constexpr int32 MeshBudget = 4;

	// material ids — same numbers as XeniaMatter::EMat (kept here so existing call sites compile)
	enum : uint8 {
		Air = XeniaMatter::Air,
		Dirt = XeniaMatter::Dirt,
		Stone = XeniaMatter::Stone,
		Ferrite = XeniaMatter::Ferrite,
		Cobaltine = XeniaMatter::Cobaltine,
		Emberite = XeniaMatter::Emberite,
		Voidstone = XeniaMatter::Voidstone,
		Sand = XeniaMatter::Sand,
		Wood = XeniaMatter::Wood,
		Bedrock = XeniaMatter::Bedrock,
		Water = XeniaMatter::Water,
		Brush = XeniaMatter::Brush,
		Metal = XeniaMatter::Metal,
		Crystal = XeniaMatter::Crystal,
		NumMats = XeniaMatter::Num
	};

	static AXeniaVoxelField* Get(const UWorld* W);
	void Setup(const FVector& InOrigin, int32 InSeed);
	void SetupAroundLanding(int32 InSeed);
	void LoadSave(const FXeniaVoxelSave& S);
	void WriteSave(FXeniaVoxelSave& Out) const;

	bool TraceBeam(const FVector& Start, const FVector& Dir, float MaxDist, int32& OutIndex, FVector& OutHit, FVector& OutNormal, float& OutDist) const;
	bool ServerBeam(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, float Dt);
	bool DigIndex(int32 Index, AXeniaCharacter* Who, float Damage, bool bForce = false);

	uint8 At(int32 Index) const { return Cells.IsValidIndex(Index) ? Cells[Index] : (uint8)Air; }
	uint8 AtWorld(const FVector& W) const { const int32 I = IndexAtWorld(W); return I >= 0 ? At(I) : (uint8)Air; }
	int32 CountMat(uint8 M) const;
	int32 NumEdits() const { return Edits.Num(); }
	int32 NoiseEvents = 0;
	FVector FieldOrigin() const { return OriginRep; }
	int32 FieldSeed() const { return SeedRep; }
	int32 IndexAtWorld(const FVector& W) const;
	FVector CellCenter(int32 I) const;
	FVector FieldCenter() const;
	bool IsNear(const FVector& W, float Range) const;
	bool ContainsXY(float X, float Y) const;
	bool CompatibleSave(const FXeniaVoxelSave& S) const;
	static int32 OreTierOfVoxel(uint8 M);
	static int32 VoxelHP(uint8 M);
	static FLinearColor VoxelColor(uint8 M);

	// support: unsupported solids fall. Returns how many cells moved or dropped.
	int32 CollapseUnsupported();
	// place a solid column (for tests and ruin-like stacks). Returns the base index, or -1.
	int32 PlaceColumn(const FVector& Base, int32 Height, uint8 Mat);
	void SetCellPublic(int32 I, uint8 M) { SetCell(I, M, true); }

	// chemistry v1
	bool IgniteCell(int32 Index);
	int32 IgniteAt(const FVector& At, float Radius);
	int32 DouseAt(const FVector& At, float Radius);
	int32 BurningCount() const { return Burning.Num(); }
	bool IsBurning(int32 Index) const { return Burning.Contains(Index); }
	void AdvanceFire(float Sec);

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
	void EnsureMeshes();
	void NotifyNoise(const FVector& At, AXeniaCharacter* Who, uint8 Mat);
	void PersistSoon();
	void TickFire(float Dt);
	void HideFakeGround() const;
	int32 IXYZ(int32 X, int32 Y, int32 Z) const { return X + SX * (Y + SY * Z); }
	bool Coords(int32 I, int32& X, int32& Y, int32& Z) const;
	int32 ChunkId(int32 CX, int32 CY, int32 CZ) const;
	bool WorldToCell(const FVector& W, int32& X, int32& Y, int32& Z) const;
	int32 AreaOfIndex(int32 I) const;

	TArray<uint8> Cells;
	TMap<int32, float> CellHP;
	TMap<int32, float> Burning;   // cell -> seconds alight
	TArray<int32> DirtyChunks;
	TMap<uint32, float> DigTokens;
	int32 AppliedEdits = 0;
	float PersistT = 0.f;
	float FireT = 0.f;
	bool bGenerated = false;
	bool bHidGround = false;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> ChunkMeshes;
	UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> MatMI;
};
