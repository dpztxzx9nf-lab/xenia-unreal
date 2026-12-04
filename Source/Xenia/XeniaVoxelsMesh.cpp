#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaObjects.h"
#include "XeniaPhysics.h"
#include "XeniaFX.h"
#include "XeniaFeel.h"
#include "XeniaBase.h"
#include "XeniaCaveData.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaVoxMesh, Log, All);

// v0.22: the landing is real matter. The ground you see and stand on is built from the cells (smooth surface nets),
// so a hole you dig is a hole in the world, not a decal on a fake floor.

namespace
{
	UStaticMeshComponent* FindSlice(UWorld* W)
	{
		if (!W) return nullptr;
		for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
			if (UStaticMeshComponent* C = It->GetStaticMeshComponent())
				if (C->GetStaticMesh() && C->GetStaticMesh()->GetName() == TEXT("SM_Terrain")) return C;
		return nullptr;
	}
}

namespace
{
	uint32 VoxHash(int32 X, int32 Y, int32 Z, int32 S)
	{
		uint32 H = (uint32)(X * 73856093) ^ (uint32)(Y * 19349663) ^ (uint32)(Z * 83492791) ^ (uint32)(S * 39916801);
		H ^= H >> 13; H *= 1274126177u; H ^= H >> 16; return H;
	}
	constexpr float SliceHalf = 15000.f;   // the old baked landing patch
	constexpr int32 GridStep = 4;          // the land function is sampled every 4 cells and blended between
}

// ---------------------------------------------------------------- the generated ground

bool AXeniaVoxelField::InWorld(int32 CX, int32 CY) const
{
	if (CX < 0 || CY < 0 || CX >= NCX || CY >= NCY) return false;
	const float W = Chunk * (float)CellCm;
	const float X = OX + (CX + 0.5f) * W, Y = OY + (CY + 0.5f) * W;
	return X * X + Y * Y < FMath::Square(XeniaWorld::WorldHalf + W);
}

float AXeniaVoxelField::LandAt(int32 GX, int32 GY) const
{
	const float X = OX + (GX * GridStep + 0.5f) * CellCm, Y = OY + (GY * GridStep + 0.5f) * CellCm;
	if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld())) return Pl->LandZ(X, Y);
	return XeniaWorld::LandHeight(X, Y);
}

void AXeniaVoxelField::SampleCore()
{
	if (CoreH.Num() == CoreCells * CoreCells) return;
	const double T0 = FPlatformTime::Seconds();
	CoreH.SetNumUninitialized(CoreCells * CoreCells);
	CoreHole.Init(false, CoreCells * CoreCells);
	CaveAir.Reset();
	CaveSurf.Reset();
	UStaticMeshComponent* Slice = FindSlice(GetWorld());
	const int32 CX0 = FMath::RoundToInt((-SliceHalf - OX) / CellCm), CY0 = FMath::RoundToInt((-SliceHalf - OY) / CellCm);
	const FCollisionQueryParams TQ(SCENE_QUERY_STAT(XeniaVoxGround), true);
	int32 Hits = 0;
	for (int32 y = 0; y < CoreCells; ++y)
		for (int32 x = 0; x < CoreCells; ++x)
		{
			const float WX = OX + (CX0 + x + 0.5f) * CellCm, WY = OY + (CY0 + y + 0.5f) * CellCm;
			FHitResult H;
			float Z = 0.f;
			if (Slice && Slice->LineTraceComponent(H, FVector(WX, WY, 20000.f), FVector(WX, WY, -20000.f), TQ))
			{
				Z = H.ImpactPoint.Z; ++Hits;
				// v0.23: the baked slice is shallow over the lagoon (the old basin mesh made it deep); keep the planet's basin there
				if (WY < AXeniaPlanet::CoastY + AXeniaPlanet::BeachWidth)
					if (const AXeniaPlanet* PlB = AXeniaPlanet::Get(GetWorld())) Z = FMath::Min(Z, PlB->LandZ(WX, WY));
			}
			else
			{
				CoreHole[x + CoreCells * y] = true;
				const int32 X = CX0 + x, Y = CY0 + y;
				const float Fx = (float)X / GridStep, Fy = (float)Y / GridStep;
				const int32 Ix = (int32)Fx, Iy = (int32)Fy;
				Z = FMath::Lerp(FMath::Lerp(LandAt(Ix, Iy), LandAt(Ix + 1, Iy), Fx - Ix), FMath::Lerp(LandAt(Ix, Iy + 1), LandAt(Ix + 1, Iy + 1), Fx - Ix), Fy - Iy);
			}
			CoreH[x + CoreCells * y] = Z;
		}
	// the caves become real air in the rock: walk each column through the old cave walls and keep the open spans
	int32 CaveCols = 0, BadCols = 0, Fixed = 0;
	TArray<int64> Bad;
	const float Cell = (float)CellCm;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("XeniaCave"))) continue;
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh()) continue;
		const FBox B = C->Bounds.GetBox();
		const int32 XA = FMath::Clamp(FMath::FloorToInt((B.Min.X - OX) / Cell), 0, SX - 1), XB = FMath::Clamp(FMath::CeilToInt((B.Max.X - OX) / Cell), 0, SX - 1);
		const int32 YA = FMath::Clamp(FMath::FloorToInt((B.Min.Y - OY) / Cell), 0, SY - 1), YB = FMath::Clamp(FMath::CeilToInt((B.Max.Y - OY) / Cell), 0, SY - 1);
		const float Top = B.Max.Z + 50.f, Bot = B.Min.Z - 50.f;
		const FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaVoxCave), true);
		for (int32 Y = YA; Y <= YB; ++Y)
			for (int32 X = XA; X <= XB; ++X)
			{
				const int64 Col = (int64)X + (int64)SX * Y;
				const float WX = OX + (X + 0.5f) * Cell, WY = OY + (Y + 0.5f) * Cell;
				TArray<float> Zs;
				FHitResult H;
				float Z = Top;
				for (int32 k = 0; k < 24 && C->LineTraceComponent(H, FVector(WX, WY, Z), FVector(WX, WY, Bot), Q); ++k) { Zs.Add(H.ImpactPoint.Z); Z = H.ImpactPoint.Z - 0.5f; }
				Z = Bot;
				for (int32 k = 0; k < 24 && C->LineTraceComponent(H, FVector(WX, WY, Z), FVector(WX, WY, Top), Q); ++k) { Zs.Add(H.ImpactPoint.Z); Z = H.ImpactPoint.Z + 0.5f; }
				if (Zs.Num() == 0) continue;
				Zs.Sort([](float A, float Bz) { return A > Bz; });
				TArray<float> U;
				for (float V : Zs) if (U.Num() == 0 || U.Last() - V > 1.5f) U.Add(V);
				const int32 cx = X - CX0, cy = Y - CY0;
				const bool bCore = cx >= 0 && cy >= 0 && cx < CoreCells && cy < CoreCells;
				const bool bHole = bCore && CoreHole[cx + CoreCells * cy];
				float Surf = CellSurface(X, Y);
				bool bAirNow = false;
				int32 i = 0;
				if (bHole) { Surf = U[0]; CaveSurf.Add(Col, Surf); i = 1; }
				else { while (i < U.Num() && U[i] > Surf - 30.f) ++i; }   // patch over solid ground
				TArray<FVector2f> Spans;
				float OpenTop = 0.f;
				for (; i < U.Num(); ++i)
				{
					if (!bAirNow) { OpenTop = U[i]; bAirNow = true; }
					else { Spans.Add(FVector2f(U[i], OpenTop)); bAirNow = false; }
				}
				if (bAirNow) { ++BadCols; Bad.Add(Col); continue; }   // an odd crossing count: borrow a neighbour's spans below
				if (Spans.Num()) { CaveAir.FindOrAdd(Col).Append(Spans); ++CaveCols; }
			}
	}
	for (int64 Col : Bad)
	{
		const int64 X = Col % SX, Y = Col / SX;
		for (int32 R = 1; R <= 2; ++R)
		{
			const TArray<FVector2f>* Best = nullptr;
			for (int32 dy = -R; dy <= R && !Best; ++dy) for (int32 dx = -R; dx <= R && !Best; ++dx)
				Best = CaveAir.Find((X + dx) + (int64)SX * (Y + dy));
			if (Best) { TArray<FVector2f> Copy = *Best; CaveAir.Add(Col, Copy); ++Fixed; break; }
		}
	}
	UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox landing sampled hits=%d holes=%d cave_cols=%d cave_odd=%d fixed=%d ms=%.0f"),
		Hits, CoreHole.CountSetBits(), CaveCols, BadCols, Fixed, (FPlatformTime::Seconds() - T0) * 1000.0);
}

float AXeniaVoxelField::CellSurface(int32 X, int32 Y) const
{
	X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
	if (CaveSurf.Num()) if (const float* S = CaveSurf.Find((int64)X + (int64)SX * Y)) return *S;
	float Z;
	if (X % GridStep == 0 && Y % GridStep == 0) Z = LandAt(X / GridStep, Y / GridStep);   // on the grid: no blend needed
	else
	{
		const float Fx = (float)X / GridStep, Fy = (float)Y / GridStep;
		const int32 Ix = (int32)Fx, Iy = (int32)Fy;
		Z = FMath::Lerp(FMath::Lerp(LandAt(Ix, Iy), LandAt(Ix + 1, Iy), Fx - Ix), FMath::Lerp(LandAt(Ix, Iy + 1), LandAt(Ix + 1, Iy + 1), Fx - Ix), Fy - Iy);
	}
	if (CoreH.Num() == CoreCells * CoreCells)
	{
		const int32 CX0 = FMath::RoundToInt((-SliceHalf - OX) / CellCm), CY0 = FMath::RoundToInt((-SliceHalf - OY) / CellCm);
		const float WX = OX + (X + 0.5f) * CellCm, WY = OY + (Y + 0.5f) * CellCm;
		const float Box = FMath::Max(FMath::Abs(WX), FMath::Abs(WY));
		const int32 cx = FMath::Clamp(X - CX0, 0, CoreCells - 1), cy = FMath::Clamp(Y - CY0, 0, CoreCells - 1);
		if (Box < SliceHalf) return CoreH[cx + CoreCells * cy];
		if (Box < SliceHalf + 2500.f) Z = FMath::Lerp(CoreH[cx + CoreCells * cy], Z, FMath::SmoothStep(0.f, 1.f, (Box - SliceHalf) / 2500.f));
	}
	return Z;
}

float AXeniaVoxelField::SurfaceZ(float X, float Y) const
{
	return CellSurface(FMath::FloorToInt((X - OX) / CellCm), FMath::FloorToInt((Y - OY) / CellCm));
}

const AXeniaVoxelField::FColData& AXeniaVoxelField::ColumnData(int32 CX, int32 CY) const
{
	CX = FMath::Clamp(CX, 0, NCX - 1); CY = FMath::Clamp(CY, 0, NCY - 1);
	const int32 Key = CX + NCX * CY;
	if (const TUniquePtr<FColData>* P = ColCache.Find(Key)) { (*P)->Used = CacheNow > 0.0 ? CacheNow : FPlatformTime::Seconds(); return **P; }
	TUniquePtr<FColData> D = MakeUnique<FColData>();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	// the land function on the 4-cell grid this column needs (shared math with CellSurface, so seams match)
	const int32 G0x = (CX * Chunk) / GridStep, G0y = (CY * Chunk) / GridStep, GN = Chunk / GridStep + 2;
	TArray<float> G; G.SetNumUninitialized(GN * GN);
	for (int32 j = 0; j < GN; ++j) for (int32 i = 0; i < GN; ++i) G[i + GN * j] = LandAt(G0x + i, G0y + j);
	const bool bNearCore = CoreH.Num() > 0 && FMath::Abs(OX + (CX + 0.5f) * Chunk * CellCm) < SliceHalf + 5000.f && FMath::Abs(OY + (CY + 0.5f) * Chunk * CellCm) < SliceHalf + 5000.f;
	for (int32 y = 0; y < Chunk; ++y)
		for (int32 x = 0; x < Chunk; ++x)
		{
			const int32 X = CX * Chunk + x, Y = CY * Chunk + y;
			float Z;
			if (bNearCore || CaveSurf.Contains((int64)X + (int64)SX * Y)) Z = CellSurface(X, Y);
			else
			{
				const float Fx = (float)X / GridStep - G0x, Fy = (float)Y / GridStep - G0y;
				const int32 Ix = (int32)Fx, Iy = (int32)Fy;
				Z = FMath::Lerp(FMath::Lerp(G[Ix + GN * Iy], G[Ix + 1 + GN * Iy], Fx - Ix), FMath::Lerp(G[Ix + GN * (Iy + 1)], G[Ix + 1 + GN * (Iy + 1)], Fx - Ix), Fy - Iy);
			}
			const int32 L = x + Chunk * y;
			D->H[L] = Z;
			D->Top[L] = (uint16)FMath::Clamp(FMath::RoundToInt((Z - OZ) / CellCm), 1, SZ - 1);
			const float WX = OX + (X + 0.5f) * CellCm, WY = OY + (Y + 0.5f) * CellCm;
			D->Shore[L] = (Pl && Z < Pl->SeaZ(WX, WY) + 45.f) ? 1 : 0;
			if (CaveAir.Num()) if (const TArray<FVector2f>* Sp = CaveAir.Find((int64)X + (int64)SX * Y))
			{
				D->bCave = true;
				for (const FVector2f& A : *Sp)
				{
					D->CaveLo = FMath::Min(D->CaveLo, FMath::FloorToInt((FMath::Min(A.X, A.Y) - OZ) / CellCm) - 1);
					D->CaveHi = FMath::Max(D->CaveHi, FMath::CeilToInt((FMath::Max(A.X, A.Y) - OZ) / CellCm) + 1);
				}
			}
		}
	for (int32 L = 0; L < Chunk * Chunk; ++L) { D->TopLo = FMath::Min(D->TopLo, (int32)D->Top[L]); D->TopHi = FMath::Max(D->TopHi, (int32)D->Top[L]); }
	D->Used = FPlatformTime::Seconds();
	return *ColCache.Add(Key, MoveTemp(D));
}

void AXeniaVoxelField::TrimCache()
{
	if (ColCache.Num() < 6000) return;
	const double Now = FPlatformTime::Seconds();
	TArray<int32> Drop;
	for (const auto& P : ColCache)
		if (!(ColLoaded.IsValidIndex(P.Key) && ColLoaded[P.Key]) && Now - P.Value->Used > 20.0) Drop.Add(P.Key);
	for (int32 K : Drop) ColCache.Remove(K);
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
uint8 AXeniaVoxelField::GenCellIn(const FColData& D, int32 X, int32 Y, int32 Z) const
{
	if (Z < 0) return Bedrock;
	if (Z >= SZ) return Air;
	const int32 L = (X % Chunk) + Chunk * (Y % Chunk);
	const int32 H = D.Top[L];
	if (Z >= H) return Air;
	if (Z >= 1 && D.bCave)
		if (const TArray<FVector2f>* Sp = CaveAir.Find((int64)X + (int64)SX * Y))
		{
			const float Cz = OZ + (Z + 0.5f) * CellCm;
			for (const FVector2f& A : *Sp) if (Cz > A.X && Cz < A.Y) return Air;
		}
	if (OreCells.Num()) if (const uint8* O = OreCells.Find(IXYZ(X, Y, Z))) return *O;
	const int32 Depth = H - 1 - Z;
	uint8 M;
	if (Z == 0) M = Bedrock;
	else if (D.Shore[L] && Depth <= 2) M = Sand;
	else if (Depth <= 1) M = Dirt;
	else M = Stone;
	if (Z > 0 && Depth >= 2)
	{
		// ore comes in veins: a coarse 4-cell blob hash, then a fine one inside it
		const uint32 Blob = VoxHash(X >> 2, Y >> 2, Z >> 2, SeedRep);
		const uint32 Fine = VoxHash(X, Y, Z, SeedRep + 17);
		const float B = (Blob % 1000) / 1000.f, F = (Fine % 1000) / 1000.f;
		if (F < 0.55f)
		{
			if (Depth >= 22 && B < 0.035f) M = Voidstone;
			else if (Depth >= 14 && B < 0.06f) M = Emberite;
			else if (Depth >= 7 && B < 0.09f) M = Cobaltine;
			else if (B < 0.12f) M = Ferrite;
		}
	}
	return M;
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
	ChunkSlot.Init(-1, NCX * NCY * NCZ);
	ChunkStore.Reset();
	OreCells.Reset();
	ColCache.Reset();
	CellHP.Reset();
	Burning.Reset();
	EditIndex.Reset();
	SampleCore();
	ColCache.Reset();   // the cave mouths changed some heights while sampling
	bGenerated = true;
	// ore the old cave nodes stood on is now part of the rock around them
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
	{
		const XeniaCaveData::FCave& Cv = XeniaCaveData::Caves[c];
		for (int32 o = 0; o < Cv.NumOres; ++o)
		{
			const FVector P = Cv.Ores[o];
			const uint8 Ore = (uint8)(Ferrite + FMath::Clamp((int32)((-P.Z) / 800.f), 0, 3));
			int32 PX, PY, PZ;
			if (!WorldToCell(P, PX, PY, PZ)) continue;
			for (int32 dz = -3; dz <= 3; ++dz) for (int32 dy = -3; dy <= 3; ++dy) for (int32 dx = -3; dx <= 3; ++dx)
			{
				const int32 X = PX + dx, Y = PY + dy, Z = PZ + dz;
				if (X < 0 || Y < 0 || Z < 1 || X >= SX || Y >= SY || Z >= SZ) continue;
				const FCell I = IXYZ(X, Y, Z);
				if (OreCells.Contains(I)) continue;
				const uint8 Was = GenCell(X, Y, Z);
				if (Was != Stone && Was != Dirt) continue;
				if (FVector::Dist(CellCenter(I), P) < 230.f + 60.f * (VoxHash(X, Y, Z, 5) % 3)) OreCells.Add(I, Ore);
			}
		}
	}
	ColLoaded.Init(0, NCX * NCY);
	ColWant.Init(0, NCX * NCY);
	const int32 NT = (NCX + Tile - 1) / Tile, NS = (NT + SuperN - 1) / SuperN;
	TileFine.Init(0, NT * NT);
	TileDirty.Init(0, NT * NT);
	SuperDirty.Init(1, NS * NS);
	AppliedEdits = 0;
	UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox generated world cells=%dx%dx%d ore_cells=%d ms=%.0f"), SX, SY, SZ, OreCells.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

bool AXeniaVoxelField::SolidC(int32 X, int32 Y, int32 Z) const
{
	if (Z < 0) return true;
	if (Z >= SZ) return false;
	X = FMath::Clamp(X, 0, SX - 1);
	Y = FMath::Clamp(Y, 0, SY - 1);
	return XeniaMatter::IsSolid(CellAt(IXYZ(X, Y, Z)));
}

UProceduralMeshComponent* AXeniaVoxelField::NewGroundMesh(bool bCollide)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
	M->SetupAttachment(RootComponent);
	M->SetCanEverAffectNavigation(false);
	M->SetCastShadow(true);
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
	M->RegisterComponent();
	return M;
}

void AXeniaVoxelField::SetGroundMat(UProceduralMeshComponent* M)
{
	if (!GroundMI)
		if (UMaterialInterface* Tm = XeniaFeel::LookMat(TEXT("M_XTerrain")))
		{
			GroundMI = UMaterialInstanceDynamic::Create(Tm, this);
			GroundMI->SetScalarParameterValue(TEXT("UseVC"), 1.f);
		}
	if (GroundMI && M) M->SetMaterial(0, GroundMI);
}

void AXeniaVoxelField::RemeshChunk(int32 CX, int32 CY, int32 CZ)
{
	const double RT0 = FPlatformTime::Seconds();
	const int32 Id = ChunkId(CX, CY, CZ);
	if (Id < 0 || !bGenerated) return;
	if (!ColLoaded.IsValidIndex(CX + NCX * CY) || !ColLoaded[CX + NCX * CY]) return;   // not near anyone: the stand-in shows
	const int32 X0 = CX * Chunk, Y0 = CY * Chunk, Z0 = CZ * Chunk;
	const int32 X1 = FMath::Min(X0 + Chunk, SX), Y1 = FMath::Min(Y0 + Chunk, SY), Z1 = FMath::Min(Z0 + Chunk, SZ);
	// quick skip: the ground surface is nowhere near this chunk and nothing here was changed
	UProceduralMeshComponent* Mesh = ChunkMeshes.FindRef(Id);
	if (ChunkSlot[Id] < 0)
	{
		bool bNear = false;
		for (int32 dy = -1; dy <= 1 && !bNear; ++dy) for (int32 dx = -1; dx <= 1 && !bNear; ++dx)
		{
			const int32 nx = CX + dx, ny = CY + dy;
			if (nx < 0 || ny < 0 || nx >= NCX || ny >= NCY) continue;
			const int32 Nid = ChunkId(nx, ny, CZ);
			if (Nid >= 0 && ChunkSlot[Nid] >= 0) { bNear = true; break; }
			const FColData& D = ColumnData(nx, ny);
			if (D.bCave && D.CaveHi >= Z0 - 3 && D.CaveLo <= Z1 + 3) { bNear = true; break; }   // v0.23 perf: only chunks at the cave's height
			if (D.TopHi >= Z0 - 2 && D.TopLo <= Z1 + 2) bNear = true;
		}
		if (!bNear) { if (Mesh) { Mesh->DestroyComponent(); ChunkMeshes.Remove(Id); } ++DbgSkip; DbgSkipMs += (FPlatformTime::Seconds() - RT0) * 1000.0; return; }
	}
	const double PT0 = FPlatformTime::Seconds();
	// the cells this chunk's mesh looks at, fetched once (cubes reach 3 cells around it with the smoothing and normals)
	const int32 Pd = 3, BX0 = X0 - Pd, BY0 = Y0 - Pd, BZ0 = Z0 - Pd;
	const int32 BNX = X1 - X0 + 2 * Pd + 1, BNY = Y1 - Y0 + 2 * Pd + 1, BNZ = Z1 - Z0 + 2 * Pd + 1;
	TArray<uint8> Blk; Blk.SetNumUninitialized(BNX * BNY * BNZ);
	bool bAnySolid = false, bAnyAir = false;
	// v0.23 perf: walk it column by column, so each column's heights are looked up once (not once per cell)
	for (int32 y = 0; y < BNY; ++y)
		for (int32 x = 0; x < BNX; ++x)
		{
			const int32 GX = FMath::Clamp(BX0 + x, 0, SX - 1), GY = FMath::Clamp(BY0 + y, 0, SY - 1);
			const FColData& CD = ColumnData(GX / Chunk, GY / Chunk);
			for (int32 z = 0; z < BNZ; ++z)
			{
				const int32 GZ = BZ0 + z;
				uint8 M;
				if (GZ < 0) M = Bedrock;
				else if (GZ >= SZ) M = Air;
				else
				{
					const int32 Cid = ChunkId(GX / Chunk, GY / Chunk, GZ / Chunk);
					if (ChunkSlot.IsValidIndex(Cid) && ChunkSlot[Cid] >= 0) M = ChunkStore[ChunkSlot[Cid]][(GX % Chunk) + Chunk * ((GY % Chunk) + Chunk * (GZ % Chunk))];
					else M = GenCellIn(CD, GX, GY, GZ);
				}
				Blk[x + BNX * (y + BNY * z)] = M;
				if (XeniaMatter::IsSolid(M)) bAnySolid = true; else bAnyAir = true;
			}
		}
	auto CellL = [&](int32 X, int32 Y, int32 Z) -> uint8
	{
		X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
		const int32 x = X - BX0, y = Y - BY0, z = Z - BZ0;
		if (x < 0 || y < 0 || z < 0 || x >= BNX || y >= BNY || z >= BNZ) return (Z < 0) ? (uint8)Bedrock : (Z >= SZ ? (uint8)Air : CellAt(IXYZ(X, Y, Z)));
		return Blk[x + BNX * (y + BNY * z)];
	};
	auto SolidL = [&](int32 X, int32 Y, int32 Z) -> bool
	{
		if (Z < 0) return true;
		if (Z >= SZ) return false;
		return XeniaMatter::IsSolid(CellL(X, Y, Z));
	};
	auto ColTopH = [&](int32 X, int32 Y, int32& Top, float& H)
	{
		X = FMath::Clamp(X, 0, SX - 1); Y = FMath::Clamp(Y, 0, SY - 1);
		const FColData& D = ColumnData(X / Chunk, Y / Chunk);
		const int32 L = (X % Chunk) + Chunk * (Y % Chunk);
		Top = D.Top[L]; H = D.H[L];
	};
	if (!bAnySolid || !bAnyAir)
	{
		if (Mesh) { Mesh->DestroyComponent(); ChunkMeshes.Remove(Id); }
		++DbgEmpty; DbgEmptyMs += (FPlatformTime::Seconds() - RT0) * 1000.0;
		return;
	}
	++DbgMeshed;
	const double PT1 = FPlatformTime::Seconds();
	const double MT0 = PT1;
	const int32 NXc = X1 - X0 + 1, NYc = Y1 - Y0 + 1, NZc = Z1 - Z0 + 1;
	TArray<int32> VIdx; VIdx.Init(-1, NXc * NYc * NZc);
	TArray<FVector> Verts; TArray<int32> Tris; TArray<FVector> Norms; TArray<FVector2D> UV; TArray<FLinearColor> Cols; TArray<FProcMeshTangent> Tans;
	const float S = (float)CellCm;
	const FVector Base = FVector(OX, OY, OZ) - GetActorLocation();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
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
			const int32 Z = k + (c >> 2);
			if (Z < 0 || Z >= SZ) continue;
			const uint8 Cm = CellL(i + (c & 1), j + ((c >> 1) & 1), Z);
			if (!XeniaMatter::IsSolid(Cm)) continue;
			const int32 Score = (Cm == Dirt || Cm == Stone || Cm == Sand || Cm == Bedrock) ? Z : 1000 + Cm;
			if (Score > Best) { Best = Score; M = Cm; }
		}
		const FVector Wp = P + GetActorLocation();
		FLinearColor Col;
		auto MatCol = [](uint8 Mx) { FLinearColor C = XeniaMatter::Color(Mx); C.R /= 1.5f; C.G /= 1.5f; C.B /= 1.5f; return C; };
		if (M == Dirt) { Col = XeniaWorld::Palette(Wp.X, Wp.Y); if (Nn.Z < 0.55f) Col = FMath::Lerp(Col, MatCol(Stone) * 1.3f, 0.55f); }
		else if (M == Sand) Col = FMath::Lerp(XeniaWorld::Palette(Wp.X, Wp.Y), MatCol(Sand), 0.3f);
		// v0.23 playtest: exposed ore read as neon cyan diamonds. Ore is a mineral vein in the rock: stone with a tint.
		else if (M >= Ferrite && M <= Voidstone) Col = FMath::Lerp(MatCol(Stone) * 1.1f, MatCol(M), 0.3f);
		else Col = MatCol(M) * 1.1f;
		Col.A = 1.f;
		if (Pl)
		{
			const float Sea = Pl->SeaZ(Wp.X, Wp.Y);
			if (Wp.Z < Sea - 30.f) { Col = Col * 0.55f; Col.A = 0.3f; }
			else if (Wp.Z < Sea + 25.f) Col.A = 0.75f;   // only the real wet edge gets a sheen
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
	if (Tris.Num() == 0)
	{
		if (Mesh) { Mesh->DestroyComponent(); ChunkMeshes.Remove(Id); }
		return;
	}
	if (!Mesh) { Mesh = NewGroundMesh(true); ChunkMeshes.Add(Id, Mesh); }
	Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Norms, UV, Cols, Tans, true);
	Mesh->bUseAsyncCooking = true;   // later edits cook off the game thread
	SetGroundMat(Mesh);
	const double MT1 = FPlatformTime::Seconds();
	if (MT1 - PT0 > 0.004) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxRemesh chunk=%d,%d,%d ms=%.1f fill_ms=%.1f geo_ms=%.1f verts=%d tris=%d"), CX, CY, CZ, (MT1 - PT0) * 1000.0, (PT1 - PT0) * 1000.0, (MT1 - PT1) * 1000.0, Verts.Num(), Tris.Num() / 3);
}

// ---------------------------------------------------------------- streaming
// Three levels of the same ground: full cell meshes near players, a 3.2 m surface out to ~650 m from the view
// (and around every creature on the server), and a 25.6 m surface for the rest of the world. All built from the
// same heights; the lighter levels hang short skirts so their joins never show sky.

void AXeniaVoxelField::EnsureLoadedAround(const FVector& At, float Range)
{
	if (!bGenerated) return;
	const float W = Chunk * (float)CellCm;
	const int32 R = FMath::CeilToInt(Range / W);
	const int32 cx0 = FMath::FloorToInt((At.X - OX) / W), cy0 = FMath::FloorToInt((At.Y - OY) / W);
	for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		if (InWorld(cx0 + dx, cy0 + dy)) LoadColumn(cx0 + dx + NCX * (cy0 + dy));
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
	TArray<FVector2D> Players, Views, Pawns;
	UWorld* Wd = GetWorld();
	const bool bServer = HasAuthority();
	if (Wd)
	{
		for (FConstPlayerControllerIterator It = Wd->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
			{
				if (APawn* P = PC->GetPawn()) Players.Add(FVector2D(P->GetActorLocation()));
				if (PC->IsLocalController() && PC->PlayerCameraManager) Views.Add(FVector2D(PC->PlayerCameraManager->GetCameraLocation()));
			}
		if (bServer)
			for (TActorIterator<APawn> It(Wd); It; ++It)
			{
				const FString Cn = It->GetClass()->GetName();
				if (Cn.Contains(TEXT("Buggy")) || Cn.Contains(TEXT("Skiff")) || Cn.Contains(TEXT("Vehicle"))) Players.Add(FVector2D(It->GetActorLocation()));
				else Pawns.Add(FVector2D(It->GetActorLocation()));
			}
	}
	TArray<FVector2D> Near = Players; Near.Append(Views);
	// full meshes: columns near a player or the view (with slack before letting go)
	TSet<int32> Want;
	for (const FVector2D& F : Near)
	{
		const int32 R = FMath::CeilToInt((DetailRange + 4000.f) / W) + 1;
		const int32 cx0 = FMath::FloorToInt((F.X - OX) / W), cy0 = FMath::FloorToInt((F.Y - OY) / W);
		for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		{
			const int32 cx = cx0 + dx, cy = cy0 + dy;
			if (!InWorld(cx, cy)) continue;
			const int32 C = cx + NCX * cy;
			const FVector2D Ctr(OX + (cx + 0.5f) * W, OY + (cy + 0.5f) * W);
			const float Keep = ColLoaded[C] ? DetailRange + 4000.f : DetailRange;
			if (FVector2D::DistSquared(F, Ctr) < FMath::Square(Keep + W * 0.7f)) Want.Add(C);
		}
	}
	TArray<int32> Drop;
	for (int32 C = 0; C < ColLoaded.Num(); ++C) if (ColLoaded[C] && !Want.Contains(C)) Drop.Add(C);
	for (int32 C : Drop) UnloadColumn(C);
	TArray<TPair<float, int32>> ToLoad;
	for (int32 C : Want)
		if (!ColLoaded[C])
		{
			const FVector2D Ctr(OX + ((C % NCX) + 0.5f) * W, OY + ((C / NCX) + 0.5f) * W);
			float D = 1e12f; for (const FVector2D& F : Near) D = FMath::Min(D, (float)FVector2D::DistSquared(F, Ctr));
			ToLoad.Add(TPair<float, int32>(D, C));
		}
	ToLoad.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	// v0.23 perf: a frame-time budget, not just a count (driving into new land ran at 5 fps)
	const double TS0 = FPlatformTime::Seconds();
	const double BudgetS = bAll ? 1e9 : 0.004;
	int32 Loaded = 0;
	for (int32 i = 0; i < ToLoad.Num() && i < (bAll ? ToLoad.Num() : 3); ++i) { LoadColumn(ToLoad[i].Value); ++Loaded; if (FPlatformTime::Seconds() - TS0 > BudgetS) break; }
	if (ToLoad.Num() > Loaded) StreamT = 0.f;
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
	for (const FVector2D& F : Players) AddFine(F, bServer && Views.Num() == 0 ? PawnRange * 2.f : FineRange * 0.4f);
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
	const bool bColBacklog = ToLoad.Num() > Loaded;
	for (int32 T = 0; T < TileDirty.Num() && TB > 0; ++T) if (TileDirty[T]) { if (!bAll && bColBacklog && TileMeshes.Contains(T) && TileFine[T]) continue;   // re-cut it once the columns are in
		RebuildTile(T); --TB; ++NTiles; if (!bAll && FPlatformTime::Seconds() - TS0 > BudgetS * 2.0) { TB = 0; break; } }
	if (TB <= 0) StreamT = 0.f;
	const double TS2 = FPlatformTime::Seconds();
	int32 SB = bAll ? 1 << 30 : 1, NSup = 0;
	if (bAll || TS2 - TS0 < BudgetS * 2.0)   // the far surface waits for a quiet frame
		for (int32 S = 0; S < SuperDirty.Num() && SB > 0; ++S) if (SuperDirty[S]) { RebuildSuper(S); --SB; ++NSup; }
	else StreamT = 0.f;
	TrimCache();
	const double TS3 = FPlatformTime::Seconds();
	if (!bAll && TS3 - TS0 > 0.02)
		UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxStream slow total_ms=%.1f cols=%d (%.1f ms) tiles=%d (%.1f ms) super=%d (%.1f ms) backlog=%d"),
			(TS3 - TS0) * 1000.0, Loaded, (TS1 - TS0) * 1000.0, NTiles, (TS2 - TS1) * 1000.0, NSup, (TS3 - TS2) * 1000.0, ToLoad.Num() - Loaded);
}

void AXeniaVoxelField::LoadColumn(int32 C)
{
	if (!ColLoaded.IsValidIndex(C) || ColLoaded[C]) return;
	ColLoaded[C] = 1;
	const int32 cx = C % NCX, cy = C / NCX;
	const double LT0 = FPlatformTime::Seconds();
	const int32 MeshedBefore = DbgMeshed; const int32 SkipBefore = DbgSkip, EmptyBefore = DbgEmpty; const double SkipMsBefore = DbgSkipMs, EmptyMsBefore = DbgEmptyMs;
	// v0.23 perf: a column's mesh only exists around its surface (and its caves). Work out that cell-Z span once from this
	// column and its neighbours, and only visit those vertical chunks (it used to test all 24, ~2 ms each).
	int32 Lo = SZ, Hi = 0;
	for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx)
	{
		const int32 nx = cx + dx, ny = cy + dy;
		if (nx < 0 || ny < 0 || nx >= NCX || ny >= NCY) continue;
		const FColData& D = ColumnData(nx, ny);
		Lo = FMath::Min(Lo, D.TopLo - 2); Hi = FMath::Max(Hi, D.TopHi + 2);
		if (D.bCave) { Lo = FMath::Min(Lo, D.CaveLo - 3); Hi = FMath::Max(Hi, D.CaveHi + 3); }
	}
	const double LT0b = FPlatformTime::Seconds();
	const int32 CzA = FMath::Clamp(Lo / Chunk - 1, 0, NCZ - 1), CzB = FMath::Clamp(Hi / Chunk + 1, 0, NCZ - 1);
	for (int32 cz = 0; cz < NCZ; ++cz)
	{
		if (cz < CzA || cz > CzB)
		{
			const int32 Id = ChunkId(cx, cy, cz);
			if (Id < 0 || (ChunkSlot.IsValidIndex(Id) && ChunkSlot[Id] >= 0) || ChunkMeshes.Contains(Id)) { /* edited or has a mesh: fall through */ }
			else { DirtyChunks.Remove(Id); continue; }
		}
		RemeshChunk(cx, cy, cz);
		DirtyChunks.Remove(ChunkId(cx, cy, cz));
	}
	const double LT1 = FPlatformTime::Seconds();
	if (LT1 - LT0 > 0.008) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxLoadSplit col=%d,%d span_ms=%.1f loop_ms=%.1f cz=%d..%d"), cx, cy, (LT0b - LT0) * 1000.0, (LT1 - LT0b) * 1000.0, CzA, CzB);
	if (LT1 - LT0 > 0.008) UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVoxLoad col=%d,%d ms=%.1f meshed=%d skipped=%d (%.1f ms) filled_empty=%d (%.1f ms)"), cx, cy, (LT1 - LT0) * 1000.0, DbgMeshed - MeshedBefore, DbgSkip - SkipBefore, DbgSkipMs - SkipMsBefore, DbgEmpty - EmptyBefore, DbgEmptyMs - EmptyMsBefore);
	const int32 NT = (NCX + Tile - 1) / Tile;
	const int32 T = (cx / Tile) + NT * (cy / Tile);
	if (TileDirty.IsValidIndex(T)) TileDirty[T] = 1;
}

void AXeniaVoxelField::UnloadColumn(int32 C)
{
	if (!ColLoaded.IsValidIndex(C) || !ColLoaded[C]) return;
	ColLoaded[C] = 0;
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
			if (Nn.Z < 0.55f) { FLinearColor St = XeniaMatter::Color(XeniaMatter::Stone); St.R /= 1.5f; St.G /= 1.5f; St.B /= 1.5f; Col = FMath::Lerp(Col, St * 1.3f, 0.55f); }
			Col.A = 1.f;
			if (Pl)
			{
				const float Sea = Pl->SeaZ(Wp.X, Wp.Y);
				if (Wp.Z < Sea - 30.f) { Col = Col * 0.55f; Col.A = 0.3f; }
				else if (Wp.Z < Sea + 25.f) Col.A = 0.75f;   // only the real wet edge gets a sheen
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
	TileDirty[T] = 0;
	const int32 NT = (NCX + Tile - 1) / Tile;
	const int32 tx = T % NT, ty = T / NT;
	UProceduralMeshComponent* M = TileMeshes.FindRef(T);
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
	SetGroundMat(M);
}

void AXeniaVoxelField::RebuildSuper(int32 Si)
{
	if (!SuperDirty.IsValidIndex(Si)) return;
	SuperDirty[Si] = 0;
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
	if (!M) { M = NewGroundMesh(HasAuthority()); M->SetCastShadow(false); SuperMeshes.Add(Si, M); }
	M->bUseAsyncCooking = true;
	M->CreateMeshSection_LinearColor(0, B.V, B.T, B.N, B.UV, B.C, B.Tn, HasAuthority());
	SetGroundMat(M);
}

void AXeniaVoxelField::HideFakeGround() const
{
	// the old baked landing patch and the beach strip are replaced by real cells; the wide land past 150 m stays
	if (UStaticMeshComponent* Slice = FindSlice(GetWorld()))
	{
		Slice->SetVisibility(false);
		Slice->SetHiddenInGame(true);
		Slice->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// the old cave shells: the caves are real air in the cells now. Kept invisible and out of everyone's way.
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(TEXT("XeniaCave")))
			if (UStaticMeshComponent* C = It->GetStaticMeshComponent())
			{
				C->SetVisibility(false);
				C->SetHiddenInGame(true);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
	if (AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld()))
		for (UProceduralMeshComponent* M : { Pl->BasinMesh.Get(), Pl->LandMesh.Get(), Pl->PassMesh.Get(), Pl->ShaftMesh.Get(), Pl->RuinMesh.Get() })
			if (M)
			{
				M->ClearAllMeshSections();
				M->SetVisibility(false);
				M->SetHiddenInGame(true);
				M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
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
