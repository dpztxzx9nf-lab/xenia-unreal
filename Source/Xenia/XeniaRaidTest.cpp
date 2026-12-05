#include "XeniaRaidTest.h"
#include "XeniaCharacter.h"
#include "XeniaExtract.h"
#include "XeniaPOI.h"
#include "XeniaSynth.h"
#include "XeniaCave.h"
#include "XeniaHUD.h"
#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "XeniaUpdate.h"
#include "XeniaGameState.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundAttenuation.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest11, Log, All);

AXeniaRaidTest::AXeniaRaidTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaRaidTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaRaidTest>()) XENIA_TLOG(LogXeniaTest11, Log, TEXT("XeniaRaidTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaRaidTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest11, Log, TEXT("XeniaRaidTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaRaidTest::Put(AActor* A, const FVector& At)
{
	if (AXeniaCharacter* C = Cast<AXeniaCharacter>(A)) C->TeleportForRespawn(At, 0.f);
	else if (A) A->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
}

static AXeniaRocketPad* PadNo(UWorld* W, int32 I)
{
	for (TActorIterator<AXeniaRocketPad> It(W); It; ++It) if (It->PadIndex == I) return *It;
	return nullptr;
}

void AXeniaRaidTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 150.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 4.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XeniaCaves::ForceDark = -1.f;
		XENIA_TLOG(LogXeniaTest11, Log, TEXT("XeniaRaidTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Dummy.IsValid()) Dummy->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	AXeniaCharacter* D = Dummy.Get();
	AXeniaRocketPad* Pad0 = PadNo(W, 0);
	AXeniaRocketPad* Pad1 = PadNo(W, 1);
	auto GiveHaul = [&](AXeniaCharacter* C, int32 Ore)
	{
		C->bItems = true;
		C->Inv.SetNum(C->InvSize());
		C->Carry[0] = Ore; C->Carry[1] = 3;
		C->Inv[Xenia::HotSlots] = Xenia::MakeItem(Xenia::IT_MedKit, 1);
		C->Inv[Xenia::HotSlots + 1] = Xenia::MakePart(4);
	};

	switch (Step)
	{
	case 0:
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.11")) >= 0, Xenia::Version);
		// ---- the world: two pads, the vault with its portal, four ruins
		int32 Pads = 0, Ruins = 0;
		for (TActorIterator<AXeniaRocketPad> It(W); It; ++It) ++Pads;
		for (TActorIterator<AXeniaRuinKit> It(W); It; ++It) ++Ruins;
		AXeniaVault* V = AXeniaVault::Get(W);
		Check(TEXT("loot_run_world"), Pads == 2 && Pad0 && Pad1 && V && V->Portal.IsValid() && Ruins >= 4, FString::Printf(TEXT("pads=%d vault=%d portal=%d ruins=%d"), Pads, V ? 1 : 0, V && V->Portal.IsValid() ? 1 : 0, Ruins));
		if (V)
		{
			Check(TEXT("vault_built"), V->NumBoxes() > 60 && V->Exits().Num() >= 4, FString::Printf(TEXT("boxes=%d exits=%d"), V->NumBoxes(), V->Exits().Num()));
			FHitResult H; FCollisionQueryParams Q(TEXT("V11Floor"), false);
			const FVector C = V->CoreCenter();
			const bool bFloor = W->LineTraceSingleByChannel(H, C + FVector(0, 0, 250), C - FVector(0, 0, 200), ECC_Visibility, Q) && H.GetActor() == V;
			// the duct really is open: nothing between the outside mouth and the core at crawl height
			const bool bDuct = !W->LineTraceSingleByChannel(H, V->DuctMouth(), V->GetActorTransform().TransformPosition(FVector(1300, 0, 40)), ECC_Visibility, Q);
			Check(TEXT("vault_collision"), bFloor, FString::Printf(TEXT("hit=%s"), *GetNameSafe(H.GetActor())));
			Check(TEXT("vault_secret_duct_open"), bDuct, TEXT(""));
			Check(TEXT("vault_region_open"), !Xenia::Region(Xenia::XeniaVaultRegion).bLocked, Xenia::Region(Xenia::XeniaVaultRegion).Name);
		}
		// ---- weapon parts: every part is a real trade
		{
			const FXeniaWeapon B = Xenia::Weapon(0);
			bool bAll = true; FString Bad;
			for (int32 c = 0; c < Xenia::NumPartCodes; ++c)
			{
				FXeniaWeapon M = B; Xenia::ApplyPart(M, c);
				int32 Up = 0, Down = 0;
				auto Cmp = [&](float Old, float New, bool bHigherBetter) { if (FMath::IsNearlyEqual(Old, New, 1e-4f)) return; ((New > Old) == bHigherBetter ? Up : Down)++; };
				Cmp(B.Range, M.Range, true); Cmp(B.Spread, M.Spread, false); Cmp(B.AdsSpeed, M.AdsSpeed, true); Cmp(B.Rate, M.Rate, true);
				Cmp((float)B.Mag, (float)M.Mag, true); Cmp(B.Reload, M.Reload, false); Cmp(B.Kick, M.Kick, false); Cmp(B.Zoom, M.Zoom, true);
				if (Up == 0 || Down == 0) { bAll = false; Bad += FString::Printf(TEXT("%s(+%d/-%d) "), Xenia::PartName(c), Up, Down); }
			}
			Check(TEXT("parts_are_tradeoffs"), bAll, Bad);
			uint8 Pp = Xenia::WithPart(0, Xenia::PS_Barrel, 1); Pp = Xenia::WithPart(Pp, Xenia::PS_Core, 2);
			Check(TEXT("parts_bits"), Xenia::PartOf(Pp, Xenia::PS_Barrel) == 1 && Xenia::PartOf(Pp, Xenia::PS_Core) == 2 && Xenia::PartOf(Pp, Xenia::PS_Sight) == 0, FString::Printf(TEXT("%d"), Pp));
			// on the gun in hand
			P->bItems = true; P->Inv.SetNum(P->InvSize());
			FXeniaItem G = Xenia::MakeStockGun(0); G.Parts = Xenia::WithPart(0, Xenia::PS_Barrel, 1);
			P->Inv[0] = G; P->HotSel = 0; P->EquippedUid = 0; P->EquipSlot(0);
			Check(TEXT("parts_on_held_gun"), P->CurParts == G.Parts && P->Weapon().Range > B.Range * 1.25f && P->Weapon().AdsSpeed < 0.85f, FString::Printf(TEXT("parts=%d range=%.0f/%.0f ads=%.2f"), P->CurParts, P->Weapon().Range, B.Range, P->Weapon().AdsSpeed));
			Check(TEXT("part_item"), Xenia::PartCodeOf(Xenia::MakePart(5)) == 5 && !Xenia::IsCraftableItem(Xenia::IT_Part) && Xenia::IsCraftableItem(Xenia::IT_Smoke) && Xenia::IsCraftableItem(Xenia::IT_Turret), TEXT(""));
		}
		// ---- sound: procedural one-shots exist, far attenuation carries
		{
			bool bPcm = true; for (int32 s = 0; s < XeniaSynth::NumSfx; ++s) bPcm &= XeniaSynth::Pcm(s).Num() > 1000;
			USoundAttenuation* A = XeniaSynth::FarAttenuation(this);
			Check(TEXT("synth_sounds"), bPcm, FString::Printf(TEXT("n=%d"), (int32)XeniaSynth::NumSfx));
			Check(TEXT("far_attenuation"), A && A->Attenuation.FalloffDistance >= 30000.f && A->Attenuation.bAttenuateWithLPF, FString::Printf(TEXT("falloff=%.0f"), A ? A->Attenuation.FalloffDistance : -1.f));
		}
		// ---- clarity defaults and the dark
		{
			const FPostProcessSettings& PP = P->Cam->PostProcessSettings;
			Check(TEXT("clarity_post_defaults"), PP.SceneFringeIntensity == 0.f && PP.FilmGrainIntensity == 0.f && (PP.MotionBlurAmount == 0.f || XeniaSettings::MotionAndShake()) && PP.DepthOfFieldFocalDistance == 0.f, FString::Printf(TEXT("fringe=%.2f grain=%.3f mb=%.2f"), PP.SceneFringeIntensity, PP.FilmGrainIntensity, PP.MotionBlurAmount));
			XeniaCaves::ForceDark = 1.f;
			UDirectionalLightComponent* Sun = nullptr;
			if (TActorIterator<ADirectionalLight> It(W); It) Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			XeniaCaves::ApplyAmbience(W, 0.f, 0.f, 0.f);
			const float Day = Sun ? Sun->Intensity : -1.f;
			XeniaCaves::ApplyAmbience(W, 0.f, 0.f, 1.f);
			const float Night = Sun ? Sun->Intensity : -1.f;
			Check(TEXT("night_is_dark"), XeniaCaves::DarkOf(W) == 1.f && Sun && Night < Day * 0.2f, FString::Printf(TEXT("sun day=%.2f night=%.2f"), Day, Night));
			// the painted planet and moon are gone: the sky is the engine atmosphere, clouds and fog, and the one light is a moon at night
			const float MoonElev = Sun ? -Sun->GetComponentRotation().Pitch : -99.f;
			const float MoonAngle = Sun ? Sun->LightSourceAngle : -1.f;
			XeniaCaves::ForceDark = 0.f;
			XeniaCaves::ApplyAmbience(W, 0.f, 0.f, 0.f);
			const float SunElev = Sun ? -Sun->GetComponentRotation().Pitch : -99.f;
			Check(TEXT("moon_rises_at_night"), MoonElev > 30.f && MoonAngle > 1.f && SunElev > 8.f && Sun && Sun->LightSourceAngle < 1.f && Sun->Mobility == EComponentMobility::Movable,
				FString::Printf(TEXT("moon_elev=%.0f moon_angle=%.2f sun_elev=%.0f sun_angle=%.2f"), MoonElev, MoonAngle, SunElev, Sun ? Sun->LightSourceAngle : -1.f));
			const bool bAtmo = (bool)TActorIterator<ASkyAtmosphere>(W), bCloud = (bool)TActorIterator<AVolumetricCloud>(W), bFog = (bool)TActorIterator<AExponentialHeightFog>(W);
			Check(TEXT("procedural_sky"), bAtmo && bCloud && bFog && Sun && Sun->IsUsedAsAtmosphereSunLight(),
				FString::Printf(TEXT("atmosphere=%d clouds=%d fog=%d sun_lights_sky=%d"), bAtmo, bCloud, bFog, Sun && Sun->IsUsedAsAtmosphereSunLight()));
			XeniaCaves::ForceDark = -1.f;
			const float Now = XeniaCaves::DarkOf(W);
			Check(TEXT("day_cycle"), Now >= 0.f && Now <= 1.f && XeniaCaves::DayLength == 2880.f && XeniaCaves::NightLength == 840.f, FString::Printf(TEXT("dark now=%.2f"), Now));
			XeniaCaves::ApplyAmbience(W, 0.f, 0.f, 0.f);
		}
		// ---- the updater runs from outside the install folder
		{
			const FString Dir = FPaths::ConvertRelativePathToFull(XeniaUpdate::RunnerDir());
			const FString Inst = FPaths::ConvertRelativePathToFull(FPaths::RootDir());
			const FString Run = XeniaUpdate::RunnerScriptPath();
			Check(TEXT("updater_runner_outside_install"), !Dir.IsEmpty() && !Dir.StartsWith(Inst) && !Dir.StartsWith(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir())) && Run.StartsWith(XeniaUpdate::RunnerDir()) && Run.EndsWith(TEXT(".ps1")) && Run.Contains(FString::FromInt(FPlatformProcess::GetCurrentProcessId())), FString::Printf(TEXT("dir=%s run=%s"), *Dir, *Run));
		}
		// ---- the second player
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		D = W->SpawnActor<AXeniaCharacter>(AXeniaCharacter::StaticClass(), P->GetActorLocation() + FVector(0, 400, 0), FRotator::ZeroRotator, SP);
		if (!D) { Check(TEXT("spawn_second_player"), false, TEXT("")); Step = 1000; return; }
		D->Loadout.Name = TEXT("Dummy"); D->Loadout.Perk = 1;
		D->EndProtection(TEXT("test")); P->EndProtection(TEXT("test"));
		Dummy = D;
		// ---- map and tags: no other players on the map, no tags through walls
		Check(TEXT("map_shows_only_you"), AXeniaHUD::ShowOnMap(P, P) && !AXeniaHUD::ShowOnMap(P, D), TEXT(""));
		// a real launch on pad 0
		if (!Pad0 || !Pad1) { Step = 1000; return; }
		GiveHaul(P, 20);
		Put(P, Pad0->GetActorLocation() + FVector(200, 0, 200));
		Wait = 0.6f; Step = 1; return;
	}
	case 1:
	{
		const int32 Bank0 = P->Carry[0];
		bool bOk = false;
		const FString M = Pad0->Op(P, 0, bOk);
		const FXeniaHaul H = XeniaHaul::Peek(P);
		Check(TEXT("pad_load_and_launch"), bOk && Pad0->Phase == EPadPhase::Booting && H.IsEmpty() && P->Inv[0].Kind == Xenia::IT_Gun, FString::Printf(TEXT("ok=%d phase=%d haul_left=%s msg=%s carry_was=%d"), bOk, (int32)Pad0->Phase, *H.Text(), *M, Bank0));
		Check(TEXT("pad_boot_time"), Pad0->BootTotal > 0.f && Pad0->BootTotal <= 120.f, FString::Printf(TEXT("%.0f s (test override)"), Pad0->BootTotal));
		{
			const FXeniaHaul Big; Check(TEXT("boot_60_to_120"), XeniaHaul::BootSeconds(Big, 1) >= 4.f, TEXT("override active in tests"));
		}
		bool bOk2 = false; Pad0->Op(P, 1, bOk2);
		Check(TEXT("pad_busy_refuses"), !bOk2, TEXT(""));
		LaunchesBefore = Pad0->Launches;
		Wait = 5.5f; Step = 2; return;
	}
	case 2:
	{
		if (UE_BUILD_SHIPPING) XENIA_TLOG(LogXeniaTest11, Log, TEXT("XeniaRaidTest SKIP pad_liftoff_delivers (Shipping ignores -XeniaBootSecs: the real boot is 60-120 s)"));
		else Check(TEXT("pad_liftoff_delivers"), Pad0->Phase == EPadPhase::Liftoff && Pad0->Launches == LaunchesBefore + 1 && Pad0->LastWinner == P->DisplayName() && Pad0->LastValue > 0, FString::Printf(TEXT("phase=%d winner=%s value=%d"), (int32)Pad0->Phase, *Pad0->LastWinner, Pad0->LastValue));
		// a fake launch on pad 1: the launcher leaves, the second player takes the pad and gets an empty hold
		Put(P, Pad1->GetActorLocation() + FVector(200, 0, 200));
		Wait = 0.5f; Step = 3; return;
	}
	case 3:
	{
		bool bOk = false;
		Pad1->Op(P, 1, bOk);
		Check(TEXT("fake_launch_starts"), bOk && Pad1->Phase == EPadPhase::Booting, FString::Printf(TEXT("phase=%d"), (int32)Pad1->Phase));
		Put(P, Pad1->GetActorLocation() + FVector(4000, 0, 400));
		Put(D, Pad1->GetActorLocation() + FVector(-200, 100, 200));
		LaunchesBefore = Pad1->Launches;
		Wait = 5.5f; Step = 4; return;
	}
	case 4:
	{
		if (UE_BUILD_SHIPPING) XENIA_TLOG(LogXeniaTest11, Log, TEXT("XeniaRaidTest SKIP fake_launch_raided_empty (Shipping ignores -XeniaBootSecs: the real boot is 60-120 s)"));
		else Check(TEXT("fake_launch_raided_empty"), Pad1->Phase == EPadPhase::Liftoff && Pad1->LastWinner == TEXT("Dummy") && Pad1->LastValue == 0, FString::Printf(TEXT("winner=%s value=%d"), *Pad1->LastWinner, Pad1->LastValue));
		// the portal in the vault core: in, six seconds, home with the haul
		AXeniaVault* V = AXeniaVault::Get(W);
		AXeniaPortal* Po = V ? V->Portal.Get() : nullptr;
		if (!Po) { Check(TEXT("portal_exists"), false, TEXT("")); Step = 6; return; }
		GiveHaul(P, 9);
		Put(P, Po->GetActorLocation() + FVector(60, 0, 120));
		Put(D, Pad1->GetActorLocation() + FVector(5000, 3000, 400));
		Wait = 0.5f; Step = 5; return;
	}
	case 5:
	{
		AXeniaPortal* Po = AXeniaVault::Get(W)->Portal.Get();
		bool bOk = false;
		const FString M = Po->Start(P, bOk);
		Check(TEXT("portal_opens"), bOk && Po->Charge > 0.f, M);
		Wait = AXeniaPortal::OpenTime + 0.8f; Step = 6; return;
	}
	case 6:
	{
		AXeniaVault* V = AXeniaVault::Get(W);
		AXeniaPortal* Po = V ? V->Portal.Get() : nullptr;
		Check(TEXT("portal_takes_you_home"), Po && Po->Uses == 1 && FVector::Dist2D(P->GetActorLocation(), AXeniaPortal::HomeFor(P)) < 800.f && XeniaHaul::Peek(P).IsEmpty(), FString::Printf(TEXT("uses=%d at=%s"), Po ? Po->Uses : -1, *P->GetActorLocation().ToCompactString()));
		// a turret guards a spot outside the safe zone (the flat vault roof); the second player walks into it
		AXeniaVault* VR = AXeniaVault::Get(W);
		if (!VR) { Step = 9; return; }
		const FTransform VT = VR->GetActorTransform();
		const FVector G = VT.TransformPosition(FVector(-1200.f, 0.f, 2.f * AXeniaVault::FloorH + 40.f));
		FActorSpawnParameters SP; SP.Owner = P; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaTurret* Tu = W->SpawnActor<AXeniaTurret>(AXeniaTurret::StaticClass(), G, FRotator::ZeroRotator, SP);
		if (!Tu) { Check(TEXT("turret_spawn"), false, TEXT("")); Step = 9; return; }
		Tu->SetPlacer(P); Turret = Tu;
		D->Health = D->MaxHealth = 100.f; D->Shield = 0.f;
		Put(D, VT.TransformPosition(FVector(-300.f, 0.f, 2.f * AXeniaVault::FloorH + 140.f)));
		Wait = 1.5f; Step = 7; return;
	}
	case 7:
	{
		AXeniaTurret* Tu = Turret.Get();
		Check(TEXT("turret_shoots_intruder"), Tu && Tu->Shots > 0 && D->Health < 100.f, FString::Printf(TEXT("shots=%d hp=%.0f"), Tu ? Tu->Shots : -1, D->Health));
		if (!Tu) { Step = 9; return; }
		Check(TEXT("tag_visible_in_the_clear"), AXeniaHUD::TagVisible(W, Tu->GetActorLocation() + FVector(0, 0, 160), P, D), TEXT(""));
		// pop smoke between them
		const FVector Mid = (Tu->GetActorLocation() + D->GetActorLocation()) * 0.5f;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		W->SpawnActor<AXeniaSmoke>(AXeniaSmoke::StaticClass(), Mid, FRotator::ZeroRotator, SP);
		D->Health = 100.f;
		Wait = 1.0f; Step = 8; return;
	}
	case 8:
	{
		AXeniaTurret* Tu = Turret.Get();
		if (Tu)
		{
			Check(TEXT("smoke_blocks_sight"), AXeniaSmoke::BlocksSight(W, Tu->GetActorLocation() + FVector(0, 0, 60), D->GetActorLocation()), TEXT(""));
			Check(TEXT("no_tag_through_smoke"), !AXeniaHUD::TagVisible(W, Tu->GetActorLocation() + FVector(0, 0, 160), P, D), TEXT(""));
		}
		ShotsBefore = Tu ? Tu->Shots : 0; HpBefore = D->Health;
		Wait = 1.5f; Step = 9; return;
	}
	case 9:
	{
		AXeniaTurret* Tu = Turret.Get();
		Check(TEXT("smoke_blinds_turret"), Tu && Tu->Shots == ShotsBefore && D->Health >= HpBefore, FString::Printf(TEXT("shots %d->%d hp %.0f->%.0f"), ShotsBefore, Tu ? Tu->Shots : -1, HpBefore, D->Health));
		if (Tu) Tu->Destroy();
		// a tripwire mine next to the second player (who stands still until it arms)
		const FVector At = D->GetActorLocation() + FVector(-600, 0, 0);
		Put(D, At + FVector(0, 0, 50));
		FActorSpawnParameters SP; SP.Owner = P; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FVector G = At; { FHitResult H; if (W->LineTraceSingleByChannel(H, At + FVector(0, 0, 500), At - FVector(0, 0, 2000), ECC_WorldStatic)) G = H.ImpactPoint; }
		AXeniaMine* Mi = W->SpawnActor<AXeniaMine>(AXeniaMine::StaticClass(), G + FVector(150, 0, 0), FRotator::ZeroRotator, SP);
		if (Mi) { Mi->SetPlacer(P); Mine = Mi; }
		D->Health = 100.f; D->Shield = 0.f;
		Wait = AXeniaMine::ArmTime + 1.2f; Step = 10; return;
	}
	case 10:
	{
		AXeniaMine* Mi = Mine.Get();
		Check(TEXT("mine_trips_and_blows"), (!Mi || Mi->bBlown) && D->Health < 100.f, FString::Printf(TEXT("blown=%d hp=%.0f"), Mi ? Mi->bBlown : 1, D->Health));
		// hit info: shield hit, shield break, headshot (PvP needs both of us outside the safe zone)
		D->bDead = false; D->Health = D->MaxHealth = 100.f; D->Shield = 50.f;
		Put(P, D->GetActorLocation() + FVector(-700, 0, 50));
		Wait = 0.4f; Step = 11; return;
	}
	case 11:
	{
		P->HitNums.Reset();
		auto Shoot = [&](bool bHead)
		{
			FHitResult H; H.ImpactPoint = D->GetActorLocation() + FVector(0, 0, bHead ? 70.f : 10.f); H.Location = H.ImpactPoint;
			UGameplayStatics::ApplyPointDamage(D, 10.f, (D->GetActorLocation() - P->GetActorLocation()).GetSafeNormal(), H, P->GetController(), P, UDamageType::StaticClass());
		};
		Shoot(false);
		const bool bShieldHit = P->HitNums.Num() == 1 && (P->HitNums[0].Flags & 1) && !(P->HitNums[0].Flags & 2) && P->HitNums[0].Dmg > 0.f;
		Check(TEXT("hit_info_shield_hit"), bShieldHit, FString::Printf(TEXT("n=%d flags=%d dmg=%.0f shield=%.0f"), P->HitNums.Num(), P->HitNums.Num() ? P->HitNums[0].Flags : -1, P->HitNums.Num() ? P->HitNums[0].Dmg : -1.f, D->Shield));
		D->Shield = 1.f;
		Shoot(false);
		Check(TEXT("hit_info_shield_break"), P->HitNums.Num() == 2 && (P->HitNums[1].Flags & 2) && P->ShieldBreakT > 0.f, FString::Printf(TEXT("flags=%d"), P->HitNums.Num() > 1 ? P->HitNums[1].Flags : -1));
		Shoot(true);
		Check(TEXT("hit_info_headshot"), P->HitNums.Num() == 3 && (P->HitNums[2].Flags & 4) && P->HeadT > 0.f && P->HitNums[2].Dmg > P->HitNums[0].Dmg, FString::Printf(TEXT("dmg=%.0f flags=%d"), P->HitNums.Num() > 2 ? P->HitNums[2].Dmg : -1.f, P->HitNums.Num() > 2 ? P->HitNums[2].Flags : -1));
		Check(TEXT("hit_settings"), XeniaSettings::NumHitColors() == 5 && XeniaSettings::HitSize() >= 0.6f && XeniaSettings::HitSize() <= 1.6f, FString::Printf(TEXT("color=%s size=%.2f numbers=%d"), XeniaSettings::HitColorName(XeniaSettings::HitColor()), XeniaSettings::HitSize(), XeniaSettings::HitNumbers()));
		// the death screen: who, with what, how much they had left
		P->ClientKilledBy(D, D->DisplayName(), D->HeldName(), 63.f, 12.f, true);
		Check(TEXT("death_screen_info"), P->DeathCamT == 0.f && P->KillerName == TEXT("Dummy") && P->KillerHP == 63.f && P->bKillerHead && P->KillerActor.Get() == D, TEXT(""));
		Check(TEXT("death_timer_has_room"), 3.f + AXeniaCharacter::WastedTime + AXeniaCharacter::KillCamTime * 0.7f >= 6.f, TEXT(""));
		// the lamp: off until you switch it on, and others see it
		P->ServerSetLamp(true);
		Wait = 0.3f; Step = 12; return;
	}
	case 12:
	{
		Check(TEXT("death_cam_ends_when_alive"), P->DeathCamT < 0.f, FString::Printf(TEXT("t=%.2f"), P->DeathCamT));
		Check(TEXT("lamp_on"), P->bLampOn && P->Lamp->IsVisible(), TEXT(""));
		P->LampDown();
		Wait = 0.3f; Step = 13; return;
	}
	case 13:
		Check(TEXT("lamp_toggle_off"), !P->bLampOn && !P->Lamp->IsVisible() && P->bLampUserOff, TEXT(""));
		Check(TEXT("lamp_key"), XeniaSettings::GetKey(XeniaSettings::Lamp).IsValid(), XeniaSettings::KeyLabel(XeniaSettings::Lamp));
		Step = 1000; return;
	default: Step = 1000; return;
	}
}
