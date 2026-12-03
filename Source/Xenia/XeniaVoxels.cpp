#include "XeniaVoxels.h"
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
	switch (M)
	{
	case Ferrite: return 0;
	case Cobaltine: return 1;
	case Emberite: return 2;
	case Voidstone: return 3;
	default: return -1;
	}
}

int32 AXeniaVoxelField::VoxelHP(uint8 M)
{
	static const int32 H[] = { 0, 80, 160, 200, 280, 360, 450 };
	return H[FMath::Clamp((int32)M, 0, NumMats - 1)];
}

FLinearColor AXeniaVoxelField::VoxelColor(uint8 M)
{
	switch (M)
	{
	case Dirt: return FLinearColor(0.42f, 0.28f, 0.16f);
	case Stone: return FLinearColor(0.22f, 0.20f, 0.26f);
	case Ferrite: return Xenia::OreColor(0);
	case Cobaltine: return Xenia::OreColor(1);
	case Emberite: return Xenia::OreColor(2);
	case Voidstone: return Xenia::OreColor(3);
	default: return FLinearColor::Black;
	}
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
	const int32 NX = (SX + Chunk - 1) / Chunk, NY = (SY + Chunk - 1) / Chunk, NZ = (SZ + Chunk - 1) / Chunk;
	ChunkMeshes.SetNum(NX * NY * NZ);
	for (int32 z = 0; z < NZ; ++z)
		for (int32 y = 0; y < NY; ++y)
			for (int32 x = 0; x < NX; ++x)
			{
				const int32 Id = x + NX * (y + NY * z);
				UProceduralMeshComponent* M = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Vox%d_%d_%d"), x, y, z));
				M->SetupAttachment(Root);
				M->SetCanEverAffectNavigation(false);
				M->SetCastShadow(true);
				M->bUseAsyncCooking = true;
				M->SetCollisionObjectType(ECC_WorldStatic);
				M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				M->SetCollisionResponseToAllChannels(ECR_Block);
				ChunkMeshes[Id] = M;
			}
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
	if (PersistT > 0.f && (PersistT -= Dt) <= 0.f && HasAuthority())
	{
		if (UXeniaSave* S = UXeniaSave::Get()) { WriteSave(S->VoxelWorld); UXeniaSave::MarkDirty(); }
	}
	if (DirtyChunks.Num()) RemeshDirty(MeshBudget);
	for (auto& P : DigTokens) P.Value = FMath::Min((float)MaxDigsPerSec, P.Value + (float)MaxDigsPerSec * Dt);
}

void AXeniaVoxelField::Setup(const FVector& InOrigin, int32 InSeed)
{
	OriginRep = InOrigin;
	SeedRep = InSeed == 0 ? 7919 : InSeed;
	Edits.Reset();
	AppliedEdits = 0;
	Generate();
	bPlaced = 1;
	BuildBeacon();
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
	RemeshDirty(999);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox setup seed=%d origin=%s solids=%d ore=%d,%d,%d,%d"), SeedRep, *OriginRep.ToCompactString(),
		CountMat(Dirt) + CountMat(Stone), CountMat(Ferrite), CountMat(Cobaltine), CountMat(Emberite), CountMat(Voidstone));
}

void AXeniaVoxelField::LoadSave(const FXeniaVoxelSave& S)
{
	OriginRep = S.Origin;
	SeedRep = S.Seed == 0 ? 7919 : S.Seed;
	Edits = S.Edits;
	AppliedEdits = 0;
	Generate();
	ApplyEditsFrom(0);
	bPlaced = 1;
	BuildBeacon();
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
	RemeshDirty(999);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox loaded seed=%d edits=%d solids=%d"), SeedRep, Edits.Num(), CountMat(Dirt) + CountMat(Stone) + CountMat(Ferrite) + CountMat(Cobaltine) + CountMat(Emberite) + CountMat(Voidstone));
}

void AXeniaVoxelField::WriteSave(FXeniaVoxelSave& Out) const
{
	Out.Seed = SeedRep;
	Out.Origin = OriginRep;
	Out.Edits = Edits;
}

void AXeniaVoxelField::OnRep_Placed()
{
	if (!bPlaced || bGenerated) { if (bGenerated) ApplyEditsFrom(AppliedEdits); return; }
	Generate();
	ApplyEditsFrom(0);
	BuildBeacon();
	for (int32 i = 0; i < ChunkMeshes.Num(); ++i) DirtyChunks.AddUnique(i);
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

void AXeniaVoxelField::Generate()
{
	Cells.SetNumZeroed(SX * SY * SZ);
	CellHP.Reset();
	FRandomStream R(SeedRep);
	auto Hash = [&](int32 X, int32 Y, int32 Z, int32 S) -> uint32
	{
		uint32 H = (uint32)(X * 73856093) ^ (uint32)(Y * 19349663) ^ (uint32)(Z * 83492791) ^ (uint32)(S * 39916801);
		H ^= H >> 13; H *= 1274126177u; return H;
	};
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
		{
			const float NX = (X - (SX - 1) * 0.5f) / (SX * 0.5f);
			const float NY = (Y - (SY - 1) * 0.5f) / (SY * 0.5f);
			const float Rad = FMath::Sqrt(NX * NX + NY * NY);
			const float Edge = FMath::Clamp(1.f - FMath::Max(0.f, Rad - 0.55f) / 0.5f, 0.f, 1.f);
			const float N = FMath::PerlinNoise2D(FVector2D(X * 0.13f + SeedRep * 0.001f, Y * 0.13f));
			int32 H = FMath::RoundToInt((7.f + (N * 0.5f + 0.5f) * 10.f) * Edge);
			H = FMath::Clamp(H, 0, SZ - 1);
			for (int32 Z = 0; Z < H; ++Z)
			{
				const int32 Depth = H - 1 - Z;
				uint8 M = Depth <= 1 ? Dirt : Stone;
				const uint32 Hv = Hash(X, Y, Z, SeedRep);
				const float Chance = (Hv % 1000) / 1000.f;
				if (Depth >= 14 && Chance < 0.045f) M = Voidstone;
				else if (Depth >= 10 && Chance < 0.07f) M = Emberite;
				else if (Depth >= 5 && Chance < 0.10f) M = Cobaltine;
				else if (Depth >= 1 && Chance < 0.14f) M = Ferrite;
				Cells[IXYZ(X, Y, Z)] = M;
			}
		}
	bGenerated = true;
	AppliedEdits = 0;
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
		bool bFound = false;
		for (FXeniaVoxelEdit& E : Edits) if (E.I == I) { E.M = M; bFound = true; break; }
		if (!bFound) { FXeniaVoxelEdit E; E.I = I; E.M = M; Edits.Add(E); }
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

void AXeniaVoxelField::BuildBeacon()
{
	if (!Beacon) return;
	Beacon->SetWorldLocation(OriginRep + FVector(SX * CellCm * 0.5f, SY * CellCm * 0.5f, SZ * CellCm * 0.85f));
	Beacon->SetLightColor(FLinearColor(0.35f, 0.95f, 1.f));
	Beacon->SetIntensity(6000.f);
	Beacon->SetAttenuationRadius(1800.f);
	Beacon->SetVisibility(true);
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
	if (!HasAuthority() || !Cells.IsValidIndex(Index) || Cells[Index] == Air) return false;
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
	if (Tier >= 0 && Who && !Who->bIsBot) Who->AddOre(1, Tier);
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

void AXeniaVoxelField::RemeshChunk(int32 CX, int32 CY, int32 CZ)
{
	const int32 Id = ChunkId(CX, CY, CZ);
	if (Id < 0 || !ChunkMeshes.IsValidIndex(Id) || !ChunkMeshes[Id]) return;
	UProceduralMeshComponent* Mesh = ChunkMeshes[Id];
	const int32 X0 = CX * Chunk, Y0 = CY * Chunk, Z0 = CZ * Chunk;
	const int32 X1 = FMath::Min(X0 + Chunk, SX), Y1 = FMath::Min(Y0 + Chunk, SY), Z1 = FMath::Min(Z0 + Chunk, SZ);
	auto Solid = [&](int32 X, int32 Y, int32 Z) -> uint8
	{
		if (X < 0 || Y < 0 || Z < 0 || X >= SX || Y >= SY || Z >= SZ) return Air;
		return Cells[IXYZ(X, Y, Z)];
	};
	// one section per material (1..NumMats-1)
	for (uint8 Mat = Dirt; Mat < NumMats; ++Mat)
	{
		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Norms;
		TArray<FVector2D> UV;
		TArray<FLinearColor> Cols;
		TArray<FProcMeshTangent> Tans;
		const FLinearColor C = VoxelColor(Mat);
		auto Face = [&](const FVector& P, const FVector& A, const FVector& B, const FVector& N)
		{
			const int32 B0 = Verts.Num();
			const FVector Q[4] = { P, P + A, P + A + B, P + B };
			for (int32 k = 0; k < 4; ++k)
			{
				Verts.Add(Q[k]);
				Norms.Add(N);
				UV.Add(FVector2D((k == 1 || k == 2) ? 1.f : 0.f, (k >= 2) ? 1.f : 0.f));
				Cols.Add(C);
				Tans.Add(FProcMeshTangent(A.GetSafeNormal(), false));
			}
			Tris.Add(B0); Tris.Add(B0 + 1); Tris.Add(B0 + 2);
			Tris.Add(B0); Tris.Add(B0 + 2); Tris.Add(B0 + 3);
		};
		const float S = (float)CellCm;
		for (int32 Z = Z0; Z < Z1; ++Z)
			for (int32 Y = Y0; Y < Y1; ++Y)
				for (int32 X = X0; X < X1; ++X)
				{
					if (Solid(X, Y, Z) != Mat) continue;
					const FVector P = OriginRep + FVector(X * S, Y * S, Z * S) - GetActorLocation();
					if (Solid(X - 1, Y, Z) == Air) Face(P + FVector(0, 0, 0), FVector(0, 0, S), FVector(0, S, 0), FVector(-1, 0, 0));
					if (Solid(X + 1, Y, Z) == Air) Face(P + FVector(S, 0, 0), FVector(0, S, 0), FVector(0, 0, S), FVector(1, 0, 0));
					if (Solid(X, Y - 1, Z) == Air) Face(P + FVector(0, 0, 0), FVector(S, 0, 0), FVector(0, 0, S), FVector(0, -1, 0));
					if (Solid(X, Y + 1, Z) == Air) Face(P + FVector(0, S, 0), FVector(0, 0, S), FVector(S, 0, 0), FVector(0, 1, 0));
					if (Solid(X, Y, Z - 1) == Air) Face(P + FVector(0, 0, 0), FVector(0, S, 0), FVector(S, 0, 0), FVector(0, 0, -1));
					if (Solid(X, Y, Z + 1) == Air) Face(P + FVector(0, 0, S), FVector(S, 0, 0), FVector(0, S, 0), FVector(0, 0, 1));
				}
		const int32 Sec = Mat - 1;
		if (Verts.Num() == 0)
		{
			if (Mesh->GetNumSections() > Sec) Mesh->ClearMeshSection(Sec);
			continue;
		}
		Mesh->CreateMeshSection_LinearColor(Sec, Verts, Tris, Norms, UV, Cols, Tans, true);
		if (!MatMI[Mat])
		{
			UMaterialInterface* Base = nullptr;
			if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
				Base = (Mat >= Ferrite && Hub->GlowMat) ? Hub->GlowMat.Get() : (Hub->RockMat ? Hub->RockMat.Get() : Hub->ColorMat.Get());
			if (Base)
			{
				MatMI[Mat] = UMaterialInstanceDynamic::Create(Base, this);
				MatMI[Mat]->SetVectorParameterValue(TEXT("Color"), C);
				MatMI[Mat]->SetVectorParameterValue(TEXT("Color2"), C * 0.7f);
			}
		}
		if (MatMI[Mat]) Mesh->SetMaterial(Sec, MatMI[Mat]);
	}
}
