#include "XeniaVehicleTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaPlanet.h"
#include "XeniaBuggy.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "XeniaFeel.h"
#include "XeniaCave.h"
#include "XeniaVoxels.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInterface.h"
#include "UnrealClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest14, Log, All);

AXeniaVehicleTest::AXeniaVehicleTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaVehicleTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaVehicleTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaVehicleTest>()) XENIA_TLOG(LogXeniaTest14, Log, TEXT("XeniaVehicleTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaVehicleTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest14, Log, TEXT("XeniaVehicleTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaVehicleTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (Seq.Tick(Dt)) return;   // v0.21: a driving sequence is running in real time
	if (FMath::FloorToInt(T / 3.f) != FMath::FloorToInt((T - Dt) / 3.f)) Xenia::TestFileLog(FString::Printf(TEXT("XeniaVehicleTest tick T=%.0f step=%d pawn=%d"), T, Step, GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->GetPawn() ? 1 : 0));
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 200.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest14, Log, TEXT("XeniaVehicleTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;

	// ---- as a network client: get in, drive with the real tick path, get out; the server's copy must agree
	if (Step == 0 && GetNetMode() == NM_Client) { Step = 100; return; }
	if (Step == 100)
	{
		AXeniaBuggy* B = nullptr;
		// the landing buggy on the south side (its run north-east is open ground; the north one's path is busy with Rattlers)
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->Craft == 0 && (!B || FVector2D(It->GetActorLocation()).Size() < FVector2D(B->GetActorLocation()).Size())) B = *It;
		Check(TEXT("net_buggies_replicated"), B != nullptr, TEXT(""));
		if (!B) { Step = 1000; return; }
		NetB = B;
		P->ServerBuggyUse(B);   // the server checks range: it accepts only if we stand next to it, so walk up first
		Step = 101; Wait = 1.5f; return;
	}
	if (Step == 101)
	{
		AXeniaBuggy* B = NetB.Get();
		if (!B) { Step = 1000; return; }
		if (P->Vehicle != B)
		{
			// too far away: the server said no (that's a check too). Ask the server to move us next to it
			Check(TEXT("net_far_enter_refused"), P->Vehicle == nullptr, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), B->GetActorLocation())));
			P->ServerTestTeleport(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80));
			Step = 102; Wait = 1.5f; return;
		}
		Step = 103; return;
	}
	if (Step == 102) { if (AXeniaBuggy* B = NetB.Get()) P->ServerBuggyUse(B); Step = 103; Wait = 1.5f; return; }
	if (Step == 103)
	{
		AXeniaBuggy* B = NetB.Get();
		Check(TEXT("net_enter"), B && P->Vehicle == B && B->Driver == P && P->GetAttachParentActor() == B, FString::Printf(TEXT("vehicle=%d attached=%d"), B && P->Vehicle == B, B && P->GetAttachParentActor() == B));
		if (!B || P->Vehicle != B) { Step = 1000; return; }
		NetStart = B->GetActorLocation();
		AXeniaBuggy::TestThrottle = 1.f;
		Step = 104; Wait = 3.f; return;
	}
	if (Step == 104)
	{
		AXeniaBuggy* B = NetB.Get();
		AXeniaBuggy::TestThrottle = 0.f;
		if (!B) { Step = 1000; return; }
		const float Moved = FVector::Dist2D(NetStart, B->GetActorLocation());
		Check(TEXT("net_drives"), Moved > 1500.f, FString::Printf(TEXT("moved_m=%.1f kmh=%.0f"), Moved / 100.f, B->SpeedKmh()));
		Check(TEXT("net_driver_rides_along"), FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 300.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), B->GetActorLocation())));
		Step = 105; Wait = 2.5f; return;   // let it roll to a stop
	}
	if (Step == 105)
	{
		AXeniaBuggy* B = NetB.Get();
		if (!B) { Step = 1000; return; }
		NetStart = B->GetActorLocation();
		P->ServerBuggyUse(nullptr);
		Step = 106; Wait = 2.f; return;
	}
	if (Step == 106)
	{
		AXeniaBuggy* B = NetB.Get();
		if (!B) { Step = 1000; return; }
		// now the server's copy is what we see: it must be where we parked it
		const float Drift = FVector::Dist2D(NetStart, B->GetActorLocation());
		Check(TEXT("net_server_agrees"), Drift < 400.f, FString::Printf(TEXT("drift=%.0f"), Drift));
		Check(TEXT("net_exit"), !P->Vehicle && P->GetAttachParentActor() == nullptr && P->GetCharacterMovement()->IsComponentTickEnabled(), FString::Printf(TEXT("vehicle=%d attached=%d"), P->Vehicle != nullptr, P->GetAttachParentActor() != nullptr));
		Check(TEXT("net_exit_near_buggy"), FVector::Dist2D(P->GetActorLocation(), B->GetActorLocation()) < 600.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist2D(P->GetActorLocation(), B->GetActorLocation())));
		Step = 1000; return;
	}

	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.14")) >= 0, Xenia::Version);
		const FLinearColor Sp = XeniaWorld::BiomeInfo(EXeniaBiome::SaltFlats).Palette;
		const float Wh = FMath::Clamp(((Sp.R + Sp.G + Sp.B) * 0.5f - 1.1f) * 3.f, 0.f, 1.f);
		Check(TEXT("salt_flats_white"), Wh >= 0.99f, FString::Printf(TEXT("palette=%s white=%.2f"), *Sp.ToString(), Wh));
		float Other = 0.f;
		for (int32 s = 0; s < XeniaWorld::NumBiomes; ++s) if (s != (int32)EXeniaBiome::SaltFlats && s != (int32)EXeniaBiome::FrozenPeaks && s != (int32)EXeniaBiome::Coast)   // snowfields and the white-sand coast are white too
		{
			const FLinearColor C = XeniaWorld::BiomeInfoByIndex(s).Palette;
			Other = FMath::Max(Other, FMath::Clamp(((C.R + C.G + C.B) * 0.5f - 1.1f) * 3.f, 0.f, 1.f));
		}
		Check(TEXT("only_salt_is_white"), Other < 0.05f, FString::Printf(TEXT("max_other=%.2f"), Other));
		// vehicles out in the world (Step 2 places them by world rules; until then this fails)
		int32 N = 0, NFar = 0;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) { ++N; if (FVector2D(It->GetActorLocation()).Size() > 50000.f) ++NFar; }
		Check(TEXT("buggies_parked"), N >= 12 && NFar >= 8, FString::Printf(TEXT("buggies=%d far=%d"), N, NFar));
		// ---- the v0.14 look: flat bold colours + thick black ink, teal sea, warm desert, comic clouds
		UMaterialInterface* Ink = XeniaFeel::LookMat(TEXT("M_XInk"));
		bool bInkOn = false;
		for (TActorIterator<APostProcessVolume> It(W); It; ++It) for (const FWeightedBlendable& B : It->Settings.WeightedBlendables.Array) if (B.Object == Ink && B.Weight > 0.f) bInkOn = true;
		Check(TEXT("no_ink_outline"), !bInkOn, GetNameSafe(Ink));   // v0.23: the natural look has no black ink lines
		auto SatOf = [](const FLinearColor& C) { const float Mx = FMath::Max3(C.R, C.G, C.B), Mn = FMath::Min3(C.R, C.G, C.B); return Mx > 1e-4f ? (Mx - Mn) / Mx : 0.f; };
		FLinearColor Deep = FLinearColor::Black;
		if (UMaterialInterface* Wm = XeniaFeel::LookMat(TEXT("M_XWater"))) Wm->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Deep")), Deep);
		Check(TEXT("sea_bright_teal"), Deep.G > 0.3f && Deep.B > 0.35f && Deep.R < 0.15f, Deep.ToString());
		FLinearColor Tint = FLinearColor::Black;
		if (UMaterialInterface* Tm = XeniaFeel::LookMat(TEXT("M_XTerrain"))) Tm->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
		Check(TEXT("desert_warm_saturated"), Tint.R > Tint.G * 1.6f && SatOf(Tint) > 0.6f, Tint.ToString());
		const FLinearColor Rust = XeniaWorld::BiomeInfo(EXeniaBiome::RustBadlands).Palette, Glass = XeniaWorld::BiomeInfo(EXeniaBiome::CrystalForest).Palette;
		Check(TEXT("regions_bold"), SatOf(Rust) > 0.7f && Glass.B > Glass.R * 1.8f, FString::Printf(TEXT("rust=%s glass=%s"), *Rust.ToString(), *Glass.ToString()));
		Check(TEXT("camera_not_muted"), P->Cam->PostProcessSettings.ColorSaturation.X >= 1.f, FString::Printf(TEXT("sat=%.2f"), P->Cam->PostProcessSettings.ColorSaturation.X));
		int32 Puffs = 0;
		for (TActorIterator<AActor> It(W); It; ++It) if (It->Tags.Contains(TEXT("XeniaClouds"))) { TArray<UStaticMeshComponent*> C; It->GetComponents(C); Puffs += C.Num(); }
		Check(TEXT("no_puff_clouds"), Puffs == 0, FString::Printf(TEXT("puffs=%d"), Puffs));   // v0.23: the sphere-puff clouds are gone
		if (TActorIterator<ADirectionalLight> It(W); It) if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			Check(TEXT("sun_warm"), Sun->GetLightColor().R > Sun->GetLightColor().B * 1.15f, Sun->GetLightColor().ToString());
		PC->GetWorldMapTexture();
		Home = P->GetActorLocation();
		Step = 1; return;
	}
	if (Step == 1)
	{
		UTexture2D* Tx = PC->GetWorldMapTexture();
		if (!Tx && T < 40.f) return;
		Check(TEXT("world_map_built"), Tx && Tx->GetSizeX() == 256, FString::Printf(TEXT("tex=%s"), Tx ? *FString::Printf(TEXT("%dx%d"), Tx->GetSizeX(), Tx->GetSizeY()) : TEXT("none")));
		const FVector2D Uc = Xenia::WorldMapUV(FVector::ZeroVector), Ue = Xenia::WorldMapUV(FVector(0, XeniaWorld::WorldHalf, 0)), Un = Xenia::WorldMapUV(FVector(XeniaWorld::WorldHalf, 0, 0));
		Check(TEXT("world_map_covers_world"), Uc.Equals(FVector2D(0.5f, 0.5f), 0.001f) && FMath::IsNearlyEqual(Ue.X, 1.f, 0.001f) && FMath::IsNearlyEqual(Un.Y, 0.f, 0.001f), FString::Printf(TEXT("centre=%s east=%s north=%s"), *Uc.ToString(), *Ue.ToString(), *Un.ToString()));
		Step = 2; return;
	}
	if (Step == 2)
	{
		// the nearest buggy to the landing: get in
		AXeniaBuggy* B = nullptr;
		// the landing buggy on the south side (its run north-east is open ground; the north one's path is busy with Rattlers)
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->Craft == 0 && (!B || FVector2D(It->GetActorLocation()).Size() < FVector2D(B->GetActorLocation()).Size())) B = *It;
		if (!B) { Check(TEXT("buggy_found"), false, TEXT("")); Step = 1000; return; }
		P->TeleportTo(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 60), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		Check(TEXT("enter"), P->Vehicle == B && B->Driver == P && P->GetAttachParentActor() == B && !P->GetCharacterMovement()->IsComponentTickEnabled(), FString::Printf(TEXT("vehicle=%d driver=%d attached=%d"), P->Vehicle == B, B->Driver == P, P->GetAttachParentActor() == B));
		// drive on flat land well away from the landing basin (the Salt Flats are the flattest)
		FVector2D SaltXY = FVector2D::ZeroVector; float SaltD = 1e9f;
		for (float X = -480000.f; X <= 480000.f; X += 10000.f) for (float Y = -480000.f; Y <= 480000.f; Y += 10000.f)
			if (XeniaWorld::BiomeAt(X, Y) == EXeniaBiome::SaltFlats && FVector2D(X, Y).Size() < SaltD) { SaltD = FVector2D(X, Y).Size(); SaltXY = FVector2D(X, Y); }
		const FVector Flat = Pl->DryLandNear(SaltXY, 100.f);
		// v0.21: the buggy is a Chaos body, so each leg runs in real time
		struct FV14 { FVector A0, Before; float Y0 = 0.f; };
		TSharedRef<FV14> S = MakeShared<FV14>();
		Seq.Reset();
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(Flat, 6000.f);   // its ground exists before it lands there
		Seq.Add([B, Flat]() { B->SetActorLocationAndRotation(Flat + FVector(0, 0, 150), FRotator(0, 0, 0)); B->StopDead(); B->TestDrive(0.f, 0.f, true, 1.5f); return 1.5f; });   // drop and settle on its springs
		Seq.Add([B, S]() { S->A0 = B->GetActorLocation(); B->TestDrive(1.f, 0.f, false, 3.f); return 3.f; });
		Seq.Add([this, B, P, W, S]()
		{
			const FVector A1 = B->GetActorLocation();
			float GroundGap = -9999.f;
			FHitResult GH; FCollisionQueryParams GQ(TEXT("V14Ground"), false, B); GQ.AddIgnoredActor(P);
			if (W->LineTraceSingleByChannel(GH, A1 + FVector(0, 0, 500), A1 - FVector(0, 0, 3000), ECC_WorldStatic, GQ)) GroundGap = A1.Z - GH.ImpactPoint.Z;
			const float Moved = FVector::Dist2D(S->A0, A1);
			Check(TEXT("drives_forward"), Moved > 2500.f && B->SpeedKmh() > 50.f, FString::Printf(TEXT("moved_m=%.1f kmh=%.0f"), Moved / 100.f, B->SpeedKmh()));
			Check(TEXT("follows_ground"), GroundGap > 0.f && GroundGap < 250.f, FString::Printf(TEXT("gap=%.0f"), GroundGap));
			Check(TEXT("driver_rides_along"), FVector::Dist(P->GetActorLocation(), A1) < 300.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), A1)));
			Check(TEXT("chaos_body"), B->IsSimulating(), FString::Printf(TEXT("simulating=%d"), B->IsSimulating() ? 1 : 0));
			S->Y0 = B->GetActorRotation().Yaw;
			B->TestDrive(1.f, 1.f, false, 2.f); return 2.f;
		});
		Seq.Add([this, B, S]()
		{
			Check(TEXT("steers"), FMath::Abs(FMath::FindDeltaAngleDegrees(S->Y0, B->GetActorRotation().Yaw)) > 45.f, FString::Printf(TEXT("yaw %.0f -> %.0f"), S->Y0, B->GetActorRotation().Yaw));
			B->TestDrive(0.f, 0.f, true, 2.5f); return 2.5f;
		});
		Seq.Add([this, B, Pl]()
		{
			Check(TEXT("brakes"), B->SpeedKmh() < 5.f, FString::Printf(TEXT("kmh=%.1f"), B->SpeedKmh()));
			// a client claiming it teleported 10 km is clamped to what the buggy could do
			const FVector Before = B->GetActorLocation();
			B->ServerSync_Implementation(Before + FVector(1000000.f, 0, 0), 0.f, 0.f, 0.f, FVector::ZeroVector);
			const float Jump = FVector::Dist2D(Before, B->GetActorLocation());
			Check(TEXT("server_rejects_teleport"), Jump < 10000.f, FString::Printf(TEXT("moved=%.0f"), Jump));
			// out to sea: it floats (on its own buoyancy) and is slow
			// real open water: where the rules moored a Sea Dart (deep, open sea), with its seabed streamed in
			FVector Sea(0, -150000, 0);
			for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It) if (It->IsDart()) { Sea = It->GetActorLocation() + FVector(1500.f, 0.f, 0.f); break; }
			if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld())) VF->EnsureLoadedAround(Sea, 4000.f);
			AXeniaBuggy::WaterSpotNear(GetWorld(), FVector2D(Sea), 400.f, 4000.f, Sea);
			B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 200.f), FRotator::ZeroRotator);
			B->StopDead();
			B->TestDrive(1.f, 0.f, false, 5.f); return 5.f;
		});
		Seq.Add([this, B, Pl, Flat]()
		{
			const FVector S1 = B->GetActorLocation();
			const float Above = S1.Z - Pl->SeaZ(S1.X, S1.Y);
			Check(TEXT("floats_on_sea"), B->IsFloating() && Above > -20.f && Above < 120.f, FString::Printf(TEXT("floating=%d above_sea=%.0f"), B->IsFloating() ? 1 : 0, Above));
			Check(TEXT("slow_on_water"), B->SpeedKmh() <= AXeniaBuggy::WaterSpeed * 0.036f * 1.05f && B->SpeedKmh() > 10.f, FString::Printf(TEXT("kmh=%.0f"), B->SpeedKmh()));
			// back on land and get out
			B->SetActorLocationAndRotation(Flat + FVector(0, 0, 150), FRotator::ZeroRotator);
			B->StopDead();
			B->TestDrive(0.f, 0.f, true, 1.5f); return 1.5f;
		});
		Seq.Add([this, B, P]()
		{
			P->ServerBuggyUse_Implementation(nullptr);
			Check(TEXT("exit"), !P->Vehicle && !B->Driver && P->GetAttachParentActor() == nullptr && P->GetCharacterMovement()->IsComponentTickEnabled() && FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 600.f,
				FString::Printf(TEXT("vehicle=%d attached=%d dist=%.0f"), P->Vehicle != nullptr, P->GetAttachParentActor() != nullptr, FVector::Dist(P->GetActorLocation(), B->GetActorLocation())));
			return 0.f;
		});
		Step = 3; Wait = 1.5f; return;
	}
	if (Step == 3)
	{
		Check(TEXT("exit_walks_again"), P->GetCharacterMovement()->MovementMode == MOVE_Walking || P->GetCharacterMovement()->MovementMode == MOVE_Falling, FString::Printf(TEXT("mode=%d"), (int32)P->GetCharacterMovement()->MovementMode.GetValue()));
		P->TeleportTo(Home, FRotator::ZeroRotator, false, true);
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 1000; return; }
		XeniaCaves::ForceDark = 0.f;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		Step = 10; Shot = 0; Wait = 1.f; return;
	}
	// ---- screenshots (-XeniaShots with -RenderOffscreen): fixed views for a visual check of the look
	struct FView { FVector From, To; const TCHAR* Name; };
	auto G = [&](float X, float Y, float Up) { return FVector(X, Y, Pl->LandZ(X, Y) + Up); };
	const FView Views[] = {
		{ G(3300, 1800, 260), G(2300, 1000, 60), TEXT("v14_buggy") },
		{ FVector(0, 2500, 900), FVector(0, -9000, 0), TEXT("v14_landing_to_sea") },
		{ FVector(-500, -500, 700), FVector(6000, 6000, 400), TEXT("v14_mesas") },
		{ FVector(0, 14000, 6500), G(-200000, 220000, 40000), TEXT("v14_rim_sky") },
		{ G(150000, 90000, 2500), G(210000, 140000, 0), TEXT("v14_rust_badlands") },
		{ G(270000, -60000, 1200), G(320000, -110000, 0), TEXT("v14_salt_flats") },
		{ G(250000, 0, 3000), G(250000, -250000, 0), TEXT("v14_east_coast") },
		{ G(-230000, -20000, 1500), G(-280000, -60000, 0), TEXT("v14_shale_fen") },
		{ FVector(900, 900, 650), FVector(2100, 2100, 100), TEXT("v14_base") },
	};
	const int32 NV = UE_ARRAY_COUNT(Views);
	if (Step == 10)
	{
		if (Shot >= NV || !Cam) { Step = 1000; return; }
		const FView& Vw = Views[Shot];
		Cam->SetActorLocationAndRotation(Vw.From, (Vw.To - Vw.From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(80.f);
		Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
		Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
		PC->SetViewTarget(Cam);
		Step = 11; Wait = 1.5f; return;
	}
	if (Step == 11)
	{
		FScreenshotRequest::RequestScreenshot(FString(Views[Shot].Name) + TEXT(".png"), false, false);
		XENIA_TLOG(LogXeniaTest14, Log, TEXT("XeniaVehicleTest SHOT %s"), Views[Shot].Name);
		++Shot; Step = 10; Wait = 0.6f; return;
	}
}
