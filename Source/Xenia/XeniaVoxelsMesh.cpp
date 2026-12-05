#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaObjects.h"
#include "XeniaPhysics.h"
#include "XeniaFX.h"
#include "XeniaFeel.h"
#include "XeniaBase.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Tasks/Task.h"
#include "Async/TaskGraphInterfaces.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaVoxMesh, Log, All);

// v0.22: the landing is real matter. The ground you see and stand on is built from the cells (smooth surface nets),
// so a hole you dig is a hole in the world, not a decal on a fake floor.

namespace
{
	constexpr int32 GridStep = 4;   // terrain elevation sampled every 4 cells and bilinearly blended
}

// one chunk's finished ground mesh (or "no ground here"), ready for the game thread to hand over
struct FXeniaMeshPart
{
	int32 Cz = 0;
	bool bMesh = false;
	TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tn;
};

// everything a chunk build reads: the 3 x 3 columns around it and the changed chunks there. Nothing in it is
// touched by the game thread while a build runs.
struct FXeniaBuildCtx
{
	int32 CX0 = 0, CY0 = 0;
	const FXeniaColData* Cols[9] = {};
	TMap<int32, const uint8*> Edits;   // chunk id -> its stored cells (changed chunks only)
	FVector ActorLoc = FVector::ZeroVector;
	bool bPlanet = true;
	const FXeniaColData& Col(int32 CX, int32 CY) const
	{
		const int32 dx = FMath::Clamp(CX - CX0, -1, 1), dy = FMath::Clamp(CY - CY0, -1, 1);
		return *Cols[(dx + 1) + 3 * (dy + 1)];
	}
	const uint8* Edit(int32 Id) const { const uint8* const* P = Edits.Find(Id); return P ? *P : nullptr; }
};

// a chunk column being built on a worker
struct FXeniaColJob
{
	int32 C = -1, Serial = 0, WorldGen = 0;
	float Score = 0.f;
	uint32 Band = ~0u;     // levels to build besides the surface (all of them: the right-now path)
	bool bMore = false;    // only the Band levels missing from a loaded column (Skip: the ones it has)
	uint32 Skip = 0;
	uint32 Built = 0;      // out: the levels this build covered
	FXeniaBuildCtx Ctx;
	TSharedPtr<FXeniaColData, ESPMode::ThreadSafe> Cols[9];
	bool bMadeCol[9] = {};
	TArray<int32> EditIds;
	TArray<TArray<uint8>> EditCopies;
	int32 Gens[AXeniaVoxelField::NCZ] = {};
	TArray<FXeniaMeshPart> Parts;
	int32 Next = 0;
	double BuildMs = 0.0;
	double GameMs = 0.0;   // game-thread time spent on it: gathering inputs and handing its meshes over
	double GatherMs = 0.0, MaxPartMs = 0.0;
	int32 Meshes = 0;
};

struct FXeniaStreamShared
{
	FCriticalSection Lock;
	TArray<TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>> Done;   // under Lock
	TArray<UE::Tasks::FTask> Running;                              // game thread
};

// ---------------------------------------------------------------- unified procedural ground

bool AXeniaVoxelField::InWorld(int32 CX, int32 CY) const
{
	if (CX < 0 || CY < 0 || CX >= NCX || CY >= NCY) return false;
	const float W = Chunk * (float)CellCm;
	const float X = OX + (CX + 0.5f) * W, Y = OY + (CY + 0.5f) * W;
	return X * X + Y * Y < FMath::Square(XeniaWorld::WorldHalf + W);
}

float AXeniaVoxelField::LandAtS(int32 GX, int32 GY, bool bPlanet)
{
	const float X = OX + (GX * GridStep + 0.5f) * CellCm, Y = OY + (GY * GridStep + 0.5f) * CellCm;
	const float H = XeniaWorld::LandHeight(X, Y);
	return bPlanet ? AXeniaPlanet::SphereZAt(X, Y, H) : H;
}

float AXeniaVoxelField::LandAt(int32 GX, int32 GY) const
{
	return LandAtS(GX, GY, AXeniaPlanet::Get(GetWorld()) != nullptr);
}

float AXeniaVoxelField::CellSurface(int32 X, int32 Y) const
{
	X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
	if (X % GridStep == 0 && Y % GridStep == 0) return LandAt(X / GridStep, Y / GridStep);
	const float Fx = (float)X / GridStep, Fy = (float)Y / GridStep;
	const int32 Ix = (int32)Fx, Iy = (int32)Fy;
	return FMath::Lerp(
		FMath::Lerp(LandAt(Ix, Iy), LandAt(Ix + 1, Iy), Fx - Ix),
		FMath::Lerp(LandAt(Ix, Iy + 1), LandAt(Ix + 1, Iy + 1), Fx - Ix),
		Fy - Iy);
}

float AXeniaVoxelField::SurfaceZ(float X, float Y) const
{
	return CellSurface(FMath::FloorToInt((X - OX) / CellCm), FMath::FloorToInt((Y - OY) / CellCm));
}

AXeniaVoxelField::FColPtr AXeniaVoxelField::ColumnPtr(int32 CX, int32 CY) const
{
	CX = FMath::Clamp(CX, 0, NCX - 1); CY = FMath::Clamp(CY, 0, NCY - 1);
	const int32 Key = CX + NCX * CY;
	if (const FColPtr* P = ColCache.Find(Key)) { (*P)->Used = CacheNow > 0.0 ? CacheNow : FPlatformTime::Seconds(); return *P; }
	FColPtr D = MakeColumn(CX, CY, AXeniaPlanet::Get(GetWorld()) != nullptr);
	ColCache.Add(Key, D);
	return D;
}

AXeniaVoxelField::FColPtr AXeniaVoxelField::MakeColumn(int32 CX, int32 CY, bool bPlanet)
{
	CX = FMath::Clamp(CX, 0, NCX - 1); CY = FMath::Clamp(CY, 0, NCY - 1);
	FColPtr D = MakeShared<FColData, ESPMode::ThreadSafe>();
	const int32 G0x = (CX * Chunk) / GridStep, G0y = (CY * Chunk) / GridStep, GN = Chunk / GridStep + 2;
	TArray<float> G; G.SetNumUninitialized(GN * GN);
	for (int32 j = 0; j < GN; ++j) for (int32 i = 0; i < GN; ++i) G[i + GN * j] = LandAtS(G0x + i, G0y + j, bPlanet);
	for (int32 y = 0; y < Chunk; ++y)
		for (int32 x = 0; x < Chunk; ++x)
		{
			const int32 X = CX * Chunk + x, Y = CY * Chunk + y;
			const float Fx = (float)X / GridStep - G0x, Fy = (float)Y / GridStep - G0y;
			const int32 Ix = (int32)Fx, Iy = (int32)Fy;
			const float Z = FMath::Lerp(FMath::Lerp(G[Ix + GN * Iy], G[Ix + 1 + GN * Iy], Fx - Ix), FMath::Lerp(G[Ix + GN * (Iy + 1)], G[Ix + 1 + GN * (Iy + 1)], Fx - Ix), Fy - Iy);
			const int32 L = x + Chunk * y;
			const float WX = OX + (X + 0.5f) * CellCm, WY = OY + (Y + 0.5f) * CellCm;
			const float Sea = bPlanet ? AXeniaPlanet::SphereZAt(WX, WY, AXeniaPlanet::SeaLevelCm) : AXeniaPlanet::SeaLevelCm;
			D->H[L] = Z;
			D->Sea[L] = Sea;
			D->Top[L] = (uint16)FMath::Clamp(FMath::RoundToInt((Z - OZ) / CellCm), 1, SZ - 1);
			D->Shore[L] = (Z < Sea + 45.f) ? 1 : 0;
			D->Biome[L] = (uint8)XeniaWorld::BiomeAt(WX, WY);
		}
	for (int32 L = 0; L < Chunk * Chunk; ++L) { D->TopLo = FMath::Min(D->TopLo, (int32)D->Top[L]); D->TopHi = FMath::Max(D->TopHi, (int32)D->Top[L]); }
	D->Used = FPlatformTime::Seconds();
	return D;
}

void AXeniaVoxelField::TrimCache()
{
	// lean server: a much smaller cache (12 KB a column), let go sooner: far creatures and placement keep asking all over the map
	if (ColCache.Num() < (bLean ? 1200 : 6000)) return;
	const double Now = FPlatformTime::Seconds(), MaxAge = bLean ? 8.0 : 20.0;
	TArray<int32> Drop;
	for (const auto& P : ColCache)
		if (!(ColLoaded.IsValidIndex(P.Key) && ColLoaded[P.Key]) && Now - P.Value->Used > MaxAge) Drop.Add(P.Key);
	for (int32 K : Drop) ColCache.Remove(K);
	if (bLean) ColCache.Compact();
}

int32 AXeniaVoxelField::PlayerLoads = 0;

bool AXeniaVoxelField::NearPlayer(const FVector2D& At, float R) const
{
	if (const UWorld* W = GetWorld())
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (const APlayerController* PC = It->Get())
				if (const APawn* P = PC->GetPawn())
					if (FVector2D::DistSquared(FVector2D(P->GetActorLocation()), At) < R * R) return true;
	return false;
}

// the lean server keeps a ground mesh only for its collision. The cooker copied the triangles when the section was made
// (Chaos::FCookHelper gathers them on the game thread, sync or async), so the section's own vertex copy (~150 bytes a
// vertex: normals, tangents, colours, four UV sets) can go.
void AXeniaVoxelField::LeanMesh(UProceduralMeshComponent* M) const
{
	if (!M) return;
	M->SetVisibility(false);
	for (int32 s = 0; s < M->GetNumSections(); ++s)
		if (FProcMeshSection* S = M->GetProcMeshSection(s)) { S->ProcVertexBuffer.Empty(); S->ProcIndexBuffer.Empty(); }
}

void AXeniaVoxelField::SetupAroundLanding(int32 InSeed)
{
	Setup(FVector(OX, OY, OZ), InSeed);
}

uint8 AXeniaVoxelField::GenCell(int32 X, int32 Y, int32 Z) const
{
	if (Z < 0) return Bedrock;
	if (Z >= SZ || X < 0 || Y < 0 || X >= SX || Y >= SY) return Air;
	return GenCellIn(ColumnData(X / Chunk, Y / Chunk), X, Y, Z);
}

// the same cell, with its column's data already in hand (the mesher fetches it once per column, not once per cell)
uint8 AXeniaVoxelField::GenCellIn(const FColData& D, int32 X, int32 Y, int32 Z)
{
	if (Z < 0) return Bedrock;
	if (Z >= SZ) return Air;
	const int32 L = (X % Chunk) + Chunk * (Y % Chunk);
	if (Z >= D.Top[L]) return Air;
	const float WX = OX + (X + 0.5f) * CellCm;
	const float WY = OY + (Y + 0.5f) * CellCm;
	const float WZ = OZ + (Z + 0.5f) * CellCm;
	return XeniaWorld::SampleVoxel(X, Y, Z, WX, WY, WZ, D.H[L], D.Sea[L], (EXeniaBiome)D.Biome[L], D.Shore[L] != 0);
}

uint8 AXeniaVoxelField::CellAt(FCell I) const
{
	int32 X, Y, Z;
	if (!bGenerated || !Coords(I, X, Y, Z)) return Air;
	const int32 Id = ChunkId(X / Chunk, Y / Chunk, Z / Chunk);
	if (ChunkSlot.IsValidIndex(Id) && ChunkSlot[Id] >= 0)
		return ChunkStore[ChunkSlot[Id]][(X % Chunk) + Chunk * ((Y % Chunk) + Chunk * (Z % Chunk))];
	return GenCell(X, Y, Z);
}

void AXeniaVoxelField::PutCell(FCell I, uint8 M)
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return;
	const int32 CX = X / Chunk, CY = Y / Chunk, CZ = Z / Chunk;
	const int32 Id = ChunkId(CX, CY, CZ);
	if (!ChunkSlot.IsValidIndex(Id)) return;
	if (ChunkSlot[Id] < 0)
	{
		TArray<uint8> D; D.SetNumUninitialized(Chunk * Chunk * Chunk);
		for (int32 z = 0; z < Chunk; ++z) for (int32 y = 0; y < Chunk; ++y) for (int32 x = 0; x < Chunk; ++x)
			D[x + Chunk * (y + Chunk * z)] = GenCell(CX * Chunk + x, CY * Chunk + y, CZ * Chunk + z);
		ChunkSlot[Id] = ChunkStore.Add(MoveTemp(D));
	}
	ChunkStore[ChunkSlot[Id]][(X % Chunk) + Chunk * ((Y % Chunk) + Chunk * (Z % Chunk))] = M;
}

int32 AXeniaVoxelField::LoadedChunks() const
{
	int32 N = 0;
	for (const auto& P : ChunkMeshes) if (P.Value && P.Value->GetNumSections() > 0) ++N;
	return N;
}

void AXeniaVoxelField::Generate()
{
	const double T0 = FPlatformTime::Seconds();
	bGenerated = false;
	WaitForBuilds();   // no build reads the noise while the seed changes
	++WorldGen;
	ColPending.Reset();
	Handover.Reset();
	LoadQueue.Reset();
	ChunkGen.Reset();
	XeniaWorld::SetSeed(SeedRep);
	bLean = HasAuthority() && Xenia::IsServerProcess();   // v0.26.1: the always-on server builds collision only, near players only
	ChunkSlot.Init(-1, NCX * NCY * NCZ);
	ChunkStore.Reset();
	ColCache.Reset();
	CellHP.Reset();
	Burning.Reset();
	EditIndex.Reset();
	bGenerated = true;
	ColLoaded.Init(0, NCX * NCY);
	ColWant.Init(0, NCX * NCY);
	ColBuilt.Init(0, NCX * NCY);
	const int32 NT = (NCX + Tile - 1) / Tile, NS = (NT + SuperN - 1) / SuperN;
	TileFine.Init(0, NT * NT);
	TileDirty.Init(0, NT * NT);
	SuperDirty.Init(1, NS * NS);
	AppliedEdits = 0;
	UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox procedural world seed=%d cells=%dx%dx%d lean_server=%d ms=%.0f"), SeedRep, SX, SY, SZ, bLean ? 1 : 0, (FPlatformTime::Seconds() - T0) * 1000.0);
	if (AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld())) Pl->RefreshWater();
}

bool AXeniaVoxelField::SolidC(int32 X, int32 Y, int32 Z) const
{
	if (Z < 0) return true;
	if (Z >= SZ) return false;
	X = FMath::Clamp(X, 0, SX - 1);
	Y = FMath::Clamp(Y, 0, SY - 1);
	return XeniaMatter::IsSolid(CellAt(IXYZ(X, Y, Z)));
}

UProceduralMeshComponent* AXeniaVoxelField::NewGroundMesh(bool bCollide, bool bRegister)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
	M->SetupAttachment(RootComponent);
	M->SetCanEverAffectNavigation(false);
	M->SetCastShadow(!bLean);
	if (bLean) M->SetVisibility(false);   // no render state on the lean server: collision only
	// the first build cooks right away so nobody falls through; once the world is up, streamed ground cooks off the game thread
	// (v0.23 perf: sync cooking made driving into new land run at ~20 fps; new ground streams in 140-650 m ahead of you)
	M->bUseAsyncCooking = !bCookNow;
	if (bCollide)
	{
		M->SetCollisionObjectType(ECC_WorldStatic);
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetCollisionResponseToAllChannels(ECR_Block);
	}
	else M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bRegister) M->RegisterComponent();
	return M;
}

void AXeniaVoxelField::SetGroundMat(UProceduralMeshComponent* M)
{
	if (bLean) return;   // nothing draws on the lean server
	if (!GroundMI)
		if (UMaterialInterface* Tm = XeniaFeel::LookMat(TEXT("M_XTerrain")))
		{
			GroundMI = UMaterialInstanceDynamic::Create(Tm, this);
			GroundMI->SetScalarParameterValue(TEXT("UseVC"), 1.f);
		}
	if (GroundMI && M) M->SetMaterial(0, GroundMI);
}

// an edited chunk, rebuilt right here (digs, blasts): the same build the streaming workers run
void AXeniaVoxelField::RemeshChunk(int32 CX, int32 CY, int32 CZ)
{
	const int32 Id = ChunkId(CX, CY, CZ);
	if (Id < 0 || !bGenerated) return;
	const int32 C = CX + NCX * CY;
	if (!ColLoaded.IsValidIndex(C) || (!ColLoaded[C] && !ColPending.Contains(C))) return;   // not near anyone: the stand-in shows
	FXeniaBuildCtx Ctx;
	FColPtr Hold[9];
	Ctx.CX0 = CX; Ctx.CY0 = CY;
	for (int32 k = 0; k < 9; ++k) { Hold[k] = ColumnPtr(CX + k % 3 - 1, CY + k / 3 - 1); Ctx.Cols[k] = Hold[k].Get(); }
	for (int32 dz = -1; dz <= 1; ++dz) for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx)
	{
		const int32 Nid = ChunkId(CX + dx, CY + dy, CZ + dz);
		if (Nid >= 0 && ChunkSlot[Nid] >= 0) Ctx.Edits.Add(Nid, ChunkStore[ChunkSlot[Nid]].GetData());
	}
	Ctx.ActorLoc = GetActorLocation();
	Ctx.bPlanet = AXeniaPlanet::Get(GetWorld()) != nullptr;
	FXeniaMeshPart P; P.Cz = CZ;
	BuildChunk(Ctx, CX, CY, CZ, P);
	ApplyPart(C, P);
	if (ColLoaded[C]) ColBuilt[C] |= 1u << CZ;
}

bool AXeniaVoxelField::ApplyPart(int32 C, const FXeniaMeshPart& P)
{
	const int32 Id = ChunkId(C % NCX, C / NCX, P.Cz);
	UProceduralMeshComponent* Mesh = ChunkMeshes.FindRef(Id);
	if (!P.bMesh)
	{
		if (!Mesh) return false;
		Mesh->DestroyComponent(); ChunkMeshes.Remove(Id);
		return true;
	}
	const double T0 = FPlatformTime::Seconds();
	const bool bNew = !Mesh;
	double T1 = T0, T2 = T0;
	if (bNew)
	{
		// registered while still empty (a component registered with its section in place cooks that collision right
		// there, on the game thread: 5-50 ms); the material goes on first so the render state is made once
		Mesh = NewGroundMesh(true, false);
		ChunkMeshes.Add(Id, Mesh);
		SetGroundMat(Mesh);
		Mesh->RegisterComponent();
		T1 = FPlatformTime::Seconds();
		Mesh->CreateMeshSection_LinearColor(0, P.V, P.T, P.N, P.UV, P.C, P.Tn, true);
		if (bLean) LeanMesh(Mesh);
		T2 = FPlatformTime::Seconds();
	}
	else
	{
		T1 = FPlatformTime::Seconds();
		Mesh->CreateMeshSection_LinearColor(0, P.V, P.T, P.N, P.UV, P.C, P.Tn, true);
		if (bLean) LeanMesh(Mesh);
		T2 = FPlatformTime::Seconds();
	}
	Mesh->bUseAsyncCooking = true;   // later edits cook off the game thread
	const double T3 = FPlatformTime::Seconds();
	const double Ms = (T3 - T0) * 1000.0;
	if (Ms > 3.0) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxStream slow mesh ms=%.1f (make+register %.1f section %.1f rest %.1f) new=%d verts=%d tris=%d async_cook=%d"),
		Ms, (T1 - T0) * 1000.0, (T2 - T1) * 1000.0, (T3 - T2) * 1000.0, bNew ? 1 : 0, P.V.Num(), P.T.Num() / 3, bCookNow ? 0 : 1);
	return true;
}

// v0.25: pure: reads only Ctx (copies and shared, read-only column data), so it runs on any thread
void AXeniaVoxelField::BuildChunk(const FXeniaBuildCtx& Ctx, int32 CX, int32 CY, int32 CZ, FXeniaMeshPart& Out)
{
	Out.bMesh = false;
	const int32 Id = ChunkId(CX, CY, CZ);
	if (Id < 0) return;
	const int32 X0 = CX * Chunk, Y0 = CY * Chunk, Z0 = CZ * Chunk;
	const int32 X1 = FMath::Min(X0 + Chunk, SX), Y1 = FMath::Min(Y0 + Chunk, SY), Z1 = FMath::Min(Z0 + Chunk, SZ);
	// quick skip: check surface band, edits, or 3D procedural cave intersections
	if (!Ctx.Edit(Id))
	{
		bool bNear = false;
		for (int32 dy = -1; dy <= 1 && !bNear; ++dy) for (int32 dx = -1; dx <= 1 && !bNear; ++dx)
		{
			const int32 nx = CX + dx, ny = CY + dy;
			if (nx < 0 || ny < 0 || nx >= NCX || ny >= NCY) continue;
			if (Ctx.Edit(ChunkId(nx, ny, CZ))) { bNear = true; break; }
			const FColData& D = Ctx.Col(nx, ny);
			if (D.TopHi >= Z0 - 2 && D.TopLo <= Z1 + 2) { bNear = true; break; }
		}
		if (!bNear)
		{
			const FColData& CenterCol = Ctx.Col(CX, CY);
			if (Z1 <= CenterCol.TopHi + 2)
			{
				bNear = XeniaWorld::ChunkHasCaveSurface(X0, Y0, Z0, Chunk, (float)CellCm, OX, OY, OZ, CenterCol.H, Chunk, CenterCol.Sea[0]);
			}
		}
		if (!bNear) return;
	}
	// Occupancy mask (0=Air, 1=Solid) across the padded chunk neighborhood so interior cells skip ore noise.
	const int32 Pd = 3, BX0 = X0 - Pd, BY0 = Y0 - Pd, BZ0 = Z0 - Pd;
	const int32 BNX = X1 - X0 + 2 * Pd + 1, BNY = Y1 - Y0 + 2 * Pd + 1, BNZ = Z1 - Z0 + 2 * Pd + 1;
	TArray<uint8> Blk; Blk.SetNumUninitialized(BNX * BNY * BNZ);
	bool bAnySolid = false, bAnyAir = false;
	for (int32 y = 0; y < BNY; ++y)
		for (int32 x = 0; x < BNX; ++x)
		{
			const int32 GX = FMath::Clamp(BX0 + x, 0, SX - 1), GY = FMath::Clamp(BY0 + y, 0, SY - 1);
			const int32 ColCX = GX / Chunk, ColCY = GY / Chunk;
			const FColData& CD = Ctx.Col(ColCX, ColCY);
			const int32 ColL = (GX % Chunk) + Chunk * (GY % Chunk);
			const int32 TopZ = CD.Top[ColL];
			const float Surf = CD.H[ColL], Sea = CD.Sea[ColL];
			const float WX = OX + (GX + 0.5f) * CellCm, WY = OY + (GY + 0.5f) * CellCm;
			for (int32 z = 0; z < BNZ; ++z)
			{
				const int32 GZ = BZ0 + z;
				uint8 bSolid = 0;
				if (GZ < 0) bSolid = 1;
				else if (GZ < SZ)
				{
					if (const uint8* E = Ctx.Edit(ChunkId(ColCX, ColCY, GZ / Chunk)))
						bSolid = XeniaMatter::IsSolid(E[(GX % Chunk) + Chunk * ((GY % Chunk) + Chunk * (GZ % Chunk))]) ? 1 : 0;
					else if (GZ < TopZ)
						bSolid = XeniaWorld::IsSolidProcedural(GZ, WX, WY, OZ + (GZ + 0.5f) * CellCm, Surf, Sea) ? 1 : 0;
				}
				Blk[x + BNX * (y + BNY * z)] = bSolid;
				if (bSolid) bAnySolid = true; else bAnyAir = true;
			}
		}
	auto MatL = [&](int32 X, int32 Y, int32 Z) -> uint8
	{
		if (Z < 0) return Bedrock;
		if (Z >= SZ) return Air;
		X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
		if (const uint8* E = Ctx.Edit(ChunkId(X / Chunk, Y / Chunk, Z / Chunk)))
			return E[(X % Chunk) + Chunk * ((Y % Chunk) + Chunk * (Z % Chunk))];
		return GenCellIn(Ctx.Col(X / Chunk, Y / Chunk), X, Y, Z);
	};
	auto SolidL = [&](int32 X, int32 Y, int32 Z) -> bool
	{
		if (Z < 0) return true;
		if (Z >= SZ) return false;
		X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
		const int32 x = X - BX0, y = Y - BY0, z = Z - BZ0;
		if (x < 0 || y < 0 || z < 0 || x >= BNX || y >= BNY || z >= BNZ) return XeniaMatter::IsSolid(MatL(X, Y, Z));
		return Blk[x + BNX * (y + BNY * z)] != 0;
	};
	auto ColTopH = [&](int32 X, int32 Y, int32& Top, float& H)
	{
		X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
		const FColData& D = Ctx.Col(X / Chunk, Y / Chunk);
		const int32 L = (X % Chunk) + Chunk * (Y % Chunk);
		Top = D.Top[L]; H = D.H[L];
	};
	if (!bAnySolid || !bAnyAir) return;
	const int32 NXc = X1 - X0 + 1, NYc = Y1 - Y0 + 1, NZc = Z1 - Z0 + 1;
	TArray<int32> VIdx; VIdx.Init(-1, NXc * NYc * NZc);
	TArray<FVector>& Verts = Out.V; TArray<int32>& Tris = Out.T; TArray<FVector>& Norms = Out.N; TArray<FVector2D>& UV = Out.UV; TArray<FLinearColor>& Cols = Out.C; TArray<FProcMeshTangent>& Tans = Out.Tn;
	const float S = (float)CellCm;
	const FVector Base = FVector(OX, OY, OZ) - Ctx.ActorLoc;
	auto RawPos = [&](int32 i, int32 j, int32 k, bool& bHas) -> FVector
	{
		bool Sd[2][2][2];
		for (int32 c = 0; c < 8; ++c) Sd[c & 1][(c >> 1) & 1][c >> 2] = SolidL(i + (c & 1), j + ((c >> 1) & 1), k + (c >> 2));
		FVector Sum = FVector::ZeroVector; int32 Cnt = 0;
		// vertical edges: the generated surface height (exact, not stepped) when the column is untouched
		for (int32 a = 0; a < 2; ++a) for (int32 b = 0; b < 2; ++b)
			if (Sd[a][b][0] != Sd[a][b][1])
			{
				float T = 0.5f;
				if (Sd[a][b][0])
				{
					int32 Top; float H; ColTopH(i + a, j + b, Top, H);
					if (Top == k + 1) T = FMath::Clamp((H - OZ) / S - (k + 0.5f), 0.02f, 0.98f);
				}
				Sum += FVector(a, b, T); ++Cnt;
			}
		for (int32 b = 0; b < 2; ++b) for (int32 c = 0; c < 2; ++c) if (Sd[0][b][c] != Sd[1][b][c]) { Sum += FVector(0.5f, b, c); ++Cnt; }
		for (int32 a = 0; a < 2; ++a) for (int32 c = 0; c < 2; ++c) if (Sd[a][0][c] != Sd[a][1][c]) { Sum += FVector(a, 0.5f, c); ++Cnt; }
		bHas = Cnt > 0;
		const FVector L = Cnt ? Sum / (float)Cnt : FVector(0.5f);
		return FVector((i + 0.5f + L.X) * S, (j + 0.5f + L.Y) * S, (k + 0.5f + L.Z) * S);
	};
	// v0.23 perf: each cube's raw surface point is needed by up to seven cubes; work it out once
	const int32 RX0 = X0 - 2, RY0 = Y0 - 2, RZ0 = Z0 - 2, RNX = NXc + 3, RNY = NYc + 3, RNZ = NZc + 3;
	TArray<FVector> RawP; RawP.SetNumUninitialized(RNX * RNY * RNZ);
	TArray<uint8> RawS; RawS.Init(0, RNX * RNY * RNZ);
	auto RawPosC = [&](int32 i, int32 j, int32 k, bool& bHas) -> FVector
	{
		const int32 ri = i - RX0, rj = j - RY0, rk = k - RZ0;
		if (ri < 0 || rj < 0 || rk < 0 || ri >= RNX || rj >= RNY || rk >= RNZ) return RawPos(i, j, k, bHas);
		const int32 Ix = ri + RNX * (rj + RNY * rk);
		if (RawS[Ix] == 0) { bool bH = false; RawP[Ix] = RawPos(i, j, k, bH); RawS[Ix] = bH ? 1 : 2; }
		bHas = RawS[Ix] == 1;
		return RawP[Ix];
	};
	auto CubeVert = [&](int32 i, int32 j, int32 k) -> int32
	{
		const int32 li = i - (X0 - 1), lj = j - (Y0 - 1), lk = k - (Z0 - 1);
		if (li < 0 || lj < 0 || lk < 0 || li >= NXc || lj >= NYc || lk >= NZc) return -1;
		int32& Slot = VIdx[li + NXc * (lj + NYc * lk)];
		if (Slot >= 0) return Slot;
		bool bHas = false;
		FVector Q = RawPosC(i, j, k, bHas);
		// one smoothing pass with the neighbouring surface points (the same in every chunk, so seams match)
		{
			FVector Sum = Q; float Wt = 1.f;
			static const int32 Nb[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
			for (const auto& D : Nb)
			{
				bool bN = false;
				const FVector Pn = RawPosC(i + D[0], j + D[1], k + D[2], bN);
				if (bN) { Sum += Pn; Wt += 1.f; }
			}
			Q = FMath::Lerp(Q, Sum / Wt, 0.6f);
		}
		const FVector P = Base + Q;
		FVector G = FVector::ZeroVector;
		for (int32 dz = -1; dz <= 2; ++dz) for (int32 dy = -1; dy <= 2; ++dy) for (int32 dx = -1; dx <= 2; ++dx)
			if (SolidL(i + dx, j + dy, k + dz)) G -= FVector(dx - 0.5f, dy - 0.5f, dz - 0.5f);
		FVector Nn = G.GetSafeNormal();
		if (Nn.IsNearlyZero()) Nn = FVector::UpVector;
		uint8 M = Dirt; int32 Best = -1;
		for (int32 c = 0; c < 8; ++c)
		{
			const int32 Cx = i + (c & 1), Cy = j + ((c >> 1) & 1), Cz = k + (c >> 2);
			if (Cz < 0 || Cz >= SZ || !SolidL(Cx, Cy, Cz)) continue;
			const uint8 Cm = MatL(Cx, Cy, Cz);
			if (!XeniaMatter::IsSolid(Cm)) continue;
			const int32 Score = (Cm == Dirt || Cm == Stone || Cm == Sand || Cm == Bedrock) ? Cz : 1000 + Cm;
			if (Score > Best) { Best = Score; M = Cm; }
		}
		const FVector Wp = P + Ctx.ActorLoc;
		FLinearColor Col;
		auto MatCol = [](uint8 Mx) { FLinearColor C = XeniaMatter::Color(Mx); C.R /= 1.15f; C.G /= 1.18f; C.B /= 1.22f; return C; };   // v0.24: richer, less muddy ground
		if (M == Dirt) { Col = XeniaWorld::Palette(Wp.X, Wp.Y); if (Nn.Z < 0.55f) Col = FMath::Lerp(Col, XeniaWorld::CliffColor(Wp.X, Wp.Y) * 1.2f, 0.6f); }   // epic biomes: each biome's own cliff rock
		else if (M == Stone)
		{
			// flat stone takes the biome's ground colour; a dark palette (the Cinder Wastes' basalt) takes over almost wholly
			const FLinearColor Pal = XeniaWorld::Palette(Wp.X, Wp.Y);
			const float Dk = 1.f - FMath::Clamp(Pal.GetLuminance() / 0.25f, 0.f, 1.f);
			Col = Nn.Z < 0.55f ? XeniaWorld::CliffColor(Wp.X, Wp.Y) * 1.15f : FMath::Lerp(MatCol(Stone) * 1.1f, Pal, 0.45f + 0.5f * Dk);
		}
		else if (M == XeniaMatter::Snow) Col = Nn.Z < 0.6f ? FMath::Lerp(MatCol(XeniaMatter::Ice), XeniaWorld::CliffColor(Wp.X, Wp.Y), 0.5f) : MatCol(XeniaMatter::Snow);
		else if (M == Emberite && XeniaWorld::LavaAt(Wp.X, Wp.Y)) Col = FLinearColor(1.f, 0.05f, 0.f);   // a lava river: pure red marks it for M_XTerrain (paints molten rock, glows)
		else if (M == Sand) Col = FMath::Lerp(XeniaWorld::Palette(Wp.X, Wp.Y), MatCol(Sand), 0.3f);
		else if (M == Brush) Col = FMath::Lerp(XeniaWorld::Palette(Wp.X, Wp.Y), MatCol(Brush), 0.25f);
		else if (M == Crystal) Col = FMath::Lerp(MatCol(Stone), MatCol(Crystal), 0.55f);
		else if (M >= Ferrite && M <= Voidstone) Col = FMath::Lerp(MatCol(Stone) * 1.1f, MatCol(M), 0.35f);
		else Col = MatCol(M) * 1.1f;
		Col.A = 1.f;
		if (Ctx.bPlanet)
		{
			const float Sea = AXeniaPlanet::SphereZAt(Wp.X, Wp.Y, AXeniaPlanet::SeaLevelCm);
			if (Wp.Z < Sea - 30.f) { Col = Col * 0.78f; Col.A = 1.f; }   // v0.24: a visible seabed under real water, not a transparent hole
			else if (Wp.Z < Sea + 25.f) { Col = FMath::Lerp(Col, FLinearColor(0.35f, 0.42f, 0.38f), 0.22f); Col.A = 0.85f; }   // wet shoreline
		}
		Slot = Verts.Add(P);
		Norms.Add(Nn);
		UV.Add(FVector2D(Wp.X / 400.f, Wp.Y / 400.f));
		Cols.Add(Col);
		Tans.Add(FProcMeshTangent(FVector::CrossProduct(Nn, FVector(0, 1, 0)).GetSafeNormal(), false));
		return Slot;
	};
	auto Quad = [&](int32 A, int32 B, int32 C, int32 D)
	{
		if (A < 0 || B < 0 || C < 0 || D < 0) return;
		if (FVector::DistSquared(Verts[A], Verts[C]) <= FVector::DistSquared(Verts[B], Verts[D]))
		{ Tris.Add(A); Tris.Add(B); Tris.Add(C); Tris.Add(A); Tris.Add(C); Tris.Add(D); }
		else
		{ Tris.Add(A); Tris.Add(B); Tris.Add(D); Tris.Add(B); Tris.Add(C); Tris.Add(D); }
	};
	for (int32 z = Z0; z < Z1; ++z)
		for (int32 y = Y0; y < Y1; ++y)
			for (int32 x = X0; x < X1; ++x)
			{
				const bool A = SolidL(x, y, z);
				if (x + 1 < SX && A != SolidL(x + 1, y, z))
				{
					const int32 a = CubeVert(x, y - 1, z - 1), b = CubeVert(x, y, z - 1), c = CubeVert(x, y, z), d = CubeVert(x, y - 1, z);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);   // Unreal's front faces wind the other way
				}
				if (y + 1 < SY && A != SolidL(x, y + 1, z))
				{
					const int32 a = CubeVert(x - 1, y, z - 1), b = CubeVert(x - 1, y, z), c = CubeVert(x, y, z), d = CubeVert(x, y, z - 1);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);
				}
				if (A != SolidL(x, y, z + 1))
				{
					const int32 a = CubeVert(x - 1, y - 1, z), b = CubeVert(x, y - 1, z), c = CubeVert(x, y, z), d = CubeVert(x - 1, y, z);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);
				}
			}
	Out.bMesh = Tris.Num() > 0;
	if (!Out.bMesh) { Verts.Reset(); Norms.Reset(); UV.Reset(); Cols.Reset(); Tans.Reset(); }
}

// ---------------------------------------------------------------- streaming
// Three levels of the same ground: full cell meshes near players, a 3.2 m surface out to ~650 m from the view
// (and around every creature on the server), and a 25.6 m surface for the rest of the world. All built from the
// same heights; the lighter levels hang short skirts so their joins never show sky.

void AXeniaVoxelField::EnsureLoadedAround(const FVector& At, float Range)
{
	if (!bGenerated) return;
	// lean server: ground is built only for players (one being placed, or one already near). Everything else asking
	// (creature, vehicle and loot placement) reads the matter rules instead; this used to build ~1200 full meshes at startup.
	if (bLean && PlayerLoads <= 0 && !NearPlayer(FVector2D(At), LeanRange)) return;
	TGuardValue<bool> CookGuard(bCookNow, true);   // asked for ground right now (spawns, teleports): its collision too
	const float W = Chunk * (float)CellCm;
	const int32 R = FMath::CeilToInt(Range / W);
	const int32 cx0 = FMath::FloorToInt((At.X - OX) / W), cy0 = FMath::FloorToInt((At.Y - OY) / W);
	for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		if (InWorld(cx0 + dx, cy0 + dy)) LoadColumn(cx0 + dx + NCX * (cy0 + dy), bLean ? 0u : ~0u);   // lean: the land surface; caves when someone goes down
	// the tiles holding those columns are fine now: cut them out of the far surface at once, not on the next streaming pass
	const int32 NT = (NCX + Tile - 1) / Tile, NS = (NT + SuperN - 1) / SuperN;
	for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
	{
		if (!InWorld(cx0 + dx, cy0 + dy)) continue;
		const int32 tx = (cx0 + dx) / Tile, ty = (cy0 + dy) / Tile, T = tx + NT * ty;
		if (!TileFine.IsValidIndex(T) || TileFine[T]) continue;
		TileFine[T] = 1; TileDirty[T] = 1;
		SuperDirty[(tx / SuperN) + NS * (ty / SuperN)] = 1;
	}
	for (int32 T = 0; T < TileDirty.Num(); ++T) if (TileDirty[T]) RebuildTile(T);
	for (int32 S = 0; S < SuperDirty.Num(); ++S) if (SuperDirty[S]) RebuildSuper(S);
}

void AXeniaVoxelField::StreamTick(float Dt, bool bAll)
{
	if (!bGenerated) return;
	StreamT -= Dt;
	if (StreamT > 0.f && !bAll) return;
	CacheNow = FPlatformTime::Seconds();
	TGuardValue<bool> CookGuard(bCookNow, bAll);   // setup / save loads / joins cook right away; streaming cooks async
	StreamT = 0.25f;
	const float W = Chunk * (float)CellCm;
	const int32 NT = (NCX + Tile - 1) / Tile, NS = (NT + SuperN - 1) / SuperN;
	TArray<FVector2D> Players, Views, Pawns, PlayerVel;
	TArray<FVector> BandAt, BandPawn;   // where people and creatures are in 3D: the cave levels built around them
	UWorld* Wd = GetWorld();
	const bool bServer = HasAuthority();
	const float DR = bLean ? LeanRange : DetailRange;   // full (collision) ground this far around a player
	if (Wd)
	{
		for (FConstPlayerControllerIterator It = Wd->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
			{
				if (APawn* P = PC->GetPawn()) { Players.Add(FVector2D(P->GetActorLocation())); PlayerVel.Add(FVector2D(P->GetVelocity())); BandAt.Add(P->GetActorLocation()); }
				// lean: the headless host's camera sits at the origin and sees nothing
				if (!bLean && PC->IsLocalController() && PC->PlayerCameraManager) { Views.Add(FVector2D(PC->PlayerCameraManager->GetCameraLocation())); BandAt.Add(PC->PlayerCameraManager->GetCameraLocation()); }
			}
		if (bServer && !bLean)   // lean: no ground for parked vehicles or creatures; they wait, frozen, or walk the matter rules
			for (TActorIterator<APawn> It(Wd); It; ++It)
			{
				const FString Cn = It->GetClass()->GetName();
				if (Cn.Contains(TEXT("Buggy")) || Cn.Contains(TEXT("Skiff")) || Cn.Contains(TEXT("Vehicle"))) { Players.Add(FVector2D(It->GetActorLocation())); PlayerVel.Add(FVector2D(It->GetVelocity())); BandAt.Add(It->GetActorLocation()); }
				else { Pawns.Add(FVector2D(It->GetActorLocation())); BandPawn.Add(It->GetActorLocation()); }
			}
	}
	// v0.25: the chunk levels near someone: two under them (51 m) and one over. Players and views reach the whole
	// detail range (what they can see falling into a hole); a creature only needs the ground right around it.
	const float LevelH = Chunk * (float)CellCm;
	auto LevelsAt = [&](float Z) -> uint32
	{
		const int32 L = FMath::FloorToInt((Z - OZ) / LevelH);
		uint32 M = 0;
		for (int32 k = L - BandBelow; k <= L + BandAbove; ++k) if (k >= 0 && k < NCZ) M |= 1u << k;
		return M;
	};
	auto BandOf = [&](int32 C) -> uint32
	{
		const FVector2D Ctr(OX + ((C % NCX) + 0.5f) * W, OY + ((C / NCX) + 0.5f) * W);
		uint32 M = 0;
		for (const FVector& A : BandAt) if (FVector2D::DistSquared(FVector2D(A), Ctr) < FMath::Square(DR + 4000.f + W)) M |= LevelsAt(A.Z);
		for (const FVector& A : BandPawn) if (FVector2D::DistSquared(FVector2D(A), Ctr) < FMath::Square(2.f * W)) M |= LevelsAt(A.Z);
		return M;
	};
	TArray<FVector2D> Near = Players; Near.Append(Views);
	TArray<FVector2D> NearVel = PlayerVel; NearVel.SetNumZeroed(Near.Num());
	// v0.25: load order: nearest first, and what lies ahead of the movement before what lies behind
	// (at full speed a column straight ahead counts as half as far, one straight behind half again as far)
	auto ScoreOf = [&](int32 C) -> float
	{
		const FVector2D Ctr(OX + ((C % NCX) + 0.5f) * W, OY + ((C / NCX) + 0.5f) * W);
		float Best = 1e12f;
		for (int32 i = 0; i < Near.Num(); ++i)
		{
			const FVector2D To = Ctr - Near[i];
			const float D = To.Size();
			float S = D;
			const float Sp = NearVel[i].Size();
			if (Sp > 50.f && D > 1.f) S = D * (1.f - 0.5f * FVector2D::DotProduct(To / D, NearVel[i] / Sp) * FMath::Min(Sp / 1500.f, 1.f));
			Best = FMath::Min(Best, S);
		}
		return Best;
	};
	// full meshes: columns near a player or the view (with slack before letting go)
	TSet<int32> Want;
	for (const FVector2D& F : Near)
	{
		const int32 R = FMath::CeilToInt((DR + 4000.f) / W) + 1;
		const int32 cx0 = FMath::FloorToInt((F.X - OX) / W), cy0 = FMath::FloorToInt((F.Y - OY) / W);
		for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		{
			const int32 cx = cx0 + dx, cy = cy0 + dy;
			if (!InWorld(cx, cy)) continue;
			const int32 C = cx + NCX * cy;
			const FVector2D Ctr(OX + (cx + 0.5f) * W, OY + (cy + 0.5f) * W);
			const float Keep = (ColLoaded[C] || ColPending.Contains(C)) ? DR + 4000.f : DR;
			if (FVector2D::DistSquared(F, Ctr) < FMath::Square(Keep + W * 0.7f)) Want.Add(C);
		}
	}
	TArray<int32> Drop;
	for (int32 C = 0; C < ColLoaded.Num(); ++C) if (ColLoaded[C] && !Want.Contains(C)) Drop.Add(C);
	for (const TPair<int32, int32>& P : ColPending) if (!Want.Contains(P.Key)) Drop.Add(P.Key);
	for (int32 C : Drop) UnloadColumn(C);
	TArray<FLoadReq> ToLoad;
	for (int32 C : Want)
	{
		if (!bAll && ColPending.Contains(C)) continue;
		FLoadReq R; R.C = C;
		if (!ColLoaded[C]) { R.Score = ScoreOf(C); R.Band = BandOf(C); ToLoad.Add(R); continue; }
		if (bAll) continue;
		R.Band = BandOf(C);
		if ((R.Band & ~ColBuilt[C]) == 0) continue;
		R.Score = ScoreOf(C); R.bMore = true;   // someone went down: the cave levels around them
		ToLoad.Add(R);
	}
	ToLoad.Sort([](const FLoadReq& A, const FLoadReq& B) { return A.Score < B.Score; });
	for (TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& J : Handover) J->Score = ScoreOf(J->C);
	Handover.StableSort([](const TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& A, const TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& B) { return A->Score < B->Score; });
	const double TS0 = FPlatformTime::Seconds();
	const double BudgetS = bAll ? 1e9 : 0.004;
	int32 Loaded = 0;
	if (bAll)
	{
		for (const FLoadReq& P : ToLoad) { LoadColumn(P.C); ++Loaded; }
	}
	else
	{
		LoadQueue = MoveTemp(ToLoad);
		ToLoad.Reset();
		Loaded = DispatchBuilds();
	}
	if (bAll && ToLoad.Num() > Loaded) StreamT = 0.f;
	const double TS1 = FPlatformTime::Seconds();
	// the 3.2 m surface: tiles near the view, near players, and (server) near every creature
	const float TW = Tile * W;
	TSet<int32> Fine;
	auto AddFine = [&](const FVector2D& F, float Range)
	{
		const int32 R = FMath::CeilToInt(Range / TW) + 1;
		const int32 tx0 = FMath::FloorToInt((F.X - OX) / TW), ty0 = FMath::FloorToInt((F.Y - OY) / TW);
		for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		{
			const int32 tx = tx0 + dx, ty = ty0 + dy;
			if (tx < 0 || ty < 0 || tx >= NT || ty >= NT) continue;
			const FVector2D Ctr(OX + (tx + 0.5f) * TW, OY + (ty + 0.5f) * TW);
			if (FVector2D::DistSquared(F, Ctr) < FMath::Square(Range + TW * 0.75f)) Fine.Add(tx + NT * ty);
		}
	};
	for (const FVector2D& F : Views) AddFine(F, FineRange);
	for (const FVector2D& F : Players) AddFine(F, bLean ? DR : (bServer && Views.Num() == 0 ? PawnRange * 2.f : FineRange * 0.4f));   // lean: a stand-in only under the columns still cooking
	for (const FVector2D& F : Pawns) AddFine(F, PawnRange);
	for (int32 C = 0; C < ColLoaded.Num(); ++C) if (ColLoaded[C]) Fine.Add(((C % NCX) / Tile) + NT * ((C / NCX) / Tile));
	for (int32 T = 0; T < TileFine.Num(); ++T)
	{
		const uint8 Now = Fine.Contains(T) ? 1 : 0;
		if (TileFine[T] != Now)
		{
			TileFine[T] = Now;
			TileDirty[T] = 1;
			const int32 sx = (T % NT) / SuperN, sy = (T / NT) / SuperN;
			SuperDirty[sx + NS * sy] = 1;
		}
	}
	int32 TB = bAll ? 1 << 30 : 4, NTiles = 0;
	const bool bColBacklog = LoadQueue.Num() > 0 || ColPending.Num() > 0 || (bAll && ToLoad.Num() > Loaded);
	for (int32 T = 0; T < TileDirty.Num() && TB > 0; ++T) if (TileDirty[T]) { if (!bAll && bColBacklog && TileMeshes.Contains(T) && TileFine[T]) continue;   // re-cut it once the columns are in
		RebuildTile(T); --TB; ++NTiles; if (!bAll && FPlatformTime::Seconds() - TS0 > BudgetS * 2.0) { TB = 0; break; } }
	if (TB <= 0) StreamT = 0.f;
	const double TS2 = FPlatformTime::Seconds();
	int32 SB = bAll ? 1 << 30 : 1, NSup = 0;
	if (bLean) {}   // lean: no far surface at all
	else if (bAll || TS2 - TS0 < BudgetS * 2.0)   // the far surface waits for a quiet frame
	{
		for (int32 S = 0; S < SuperDirty.Num() && SB > 0; ++S) if (SuperDirty[S]) { RebuildSuper(S); --SB; ++NSup; }
	}
	else StreamT = 0.f;
	TrimCache();
	const double TS3 = FPlatformTime::Seconds();
	if (!bAll && TS3 - TS0 > 0.008)
		UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxStream slow total_ms=%.1f cols=%d (%.1f ms) tiles=%d (%.1f ms) super=%d (%.1f ms) backlog=%d"),
			(TS3 - TS0) * 1000.0, Loaded, (TS1 - TS0) * 1000.0, NTiles, (TS2 - TS1) * 1000.0, NSup, (TS3 - TS2) * 1000.0, LoadQueue.Num());
}

// v0.25: everything a column build reads, gathered on the game thread: shared column data already cached, and
// copies of the changed chunks in the 3 x 3 columns around it
TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe> AXeniaVoxelField::MakeColJob(int32 C, float Score, uint32 Band, bool bMore)
{
	TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe> J = MakeShared<FXeniaColJob, ESPMode::ThreadSafe>();
	J->C = C; J->Serial = ++JobSerial; J->WorldGen = WorldGen; J->Score = Score;
	J->Band = Band; J->bMore = bMore; J->Skip = bMore ? ColBuilt[C] : 0u;
	J->Ctx.ActorLoc = GetActorLocation();
	J->Ctx.bPlanet = AXeniaPlanet::Get(GetWorld()) != nullptr;
	const int32 cx = C % NCX, cy = C / NCX;
	J->Ctx.CX0 = cx; J->Ctx.CY0 = cy;
	const double Now = FPlatformTime::Seconds();
	for (int32 k = 0; k < 9; ++k)
	{
		const int32 nx = FMath::Clamp(cx + k % 3 - 1, 0, NCX - 1), ny = FMath::Clamp(cy + k / 3 - 1, 0, NCY - 1);
		if (const FColPtr* P = ColCache.Find(nx + NCX * ny)) { J->Cols[k] = *P; (*P)->Used = Now; }
		for (int32 cz = 0; cz < NCZ; ++cz)
		{
			const int32 Id = ChunkId(cx + k % 3 - 1, cy + k / 3 - 1, cz);
			if (Id >= 0 && ChunkSlot[Id] >= 0) { J->EditIds.Add(Id); J->EditCopies.Add(ChunkStore[ChunkSlot[Id]]); }
		}
	}
	for (int32 i = 0; i < J->EditIds.Num(); ++i) J->Ctx.Edits.Add(J->EditIds[i], J->EditCopies[i].GetData());
	for (int32 cz = 0; cz < NCZ; ++cz) J->Gens[cz] = ChunkGen.FindRef(ChunkId(cx, cy, cz));
	return J;
}

// pure (any thread): the missing column data, then the chunks of the column that can hold a surface and that
// matter: the land surface band, the levels near someone (Band) and anything that was changed
void AXeniaVoxelField::BuildColumn(FXeniaColJob& J)
{
	const double T0 = FPlatformTime::Seconds();
	const int32 cx = J.C % NCX, cy = J.C / NCX;
	for (int32 k = 0; k < 9; ++k)
	{
		if (!J.Cols[k]) { J.Cols[k] = MakeColumn(cx + k % 3 - 1, cy + k / 3 - 1, J.Ctx.bPlanet); J.bMadeCol[k] = true; }
		J.Ctx.Cols[k] = J.Cols[k].Get();
	}
	// up to just above the highest surface in this column neighbourhood (only air over it); solid deep interior
	// chunks with no 3D caves are skipped quickly inside BuildChunk
	int32 Hi = 0, Lo = SZ;
	for (int32 k = 0; k < 9; ++k)
	{
		const int32 nx = cx + k % 3 - 1, ny = cy + k / 3 - 1;
		if (nx < 0 || ny < 0 || nx >= NCX || ny >= NCY) continue;
		Hi = FMath::Max(Hi, J.Cols[k]->TopHi + 2);
		Lo = FMath::Min(Lo, J.Cols[k]->TopLo - 2);
	}
	const int32 CzB = FMath::Clamp(Hi / Chunk + 1, 0, NCZ - 1);
	// v0.25: the deep caves (down to bedrock, ~10 meshes a column) are built only where someone is near them:
	// handing them all over cost 6-10 ms of game thread per column
	const int32 CzA = FMath::Clamp(Lo / Chunk, 0, CzB);
	for (int32 cz = 0; cz < NCZ; ++cz)
	{
		const bool bEdited = J.Ctx.Edit(ChunkId(cx, cy, cz)) != nullptr;
		const bool bBand = ((J.Band >> cz) & 1u) != 0;
		bool bWant = J.bMore ? (bBand && ((J.Skip >> cz) & 1u) == 0) : (bBand || bEdited || cz >= CzA);
		if (cz > CzB && !bEdited) bWant = false;
		if (!bWant) continue;
		J.Built |= 1u << cz;
		FXeniaMeshPart& P = J.Parts.AddDefaulted_GetRef();
		P.Cz = cz;
		BuildChunk(J.Ctx, cx, cy, cz, P);
	}
	J.Built |= ~((2u << CzB) - 1u);   // the levels over the land are air: nothing to build
	if (J.Band == ~0u) J.Built = ~0u;
	J.BuildMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}

// the right now path (spawns, teleports, loading a save): build every level and hand over in one go
void AXeniaVoxelField::LoadColumn(int32 C, uint32 Band)
{
	if (!ColLoaded.IsValidIndex(C) || (ColLoaded[C] && (ColBuilt[C] & Band) == Band)) return;
	CancelColumn(C);
	TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe> J = MakeColJob(C, 0.f, Band, ColLoaded[C] != 0);
	BuildColumn(*J);
	const double Now = FPlatformTime::Seconds();
	for (int32 k = 0; k < 9; ++k)
		if (J->bMadeCol[k])
		{
			const int32 Key = FMath::Clamp(C % NCX + k % 3 - 1, 0, NCX - 1) + NCX * FMath::Clamp(C / NCX + k / 3 - 1, 0, NCY - 1);
			if (!ColCache.Contains(Key)) { J->Cols[k]->Used = Now; ColCache.Add(Key, J->Cols[k]); }
		}
	for (const FXeniaMeshPart& P : J->Parts) ApplyPart(C, P);
	for (int32 cz = 0; cz < NCZ; ++cz) DirtyChunks.Remove(ChunkId(C % NCX, C / NCX, cz));
	FinishColumn(C, J->Built);
}

void AXeniaVoxelField::FinishColumn(int32 C, uint32 Built)
{
	const bool bWas = ColLoaded[C] != 0;
	ColLoaded[C] = 1;
	ColBuilt[C] |= Built;
	ColPending.Remove(C);
	if (bWas) return;   // more levels of a loaded column: the stand-in is already gone
	const int32 NT = (NCX + Tile - 1) / Tile;
	const int32 T = ((C % NCX) / Tile) + NT * ((C / NCX) / Tile);
	if (TileDirty.IsValidIndex(T)) TileDirty[T] = 1;
}

void AXeniaVoxelField::CancelColumn(int32 C)
{
	ColPending.Remove(C);   // a build still running for it is thrown away when it comes back
	Handover.RemoveAll([C](const TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& J) { return J->C == C; });
}

void AXeniaVoxelField::CollectBuilt()
{
	if (!StreamShared) return;
	TArray<TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>> Got;
	{
		FScopeLock L(&StreamShared->Lock);
		Got = MoveTemp(StreamShared->Done);
		StreamShared->Done.Reset();
	}
	StreamShared->Running.RemoveAll([](const UE::Tasks::FTask& T) { return T.IsCompleted(); });
	const double Now = FPlatformTime::Seconds();
	for (TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& J : Got)
	{
		--JobsInFlight;
		StreamBuildMs = FMath::Max(StreamBuildMs, (float)J->BuildMs);
		if (!bGenerated || J->WorldGen != WorldGen || ColPending.FindRef(J->C) != J->Serial) continue;   // unloaded, redone or a new world
		for (int32 k = 0; k < 9; ++k)
			if (J->bMadeCol[k])
			{
				const int32 Key = FMath::Clamp(J->C % NCX + k % 3 - 1, 0, NCX - 1) + NCX * FMath::Clamp(J->C / NCX + k / 3 - 1, 0, NCY - 1);
				if (!ColCache.Contains(Key)) { J->Cols[k]->Used = Now; ColCache.Add(Key, J->Cols[k]); }
			}
		Handover.Add(J);
	}
	if (Got.Num()) Handover.StableSort([](const TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& A, const TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe>& B) { return A->Score < B->Score; });
}

// the only game-thread part of a streamed column: give its finished meshes to the renderer and physics, a few per frame
void AXeniaVoxelField::HandOver(int32 MaxMeshes)
{
	if (Handover.Num() == 0) return;
	TGuardValue<bool> CookGuard(bCookNow, false);   // collision cooks on a worker; the stand-in stays until it is in
	const double T0 = FPlatformTime::Seconds();
	int32 Made = 0;
	while (Handover.Num() && Made < MaxMeshes)
	{
		FXeniaColJob& J = *Handover[0];
		while (J.Next < J.Parts.Num() && Made < MaxMeshes)
		{
			const FXeniaMeshPart& P = J.Parts[J.Next++];
			const int32 Id = ChunkId(J.C % NCX, J.C / NCX, P.Cz);
			if (ChunkGen.FindRef(Id) != J.Gens[P.Cz]) { DirtyChunks.AddUnique(Id); continue; }   // dug while it was built: redo it here
			const double A0 = FPlatformTime::Seconds();
			if (ApplyPart(J.C, P)) { ++Made; ++J.Meshes; }
			const double PartMs = (FPlatformTime::Seconds() - A0) * 1000.0;
			J.GameMs += PartMs; J.MaxPartMs = FMath::Max(J.MaxPartMs, PartMs);
		}
		if (J.Next >= J.Parts.Num())
		{
			StreamColGameMs = FMath::Max(StreamColGameMs, (float)J.GameMs);
			if (J.GameMs > 4.0) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxStream slow column ms=%.1f gather=%.2f parts=%d meshes=%d worst_mesh=%.2f"), J.GameMs, J.GatherMs, J.Parts.Num(), J.Meshes, J.MaxPartMs);
			++StreamedColumns;
			FinishColumn(J.C, J.Built);
			Handover.RemoveAt(0);
		}
	}
	const float Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	StreamHandMs = FMath::Max(StreamHandMs, Ms);
	if (Ms > 4.f) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxStream slow hand-over ms=%.1f meshes=%d"), Ms, Made);
}

// v0.25: the hitch fix. A column build (noise, cells, surface nets: 100+ ms) runs on a worker; here we only gather
// its inputs. Runs every frame; few builds at a time, so the load order still decides what comes next.
int32 AXeniaVoxelField::DispatchBuilds()
{
	if (!bGenerated || LoadQueue.Num() == 0) return 0;
	if (!StreamShared) StreamShared = MakeShared<FXeniaStreamShared, ESPMode::ThreadSafe>();
	const int32 MaxJobs = FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads() - 1, 1, 6);
	TSharedPtr<FXeniaStreamShared, ESPMode::ThreadSafe> Sh = StreamShared;
	int32 N = 0, i = 0;
	for (; i < LoadQueue.Num() && JobsInFlight < MaxJobs && Handover.Num() < MaxJobs * 2; ++i)
	{
		const FLoadReq& R = LoadQueue[i];
		const int32 C = R.C;
		if (ColPending.Contains(C) || (ColLoaded[C] != 0) != R.bMore) continue;   // taken care of since
		const double G0 = FPlatformTime::Seconds();
		TSharedPtr<FXeniaColJob, ESPMode::ThreadSafe> J = MakeColJob(C, R.Score, R.Band, R.bMore);
		J->GameMs = J->GatherMs = (FPlatformTime::Seconds() - G0) * 1000.0;
		ColPending.Add(C, J->Serial);
		++JobsInFlight; ++N;
		Sh->Running.Add(UE::Tasks::Launch(UE_SOURCE_LOCATION, [J, Sh]()
		{
			BuildColumn(*J);
			FScopeLock L(&Sh->Lock);
			Sh->Done.Add(J);
		}, UE::Tasks::ETaskPriority::BackgroundHigh));
	}
	LoadQueue.RemoveAt(0, i);
	return N;
}

void AXeniaVoxelField::WaitForBuilds()
{
	if (!StreamShared) return;
	for (UE::Tasks::FTask& T : StreamShared->Running) T.Wait();
	StreamShared->Running.Reset();
}

void AXeniaVoxelField::UnloadColumn(int32 C)
{
	if (!ColLoaded.IsValidIndex(C)) return;
	const bool bPart = ColPending.Contains(C);
	CancelColumn(C);
	if (!ColLoaded[C] && !bPart) return;
	ColLoaded[C] = 0;
	ColBuilt[C] = 0;
	const int32 cx = C % NCX, cy = C / NCX;
	for (int32 cz = 0; cz < NCZ; ++cz)
	{
		const int32 Id = ChunkId(cx, cy, cz);
		if (UProceduralMeshComponent* M = ChunkMeshes.FindRef(Id)) { M->DestroyComponent(); ChunkMeshes.Remove(Id); }
	}
	const int32 NT = (NCX + Tile - 1) / Tile;
	const int32 T = (cx / Tile) + NT * (cy / Tile);
	if (TileDirty.IsValidIndex(T)) TileDirty[T] = 1;
}

namespace
{
	struct FGroundBuild
	{
		TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tn;
	};
}

// a grid patch of the ground (cells X0..X0+Count*Step, same for Y), with skirts hanging Skirt cm on its edges
static void AddGroundPatch(const AXeniaVoxelField* F, FGroundBuild& B, int32 X0, int32 Y0, int32 Count, int32 Step, float Skirt, const FVector& ActorLoc, const AXeniaPlanet* Pl)
{
	const float S = (float)AXeniaVoxelField::CellCm;
	const int32 N = Count + 1, First = B.V.Num();
	// v0.23 perf: sample each grid height once (it was five times per vertex), with a one-step border for the normals
	const int32 NB = N + 2;
	TArray<float> Hg; Hg.SetNumUninitialized(NB * NB);
	for (int32 j = 0; j < NB; ++j)
		for (int32 i = 0; i < NB; ++i)
			Hg[i + NB * j] = F->SurfaceZ(AXeniaVoxelField::OX + (X0 + (i - 1) * Step) * S, AXeniaVoxelField::OY + (Y0 + (j - 1) * Step) * S);
	auto Hi = [&](int32 i, int32 j) { return Hg[(i + 1) + NB * (j + 1)]; };
	for (int32 j = 0; j < N; ++j)
		for (int32 i = 0; i < N; ++i)
		{
			const int32 GX = X0 + i * Step, GY = Y0 + j * Step;
			const float Z = Hi(i, j) - 10.f;
			const FVector Wp(AXeniaVoxelField::OX + GX * S, AXeniaVoxelField::OY + GY * S, Z);
			const float Dx = Hi(i + 1, j) - Hi(i - 1, j), Dy = Hi(i, j + 1) - Hi(i, j - 1);
			const FVector Nn = FVector(-Dx / (2.f * Step * S), -Dy / (2.f * Step * S), 1.f).GetSafeNormal();
			FLinearColor Col = XeniaWorld::Palette(Wp.X, Wp.Y);
			if (Nn.Z < 0.55f) Col = FMath::Lerp(Col, XeniaWorld::CliffColor(Wp.X, Wp.Y) * 1.2f, 0.6f);   // epic biomes: each biome's own cliff rock
			if (XeniaWorld::LavaAt(Wp.X, Wp.Y)) Col = FLinearColor(1.f, 0.05f, 0.f);   // lava rivers glow from afar too (same marker)
			Col.A = 1.f;
			if (Pl)
			{
				const float Sea = Pl->SeaZ(Wp.X, Wp.Y);
				if (Wp.Z < Sea - 30.f) { Col = Col * 0.78f; Col.A = 1.f; }
				else if (Wp.Z < Sea + 25.f) { Col = FMath::Lerp(Col, FLinearColor(0.35f, 0.42f, 0.38f), 0.22f); Col.A = 0.85f; }
			}
			B.V.Add(Wp - ActorLoc); B.N.Add(Nn); B.UV.Add(FVector2D(Wp.X / 400.f, Wp.Y / 400.f)); B.C.Add(Col);
			B.Tn.Add(FProcMeshTangent(FVector::CrossProduct(Nn, FVector(0, 1, 0)).GetSafeNormal(), false));
		}
	for (int32 j = 0; j < N - 1; ++j)
		for (int32 i = 0; i < N - 1; ++i)
		{
			const int32 A = First + i + N * j, Bq = A + 1, C = A + N + 1, D = A + N;
			B.T.Add(A); B.T.Add(D); B.T.Add(C); B.T.Add(A); B.T.Add(C); B.T.Add(Bq);
		}
	if (Skirt <= 0.f) return;
	// skirts: each edge vertex gets a twin hanging below; both windings so it shows from either side
	auto Edge = [&](int32 I0, int32 Stride)
	{
		for (int32 k = 0; k < N - 1; ++k)
		{
			const int32 A = I0 + k * Stride, Bv = A + Stride;
			const int32 A2 = B.V.Num();
			// copies first: Add(Arr[i]) from the same array is unsafe when it grows
			for (const int32 Src : { A, Bv })
			{
				const FVector V = B.V[Src] - FVector(0, 0, Skirt); const FVector Nn = B.N[Src]; const FVector2D Uv = B.UV[Src];
				const FLinearColor Cc = B.C[Src]; const FProcMeshTangent Tt = B.Tn[Src];
				B.V.Add(V); B.N.Add(Nn); B.UV.Add(Uv); B.C.Add(Cc); B.Tn.Add(Tt);
			}
			const int32 B2 = A2 + 1;
			B.T.Add(A); B.T.Add(Bv); B.T.Add(B2); B.T.Add(A); B.T.Add(B2); B.T.Add(A2);
			B.T.Add(A); B.T.Add(B2); B.T.Add(Bv); B.T.Add(A); B.T.Add(A2); B.T.Add(B2);
		}
	};
	Edge(First, 1); Edge(First + N * (N - 1), 1); Edge(First, N); Edge(First + N - 1, N);
}

void AXeniaVoxelField::RebuildTile(int32 T)
{
	if (!TileDirty.IsValidIndex(T)) return;
	const int32 NT = (NCX + Tile - 1) / Tile;
	const int32 tx = T % NT, ty = T / NT;
	UProceduralMeshComponent* M = TileMeshes.FindRef(T);
	// the stand-in surface is what you stand on until the full meshes of a newly loaded column have their collision:
	// cutting it out while those still cook off the game thread left a moment with no ground at all (things fell through)
	if (M)
		for (int32 cy = ty * Tile; cy < FMath::Min((ty + 1) * Tile, NCY); ++cy)
			for (int32 cx = tx * Tile; cx < FMath::Min((tx + 1) * Tile, NCX); ++cx)
				if (ColLoaded[cx + NCX * cy])
					for (int32 cz = 0; cz < NCZ; ++cz)
						if (const UProceduralMeshComponent* C = ChunkMeshes.FindRef(ChunkId(cx, cy, cz)))
							if (!C->BodyInstance.IsValidBodyInstance() && ++TileCookWait.FindOrAdd(T) < 40) return;   // still cooking: next pass (stays dirty, ~10 s at most)
	TileCookWait.Remove(T);
	TileDirty[T] = 0;
	FGroundBuild B;
	if (TileFine[T])
	{
		AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
		for (int32 cy = ty * Tile; cy < FMath::Min((ty + 1) * Tile, NCY); ++cy)
			for (int32 cx = tx * Tile; cx < FMath::Min((tx + 1) * Tile, NCX); ++cx)
				if (InWorld(cx, cy) && !ColLoaded[cx + NCX * cy])
					AddGroundPatch(this, B, cx * Chunk, cy * Chunk, Chunk / 4, 4, 150.f, GetActorLocation(), Pl);
	}
	if (B.T.Num() == 0) { if (M) { M->DestroyComponent(); TileMeshes.Remove(T); } return; }
	if (!M) { M = NewGroundMesh(true); TileMeshes.Add(T, M); }
	M->CreateMeshSection_LinearColor(0, B.V, B.T, B.N, B.UV, B.C, B.Tn, true);
	if (bLean) LeanMesh(M);
	SetGroundMat(M);
}

void AXeniaVoxelField::RebuildSuper(int32 Si)
{
	if (!SuperDirty.IsValidIndex(Si)) return;
	SuperDirty[Si] = 0;
	if (bLean) { if (UProceduralMeshComponent* Old = SuperMeshes.FindRef(Si)) { Old->DestroyComponent(); SuperMeshes.Remove(Si); } return; }   // lean server: no far surface
	const int32 NT = (NCX + Tile - 1) / Tile, NS = (NT + SuperN - 1) / SuperN;
	const int32 sx = Si % NS, sy = Si / NS;
	UProceduralMeshComponent* M = SuperMeshes.FindRef(Si);
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	FGroundBuild B;
	const int32 TC = Tile * Chunk;   // cells per tile
	for (int32 ty = sy * SuperN; ty < FMath::Min((sy + 1) * SuperN, NT); ++ty)
		for (int32 tx = sx * SuperN; tx < FMath::Min((sx + 1) * SuperN, NT); ++tx)
		{
			if (TileFine[tx + NT * ty]) continue;
			if (!InWorld(tx * Tile + Tile / 2, ty * Tile + Tile / 2) && !InWorld(tx * Tile, ty * Tile)) continue;
			AddGroundPatch(this, B, tx * TC, ty * TC, TC / 32, 32, 1200.f, GetActorLocation(), Pl);
		}
	if (B.T.Num() == 0) { if (M) { M->DestroyComponent(); SuperMeshes.Remove(Si); } return; }
	// far ground: collision only on the server (creatures far from players stand on it)
	if (!M)
	{
		M = NewGroundMesh(HasAuthority()); M->SetCastShadow(false); SuperMeshes.Add(Si, M);
		if (HasAuthority())
		{
			// the far surface is coarse (25 m grid) and can sit a metre off the real ground: it answers traces (far creatures
			// find their footing on it) but never holds up a person, a vehicle or a loose rock. Clients never had it at all.
			M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			M->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			M->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
			M->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
			M->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
			M->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
	}
	M->bUseAsyncCooking = true;
	M->CreateMeshSection_LinearColor(0, B.V, B.T, B.N, B.UV, B.C, B.Tn, HasAuthority());
	SetGroundMat(M);
}

int32 AXeniaVoxelField::CollapseAround(FCell Index)
{
	LastFell = 0;
	int32 X, Y, Z;
	if (!HasAuthority() || !Coords(Index, X, Y, Z)) return 0;
	TSet<FCell> Seen;
	int32 Fell = 0;
	const int32 Nbr[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
	for (int32 n = 0; n < 6; ++n)
	{
		const int32 SX0 = X + Nbr[n][0], SY0 = Y + Nbr[n][1], SZ0 = Z + Nbr[n][2];
		if (SX0 < 0 || SY0 < 0 || SZ0 < 0 || SX0 >= SX || SY0 >= SY || SZ0 >= SZ) continue;
		const FCell Start = IXYZ(SX0, SY0, SZ0);
		if (Seen.Contains(Start) || !XeniaMatter::IsSolid(CellAt(Start))) continue;
		// flood the piece this neighbour belongs to; it is held up if it reaches bedrock, the field edge, or is big
		TArray<FCell> Piece; Piece.Reserve(256);
		TSet<FCell> Local; Local.Add(Start); Piece.Add(Start);
		bool bHeld = false;
		for (int32 q = 0; q < Piece.Num() && !bHeld; ++q)
		{
			int32 px, py, pz; Coords(Piece[q], px, py, pz);
			if (pz == 0 || CellAt(Piece[q]) == Bedrock || px == 0 || py == 0 || px == SX - 1 || py == SY - 1) { bHeld = true; break; }
			for (int32 k = 0; k < 6 && !bHeld; ++k)
			{
				const int32 nx = px + Nbr[k][0], ny = py + Nbr[k][1], nz = pz + Nbr[k][2];
				if (nx < 0 || ny < 0 || nz < 0 || nx >= SX || ny >= SY || nz >= SZ) continue;
				const FCell J = IXYZ(nx, ny, nz);
				if (!XeniaMatter::IsSolid(CellAt(J)) || Local.Contains(J)) continue;
				if (Seen.Contains(J)) { bHeld = true; break; }   // joined to a piece already found to be held
				Local.Add(J); Piece.Add(J);
				if (Piece.Num() > FloodLimit) bHeld = true;
			}
		}
		Seen.Append(Local);
		if (bHeld) continue;
		// it falls: small pieces become real physics chunks, big ones drop as one block
		UWorld* W = GetWorld();
		if (Piece.Num() <= 48)
		{
			for (FCell I : Piece)
			{
				const uint8 M = CellAt(I);
				const FVector At = CellCenter(I);
				SetCell(I, Air, true);
				MulticastCell(I, Air);
				Burning.Remove(I);
				if (W) AXeniaDebris::SpawnChunk(W, At, M, FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), -40.f));
				++Fell;
			}
		}
		else
		{
			TSet<FCell> InPiece(Piece);
			int32 Drop = SZ;
			for (FCell I : Piece)
			{
				int32 px, py, pz; Coords(I, px, py, pz);
				int32 d = 0;
				while (pz - d - 1 >= 0)
				{
					const FCell B = IXYZ(px, py, pz - d - 1);
					if (XeniaMatter::IsSolid(CellAt(B)) && !InPiece.Contains(B)) break;
					if (InPiece.Contains(B)) { d = SZ; break; }   // the cell below is part of the piece: not the bottom
					++d;
				}
				if (d < SZ) Drop = FMath::Min(Drop, d);
			}
			if (Drop <= 0 || Drop >= SZ) continue;
			Piece.Sort([&](FCell A, FCell B) { return A < B; });   // low Z first (Z is the slowest index)
			for (FCell I : Piece)
			{
				const uint8 M = CellAt(I);
				const FCell Dest = I - (FCell)SX * SY * Drop;
				SetCell(I, Air, true); MulticastCell(I, Air);
				SetCell(Dest, M, true); MulticastCell(Dest, M);
				Burning.Remove(I);
				++Fell;
			}
			if (W) AXeniaFX::Burst(W, CellCenter(Piece[0]), XeniaMatter::Color(Stone), 120.f, 0.5f, 10);
		}
	}
	LastFell = Fell;
	if (Fell)
	{
		UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox collapse at=%s fell=%d"), *CellCenter(Index).ToCompactString(), Fell);
		PersistSoon();
	}
	return Fell;
}

bool AXeniaVoxelField::IsFarGround(const UPrimitiveComponent* C) const
{
	for (const auto& P : SuperMeshes) if (P.Value.Get() == C) return true;
	return false;
}

int32 AXeniaVoxelField::FarGroundBlockingPawns() const
{
	int32 N = 0;
	for (const auto& P : SuperMeshes)
		if (const UProceduralMeshComponent* M = P.Value.Get())
			if (M->IsCollisionEnabled() && M->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block) ++N;
	return N;
}
