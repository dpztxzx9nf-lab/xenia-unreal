#include "XeniaWaterTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlanet.h"
#include "XeniaVoxels.h"
#include "XeniaCave.h"
#include "XeniaTypes.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaWaterTest, Log, All);

AXeniaWaterTest::AXeniaWaterTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaWaterTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaWaterTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaWaterTest>()) XENIA_TLOG(LogXeniaWaterTest, Log, TEXT("XeniaWaterTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaWaterTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaWaterTest, Log, TEXT("XeniaWaterTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaWaterTest::Tick(float Dt)
{
	Super::Tick(Dt);
	Wait -= Dt;
	const float T = GetGameTimeSinceCreation();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld());
	if (T > 90.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || !Planet || T < 7.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XeniaCaves::ForceDark = -1.f;
		XENIA_TLOG(LogXeniaWaterTest, Log, TEXT("XeniaWaterTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;

	if (Step == 0)
	{
		XeniaCaves::ForceDark = 0.f;
		const FVector Dry0 = Planet->DryLandNear(FVector2D::ZeroVector, 80.f);
		Check(TEXT("dry_land_dry"), !Planet->ColumnHasWater(Dry0.X, Dry0.Y) && Planet->WaterDepthAt(Dry0 + FVector(0, 0, 80)) < 1.f,
			FString::Printf(TEXT("ground=%.1f"), Dry0.Z));
		FVector2D DeepXY = FVector2D::ZeroVector; float DeepMax = 0.f;
		for (float y = -200000.f; y <= 200000.f; y += 8000.f)
			for (float x = -200000.f; x <= 200000.f; x += 8000.f)
			{
				const float Dp = Planet->SeaZ(x, y) - Planet->GroundZ(x, y);
				if (Dp > DeepMax) { DeepMax = Dp; DeepXY = FVector2D(x, y); }
			}
		Check(TEXT("ocean_is_wet"), Planet->ColumnHasWater(DeepXY.X, DeepXY.Y),
			FString::Printf(TEXT("ground=%.1f sea=%.1f"), Planet->GroundZ(DeepXY.X, DeepXY.Y), Planet->SeaZ(DeepXY.X, DeepXY.Y)));
		const float RuinFloor = Planet->GroundZ(DeepXY.X, DeepXY.Y);
		const float RuinDepth = Planet->WaterDepthAt(FVector(DeepXY.X, DeepXY.Y, RuinFloor + 20.f));
		Check(TEXT("ocean_has_depth"), RuinDepth > 150.f, FString::Printf(TEXT("depth=%.0f floor=%.0f sea=%.0f"), RuinDepth, RuinFloor, Planet->SeaZ(DeepXY.X, DeepXY.Y)));
		int32 WaterVerts = 0;
		if (Planet->WaterMesh) WaterVerts = Planet->WaterMesh->GetNumSections() > 0 ? Planet->WaterMesh->GetProcMeshSection(0)->ProcVertexBuffer.Num() : 0;
		Check(TEXT("water_mesh_built"), WaterVerts > 80, FString::Printf(TEXT("verts=%d sections=%d"), WaterVerts, Planet->WaterMesh ? Planet->WaterMesh->GetNumSections() : -1));
		// the coast nearest the landing: the first wet column out from the origin, then a fine walk along that shore
		FVector2D Coast = DeepXY; float CoastD = 1e9f;
		for (float y = -200000.f; y <= 200000.f; y += 2000.f)
			for (float x = -200000.f; x <= 200000.f; x += 2000.f)
				if (FVector2D(x, y).Size() < CoastD && Planet->ColumnHasWater(x, y)) { CoastD = FVector2D(x, y).Size(); Coast = FVector2D(x, y); }
		float BestGap = 1e9f; int32 WetN = 0; FVector2D Shore = Coast;
		for (float Yp = Coast.Y - 4000.f; Yp <= Coast.Y + 4000.f; Yp += 80.f)
			for (float Xp = Coast.X - 4000.f; Xp <= Coast.X + 4000.f; Xp += 80.f)
			{
				if (!Planet->ColumnHasWater(Xp, Yp)) continue;
				++WetN;
				const float Gap = FMath::Abs(Planet->SeaZ(Xp, Yp) - Planet->GroundZ(Xp, Yp));
				if (Gap < BestGap) { BestGap = Gap; Shore = FVector2D(Xp, Yp); }
			}
		Check(TEXT("shore_exists"), WetN > 0, FString::Printf(TEXT("wet=%d best_gap=%.1f at=%s"), WetN, BestGap, *Shore.ToString()));
		Check(TEXT("shore_meets_ground"), BestGap < 250.f, FString::Printf(TEXT("gap=%.1f cm at=%s"), BestGap, *Shore.ToString()));
		if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
			Check(TEXT("voxels_ready"), V->IsReady(), TEXT(""));
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 1000; return; }
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		Step = 10; Shot = 0; Wait = 0.4f; return;
	}

	struct FView { FVector From, To; const TCHAR* Name; };
	FVector2D Ruin = FVector2D::ZeroVector;
	for (float y = -200000.f; y <= 200000.f; y += 10000.f)
		for (float x = -200000.f; x <= 200000.f; x += 10000.f)
			if (Planet->SeaZ(x, y) - Planet->GroundZ(x, y) > 200.f) { Ruin = FVector2D(x, y); break; }
	const float SeaR = Planet->SeaZ(Ruin.X, Ruin.Y);
	const float FloorR = Planet->GroundZ(Ruin.X, Ruin.Y);
	const float ShoreY = Ruin.Y + 4000.f;
	const float ShoreX = Ruin.X;
	const float ShoreZ = Planet->GroundZ(ShoreX, ShoreY) + 90.f;
	const float WetY = Ruin.Y + 500.f;
	const float WadeX = Ruin.X + 500.f;
	const float WadeY = Ruin.Y + 1500.f;
	const float WadeSea = Planet->SeaZ(WadeX, WadeY);
	const float UnderZ = FMath::Lerp(FloorR, SeaR, 0.45f);
	const FView Views[] = {
		{ FVector(ShoreX, ShoreY, ShoreZ), FVector(Ruin.X, WetY, SeaR), TEXT("v024_water_shore") },
		{ FVector(WadeX, WadeY, WadeSea + 40.f), FVector(Ruin.X, Ruin.Y, SeaR - 40.f), TEXT("v024_water_wading") },
		{ FVector(Ruin.X, Ruin.Y + 400.f, UnderZ), FVector(Ruin.X, Ruin.Y - 200.f, FloorR + 40.f), TEXT("v024_water_under") },
		{ FVector(Ruin.X + 200.f, Ruin.Y + 200.f, UnderZ - 40.f), FVector(Ruin.X, Ruin.Y, SeaR + 80.f), TEXT("v024_water_under_up") },
	};
	const int32 NV = UE_ARRAY_COUNT(Views);
	if (Step == 10)
	{
		if (Shot >= NV || !Cam.IsValid()) { Step = 1000; return; }
		const FView& Vw = Views[Shot];
		Cam->SetActorLocationAndRotation(Vw.From, (Vw.To - Vw.From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(75.f);
		if (P && P->Cam)
		{
			Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
			Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
		}
		PC->SetViewTarget(Cam.Get());
		XENIA_TLOG(LogXeniaWaterTest, Log, TEXT("XeniaWaterTest VIEW %s from=%s"), Vw.Name, *Vw.From.ToCompactString());
		Step = 11; Wait = 1.6f; return;
	}
	if (Step == 11)
	{
		FScreenshotRequest::RequestScreenshot(FString(Views[Shot].Name) + TEXT(".png"), false, false);
		XENIA_TLOG(LogXeniaWaterTest, Log, TEXT("XeniaWaterTest SHOT %s"), Views[Shot].Name);
		++Shot; Step = 10; Wait = 0.7f; return;
	}
}
