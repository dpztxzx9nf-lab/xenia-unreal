#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaItems.h"
#include "XeniaPhysics.h"
#include "XeniaAssetHub.h"
#include "XeniaBase.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
#include "XeniaGameMode.h"
#include "XeniaItems.h"
#include "XeniaSave.h"
#include "XeniaTypes.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaVox, Log, All);

AXeniaVoxelField* AXeniaVoxelField::Get(const UWorld* W)
{
	if (!W) return nullptr;
	if (TActorIterator<AXeniaVoxelField> It(W); It) return *It;
	return nullptr;
}

int32 AXeniaVoxelField::OreTierOfVoxel(uint8 M)
{
	return XeniaMatter::Info(M).OreTier;
}

int32 AXeniaVoxelField::VoxelHP(uint8 M)
{
	return XeniaMatter::HP(M);
}

FLinearColor AXeniaVoxelField::VoxelColor(uint8 M)
{
	return XeniaMatter::Color(M);
}

AXeniaVoxelField::AXeniaVoxelField()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(8.f);
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Beacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(Root);
	Beacon->SetIntensity(0.f);
	Beacon->SetCastShadows(false);
	MatMI.SetNum(NumMats);
	Tags.Add(TEXT("Xenia"));
}

void AXeniaVoxelField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaVoxelField, bPlaced);
	DOREPLIFETIME(AXeniaVoxelField, SeedRep);
	DOREPLIFETIME(AXeniaVoxelField, OriginRep);
	DOREPLIFETIME(AXeniaVoxelField, Edits);
	DOREPLIFETIME(AXeniaVoxelField, FirePts);
}

void AXeniaVoxelField::BeginPlay()
{
	Super::BeginPlay();
	if (bPlaced) OnRep_Placed();
}

void AXeniaVoxelField::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && UXeniaSave::Get())
	{
		WriteSave(UXeniaSave::Get()->VoxelWorld);
		UXeniaSave::MarkDirty();
		UXeniaSave::Store();
	}
	Super::EndPlay(Reason);
}

void AXeniaVoxelField::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bHidGround && bGenerated) { HideFakeGround(); bHidGround = true; }
	if (bGenerated && !bAsyncCook) { bAsyncCook = true; for (UProceduralMeshComponent* M : ChunkMeshes) if (M) M->bUseAsyncCooking = true; }
	TickFire(Dt);
	if (HasAuthority()) GatherFire(Dt);
	TickFireVisual(Dt);
	if (PersistT > 0.f && (PersistT -= Dt) <= 0.f && HasAuthority())
	{
		if (UXeniaSave* S = UXeniaSave::Get()) { WriteSave(S->VoxelWorld); UXeniaSave::MarkDirty(); }
	}
	if (DirtyChunks.Num()) RemeshDirty(MeshBudget);
	for (auto& P : DigTokens) P.Value = FMath::Min((float)MaxDigsPerSec, P.Value + (float)MaxDigsPerSec * Dt);
}

void AXeniaVoxelField::Setup(const FVector& InOrigin, int32 InSeed)
{
	EnsureMeshes();
	OriginRep = InOrigin;
	SeedRep = InSeed == 0 ? 7919 : InSeed;
	Edits.Reset();
	AppliedEdits = 0;
	Generate();
	bPlaced = 1;
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
	RemeshDirty(999);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox setup seed=%d origin=%s solids=%d ore=%d,%d,%d,%d"), SeedRep, *OriginRep.ToCompactString(),
		CountMat(Dirt) + CountMat(Stone), CountMat(Ferrite), CountMat(Cobaltine), CountMat(Emberite), CountMat(Voidstone));
}

void AXeniaVoxelField::LoadSave(const FXeniaVoxelSave& S)
{
	EnsureMeshes();
	OriginRep = S.Origin;
	SeedRep = S.Seed == 0 ? 7919 : S.Seed;
	Edits = S.Edits;
	if (Edits.Num() == 0 && S.Areas.Num() > 0)
	{
		for (const FXeniaAreaEdits& A : S.Areas) Edits.Append(A.Edits);
	}
	AppliedEdits = 0;
	Generate();
	ApplyEditsFrom(0);
	bPlaced = 1;
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
	RemeshDirty(999);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox loaded seed=%d edits=%d solids=%d"), SeedRep, Edits.Num(), CountMat(Dirt) + CountMat(Stone) + CountMat(Ferrite) + CountMat(Cobaltine) + CountMat(Emberite) + CountMat(Voidstone));
}

void AXeniaVoxelField::WriteSave(FXeniaVoxelSave& Out) const
{
	Out.Seed = SeedRep;
	Out.Origin = OriginRep;
	Out.SX = SX; Out.SY = SY; Out.SZ = SZ;
	Out.Edits = Edits;
	Out.Areas.Reset();
	const int32 Tile = AXeniaVoxelField::Area;
	TMap<int32, int32> Idx;
	for (const FXeniaVoxelEdit& E : Edits)
	{
		const int32 A = AreaOfIndex(E.I);
		if (A < 0) continue;
		int32* Slot = Idx.Find(A);
		if (!Slot)
		{
			FXeniaAreaEdits TileS;
			int32 X, Y, Z;
			Coords(E.I, X, Y, Z);
			TileS.AX = X / Tile; TileS.AY = Y / Tile;
			Slot = &Idx.Add(A, Out.Areas.Add(TileS));
		}
		Out.Areas[*Slot].Edits.Add(E);
	}
}

void AXeniaVoxelField::OnRep_Placed()
{
	if (!bPlaced || bGenerated) { if (bGenerated) ApplyEditsFrom(AppliedEdits); return; }
	EnsureMeshes();
	Generate();
	ApplyEditsFrom(0);
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
	RemeshDirty(999);
}

void AXeniaVoxelField::OnRep_Edits()
{
	if (!bGenerated) return;
	ApplyEditsFrom(AppliedEdits);
}

void AXeniaVoxelField::MulticastCell_Implementation(int32 Index, uint8 Mat)
{
	if (!bGenerated || !Cells.IsValidIndex(Index)) return;
	if (Cells[Index] == Mat) return;
	SetCell(Index, Mat, false);
}

bool AXeniaVoxelField::Coords(int32 I, int32& X, int32& Y, int32& Z) const
{
	if (I < 0 || I >= SX * SY * SZ) return false;
	X = I % SX;
	const int32 R = I / SX;
	Y = R % SY;
	Z = R / SY;
	return true;
}

int32 AXeniaVoxelField::ChunkId(int32 CX, int32 CY, int32 CZ) const
{
	const int32 NX = (SX + Chunk - 1) / Chunk, NY = (SY + Chunk - 1) / Chunk, NZ = (SZ + Chunk - 1) / Chunk;
	if (CX < 0 || CY < 0 || CZ < 0 || CX >= NX || CY >= NY || CZ >= NZ) return -1;
	return CX + NX * (CY + NY * CZ);
}

bool AXeniaVoxelField::WorldToCell(const FVector& W, int32& X, int32& Y, int32& Z) const
{
	const FVector L = W - OriginRep;
	X = FMath::FloorToInt(L.X / CellCm);
	Y = FMath::FloorToInt(L.Y / CellCm);
	Z = FMath::FloorToInt(L.Z / CellCm);
	return X >= 0 && Y >= 0 && Z >= 0 && X < SX && Y < SY && Z < SZ;
}

int32 AXeniaVoxelField::IndexAtWorld(const FVector& W) const
{
	int32 X, Y, Z;
	if (!WorldToCell(W, X, Y, Z)) return -1;
	return IXYZ(X, Y, Z);
}

FVector AXeniaVoxelField::CellCenter(int32 I) const
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return OriginRep;
	return OriginRep + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, (Z + 0.5f) * CellCm);
}

FVector AXeniaVoxelField::FieldCenter() const
{
	return OriginRep + FVector(SX * CellCm * 0.5f, SY * CellCm * 0.5f, SZ * CellCm * 0.5f);
}

bool AXeniaVoxelField::IsNear(const FVector& W, float Range) const
{
	const FVector C = FieldCenter();
	const FVector E(SX * CellCm * 0.5f + Range, SY * CellCm * 0.5f + Range, SZ * CellCm * 0.5f + Range);
	return FMath::Abs(W.X - C.X) <= E.X && FMath::Abs(W.Y - C.Y) <= E.Y && FMath::Abs(W.Z - C.Z) <= E.Z;
}

int32 AXeniaVoxelField::CountMat(uint8 M) const
{
	int32 N = 0;
	for (uint8 C : Cells) if (C == M) ++N;
	return N;
}

void AXeniaVoxelField::ApplyEditsFrom(int32 Start)
{
	for (int32 i = FMath::Max(0, Start); i < Edits.Num(); ++i)
	{
		const FXeniaVoxelEdit& E = Edits[i];
		if (Cells.IsValidIndex(E.I) && Cells[E.I] != E.M) { Cells[E.I] = E.M; MarkChunkDirty(E.I); }
	}
	AppliedEdits = Edits.Num();
}

void AXeniaVoxelField::SetCell(int32 I, uint8 M, bool bRecord)
{
	if (!Cells.IsValidIndex(I) || Cells[I] == M) return;
	Cells[I] = M;
	CellHP.Remove(I);
	MarkChunkDirty(I);
	if (bRecord && HasAuthority())
	{
		if (EditIndex.Num() != Edits.Num()) { EditIndex.Reset(); for (int32 k = 0; k < Edits.Num(); ++k) EditIndex.Add(Edits[k].I, k); }
		if (const int32* K = EditIndex.Find(I)) Edits[*K].M = M;
		else { FXeniaVoxelEdit E; E.I = I; E.M = M; EditIndex.Add(I, Edits.Add(E)); }
		AppliedEdits = Edits.Num();
	}
}

void AXeniaVoxelField::MarkChunkDirty(int32 I)
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return;
	const int32 Id = ChunkId(X / Chunk, Y / Chunk, Z / Chunk);
	if (Id >= 0) DirtyChunks.AddUnique(Id);
}

void AXeniaVoxelField::PersistSoon()
{
	if (PersistT <= 0.f) PersistT = 2.f;
}


bool AXeniaVoxelField::TraceBeam(const FVector& Start, const FVector& DirN, float MaxDist, int32& OutIndex, FVector& OutHit, FVector& OutNormal, float& OutDist) const
{
	OutIndex = -1;
	if (!bGenerated || DirN.IsNearlyZero()) return false;
	const FVector Dir = DirN.GetSafeNormal();
	// DDA through the grid
	const FVector P0 = Start;
	const FVector P1 = Start + Dir * MaxDist;
	const FVector Min = OriginRep;
	const FVector MaxB = OriginRep + FVector(SX * CellCm, SY * CellCm, SZ * CellCm);
	// entry point on the volume AABB
	FVector E = P0;
	if (P0.X < Min.X || P0.X >= MaxB.X || P0.Y < Min.Y || P0.Y >= MaxB.Y || P0.Z < Min.Z || P0.Z >= MaxB.Z)
	{
		float TEnter = 0.f, TLeave = 1.f;
		auto Slab = [&](float S, float D, float A, float B)
		{
			if (FMath::Abs(D) < 1e-6f) return S >= A && S < B;
			float T0 = (A - S) / D, T1 = (B - S) / D;
			if (T0 > T1) Swap(T0, T1);
			TEnter = FMath::Max(TEnter, T0);
			TLeave = FMath::Min(TLeave, T1);
			return TEnter <= TLeave;
		};
		const FVector Delta = P1 - P0;
		if (!Slab(P0.X, Delta.X, Min.X, MaxB.X) || !Slab(P0.Y, Delta.Y, Min.Y, MaxB.Y) || !Slab(P0.Z, Delta.Z, Min.Z, MaxB.Z)) return false;
		if (TEnter > 1.f || TLeave < 0.f) return false;
		E = P0 + Delta * FMath::Max(TEnter, 0.f) + Dir * 0.1f;
	}
	int32 X, Y, Z;
	if (!WorldToCell(E, X, Y, Z))
	{
		E += Dir * 1.f;
		if (!WorldToCell(E, X, Y, Z)) return false;
	}
	const int32 StepX = Dir.X >= 0 ? 1 : -1, StepY = Dir.Y >= 0 ? 1 : -1, StepZ = Dir.Z >= 0 ? 1 : -1;
	// tMax in world units along Dir
	auto TMaxAxis = [&](int32 C, int32 Step, float Origin, float S, float D) -> float
	{
		if (FMath::Abs(D) < 1e-8f) return 1e30f;
		const float Edge = Origin + (Step > 0 ? (C + 1) : C) * (float)CellCm;
		return (Edge - S) / D;
	};
	float TMaxX = TMaxAxis(X, StepX, OriginRep.X, Start.X, Dir.X);
	float TMaxY = TMaxAxis(Y, StepY, OriginRep.Y, Start.Y, Dir.Y);
	float TMaxZ = TMaxAxis(Z, StepZ, OriginRep.Z, Start.Z, Dir.Z);
	const float TDeltaX = FMath::Abs(CellCm / (FMath::Abs(Dir.X) < 1e-8f ? 1e-8f : Dir.X));
	const float TDeltaY = FMath::Abs(CellCm / (FMath::Abs(Dir.Y) < 1e-8f ? 1e-8f : Dir.Y));
	const float TDeltaZ = FMath::Abs(CellCm / (FMath::Abs(Dir.Z) < 1e-8f ? 1e-8f : Dir.Z));
	FVector N = -Dir;
	for (int32 Step = 0; Step < SX + SY + SZ + 8; ++Step)
	{
		if (X < 0 || Y < 0 || Z < 0 || X >= SX || Y >= SY || Z >= SZ) return false;
		const int32 I = IXYZ(X, Y, Z);
		if (Cells[I] != Air)
		{
			const float T = FMath::Max(0.f, FMath::Min3(TMaxX, TMaxY, TMaxZ) - FMath::Min3(TDeltaX, TDeltaY, TDeltaZ) * 0.0f);
			// hit at the face we entered: the previous tMax that was smallest before this cell... approximate with current min tMax minus tDelta of that axis, messy.
			// Use the smallest current tMax after stepping into this cell? We're at the cell before increment. Distance from start to entry of this cell:
			const float Dist = FVector::Dist(Start, CellCenter(I)) - CellCm * 0.5f;
			OutDist = FMath::Clamp(Dist, 0.f, MaxDist);
			OutHit = Start + Dir * OutDist;
			OutNormal = N;
			OutIndex = I;
			return OutDist <= MaxDist;
		}
		if (TMaxX < TMaxY)
		{
			if (TMaxX < TMaxZ) { N = FVector(-StepX, 0, 0); TMaxX += TDeltaX; X += StepX; }
			else { N = FVector(0, 0, -StepZ); TMaxZ += TDeltaZ; Z += StepZ; }
		}
		else
		{
			if (TMaxY < TMaxZ) { N = FVector(0, -StepY, 0); TMaxY += TDeltaY; Y += StepY; }
			else { N = FVector(0, 0, -StepZ); TMaxZ += TDeltaZ; Z += StepZ; }
		}
		if (FMath::Min3(TMaxX, TMaxY, TMaxZ) - FMath::Min3(TDeltaX, TDeltaY, TDeltaZ) > MaxDist) return false;
	}
	return false;
}

bool AXeniaVoxelField::ServerBeam(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, float Dt)
{
	if (!HasAuthority() || !bGenerated) return false;
	int32 I; FVector Hit, N; float Dist;
	if (!TraceBeam(Start, Dir, 2200.f, I, Hit, N, Dist)) return false;
	const float Worn = Who && Who->BeamWear <= 0.f ? 0.35f : 1.f;
	const float Perk = (Who && Who->Loadout.Perk == 2) ? 1.6f : 1.f;
	const float Up = Who ? (1.f + 0.12f * Who->Loadout.UpBeam) : 1.f;
	const float Dmg = 160.f * Perk * Up * Worn * Dt;
	return DigIndex(I, Who, Dmg, false);
}

bool AXeniaVoxelField::DigIndex(int32 Index, AXeniaCharacter* Who, float Damage, bool bForce)
{
	if (!HasAuthority() || !Cells.IsValidIndex(Index) || !XeniaMatter::IsDiggable(Cells[Index])) return false;
	const uint8 M = Cells[Index];
	const FVector At = CellCenter(Index);
	if (const AXeniaBase* B = AXeniaBase::Get(GetWorld()))
		if (B->bClaimed && B->OnPlot(At, 0.f)) return false;   // no digging on a claimed plot
	if (!bForce && Who && !Who->bIsBot)
	{
		const uint32 Id = Who->GetUniqueID();
		float& Tok = DigTokens.FindOrAdd(Id, (float)MaxDigsPerSec);
		if (Tok < 1.f && Damage < VoxelHP(M)) { /* still allow HP chip, just not a break this frame if starving - actually we chip HP always, break needs a token */ }
		// tokens are spent on a break, not on chipping
	}
	float& HP = CellHP.FindOrAdd(Index, (float)VoxelHP(M));
	HP -= FMath::Max(0.f, Damage);
	if (HP > 0.f && !bForce) return true;
	if (!bForce && Who && !Who->bIsBot)
	{
		float& Tok = DigTokens.FindOrAdd(Who->GetUniqueID(), (float)MaxDigsPerSec);
		if (Tok < 1.f) { HP = 1.f; return true; }   // rate limit: wait for the next token
		Tok -= 1.f;
	}
	const int32 Tier = OreTierOfVoxel(M);
	SetCell(Index, Air, true);
	MulticastCell(Index, Air);
	NotifyNoise(At, Who, M);
	PersistSoon();
	if (Who && !Who->bIsBot)
	{
		const XeniaMatter::FInfo& Inf = XeniaMatter::Info(M);
		if (Inf.YieldItem) Who->AddGathered(Inf.YieldItem, Inf.YieldCount, TEXT("dig"));
	}
	CollapseAround(Index);
	if (UXeniaObjects* O = UXeniaObjects::Get(this)) O->CheckSupportAround(At, 600.f);
	if (AXeniaBase* Bs = AXeniaBase::Get(GetWorld())) if (Bs->bClaimed && Bs->OnPlot(At, 900.f)) Bs->CheckPieceSupport();
	if (UWorld* W = GetWorld())
	{
		AXeniaFX::Burst(W, At, VoxelColor(M), 40.f, 0.2f, 3);
		const FVector Kick = FVector(FMath::FRandRange(-80.f, 80.f), FMath::FRandRange(-80.f, 80.f), 220.f);
		AXeniaDebris::SpawnChunk(W, At, M, Kick);
	}
	return true;
}

void AXeniaVoxelField::NotifyNoise(const FVector& At, AXeniaCharacter* Who, uint8 Mat)
{
	++NoiseEvents;
	const float Radius = 1400.f + 200.f * FMath::Max(0, OreTierOfVoxel(Mat) + 1);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaDigNoise at=%s mat=%d radius=%.0f"), *At.ToCompactString(), (int32)Mat, Radius);
	if (AXeniaGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AXeniaGameMode>() : nullptr)
		GM->ReportNoise(At, Radius, Who);
}

void AXeniaVoxelField::RemeshDirty(int32 Budget)
{
	int32 N = 0;
	for (int32 i = DirtyChunks.Num() - 1; i >= 0 && N < Budget; --i)
	{
		const int32 Id = DirtyChunks[i];
		const int32 NX = (SX + Chunk - 1) / Chunk, NY = (SY + Chunk - 1) / Chunk, NZ = (SZ + Chunk - 1) / Chunk;
		const int32 CX = Id % NX;
		const int32 R = Id / NX;
		const int32 CY = R % NY;
		const int32 CZ = R / NY;
		RemeshChunk(CX, CY, CZ);
		DirtyChunks.RemoveAt(i);
		++N;
	}
}

