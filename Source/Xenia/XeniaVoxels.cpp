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
#include "GameFramework/CharacterMovementComponent.h"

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
	WaitForBuilds();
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
	CollectBuilt();
	StreamTick(Dt, false);
	DispatchBuilds();
	HandOver(HandOverPerFrame);
	TickFire(Dt);
	if (HasAuthority()) GatherFire(Dt);
	TickFireVisual(Dt);
	if (PersistT > 0.f && (PersistT -= Dt) <= 0.f && HasAuthority())
	{
		if (UXeniaSave* S = UXeniaSave::Get()) { WriteSave(S->VoxelWorld); UXeniaSave::MarkDirty(); }
	}
	if (DirtyChunks.Num()) RemeshDirty(MeshBudget);
	// lean server: what the ground costs, every 30 s (the box runs under a 1 GB budget)
	if (bLean && (MemLogT -= Dt) <= 0.f)
	{
		MemLogT = 30.f;
		const FPlatformMemoryStats M = FPlatformMemory::GetStats();
		int32 NPlayers = 0, NGrounded = 0;   // players standing on built ground (one still falling means ground came too late)
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (const ACharacter* Ch = It->Get() ? Cast<ACharacter>(It->Get()->GetPawn()) : nullptr)
			{ ++NPlayers; if (Ch->GetCharacterMovement() && !Ch->GetCharacterMovement()->IsFalling()) ++NGrounded; }
		UE_LOG(LogTemp, Log, TEXT("XeniaServerMem used_mb=%d peak_mb=%d ground_meshes=%d columns=%d cached_columns=%d edited_chunks=%d players=%d grounded=%d"), (int32)(M.UsedPhysical >> 20), (int32)(M.PeakUsedPhysical >> 20), GroundMeshCount(), LoadedColumns(), ColCache.Num(), ChunkStore.Num(), NPlayers, NGrounded);
	}
	for (auto& P : DigTokens) P.Value = FMath::Min((float)MaxDigsPerSec, P.Value + (float)MaxDigsPerSec * Dt);
}

void AXeniaVoxelField::Setup(const FVector& InOrigin, int32 InSeed)
{
	OriginRep = FVector(OX, OY, OZ);
	SeedRep = InSeed == 0 ? 41771 : InSeed;
	WaitForBuilds();   // no worker reads the noise while the seed changes
	XeniaWorld::SetSeed(SeedRep);
	Edits.Reset();
	AppliedEdits = 0;
	Generate();
	bPlaced = 1;
	StreamTick(0.f, true);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox setup seed=%d world cells=%dx%dx%d full_columns=%d fine_tiles=%d"), SeedRep, SX, SY, SZ, LoadedColumns(), FineTiles());
}

void AXeniaVoxelField::LoadSave(const FXeniaVoxelSave& S)
{
	OriginRep = FVector(OX, OY, OZ);
	SeedRep = S.Seed == 0 ? 41771 : S.Seed;
	WaitForBuilds();   // no worker reads the noise while the seed changes
	XeniaWorld::SetSeed(SeedRep);
	TArray<FXeniaVoxelEdit> In = S.Edits;
	if (In.Num() == 0 && S.Areas.Num() > 0) for (const FXeniaAreaEdits& A : S.Areas) In.Append(A.Edits);
	Edits.Reset();
	int32 Moved = 0;
	for (FXeniaVoxelEdit E : In)
	{
		if (E.L < 0 && S.SX > 0 && S.SY > 0)
		{
			// a v0.22 save: the index was into the old 300 m landing field; move it onto the world grid
			const int32 X = E.I % S.SX, R = E.I / S.SX, Y = R % S.SY, Z = R / S.SY;
			const FVector W = S.Origin + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, (Z + 0.5f) * CellCm);
			E.L = IndexAtWorld(W);
			++Moved;
		}
		if (E.L >= 0) Edits.Add(E);
	}
	AppliedEdits = 0;
	Generate();
	ApplyEditsFrom(0);
	bPlaced = 1;
	StreamTick(0.f, true);
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaVox loaded seed=%d edits=%d moved_from_v022=%d full_columns=%d"), SeedRep, Edits.Num(), Moved, LoadedColumns());
}

void AXeniaVoxelField::WriteSave(FXeniaVoxelSave& Out) const
{
	Out.Seed = SeedRep;
	Out.Origin = FVector(OX, OY, OZ);
	Out.SX = SX; Out.SY = SY; Out.SZ = SZ;
	Out.Edits = Edits;
	Out.Areas.Reset();   // v0.23: one flat list (the index is world-wide)
}

void AXeniaVoxelField::OnRep_Placed()
{
	if (!bPlaced || bGenerated) { if (bGenerated) ApplyEditsFrom(AppliedEdits); return; }
	WaitForBuilds();   // no worker reads the noise while the seed changes
	XeniaWorld::SetSeed(SeedRep);
	Generate();
	ApplyEditsFrom(0);
	StreamTick(0.f, true);
}

void AXeniaVoxelField::OnRep_Edits()
{
	if (!bGenerated) return;
	ApplyEditsFrom(AppliedEdits);
}

void AXeniaVoxelField::MulticastCell_Implementation(int64 Index, uint8 Mat)
{
	if (!bGenerated || !IsCell(Index)) return;
	if (CellAt(Index) == Mat) return;
	SetCell(Index, Mat, false);
}

bool AXeniaVoxelField::Coords(FCell I, int32& X, int32& Y, int32& Z) const
{
	if (I < 0 || I >= (FCell)SX * SY * SZ) return false;
	X = (int32)(I % SX);
	const FCell R = I / SX;
	Y = (int32)(R % SY);
	Z = (int32)(R / SY);
	return true;
}

int32 AXeniaVoxelField::ChunkId(int32 CX, int32 CY, int32 CZ)
{
	if (CX < 0 || CY < 0 || CZ < 0 || CX >= NCX || CY >= NCY || CZ >= NCZ) return -1;
	return CX + NCX * (CY + NCY * CZ);
}

bool AXeniaVoxelField::WorldToCell(const FVector& W, int32& X, int32& Y, int32& Z) const
{
	X = FMath::FloorToInt((W.X - OX) / CellCm);
	Y = FMath::FloorToInt((W.Y - OY) / CellCm);
	Z = FMath::FloorToInt((W.Z - OZ) / CellCm);
	return X >= 0 && Y >= 0 && Z >= 0 && X < SX && Y < SY && Z < SZ;
}

AXeniaVoxelField::FCell AXeniaVoxelField::IndexAtWorld(const FVector& W) const
{
	int32 X, Y, Z;
	if (!WorldToCell(W, X, Y, Z)) return -1;
	return IXYZ(X, Y, Z);
}

FVector AXeniaVoxelField::CellCenter(FCell I) const
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return FVector(OX, OY, OZ);
	return FVector(OX + (X + 0.5f) * CellCm, OY + (Y + 0.5f) * CellCm, OZ + (Z + 0.5f) * CellCm);
}

FVector AXeniaVoxelField::FieldCenter() const
{
	return FVector(0.f, 0.f, OZ + SZ * CellCm * 0.5f);
}

bool AXeniaVoxelField::IsNear(const FVector& W, float Range) const
{
	// v0.23: the whole walkable world is real
	return W.X * W.X + W.Y * W.Y < FMath::Square(XeniaWorld::WorldHalf + Range);
}

int32 AXeniaVoxelField::CountMat(uint8 M) const
{
	int32 N = 0;
	// a 38 m square under the landing, top to bottom
	const int32 X0 = FMath::FloorToInt(-OX / CellCm) - 24, Y0 = FMath::FloorToInt(-OY / CellCm) - 24;
	for (int32 Z = 0; Z < SZ; ++Z) for (int32 Y = Y0; Y < Y0 + 48; ++Y) for (int32 X = X0; X < X0 + 48; ++X)
		if (CellAt(IXYZ(X, Y, Z)) == M) ++N;
	return N;
}

void AXeniaVoxelField::ApplyEditsFrom(int32 Start)
{
	for (int32 i = FMath::Max(0, Start); i < Edits.Num(); ++i)
	{
		const FXeniaVoxelEdit& E = Edits[i];
		if (IsCell(E.L) && CellAt(E.L) != E.M) { PutCell(E.L, E.M); MarkChunkDirty(E.L); }
	}
	AppliedEdits = Edits.Num();
}

void AXeniaVoxelField::SetCell(FCell I, uint8 M, bool bRecord)
{
	if (!IsCell(I) || CellAt(I) == M) return;
	PutCell(I, M);
	CellHP.Remove(I);
	MarkChunkDirty(I);
	if (bRecord && HasAuthority())
	{
		if (EditIndex.Num() != Edits.Num()) { EditIndex.Reset(); for (int32 k = 0; k < Edits.Num(); ++k) EditIndex.Add(Edits[k].L, k); }
		if (const int32* K = EditIndex.Find(I)) Edits[*K].M = M;
		else { FXeniaVoxelEdit E; E.L = I; E.M = M; EditIndex.Add(I, Edits.Add(E)); }
		AppliedEdits = Edits.Num();
	}
}

void AXeniaVoxelField::MarkChunkDirty(FCell I)
{
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return;
	const int32 Id = ChunkId(X / Chunk, Y / Chunk, Z / Chunk);
	if (Id >= 0) { DirtyChunks.AddUnique(Id); ++ChunkGen.FindOrAdd(Id); }
}

void AXeniaVoxelField::PersistSoon()
{
	if (PersistT <= 0.f) PersistT = 2.f;
}


bool AXeniaVoxelField::TraceBeam(const FVector& Start, const FVector& DirN, float MaxDist, FCell& OutIndex, FVector& OutHit, FVector& OutNormal, float& OutDist) const
{
	OutIndex = -1;
	if (!bGenerated || DirN.IsNearlyZero()) return false;
	const FVector Dir = DirN.GetSafeNormal();
	// DDA through the grid
	const FVector P0 = Start;
	const FVector P1 = Start + Dir * MaxDist;
	const FVector Min(OX, OY, OZ);
	const FVector MaxB = Min + FVector((float)SX * CellCm, (float)SY * CellCm, (float)SZ * CellCm);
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
	float TMaxX = TMaxAxis(X, StepX, OX, Start.X, Dir.X);
	float TMaxY = TMaxAxis(Y, StepY, OY, Start.Y, Dir.Y);
	float TMaxZ = TMaxAxis(Z, StepZ, OZ, Start.Z, Dir.Z);
	const float TDeltaX = FMath::Abs(CellCm / (FMath::Abs(Dir.X) < 1e-8f ? 1e-8f : Dir.X));
	const float TDeltaY = FMath::Abs(CellCm / (FMath::Abs(Dir.Y) < 1e-8f ? 1e-8f : Dir.Y));
	const float TDeltaZ = FMath::Abs(CellCm / (FMath::Abs(Dir.Z) < 1e-8f ? 1e-8f : Dir.Z));
	FVector N = -Dir;
	for (int32 Step = 0; Step < SX + SY + SZ + 8; ++Step)
	{
		if (X < 0 || Y < 0 || Z < 0 || X >= SX || Y >= SY || Z >= SZ) return false;
		const FCell I = IXYZ(X, Y, Z);
		if (CellAt(I) != Air)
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

bool AXeniaVoxelField::ServerBeam(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, float Dt, FString* OutWhy)
{
	if (!HasAuthority() || !bGenerated) return false;
	// Step 3: what you hold sets your reach, which matter gives way, and how fast
	const Xenia::FTool& T = Who ? Who->Tool() : Xenia::PlasmaTool();
	FCell I; FVector Hit, N; float Dist;
	if (!TraceBeam(Start, Dir, Who ? Who->ToolRange(Start) : 2200.f, I, Hit, N, Dist)) return false;
	const uint8 M = CellAt(I);
	if (XeniaMatter::ToolTier(M) > T.Tier)
	{
		if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is too hard for %s: it takes a %s"), XeniaMatter::Info(M).Name, Who ? *Who->ToolName() : TEXT("that"), *Xenia::ToolForTier(XeniaMatter::ToolTier(M)));
		return false;
	}
	float Dmg;
	if (T.bPlasma)
	{
		const float Worn = Who && Who->BeamWear <= 0.f ? 0.35f : 1.f;
		const float Perk = (Who && Who->Loadout.Perk == 2) ? 1.6f : 1.f;
		const float Up = Who ? (1.f + 0.12f * Who->Loadout.UpBeam) : 1.f;
		Dmg = 160.f * Perk * Up * Worn * T.Rock * Dt;   // Step 3: a higher Mk cuts faster
	}
	else Dmg = 160.f * ((M == Wood || M == Brush) ? T.Wood : T.Rock) * Dt;
	return DigIndex(I, Who, Dmg, false);
}

bool AXeniaVoxelField::DigIndex(FCell Index, AXeniaCharacter* Who, float Damage, bool bForce)
{
	if (!HasAuthority() || !IsCell(Index) || !XeniaMatter::IsDiggable(CellAt(Index))) return false;
	const uint8 M = CellAt(Index);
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

bool AXeniaVoxelField::FuseAt(FCell T, uint8 Mat, FString& OutWhy, bool bCheckPawns)
{
	if (!HasAuthority() || !IsCell(T)) { OutWhy = TEXT("Out of reach"); return false; }
	const uint8 Was = CellAt(T);
	if (Was != Air && Was != Water) { OutWhy = TEXT("Something is already there"); return false; }
	int32 X, Y, Z;
	if (!Coords(T, X, Y, Z)) return false;
	// support: a solid cell under it within FuseSpan, or a solid neighbour above/beside that is itself held from below
	bool bHeld = false;
	for (int32 k = 1; k <= FuseSpan && Z - k >= 0 && !bHeld; ++k) if (SolidC(X, Y, Z - k)) bHeld = true;
	if (!bHeld)
	{
		static const int32 D[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
		for (const auto& d : D)
		{
			const int32 NX = X + d[0], NY = Y + d[1], NZ = Z + d[2];
			if (!SolidC(NX, NY, NZ)) continue;
			for (int32 k = 1; k <= FuseSpan - 1 && NZ - k >= 0; ++k) if (SolidC(NX, NY, NZ - k)) { bHeld = true; break; }
			if (bHeld) break;
		}
	}
	if (!bHeld) { OutWhy = TEXT("Nothing would hold that up: fuse a column under it first"); return false; }
	const FVector C = CellCenter(T);
	if (bCheckPawns)
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			const FVector P = It->GetActorLocation();
			if (FMath::Abs(P.X - C.X) < CellCm * 0.5f + 40.f && FMath::Abs(P.Y - C.Y) < CellCm * 0.5f + 40.f && FMath::Abs(P.Z - C.Z) < CellCm * 0.5f + 95.f)
			{ OutWhy = TEXT("Someone is standing there"); return false; }
		}
	SetCell(T, Mat, true);
	MulticastCell(T, Mat);
	PersistSoon();
	if (AXeniaBase* Bs = AXeniaBase::Get(GetWorld())) if (Bs->bClaimed && Bs->OnPlot(C, 900.f)) Bs->CheckPieceSupport();
	if (UWorld* W = GetWorld()) AXeniaFX::Burst(W, C, FLinearColor(0.55f, 0.8f, 1.f), 34.f, 0.25f, 4);
	return true;
}

bool AXeniaVoxelField::ServerFuse(AXeniaCharacter* Who, const FVector& Start, const FVector& Dir, FVector& OutAt, FString& OutWhy)
{
	OutWhy.Reset();
	if (!HasAuthority() || !bGenerated || !Who) return false;
	FCell I; FVector Hit, N; float Dist;
	const float Reach = Who->Tool().FuseReach;   // Step 3: a higher Mk reaches farther
	if (!TraceBeam(Start, Dir, Reach, I, Hit, N, Dist)) { OutWhy = FString::Printf(TEXT("The fusing arc needs a surface within %.0f m"), Reach / 100.f); return false; }
	int32 X, Y, Z;
	if (!Coords(I, X, Y, Z)) return false;
	const FIntVector Nn(FMath::RoundToInt(N.X), FMath::RoundToInt(N.Y), FMath::RoundToInt(N.Z));
	const int32 TX = X + Nn.X, TY = Y + Nn.Y, TZ = Z + Nn.Z;
	if (TX < 0 || TY < 0 || TZ < 0 || TX >= SX || TY >= SY || TZ >= SZ) { OutWhy = TEXT("Out of reach"); return false; }
	const FCell T = IXYZ(TX, TY, TZ);
	// what to melt: stone first (mined rock, dirt and sand all come out as stone), then Ferrite ore
	int32 Kind = 0; uint8 Mat = Air;
	if (Who->bIsBot || Who->InfiniteRounds()) { Kind = 0; Mat = Stone; }
	else if (Who->HasMaterial(Xenia::IT_Stone) > 0) { Kind = Xenia::IT_Stone; Mat = Stone; }
	else if (Who->HasMaterial(Xenia::IT_Ferrite) > 0) { Kind = Xenia::IT_Ferrite; Mat = Ferrite; }
	else if (Who->HasMaterial(Xenia::IT_Wood) > 0) { OutWhy = TEXT("Wood only chars under the arc - it won't fuse. Mine stone or Ferrite to build with"); return false; }
	else { OutWhy = TEXT("Nothing to fuse: cut some stone or Ferrite first (G switches to the cutting arc)"); return false; }
	if (!FuseAt(T, Mat, OutWhy)) return false;
	if (Kind) Who->TakeMaterial(Kind, 1);
	OutAt = CellCenter(T);
	++FusedCells;
	UE_LOG(LogXeniaVox, Log, TEXT("XeniaFuse %s mat=%s at=%s"), *Who->DisplayName(), XeniaMatter::Info(Mat).Name, *OutAt.ToCompactString());
	return true;
}

void AXeniaVoxelField::NotifyNoise(const FVector& At, AXeniaCharacter* Who, uint8 Mat)
{
	++NoiseEvents;
	const float Radius = 2200.f + 200.f * FMath::Max(0, OreTierOfVoxel(Mat) + 1);   // v0.24: a loud dig draws a hunt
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


AXeniaVoxelField::FCell AXeniaVoxelField::FindNear(const FVector& At, int32 R, TFunctionRef<bool(uint8)> Pred) const
{
	int32 X0, Y0, Z0;
	WorldToCell(At, X0, Y0, Z0);
	for (int32 Ring = 0; Ring <= R; ++Ring)
		for (int32 dy = -Ring; dy <= Ring; ++dy)
			for (int32 dx = -Ring; dx <= Ring; ++dx)
			{
				if (FMath::Max(FMath::Abs(dx), FMath::Abs(dy)) != Ring) continue;
				const int32 X = X0 + dx, Y = Y0 + dy;
				if (X < 0 || Y < 0 || X >= SX || Y >= SY) continue;
				for (int32 Z = SZ - 1; Z >= 0; --Z)
				{
					const FCell I = IXYZ(X, Y, Z);
					if (Pred(CellAt(I))) return I;
				}
			}
	return -1;
}

bool AXeniaVoxelField::HasChunkMeshAt(const FVector& W) const
{
	int32 X, Y, Z;
	if (!WorldToCell(W, X, Y, Z)) return false;
	return ChunkMeshes.Contains(ChunkId(X / Chunk, Y / Chunk, Z / Chunk));
}
