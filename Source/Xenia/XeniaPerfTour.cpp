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
#include "XeniaObjects.h"
#include "XeniaLoot.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UnrealClient.h"
#include "Kismet/KismetMathLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPerf, Log, All);

namespace
{
	const TCHAR* PerfTourNames[] = { TEXT("landing"), TEXT("gilders_rest"), TEXT("sea_wildlife"), TEXT("guarded_camp"), TEXT("buggy_speed") };
	constexpr int32 NumScenes = 5;
	constexpr float SceneSecs = 14.f, Warm = 3.f;
	float Avg(const TArray<float>& A) { double S = 0; for (float V : A) S += V; return A.Num() ? (float)(S / A.Num()) : 0.f; }
	float P99(TArray<float> A) { if (!A.Num()) return 0.f; A.Sort(); return A[FMath::Clamp(FMath::FloorToInt(A.Num() * 0.99f), 0, A.Num() - 1)]; }
}

AXeniaPerfTour::AXeniaPerfTour() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaPerfTour::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPerfTour"))) return;
	if (AXeniaPerfTour* A = PC->GetWorld()->SpawnActor<AXeniaPerfTour>()) A->bShots = FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"));
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf start"));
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
	CSV_EVENT_GLOBAL(TEXT("scene_%s"), PerfTourNames[I]);
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf begin scene=%s at=%s"), PerfTourNames[I], *P->GetActorLocation().ToCompactString());
}

void AXeniaPerfTour::EndScene()
{
	// what is awake right now (vehicles and loot are Chaos bodies since v0.21)
	int32 Veh = 0, VehAwake = 0, Loot = 0, LootAwake = 0;
	for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It) { ++Veh; if (UPrimitiveComponent* R = Cast<UPrimitiveComponent>(It->GetRootComponent())) if (R->IsSimulatingPhysics() && R->RigidBodyIsAwake()) ++VehAwake; }
	for (TActorIterator<AXeniaLootDrop> It(GetWorld()); It; ++It) { ++Loot; if (UPrimitiveComponent* R = Cast<UPrimitiveComponent>(It->GetRootComponent())) if (R->IsSimulatingPhysics() && R->RigidBodyIsAwake()) ++LootAwake; }
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf awake scene=%s vehicles=%d awake=%d loot=%d awake=%d actors=%d"), PerfTourNames[Scene], Veh, VehAwake, Loot, LootAwake, GetWorld()->GetActorCount());
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf scene=%s frames=%d fps=%.1f p99_ms=%.2f frame_ms=%.2f game_ms=%.2f render_ms=%.2f gpu_ms=%.2f"),
		PerfTourNames[Scene], Frame.Num(), Avg(Frame) > 0.f ? 1000.f / Avg(Frame) : 0.f, P99(Frame), Avg(Frame), Avg(Game), Avg(Render), Avg(Gpu));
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
	if (ShotI >= 0 && ShotI < 3)
	{
		if (PC && P) { const FRotator R = UKismetMathLibrary::FindLookAtRotation(PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : P->GetActorLocation(), Focus); PC->SetControlRotation(FRotator(FMath::Clamp(R.Pitch, -40.f, 20.f), R.Yaw, 0.f)); }
		ShotT += Dt;
		if (ShotT > 6.f) { ++ShotI; ShotT = 0.f; if (ShotI < 3) ShotScene(ShotI, -1.f); return; }
		ShotScene(ShotI, ShotT);
		return;
	}
	if (ShotI >= 3) { XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf DONE")); SetActorTickEnabled(false); UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); return; }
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
	if (bShots && !bShotTaken && SceneT > 8.f) { bShotTaken = true; Shot(*FString::Printf(TEXT("v21_%s"), PerfTourNames[Scene])); }
	if (SceneT < SceneSecs) return;
	EndScene();
	bShotTaken = false;
	if (Scene + 1 < NumScenes) { BeginScene(Scene + 1); return; }
	AXeniaBuggy::TestThrottle = 0.f;
	if (bShots && ShotI < 0) { if (P && P->Vehicle) P->ServerBuggyUse_Implementation(nullptr); ShotI = 0; ShotT = 0.f; ShotScene(0, -1.f); return; }
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaPerf DONE"));
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
}

void AXeniaPerfTour::Shot(const TCHAR* Name)
{
	FScreenshotRequest::RequestScreenshot(FString(Name) + TEXT(".png"), true, false);   // with the HUD, so the object readout shows
	XENIA_TLOG(LogXeniaPerf, Log, TEXT("XeniaShot %s"), Name);
}

// -XeniaShots: three short scenes for a visual check. At < 0 sets the scene up; then shots at fixed times.
void AXeniaPerfTour::ShotScene(int32 I, float At)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!P || !Pl) return;
	const float Prev = PrevAt; PrevAt = At;
	auto Hit = [&](float When) { return Prev < When && At >= When; };
	auto Once = [&](float When, const TCHAR* Name) { if (Hit(When)) Shot(Name); };
	if (I == 0)   // swim: drop in under the surface south of the landing, then float up
	{
		if (At < 0.f) { const float Sz = Pl->SeaZ(0.f, -4200.f); P->TeleportTo(FVector(0.f, -4200.f, Sz - 160.f), FRotator(0, -90.f, 0), false, true); Focus = FVector(0.f, -9000.f, Sz); return; }
		Once(0.6f, TEXT("v21_swim_under")); Once(4.f, TEXT("v21_swim_surface"));
	}
	else if (I == 1)   // break: aim at the nearest rock (HUD readout), then break it into Chaos chunks
	{
		UXeniaObjects* O = UXeniaObjects::Get(W);
		if (At < 0.f)
		{
			Target = nullptr; TargetI = -1;
			if (UInstancedStaticMeshComponent* C = O ? O->FindSet(XeniaObj::K_Rock, 1) : nullptr)
			{
				float Best = 1e12f;
				for (int32 k = 0; k < C->GetInstanceCount(); ++k)
				{
					FTransform It; C->GetInstanceTransform(k, It, true);
					const float D = It.GetLocation().SizeSquared2D();
					if (D < Best && D > FMath::Square(1500.f) && !O->IsGone(C, k) && O->HpOf(C, k) < 5000.f) { Best = D; TargetI = k; Focus = It.GetLocation(); }
				}
				Target = C;
			}
			if (TargetI >= 0) { const FVector Dir = (FVector(Focus.X, Focus.Y, 0.f)).GetSafeNormal2D(); FVector At2 = Focus - Dir * 700.f; At2.Z = Pl->LandZ(At2.X, At2.Y) + 200.f; P->TeleportTo(At2, Dir.Rotation(), false, true); }
			return;
		}
		Once(1.5f, TEXT("v21_rock_aim"));
		if (Hit(2.f) && O && Target.IsValid() && TargetI >= 0) O->Damage(Target.Get(), TargetI, 1e6f, P, false, Focus + FVector(0, 0, 50.f), FVector::UpVector);
		Once(2.3f, TEXT("v21_rock_break")); Once(5.f, TEXT("v21_rock_chunks"));
	}
	else if (I == 2)   // loot: a drop falls, lands and settles
	{
		if (At < 0.f)
		{
			FVector L(900.f, 600.f, 0.f); FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaShotLoot), false, P);
			L.Z = W->LineTraceSingleByObjectType(H, FVector(L.X, L.Y, 20000.f), FVector(L.X, L.Y, -5000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? H.ImpactPoint.Z : Pl->LandZ(L.X, L.Y);
			P->TeleportTo(L + FVector(-700.f, 0.f, 200.f), FRotator::ZeroRotator, false, true);
			Focus = L;
			AXeniaLootDrop::DropFor(W, L + FVector(0, 0, 450.f), 1, 0, 1.f, TEXT("shots"));
			AXeniaLootDrop::DropFor(W, L + FVector(60, 80, 650.f), 2, 0, 1.f, TEXT("shots"));
			return;
		}
		Once(0.4f, TEXT("v21_loot_falling")); Once(4.f, TEXT("v21_loot_settled"));
	}
}
