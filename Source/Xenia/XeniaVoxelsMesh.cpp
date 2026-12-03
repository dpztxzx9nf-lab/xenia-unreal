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

void AXeniaVoxelField::SampleTerrain(const FVector& Origin)
{
	if (ColH.Num() == SX * SY) return;
	ColH.SetNumUninitialized(SX * SY);
	CaveAir.Reset();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	UStaticMeshComponent* Slice = FindSlice(GetWorld());
	const float Cell = (float)CellCm;
	TBitArray<> Hole(false, SX * SY);
	int32 Hits = 0;
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
		{
			const float WX = Origin.X + (X + 0.5f) * Cell, WY = Origin.Y + (Y + 0.5f) * Cell;
			float Z = Pl ? Pl->LandZ(WX, WY) : XeniaWorld::LandHeight(WX, WY);
			FHitResult H;
			if (Slice && Slice->LineTraceComponent(H, FVector(WX, WY, 20000.f), FVector(WX, WY, -20000.f), FCollisionQueryParams(SCENE_QUERY_STAT(XeniaVoxGround), true)))
			{ Z = H.ImpactPoint.Z; ++Hits; }
			else if (Slice) Hole[X + SX * Y] = true;
			ColH[X + SX * Y] = Z;
		}
	// the caves become real air in the rock: walk each column through the old cave walls and keep the open spans
	int32 CaveCols = 0, BadCols = 0;
	TArray<int32> Bad;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("XeniaCave"))) continue;
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh()) continue;
		const FBox B = C->Bounds.GetBox();
		const int32 XA = FMath::Clamp(FMath::FloorToInt((B.Min.X - Origin.X) / Cell), 0, SX - 1), XB = FMath::Clamp(FMath::CeilToInt((B.Max.X - Origin.X) / Cell), 0, SX - 1);
		const int32 YA = FMath::Clamp(FMath::FloorToInt((B.Min.Y - Origin.Y) / Cell), 0, SY - 1), YB = FMath::Clamp(FMath::CeilToInt((B.Max.Y - Origin.Y) / Cell), 0, SY - 1);
		const float Top = B.Max.Z + 50.f, Bot = B.Min.Z - 50.f;
		const FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaVoxCave), true);
		for (int32 Y = YA; Y <= YB; ++Y)
			for (int32 X = XA; X <= XB; ++X)
			{
				const int32 Col = X + SX * Y;
				const float WX = Origin.X + (X + 0.5f) * Cell, WY = Origin.Y + (Y + 0.5f) * Cell;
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
				// above the ground we are in the open; the old ground patch of a mouth is the surface
				bool bAirNow = true;
				float Surf = ColH[Col];
				int32 i = 0;
				if (Hole[Col]) { Surf = U[0]; ColH[Col] = Surf; bAirNow = false; i = 1; }
				else { bAirNow = false; while (i < U.Num() && U[i] > Surf - 30.f) ++i; }   // patch over solid ground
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
	int32 Fixed = 0;
	for (int32 Col : Bad)
	{
		const int32 X = Col % SX, Y = Col / SX;
		for (int32 R = 1; R <= 2; ++R)
		{
			const TArray<FVector2f>* Best = nullptr;
			for (int32 dy = -R; dy <= R && !Best; ++dy) for (int32 dx = -R; dx <= R && !Best; ++dx)
			{
				const int32 NX = X + dx, NY = Y + dy;
				if (NX < 0 || NY < 0 || NX >= SX || NY >= SY) continue;
				Best = CaveAir.Find(NX + SX * NY);
			}
			if (Best) { TArray<FVector2f> Copy = *Best; CaveAir.Add(Col, Copy); ++Fixed; break; }
		}
	}
		UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox ground sampled cols=%d from_landing=%d holes=%d cave_cols=%d cave_odd=%d fixed=%d"), SX * SY, Hits, Hole.CountSetBits(), CaveCols, BadCols, Fixed);
}

float AXeniaVoxelField::GroundZAt(float X, float Y) const
{
	const int32 CX = FMath::Clamp(FMath::FloorToInt((X - OriginRep.X) / CellCm), 0, SX - 1);
	const int32 CY = FMath::Clamp(FMath::FloorToInt((Y - OriginRep.Y) / CellCm), 0, SY - 1);
	return ColH.Num() == SX * SY ? ColH[CX + SX * CY] : OriginRep.Z;
}

void AXeniaVoxelField::SetupAroundLanding(int32 InSeed)
{
	const float Cell = (float)CellCm;
	FVector Origin(-0.5f * SX * Cell, -0.5f * SY * Cell, 0.f);
	SampleTerrain(Origin);
	float MinZ = 1e9f, MaxZ = -1e9f;
	for (float Z : ColH) { MinZ = FMath::Min(MinZ, Z); MaxZ = FMath::Max(MaxZ, Z); }
	for (const auto& C : CaveAir) for (const FVector2f& A : C.Value) MinZ = FMath::Min(MinZ, A.X);   // the deepest cave floor
	if (MinZ > MaxZ) { MinZ = 0.f; MaxZ = 400.f; }
	Origin.Z = FMath::FloorToFloat((MinZ - 8.f * Cell) / Cell) * Cell;
	const float Span = (SZ - 3) * Cell;
	if (MaxZ - Origin.Z > Span) Origin.Z = MaxZ - Span;
	UE_LOG(LogXeniaVoxMesh, Log, TEXT("XeniaVox landing ground z=%.0f..%.0f origin_z=%.0f"), MinZ, MaxZ, Origin.Z);
	Setup(Origin, InSeed);
}

void AXeniaVoxelField::Generate()
{
	Cells.SetNumZeroed(SX * SY * SZ);
	ColTop.SetNumZeroed(SX * SY);
	CellHP.Reset();
	Burning.Reset();
	EditIndex.Reset();
	SampleTerrain(OriginRep);
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	auto Hash = [&](int32 X, int32 Y, int32 Z, int32 S) -> uint32
	{
		uint32 H = (uint32)(X * 73856093) ^ (uint32)(Y * 19349663) ^ (uint32)(Z * 83492791) ^ (uint32)(S * 39916801);
		H ^= H >> 13; H *= 1274126177u; H ^= H >> 16; return H;
	};
	const float Cell = (float)CellCm;
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
		{
			const float WX = OriginRep.X + (X + 0.5f) * Cell, WY = OriginRep.Y + (Y + 0.5f) * Cell;
			const float Surface = ColH[X + SX * Y];
			// solid up to the cell whose centre is under the surface: the mesh then puts the ground exactly at Surface
			const int32 H = FMath::Clamp(FMath::RoundToInt((Surface - OriginRep.Z) / Cell), 1, SZ - 1);
			ColTop[X + SX * Y] = (uint8)H;
			const float Sea = Pl ? Pl->SeaZ(WX, WY) : -1e9f;
			const bool bShore = Surface < Sea + 45.f;
			for (int32 Z = 0; Z < H; ++Z)
			{
				const int32 Depth = H - 1 - Z;
				uint8 M;
				if (Z == 0) M = Bedrock;
				else if (bShore && Depth <= 2) M = Sand;
				else if (Depth <= 1) M = Dirt;
				else M = Stone;
				if (Z > 0 && Depth >= 2)
				{
					// ore comes in veins: a coarse 4-cell blob hash, then a fine one inside it
					const uint32 Blob = Hash(X >> 2, Y >> 2, Z >> 2, SeedRep);
					const uint32 Fine = Hash(X, Y, Z, SeedRep + 17);
					const float B = (Blob % 1000) / 1000.f, F = (Fine % 1000) / 1000.f;
					if (F < 0.55f)
					{
						if (Depth >= 22 && B < 0.035f) M = Voidstone;
						else if (Depth >= 14 && B < 0.06f) M = Emberite;
						else if (Depth >= 7 && B < 0.09f) M = Cobaltine;
						else if (B < 0.12f) M = Ferrite;
					}
				}
				Cells[IXYZ(X, Y, Z)] = M;
			}
			if (const TArray<FVector2f>* Sp = CaveAir.Find(X + SX * Y))
				for (const FVector2f& A : *Sp)
					for (int32 Z = 1; Z < SZ; ++Z)
					{
						const float Cz = OriginRep.Z + (Z + 0.5f) * Cell;
						if (Cz > A.X && Cz < A.Y) Cells[IXYZ(X, Y, Z)] = Air;
					}
		}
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
				const int32 I = IXYZ(X, Y, Z);
				if (Cells[I] != Stone && Cells[I] != Dirt) continue;
				if (FVector::Dist(CellCenter(I), P) < 230.f + 60.f * (Hash(X, Y, Z, 5) % 3)) Cells[I] = Ore;
			}
		}
	}
	bGenerated = true;
	AppliedEdits = 0;
}

bool AXeniaVoxelField::SolidC(int32 X, int32 Y, int32 Z) const
{
	if (Z < 0) return true;
	if (Z >= SZ) return false;
	X = FMath::Clamp(X, 0, SX - 1);
	Y = FMath::Clamp(Y, 0, SY - 1);
	return XeniaMatter::IsSolid(Cells[IXYZ(X, Y, Z)]);
}

void AXeniaVoxelField::RemeshChunk(int32 CX, int32 CY, int32 CZ)
{
	const int32 Id = ChunkId(CX, CY, CZ);
	if (Id < 0 || !ChunkMeshes.IsValidIndex(Id) || !ChunkMeshes[Id] || Cells.Num() != SX * SY * SZ) return;
	UProceduralMeshComponent* Mesh = ChunkMeshes[Id];
	const int32 X0 = CX * Chunk, Y0 = CY * Chunk, Z0 = CZ * Chunk;
	const int32 X1 = FMath::Min(X0 + Chunk, SX), Y1 = FMath::Min(Y0 + Chunk, SY), Z1 = FMath::Min(Z0 + Chunk, SZ);
	// surface-net cubes span cells (i..i+1, j..j+1, k..k+1); this chunk needs cubes [X0-1, X1)
	const int32 NXc = X1 - X0 + 1, NYc = Y1 - Y0 + 1, NZc = Z1 - Z0 + 1;
	TArray<int32> VIdx; VIdx.Init(-1, NXc * NYc * NZc);
	TArray<FVector> Verts; TArray<int32> Tris; TArray<FVector> Norms; TArray<FVector2D> UV; TArray<FLinearColor> Cols; TArray<FProcMeshTangent> Tans;
	const float S = (float)CellCm;
	const FVector Base = OriginRep - GetActorLocation();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	// a surface-net point in field space (cm from the field origin) for the cube spanning cells i..i+1, j..j+1, k..k+1
	auto RawPos = [&](int32 i, int32 j, int32 k, bool& bHas) -> FVector
	{
		bool Sd[2][2][2];
		for (int32 c = 0; c < 8; ++c) Sd[c & 1][(c >> 1) & 1][c >> 2] = SolidC(i + (c & 1), j + ((c >> 1) & 1), k + (c >> 2));
		FVector Sum = FVector::ZeroVector; int32 Cnt = 0;
		// vertical edges: the generated surface height (exact, not stepped) when the column is untouched
		for (int32 a = 0; a < 2; ++a) for (int32 b = 0; b < 2; ++b)
			if (Sd[a][b][0] != Sd[a][b][1])
			{
				float T = 0.5f;
				const int32 X = FMath::Clamp(i + a, 0, SX - 1), Y = FMath::Clamp(j + b, 0, SY - 1);
				if (Sd[a][b][0] && ColTop.Num() == SX * SY && ColTop[X + SX * Y] == k + 1)
					T = FMath::Clamp((ColH[X + SX * Y] - OriginRep.Z) / S - (k + 0.5f), 0.02f, 0.98f);
				Sum += FVector(a, b, T); ++Cnt;
			}
		for (int32 b = 0; b < 2; ++b) for (int32 c = 0; c < 2; ++c) if (Sd[0][b][c] != Sd[1][b][c]) { Sum += FVector(0.5f, b, c); ++Cnt; }
		for (int32 a = 0; a < 2; ++a) for (int32 c = 0; c < 2; ++c) if (Sd[a][0][c] != Sd[a][1][c]) { Sum += FVector(a, 0.5f, c); ++Cnt; }
		bHas = Cnt > 0;
		const FVector L = Cnt ? Sum / (float)Cnt : FVector(0.5f);
		return FVector((i + 0.5f + L.X) * S, (j + 0.5f + L.Y) * S, (k + 0.5f + L.Z) * S);
	};
	auto CubeVert = [&](int32 i, int32 j, int32 k) -> int32
	{
		const int32 li = i - (X0 - 1), lj = j - (Y0 - 1), lk = k - (Z0 - 1);
		if (li < 0 || lj < 0 || lk < 0 || li >= NXc || lj >= NYc || lk >= NZc) return -1;
		int32& Slot = VIdx[li + NXc * (lj + NYc * lk)];
		if (Slot >= 0) return Slot;
		bool bHas = false;
		FVector Q = RawPos(i, j, k, bHas);
		// one smoothing pass with the neighbouring surface points (computed the same way in every chunk, so seams match):
		// dug rims and built edges come out as slopes instead of 40 cm stair teeth
		{
			FVector Sum = Q; float Wt = 1.f;
			static const int32 Nb[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
			for (const auto& D : Nb)
			{
				bool bN = false;
				const FVector Pn = RawPos(i + D[0], j + D[1], k + D[2], bN);
				if (bN) { Sum += Pn; Wt += 1.f; }
			}
			Q = FMath::Lerp(Q, Sum / Wt, 0.6f);
		}
		const FVector P = Base + Q;
		// normal from the solid field around it (the same on both sides of a chunk seam)
		FVector G = FVector::ZeroVector;
		for (int32 dz = -1; dz <= 2; ++dz) for (int32 dy = -1; dy <= 2; ++dy) for (int32 dx = -1; dx <= 2; ++dx)
			if (SolidC(i + dx, j + dy, k + dz)) G -= FVector(dx - 0.5f, dy - 0.5f, dz - 0.5f);
		FVector Nn = G.GetSafeNormal();
		if (Nn.IsNearlyZero()) Nn = FVector::UpVector;
		// colour: the most telling solid around it (ore and wood show, otherwise the top-most ground)
		uint8 M = Dirt; int32 Best = -1;
		for (int32 c = 0; c < 8; ++c)
		{
			const int32 X = FMath::Clamp(i + (c & 1), 0, SX - 1), Y = FMath::Clamp(j + ((c >> 1) & 1), 0, SY - 1), Z = k + (c >> 2);
			if (Z < 0 || Z >= SZ) continue;
			const uint8 Cm = Cells[IXYZ(X, Y, Z)];
			if (!XeniaMatter::IsSolid(Cm)) continue;
			const int32 Score = (Cm == Dirt || Cm == Stone || Cm == Sand || Cm == Bedrock) ? Z : 1000 + Cm;
			if (Score > Best) { Best = Score; M = Cm; }
		}
		const FVector Wp = P + GetActorLocation();
		FLinearColor Col;
		// the terrain material reads vertex rgb x1.5 as albedo (like the Palette), so plain matter colours are divided by it
		auto MatCol = [](uint8 Mx) { FLinearColor C = XeniaMatter::Color(Mx); C.R /= 1.5f; C.G /= 1.5f; C.B /= 1.5f; return C; };
		if (M == Dirt) { Col = XeniaWorld::Palette(Wp.X, Wp.Y); if (Nn.Z < 0.55f) Col = FMath::Lerp(Col, MatCol(Stone) * 1.3f, 0.55f); }
		else if (M == Sand) Col = FMath::Lerp(XeniaWorld::Palette(Wp.X, Wp.Y), MatCol(Sand), 0.3f);
		else Col = MatCol(M) * (M >= Ferrite && M <= Voidstone ? 1.5f : 1.1f);
		Col.A = 1.f;
		if (Pl)
		{
			const float Sea = Pl->SeaZ(Wp.X, Wp.Y);
			if (Wp.Z < Sea - 30.f) { Col = Col * 0.55f; Col.A = 0.3f; }
			else if (Wp.Z < Sea + 120.f) Col.A = 0.6f;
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
		// split along the shorter diagonal: fewer slivers on slopes
		if (FVector::DistSquared(Verts[A], Verts[C]) <= FVector::DistSquared(Verts[B], Verts[D]))
		{ Tris.Add(A); Tris.Add(B); Tris.Add(C); Tris.Add(A); Tris.Add(C); Tris.Add(D); }
		else
		{ Tris.Add(A); Tris.Add(B); Tris.Add(D); Tris.Add(B); Tris.Add(C); Tris.Add(D); }
	};
	for (int32 z = Z0; z < Z1; ++z)
		for (int32 y = Y0; y < Y1; ++y)
			for (int32 x = X0; x < X1; ++x)
			{
				const bool A = SolidC(x, y, z);
				// +X edge
				if (x + 1 < SX && A != SolidC(x + 1, y, z))
				{
					const int32 a = CubeVert(x, y - 1, z - 1), b = CubeVert(x, y, z - 1), c = CubeVert(x, y, z), d = CubeVert(x, y - 1, z);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);   // Unreal's front faces wind the other way
				}
				// +Y edge
				if (y + 1 < SY && A != SolidC(x, y + 1, z))
				{
					const int32 a = CubeVert(x - 1, y, z - 1), b = CubeVert(x - 1, y, z), c = CubeVert(x, y, z), d = CubeVert(x, y, z - 1);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);   // Unreal's front faces wind the other way
				}
				// +Z edge
				if (A != SolidC(x, y, z + 1))
				{
					const int32 a = CubeVert(x - 1, y - 1, z), b = CubeVert(x, y - 1, z), c = CubeVert(x, y, z), d = CubeVert(x - 1, y, z);
					if (A) Quad(d, c, b, a); else Quad(a, b, c, d);   // Unreal's front faces wind the other way
				}
			}
	if (Tris.Num() == 0)
	{
		if (Mesh->GetNumSections() > 0) Mesh->ClearAllMeshSections();
		Mesh->SetVisibility(false);
		return;
	}
	Mesh->SetVisibility(true);
	Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Norms, UV, Cols, Tans, true);
	if (!GroundMI)
	{
		if (UMaterialInterface* Tm = XeniaFeel::LookMat(TEXT("M_XTerrain")))
		{
			GroundMI = UMaterialInstanceDynamic::Create(Tm, this);
			GroundMI->SetScalarParameterValue(TEXT("UseVC"), 1.f);
		}
	}
	if (GroundMI) Mesh->SetMaterial(0, GroundMI);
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
		if (Pl->BasinMesh)
		{
			Pl->BasinMesh->SetVisibility(false);
			Pl->BasinMesh->SetHiddenInGame(true);
			Pl->BasinMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
}

int32 AXeniaVoxelField::CollapseAround(int32 Index)
{
	LastFell = 0;
	int32 X, Y, Z;
	if (!HasAuthority() || !Coords(Index, X, Y, Z)) return 0;
	TSet<int32> Seen;
	int32 Fell = 0;
	const int32 Nbr[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
	for (int32 n = 0; n < 6; ++n)
	{
		const int32 SX0 = X + Nbr[n][0], SY0 = Y + Nbr[n][1], SZ0 = Z + Nbr[n][2];
		if (SX0 < 0 || SY0 < 0 || SZ0 < 0 || SX0 >= SX || SY0 >= SY || SZ0 >= SZ) continue;
		const int32 Start = IXYZ(SX0, SY0, SZ0);
		if (Seen.Contains(Start) || !XeniaMatter::IsSolid(Cells[Start])) continue;
		// flood the piece this neighbour belongs to; it is held up if it reaches bedrock, the field edge, or is big
		TArray<int32> Piece; Piece.Reserve(256);
		TSet<int32> Local; Local.Add(Start); Piece.Add(Start);
		bool bHeld = false;
		for (int32 q = 0; q < Piece.Num() && !bHeld; ++q)
		{
			int32 px, py, pz; Coords(Piece[q], px, py, pz);
			if (pz == 0 || Cells[Piece[q]] == Bedrock || px == 0 || py == 0 || px == SX - 1 || py == SY - 1) { bHeld = true; break; }
			for (int32 k = 0; k < 6 && !bHeld; ++k)
			{
				const int32 nx = px + Nbr[k][0], ny = py + Nbr[k][1], nz = pz + Nbr[k][2];
				if (nx < 0 || ny < 0 || nz < 0 || nx >= SX || ny >= SY || nz >= SZ) continue;
				const int32 J = IXYZ(nx, ny, nz);
				if (!XeniaMatter::IsSolid(Cells[J]) || Local.Contains(J)) continue;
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
			for (int32 I : Piece)
			{
				const uint8 M = Cells[I];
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
			TSet<int32> InPiece(Piece);
			int32 Drop = SZ;
			for (int32 I : Piece)
			{
				int32 px, py, pz; Coords(I, px, py, pz);
				int32 d = 0;
				while (pz - d - 1 >= 0)
				{
					const int32 B = IXYZ(px, py, pz - d - 1);
					if (XeniaMatter::IsSolid(Cells[B]) && !InPiece.Contains(B)) break;
					if (InPiece.Contains(B)) { d = SZ; break; }   // the cell below is part of the piece: not the bottom
					++d;
				}
				if (d < SZ) Drop = FMath::Min(Drop, d);
			}
			if (Drop <= 0 || Drop >= SZ) continue;
			Piece.Sort([&](int32 A, int32 B) { return A < B; });   // low Z first (Z is the slowest index)
			for (int32 I : Piece)
			{
				const uint8 M = Cells[I];
				const int32 Dest = I - SX * SY * Drop;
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
