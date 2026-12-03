#include "XeniaGuardsTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaRattler.h"
#include "XeniaSites.h"
#include "XeniaTypes.h"
#include "XeniaLoot.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "Engine/DamageEvents.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest19, Log, All);

AXeniaGuardsTest::AXeniaGuardsTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaGuardsTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaGuardsTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaGuardsTest>()) XENIA_TLOG(LogXeniaTest19, Log, TEXT("XeniaGuardsTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaGuardsTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest19, Log, TEXT("XeniaGuardsTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static int32 CountPosted(UWorld* W, int32 K)
{
	int32 N = 0;
	for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (It->SiteKind == K && It->Health > 0.f) ++N;
	return N;
}

static int32 CountChasing(UWorld* W, int32 K)
{
	int32 N = 0;
	for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (It->SiteKind == K && It->Health > 0.f && (It->bChasing || It->bAggro)) ++N;
	return N;
}

void AXeniaGuardsTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	UWorld* W = GetWorld();
	if (P && Step < 1000) P->Health = P->MaxHealth;
	if (T > 300.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d site=%d phase=%d"), Step, SiteI, Phase)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;

	if (GetNetMode() == NM_Client)
	{
		if (Step == 0)
		{
			int32 Sites = 0, Guarded = 0, Mask = 0;
			for (TActorIterator<AXeniaSite> It(W); It; ++It) { ++Sites; if (It->LiveGuards > 0) { ++Guarded; Mask |= 1 << It->Kind; } }
			Check(TEXT("net_sites_guarded"), Sites == 3 && Guarded == 3 && Mask == 7, FString::Printf(TEXT("sites=%d guarded=%d mask=%d"), Sites, Guarded, Mask));
			Step = 1000;
		}
	}

	if (Step == 0)
	{
		AXeniaSite* S[3] = { AXeniaSite::Find(W, 0), AXeniaSite::Find(W, 1), AXeniaSite::Find(W, 2) };
		Check(TEXT("three_sites"), S[0] && S[1] && S[2], TEXT(""));
		const int32 Want[3] = { 2, 4, 2 };
		static const TCHAR* Names[3] = { TEXT("guards_at_marigold"), TEXT("guards_at_town"), TEXT("guards_at_spire") };
		for (int32 k = 0; k < 3; ++k)
		{
			const int32 N = CountPosted(W, k);
			const int32 Live = S[k] ? S[k]->LiveGuards : 0;
			Check(Names[k], N >= Want[k], FString::Printf(TEXT("n=%d live=%d"), N, Live));
			Check(*FString::Printf(TEXT("%s_live_guards"), Names[k]), S[k] && Live >= Want[k], FString::Printf(TEXT("live=%d n=%d"), Live, N));
		}
		int32 InSafe = 0, Posted = 0;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It)
			if (It->IsPosted()) { ++Posted; if (Xenia::InSafeZone(It->GetActorLocation())) ++InSafe; }
		Check(TEXT("no_guard_in_safe_zone"), InSafe == 0 && Posted >= 8, FString::Printf(TEXT("in_safe=%d posted=%d"), InSafe, Posted));
		// shots first, while the guards are still standing
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 40; Wait = 0.4f; return; }
		SiteI = 0; Phase = 0; PhaseT = 0.f; Step = 10; Wait = 0.3f; return;
	}

	if (Step == 10)
	{
		AXeniaSite* S = AXeniaSite::Find(W, SiteI);
		if (!S) { Check(TEXT("site_missing"), false, FString::Printf(TEXT("kind=%d"), SiteI)); Step = 1000; return; }
		const FVector C = S->GetActorLocation();
		const float Rad = S->Radius();
		PhaseT += Dt;
		auto FailSite = [&](const TCHAR* Why) { Check(*FString::Printf(TEXT("site%d_%s"), SiteI, Why), false, FString::Printf(TEXT("t=%.1f at=%s"), PhaseT, *P->GetActorLocation().ToCompactString())); Phase = 9; };
		if (Phase == 0)
		{
			// stand well outside the place: the posted pack should not be chasing yet
			const FVector Away = C + FVector(Rad + 4500.f, 0, 200.f);
			P->TeleportTo(FVector(Away.X, Away.Y, C.Z + 200.f), FRotator::ZeroRotator, false, true);
			Phase = 1; PhaseT = 0.f; Wait = 1.4f; return;
		}
		if (Phase == 1)
		{
			const int32 Ch = CountChasing(W, SiteI);
			Check(*FString::Printf(TEXT("site%d_quiet_from_afar"), SiteI), Ch == 0, FString::Printf(TEXT("chasing=%d"), Ch));
			// step just inside the discovery radius
			const FVector In = C + FVector(FMath::Min(Rad * 0.45f, 1400.f), 0, 120.f);
			P->TeleportTo(FVector(In.X, In.Y, C.Z + 120.f), (C - In).Rotation(), false, true);
			Phase = 2; PhaseT = 0.f; Wait = 1.6f; return;
		}
		if (Phase == 2)
		{
			const int32 Ch = CountChasing(W, SiteI);
			const bool Found = S->HasFound(P);
			Check(*FString::Printf(TEXT("site%d_aggro_on_enter"), SiteI), Ch >= 1, FString::Printf(TEXT("chasing=%d found=%d"), Ch, Found ? 1 : 0));
			Check(*FString::Printf(TEXT("site%d_discovered"), SiteI), Found, TEXT(""));
			// fight: drop every posted guard here
			FDamageEvent Ev;
			for (TActorIterator<AXeniaRattler> It(W); It; ++It)
				if (It->SiteKind == SiteI && It->Health > 0.f) It->TakeDamage(9999.f, Ev, PC, P);
			Phase = 3; PhaseT = 0.f; Wait = 0.8f; return;
		}
		if (Phase == 3)
		{
			const int32 Left = CountPosted(W, SiteI);
			Check(*FString::Printf(TEXT("site%d_cleared"), SiteI), Left == 0 && S->LiveGuards == 0, FString::Printf(TEXT("left=%d live=%d"), Left, S->LiveGuards));
			// walk onto a loot pile (local origin-ish, plus a known drop)
			const FVector LootAt = S->GetActorTransform().TransformPosition(SiteI == 0 ? FVector(-1500.f, 0, 200.f) : (SiteI == 1 ? FVector(200.f, 0, 80.f) : FVector(-650.f, -1350.f, 160.f)));
			P->TeleportTo(LootAt + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
			Phase = 4; PhaseT = 0.f; Wait = 1.4f; return;
		}
		if (Phase == 4)
		{
			int32 Bag = 0;
			if (P) for (const FXeniaItem& It : P->Inv) Bag += It.Count;
			Check(*FString::Printf(TEXT("site%d_loot_after_fight"), SiteI), Bag > 0 || S->LootCount() > 0, FString::Printf(TEXT("bag=%d left=%d"), Bag, S->LootCount()));
			++SiteI; Phase = 0; PhaseT = 0.f; Wait = 0.3f;
			if (SiteI >= 3) { Step = 20; }
			return;
		}
		if (PhaseT > 12.f) FailSite(TEXT("timeout"));
		if (Phase == 9) { ++SiteI; Phase = 0; PhaseT = 0.f; if (SiteI >= 3) Step = 20; Wait = 0.2f; }
		return;
	}

	if (Step == 20)
	{
		// after the Spire fight, stand in the spawn safe zone and make sure no leftover posted guard (there should be none) would hunt you
		P->TeleportTo(FVector(0, 0, 120.f), FRotator::ZeroRotator, false, true);
		Wait = 1.0f; Step = 21; return;
	}
	if (Step == 21)
	{
		int32 Hunt = 0;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It)
			if (It->IsPosted() && It->Health > 0.f && It->bChasing && Xenia::InSafeZone(P->GetActorLocation())) ++Hunt;
		Check(TEXT("guards_ignore_safe_zone"), Hunt == 0, FString::Printf(TEXT("hunting=%d"), Hunt));
		Step = 1000; return;
	}

	if (Step >= 40 && Step < 50)
	{
		static const int32 ShotKind[3] = { 0, 1, 2 };
		static const TCHAR* ShotName[3] = { TEXT("v19_marigold_guards"), TEXT("v19_town_guards"), TEXT("v19_spire_guards") };
		const int32 i = Step - 40;
		if (i >= 3)
		{
			if (PC) { PC->SetViewTarget(P); if (PC->GetHUD()) PC->GetHUD()->bShowHUD = true; }
			if (P) P->SetActorHiddenInGame(false);
			SiteI = 0; Phase = 0; PhaseT = 0.f; Step = 10; Wait = 0.4f; return;
		}
		AXeniaSite* S = AXeniaSite::Find(W, ShotKind[i]);
		if (!S) { ++Step; return; }
		if (!Cam)
		{
			Cam = W->SpawnActor<ACameraActor>();
			if (PC) { PC->SetViewTarget(Cam); if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false; if (P) P->SetActorHiddenInGame(true); }
		}
		const FVector At = S->GetActorLocation();
		const FVector Eye = At + FVector(2200.f, -2600.f, 900.f);
		Cam->SetActorLocationAndRotation(Eye, (At + FVector(0, 0, 200.f) - Eye).Rotation());
		Wait = 0.8f; Step = 50 + i; return;
	}
	if (Step >= 50 && Step < 60)
	{
		static const TCHAR* ShotName[3] = { TEXT("v19_marigold_guards"), TEXT("v19_town_guards"), TEXT("v19_spire_guards") };
		const int32 i = Step - 50;
		FScreenshotRequest::RequestScreenshot(ShotName[i], false, false);
		XENIA_TLOG(LogXeniaTest19, Log, TEXT("XeniaGuardsTest SHOT %s"), ShotName[i]);
		Wait = 0.6f; Step = 40 + i + 1; return;
	}

	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest19, Log, TEXT("XeniaGuardsTest DONE pass=%d fail=%d"), Pass, Fail);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		Step = 1001;
	}
}
