#include "XeniaPhysBench.h"
#include "XeniaCharacter.h"
#include "XeniaBuggy.h"
#include "XeniaLoot.h"
#include "XeniaPhysics.h"
#include "XeniaVoxels.h"
#include "XeniaTypes.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/PlayerController.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Engine/Engine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPhysBench, Log, All);

namespace
{
	constexpr float Warmup = 8.f, Measure = 25.f;
	float AvgOf(const TArray<float>& A) { double S = 0; for (float V : A) S += V; return A.Num() ? (float)(S / A.Num()) : 0.f; }
	float P99Of(TArray<float> A) { if (!A.Num()) return 0.f; A.Sort(); return A[FMath::Clamp(FMath::FloorToInt(A.Num() * 0.99f), 0, A.Num() - 1)]; }
}

AXeniaPhysBench::AXeniaPhysBench() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaPhysBench::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPhysBench"))) return;
	int32 Fps = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaBenchFps="), Fps) && Fps > 0 && GEngine) GEngine->Exec(PC->GetWorld(), *FString::Printf(TEXT("t.MaxFPS %d"), Fps));
	if (PC->GetWorld()->SpawnActor<AXeniaPhysBench>()) XENIA_TLOG(LogXeniaPhysBench, Log, TEXT("XeniaPhysBench start"));
}

void AXeniaPhysBench::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P || T < 4.f) return;
	if (!bSpawned)
	{
		bSpawned = true;
		Home = P->GetActorLocation();
		if (const AXeniaVoxelField* VF0 = AXeniaVoxelField::Get(W)) XENIA_TLOG(LogXeniaPhysBench, Log, TEXT("XeniaPhysBench home=%s land=%.0f mat=%d"), *Home.ToCompactString(), VF0->SurfaceZ(Home.X, Home.Y), (int32)VF0->AtWorld(Home));
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(Home, 4000.f);
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// everything starts above the real ground under it (a fixed height would start some inside a hillside)
		auto Above = [&](FVector At, float Up) { FHitResult H; FCollisionQueryParams Q(TEXT("PhysBench"), false, P); if (W->LineTraceSingleByChannel(H, At + FVector(0, 0, 5000.f), At - FVector(0, 0, 5000.f), ECC_WorldStatic, Q)) At.Z = H.ImpactPoint.Z; return At + FVector(0, 0, Up); };
		for (int32 i = 0; i < 6; ++i)
		{
			const FVector At = Above(Home + FRotator(0, i * 60.f, 0).Vector() * 1500.f, 300.f);
			if (AActor* B = W->SpawnActor<AXeniaBuggy>(AXeniaBuggy::StaticClass(), At, FRotator::ZeroRotator, SP)) Bodies.Add(B);
		}
		for (int32 i = 0; i < 16; ++i) DebrisAt.Add(Above(Home + FVector(FMath::FRandRange(-800.f, 800.f), FMath::FRandRange(-800.f, 800.f), 0.f), 400.f));
		for (int32 i = 0; i < 24; ++i)
		{
			const FVector At = Above(Home + FRotator(0, i * 15.f, 0).Vector() * (600.f + 40.f * i), 250.f);
			if (AActor* L = W->SpawnActor<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), At, FRotator::ZeroRotator, SP)) Bodies.Add(L);
		}
		return;
	}
	// keep everything moving: debris trickles in, and the buggies and loot are lifted and dropped again every 3 s
	if (T < Warmup + Measure && FMath::Fmod(T, 0.5f) < Dt)
		if (DebrisAt.Num()) AXeniaDebris::SpawnChunk(W, DebrisAt[FMath::RandRange(0, DebrisAt.Num() - 1)], AXeniaVoxelField::Stone, FVector::ZeroVector);
	DropT -= Dt;
	if (DropT <= 0.f)
	{
		DropT = 3.f;
		for (const TWeakObjectPtr<AActor>& A : Bodies)
			if (A.IsValid())
			{
				A->SetActorLocation(A->GetActorLocation() + FVector(0, 0, 250.f), false, nullptr, ETeleportType::TeleportPhysics);
				if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent())) C->WakeAllRigidBodies();
				A->SetActorTickEnabled(true);
			}
	}
	if (T < Warmup) return;
	if (T < Warmup + Measure)
	{
		Frame.Add(Dt * 1000.f);
		Game.Add(FMath::Max(0.f, (float)(Dt - FApp::GetIdleTime()) * 1000.f));   // busy time: the frame minus the wait for the frame cap
		return;
	}
	if (const AXeniaVoxelField* VF = AXeniaVoxelField::Get(W))
		for (const TWeakObjectPtr<AActor>& A : Bodies)
			if (A.IsValid() && VF->SurfaceZ(A->GetActorLocation().X, A->GetActorLocation().Y) - A->GetActorLocation().Z > 1000.f)
				XENIA_TLOG(LogXeniaPhysBench, Log, TEXT("XeniaPhysBench deep body %s at=%s land=%.0f"), *A->GetName(), *A->GetActorLocation().ToCompactString(), VF->SurfaceZ(A->GetActorLocation().X, A->GetActorLocation().Y));
	const UPhysicsSettings* PS = UPhysicsSettings::Get();
	int32 Awake = 0, Alive = 0;
	for (const TWeakObjectPtr<AActor>& A : Bodies)
		if (A.IsValid()) { ++Alive; if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent())) Awake += C->IsAnyRigidBodyAwake() ? 1 : 0; }
	XENIA_TLOG(LogXeniaPhysBench, Log, TEXT("XeniaPhysBench frames=%d fps=%.1f frame_ms=%.2f frame_p99_ms=%.2f busy_ms=%.2f busy_p99_ms=%.2f bodies=%d awake_at_end=%d substepping=%d max_substeps=%d substep_dt=%.4f max_phys_dt=%.4f"),
		Frame.Num(), Frame.Num() / Measure, AvgOf(Frame), P99Of(Frame), AvgOf(Game), P99Of(Game), Alive, Awake,
		PS->bSubstepping ? 1 : 0, PS->MaxSubsteps, PS->MaxSubstepDeltaTime, PS->MaxPhysicsDeltaTime);
	XENIA_TLOG(LogXeniaPhysBench, Log, TEXT("XeniaPhysBench DONE"));
	SetActorTickEnabled(false);
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
}
