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
		const FVector2D Ruin = AXeniaPlanet::RuinXY();
		const float Sea0 = Planet->SeaZ(0.f, 0.f);
		const float G0 = Planet->GroundZ(0.f, 0.f);
		Check(TEXT("landing_dry"), !Planet->ColumnHasWater(0.f, 0.f) && Planet->WaterDepthAt(FVector(0, 0, 80)) < 1.f,
			FString::Printf(TEXT("ground=%.1f sea=%.1f wet=%d depth=%.1f"), G0, Sea0, Planet->ColumnHasWater(0.f, 0.f) ? 1 : 0, Planet->WaterDepthAt(FVector(0, 0, 80))));
		Check(TEXT("ruin_is_wet"), Planet->ColumnHasWater(Ruin.X, Ruin.Y),
			FString::Printf(TEXT("ground=%.1f sea=%.1f"), Planet->GroundZ(Ruin.X, Ruin.Y), Planet->SeaZ(Ruin.X, Ruin.Y)));
		const float RuinFloor = Planet->GroundZ(Ruin.X, Ruin.Y);
		const float RuinDepth = Planet->WaterDepthAt(FVector(Ruin.X, Ruin.Y, RuinFloor + 20.f));
		Check(TEXT("ruin_has_depth"), RuinDepth > 150.f, FString::Printf(TEXT("depth=%.0f floor=%.0f sea=%.0f"), RuinDepth, RuinFloor, Planet->SeaZ(Ruin.X, Ruin.Y)));
		int32 WaterVerts = 0;
		if (Planet->WaterMesh) WaterVerts = Planet->WaterMesh->GetNumSections() > 0 ? Planet->WaterMesh->GetProcMeshSection(0)->ProcVertexBuffer.Num() : 0;
		Check(TEXT("water_mesh_built"), WaterVerts > 80, FString::Printf(TEXT("verts=%d sections=%d"), WaterVerts, Planet->WaterMesh ? Planet->WaterMesh->GetNumSections() : -1));
		// walk the beach south of the landing: the first wet column should meet the sea almost flush (no 40 cm floating sheet)
		float BestGap = 1e9f; int32 WetN = 0; FVector2D Shore(0, AXeniaPlanet::CoastY);
		for (float Yp = AXeniaPlanet::CoastY + AXeniaPlanet::BeachWidth + 600.f; Yp >= AXeniaPlanet::CoastY - 4000.f; Yp -= 80.f)
			for (float Xp = -4000.f; Xp <= 4000.f; Xp += 200.f)
			{
				if (!Planet->ColumnHasWater(Xp, Yp)) continue;
				++WetN;
				const float Gap = FMath::Abs(Planet->SeaZ(Xp, Yp) - Planet->GroundZ(Xp, Yp));
				if (Gap < BestGap) { BestGap = Gap; Shore = FVector2D(Xp, Yp); }
			}
		Check(TEXT("shore_exists"), WetN > 0, FString::Printf(TEXT("wet=%d best_gap=%.1f at=%s"), WetN, BestGap, *Shore.ToString()));
		// a flush shore: some wet column is only a step below the sea, not a painted sheet hovering far above the sand
		Check(TEXT("shore_meets_ground"), BestGap < 250.f, FString::Printf(TEXT("gap=%.1f cm at=%s"), BestGap, *Shore.ToString()));
		if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
			Check(TEXT("voxels_ready"), V->IsReady(), TEXT(""));
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 1000; return; }
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		Step = 10; Shot = 0; Wait = 0.4f; return;
	}

	struct FView { FVector From, To; const TCHAR* Name; };
	const FVector2D Ruin = AXeniaPlanet::RuinXY();
	const float Coast = AXeniaPlanet::CoastY;
	const float Beach = AXeniaPlanet::BeachWidth;
	const float SeaR = Planet->SeaZ(Ruin.X, Ruin.Y);
	const float FloorR = Planet->GroundZ(Ruin.X, Ruin.Y);
	// shore: standing on the sand just north of the water, looking out at the lagoon at eye height (Brock's view)
	const float ShoreY = Coast + Beach + 200.f;
	const float ShoreX = Ruin.X * 0.35f;
	const float ShoreZ = Planet->GroundZ(ShoreX, ShoreY) + 90.f;
	const float WetY = Coast - 800.f;
	const float WadeX = Ruin.X * 0.2f;
	const float WadeY = Coast + 200.f;
	const float WadeSea = Planet->SeaZ(WadeX, WadeY);
	const float UnderZ = FMath::Lerp(FloorR, SeaR, 0.45f);
	const FView Views[] = {
		{ FVector(ShoreX, ShoreY, ShoreZ), FVector(Ruin.X, WetY, SeaR), TEXT("v024_water_shore") },
		{ FVector(WadeX, WadeY, WadeSea + 40.f), FVector(Ruin.X, Coast - 1500.f, SeaR - 40.f), TEXT("v024_water_wading") },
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
