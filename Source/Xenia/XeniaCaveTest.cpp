#include "XeniaCaveTest.h"
#include "Components/CapsuleComponent.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaTypes.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaCave.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaCaveTest, Log, All);

namespace
{
	constexpr float SearchMax = 300000.f;   // look for a mouth within 3 km of the landing
	constexpr float SearchStep = 1600.f;
	constexpr int32 BoxHalf = 28;           // path search box: 57 x 57 cells (45 m) around the mouth
	constexpr float GoalDepth = 800.f;      // the walk ends at least 8 m under the land, with rock overhead
}

AXeniaCaveTest::AXeniaCaveTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaCaveTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaCaveTest"))) return;
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM || GM->Mode == EXeniaMode::Menu) return;
	if (PC->GetWorld()->SpawnActor<AXeniaCaveTest>()) XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaCaveTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

bool AXeniaCaveTest::SearchSome(int32 Budget)
{
	const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!V || !V->IsReady()) return false;
	const float Cell = (float)AXeniaVoxelField::CellCm;
	for (int32 n = 0; n < Budget && SearchR <= SearchMax; ++n)
	{
		const float X = SearchR * FMath::Cos(SearchA), Y = SearchR * FMath::Sin(SearchA);
		// next point on the spiral: about one step of arc at this radius
		SearchA += SearchR < SearchStep ? 2.f * PI : SearchStep / SearchR;
		if (SearchA >= 2.f * PI) { SearchA = 0.f; SearchR += SearchStep; }
		if (!V->ContainsXY(X, Y)) continue;
		++Columns;
		const float S = V->SurfaceZ(X, Y);
		if (Pl && S < Pl->SeaZ(X, Y) + 60.f) continue;   // dry land only
		// a mouth: the land surface is open air down through several cells
		bool bOpen = true;
		for (float D = 0.5f * Cell; D < 4.f * Cell; D += Cell)
			if (XeniaMatter::IsSolid(V->AtWorld(FVector(X, Y, S - D)))) { bOpen = false; break; }
		if (!bOpen) continue;
		++Mouths;
		if (PathFrom(FVector(X, Y, S))) return true;
		if (Mouths >= 400) { SearchR = SearchMax + 1.f; break; }
	}
	return false;
}

bool AXeniaCaveTest::PathFrom(const FVector& Mouth)
{
	const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	const float Cell = (float)AXeniaVoxelField::CellCm;
	const int64 Ci = V->IndexAtWorld(Mouth);
	if (Ci < 0) return false;
	const FVector C0 = V->CellCenter(Ci);
	// vertical range: from 36 cells under the mouth up to just above the highest land in the box
	float Top = Mouth.Z;
	for (int32 a = -4; a <= 4; ++a) for (int32 b = -4; b <= 4; ++b)
		Top = FMath::Max(Top, V->SurfaceZ(C0.X + a * BoxHalf * Cell / 4.f, C0.Y + b * BoxHalf * Cell / 4.f));
	const int32 KLo = -36, KHi = FMath::Min(64, FMath::CeilToInt((Top - C0.Z) / Cell) + 4);
	const int32 N = 2 * BoxHalf + 1, NK = KHi - KLo + 1;
	TArray<uint8> Solid; Solid.SetNumUninitialized(N * N * NK);
	auto Id = [&](int32 i, int32 j, int32 k) { return i + N * (j + N * k); };
	auto At = [&](int32 i, int32 j, int32 k) { return C0 + FVector((i - BoxHalf) * Cell, (j - BoxHalf) * Cell, (k + KLo) * Cell); };
	for (int32 k = 0; k < NK; ++k) for (int32 j = 0; j < N; ++j) for (int32 i = 0; i < N; ++i)
		Solid[Id(i, j, k)] = XeniaMatter::IsSolid(V->AtWorld(At(i, j, k))) ? 1 : 0;
	auto S = [&](int32 i, int32 j, int32 k) -> bool
	{
		if (k < 0) return true;
		if (i < 0 || j < 0 || i >= N || j >= N || k >= NK) return false;
		return Solid[Id(i, j, k)] != 0;
	};
	auto In = [&](int32 i, int32 j, int32 k) { return i >= 0 && j >= 0 && i < N && j < N && k >= 1 && k + 2 < NK; };
	// somewhere a person can stand: air with a floor and two more cells of headroom
	// and no ledge beside it: every neighbour is wall or has its own floor within a step, so the walk never brushes a pit edge
	auto NoLedge = [&](int32 i, int32 j, int32 k)
	{
		for (int32 dj = -1; dj <= 1; ++dj) for (int32 di = -1; di <= 1; ++di)
			if ((di || dj) && !S(i + di, j + dj, k) && !S(i + di, j + dj, k - 1) && !S(i + di, j + dj, k - 2)) return false;
		return true;
	};
	auto Stand = [&](int32 i, int32 j, int32 k) { return In(i, j, k) && !S(i, j, k) && S(i, j, k - 1) && !S(i, j, k + 1) && !S(i, j, k + 2) && NoLedge(i, j, k); };
	// the walk keeps to floors at least two cells thick; a one-cell floor with air under it is noted for its own check
	auto Floor2 = [&](int32 i, int32 j, int32 k) { return S(i, j, k - 2); };
	auto OpenSky = [&](int32 i, int32 j, int32 k) { for (int32 z = k + 3; z < NK; ++z) if (S(i, j, z)) return false; return true; };
	// out in daylight: open air all the way up past the top of the land, standing on the land itself (not down a pit)
	auto Outside = [&](int32 i, int32 j, int32 k)
	{
		const FVector P = At(i, j, k);
		const float Land = V->SurfaceZ(P.X, P.Y);
		if (At(i, j, NK - 1).Z < Land + 3.f * Cell) return false;   // the box does not reach the sky here
		if (P.Z - 0.5f * Cell < Land - 2.f * Cell) return false;
		return OpenSky(i, j, k);
	};

	TArray<int32> Parent; Parent.Init(-2, N * N * NK);
	TArray<int32> Queue;
	for (int32 j = 0; j < N; ++j) for (int32 i = 0; i < N; ++i)
		for (int32 k = NK - 3; k >= 1; --k)
			if (Stand(i, j, k)) { if (Outside(i, j, k) && Floor2(i, j, k)) { Parent[Id(i, j, k)] = -1; Queue.Add(Id(i, j, k)); } break; }
	int32 GoalId = -1;
	for (int32 q = 0; q < Queue.Num() && GoalId < 0; ++q)
	{
		const int32 Cur = Queue[q];
		const int32 k = Cur / (N * N), j = (Cur / N) % N, i = Cur % N;
		const FVector P = At(i, j, k);
		// under a real roof: rock over the goal and every cell around it (the walker stops within a cell of it)
		bool bRoof = true;
		for (int32 dj = -1; dj <= 1 && bRoof; ++dj) for (int32 di = -1; di <= 1 && bRoof; ++di) bRoof = !OpenSky(i + di, j + dj, k);
		if (V->SurfaceZ(P.X, P.Y) - (P.Z - 0.5f * Cell) >= GoalDepth && bRoof) { GoalId = Cur; break; }
		for (int32 di = -1; di <= 1; ++di) for (int32 dj = -1; dj <= 1; ++dj)
		{
			if (!di && !dj) continue;
			for (int32 dk = 1; dk >= -1; --dk)   // one cell up or down: a path you can walk back out along
			{
				const int32 a = i + di, b = j + dj, c = k + dk;
				if (!Stand(a, b, c)) continue;
				if (!Floor2(a, b, c))
				{
					if (!bThin && c >= 3 && !S(a, b, c - 2) && !S(a, b, c - 3)) { bThin = true; ThinFloor = At(a, b, c) - FVector(0, 0, 0.5f * Cell); }
					continue;
				}
				if (dk > 0 && S(i, j, k + 3)) continue;                             // room to step up
				if (di && dj && (S(i + di, j, FMath::Max(k, c)) || S(i, j + dj, FMath::Max(k, c)))) continue;   // no corner cutting
				if (dk < 0 && S(a, b, k + 2)) continue;                          // headroom stepping down (mirror of the step up)
				const int32 Nx = Id(a, b, c);
				if (Parent[Nx] != -2) continue;
				Parent[Nx] = Cur; Queue.Add(Nx);
			}
		}
	}
	if (GoalId < 0) return false;
	TArray<FVector> Rev;
	for (int32 Cur = GoalId; Cur >= 0; Cur = Parent[Cur])
	{
		const int32 k = Cur / (N * N), j = (Cur / N) % N, i = Cur % N;
		Rev.Add(At(i, j, k) - FVector(0, 0, 0.5f * Cell));   // the floor under the standing cell
	}
	Path.Reset();
	for (int32 n = Rev.Num() - 1; n >= 0; --n) Path.Add(Rev[n]);
	Start = Path[0]; Goal = Path.Last();
	return Path.Num() >= 8;   // a real walk in from outside, not a drop down a shaft
}

bool AXeniaCaveTest::Follow(const TArray<FVector>& Pts, float Dt, int32& Idx)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P || !Pts.Num()) return false;
	const FVector Feet = P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight());
	// skip ahead to whichever of the next few points we are already beside
	for (int32 n = FMath::Min(Idx + 6, Pts.Num() - 1); n > Idx; --n)
		if (FVector::Dist2D(Feet, Pts[n]) < 70.f && FMath::Abs(Feet.Z - Pts[n].Z) < 140.f) { Idx = n; break; }
	if (FVector::Dist2D(Feet, Pts[Idx]) < 55.f && FMath::Abs(Feet.Z - Pts[Idx].Z) < 140.f) ++Idx;
	if (Idx >= Pts.Num()) return true;
	const FVector D = (Pts[Idx] - Feet).GetSafeNormal2D();
	P->AddMovementInput(D, Idx >= Pts.Num() - 2 ? 0.45f : 1.f);   // ease up on the last steps so we stop where we meant to
	PC->SetControlRotation(FRotator(-5.f, D.Rotation().Yaw, 0.f));
	// a one-cell rise in the rock is steeper than a walkable slope: hop it like a player would,
	// rather than pressing into it and sliding sideways along the face (off the path, maybe into a pit)
	const UCharacterMovementComponent* CM = P->GetCharacterMovement();
	if (CM && CM->IsMovingOnGround() && Pts[Idx].Z - Feet.Z > CM->MaxStepHeight && FVector::Dist2D(Feet, Pts[Idx]) < 170.f) P->Jump();
	StuckT += Dt;
	if (StuckT > 1.f)
	{
		if (FVector::Dist(P->GetActorLocation(), StuckFrom) < 30.f) P->Jump();
		StuckFrom = P->GetActorLocation(); StuckT = 0.f;
	}
	return false;
}

void AXeniaCaveTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt; StepT += Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 300.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && P && P->bDead) { Check(TEXT("alive"), false, FString::Printf(TEXT("died at step=%d"), Step)); Step = 1000; }
	const AXeniaVoxelField* VT = AXeniaVoxelField::Get(GetWorld());
	if (P && VT && Step >= 2 && Step <= 5)
	{
		TraceT -= Dt;
		const UCharacterMovementComponent* CM = P->GetCharacterMovement();
		const bool bFalling = CM && CM->IsFalling() && P->GetVelocity().Z < -400.f;
		if (TraceT <= 0.f || bFalling)
		{
			TraceT = bFalling ? 0.5f : 2.f;
			const FVector Ft = P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight());
			FHitResult H; FCollisionQueryParams Q(TEXT("CaveTestTrace"), true, P);
			const bool bHit = GetWorld()->LineTraceSingleByChannel(H, Ft + FVector(0, 0, 50.f), Ft - FVector(0, 0, 800.f), ECC_Pawn, Q);
			XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest trace step=%d t=%.1f wp=%d feet=%s vel=%s mode=%d floor=%s under=%s mesh=%d mat=%d"), Step, StepT, Wp,
				*Ft.ToCompactString(), *P->GetVelocity().ToCompactString(), CM ? (int32)CM->MovementMode : -1, CM ? *GetNameSafe(CM->CurrentFloor.HitResult.GetComponent()) : TEXT("-"),
				bHit ? *FString::Printf(TEXT("%.0f@%s"), H.ImpactPoint.Z, *GetNameSafe(H.GetComponent())) : TEXT("none"),
				VT->HasChunkMeshAt(Ft - FVector(0, 0, 40.f)) ? 1 : 0, (int32)VT->AtWorld(Ft - FVector(0, 0, 40.f)));
			// what is in the way, if the walker is pushing and not moving
			const FVector Dir = P->GetVelocity().GetSafeNormal2D();
			FHitResult B;
			if (!Dir.IsNearlyZero() && GetWorld()->SweepSingleByChannel(B, P->GetActorLocation(), P->GetActorLocation() + Dir * 60.f, P->GetActorQuat(), ECC_Pawn,
				P->GetCapsuleComponent()->GetCollisionShape(), Q))
				XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest blocked by=%s/%s start_inside=%d at=%s normal=%s"), *GetNameSafe(B.GetActor()), *GetNameSafe(B.GetComponent()),
					B.bStartPenetrating ? 1 : 0, *B.ImpactPoint.ToCompactString(), *B.ImpactNormal.ToCompactString());
		}
	}
	if (Step < 1000 && (!P || T < 4.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		if (P) P->SetBeam(false);
		XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	if (!V || !V->IsReady()) return;

	if (Step == 0)   // find a mouth and a walkable way in (spread over frames)
	{
		if (SearchSome(250))
		{
			Check(TEXT("cave_mouth_found"), true, FString::Printf(TEXT("mouth=%s from_landing_m=%.0f columns=%d mouths=%d"), *Start.ToCompactString(), FVector2D(Start).Size() / 100.f, Columns, Mouths));
			Check(TEXT("walkable_path_into_cave"), Path.Num() >= 8, FString::Printf(TEXT("points=%d goal=%s depth=%.0f"), Path.Num(), *Goal.ToCompactString(), V->SurfaceZ(Goal.X, Goal.Y) - Goal.Z));
			FString PathStr;
			for (const FVector& Pt : Path) PathStr += FString::Printf(TEXT(" (%.0f,%.0f,%.0f)"), Pt.X, Pt.Y, Pt.Z);
			XENIA_TLOG(LogXeniaCaveTest, Log, TEXT("XeniaCaveTest path%s"), *PathStr);
			V->EnsureLoadedAround(Start, 4500.f);
			V->EnsureLoadedAround(Goal, 4500.f);
			// the only teleport: stand at the open-sky end of the path, outside in daylight
			P->TeleportTo(Start + FVector(0, 0, P->GetSimpleCollisionHalfHeight() + 10.f), FRotator::ZeroRotator, false, true);
			Step = 1; Wait = 1.f; StepT = 0.f; Wp = 0; StuckT = 0.f; StuckFrom = P->GetActorLocation();
			return;
		}
		if (SearchR > SearchMax)
		{
			Check(TEXT("cave_mouth_found"), false, FString::Printf(TEXT("columns=%d mouths=%d within_m=%.0f"), Columns, Mouths, SearchMax / 100.f));
			Step = 1000;
		}
		return;
	}
	if (Step == 1)   // start outside
	{
		Check(TEXT("starts_outside"), !XeniaCaves::Underground(GetWorld(), P->GetActorLocation()),
			FString::Printf(TEXT("at=%s depth=%.0f"), *P->GetActorLocation().ToCompactString(), XeniaCaves::DepthBelowSurface(GetWorld(), P->GetActorLocation())));
		Step = 2; StepT = 0.f; return;
	}
	if (Step == 2)   // walk in
	{
		const bool bThere = bSettling ? bReachedGoal : Follow(Path, Dt, Wp);
		if ((bThere || StepT > 90.f) && !bSettling) { bSettling = true; bReachedGoal = bThere; Wait = 1.5f; return; }   // stand still a moment, then judge where we really are
		if (bSettling)
		{
			const FVector Feet = P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight());
			// how thick the rock is under each point of the path (cells of solid before air), for diagnosing falls
			FString Floors;
			for (const FVector& Pt : Path)
			{
				int32 Th = 0;
				while (Th < 6 && XeniaMatter::IsSolid(V->AtWorld(Pt - FVector(0, 0, (Th + 0.5f) * (float)AXeniaVoxelField::CellCm)))) ++Th;
				Floors += FString::Printf(TEXT("%d"), Th);
			}
			// what the collision says under the goal, against what the matter says
			{
				FHitResult H; FCollisionQueryParams Q(TEXT("CaveTestFloor"), true, P);
				const bool bHit = GetWorld()->LineTraceSingleByChannel(H, Goal + FVector(0, 0, 150.f), Goal - FVector(0, 0, 1500.f), ECC_WorldStatic, Q);
				Floors += FString::Printf(TEXT(" trace=%s comp=%s fine_tiles=%d loaded_cols=%d"), bHit ? *FString::Printf(TEXT("%.0f"), H.ImpactPoint.Z) : TEXT("none"),
					bHit ? *GetNameSafe(H.GetComponent()) : TEXT("-"), V->FineTiles(), V->LoadedColumns());
			}
			{
				FString Miss; int32 NMiss = 0;
				for (int32 n = 0; n < Path.Num(); ++n) if (!V->HasChunkMeshAt(Path[n] - FVector(0, 0, 0.5f * (float)AXeniaVoxelField::CellCm))) { ++NMiss; if (NMiss <= 4) Miss += FString::Printf(TEXT(" %d:%s"), n, *Path[n].ToCompactString()); }
				Check(TEXT("cave_floors_have_meshes"), NMiss == 0, FString::Printf(TEXT("missing=%d/%d%s"), NMiss, Path.Num(), *Miss));
			}
			Check(TEXT("walked_into_cave"), bThere && FVector::Dist(Feet, Goal) < 220.f && P->GetCharacterMovement()->IsMovingOnGround(),
				FString::Printf(TEXT("t=%.0f wp=%d/%d off=%.0f at=%s goal=%s floors=%s"), StepT, Wp, Path.Num(), FVector::Dist(Feet, Goal), *P->GetActorLocation().ToCompactString(), *Goal.ToCompactString(), *Floors));
			Step = 3; StepT = 0.f;
		}
		return;
	}
	if (Step == 3)   // the game knows we are underground
	{
		const FVector L = P->GetActorLocation();
		const float Depth = XeniaCaves::DepthBelowSurface(GetWorld(), L);
		Check(TEXT("deep_underground"), Depth >= 600.f, FString::Printf(TEXT("depth=%.0f"), Depth));
		Check(TEXT("cave_feels_underground"), XeniaCaves::Underground(GetWorld(), L) && XeniaCaves::CaveFactor(GetWorld(), L) > 0.5f,
			FString::Printf(TEXT("factor=%.2f cave_t=%.2f"), XeniaCaves::CaveFactor(GetWorld(), L), P->CaveT));
		// a wall cell beside us at chest height to mine
		WallCell = -1;
		// in a wide hall the nearest wall can be a few cells off, or only at head or knee height
		for (int32 R = 1; R <= 6 && WallCell < 0; ++R)
			for (int32 a = 0; a < 24 && WallCell < 0; ++a)
			{
				const FVector Chest = L + FVector(0, 0, (a / 8 == 0) ? 30.f : ((a / 8 == 1) ? 100.f : -40.f));
				const FVector Q = Chest + FRotator(0, a * 45.f, 0).Vector() * (R * (float)AXeniaVoxelField::CellCm);
				const int64 I = V->IndexAtWorld(Q);
				if (I >= 0 && XeniaMatter::IsSolid(V->At(I)) && V->At(I) != AXeniaVoxelField::Bedrock) WallCell = I;
			}
		Check(TEXT("cave_wall_in_reach"), WallCell >= 0, TEXT(""));
		EditsBefore = V->NumEdits();
		YieldBefore = P->StoneCount + P->OreCount[0] + P->OreCount[1] + P->OreCount[2] + P->OreCount[3];
		Step = WallCell >= 0 ? 4 : 5; StepT = 0.f; return;
	}
	if (Step == 4)   // mine it with the beam
	{
		const FVector Aim = V->CellCenter(WallCell);
		PC->SetControlRotation((Aim - P->Cam->GetComponentLocation()).Rotation());
		P->SetBeam(true);
		MaxShove = FMath::Max(MaxShove, P->GetVelocity().Size2D());
		if (!XeniaMatter::IsSolid(V->At(WallCell)) || StepT > 8.f)
		{
			P->SetBeam(false);
			if (bFeetCell)   // the second cut is done: stand still and watch
			{
				Check(TEXT("feet_wall_mined"), !XeniaMatter::IsSolid(V->At(WallCell)), FString::Printf(TEXT("mat=%d t=%.1f"), (int32)V->At(WallCell), StepT));
				Step = 40; StepT = 0.f; return;
			}
			const int32 Yield = P->StoneCount + P->OreCount[0] + P->OreCount[1] + P->OreCount[2] + P->OreCount[3];
			Check(TEXT("cave_wall_mined"), !XeniaMatter::IsSolid(V->At(WallCell)) && V->NumEdits() > EditsBefore,
				FString::Printf(TEXT("mat=%d edits %d->%d yield %d->%d t=%.1f"), (int32)V->At(WallCell), EditsBefore, V->NumEdits(), YieldBefore, Yield, StepT));
			// then the rock right beside your feet: the wall and floor the capsule is touching get remeshed
			const FVector L = P->GetActorLocation();
			const FVector Feet = L - FVector(0, 0, P->GetSimpleCollisionHalfHeight() - 40.f);
			const FVector Dir = (V->CellCenter(WallCell) - L).GetSafeNormal2D();
			int64 FeetCell = -1;
			for (int32 a = 0; a < 8 && FeetCell < 0; ++a)
			{
				const int64 I = V->IndexAtWorld(Feet + Dir.RotateAngleAxis(a * 45.f, FVector::UpVector) * (float)AXeniaVoxelField::CellCm);
				if (I >= 0 && XeniaMatter::IsSolid(V->At(I)) && V->At(I) != AXeniaVoxelField::Bedrock) FeetCell = I;
			}
			bFeetCell = true; StepT = 0.f;
			if (FeetCell >= 0) { WallCell = FeetCell; return; }
			Step = 40;
		}
		return;
	}
	if (Step == 40)   // hands off: nothing you just mined may push you around (no depenetration kick, no debris shove)
	{
		MaxShove = FMath::Max(MaxShove, P->GetVelocity().Size2D());
		if (StepT < 2.f) return;
		Check(TEXT("mining_never_shoves_player"), MaxShove < 100.f, FString::Printf(TEXT("max_sideways_cm_s=%.0f (walk is 600)"), MaxShove));
		Step = 5; StepT = 0.f;
		return;
	}
	if (Step == 5)   // and walk back out to the sky
	{
		if (!Back.Num())
		{
			int32 NMiss = 0;
			for (const FVector& Pt : Path) if (!V->HasChunkMeshAt(Pt - FVector(0, 0, 0.5f * (float)AXeniaVoxelField::CellCm))) ++NMiss;
			Check(TEXT("cave_floors_keep_meshes_after_mining"), NMiss == 0, FString::Printf(TEXT("missing=%d/%d"), NMiss, Path.Num()));
		}
		if (!Back.Num()) { for (int32 n = Path.Num() - 1; n >= 0; --n) Back.Add(Path[n]); Wp = 0; StuckT = 0.f; StuckFrom = P->GetActorLocation(); }
		const bool bOut = Follow(Back, Dt, Wp);
		if (bOut || StepT > 90.f)
		{
			const FVector L = P->GetActorLocation();
			Check(TEXT("walked_back_out"), bOut && !XeniaCaves::Underground(GetWorld(), L),
				FString::Printf(TEXT("t=%.0f wp=%d/%d at=%s depth=%.0f"), StepT, Wp, Back.Num(), *L.ToCompactString(), XeniaCaves::DepthBelowSurface(GetWorld(), L)));
			Step = bThin ? 6 : 1000;
		}
		return;
	}
	if (Step == 6)   // a one-cell-thick cave floor (air under it) must still hold a person up
	{
		V->EnsureLoadedAround(ThinFloor, 3000.f);
		P->TeleportTo(ThinFloor + FVector(0, 0, P->GetSimpleCollisionHalfHeight() + 10.f), FRotator::ZeroRotator, false, true);
		Step = 7; Wait = 3.f; return;
	}
	if (Step == 7)
	{
		const float Drop = ThinFloor.Z - (P->GetActorLocation().Z - P->GetSimpleCollisionHalfHeight());
		Check(TEXT("thin_cave_floor_holds"), Drop < 60.f, FString::Printf(TEXT("floor=%s fell=%.0f cm"), *ThinFloor.ToCompactString(), Drop));
		Step = 1000; return;
	}
}
