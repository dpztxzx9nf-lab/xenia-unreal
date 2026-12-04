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

	// v0.23: the whole walkable world (a 5 km radius) is real matter in 80 cm cells. Cells are made on demand from the
	// generated ground; only chunks someone changed are stored. Near a player the ground is full cell meshes; farther
	// out it is a lighter surface built from the same heights (with collision), so nothing anywhere is painted on.
	static constexpr int32 CellCm = 80;
	static constexpr int32 Chunk = 32;
	static constexpr int32 NCX = 391;
	static constexpr int32 NCY = 391;
	static constexpr int32 NCZ = 24;
	static constexpr int32 SX = NCX * Chunk;   // 12512 cells = 10 km
	static constexpr int32 SY = NCY * Chunk;
	static constexpr int32 SZ = NCZ * Chunk;   // 768 cells = 614 m
	static constexpr float OX = -500040.f;   // the old landing cells land on whole cells
	static constexpr float OY = -500040.f;
	static constexpr float OZ = -30000.f;   // the old landing cells land on whole cells
	static constexpr int32 CoreCells = 375;     // the old landing square (its baked heights are sampled once)
	static constexpr float DetailRange = 14000.f;   // full cell meshes within this of a player
	static constexpr float FineRange = 65000.f;     // the 3.2 m stand-in surface within this of the view
	static constexpr float PawnRange = 15000.f;     // on the server: the 3.2 m surface around every creature
	static constexpr int32 Tile = 4;            // stand-in tiles: 4 x 4 chunk columns (102 m)
	static constexpr int32 SuperN = 8;          // far surface: 8 x 8 tiles (819 m)
	static constexpr int32 FloodLimit = 6000;   // a piece bigger than this that still touches the rest counts as held up
	static constexpr int32 Area = 16;          // save tiles (cells)
	static constexpr int32 MaxDigsPerSec = 8;
	static constexpr float UpdateRange = 8000.f;
	static constexpr int32 MeshBudget = 2;
	using FCell = int64;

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

	bool TraceBeam(const FVector& Start, const FVector& Dir, float MaxDist, FCell& OutIndex, FVector& OutHit, FVector& OutNormal, float& OutDist) const;
	bool ServerBeam(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, float Dt);
	bool DigIndex(FCell Index, AXeniaCharacter* Who, float Damage, bool bForce = false);
	// v0.25 plasma fusing arc: melt mined material into the air cell in front of the face the arc touches.
	// Real rules: stone fuses into glassy slag (stone), Ferrite into solid metal-ore; wood only chars, so it never fuses.
	// A fused cell needs support: something solid under it within a few cells, or it is resting on the face it was fused to from above.
	bool ServerFuse(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, FVector& OutAt, FString& OutWhy);
	bool FuseAt(FCell Target, uint8 Mat, FString& OutWhy, bool bCheckPawns = true);
	static constexpr int32 FuseSpan = 5;   // cells of overhang a fused cell can bridge before it needs a column under it

	uint8 At(FCell Index) const { return CellAt(Index); }
	uint8 CellAt(FCell Index) const;
	bool IsReady() const { return bGenerated; }
	bool IsCell(FCell I) const { return bGenerated && I >= 0 && I < (FCell)SX * SY * SZ; }
	/** Tests and tools: the first cell (top down, nearest column first) within R cells of At that matches. -1 if none. */
	FCell FindNear(const FVector& At, int32 R, TFunctionRef<bool(uint8)> Pred) const;
	int32 LoadedChunks() const;
	int32 LoadedColumns() const { int32 N = 0; for (uint8 B : ColLoaded) N += B ? 1 : 0; return N; }
	int32 FineTiles() const { int32 N = 0; for (uint8 B : TileFine) N += B ? 1 : 0; return N; }
	uint8 AtWorld(const FVector& W) const { const FCell I = IndexAtWorld(W); return I >= 0 ? At(I) : (uint8)Air; }
	// counts in the old landing square (the whole world is too big to count)
	int32 CountMat(uint8 M) const;
	int32 NumEdits() const { return Edits.Num(); }
	int32 NoiseEvents = 0;
	FVector FieldOrigin() const { return FVector(OX, OY, OZ); }
	int32 FieldSeed() const { return SeedRep; }
	FCell IndexAtWorld(const FVector& W) const;
	FCell IXYZ(int32 X, int32 Y, int32 Z) const { return (FCell)X + (FCell)SX * ((FCell)Y + (FCell)SY * (FCell)Z); }
	bool Coords(FCell I, int32& X, int32& Y, int32& Z) const;
	bool WorldToCell(const FVector& W, int32& X, int32& Y, int32& Z) const;
	FVector CellCenter(FCell I) const;
	FVector FieldCenter() const;
	bool IsNear(const FVector& W, float Range) const;
	bool ContainsXY(float X, float Y) const;
	bool CompatibleSave(const FXeniaVoxelSave& S) const;
	static int32 OreTierOfVoxel(uint8 M);
	static int32 VoxelHP(uint8 M);
	static FLinearColor VoxelColor(uint8 M);
	// the generated ground height (world Z) at a world point: valid everywhere, before any mesh exists
	float SurfaceZ(float X, float Y) const;

	// support: after a cell goes, any piece no longer joined to the ground falls (small ones as real physics chunks).
	int32 CollapseAround(FCell Index);
	int32 CollapseUnsupported() const { return LastFell; }   // cells that fell after the last change
	int32 LastFell = 0;
	int32 FusedCells = 0;   // v0.25: cells laid by the fusing arc this session (tests, logs)
	// the ground height (world Z) the field was generated with at X,Y
	float GroundZAt(float X, float Y) const { return SurfaceZ(X, Y); }
	// place a solid column (for tests and ruin-like stacks). Returns the base index, or -1.
	FCell PlaceColumn(const FVector& Base, int32 Height, uint8 Mat);
	void SetCellPublic(FCell I, uint8 M) { SetCell(I, M, true); }
	// make sure the full meshes around a point exist now (spawns, teleports)
	void EnsureLoadedAround(const FVector& At, float Range);

	// chemistry v1
	bool IgniteCell(FCell Index);
	int32 IgniteAt(const FVector& At, float Radius);
	int32 DouseAt(const FVector& At, float Radius);
	int32 BurningCount() const { return Burning.Num(); }
	bool IsBurning(FCell Index) const { return Burning.Contains(Index); }
	void AdvanceFire(float Sec);
	// fire you can see: burning cells, objects and base pieces, gathered by the server
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> FirePts;
	UFUNCTION(NetMulticast, Unreliable) void MulticastSplash(FVector_NetQuantize At);

private:
	UPROPERTY(ReplicatedUsing = OnRep_Placed) uint8 bPlaced = 0;
	UPROPERTY(Replicated) int32 SeedRep = 0;
	UPROPERTY(Replicated) FVector OriginRep = FVector::ZeroVector;
	UPROPERTY(ReplicatedUsing = OnRep_Edits) TArray<FXeniaVoxelEdit> Edits;
	UFUNCTION() void OnRep_Placed();
	UFUNCTION() void OnRep_Edits();
	UFUNCTION(NetMulticast, Reliable) void MulticastCell(int64 Index, uint8 Mat);

	void Generate();
	void ApplyEditsFrom(int32 Start);
	void SetCell(FCell I, uint8 M, bool bRecord);
	void MarkChunkDirty(FCell I);
	void RemeshDirty(int32 Budget);
	void RemeshChunk(int32 CX, int32 CY, int32 CZ);
	void NotifyNoise(const FVector& At, AXeniaCharacter* Who, uint8 Mat);
	void PersistSoon();
	void TickFire(float Dt);
	void GatherFire(float Dt);
	void TickFireVisual(float Dt);
	float GatherT = 0.f, FlickT = 0.f, SmokeT = 0.f;
	// flame pieces are plain mesh components: the glow material is not set up for instanced meshes
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> FlameParts;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> FireLights;
	void HideFakeGround() const;
	int32 ChunkId(int32 CX, int32 CY, int32 CZ) const;
	int32 AreaOfIndex(FCell I) const;
	bool SolidC(int32 X, int32 Y, int32 Z) const;
	void PutCell(FCell I, uint8 M);
	uint8 GenCell(int32 X, int32 Y, int32 Z) const;

	// the generated ground, per chunk column, made when first needed
	struct FColData
	{
		float H[Chunk * Chunk];
		uint16 Top[Chunk * Chunk];
		uint8 Shore[Chunk * Chunk];
		bool bCave = false;
		int32 TopLo = 1 << 30, TopHi = -1;       // v0.23 perf: lowest/highest surface cell in this column (the chunk skip reads these, not 1024 cells)
		int32 CaveLo = 1 << 30, CaveHi = -1;   // v0.23 perf: cell-Z range of this column's cave openings (so far-above/below chunks can skip)
		double Used = 0.0;
	};
	mutable TMap<int32, TUniquePtr<FColData>> ColCache;
	mutable double CacheNow = 0.0;   // v0.23 perf: one clock read per stream tick, not one per cell lookup
	uint8 GenCellIn(const FColData& D, int32 X, int32 Y, int32 Z) const;
	const FColData& ColumnData(int32 CX, int32 CY) const;
	float CellSurface(int32 X, int32 Y) const;   // ground height for a cell column without the cache (grid samples)
	float LandAt(int32 GX, int32 GY) const;      // the land function at a 4-cell grid point
	void TrimCache();
	void SampleCore();
	TArray<float> CoreH;                          // the old baked landing patch heights (sampled once, before it is hidden)
	TBitArray<> CoreHole;
	bool bCookNow = true;   // v0.23: sync collision cooking only for setup-style full builds
	TMap<int64, TArray<FVector2f>> CaveAir;      // open cave spans per cell column (world Z low, high)
	TMap<int64, float> CaveSurf;                 // cave mouths: the ground there is the old cave floor
	TMap<FCell, uint8> OreCells;                 // ore around the old cave nodes
	TArray<int32> ChunkSlot;                     // chunk id -> stored chunk (or -1: made from the ground)
	TArray<TArray<uint8>> ChunkStore;

	// streaming
	TArray<uint8> ColLoaded, ColWant;            // per chunk column: full meshes
	TArray<uint8> TileFine;                      // per tile: 3.2 m stand-in (else part of the far surface)
	TArray<uint8> TileDirty, SuperDirty;
	float StreamT = 0.f;
	void StreamTick(float Dt, bool bAll);
	void LoadColumn(int32 C);
	void UnloadColumn(int32 C);
	void RebuildTile(int32 T);
	void RebuildSuper(int32 S);
	UProceduralMeshComponent* NewGroundMesh(bool bCollide);
	void SetGroundMat(UProceduralMeshComponent* M);
	bool InWorld(int32 CX, int32 CY) const;
	UPROPERTY() TMap<int32, TObjectPtr<UProceduralMeshComponent>> ChunkMeshes;
	UPROPERTY() TMap<int32, TObjectPtr<UProceduralMeshComponent>> TileMeshes;
	UPROPERTY() TMap<int32, TObjectPtr<UProceduralMeshComponent>> SuperMeshes;

	TMap<FCell, int32> EditIndex;
	TArray<FCell> BurntOut;
	TMap<FCell, float> CellHP;
	TMap<FCell, float> Burning;   // cell -> seconds alight
	TArray<int32> DirtyChunks;
	TMap<uint32, float> DigTokens;
	int32 AppliedEdits = 0;
	float PersistT = 0.f;
	float FireT = 0.f;
	bool bGenerated = false;
	bool bHidGround = false;
	UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> MatMI;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GroundMI;
};
