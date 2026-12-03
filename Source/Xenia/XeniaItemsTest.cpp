#include "XeniaItemsTest.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaGameState.h"
#include "XeniaBag.h"
#include "XeniaBase.h"
#include "XeniaItems.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest8, Log, All);

AXeniaItemsTest::AXeniaItemsTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaItemsTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaItemsTest"))) return;
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM || GM->Mode == EXeniaMode::Menu) return;
	if (PC->GetWorld()->SpawnActor<AXeniaItemsTest>()) XENIA_TLOG(LogXeniaTest8, Log, TEXT("XeniaItemsTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaItemsTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaTest8, Log, TEXT("XeniaItemsTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

bool AXeniaItemsTest::Place(AActor* A, const FVector2D& XY)
{
	const AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	FVector G; if (!GM || !GM->GroundAt(XY, G)) G = FVector(XY.X, XY.Y, 200.f);
	return A->SetActorLocation(G + FVector(0, 0, 110), false, nullptr, ETeleportType::TeleportPhysics);
}

float AXeniaItemsTest::Hit(AXeniaCharacter* From, AXeniaCharacter* To, float Amount)
{
	const float Before = To->Health + To->Shield;
	FHitResult H; H.ImpactPoint = To->GetActorLocation() + FVector(0, 0, 10.f); H.Location = H.ImpactPoint;
	const FVector Dir = (To->GetActorLocation() - From->GetActorLocation()).GetSafeNormal();
	UGameplayStatics::ApplyPointDamage(To, Amount, Dir, H, From->GetController(), From, UDamageType::StaticClass());
	return Before - (To->Health + To->Shield);
}

int32 AXeniaItemsTest::CountKind(const AXeniaCharacter* C, uint8 Kind) const
{
	int32 N = 0;
	for (const FXeniaItem& It : C->Inv) if (!It.IsEmpty() && It.Kind == Kind) N += It.Count;
	return N;
}

static FString InvText(const AXeniaCharacter* C)
{
	FString S;
	for (int32 i = 0; i < C->Inv.Num(); ++i) if (!C->Inv[i].IsEmpty()) S += FString::Printf(TEXT("[%d]%s "), i, *Xenia::ItemLog(C->Inv[i]));
	return S;
}

void AXeniaItemsTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 120.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 3.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest8, Log, TEXT("XeniaItemsTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Dummy.IsValid()) Dummy->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	AXeniaCharacter* D = Dummy.Get();
	AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	const FVector2D Out(8200.f, -2600.f);   // open ground outside the safe zone

	switch (Step)
	{
	case 0:
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.8")) >= 0, Xenia::Version);
		P->StartTestItems();
		Check(TEXT("starter_kit"), P->bItems && P->Inv.Num() == Xenia::HotSlots + Xenia::BasePack && P->Inv[0].Kind == Xenia::IT_Gun && P->Inv[1].Kind == Xenia::IT_MedKit && P->Inv[1].Count == 2 && P->Inv[2].Kind == Xenia::IT_Grenade && P->Inv[0].Uid != 0, InvText(P));
		Check(TEXT("holding_gun"), P->HotSel == 0 && P->HoldingGun() && P->bHoldingGun && P->Mag == P->MagSize(), FString::Printf(TEXT("mag=%d/%d"), P->Mag, P->MagSize()));
		Check(TEXT("new_player_protected"), P->IsProtected() && P->ProtectLeft > 3500.f, FString::Printf(TEXT("left=%.0f"), P->ProtectLeft));
		Place(P, Out);
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		D = GetWorld()->SpawnActor<AXeniaCharacter>(AXeniaCharacter::StaticClass(), P->GetActorLocation() + FVector(400, 0, 0), FRotator::ZeroRotator, SP);
		if (!D) { Check(TEXT("spawn_second_player"), false, TEXT("")); Step = 1000; return; }
		D->Loadout.Name = TEXT("Dummy"); D->Loadout.Perk = 1;
		D->StartTestItems();
		Place(D, Out + FVector2D(400, 0));
		Dummy = D; Wait = 0.5f; Step = 1; return;
	}
	case 1:
	{
		if (!D) { Step = 1000; return; }
		D->MaxHealth = 100.f; D->Health = 100.f;
		const float Dealt = Hit(P, D, 22.f);
		Check(TEXT("protection_blocks_pvp_damage"), Dealt == 0.f && D->Health == 100.f, FString::Printf(TEXT("dealt=%.0f"), Dealt));
		Check(TEXT("protection_ends_when_attacking"), !P->IsProtected() && P->bProtectOff, FString::Printf(TEXT("attacker left=%.0f"), P->ProtectLeft));
		D->PlaySeconds = Xenia::ProtectSeconds + 1.f;   // the second player has played their first hour
		Wait = 0.3f; Step = 2; return;
	}
	case 2:
	{
		if (!D) { Step = 1000; return; }
		Check(TEXT("protection_runs_out"), !D->IsProtected(), FString::Printf(TEXT("left=%.0f"), D->ProtectLeft));
		D->Health = 100.f; D->Shield = Xenia::MaxShield;
		Hit(P, D, 22.f);
		Check(TEXT("shield_absorbs_first"), D->Health == 100.f && D->Shield < Xenia::MaxShield, FString::Printf(TEXT("hp=%.0f shield=%.1f"), D->Health, D->Shield));
		D->Shield = 0.f; D->Health = 100.f;
		// heals: hold the med kit, use it (3 s channel)
		P->SelectSlot(1);
		Check(TEXT("hotbar_select_heal"), P->HotSel == 1 && !P->HoldingGun() && !P->bHoldingGun && !P->CanShootNow(), FString::Printf(TEXT("sel=%d"), P->HotSel));
		P->Health = 40.f;
		P->UseHeld();
		Check(TEXT("medkit_channel_starts"), P->ItemUseT > 2.5f && P->ItemUseDur == 3.f, FString::Printf(TEXT("use=%.1f"), P->ItemUseT));
		Wait = 3.4f; Step = 3; return;
	}
	case 3:
	{
		if (!D) { Step = 1000; return; }
		Check(TEXT("medkit_heals_and_is_used"), P->Health >= 99.f && CountKind(P, Xenia::IT_MedKit) == 1, FString::Printf(TEXT("hp=%.0f medkits=%d"), P->Health, CountKind(P, Xenia::IT_MedKit)));
		// grenade: thrown from the hotbar (consumed), and a blast next to the second player hurts them
		P->SelectSlot(2);
		P->UseHeld();
		Check(TEXT("grenade_thrown"), CountKind(P, Xenia::IT_Grenade) == 0, InvText(P));
		Place(P, Out + FVector2D(-2500, 0));
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AXeniaGrenade* G = GetWorld()->SpawnActor<AXeniaGrenade>(AXeniaGrenade::StaticClass(), D->GetActorLocation() + FVector(120, 0, 0), FRotator::ZeroRotator, SP)) { G->Thrower = P; G->Vel = FVector::ZeroVector; }
		D->MaxHealth = D->Health = 400.f; HpBefore = 400.f;
		Wait = 2.6f; Step = 4; return;
	}
	case 4:
	{
		if (!D) { Step = 1000; return; }
		Check(TEXT("grenade_blast_damage"), D->Health < HpBefore - 20.f, FString::Printf(TEXT("hp=%.0f of %.0f"), D->Health, HpBefore));
		D->MaxHealth = D->Health = 100.f;
		// stacking and a full backpack
		P->SelectSlot(0);
		P->AddItem(Xenia::MakeItem(Xenia::IT_Stim, 3), TEXT("test"));
		P->AddItem(Xenia::MakeItem(Xenia::IT_Stim, 3), TEXT("test"));
		Check(TEXT("stacks_merge"), CountKind(P, Xenia::IT_Stim) == 6, InvText(P));
		int32 Added = 0;
		while (P->AddItem(Xenia::MakeItem(Xenia::IT_Cover, 2), TEXT("test")) && Added < 40) ++Added;
		Check(TEXT("backpack_full_refuses"), !P->CanAdd(Xenia::MakeItem(Xenia::IT_Cover, 1)) && Added < 40, FString::Printf(TEXT("added=%d %s"), Added, *InvText(P)));
		// a second gun with an empty magazine: switching is never a free reload, and the first gun keeps its rounds
		P->Inv[5] = Xenia::MakeStockGun(2); P->Inv[5].Uid = XeniaItems::NewUid(); P->Inv[5].Mag = 0;
		P->SetAmmoState(50, -1, 100.f);
		P->Pouch[Xenia::AM_Heavy] = 20;   // v0.10: the second gun (Longshot) takes heavy rounds from the pouch
		P->EquippedUid = 0; P->EquipSlot(0);
		P->Mag = 5;
		P->SelectSlot(5);
		Check(TEXT("item_gun_swap_no_free_refill"), P->Mag == 0 && P->bReloading && P->Inv[0].Mag == 5, FString::Printf(TEXT("mag=%d reloading=%d first=%d"), P->Mag, P->bReloading, P->Inv[0].Mag));
		P->SelectSlot(0);
		Check(TEXT("item_gun_keeps_its_mag"), P->Mag == 5 && P->Rounds == 50, FString::Printf(TEXT("mag=%d reserve=%d"), P->Mag, P->Rounds));
		Step = 5; return;
	}
	case 5:
	{
		if (!D) { Step = 1000; return; }
		// the loot capsule: everything you carry goes in it
		D->Inv[1] = Xenia::MakeItem(Xenia::IT_Shield, 3); D->Inv[1].Uid = XeniaItems::NewUid();
		D->Inv[7] = Xenia::MakeItem(Xenia::IT_Stim, 2); D->Inv[7].Uid = XeniaItems::NewUid();
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Place(P, Out);
		AXeniaBag* B = GetWorld()->SpawnActor<AXeniaBag>(AXeniaBag::StaticClass(), FTransform(P->GetActorLocation() - FVector(0, 0, 90)), SP);
		if (!B) { Check(TEXT("capsule_spawn"), false, TEXT("")); Step = 6; return; }
		D->MoveItemsToCapsule(B);
		Check(TEXT("capsule_drops_everything"), D->Inv[0].IsEmpty() && D->Inv[1].IsEmpty() && D->Inv[7].IsEmpty() && B->Items.Num() >= 4 && B->NumItems == B->Items.Num(), FString::Printf(TEXT("capsule=%d %s"), B->Items.Num(), *InvText(D)));
		B->Owner = D; B->OwnerName = TEXT("Dummy"); B->bPvPDrop = true;
		const AXeniaGameState* G2 = GetWorld()->GetGameState<AXeniaGameState>();
		B->ExpireAt = (G2 ? G2->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + 60.f;
		// make room on the taker
		for (int32 i = 3; i < P->Inv.Num(); ++i) if (i != 5) P->Inv[i] = FXeniaItem();
		HpBefore = (float)CountKind(P, Xenia::IT_Shield);
		B->TakeAll(P);   // v0.10: capsules open with E (TAKE ALL), no walk-over pickup
		Bag = B; Wait = 2.f; Step = 6; return;
	}
	case 6:
	{
		Check(TEXT("capsule_pvp_loot_to_taker"), !Bag.IsValid() && CountKind(P, Xenia::IT_Shield) >= (int32)HpBefore + 3, FString::Printf(TEXT("gone=%d %s"), !Bag.IsValid(), *InvText(P)));
		// unclaimed: it seals and goes home to the owner's Storage Crate
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaBag* B = GetWorld()->SpawnActor<AXeniaBag>(AXeniaBag::StaticClass(), FTransform(FVector(Out.X + 3000.f, Out.Y, 0.f)), SP);
		const int32 StashBefore = P->Stash.Num();
		if (B)
		{
			B->Items.Add(Xenia::MakeItem(Xenia::IT_Grenade, 2)); B->NumItems = 1; B->Ore[0] = 5;
			B->Owner = P; B->OwnerName = P->DisplayName();
			const int32 Bank0 = P->Bank[0];
			B->SealAndReturn();
			Check(TEXT("capsule_seals_home"), P->Stash.Num() == StashBefore + 1 && P->Stash.Last().Kind == Xenia::IT_Grenade && P->Bank[0] == Bank0 + 5, FString::Printf(TEXT("stash %d->%d bank %d->%d"), StashBefore, P->Stash.Num(), Bank0, P->Bank[0]));
		}
		else Check(TEXT("capsule_seals_home"), false, TEXT("spawn"));
		// stations: the crate and the bench only work standing at them
		const int32 Before = CountKind(P, Xenia::IT_Shield);
		P->DoStore(1);
		bool bOk = true;
		const FString Far = P->BenchOp(0, Xenia::IT_MedKit, 0, bOk);
		Check(TEXT("stations_need_standing_there"), CountKind(P, Xenia::IT_Shield) == Before && !bOk && (Far.Contains(TEXT("Gear Bench")) || Far.Contains(TEXT("right station"))), Far);
		// build a crate and a bench next to the player
		for (uint8 Ty : { (uint8)XeniaBase::P_Crate, (uint8)XeniaBase::P_Workbench })
		{
			const FVector At = P->GetActorLocation() + FVector(Ty == XeniaBase::P_Crate ? 250.f : -250.f, 150.f, -90.f);
			if (AXeniaPiece* Pc = GetWorld()->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), FTransform(At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn)) { Pc->Type = Ty; Pc->FinishSpawning(FTransform(At)); }
		}
		Wait = 0.3f; Step = 7; return;
	}
	case 7:
	{
		Check(TEXT("stations_built"), P->NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange) && P->NearPiece(XeniaBase::P_Workbench, XeniaBase::CraftRange), TEXT(""));
		// crate: store and take back
		const int32 Sh = CountKind(P, Xenia::IT_Shield), StashN = P->Stash.Num();
		int32 Slot = -1; for (int32 i = 1; i < P->Inv.Num(); ++i) if (P->Inv[i].Kind == Xenia::IT_Shield) { Slot = i; break; }
		if (Slot > 0) P->DoStore(Slot);
		Check(TEXT("crate_store"), Slot > 0 && CountKind(P, Xenia::IT_Shield) < Sh && P->Stash.Num() >= StashN, FString::Printf(TEXT("shield %d->%d stash %d->%d"), Sh, CountKind(P, Xenia::IT_Shield), StashN, P->Stash.Num()));
		const int32 TakeIdx = P->Stash.Num() - 1;
		const uint8 TakeKind = P->Stash.IsValidIndex(TakeIdx) ? P->Stash[TakeIdx].Kind : 0;
		const int32 HaveBefore = CountKind(P, TakeKind);
		P->DoTake(TakeIdx);
		Check(TEXT("crate_take"), TakeKind && CountKind(P, TakeKind) > HaveBefore, FString::Printf(TEXT("kind=%d %d->%d"), TakeKind, HaveBefore, CountKind(P, TakeKind)));
		// bench: craft, attachment, rarity, blueprint + restock, backpack
		for (int32 t = 0; t < 4; ++t) P->Bank[t] = 5000;
		bool bOk = false;
		const int32 Med = CountKind(P, Xenia::IT_MedKit);
		FString M = P->BenchOp(0, Xenia::IT_MedKit, 0, bOk);
		Check(TEXT("bench_craft_item"), bOk && CountKind(P, Xenia::IT_MedKit) == Med + 1 && P->Bank[0] < 5000, M);
		const int32 Mag0 = P->MagSize();
		M = P->BenchOp(2, 0, Xenia::AT_ExtMag, bOk);
		Check(TEXT("bench_attachment"), bOk && P->Inv[0].Attach == Xenia::AT_ExtMag && P->MagSize() > Mag0, FString::Printf(TEXT("%s mag %d->%d"), *M, Mag0, P->MagSize()));
		if (AXeniaBase* Bs = AXeniaBase::Get(GetWorld())) Bs->CoreTier = FMath::Max(Bs->CoreTier, 2);
		const uint8 R0 = P->Inv[0].Gun.Rarity;
		M = P->BenchOp(1, 0, 0, bOk);
		Check(TEXT("bench_rarity_up"), AXeniaBase::Get(GetWorld()) == nullptr || (bOk && P->Inv[0].Gun.Rarity == R0 + 1 && !Xenia::IsStockGun(P->Inv[0].Gun) && P->Loadout.bLootGun), FString::Printf(TEXT("%s r%d->r%d"), *M, R0, P->Inv[0].Gun.Rarity));
		M = P->BenchOp(3, 0, 0, bOk);
		Check(TEXT("bench_save_blueprint"), bOk && P->Blueprint.Num() == Xenia::HotSlots, M);
		const int32 Stims = CountKind(P, Xenia::IT_Stim);
		for (int32 i = 0; i < Xenia::HotSlots; ++i) if (P->Inv[i].Kind == Xenia::IT_Stim) P->Inv[i].Count = 1;
		M = P->Restock(bOk);
		Check(TEXT("bench_restock"), CountKind(P, Xenia::IT_Stim) == Stims, FString::Printf(TEXT("%s stims=%d want %d"), *M, CountKind(P, Xenia::IT_Stim), Stims));
		const int32 Pack = P->PackSlots;
		M = P->BenchOp(5, 0, 0, bOk);
		Check(TEXT("bench_backpack"), bOk && P->PackSlots == Pack + 2 && P->Inv.Num() == P->InvSize(), M);
		Step = 8; return;
	}
	case 8:
	{
		// anti-spam: a burst of calls gets cut off, then recovers
		P->RpcTokens = 20.f; P->RpcLastT = GetWorld()->GetRealTimeSeconds();
		int32 Ok = 0; for (int32 i = 0; i < 60; ++i) if (P->RpcGate(TEXT("test"))) ++Ok;
		Check(TEXT("rpc_rate_limit"), Ok >= 18 && Ok <= 22, FString::Printf(TEXT("allowed=%d of 60"), Ok));
		P->RpcTokens = 20.f;
		// admin commands
		const FString Name = P->DisplayName();
		const int32 Med = CountKind(P, Xenia::IT_MedKit);
		FString R = GM ? GM->RunAdmin(FString::Printf(TEXT("give %s medkit 2"), *Name)) : FString();
		Check(TEXT("admin_give"), CountKind(P, Xenia::IT_MedKit) == Med + 2 || R.Contains(TEXT("crate")), R);
		R = GM ? GM->RunAdmin(TEXT("players")) : FString();
		Check(TEXT("admin_players"), R.Contains(Name), R.Left(160));
		R = GM ? GM->RunAdmin(FString::Printf(TEXT("restore %s login"), *Name)) : FString();
		Check(TEXT("admin_restore_login"), R.StartsWith(TEXT("restored")) && P->Inv[1].Kind == Xenia::IT_MedKit && P->Inv[1].Count == 2, FString::Printf(TEXT("%s %s"), *R, *InvText(P)));
		R = GM ? GM->RunAdmin(FString::Printf(TEXT("remove %s 2"), *Name)) : FString();
		Check(TEXT("admin_remove"), R.StartsWith(TEXT("removed")) && P->Inv[1].IsEmpty(), R);
		R = GM ? GM->RunAdmin(TEXT("ban test-account-123 testing")) : FString();
		Check(TEXT("admin_ban"), R.StartsWith(TEXT("banned")), R);
		R = GM ? GM->RunAdmin(TEXT("unban test-account-123")) : FString();
		Check(TEXT("admin_unban"), R == TEXT("unbanned"), R);
		R = GM ? GM->RunAdmin(TEXT("announce Test announcement")) : FString();
		Check(TEXT("admin_announce"), R == TEXT("ok"), R);
		// the item log has a line per event
		FString Log; FFileHelper::LoadFileToString(Log, *XeniaItems::LogPath());
		Check(TEXT("item_log"), Log.Contains(TEXT("starter")) && Log.Contains(TEXT("craft")) && Log.Contains(TEXT("death_drop")) && Log.Contains(TEXT("admin_give")) && Log.Contains(TEXT("capsule")), FPaths::ConvertRelativePathToFull(XeniaItems::LogPath()));
		// attachments as pure numbers
		FXeniaWeapon W = Xenia::Weapon(0); const int32 BaseMag = W.Mag; Xenia::ApplyAttach(W, Xenia::AT_ExtMag);
		FXeniaWeapon W2 = Xenia::Weapon(0); const float K0 = W2.Kick; Xenia::ApplyAttach(W2, Xenia::AT_Grip);
		Check(TEXT("attachment_stats"), W.Mag > BaseMag && W2.Kick < K0, FString::Printf(TEXT("mag %d->%d kick %.2f->%.2f"), BaseMag, W.Mag, K0, W2.Kick));
		Step = 1000; return;
	}
	default: Step = 1000; return;
	}
}
