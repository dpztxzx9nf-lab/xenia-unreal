#include "XeniaRange.h"
#include "HAL/FileManager.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaFeel.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaGameMode.h"
#include "XeniaSettings.h"
#include "XeniaSave.h"
#include "XeniaBase.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ConfigCacheIni.h"
#include "Kismet/KismetSystemLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest, Log, All);

// ------------------------------------------------------------------ range target
AXeniaTarget::AXeniaTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	Post = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Post"));
	RootComponent = Post;
	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(Post);
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Post);
	for (UStaticMeshComponent* C : { Post.Get(), Plate.Get(), Head.Get() })
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Block);
		C->SetCanEverAffectNavigation(false);
	}
}

void AXeniaTarget::BeginPlay()
{
	Super::BeginPlay();
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	Post->SetStaticMesh(Hub->Cylinder); Post->SetRelativeScale3D(FVector(0.12f, 0.12f, 1.f));
	Plate->SetStaticMesh(Hub->Cube); Plate->SetRelativeLocation(FVector(0, 0, 50.f)); Plate->SetAbsolute(false, false, true); Plate->SetWorldScale3D(FVector(0.12f, 0.75f, 1.f));
	Head->SetStaticMesh(Hub->Sphere); Head->SetRelativeLocation(FVector(0, 0, 105.f)); Head->SetAbsolute(false, false, true); Head->SetWorldScale3D(FVector(0.38f));
	Mat = AXeniaFX::Glow(this, FLinearColor(0.25f, 0.95f, 1.f), 1.2f);
	if (Mat) { Plate->SetMaterial(0, Mat); Head->SetMaterial(0, Mat); }
}

float AXeniaTarget::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (Amount <= 0.f) return 0.f;
	++Hits; Flash = 0.25f; Swing = 1.f;
	bool bCrit = false; FVector At = GetActorLocation();
	if (Ev.IsOfType(FPointDamageEvent::ClassID)) { At = static_cast<const FPointDamageEvent&>(Ev).HitInfo.ImpactPoint; bCrit = At.Z > Head->GetComponentLocation().Z - 20.f; }
	if (AXeniaCharacter* P = Cast<AXeniaCharacter>(Causer)) if (P->IsPlayerControlled()) P->ClientHitConfirmed(bCrit, false, At, this, Amount, 0);
	return Amount;
}

void AXeniaTarget::Tick(float Dt)
{
	Super::Tick(Dt);
	Flash = FMath::Max(0.f, Flash - Dt); Swing = FMath::Max(0.f, Swing - Dt * 3.f);
	if (Mat) Mat->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FLinearColor(0.25f, 0.95f, 1.f) * 1.2f, FLinearColor(1.f, 0.5f, 0.15f) * 6.f, Flash * 4.f));
	SetActorRotation(FRotator(0, GetActorRotation().Yaw, FMath::Sin(Swing * 18.f) * 9.f * Swing));   // a little wobble when hit
}

// ------------------------------------------------------------------ automated v0.6 checks
AXeniaV06Test::AXeniaV06Test() { PrimaryActorTick.bCanEverTick = true; bReplicates = false; }

void AXeniaV06Test::MaybeStart(APlayerController* PC)
{
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bNetRun = FParse::Param(Cmd, TEXT("XeniaV06Net")), bVerifyRun = FParse::Param(Cmd, TEXT("XeniaV06Verify"));
	if (!PC || !PC->IsLocalController() || !(bNetRun || bVerifyRun || FParse::Param(Cmd, TEXT("XeniaV06Test")))) return;
	const FString V = bNetRun ? TEXT("net") : (bVerifyRun ? TEXT("verify") : TEXT(""));
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (GM && GM->Mode == EXeniaMode::Menu) return;   // wait for a real map (a client has no game mode: it's on the server's map)
	AXeniaV06Test* T = PC->GetWorld()->SpawnActor<AXeniaV06Test>();
	if (!T) return;
	T->bNet = V == TEXT("net");
	T->bVerify = V == TEXT("verify");
	XENIA_TLOG(LogXeniaTest, Log, TEXT("XeniaV06Test start mode=%s netmode=%d"), V.IsEmpty() ? TEXT("local") : *V, (int32)PC->GetNetMode());
}

void AXeniaV06Test::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaTest, Log, TEXT("XeniaV06Test %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaV06Test::Tick(float Dt)
{
	Super::Tick(Dt);
	namespace XS = XeniaSettings;
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 120.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 3.f || Wait > 0.f)) return;
	auto Done = [&]()
	{
		XENIA_TLOG(LogXeniaTest, Log, TEXT("XeniaV06Test DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaV06Quit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	};
	if (Step == 1000) { Done(); return; }
	if (Step >= 2000) return;

	// ---- settings persisted by the previous run (cross-process save/load)
	if (bVerify)
	{
		Check(TEXT("settings_reloaded_from_disk"), FMath::IsNearlyEqual(XS::Sens(XS::LookH), 1.37f, 0.001f) && FMath::IsNearlyEqual(XS::Sens(XS::AdsV), 0.62f, 0.001f) && FMath::IsNearlyEqual(XS::Sens(XS::ScopeH), 0.44f, 0.001f)
			&& XS::StickCurve() == XS::Dynamic && FMath::IsNearlyEqual(XS::DeadInner(XS::LookStick), 0.21f, 0.001f) && FMath::IsNearlyEqual(XS::DeadOuter(XS::MoveStick), 0.88f, 0.001f)
			&& XS::InvertY() && XS::RawMouse() && XS::AdsToggle() && FMath::IsNearlyEqual(XS::AccelStrength(), 0.8f, 0.001f) && !XS::LookAccel(),
			FString::Printf(TEXT("lookH=%.2f adsV=%.2f scopeH=%.2f curve=%d inR=%.2f outL=%.2f inv=%d raw=%d toggle=%d accel=%d str=%.2f"), XS::Sens(XS::LookH), XS::Sens(XS::AdsV), XS::Sens(XS::ScopeH), XS::StickCurve(), XS::DeadInner(XS::LookStick), XS::DeadOuter(XS::MoveStick), XS::InvertY(), XS::RawMouse(), XS::AdsToggle(), XS::LookAccel(), XS::AccelStrength()));
		FString Old; const bool bOldGone = !GConfig->GetString(TEXT("/Script/Xenia.XeniaSettings"), TEXT("Sensitivity"), Old, GGameUserSettingsIni);
		Check(TEXT("old_sensitivity_key_removed"), bOldGone, Old);
		XS::ResetControls();
		Check(TEXT("reset_controls"), FMath::IsNearlyEqual(XS::Sens(XS::LookH), 1.f) && !XS::InvertY() && !XS::AdsToggle(), TEXT(""));
		Step = 1000; return;
	}

	// ---- networked: a client on a server. The server must turn down fire requests from an empty magazine.
	if (bNet)
	{
		switch (Step)
		{
		case 0:
			if (P->Mag < 0 || P->Rounds < 1) return;   // wait for the server to seat the gun
			XENIA_TLOG(LogXeniaTest, Log, TEXT("XeniaV06Test net start mag=%d/%d reserve=%d"), P->Mag, P->MagSize(), P->Rounds);
			RoundsAtStart = P->Rounds;
			P->SetFiring(true); Step = 1; return;
		case 1:
			if (P->ShownMag() > 0) return;
			P->SetFiring(false); Wait = 1.5f; Step = 2; return;
		case 2:
			if (P->Mag > 0) { P->SetFiring(true); Step = 1; return; }   // the server turned a too-fast shot down: keep going until its magazine is empty
			Check(TEXT("net_mag_emptied_on_server"), P->Mag == 0 && P->ShotsTaken == P->ShotsSent, FString::Printf(TEXT("mag=%d sent=%d taken=%d reserve=%d"), P->Mag, P->ShotsSent, P->ShotsTaken, P->Rounds));
			SentAtStart = P->ShotsSent; TakenAtStart = P->ShotsTaken;
			for (int32 i = 0; i < 6; ++i) P->TestRawFire();   // what a cheating client could send
			Wait = 1.5f; Step = 3; return;
		case 3:
			Check(TEXT("net_server_rejects_empty_mag_fire"), P->Mag == 0 && P->ShotsTaken - TakenAtStart == 6, FString::Printf(TEXT("mag=%d taken+%d (server log has the rejections)"), P->Mag, P->ShotsTaken - TakenAtStart));
			P->StartReload(); Wait = P->Weapon().Reload + 1.f; Step = 4; return;
		case 4:
			Check(TEXT("net_reload_from_reserve"), P->Mag == FMath::Min(P->MagSize(), RoundsAtStart) && P->Rounds == RoundsAtStart - P->Mag && !P->bReloading, FString::Printf(TEXT("mag=%d/%d reserve %d -> %d"), P->Mag, P->MagSize(), RoundsAtStart, P->Rounds));
			Step = 1000; return;
		}
		return;
	}

	// ---- standalone (this PC is the server for its own character)
	UCameraComponent* Cam = P->Cam; USpringArmComponent* Boom = P->Boom;
	switch (Step)
	{
	case 0:
		XS::SetAdsToggle(false);
		Fov0 = Cam->FieldOfView;
		P->AdsDown(); Wait = 0.6f; Step = 1; return;
	case 1:
		Check(TEXT("ads_on"), P->bAds && P->AdsT > 0.99f && Cam->FieldOfView < Fov0 - 15.f && Boom->TargetArmLength < 200.f && P->GetCharacterMovement()->MaxWalkSpeed < 400.f && P->AdsSpreadMul() < 0.45f,
			FString::Printf(TEXT("ads=%d t=%.2f fov %.1f->%.1f arm=%.0f speed=%.0f spread=%.2f"), P->bAds, P->AdsT, Fov0, Cam->FieldOfView, Boom->TargetArmLength, P->GetCharacterMovement()->MaxWalkSpeed, P->AdsSpreadMul()));
		XS::SetSens(XS::AdsH, 0.5f); XS::SetSens(XS::LookH, 1.f);
		Check(TEXT("ads_sensitivity"), FMath::IsNearlyEqual(P->SensH(), 0.5f, 0.01f), FString::Printf(TEXT("sensH=%.2f"), P->SensH()));
		P->AdsUp(); Wait = 0.6f; Step = 2; return;
	case 2:
		Check(TEXT("ads_off_hold"), !P->bAds && P->AdsT < 0.01f && FMath::Abs(Cam->FieldOfView - Fov0) < 1.5f && P->GetCharacterMovement()->MaxWalkSpeed > 450.f,
			FString::Printf(TEXT("ads=%d t=%.2f fov=%.1f speed=%.0f"), P->bAds, P->AdsT, Cam->FieldOfView, P->GetCharacterMovement()->MaxWalkSpeed));
		XS::SetAdsToggle(true);
		P->AdsDown(); P->AdsUp();
		Check(TEXT("ads_toggle_stays_on"), P->bAds, TEXT(""));
		P->AdsDown();
		Check(TEXT("ads_toggle_off"), !P->bAds, TEXT(""));
		XS::SetAdsToggle(false);
		// ammo: stock rifle, 40 in reserve
		{
			FXeniaLoadout L = P->Loadout; L.bLootGun = false; L.Weapon = 0;
			P->SetLoadoutServer(L);
			P->SetAmmoState(40, -1, 100.f);
		}
		Check(TEXT("ammo_start"), P->Mag == 30 && P->Rounds == 40 && P->MagSize() == 30, FString::Printf(TEXT("mag=%d/%d reserve=%d"), P->Mag, P->MagSize(), P->Rounds));
		ShotsAtStart = P->ServerShotCount;
		P->SetFiring(true); Step = 3; return;
	case 3:
		if (P->Mag > 0 && T < 60.f) return;
		P->SetFiring(false);
		Check(TEXT("ammo_depletes"), P->Mag == 0 && P->ServerShotCount - ShotsAtStart == 30 && P->Rounds == 40, FString::Printf(TEXT("mag=%d shots=%d reserve=%d"), P->Mag, P->ServerShotCount - ShotsAtStart, P->Rounds));
		{
			const int32 Rej = P->RejectedShots, Shots = P->ServerShotCount;
			P->TestRawFire(); P->TestRawFire(); P->TestRawFire();
			Check(TEXT("server_rejects_empty_mag_fire"), P->RejectedShots == Rej + 3 && P->ServerShotCount == Shots && P->Mag == 0, FString::Printf(TEXT("rejected+%d shots+%d"), P->RejectedShots - Rej, P->ServerShotCount - Shots));
		}
		P->StartReload();
		Check(TEXT("reload_started"), P->bReloading && P->Mag == 0, FString::Printf(TEXT("reloading=%d dur=%.2f"), P->bReloading, P->ReloadDur));
		{
			const int32 Rej = P->RejectedShots; P->TestRawFire();
			Check(TEXT("server_rejects_fire_while_reloading"), P->RejectedShots == Rej + 1, TEXT(""));
		}
		Wait = P->Weapon().Reload + 0.3f; Step = 4; return;
	case 4:
		Check(TEXT("reload_fills_from_reserve"), !P->bReloading && P->Mag == 30 && P->Rounds == 10, FString::Printf(TEXT("mag=%d reserve=%d"), P->Mag, P->Rounds));
		P->SetFiring(true); Step = 5; return;
	case 5:
		if (P->Mag > 0 && T < 90.f) return;
		P->SetFiring(false); P->StartReload(); Wait = P->Weapon().Reload + 0.3f; Step = 6; return;
	case 6:
		Check(TEXT("partial_reload_when_reserve_short"), P->Mag == 10 && P->Rounds == 0, FString::Printf(TEXT("mag=%d reserve=%d"), P->Mag, P->Rounds));
		P->SetFiring(true); Step = 7; return;
	case 7:
		if (P->Mag > 0 && T < 100.f) return;
		P->SetFiring(false);
		Check(TEXT("no_reload_without_rounds"), !P->StartReloadServer() && P->Mag == 0 && !P->bReloading, TEXT(""));
		P->LootRounds(10, TEXT("test"));
		Check(TEXT("loot_rounds"), P->Rounds == 10, FString::Printf(TEXT("reserve=%d"), P->Rounds));
		{
			// a different gun (v0.7): no free refill - the new gun comes up empty and reloads on the clock from the reserve
			FXeniaLoadout L = P->Loadout; L.Weapon = 2; P->SetLoadoutServer(L);
			Check(TEXT("gun_change_no_free_refill"), P->MagSize() == 8 && P->Mag == 0 && P->Rounds == 10 && P->bReloading, FString::Printf(TEXT("mag=%d/%d reserve=%d reloading=%d"), P->Mag, P->MagSize(), P->Rounds, P->bReloading));
			L.Weapon = 0; P->SetLoadoutServer(L);
		}
		// the mining beam's condition and its repair cost
		P->BeamWear = 30.f;
		{ int32 C[4]; XeniaBase::BeamRepairCost(P->BeamWear, C); Check(TEXT("beam_repair_cost"), C[0] == 9 && C[1] == 2, FString::Printf(TEXT("cost=%d,%d"), C[0], C[1])); }
		P->SaveAmmoLocal();
		{
			const UXeniaSave* S = UXeniaSave::Get();
			Check(TEXT("ammo_saved_in_profile"), S->Rounds == P->Rounds && S->MagRounds == P->Mag && FMath::IsNearlyEqual(S->BeamWear, 30.f), FString::Printf(TEXT("save rounds=%d mag=%d beam=%.0f"), S->Rounds, S->MagRounds, S->BeamWear));
			P->SetAmmoState(-1, -1, -1.f);
			Check(TEXT("new_player_kit"), P->Rounds == Xenia::StartRounds && P->Mag == P->MagSize() && FMath::IsNearlyEqual(P->BeamWear, 100.f), FString::Printf(TEXT("reserve=%d mag=%d beam=%.0f"), P->Rounds, P->Mag, P->BeamWear));
		}
		// a v0.5 ledger record (no ammo fields) loads with the starting kit
		{
			FXeniaLedger Old;
			Check(TEXT("ledger_defaults"), Old.Rounds == -1 && Old.MagRounds == -1 && Old.BeamWear < 0.f, TEXT(""));
		}
		Step = 8; return;
	case 8:
	{
		// settings: write, re-parse, and confirm the values are in GameUserSettings.ini on disk
		XS::SetSens(XS::LookH, 1.37f); XS::SetSens(XS::AdsV, 0.62f); XS::SetSens(XS::ScopeH, 0.44f);
		XS::SetStickCurve(XS::Dynamic); XS::SetDeadInner(XS::LookStick, 0.21f); XS::SetDeadOuter(XS::MoveStick, 0.88f);
		XS::SetInvertY(true); XS::SetRawMouse(true); XS::SetAdsToggle(true); XS::SetLookAccel(false); XS::SetAccelStrength(0.8f);
		XS::SetSens(XS::LookV, 99.f);
		Check(TEXT("settings_clamped"), FMath::IsNearlyEqual(XS::Sens(XS::LookV), XS::SensMax), FString::Printf(TEXT("lookV=%.2f"), XS::Sens(XS::LookV)));
		XS::SetSens(XS::LookV, 1.f);
		XS::ReloadFromDisk();
		Check(TEXT("settings_save_load"), FMath::IsNearlyEqual(XS::Sens(XS::LookH), 1.37f, 0.001f) && FMath::IsNearlyEqual(XS::Sens(XS::AdsV), 0.62f, 0.001f) && XS::StickCurve() == XS::Dynamic && FMath::IsNearlyEqual(XS::DeadInner(XS::LookStick), 0.21f, 0.001f) && XS::InvertY() && XS::RawMouse() && XS::AdsToggle() && !XS::LookAccel(),
			FString::Printf(TEXT("lookH=%.2f adsV=%.2f curve=%d"), XS::Sens(XS::LookH), XS::Sens(XS::AdsV), XS::StickCurve()));
		// GGameUserSettingsIni is a short config name in UE5, so find the real file under Saved/Config
		FString DiskPath; { TArray<FString> Found; IFileManager::Get().FindFilesRecursive(Found, *FPaths::GeneratedConfigDir(), TEXT("GameUserSettings.ini"), true, false);
			FDateTime Best = FDateTime::MinValue(); for (const FString& F : Found) { const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*F); if (Stamp > Best) { Best = Stamp; DiskPath = F; } } }
		FConfigFile Disk; if (!DiskPath.IsEmpty()) Disk.Read(DiskPath);
		FString V; const bool bOnDisk = Disk.GetString(TEXT("/Script/Xenia.XeniaSettings"), TEXT("Sens_LookH"), V) && FMath::IsNearlyEqual(FCString::Atof(*V), 1.37f, 0.001f);
		Check(TEXT("settings_on_disk"), bOnDisk, FString::Printf(TEXT("%s Sens_LookH=%s"), *FPaths::GetCleanFilename(DiskPath), *V));
		// stick shaping: deadzones and curves
		const float In = XS::DeadInner(XS::LookStick);
		Check(TEXT("stick_deadzone_inner"), XS::ShapeStick(FVector2D(In * 0.9f, 0.f), XS::LookStick).IsNearlyZero(), TEXT(""));
		Check(TEXT("stick_deadzone_outer"), FMath::IsNearlyEqual(XS::ShapeStick(FVector2D(0.f, 0.9f), XS::MoveStick).Size(), 1.f, 0.001f), FString::Printf(TEXT("%.3f"), XS::ShapeStick(FVector2D(0.f, 0.9f), XS::MoveStick).Size()));
		Check(TEXT("stick_curves"), FMath::IsNearlyEqual(XS::CurveValue(0.5f, XS::Linear), 0.5f) && FMath::IsNearlyEqual(XS::CurveValue(0.5f, XS::Exponential), 0.25f) && FMath::IsNearlyEqual(XS::CurveValue(0.5f, XS::Dynamic), 0.275f) && FMath::IsNearlyEqual(XS::CurveValue(1.f, XS::Dynamic), 1.f),
			FString::Printf(TEXT("lin=%.3f exp=%.3f dyn=%.3f"), XS::CurveValue(0.5f, XS::Linear), XS::CurveValue(0.5f, XS::Exponential), XS::CurveValue(0.5f, XS::Dynamic)));
		Check(TEXT("custom_font_found"), XeniaFeel::HasCustomFont(), TEXT(""));
		UXeniaSave::Store();
		Step = 1000; return;
	}
	}
}
