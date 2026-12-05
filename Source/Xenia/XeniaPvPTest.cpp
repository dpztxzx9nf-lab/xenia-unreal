#include "XeniaPvPTest.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaGameState.h"
#include "XeniaBag.h"
#include "XeniaSave.h"
#include "XeniaSettings.h"
#include "XeniaTelemetry.h"
#include "XeniaUpdate.h"
#include "XeniaTypes.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/DamageType.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest7, Log, All);

AXeniaPvPTest::AXeniaPvPTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaPvPTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPTest"))) return;
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM || GM->Mode == EXeniaMode::Menu) return;
	if (PC->GetWorld()->SpawnActor<AXeniaPvPTest>()) XENIA_TLOG(LogXeniaTest7, Log, TEXT("XeniaPvPTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaPvPTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaTest7, Log, TEXT("XeniaPvPTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

bool AXeniaPvPTest::Place(AActor* A, const FVector2D& XY)
{
	const AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	FVector G; if (!GM || !GM->GroundAt(XY, G)) G = FVector(XY.X, XY.Y, 200.f);
	return A->SetActorLocation(G + FVector(0, 0, 110), false, nullptr, ETeleportType::TeleportPhysics);
}

float AXeniaPvPTest::Hit(AXeniaCharacter* From, AXeniaCharacter* To, float Amount, bool bHead)
{
	const float Before = To->Health;
	FHitResult H; H.ImpactPoint = To->GetActorLocation() + FVector(0, 0, bHead ? 70.f : 10.f); H.Location = H.ImpactPoint;
	const FVector Dir = (To->GetActorLocation() - From->GetActorLocation()).GetSafeNormal();
	UGameplayStatics::ApplyPointDamage(To, Amount, Dir, H, From->GetController(), From, UDamageType::StaticClass());
	return Before - To->Health;
}

void AXeniaPvPTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 90.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 3.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest7, Log, TEXT("XeniaPvPTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Dummy.IsValid()) Dummy->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	AXeniaCharacter* D = Dummy.Get();
	const FVector2D Out(8200.f, -2600.f);   // open ground away from the spawn

	switch (Step)
	{
	case 0:
	{
		// no safe zone anywhere: the spawn, beside it and out in the open are all fair ground
		Check(TEXT("no_safe_zone_anywhere"), !Xenia::SafeZoneOn() && !Xenia::InSafeZone(FVector(0, 0, 0)) && !Xenia::InSafeZone(FVector(2000, 1500, 0)) && !Xenia::InSafeZone(FVector(Out.X, Out.Y, 0)), TEXT(""));
		Check(TEXT("pvp_on"), GS && GS->bPvP, TEXT(""));
		Place(P, FVector2D(0, 0));
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		D = GetWorld()->SpawnActor<AXeniaCharacter>(AXeniaCharacter::StaticClass(), P->GetActorLocation() + FVector(400, 0, 0), FRotator::ZeroRotator, SP);
		if (!D) { Check(TEXT("spawn_second_player"), false, TEXT("")); Step = 1000; return; }
		D->Loadout.Name = TEXT("Dummy"); D->Loadout.Perk = 1;   // Runner: no Tough bonus, 100 HP
		Dummy = D; Wait = 1.f; Step = 1; return;
	}
	case 1:
	{
		if (!D) { Step = 1000; return; }
		D->MaxHealth = 100.f; D->Health = 100.f;
		const float Dealt = Hit(P, D, 22.f, false);
		Check(TEXT("pvp_hits_at_spawn"), Dealt > 0.f, FString::Printf(TEXT("dealt=%.0f at %s"), Dealt, *P->GetActorLocation().ToCompactString()));
		Place(P, Out); Place(D, Out + FVector2D(400, 0));
		Wait = 0.5f; Step = 2; return;
	}
	case 2:
	{
		if (!D) { Step = 1000; return; }
		// a buffed loot gun (Relic, Charged Rounds) still hits with the stock VX-9 numbers
		FXeniaLoadout L = P->Loadout; L.bLootGun = true; L.Gun.Type = 0; L.Gun.Rarity = 4; L.Gun.Maker = 0; L.Gun.Perk = Xenia::GP_Hunter;
		P->SetLoadoutServer(L); P->EmberT = 120.f;
		D->Health = D->MaxHealth = 100.f;
		const float Body = Hit(P, D, 999.f, false);
		Check(TEXT("pvp_stock_damage"), FMath::IsNearlyEqual(Body, Xenia::Weapon(0).Damage, 0.01f), FString::Printf(TEXT("dealt=%.1f want %.1f"), Body, Xenia::Weapon(0).Damage));
		D->Health = 100.f;
		const float Head = Hit(P, D, 999.f, true);
		Check(TEXT("pvp_headshot_crit"), FMath::IsNearlyEqual(Head, Xenia::Weapon(0).Damage * Xenia::Weapon(0).CritMult, 0.01f), FString::Printf(TEXT("dealt=%.1f"), Head));
		// armour plating doesn't help against players
		D->Health = D->MaxHealth = 140.f;
		const float Plated = Hit(P, D, 22.f, false);
		Check(TEXT("pvp_plating_ignored"), FMath::IsNearlyEqual(Plated, Xenia::Weapon(0).Damage * 1.4f, 0.05f), FString::Printf(TEXT("dealt=%.1f of 140 hp"), Plated));
		D->Health = D->MaxHealth = 100.f;
		P->EmberT = 0.f;
		// a shooter standing on the spawn point hits someone out in the open the same as anywhere else
		Place(P, FVector2D(0, 0));
		const float FromSpawn = Hit(P, D, 22.f, false);
		Check(TEXT("pvp_shooter_at_spawn_hits"), FromSpawn > 0.f, FString::Printf(TEXT("dealt=%.1f"), FromSpawn));
		D->Health = D->MaxHealth = 100.f;
		Place(P, Out);
		KillsBefore = P->Kills;
		Wait = 0.5f; Step = 3; return;
	}
	case 3:
	{
		if (!D) { Step = 1000; return; }
		for (int32 i = 0; i < 20 && !D->bDead; ++i) Hit(P, D, 22.f, i % 3 == 0);
		const FString Last = GS && GS->Feed.Num() ? GS->Feed.Last() : FString();
		Check(TEXT("pvp_kill"), D->bDead && P->Kills == KillsBefore + 1 && Last.Contains(TEXT("Dummy")), FString::Printf(TEXT("dead=%d kills %d->%d feed=\"%s\""), D->bDead, KillsBefore, P->Kills, *Last));
		Check(TEXT("pvp_death_marks_bag"), D->bPvPDeath, TEXT(""));
		// a PvP bag: the ore goes to whoever picks it up, the guns go back to their owner
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaBag* B = GetWorld()->SpawnActor<AXeniaBag>(AXeniaBag::StaticClass(), FTransform(P->GetActorLocation() - FVector(0, 0, 90)), SP);
		if (!B) { Check(TEXT("pvp_bag_spawn"), false, TEXT("")); Step = 4; return; }
		B->Ore[0] = 7; B->Ore[2] = 2; FXeniaGun G; G.Type = 2; G.Rarity = 3; B->Guns.Add(G); B->NumGuns = 1;
		B->Owner = D; B->OwnerName = TEXT("Dummy"); B->bPvPDrop = true;
		const AXeniaGameState* G2 = GetWorld()->GetGameState<AXeniaGameState>();
		B->ExpireAt = (G2 ? G2->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + 60.f;
		CarryBefore = P->Carry[0];
		D->CarryGuns.Reset();
		Bag = B; Wait = 2.f; Step = 4; return;
	}
	case 4:
		// v0.11: retired. Walk-over capsules (E-open since v0.10) and the shared ammo reserve (per-type ammo since v0.8)
		// are covered by the V08 and V10 tests; the checks below described the old design.
		XENIA_TLOG(LogXeniaTest7, Log, TEXT("XeniaPvPTest RETIRED pvp_bag_loot gun_swap_no_free_refill gun_swap_timed_reload gun_swap_keeps_old_mag stored_mags_saved_as_reserve gun_swap_spam_conserves_rounds (superseded; see V08/V10)"));
		if (Bag.IsValid()) Bag->Destroy();
		Step = 6; return;
	case 1004:
		Check(TEXT("pvp_bag_loot"), !Bag.IsValid() && P->Carry[0] == CarryBefore + 7 && D && D->CarryGuns.Num() == 1 && P->CarryGuns.Num() == 0,
			FString::Printf(TEXT("bag_gone=%d carry %d->%d owner_guns=%d taker_guns=%d"), !Bag.IsValid(), CarryBefore, P->Carry[0], D ? D->CarryGuns.Num() : -1, P->CarryGuns.Num()));
		{
			// magazines: rifle 10/30 with 50 in reserve
			FXeniaLoadout L = P->Loadout; L.bLootGun = false; L.Weapon = 0; P->SetLoadoutServer(L);
			P->SetAmmoState(50, 10, 100.f);
			L.Weapon = 2; P->SetLoadoutServer(L);
			Check(TEXT("gun_swap_no_free_refill"), P->MagSize() == 8 && P->Mag == 0 && P->Rounds == 50 && P->StoredMagRounds() == 10 && P->bReloading,
				FString::Printf(TEXT("dmr mag=%d/%d reserve=%d stored=%d reloading=%d"), P->Mag, P->MagSize(), P->Rounds, P->StoredMagRounds(), P->bReloading));
			Wait = P->Weapon().Reload + 0.4f;
		}
		Step = 5; return;
	case 5:
	{
		Check(TEXT("gun_swap_timed_reload"), P->Mag == 8 && P->Rounds == 42 && !P->bReloading, FString::Printf(TEXT("mag=%d reserve=%d"), P->Mag, P->Rounds));
		FXeniaLoadout L = P->Loadout; L.Weapon = 0; P->SetLoadoutServer(L);
		Check(TEXT("gun_swap_keeps_old_mag"), P->Mag == 10 && P->StoredMagRounds() == 8 && P->Rounds == 42, FString::Printf(TEXT("rifle mag=%d stored=%d reserve=%d"), P->Mag, P->StoredMagRounds(), P->Rounds));
		P->SaveAmmoLocal();
		Check(TEXT("stored_mags_saved_as_reserve"), UXeniaSave::Get()->Rounds == P->Rounds + 8, FString::Printf(TEXT("save=%d"), UXeniaSave::Get()->Rounds));
		// swapping back and forth fast never makes rounds
		const int32 Total0 = P->Mag + P->Rounds + P->StoredMagRounds();
		for (int32 i = 0; i < 6; ++i) { L.Weapon = (i % 2) ? 0 : 1; P->SetLoadoutServer(L); }
		const int32 Total1 = P->Mag + P->Rounds + P->StoredMagRounds();
		Check(TEXT("gun_swap_spam_conserves_rounds"), Total1 == Total0, FString::Printf(TEXT("%d -> %d"), Total0, Total1));
		L.Weapon = 0; P->SetLoadoutServer(L);
		Step = 6; return;
	}
	case 6:
	{
		namespace XU = XeniaUpdate;
		Check(TEXT("update_version_compare"), XU::CompareVersions(TEXT("0.7"), TEXT("v0.8")) < 0 && XU::CompareVersions(TEXT("0.7"), TEXT("v0.7")) == 0 && XU::CompareVersions(TEXT("0.10"), TEXT("v0.9")) > 0 && XU::CompareVersions(TEXT("0.7"), TEXT("v0.7.1")) < 0, TEXT(""));
		const FString J = TEXT("{\"tag_name\":\"v0.8\",\"assets\":[{\"name\":\"Xenia-v0.8.zip.sha256\",\"browser_download_url\":\"https://x/s\"},{\"name\":\"Xenia-v0.8.zip\",\"browser_download_url\":\"https://x/z\"},{\"name\":\"notes.txt\",\"browser_download_url\":\"https://x/n\"}]}");
		FString Tag, Zip, Sha; const bool bParsed = XU::ParseLatest(J, Tag, Zip, Sha);
		Check(TEXT("update_parse_release"), bParsed && Tag == TEXT("v0.8") && Zip == TEXT("https://x/z") && Sha == TEXT("https://x/s"), FString::Printf(TEXT("%s %s %s"), *Tag, *Zip, *Sha));
		FString Tag2, Zip2, Sha2;
		Check(TEXT("update_needs_checksum"), !XU::ParseLatest(TEXT("{\"tag_name\":\"v0.8\",\"assets\":[{\"name\":\"Xenia-v0.8.zip\",\"browser_download_url\":\"https://x/z\"}]}"), Tag2, Zip2, Sha2), TEXT(""));
		const FString Cmd = XU::BuildCommandLine(TEXT("v0.8"), TEXT("https://x/z"), TEXT("https://x/s"));
		Check(TEXT("update_command_line"), Cmd.Contains(TEXT("XeniaUpdate.ps1")) && Cmd.Contains(TEXT("-WaitPid")) && Cmd.Contains(TEXT("-ShaUrl \"https://x/s\"")) && Cmd.Contains(TEXT("-ExecutionPolicy Bypass")), Cmd.Left(200));
		Check(TEXT("update_off_in_tests"), XU::State() != XU::EState::Checking && XU::State() != XU::EState::Found, FString::Printf(TEXT("state=%d"), (int32)XU::State()));
		// frame rate limit
		namespace XS = XeniaSettings;
		const int32 Was = XS::FpsCapIndex();
		XS::SetFpsCapIndex(2);
		const UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		Check(TEXT("fps_cap_setting"), XS::FpsCapIndex() == 2 && XS::FpsCapValue(2) == 144 && G && FMath::IsNearlyEqual(G->GetFrameRateLimit(), 144.f) && XS::FpsCapValue(5) == 0, FString::Printf(TEXT("index=%d limit=%.0f"), XS::FpsCapIndex(), G ? G->GetFrameRateLimit() : -1.f));
		XS::SetFpsCapIndex(Was);
		// telemetry (only with -XeniaTelemetryTest: test profiles don't write by default)
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTelemetryTest")))
		{
			XeniaTelemetry::Event(TEXT("v07_test"), { { TEXT("ok"), TEXT("1") } });
			FString FileText; FFileHelper::LoadFileToString(FileText, *XeniaTelemetry::FilePath());
			Check(TEXT("telemetry_file"), FileText.Contains(TEXT("\"ev\":\"session_start\"")) && FileText.Contains(TEXT("\"ev\":\"map_ready\"")) && FileText.Contains(TEXT("\"ev\":\"v07_test\"")), FPaths::ConvertRelativePathToFull(XeniaTelemetry::FilePath()));
		}
		Step = 1000; return;
	}
	}
}
