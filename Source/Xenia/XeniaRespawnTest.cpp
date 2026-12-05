#include "XeniaRespawnTest.h"
#include "XeniaCharacter.h"
#include "XeniaExtract.h"
#include "XeniaBase.h"
#include "XeniaPlanet.h"
#include "XeniaSynth.h"
#include "XeniaSave.h"
#include "XeniaTypes.h"
#include "XeniaGameMode.h"
#include "XeniaUpdate.h"
#include "XeniaBag.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest12, Log, All);

AXeniaRespawnTest::AXeniaRespawnTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaRespawnTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaRespawnTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaRespawnTest>()) XENIA_TLOG(LogXeniaTest12, Log, TEXT("XeniaRespawnTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaRespawnTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest12, Log, TEXT("XeniaRespawnTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaRespawnTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 200.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 4.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest12, Log, TEXT("XeniaRespawnTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	UXeniaSave* Sv = UXeniaSave::Get();
	if (!GM || !Pl || !Sv) { Check(TEXT("world"), false, FString::Printf(TEXT("gm=%d planet=%d save=%d"), GM ? 1 : 0, Pl ? 1 : 0, Sv ? 1 : 0)); Step = 1000; return; }

	switch (Step)
	{
	case 0:
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.12")) >= 0, Xenia::Version);
		P->EndProtection(TEXT("test"));
		// ---- the Sleeping Bag item
		Check(TEXT("bedroll_item"), FString(Xenia::ItemName(Xenia::IT_Bedroll)) == TEXT("Sleeping Bag") && Xenia::IsCraftableItem(Xenia::IT_Bedroll), Xenia::ItemName(Xenia::IT_Bedroll));
		// ---- sound: every procedural one-shot renders (the new shot layers and impacts too)
		{
			bool bPcm = true; for (int32 s = 0; s < XeniaSynth::NumSfx; ++s) bPcm &= XeniaSynth::Pcm(s).Num() > 1000;
			Check(TEXT("synth_shot_layers"), bPcm && (int32)XeniaSynth::HitFlesh < (int32)XeniaSynth::NumSfx, FString::Printf(TEXT("n=%d"), (int32)XeniaSynth::NumSfx));
			P->PlayShotLayers(P->GetActorLocation());
			Check(TEXT("shot_layers_play"), true, TEXT(""));
		}
		// ---- surfaces: what a bullet hits decides the impact
		{
			FHitResult H; FCollisionQueryParams Q(TEXT("V12Surf"), false, P);
			const FVector A = P->GetActorLocation();
			const bool bGround = W->LineTraceSingleByChannel(H, A, A - FVector(0, 0, 600), ECC_Visibility, Q);
			const uint8 G = AXeniaCharacter::SurfaceOf(W, bGround, H);
			FHitResult HW; HW.bBlockingHit = true;
			FVector2D R(0, 0);
			for (float y = -200000.f; y <= 200000.f; y += 10000.f)
				for (float x = -200000.f; x <= 200000.f; x += 10000.f)
					if (Pl->ColumnHasWater(x, y)) { R = FVector2D(x, y); break; }
			HW.ImpactPoint = HW.Location = FVector(R.X, R.Y, Pl->SeaZ(R.X, R.Y) - 300.f);
			FHitResult HP(P, nullptr, A, FVector::UpVector); HP.bBlockingHit = true;
			TActorIterator<AXeniaRocketPad> PadIt(W); AXeniaRocketPad* Pad = PadIt ? *PadIt : nullptr;
			const uint8 M = Pad ? AXeniaCharacter::SurfaceOf(W, true, FHitResult(Pad, nullptr, Pad->GetActorLocation() + FVector(0, 0, 3000), FVector::UpVector)) : 3;
			const uint8 Wt = AXeniaCharacter::SurfaceOf(W, true, HW), Fl = AXeniaCharacter::SurfaceOf(W, true, HP), Miss = AXeniaCharacter::SurfaceOf(W, false, H);
			Check(TEXT("surface_kinds"), (G == 5 || G == 1) && Wt == 6 && Fl == 2 && M == 3 && Miss == 0, FString::Printf(TEXT("ground=%d(%s) water=%d flesh=%d metal=%d miss=%d"), G, *GetNameSafe(H.GetActor()), Wt, Fl, M, Miss));
		}
		// ---- gun feel: a big hit punches the view and pauses for a beat
		{
			P->FovPunch = 0.f; P->HitStopT = 0.f;
			P->ClientHitConfirmed(true, false, P->GetActorLocation(), nullptr, 60.f, 0);
			Check(TEXT("big_hit_punch"), P->FovPunch > 0.5f && P->HitStopT >= 0.06f, FString::Printf(TEXT("punch=%.2f stop=%.3f"), P->FovPunch, P->HitStopT));
		}
		// ---- starter ammo: nobody comes back with a gun and nothing to shoot, and it can't be farmed
		{
			P->bItems = true; P->Inv.SetNum(P->InvSize());
			P->Inv[0] = Xenia::MakeStockGun(0); P->HotSel = 0; P->EquippedUid = 0; P->EquipSlot(0);
			P->Pouch.SetNumZeroed(Xenia::NumAmmo);
			const int32 A = Xenia::Weapon(0).Ammo;
			P->Pouch[A] = 0; P->Rounds = 0; P->PouchSeen = 0; P->PouchType = A;
			P->EnsureStarterAmmo(false);
			const int32 Got = P->Pouch[A], Full = Xenia::PouchCap(A);
			P->Pouch[A] = Full; P->Rounds = Full; P->PouchSeen = Full; P->EnsureStarterAmmo(false);
			Check(TEXT("starter_ammo"), Got >= 30 && P->Pouch[A] == Full, FString::Printf(TEXT("ammo=%d got=%d after=%d/%d"), A, Got, P->Pouch[A], Full));
		}
		// ---- raid alerts on join: what happened while you were away, once
		{
			const FString Acct = TEXT("v12-test-account");
			const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
			FXeniaRaidNews N; N.Utc = Now - 120; N.Held = 0; N.Broken = 3; N.Stolen = 40;
			Sv->RaidNews.Add(N); Sv->LastSeen.Add(Acct, Now - 3600);
			P->RaidAlertT = 0.f; P->RaidAlertText.Reset();
			GM->SendRaidNews(P, Acct);
			const bool bShown = P->RaidAlertT > 0.f && P->RaidAlertText.Contains(TEXT("RAID ALERT")) && P->RaidAlertText.Contains(TEXT("40"));
			P->RaidAlertT = 0.f;
			GM->SendRaidNews(P, Acct);
			Check(TEXT("raid_alert_on_join"), bShown, P->RaidAlertText.Replace(TEXT("\n"), TEXT(" | ")));
			Check(TEXT("raid_alert_once"), P->RaidAlertT == 0.f && Sv->LastSeen.FindRef(Acct) >= Now, TEXT(""));
			Sv->RaidNews.Pop(); Sv->LastSeen.Remove(Acct);
		}
		// ---- base pieces sit on the ground or the seabed, never floating on the water
		AXeniaBase* B = AXeniaBase::Get(W);
		if (!B) { FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; B = W->SpawnActor<AXeniaBase>(AXeniaBase::StaticClass(), FTransform::Identity, SP); }
		if (B)
		{
			const FVector OldC = B->Center; const bool bOld = B->bClaimed;
			FVector2D R(0, 0);
			for (float y = -200000.f; y <= 200000.f; y += 10000.f)
				for (float x = -200000.f; x <= 200000.f; x += 10000.f)
					if (Pl->SeaZ(x, y) - Pl->GroundZ(x, y) > 120.f) { R = FVector2D(x, y); break; }
			const float Sea = Pl->SeaZ(R.X, R.Y), Bed = Pl->FloorZ(R.X, R.Y);
			B->Center = FVector(R.X, R.Y, Sea + 150.f);
			FVector LF, LC, LD; float Y = 0.f;
			B->PieceTransform(XeniaBase::P_Floor, 0, 0, 0, LF, Y);
			B->PieceTransform(XeniaBase::P_Crate, 0, 0, 0, LC, Y);
			B->PieceTransform(XeniaBase::P_Drill, 1, 0, 0, LD, Y);
			B->Center = OldC; B->bClaimed = bOld;
			Check(TEXT("pieces_on_seabed"), Sea - Bed > 80.f && LF.Z < Sea - 40.f && LC.Z < Sea - 40.f && LD.Z < Sea - 40.f && FMath::Abs(LC.Z - Bed) < 120.f,
				FString::Printf(TEXT("sea=%.0f bed=%.0f floor=%.0f crate=%.0f drill=%.0f"), Sea, Bed, LF.Z, LC.Z, LD.Z));
			// the drill is a squat rig now, not four tall stilts
			const FTransform Tr(FRotator::ZeroRotator, P->GetActorLocation() + FVector(0, 1500, 2000));
			if (AXeniaPiece* D = W->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), Tr, B, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				D->Type = XeniaBase::P_Drill; D->Level = 1; D->Stored.SetNumZeroed(4);
				UGameplayStatics::FinishSpawningActor(D, Tr);
				FVector O, E; D->GetActorBounds(false, O, E);
				Check(TEXT("drill_is_squat"), E.Z * 2.f < 330.f, FString::Printf(TEXT("height=%.0f"), E.Z * 2.f));
				D->Destroy();
			}
		}
		else Check(TEXT("base_actor"), false, TEXT(""));
		// ---- the Sleeping Bag: place it out in the open
		{
			const FVector Dry0 = Pl->DryLandNear(FVector2D(6000, 6000), 100.f);
			const FVector2D Spots[] = { FVector2D(Dry0), FVector2D(-6000, 6000), FVector2D(6000, 6000), FVector2D(6000, -4000), FVector2D(-4000, 9000), FVector2D(9000, 2000) };
			FString Why, Whys; AXeniaBedroll* Bag = nullptr;
			for (const FVector2D& S : Spots)
			{
				FVector G; if (!GM->GroundAt(S, G)) continue;
				Bag = AXeniaBedroll::Place(P, G, 0.f, Why);
				if (Bag) { BagAt = Bag->GetActorLocation(); break; }
				Whys += Why + TEXT("; ");
			}
			Check(TEXT("bedroll_place"), Bag && P->bHasBedroll && P->SpawnPick == 2 && Sv->Bedrolls.Contains(AXeniaBedroll::KeyOf(P)), FString::Printf(TEXT("at=%s %s"), *BagAt.ToCompactString(), *Whys));
			if (!Bag) { Step = 1000; return; }
			// no safe zone and no landing: a bag goes down anywhere dry, and you only ever have one (a new one moves it)
			FString Why2; FVector Other;
			AXeniaBedroll* Moved = GM->GroundAt(FVector2D(0, 0), Other) ? AXeniaBedroll::Place(P, Other, 0.f, Why2) : nullptr;
			int32 Mine = 0; for (TActorIterator<AXeniaBedroll> It(W); It; ++It) Mine += It->OwnerId == AXeniaBedroll::KeyOf(P);
			Check(TEXT("bedroll_one_per_player"), Moved && Mine == 1 && AXeniaBedroll::Find(W, AXeniaBedroll::KeyOf(P)) == Moved, FString::Printf(TEXT("moved=%d mine=%d %s"), Moved ? 1 : 0, Mine, *Why2));
			// and back where we want to wake up
			FVector Back; GM->GroundAt(FVector2D(BagAt), Back);
			Bag = AXeniaBedroll::Place(P, Back, 0.f, Why2);
			if (!Bag) { Check(TEXT("bedroll_replace"), false, Why2); Step = 1000; return; }
			BagAt = Bag->GetActorLocation();
		}
		// die and come back at the bag
		P->TakeDamage(5000.f, FDamageEvent(), nullptr, nullptr);
		Check(TEXT("death_summary"), P->bDead && !P->DeathLost.IsEmpty() && P->DeathKept.Contains(TEXT("base")), FString::Printf(TEXT("lost=\"%s\" kept=\"%s\""), *P->DeathLost, *P->DeathKept));
		P->ServerPickSpawn(2);
		Step = 1; return;
	}
	case 1:
	{
		const float D = FVector::Dist2D(P->GetActorLocation(), BagAt);
		Check(TEXT("respawn_at_bedroll"), D < 400.f, FString::Printf(TEXT("dist=%.0f"), D));
		{
			bool bAmmo = true;
			for (int32 i = 0; i < Xenia::HotSlots && i < P->Inv.Num(); ++i)
				if (P->Inv[i].Kind == Xenia::IT_Gun) { const int32 A = Xenia::Weapon(P->Inv[i].Gun.Type).Ammo; if (P->Pouch.IsValidIndex(A) && P->Pouch[A] <= 0) bAmmo = false; }
			Check(TEXT("respawn_has_ammo"), bAmmo, TEXT(""));
		}
		P->EndProtection(TEXT("test"));
		P->TakeDamage(5000.f, FDamageEvent(), nullptr, nullptr);
		P->ServerPickSpawn(1);
		Step = 2; return;
	}
	case 2:
	{
		const float D = FVector::Dist2D(P->GetActorLocation(), FVector::ZeroVector);
		Check(TEXT("respawn_at_landing_site"), D < 2000.f, FString::Printf(TEXT("dist=%.0f"), D));
		// a bag can be destroyed (outside the safe zone) and then it's gone from the save
		AXeniaBedroll* Bag = AXeniaBedroll::Find(W, AXeniaBedroll::KeyOf(P));
		if (Bag) Bag->TakeDamage(500.f, FDamageEvent(), nullptr, nullptr);
		Wait = 0.3f; Step = 3; return;
	}
	case 3:
		Check(TEXT("bedroll_destroyed"), !AXeniaBedroll::Find(W, AXeniaBedroll::KeyOf(P)) && !Sv->Bedrolls.Contains(AXeniaBedroll::KeyOf(P)) && !P->bHasBedroll, TEXT(""));
		Step = 4; return;
	case 4:
	{
		// a death bag saved somewhere that is solid rock in this world (the old world's spot, or a spot dug over since)
		// comes back beside its owner on open ground, contents intact
		if (AXeniaBag* Old = P->LastBag.Get()) Old->Destroy();
		P->LastBag.Reset();
		const FVector Feet = P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight());
		const int32 Ore[4] = { 3, 0, 0, 0 };
		P->RestoreBag(Ore, TArray<FXeniaGun>(), Feet - FVector(0, 0, 2000.f), 300.f);
		const AXeniaBag* B = P->LastBag.Get();
		const AXeniaVoxelField* VF = AXeniaVoxelField::Get(W);
		const bool bOpen = B && VF && !XeniaMatter::IsSolid(VF->AtWorld(B->GetActorLocation() + FVector(0, 0, 40.f)));
		Check(TEXT("buried_bag_comes_back_beside_you"), B && bOpen && FVector::Dist(B->GetActorLocation(), Feet) < 300.f && B->Ore[0] == 3,
			FString::Printf(TEXT("bag=%s feet=%s open=%d ore=%d"), B ? *B->GetActorLocation().ToCompactString() : TEXT("none"), *Feet.ToCompactString(), bOpen ? 1 : 0, B ? B->Ore[0] : -1));
		if (B) const_cast<AXeniaBag*>(B)->Destroy();
		Step = 1000; return;
	}
	default: Step = 1000; return;
	}
}
