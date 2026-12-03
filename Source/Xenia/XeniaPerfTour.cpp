#include "XeniaPerfTour.h"
#include "XeniaCharacter.h"
#include "XeniaBuggy.h"
#include "XeniaSites.h"
#include "XeniaCamp.h"
#include "XeniaPlanet.h"
#include "XeniaTypes.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "RenderCore.h"
#include "RHI.h"
#include "ProfilingDebugging/CsvProfiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPerf, Log, All);

namespace
{
	const TCHAR* Names[] = { TEXT("landing"), TEXT("gilders_rest"), TEXT("sea_wildlife"), TEXT("guarded_camp"), TEXT("buggy_speed") };
	constexpr int32 NumScenes = 5;
	constexpr float SceneSecs = 14.f, Warm = 3.f;
	float Avg(const TArray<float>& A) { double S = 0; for (float V : A) S += V; return A.Num() ? (float)(S / A.Num()) : 0.f; }
	float P99(TArray<float> A) { if (!A.Num()) return 0.f; A.Sort(); return A[FMath::Clamp(FMath::FloorToInt(A.Num() * 0.99f), 0, A.Num() - 1)]; }
}

AXeniaPerfTour::AXeniaPerfTour() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaPerfTour::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPerfTour"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaPerfTour>()) XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf start"));
}

void AXeniaPerfTour::BeginScene(int32 I)
{
	Scene = I; SceneT = 0.f;
	Frame.Reset(); Game.Reset(); Render.Reset(); Gpu.Reset();
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P) return;
	if (P->Vehicle) P->ServerBuggyUse_Implementation(nullptr);
	AXeniaBuggy::TestThrottle = 0.f;
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	auto Board = [&](uint8 Craft)
	{
		AXeniaBuggy* Best = nullptr;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It)
			if (It->Craft == Craft && !It->Driver && (!Best || It->GetActorLocation().Size2D() < Best->GetActorLocation().Size2D())) Best = *It;
		if (!Best) return;
		P->TeleportTo(Best->GetActorLocation() - Best->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(Best);
		Ride = Best;
		AXeniaBuggy::TestThrottle = 1.f;
	};
	switch (I)
	{
	case 0: P->TeleportTo(FVector(0, 0, 200.f), FRotator::ZeroRotator, false, true); break;
	case 1: if (AXeniaSite* S = AXeniaSite::Find(W, 1)) P->TeleportTo(S->GetActorLocation() + FVector(0, 0, 300.f), FRotator::ZeroRotator, false, true); break;
	case 2: Board(1); break;
	case 3:
	{
		AXeniaCamp* Best = nullptr;
		for (TActorIterator<AXeniaCamp> It(W); It; ++It) if (!Best || It->GetActorLocation().Size2D() < Best->GetActorLocation().Size2D()) Best = *It;
		if (Best)
		{
			FVector At = Best->GetActorLocation() + FVector(2500.f, 0, 0);
			if (Pl) At.Z = FMath::Max(Pl->LandZ(At.X, At.Y), Best->GetActorLocation().Z) + 300.f;
			P->TeleportTo(At, FRotator::ZeroRotator, false, true);
		}
		break;
	}
	case 4: Board(0); break;
	}
	CSV_EVENT_GLOBAL(TEXT("scene_%s"), Names[I]);
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf begin scene=%s at=%s"), Names[I], *P->GetActorLocation().ToCompactString());
}

void AXeniaPerfTour::EndScene()
{
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf scene=%s frames=%d fps=%.1f p99_ms=%.2f frame_ms=%.2f game_ms=%.2f render_ms=%.2f gpu_ms=%.2f"),
		Names[Scene], Frame.Num(), Avg(Frame) > 0.f ? 1000.f / Avg(Frame) : 0.f, P99(Frame), Avg(Frame), Avg(Game), Avg(Render), Avg(Gpu));
}

void AXeniaPerfTour::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (T < Boot) return;
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (Scene < 0) { BeginScene(0); return; }
	if (P) P->Health = P->MaxHealth;   // a measurement run, not a fight
	SceneT += Dt;
	// look around: a slow full turn so every scene is seen from all sides
	if (PC && !(P && P->Vehicle)) { Yaw += 30.f * Dt; PC->SetControlRotation(FRotator(-8.f, Yaw, 0.f)); }
	if (SceneT > Warm)
	{
		Frame.Add(Dt * 1000.f);
		Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
		Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	}
	if (SceneT < SceneSecs) return;
	EndScene();
	if (Scene + 1 < NumScenes) { BeginScene(Scene + 1); return; }
	AXeniaBuggy::TestThrottle = 0.f;
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf DONE"));
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
}
