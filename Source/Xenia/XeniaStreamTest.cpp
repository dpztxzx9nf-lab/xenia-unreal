#include "XeniaStreamTest.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaTypes.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaStreamTest, Log, All);

namespace
{
	constexpr float RunSpeed = 800.f, DriveSpeed = 3000.f;   // cm/s: a sprint, then a fast vehicle
	constexpr float RunTime = 10.f, DriveTime = 40.f;
	constexpr float Settle = 1.f;                            // frames right after the start are not counted
	constexpr float FrameLimitMs = 33.f, ColumnLimitMs = 4.f;
}

AXeniaStreamTest::AXeniaStreamTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaStreamTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaStreamTest"))) return;
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM || GM->Mode == EXeniaMode::Menu) return;
	if (PC->GetWorld()->SpawnActor<AXeniaStreamTest>()) XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest start"));
}

void AXeniaStreamTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaStreamTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	AXeniaVoxelField* VF = AXeniaVoxelField::Get(W);
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (Step == 0)
	{
		if (!P || !VF || !VF->IsReady() || T < 6.f) return;
		Start = P->GetActorLocation();
		// a straight line over new land, staying inside the world: toward the middle when far out, else across it
		const float Len = RunSpeed * RunTime + DriveSpeed * DriveTime;
		FVector2D D2 = FVector2D(Start).Size() > 2000.f * 100.f ? -FVector2D(Start).GetSafeNormal() : FVector2D(Start.X < 0.f ? 1.f : -1.f, 0.3f).GetSafeNormal();
		for (int32 i = 0; i < 16 && !VF->ContainsXY(Start.X + D2.X * Len, Start.Y + D2.Y * Len); ++i)
			D2 = D2.GetRotated(22.5f);
		Dir = FVector(D2, 0.f);
		Here = Start;
		VF->StreamBuildMs = VF->StreamHandMs = VF->StreamColGameMs = 0.f;
		VF->StreamedColumns = 0;
		if (UCharacterMovementComponent* M = P->GetCharacterMovement()) M->SetMovementMode(MOVE_None);
		PC->SetControlRotation(Dir.Rotation() + FRotator(-10.f, 0.f, 0.f));
		XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest go from=%s dir=%s length_m=%.0f"), *Start.ToCompactString(), *Dir.ToCompactString(), Len / 100.f);
		Step = 1;
		return;
	}
	if (!P || !VF) { Check(TEXT("player_present"), false, TEXT("lost the player")); Finish(); return; }
	UCharacterMovementComponent* M = P->GetCharacterMovement();
	auto GroundZ = [&](float X, float Y) { const float S = VF->SurfaceZ(X, Y); return Pl ? FMath::Max(S, Pl->SeaZ(X, Y)) : S; };
	if (Step == 1)
	{
		MoveT += Dt;
		const float Speed = MoveT < RunTime ? RunSpeed : DriveSpeed;
		Dist += Speed * Dt;
		Here = Start + Dir * Dist;
		Here.Z = GroundZ(Here.X, Here.Y) + 120.f;
		P->SetActorLocation(Here, false, nullptr, ETeleportType::TeleportPhysics);
		if (M) M->Velocity = Dir * Speed;   // the loader orders columns by where you are heading
		PC->SetControlRotation(Dir.Rotation() + FRotator(-10.f, 0.f, 0.f));
		if (MoveT > Settle)
		{
			const float Ms = Dt * 1000.f;
			Frames.Add(Ms);
			if (Ms > FrameLimitMs) { ++Over; XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest slow frame ms=%.1f t=%.1f speed=%.0f building=%d"), Ms, MoveT, Speed, VF->StreamingColumns()); }
			if (Ms > WorstMs) { WorstMs = Ms; WorstAt = MoveT; }
		}
		SampleT -= Dt;
		if (SampleT <= 0.f && MoveT > Settle)
		{
			SampleT = 0.25f;
			++Samples;
			FHitResult H; FCollisionQueryParams Q(TEXT("StreamTest"), false, P);
			const bool bGround = W->LineTraceSingleByObjectType(H, Here + FVector(0, 0, 200.f), Here - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
			const bool bWater = Pl && Pl->SeaZ(Here.X, Here.Y) > VF->SurfaceZ(Here.X, Here.Y);
			if (!bGround && !bWater) { ++NoGround; if (FirstNoGround.IsEmpty()) FirstNoGround = FString::Printf(TEXT("t=%.1f at=%s"), MoveT, *Here.ToCompactString()); }
			if (!VF->ColumnLoadedAt(Here)) ++NotLoaded;
		}
		if (MoveT >= RunTime + DriveTime) { Step = 2; if (M) M->Velocity = FVector::ZeroVector; }
		return;
	}
	if (Step == 2)
	{
		StopT += Dt;
		if (StopT < 4.f) return;
		Frames.Sort();
		const float P99 = Frames.Num() ? Frames[FMath::Clamp(FMath::FloorToInt(Frames.Num() * 0.99f), 0, Frames.Num() - 1)] : 0.f;
		double Sum = 0; for (float F : Frames) Sum += F;
		XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest stats frames=%d avg_ms=%.2f p99_ms=%.2f worst_ms=%.1f worst_t=%.1f columns=%d column_build_max_ms=%.1f column_game_max_ms=%.2f hand_over_frame_max_ms=%.2f"),
			Frames.Num(), Frames.Num() ? Sum / Frames.Num() : 0.0, P99, WorstMs, WorstAt, VF->StreamedColumns, VF->StreamBuildMs, VF->StreamColGameMs, VF->StreamHandMs);
		Check(TEXT("no_frame_over_33ms"), Over == 0 && Frames.Num() > 100, FString::Printf(TEXT("over=%d worst_ms=%.1f at_t=%.1f p99_ms=%.2f frames=%d"), Over, WorstMs, WorstAt, P99, Frames.Num()));
		Check(TEXT("column_under_4ms_game_thread"), VF->StreamColGameMs < ColumnLimitMs, FString::Printf(TEXT("worst_column_ms=%.2f worst_frame_hand_over_ms=%.2f build_on_worker_max_ms=%.1f"), VF->StreamColGameMs, VF->StreamHandMs, VF->StreamBuildMs));
		Check(TEXT("columns_streamed_on_workers"), VF->StreamedColumns >= 100, FString::Printf(TEXT("columns=%d"), VF->StreamedColumns));
		Check(TEXT("ground_always_under_player"), NoGround == 0, FString::Printf(TEXT("missing=%d of %d first=%s"), NoGround, Samples, *FirstNoGround));
		Check(TEXT("full_ground_ready_under_player"), NotLoaded * 20 <= Samples, FString::Printf(TEXT("not_loaded=%d of %d"), NotLoaded, Samples));
		const FVector Feet(Here.X, Here.Y, VF->SurfaceZ(Here.X, Here.Y) - 40.f);
		Check(TEXT("cell_mesh_under_player_at_stop"), VF->HasChunkMeshAt(Feet) || (Pl && Pl->SeaZ(Here.X, Here.Y) > Feet.Z + 200.f), FString::Printf(TEXT("at=%s loaded=%d"), *Feet.ToCompactString(), VF->ColumnLoadedAt(Feet) ? 1 : 0));
		if (M) M->SetMovementMode(MOVE_Walking);
		Step = 3; StopT = 0.f; Hop = 0;
		return;
	}
	if (Step == 3)   // teleports (respawn, fast travel): you land on the real ground, never on the coarse far surface
	{
		StopT += Dt;
		if (Hop > 0 && StopT < 1.5f) return;
		if (Hop > 0)
		{
			const FVector L = P->GetActorLocation();
			FHitResult H; FCollisionQueryParams Q(TEXT("XeniaStreamFar"), false, P);
			const bool bHit = W->SweepSingleByChannel(H, L, L - FVector(0, 0, 400.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(30.f), Q);
			const float Feet = L.Z - P->GetSimpleCollisionHalfHeight();
			const float Sz = VF->SurfaceZ(L.X, L.Y);
			const bool bFar = bHit && VF->IsFarGround(H.GetComponent());
			if (bFar || !bHit || FMath::Abs(Feet - Sz) > 90.f) ++FarStands;
			XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest hop=%d at=%s feet=%.0f cell_surface=%.0f under=%s far=%d"), Hop, *L.ToCompactString(), Feet, Sz, bHit ? *GetNameSafe(H.GetComponent()) : TEXT("none"), bFar ? 1 : 0);
		}
		if (Hop >= 4)
		{
			Check(TEXT("teleport_lands_on_real_ground"), FarStands == 0 && VF->FarGroundBlockingPawns() == 0, FString::Printf(TEXT("bad_landings=%d of 4 far_meshes_blocking_pawns=%d"), FarStands, VF->FarGroundBlockingPawns()));
			Finish();
			return;
		}
		// somewhere new each hop, across the world from here (land the streamer has not built yet)
		const FVector2D XY = FVector2D(Here).GetRotated(90.f * (Hop + 1)) * 0.6f + FVector2D(30000.f * Hop, -20000.f * Hop);
		const FVector To = Pl ? Pl->DryLandNear(XY, 120.f) : FVector(XY, VF->SurfaceZ(XY.X, XY.Y));
		VF->EnsureLoadedAround(To, 3000.f);   // as the respawn does
		P->TeleportTo(FVector(To.X, To.Y, VF->SurfaceZ(To.X, To.Y) + P->GetSimpleCollisionHalfHeight() + 20.f), FRotator::ZeroRotator, false, true);
		++Hop; StopT = 0.f;
		return;
	}
}
void AXeniaStreamTest::Finish()
{
	XENIA_TLOG(LogXeniaStreamTest, Log, TEXT("XeniaStreamTest DONE pass=%d fail=%d"), Pass, Fail);
	SetActorTickEnabled(false);
	Step = 99;
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit")))
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
}
