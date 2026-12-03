#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaObjects.h"
#include "XeniaCharacter.h"
#include "XeniaItems.h"
#include "XeniaPhysics.h"
#include "XeniaFX.h"
#include "XeniaAssetHub.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaVoxM, Log, All);

void AXeniaVoxelField::EnsureMeshes()
{
	const int32 NX = (SX + Chunk - 1) / Chunk, NY = (SY + Chunk - 1) / Chunk, NZ = (SZ + Chunk - 1) / Chunk;
	const int32 N = NX * NY * NZ;
	if (ChunkMeshes.Num() == N)
	{
		bool bOk = true;
		for (int32 i = 0; i < N && bOk; ++i) bOk = ChunkMeshes[i] != nullptr;
		if (bOk) return;
	}
	for (UProceduralMeshComponent* Old : ChunkMeshes) if (Old) Old->DestroyComponent();
	ChunkMeshes.Reset();
	ChunkMeshes.SetNum(N);
	USceneComponent* Root = RootComponent;
	for (int32 z = 0; z < NZ; ++z)
		for (int32 y = 0; y < NY; ++y)
			for (int32 x = 0; x < NX; ++x)
			{
				const int32 Id = x + NX * (y + NY * z);
				UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("Vox%d_%d_%d"), x, y, z));
				M->SetupAttachment(Root);
				M->SetCanEverAffectNavigation(false);
				M->SetCastShadow(true);
				M->bUseAsyncCooking = true;
				M->SetCollisionObjectType(ECC_WorldStatic);
				M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				M->SetCollisionResponseToAllChannels(ECR_Block);
				M->RegisterComponent();
				ChunkMeshes[Id] = M;
			}
	if (MatMI.Num() < NumMats) MatMI.SetNum(NumMats);
}

bool AXeniaVoxelField::ContainsXY(float X, float Y) const
{
	return X >= OriginRep.X && Y >= OriginRep.Y && X < OriginRep.X + SX * CellCm && Y < OriginRep.Y + SY * CellCm;
}

bool AXeniaVoxelField::CompatibleSave(const FXeniaVoxelSave& S) const
{
	if (S.Seed == 0 && S.Edits.Num() == 0 && S.Areas.Num() == 0) return false;
	if (S.SX != 0 && (S.SX != SX || S.SY != SY || S.SZ != SZ)) return false;
	// old 40x40 mesa saves have no size fields (0) and a different origin — start fresh
	if (S.SX == 0 && S.SY == 0 && S.SZ == 0) return false;
	return true;
}

int32 AXeniaVoxelField::AreaOfIndex(int32 I) const
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return -1;
	const int32 AX = X / Area, AY = Y / Area;
	const int32 NX = (SX + Area - 1) / Area;
	return AX + NX * AY;
}

void AXeniaVoxelField::SetupAroundLanding(int32 InSeed)
{
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	const float Cell = (float)CellCm;
	const float W = SX * Cell, D = SY * Cell;
	FVector Origin(-0.5f * W, -0.5f * D, 0.f);
	float MinZ = 1e9f, MaxZ = -1e9f;
	for (int32 Y = 0; Y < SY; Y += 4)
		for (int32 X = 0; X < SX; X += 4)
		{
			const float WX = Origin.X + (X + 0.5f) * Cell, WY = Origin.Y + (Y + 0.5f) * Cell;
			const float Z = Pl ? Pl->LandZ(WX, WY) : XeniaWorld::LandHeight(WX, WY);
			MinZ = FMath::Min(MinZ, Z);
			MaxZ = FMath::Max(MaxZ, Z);
		}
	if (MinZ > MaxZ) { MinZ = 0.f; MaxZ = 400.f; }
	Origin.Z = MinZ - 4.f * Cell;
	const float Span = (SZ - 2) * Cell;
	if (MaxZ - Origin.Z > Span) Origin.Z = MaxZ - Span;
	Setup(Origin, InSeed);
}

void AXeniaVoxelField::HideFakeGround() const
{
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl) return;
	auto Hide = [](UProceduralMeshComponent* M)
	{
		if (!M) return;
		M->SetVisibility(false);
		M->SetHiddenInGame(true);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	};
	Hide(Pl->LandMesh);
	Hide(Pl->BasinMesh);
	Hide(Pl->FarMesh);
	Hide(Pl->RuinMesh);
}

int32 AXeniaVoxelField::PlaceColumn(const FVector& Base, int32 Height, uint8 Mat)
{
	int32 X, Y, Z;
	if (!WorldToCell(Base, X, Y, Z)) return -1;
	if (!XeniaMatter::IsSolid(Mat)) Mat = Wood;
	Height = FMath::Clamp(Height, 1, SZ - Z);
	int32 BaseI = -1;
	for (int32 i = 0; i < Height; ++i)
	{
		if (Z + i >= SZ) break;
		const int32 I = IXYZ(X, Y, Z + i);
		SetCell(I, Mat, true);
		if (BaseI < 0) BaseI = I;
	}
	RemeshDirty(999);
	return BaseI;
}

int32 AXeniaVoxelField::CollapseUnsupported()
{
	if (!bGenerated || Cells.Num() != SX * SY * SZ) return 0;
	const int32 N = SX * SY * SZ;
	TArray<uint8> Sup;
	Sup.SetNumZeroed(N);
	TArray<int32> Q;
	Q.Reserve(SX * SY);
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
		{
			const int32 I = IXYZ(X, Y, 0);
			if (XeniaMatter::IsSolid(Cells[I])) { Sup[I] = 1; Q.Add(I); }
		}
	auto Push = [&](int32 X, int32 Y, int32 Z)
	{
		if (X < 0 || Y < 0 || Z < 0 || X >= SX || Y >= SY || Z >= SZ) return;
		const int32 I = IXYZ(X, Y, Z);
		if (Sup[I] || !XeniaMatter::IsSolid(Cells[I])) return;
		Sup[I] = 1;
		Q.Add(I);
	};
	for (int32 Qi = 0; Qi < Q.Num(); ++Qi)
	{
		int32 X, Y, Z;
		if (!Coords(Q[Qi], X, Y, Z)) continue;
		Push(X - 1, Y, Z); Push(X + 1, Y, Z);
		Push(X, Y - 1, Z); Push(X, Y + 1, Z);
		Push(X, Y, Z - 1); Push(X, Y, Z + 1);
	}
	TArray<int32> Fall;
	for (int32 I = 0; I < N; ++I) if (XeniaMatter::IsSolid(Cells[I]) && !Sup[I] && Cells[I] != Bedrock) Fall.Add(I);
	if (Fall.Num() == 0) return 0;
	Fall.Sort([&](int32 A, int32 B) {
		int32 AX, AY, AZ, BX, BY, BZ;
		Coords(A, AX, AY, AZ); Coords(B, BX, BY, BZ);
		return AZ < BZ;
	});
	int32 Moved = 0;
	for (int32 I : Fall)
	{
		const uint8 M = Cells[I];
		if (!XeniaMatter::IsSolid(M)) continue;
		int32 X, Y, Z;
		if (!Coords(I, X, Y, Z)) continue;
		SetCell(I, Air, true);
		if (HasAuthority()) MulticastCell(I, Air);
		int32 NZ = Z;
		while (NZ > 0)
		{
			const uint8 Below = Cells[IXYZ(X, Y, NZ - 1)];
			if (XeniaMatter::IsSolid(Below)) break;
			--NZ;
		}
		const int32 Dest = IXYZ(X, Y, NZ);
		const FVector At = CellCenter(I);
		if (NZ != Z && !XeniaMatter::IsSolid(Cells[Dest]))
		{
			SetCell(Dest, M, true);
			if (HasAuthority()) MulticastCell(Dest, M);
			++Moved;
		}
		else if (UWorld* W = GetWorld())
		{
			const FVector Kick = FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 80.f);
			AXeniaDebris::SpawnChunk(W, At, M, Kick);
			++Moved;
		}
		else ++Moved;
	}
	if (Moved && HasAuthority())
	{
		if (UXeniaObjects* O = UXeniaObjects::Get(this)) O->CheckSupportAround(FieldCenter(), FMath::Max(SX, SY) * CellCm);
		PersistSoon();
	}
	return Moved;
}

bool AXeniaVoxelField::IgniteCell(int32 Index)
{
	if (!Cells.IsValidIndex(Index) || !XeniaMatter::IsFlammable(Cells[Index])) return false;
	if (!Burning.Contains(Index)) Burning.Add(Index, 0.f);
	return true;
}

int32 AXeniaVoxelField::IgniteAt(const FVector& At, float Radius)
{
	int32 N = 0;
	const float R2 = Radius * Radius;
	int32 CX, CY, CZ;
	if (!WorldToCell(At, CX, CY, CZ))
	{
		// still try a neighborhood around the closest in-bounds cell
		WorldToCell(FVector(
			FMath::Clamp(At.X, OriginRep.X + 1.f, OriginRep.X + SX * CellCm - 1.f),
			FMath::Clamp(At.Y, OriginRep.Y + 1.f, OriginRep.Y + SY * CellCm - 1.f),
			FMath::Clamp(At.Z, OriginRep.Z + 1.f, OriginRep.Z + SZ * CellCm - 1.f)), CX, CY, CZ);
	}
	const int32 Rad = FMath::CeilToInt(Radius / CellCm) + 1;
	for (int32 Z = CZ - Rad; Z <= CZ + Rad; ++Z)
		for (int32 Y = CY - Rad; Y <= CY + Rad; ++Y)
			for (int32 X = CX - Rad; X <= CX + Rad; ++X)
			{
				if (X < 0 || Y < 0 || Z < 0 || X >= SX || Y >= SY || Z >= SZ) continue;
				const int32 I = IXYZ(X, Y, Z);
				if (FVector::DistSquared(CellCenter(I), At) > R2) continue;
				if (IgniteCell(I)) ++N;
			}
	if (UXeniaObjects* O = UXeniaObjects::Get(this)) N += O->IgniteAt(At, Radius);
	return N;
}

int32 AXeniaVoxelField::DouseAt(const FVector& At, float Radius)
{
	int32 N = 0;
	TArray<int32> Keys;
	Burning.GetKeys(Keys);
	const float R2 = Radius * Radius;
	for (int32 I : Keys)
	{
		if (FVector::DistSquared(CellCenter(I), At) <= R2) { Burning.Remove(I); ++N; }
	}
	if (UXeniaObjects* O = UXeniaObjects::Get(this)) N += O->DouseAt(At, Radius);
	return N;
}

void AXeniaVoxelField::TickFire(float Dt)
{
	if (Burning.Num() == 0) return;
	FireT += Dt;
	const bool bStep = FireT >= 0.4f;
	if (bStep) FireT = 0.f;
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	TArray<int32> Keys;
	Burning.GetKeys(Keys);
	TArray<int32> Dead, Spread;
	for (int32 I : Keys)
	{
		if (!Cells.IsValidIndex(I) || !XeniaMatter::IsFlammable(Cells[I])) { Dead.Add(I); continue; }
		const FVector At = CellCenter(I);
		if (Pl && Pl->WaterDepthAt(At) > 20.f) { Dead.Add(I); continue; }
		float& T = Burning[I];
		T += Dt;
		if (bStep)
		{
			int32 X, Y, Z;
			if (Coords(I, X, Y, Z))
			{
				const int32 Nbr[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
				for (int32 k = 0; k < 6; ++k)
				{
					const int32 NX = X + Nbr[k][0], NY = Y + Nbr[k][1], NZ = Z + Nbr[k][2];
					if (NX < 0 || NY < 0 || NZ < 0 || NX >= SX || NY >= SY || NZ >= SZ) continue;
					Spread.Add(IXYZ(NX, NY, NZ));
				}
			}
			if (UXeniaObjects* O = UXeniaObjects::Get(this)) O->IgniteAt(At, CellCm * 1.4f);
		}
		const float Life = XeniaMatter::Info(Cells[I]).BurnSec;
		if (Life > 0.f && T >= Life)
		{
			const uint8 Was = Cells[I];
			SetCell(I, Air, true);
			if (HasAuthority()) MulticastCell(I, Air);
			if (UWorld* W = GetWorld()) AXeniaFX::Burst(W, At, XeniaMatter::Color(Was), 30.f, 0.15f, 2);
			Dead.Add(I);
			PersistSoon();
		}
	}
	for (int32 I : Dead) Burning.Remove(I);
	if (bStep) for (int32 I : Spread) IgniteCell(I);
}


void AXeniaVoxelField::AdvanceFire(float Sec)
{
	for (float T = 0.f; T < Sec; T += 0.2f) TickFire(0.2f);
}
