#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaObjects.h"
#include "XeniaBase.h"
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
				M->bUseAsyncCooking = false;   // the first build cooks right away so nobody falls through; edits cook async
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
	if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) N += B->IgniteAt(At, Radius);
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
	if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) N += B->DouseAt(At, Radius);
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
				// fire reaches every touching cell, edges and corners too (brush on a slope still carries it)
				for (int32 k = 0; k < 27; ++k)
				{
					if (k == 13) continue;
					const int32 NX = X + (k % 3) - 1, NY = Y + ((k / 3) % 3) - 1, NZ = Z + (k / 9) - 1;
					if (NX < 0 || NY < 0 || NZ < 0 || NX >= SX || NY >= SY || NZ >= SZ) continue;
					Spread.Add(IXYZ(NX, NY, NZ));
				}
			}
			if (UXeniaObjects* O = UXeniaObjects::Get(this)) O->IgniteAt(At, CellCm * 1.4f);
			if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) B->IgniteAt(At, CellCm * 1.4f);
		}
		const float Life = XeniaMatter::Info(Cells[I]).BurnSec;
		if (Life > 0.f && T >= Life)
		{
			const uint8 Was = Cells[I];
			SetCell(I, Air, true);
			if (HasAuthority()) MulticastCell(I, Air);
			if (UWorld* W = GetWorld()) AXeniaFX::Burst(W, At, XeniaMatter::Color(Was), 30.f, 0.15f, 2);
			Dead.Add(I);
			if (HasAuthority()) BurntOut.Add(I);
			PersistSoon();
		}
	}
	for (int32 I : Dead) Burning.Remove(I);
	if (bStep) for (int32 I : Spread) IgniteCell(I);
	if (BurntOut.Num()) { TArray<int32> Gone = MoveTemp(BurntOut); BurntOut.Reset(); for (int32 I : Gone) CollapseAround(I); }
}


void AXeniaVoxelField::AdvanceFire(float Sec)
{
	for (float T = 0.f; T < Sec; T += 0.2f) TickFire(0.2f);
}
