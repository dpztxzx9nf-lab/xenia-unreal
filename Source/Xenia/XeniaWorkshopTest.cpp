#include "XeniaWorkshopTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaWorkshop.h"
#include "XeniaSites.h"
#include "XeniaBase.h"
#include "XeniaTypes.h"
#include "XeniaItems.h"
#include "XeniaVoxels.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest20, Log, All);

AXeniaWorkshopTest::AXeniaWorkshopTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaWorkshopTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaWorkshopTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaWorkshopTest>()) XENIA_TLOG(LogXeniaTest20, Log, TEXT("XeniaWorkshopTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaWorkshopTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest20, Log, TEXT("XeniaWorkshopTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static int32 CountWorld(UWorld* W, uint8 Type, const FVector& Near, float Range)
{
	int32 N = 0;
	for (TActorIterator<AXeniaPiece> It(W); It; ++It)
		if (It->bWorld && It->Type == Type && FVector::Dist(It->GetActorLocation(), Near) < Range) ++N;
	return N;
}

void AXeniaWorkshopTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	UWorld* W = GetWorld();
	if (P && Step < 1000) P->Health = P->MaxHealth;
	if (T > 180.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;

	if (GetNetMode() == NM_Client)
	{
		if (Step == 0)
		{
			int32 Shops = 0, Mask = 0, Pieces = 0;
			for (TActorIterator<AXeniaWorkshop> It(W); It; ++It) { ++Shops; Mask |= 1 << It->Kind; }
			for (TActorIterator<AXeniaPiece> It(W); It; ++It) if (It->bWorld) ++Pieces;
			Check(TEXT("net_workshops"), Shops == 2 && Mask == 3, FString::Printf(TEXT("shops=%d mask=%d pieces=%d"), Shops, Mask, Pieces));
			Check(TEXT("net_world_pieces"), Pieces >= 6, FString::Printf(TEXT("pieces=%d"), Pieces));
			Step = 1000;
		}
	}

	if (Step == 0)
	{
		AXeniaWorkshop* Land = AXeniaWorkshop::Find(W, 0);
		AXeniaWorkshop* Town = AXeniaWorkshop::Find(W, 1);
		AXeniaSite* Gilder = AXeniaSite::Find(W, 1);
		const AXeniaBase* B = AXeniaBase::Get(W);
		Check(TEXT("two_workshops"), Land && Town, FString::Printf(TEXT("land=%d town=%d"), Land ? 1 : 0, Town ? 1 : 0));
		const AXeniaSite* Spire = AXeniaSite::Find(W, 2);   // Step 2: the first workshop is the outpost at the foot of Echo Spire
		const float SpireD = Land && Spire ? FVector::Dist2D(Land->GetActorLocation(), Spire->GetActorLocation()) : -1.f;
		Check(TEXT("outpost_at_the_spire"), SpireD > 0.f && SpireD < 4000.f, FString::Printf(TEXT("dist=%.0f"), SpireD));
		Check(TEXT("town_at_gilders"), Town && Gilder && FVector::Dist(Town->GetActorLocation(), Gilder->GetActorLocation()) < Gilder->Radius(),
			Town && Gilder ? FString::Printf(TEXT("dist=%.0f rad=%.0f"), FVector::Dist(Town->GetActorLocation(), Gilder->GetActorLocation()), Gilder->Radius()) : FString(TEXT("missing")));
		Check(TEXT("outpost_readable"), Land && Land->NumBoxes >= 10, Land ? FString::Printf(TEXT("boxes=%d"), Land->NumBoxes) : FString(TEXT("missing")));
		Check(TEXT("town_readable"), Town && Town->NumBoxes >= 10, Town ? FString::Printf(TEXT("boxes=%d"), Town->NumBoxes) : FString(TEXT("missing")));
		auto Stations = [&](AXeniaWorkshop* S, const TCHAR* Prefix)
		{
			if (!S) { Check(*FString::Printf(TEXT("%s_stations"), Prefix), false, TEXT("missing")); return; }
			const FVector At = S->GetActorLocation();
			const int32 Bench = CountWorld(W, XeniaBase::P_Workbench, At, 700.f);
			const int32 Weapon = CountWorld(W, XeniaBase::P_WeaponBench, At, 700.f);
			const int32 Crate = CountWorld(W, XeniaBase::P_Crate, At, 700.f);
			Check(*FString::Printf(TEXT("%s_bench_and_crate"), Prefix), Bench >= 1 && Crate >= 1, FString::Printf(TEXT("bench=%d crate=%d weapon=%d"), Bench, Crate, Weapon));
			Check(*FString::Printf(TEXT("%s_weapon_bench"), Prefix), Weapon >= 1, FString::Printf(TEXT("weapon=%d"), Weapon));
		};
		Stations(Land, TEXT("outpost"));
		Stations(Town, TEXT("town"));
		Check(TEXT("plot_unclaimed"), !B || !B->bClaimed, B && B->bClaimed ? TEXT("claimed") : TEXT("open"));
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 40; Wait = 0.4f; return; }
		Step = 10; Wait = 0.2f; return;
	}

	if (Step == 10)
	{
		AXeniaWorkshop* Land = AXeniaWorkshop::Find(W, 0);
		if (!Land) { Check(TEXT("outpost_gone"), false, TEXT("")); Step = 1000; return; }
		// solo tests start without the live-server item bag; turn it on like the v0.18 loot checks
		P->bItems = true;
		P->Inv.Reset();
		P->Inv.SetNum(P->InvSize());
		P->Stash.Reset();
		P->HotSel = 0;
		P->AddItem(Xenia::MakeItem(Xenia::IT_MedKit, 1), TEXT("test"));
		AXeniaPiece* Bench = Land->StationOf(XeniaBase::P_Workbench);
		const FVector At = Bench ? Bench->GetActorLocation() : Land->GetActorLocation();
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(At, 3000.f);   // far off now: bring its ground in first
		P->TeleportTo(At + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		Step = 11; Wait = 0.8f; return;
	}
	if (Step == 11)
	{
		FString Why;
		const bool bReady = P->CraftReady(Why);
		Check(TEXT("craft_ready_at_outpost"), bReady, Why);
		int32 Free = -1;
		for (int32 i = 0; i < P->Inv.Num(); ++i) if (P->Inv[i].IsEmpty()) { Free = i; break; }
		if (Free < 0)
		{
			for (int32 i = P->Inv.Num() - 1; i >= 0; --i)
				if (P->Inv[i].Kind != Xenia::IT_Gun) { P->Inv[i] = FXeniaItem(); Free = i; break; }
		}
		P->GrantOre(0, 80);
		P->GrantOre(1, 50);
		P->GrantOre(2, 20);
		int32 GunsBefore = 0, BestR = 0;
		for (const FXeniaItem& It : P->Inv) if (It.Kind == Xenia::IT_Gun) { ++GunsBefore; BestR = FMath::Max(BestR, (int32)It.Gun.Rarity); }
		P->DoCraft(0, 0, 1);   // uncommon (rarity 1) of weapon 0 — clearly better than the common starter, no plot needed
		int32 GunsAfter = 0, NewR = 0, Uncommon = 0;
		for (const FXeniaItem& It : P->Inv) if (It.Kind == Xenia::IT_Gun) { ++GunsAfter; NewR = FMath::Max(NewR, (int32)It.Gun.Rarity); if (It.Gun.Rarity >= 1) ++Uncommon; }
		Check(TEXT("craft_gun_without_plot"), GunsAfter > GunsBefore && NewR >= 1, FString::Printf(TEXT("before=%d after=%d best=%d uncommon=%d free=%d"), GunsBefore, GunsAfter, NewR, Uncommon, Free));
		P->DoCraft(1, 0, 0);   // Charged Rounds from carried/banked ore
		// stash: prefer the medkit, else any non-gun
		StoreSlot = -1;
		for (int32 i = 0; i < P->Inv.Num(); ++i)
			if (!P->Inv[i].IsEmpty() && P->Inv[i].Kind != Xenia::IT_Gun) { StoreSlot = i; break; }
		if (StoreSlot < 0)
			for (int32 i = 0; i < P->Inv.Num(); ++i) if (!P->Inv[i].IsEmpty()) { StoreSlot = i; break; }
		const int32 StashBefore = P->Stash.Num();
		if (StoreSlot >= 0) P->ServerStoreItem((uint8)StoreSlot);
		Check(TEXT("stash_at_outpost"), P->Stash.Num() > StashBefore, FString::Printf(TEXT("slot=%d before=%d after=%d"), StoreSlot, StashBefore, P->Stash.Num()));
		Step = 12; Wait = 0.3f; return;
	}
	if (Step == 12)
	{
		AXeniaWorkshop* Town = AXeniaWorkshop::Find(W, 1);
		if (!Town) { Check(TEXT("town_gone"), false, TEXT("")); Step = 1000; return; }
		AXeniaPiece* Crate = Town->StationOf(XeniaBase::P_Crate);
		const FVector At = Crate ? Crate->GetActorLocation() : Town->GetActorLocation();
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(At, 3000.f);   // far off now: bring its ground in first
		P->TeleportTo(At + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		Step = 13; Wait = 0.8f; return;
	}
	if (Step == 13)
	{
		const int32 N = P->Stash.Num();
		Check(TEXT("stash_still_there_at_town"), N >= 1, FString::Printf(TEXT("stash=%d"), N));
		const int32 InvBefore = P->Inv.FilterByPredicate([](const FXeniaItem& I) { return !I.IsEmpty(); }).Num();
		if (N >= 1) P->ServerTakeStash(0);
		const int32 InvAfter = P->Inv.FilterByPredicate([](const FXeniaItem& I) { return !I.IsEmpty(); }).Num();
		Check(TEXT("take_stash_at_town"), InvAfter > InvBefore, FString::Printf(TEXT("inv %d -> %d stash_now=%d"), InvBefore, InvAfter, P->Stash.Num()));
		// bank carried ore at this workshop
		BankBefore = P->Bank[0];
		P->Carry[0] += 12;
		Step = 14; Wait = 1.2f; return;
	}
	if (Step == 14)
	{
		Check(TEXT("deposit_at_workshop"), P->Bank[0] >= BankBefore + 12 && P->Carry[0] == 0, FString::Printf(TEXT("bank %d -> %d carry=%d"), BankBefore, P->Bank[0], P->Carry[0]));
		FString Why;
		Check(TEXT("craft_ready_at_town"), P->CraftReady(Why), Why);
		Step = 1000; return;
	}

	if (Step >= 40 && Step < 50)
	{
		const int32 i = Step - 40;
		if (i >= 2)
		{
			if (PC) { PC->SetViewTarget(P); if (PC->GetHUD()) PC->GetHUD()->bShowHUD = true; }
			if (P) P->SetActorHiddenInGame(false);
			Step = 10; Wait = 0.4f; return;
		}
		AXeniaWorkshop* S = AXeniaWorkshop::Find(W, i);
		if (!S) { ++Step; return; }
		if (!Cam)
		{
			Cam = W->SpawnActor<ACameraActor>();
			if (PC) { PC->SetViewTarget(Cam); if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false; if (P) P->SetActorHiddenInGame(true); }
		}
		const FVector At = S->GetActorLocation();
		const FVector Fwd = S->GetActorRotation().Vector();   // open front is +X local
		const FVector Eye = At + Fwd * 1600.f + FVector(0, 400.f, 520.f);
		Cam->SetActorLocationAndRotation(Eye, (At + FVector(0, 0, 160.f) - Eye).Rotation());
		Wait = 0.8f; Step = 50 + i; return;
	}
	if (Step >= 50 && Step < 60)
	{
		static const TCHAR* ShotName[2] = { TEXT("v20_landing_workshop"), TEXT("v20_town_workshop") };
		const int32 i = Step - 50;
		FScreenshotRequest::RequestScreenshot(ShotName[i], false, false);
		XENIA_TLOG(LogXeniaTest20, Log, TEXT("XeniaWorkshopTest SHOT %s"), ShotName[i]);
		Wait = 0.6f; Step = 40 + i + 1; return;
	}

	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest20, Log, TEXT("XeniaWorkshopTest DONE pass=%d fail=%d"), Pass, Fail);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		Step = 1001;
	}
}
