#include "XeniaSeaLifeTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaGameMode.h"
#include "XeniaPlanet.h"
#include "XeniaBuggy.h"
#include "XeniaWildlife.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest17, Log, All);

AXeniaSeaLifeTest::AXeniaSeaLifeTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaSeaLifeTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaSeaLifeTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaSeaLifeTest>()) XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaSeaLifeTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static float WaterRun(UWorld* W, const AXeniaPlanet* Pl, const FVector& From, float Yaw, float Max)
{
	const FVector Dir = FRotator(0, Yaw, 0).Vector();
	// v0.23: a clear lane for the dart too: nothing at hull height (wreck, pier post, new ground)
	{
		const float Sea0 = Pl->SeaZ(From.X, From.Y);
		const FVector A(From.X, From.Y, Sea0 + 40.f);
		FHitResult OH; FCollisionQueryParams OQ(TEXT("V17Obst"), false);
		FCollisionObjectQueryParams OO; OO.AddObjectTypesToQuery(ECC_WorldStatic); OO.AddObjectTypesToQuery(ECC_WorldDynamic);
		if (W->SweepSingleByObjectType(OH, A + Dir * 300.f, A + Dir * Max, FQuat::Identity, OO, FCollisionShape::MakeSphere(110.f), OQ) && !OH.bStartPenetrating)
			Max = FMath::Min(Max, 300.f + OH.Distance - 200.f);
	}
	for (float D = 200.f; D <= Max; D += 200.f)
	{
		const FVector P = From + Dir * D;
		const float Sea = Pl->SeaZ(P.X, P.Y);
		float Floor = Pl->LandZ(P.X, P.Y);
		FHitResult GH; FCollisionQueryParams Q(TEXT("V17Run"), false);
		if (W->LineTraceSingleByObjectType(GH, FVector(P.X, P.Y, Sea + 90.f), FVector(P.X, P.Y, Sea - 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !GH.bStartPenetrating) Floor = GH.ImpactPoint.Z;
		if (Pl->WaterDepthAt(FVector(P.X, P.Y, Floor)) < 90.f) return D - 200.f;
	}
	return Max;
}

static AXeniaBuggy* Nearest(UWorld* W, uint8 Craft, const FVector& To)
{
	AXeniaBuggy* B = nullptr;
	for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->Craft == Craft && (!B || FVector::Dist(It->GetActorLocation(), To) < FVector::Dist(B->GetActorLocation(), To))) B = *It;
	return B;
}

static AXeniaCreature* NearestSpecies(UWorld* W, EXeniaSpecies S, const FVector& To, const AActor* Not = nullptr, bool bAlive = true, float MinDist = 0.f)
{
	AXeniaCreature* Best = nullptr;
	for (TActorIterator<AXeniaCreature> It(W); It; ++It)
	{
		if (It->Species != S || *It == Not || (bAlive && It->bDead)) continue;
		const float D = FVector::Dist(It->GetActorLocation(), To);
		if (D < MinDist) continue;
		if (!Best || D < FVector::Dist(Best->GetActorLocation(), To)) Best = *It;
	}
	return Best;
}

static int32 SeaCountKind(const AXeniaCharacter* P, int32 K) { int32 N = 0; for (const FXeniaItem& It : P->Inv) if (It.Kind == K) N += It.Count; return N; }

void AXeniaSeaLifeTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (Seq.Tick(Dt)) return;   // v0.21: a driving sequence is running in real time
	if (FMath::FloorToInt(T / 3.f) != FMath::FloorToInt((T - Dt) / 3.f)) Xenia::TestFileLog(FString::Printf(TEXT("XeniaSeaLifeTest tick T=%.0f step=%d"), T, Step));
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (Step >= 44 && Step <= 46 && Cam && Boat.IsValid())
	{
		const AXeniaBuggy* Bt = Boat.Get(); const FVector C = Bt->GetActorLocation(), F = Bt->GetActorForwardVector(), R = Bt->GetActorRightVector();
		const FVector From = C - F * 850.f + R * 240.f + FVector(0, 0, 330.f);
		Cam->SetActorLocationAndRotation(From, (C + F * 250.f + FVector(0, 0, 60.f) - From).Rotation());
	}
	if (T > 240.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		AXeniaBuggy::TestThrottle = 0.f;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;
	auto Sea = [&](const FVector& L) { return Pl->SeaZ(L.X, L.Y); };
	auto SetCam = [&](const FVector& From, const FVector& At, float Fov)
	{
		if (!Cam)
		{
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
			if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
			Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
			Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
			if (PC) PC->SetViewTarget(Cam);
		}
		Cam->SetActorLocationAndRotation(From, (At - From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(Fov);
	};

	// ---- as a network client: the sea's creatures and the darts replicate with bodies; board a dart and drive it; the server agrees
	if (Step == 0 && GetNetMode() == NM_Client) { Step = 100; return; }
	if (Step == 100)
	{
		int32 Sea17 = 0, Built = 0, Darts = 0, DBuilt = 0;
		for (TActorIterator<AXeniaCreature> It(W); It; ++It) if (It->IsSea()) { ++Sea17; Built += It->GetComponents().Num() > 6; }
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->IsDart()) { ++Darts; DBuilt += It->GetComponents().Num() > 10; }
		Check(TEXT("net_sea_life_replicated"), Sea17 >= 10 && Built == Sea17, FString::Printf(TEXT("sea=%d built=%d"), Sea17, Built));
		Check(TEXT("net_darts_replicated"), Darts >= 1 && DBuilt == Darts, FString::Printf(TEXT("darts=%d built=%d"), Darts, DBuilt));
		AXeniaBuggy* B = Nearest(W, 2, P->GetActorLocation());
		if (!B) { Step = 1000; return; }
		Boat = B;
		P->ServerTestTeleport(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80));
		P->ServerBuggyUse(B);   // same tick, ordered RPCs: board before the swimmer sinks in a deep lagoon
		Step = 102; Wait = 1.5f; return;
	}
	if (Step == 101) { if (AXeniaBuggy* B = Boat.Get()) P->ServerBuggyUse(B); Step = 102; Wait = 1.5f; return; }
	if (Step == 102)
	{
		AXeniaBuggy* B = Boat.Get();
		Check(TEXT("net_board_dart"), B && P->Vehicle == B && B->Driver == P && B->IsDart(), FString::Printf(TEXT("vehicle=%d dart=%d dist=%.0f dead=%d pz=%.0f bz=%.0f"), B && P->Vehicle == B, B && B->IsDart(), B ? FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) : -1.f, P->bDead, P->GetActorLocation().Z, B ? B->GetActorLocation().Z : 0.f));
		if (!B || P->Vehicle != B) { Step = 1000; return; }
		{ float By = 0.f, Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = WaterRun(W, Pl, B->GetActorLocation(), k * 30.f, 12000.f); if (R > Br) { Br = R; By = k * 30.f; } } B->SetActorRotation(FRotator(0, By, 0)); }
		NetStart = B->GetActorLocation();
		AXeniaBuggy::TestThrottle = 1.f;
		Step = 103; Wait = 3.5f; return;
	}
	if (Step == 103)
	{
		AXeniaBuggy* B = Boat.Get();
		AXeniaBuggy::TestThrottle = 0.f;
		if (!B) { Step = 1000; return; }
		const float Moved = FVector::Dist2D(NetStart, B->GetActorLocation());
		Check(TEXT("net_dart_drives"), Moved > 3500.f && B->SpeedKmh() > 90.f, FString::Printf(TEXT("moved_m=%.1f kmh=%.0f"), Moved / 100.f, B->SpeedKmh()));
		Step = 104; Wait = 2.f; return;
	}
	if (Step == 104)
	{
		AXeniaBuggy* B = Boat.Get();
		if (!B) { Step = 1000; return; }
		P->ServerBuggyUse(nullptr);
		Step = 105; Wait = 2.5f; return;
	}
	if (Step == 105)
	{
		AXeniaBuggy* B = Boat.Get();
		if (!B) { Step = 1000; return; }
		const float Drift = FVector::Dist2D(NetStart, B->GetActorLocation());
		Check(TEXT("net_dart_exit"), !P->Vehicle && P->GetAttachParentActor() == nullptr, FString::Printf(TEXT("vehicle=%d drift=%.0f"), P->Vehicle != nullptr, Drift));
		Step = 1000; return;
	}

	// ---- 1. the sea has life
	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.17")) >= 0, Xenia::Version);
		FString Per; bool bEvery = true;
		for (int32 s = 0; s < (int32)EXeniaSpecies::Num; ++s) { const int32 N = AXeniaWildlife::CountAlive(W, s); bEvery &= N > 0; Per += FString::Printf(TEXT("%s=%d "), XeniaWild::Name((EXeniaSpecies)s), N); }
		Check(TEXT("every_species_alive"), bEvery, Per);
		int32 Sea17 = 0, Wet = 0, AtSurface = 0, Jaws = 0, Rays = 0, Fins = 0;
		for (TActorIterator<AXeniaCreature> It(W); It; ++It)
		{
			if (!It->IsSea()) continue;
			++Sea17;
			const FVector L = It->GetActorLocation();
			float Floor = Pl->LandZ(L.X, L.Y);
			{ FHitResult GH; FCollisionQueryParams Q(TEXT("V17Floor"), false, *It); if (W->LineTraceSingleByObjectType(GH, FVector(L.X, L.Y, Sea(L) + 90.f), FVector(L.X, L.Y, Sea(L) - 4000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !GH.bStartPenetrating && !(GH.GetComponent() && GH.GetComponent()->ComponentHasTag(TEXT("XeniaFlora")))) Floor = GH.ImpactPoint.Z; }
			Floor = FMath::Max(Floor, Pl->GroundZ(L.X, L.Y) - 80.f);   // a drowned tree or reed is not the sea floor
			const float Dp = Pl->WaterDepthAt(FVector(L.X, L.Y, Floor));
			Wet += Dp > 60.f;
			if (Dp <= 60.f) XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest INFO dry %s at=%s depth=%.0f floor=%.0f ground=%.0f sea=%.0f"), XeniaWild::Name(It->Species), *L.ToCompactString(), Dp, Floor, Pl->GroundZ(L.X, L.Y), Sea(L));
			AtSurface += FMath::Abs(L.Z - Sea(L)) < 40.f;
			Jaws += It->Species == EXeniaSpecies::Reefjaw; Rays += It->Species == EXeniaSpecies::Lanternray; Fins += It->Species == EXeniaSpecies::Glintfin;
		}
		Check(TEXT("sea_creatures_in_deep_water"), Sea17 >= 20 && Wet == Sea17 && AtSurface == Sea17, FString::Printf(TEXT("sea=%d wet=%d at_surface=%d fins=%d rays=%d jaws=%d"), Sea17, Wet, AtSurface, Fins, Rays, Jaws));
		Check(TEXT("a_school_a_ray_a_shark"), Fins >= 8 && Rays >= 2 && Jaws >= 2, FString::Printf(TEXT("fins=%d rays=%d jaws=%d"), Fins, Rays, Jaws));
		// a school to scare: swim up to the nearest Glintfin
		AXeniaCreature* G = NearestSpecies(W, EXeniaSpecies::Glintfin, FVector(0.f, -11000.f, 0.f));
		if (!G) { Check(TEXT("glintfin_found"), false, TEXT("")); Step = 1000; return; }
		Fish = G; FishHerd = G->Herd; FishAt = G->GetActorLocation();
		P->Health = P->MaxHealth;
		P->bItems = true; P->Inv.Reset(); P->Inv.SetNum(P->InvSize()); P->HotSel = 0;
		P->TeleportTo(G->GetActorLocation() + FVector(1100.f, 0, 120.f), FRotator::ZeroRotator, false, true);
		Step = 1; Wait = 3.2f; return;
	}
	if (Step == 1)
	{
		AXeniaCreature* G = Fish.Get();
		int32 Mates = 0, Fled = 0; float Moved = 0.f;
		for (TActorIterator<AXeniaCreature> It(W); It; ++It) if (It->Herd == FishHerd && It->Species == EXeniaSpecies::Glintfin && !It->bDead) { ++Mates; Fled += It->State == AXeniaCreature::S_Flee || It->State == AXeniaCreature::S_Alert; Moved = FMath::Max(Moved, FVector::Dist2D(It->GetActorLocation(), FishAt)); }
		Check(TEXT("school_flees_a_swimmer"), Mates >= 3 && Fled * 2 >= Mates && Moved > 400.f, FString::Printf(TEXT("mates=%d fleeing=%d moved=%.0f"), Mates, Fled, Moved));
		// shoot one (a bullet is ApplyDamage): dead at once, the school bolts
		if (G) UGameplayStatics::ApplyDamage(G, 999.f, PC, P, nullptr);
		Check(TEXT("glintfin_can_be_hunted"), G && G->bDead, FString::Printf(TEXT("dead=%d"), G && G->bDead));
		Step = 2; Wait = 0.6f; return;
	}
	if (Step == 2)
	{
		// harvest it from a boat: bring a skiff alongside, look at it, press E
		AXeniaCreature* G = Fish.Get();
		AXeniaBuggy* B = Nearest(W, 1, G ? G->GetActorLocation() : FVector::ZeroVector);
		if (!G || !B) { Check(TEXT("harvest_setup"), false, TEXT("")); Step = 1000; return; }
		Boat = B;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (*It != B) It->SetActorEnableCollision(false);
		const FVector At = G->GetActorLocation() + FVector(450.f, 0, 0);
		B->SetActorLocationAndRotation(FVector(At.X, At.Y, Sea(At) + 22.f), FRotator(0, 90.f, 0));
		B->StopDead();
		P->TeleportTo(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		MeatBefore = SeaCountKind(P, Xenia::IT_Meat);
		if (PC) PC->SetControlRotation((G->GetActorLocation() - P->GetActorLocation()).Rotation());
		Check(TEXT("boarded_next_to_catch"), P->Vehicle == B, FString::Printf(TEXT("vehicle=%d dist_to_catch=%.0f"), P->Vehicle == B, FVector::Dist2D(P->GetActorLocation(), G->GetActorLocation())));
		Step = 3; Wait = 0.9f; return;
	}
	if (Step == 3)
	{
		AXeniaCreature* G = Fish.Get();
		if (!G) { Step = 1000; return; }
		Check(TEXT("harvest_prompt_from_boat"), P->FocusType == 104 && P->UsePrompt().Contains(TEXT("HARVEST THE GLINTFIN")), FString::Printf(TEXT("focus=%d prompt='%s'"), P->FocusType, *P->UsePrompt()));
		P->TryUse();
		Check(TEXT("harvest_from_boat_gives_meat"), G->bHarvested && SeaCountKind(P, Xenia::IT_Meat) == MeatBefore + 1 && P->Vehicle != nullptr, FString::Printf(TEXT("harvested=%d meat=%d->%d still_aboard=%d"), G->bHarvested, MeatBefore, SeaCountKind(P, Xenia::IT_Meat), P->Vehicle != nullptr));
		P->ServerBuggyUse_Implementation(nullptr);
		Step = 4; Wait = 0.5f; return;
	}
	if (Step == 4)
	{
		// a ray: glides, flees, loot includes glow shards
		AXeniaCreature* R = NearestSpecies(W, EXeniaSpecies::Lanternray, FVector(-9000.f, -21000.f, 0.f));
		if (!R) { Check(TEXT("lanternray_found"), false, TEXT("")); Step = 1000; return; }
		const FVector Start = R->GetActorLocation();
		Fish = R; FishAt = Start;
		P->TeleportTo(Start + FVector(1100.f, 0, 120.f), FRotator::ZeroRotator, false, true);
		Step = 5; Wait = 3.f; return;
	}
	if (Step == 5)
	{
		AXeniaCreature* R = Fish.Get();
		Check(TEXT("lanternray_flees"), R && (R->State == AXeniaCreature::S_Flee || R->State == AXeniaCreature::S_Alert) && FVector::Dist2D(R->GetActorLocation(), FishAt) > 250.f, FString::Printf(TEXT("state=%d moved=%.0f"), R ? (int32)R->State : -1, R ? FVector::Dist2D(R->GetActorLocation(), FishAt) : -1.f));
		if (R) UGameplayStatics::ApplyDamage(R, 999.f, PC, P, nullptr);
		const int32 Shards = SeaCountKind(P, Xenia::IT_Shard);
		if (R) { P->TeleportTo(R->GetActorLocation() + FVector(200.f, 0, 100.f), FRotator::ZeroRotator, false, true); R->Harvest(P); }
		Check(TEXT("lanternray_loot"), R && R->bHarvested && SeaCountKind(P, Xenia::IT_Shard) >= Shards + 3, FString::Printf(TEXT("shards=%d->%d"), Shards, SeaCountKind(P, Xenia::IT_Shard)));
		Step = 6; Wait = 0.3f; return;
	}

	// ---- 2. the Reefjaw threatens a boat driver
	if (Step == 6)
	{
		AXeniaCreature* J = NearestSpecies(W, EXeniaSpecies::Reefjaw, FVector(3000.f, -34000.f, 0.f));
		AXeniaBuggy* B = Boat.Get();
		if (!J || !B) { Check(TEXT("reefjaw_found"), false, TEXT("")); Step = 1000; return; }
		Jaw = J;
		const FVector At = J->GetActorLocation() + FVector(2800.f, 0, 0);
		B->SetActorLocationAndRotation(FVector(At.X, At.Y, Sea(At) + 22.f), FRotator(0, 0.f, 0));
		B->StopDead();
		P->Health = P->MaxHealth; P->Shield = 0.f; HpBefore = P->Health;
		P->TeleportTo(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		Check(TEXT("shark_and_boat_ready"), J && P->Vehicle == B, FString::Printf(TEXT("shark=%s boat_dist=%.0f"), *J->GetActorLocation().ToCompactString(), FVector::Dist2D(J->GetActorLocation(), B->GetActorLocation())));
		Step = 7; Wait = 4.2f; return;
	}
	if (Step == 7)
	{
		AXeniaCreature* J = Jaw.Get();
		Check(TEXT("shark_hunts_boat_driver"), J && (J->Prey.Get() == P || J->Bites > 0), FString::Printf(TEXT("state=%d prey_is_player=%d bites=%d"), J ? (int32)J->State : -1, J && J->Prey.Get() == P, J ? J->Bites : -1));
		Check(TEXT("shark_bites_driver"), J && J->Bites > 0 && P->Health < HpBefore && P->Health > 0.f, FString::Printf(TEXT("hp=%.0f/%.0f bites=%d dist=%.0f"), P->Health, HpBefore, J ? J->Bites : -1, J ? FVector::Dist2D(J->GetActorLocation(), P->GetActorLocation()) : -1.f));
		if (J) UGameplayStatics::ApplyDamage(J, 9999.f, PC, P, nullptr);
		Check(TEXT("shark_can_be_killed"), J && J->bDead, TEXT(""));
		if (J) { const int32 Hide = SeaCountKind(P, Xenia::IT_Hide); J->Harvest(P); Check(TEXT("shark_loot"), J->bHarvested && SeaCountKind(P, Xenia::IT_Hide) >= Hide + 3, FString::Printf(TEXT("hide=%d->%d"), Hide, SeaCountKind(P, Xenia::IT_Hide))); }
		P->ServerBuggyUse_Implementation(nullptr);
		Step = 8; Wait = 0.5f; return;
	}
	if (Step == 8)
	{
		// the Sea Dart outruns a shark
		AXeniaCreature* K = NearestSpecies(W, EXeniaSpecies::Reefjaw, P->GetActorLocation(), Jaw.Get(), true, 3000.f);
		AXeniaBuggy* D = K ? Nearest(W, 2, K->GetActorLocation()) : nullptr;
		if (!K || !D) { Check(TEXT("dart_escape_setup"), false, TEXT("")); Step = 1000; return; }
		Jaw2 = K; Dart = D; Boat = D;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (*It != D) It->SetActorEnableCollision(false);
		D->SetActorEnableCollision(true);   // v0.21: a real body needs its collision (an earlier leg switched it off)
		float By = 0.f, Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = WaterRun(W, Pl, K->GetActorLocation(), k * 30.f, 16000.f); if (R > Br) { Br = R; By = k * 30.f; } }
		const FVector Dir = FRotator(0, By, 0).Vector();
		const FVector At = K->GetActorLocation() + Dir * 2500.f;
		D->SetActorLocationAndRotation(FVector(At.X, At.Y, Sea(At) + 22.f), FRotator(0, By, 0));
		D->StopDead();
		P->Health = P->MaxHealth; HpBefore = P->Health;
		P->TeleportTo(D->GetActorLocation() - D->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(D);
		NetStart = K->GetActorLocation();
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest INFO dart_escape run_m=%.0f yaw=%.0f"), Br / 100.f, By);
		AXeniaBuggy::TestThrottle = 1.f;
		Step = 9; Wait = 3.6f; return;
	}
	if (Step == 9)
	{
		AXeniaBuggy::TestThrottle = 0.f;
		AXeniaBuggy* D = Dart.Get(); AXeniaCreature* K = Jaw2.Get();
		const float Gap = (D && K) ? FVector::Dist2D(D->GetActorLocation(), K->GetActorLocation()) : -1.f;
		Check(TEXT("dart_outruns_shark"), D && K && !K->bDead && Gap > 4500.f && P->Health >= HpBefore && D->SpeedKmh() > 90.f, FString::Printf(TEXT("gap_m=%.0f kmh=%.0f hp=%.0f/%.0f shark_state=%d"), Gap / 100.f, D ? D->SpeedKmh() : 0.f, P->Health, HpBefore, K ? (int32)K->State : -1));
		Step = 10; Wait = 0.2f; return;
	}

	// ---- 3. the Sea Dart is clearly faster than the skiff, with the server's checks still on
	if (Step == 10)
	{
		AXeniaBuggy* D = Dart.Get();
		if (!D) { Step = 1000; return; }
		int32 Darts = 0, Wet = 0;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->IsDart()) { ++Darts; Wet += FMath::Abs(It->GetActorLocation().Z - Sea(It->GetActorLocation())) < 120.f; }
		Check(TEXT("darts_moored_at_sea"), Darts >= 3 && Wet == Darts, FString::Printf(TEXT("darts=%d at_sea=%d"), Darts, Wet));
		P->ServerBuggyUse_Implementation(nullptr);
		FVector O;
		if (!AXeniaBuggy::WaterSpotNear(W, FVector2D(D->GetActorLocation()), 250.f, 8000.f, O)) { Check(TEXT("speed_race_setup"), false, TEXT("no water")); Step = 1000; return; }
		float By = 0.f, Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = WaterRun(W, Pl, O, k * 30.f, 20000.f); if (R > Br) { Br = R; By = k * 30.f; } }
		AXeniaBuggy* S = Nearest(W, 1, O);
		if (!S) { Step = 1000; return; }
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (*It != D && *It != S) It->SetActorEnableCollision(false);
		D->SetActorEnableCollision(true); S->SetActorEnableCollision(true);
		const FVector Spot(O.X, O.Y, Sea(O) + 22.f);
		// the dart, with the player aboard
		// v0.21: both boats are Chaos bodies, so each run happens in real time
		struct FV17 { FVector D0, S0; float DMoved = 0.f, DKmh = 0.f, Y0 = 0.f; };
		TSharedRef<FV17> R = MakeShared<FV17>();
		const float T3 = FMath::Clamp(FMath::Sqrt(Br * 0.8f / 650.f), 1.f, 3.f);
		Seq.Reset();
		Seq.Add([this, D, P, Spot, By]()
		{
			D->SetActorLocationAndRotation(Spot, FRotator(0, By, 0)); D->StopDead();
			P->TeleportTo(D->GetActorLocation() - D->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
			P->ServerBuggyUse_Implementation(D);
			Check(TEXT("board_dart"), P->Vehicle == D && D->Driver == P && D->IsDart() && D->IsBoat(), FString::Printf(TEXT("vehicle=%d dart=%d"), P->Vehicle == D, D->IsDart()));
			D->TestDrive(0.f, 0.f, true, 3.f); return 3.f;   // v0.23: let the new ground stream in first, so both boats run on a settled world
		});
		Seq.Add([D, R, T3]() { R->D0 = D->GetActorLocation(); D->TestDrive(1.f, 0.f, false, T3); return T3; });
		Seq.Add([D, S, R, Spot, By]()
		{
			R->DMoved = FVector::Dist2D(R->D0, D->GetActorLocation()); R->DKmh = D->SpeedKmh();
			D->TestDrive(0.f, 0.f, true, 30.f);   // hold it while the skiff runs
			// the skiff, same spot, same time
			S->SetActorLocationAndRotation(Spot, FRotator(0, By, 0)); S->StopDead();
			S->TestDrive(0.f, 0.f, true, 1.f); return 1.f;
		});
		Seq.Add([S, R, T3]() { R->S0 = S->GetActorLocation(); S->TestDrive(1.f, 0.f, false, T3); return T3; });
		Seq.Add([this, D, S, R, T3, Br]()
		{
			const float SMoved = FVector::Dist2D(R->S0, S->GetActorLocation()), SKmh = S->SpeedKmh();
			Check(TEXT("dart_clearly_faster_than_skiff"), R->DMoved > SMoved * 1.35f && R->DKmh > SKmh + 25.f && R->DKmh > 100.f, FString::Printf(TEXT("dart_m=%.1f %.0fkmh skiff_m=%.1f %.0fkmh over %.1fs run_m=%.0f"), R->DMoved / 100.f, R->DKmh, SMoved / 100.f, SKmh, T3, Br / 100.f));
			S->TestDrive(0.f, 0.f, true, 3.f);
			D->TestDrive(0.f, 0.f, true, 3.f); return 3.f;
		});
		Seq.Add([D, R]() { R->Y0 = D->GetActorRotation().Yaw; D->TestDrive(1.f, 1.f, false, 1.2f); return 1.2f; });
		Seq.Add([this, D, R]()
		{
			Check(TEXT("dart_steers"), FMath::Abs(FMath::FindDeltaAngleDegrees(R->Y0, D->GetActorRotation().Yaw)) > 25.f, FString::Printf(TEXT("yaw %.0f -> %.0f"), R->Y0, D->GetActorRotation().Yaw));
			D->TestDrive(0.f, 0.f, true, 3.f); return 3.f;
		});
		Seq.Add([this, D, P, W, Spot, By]()
		{
			Check(TEXT("dart_brakes"), D->SpeedKmh() < 5.f, FString::Printf(TEXT("kmh=%.1f"), D->SpeedKmh()));
			// the server's checks use the dart's own top speed: an honest sync is accepted, a teleport is clamped
			D->SetActorLocationAndRotation(Spot, FRotator(0, By, 0));
			D->ServerSync_Implementation(Spot, By, 0.f, 0.f, FVector::ZeroVector);   // resets the sync clock
			const FVector Before = D->GetActorLocation();
			D->ServerSync_Implementation(Before + FVector(1000000.f, 0, 0), 0.f, 0.f, 0.f, FVector::ZeroVector);
			const float Jump = FVector::Dist2D(Before, D->GetActorLocation());
			Check(TEXT("server_clamps_dart_teleport"), Jump < AXeniaBuggy::DartSpeed * 1.5f * 0.5f + 400.f, FString::Printf(TEXT("moved=%.0f"), Jump));
			D->SetActorLocationAndRotation(Spot, FRotator(0, By, 0));
			D->ServerSync_Implementation(Spot, By, 0.f, 0.f, FVector::ZeroVector);
			D->ServerSync_Implementation(Spot + FVector(0, 200.f, 0), By, 0.f, 0.f, FVector(0, 3000.f, 0));
			const float Honest = FVector::Dist2D(Spot, D->GetActorLocation());
			Check(TEXT("server_accepts_honest_dart_move"), Honest > 100.f && Honest < 300.f, FString::Printf(TEXT("moved=%.0f"), Honest));
			P->ServerBuggyUse_Implementation(nullptr);
			P->TeleportTo(D->GetActorLocation() + FVector(3000.f, 0, 400.f), FRotator::ZeroRotator, false, true);
			P->ServerBuggyUse_Implementation(D);
			Check(TEXT("dart_boarding_range_enforced"), !P->Vehicle && !D->Driver, FString::Printf(TEXT("vehicle=%d"), P->Vehicle != nullptr));
			int32 Skiffs = 0, Buggies = 0; for (TActorIterator<AXeniaBuggy> It(W); It; ++It) { Skiffs += It->Craft == 1; Buggies += It->Craft == 0; }
			Check(TEXT("other_vehicles_still_there"), Skiffs >= 4 && Buggies >= 12, FString::Printf(TEXT("skiffs=%d buggies=%d"), Skiffs, Buggies));
			Boat = D;
			return 0.f;
		});
		Step = FParse::Param(FCommandLine::Get(), TEXT("XeniaShots")) ? 40 : 1000; Wait = 0.2f; return;
	}

	// ---- screenshots (-XeniaShots with -RenderOffscreen): shark fin, a school scattering, a ray, the dart under way
	if (Step == 40)
	{
		AXeniaCreature* K = NearestSpecies(W, EXeniaSpecies::Reefjaw, FVector(3000.f, -34000.f, 0.f));
		if (!K) { Step = 42; return; }
		P->TeleportTo(K->GetActorLocation() + FVector(0, 0, 1500.f), FRotator::ZeroRotator, false, true);
		P->SetActorHiddenInGame(true);
		const FVector C = K->GetActorLocation(), F = K->GetActorForwardVector(), R = K->GetActorRightVector();
		SetCam(C + F * 500.f + R * 520.f + FVector(0, 0, 230.f), C + FVector(0, 0, 30.f), 70.f);
		Fish = K; Step = 41; Wait = 1.5f; return;
	}
	if (Step == 41)
	{
		if (AXeniaCreature* K = Fish.Get()) { const FVector C = K->GetActorLocation(), F = K->GetActorForwardVector(), R = K->GetActorRightVector(); SetCam(C + F * 450.f + R * 480.f + FVector(0, 0, 200.f), C + FVector(0, 0, 30.f), 70.f); }
		FScreenshotRequest::RequestScreenshot(TEXT("v17_reefjaw.png"), false, false);
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest SHOT v17_reefjaw"));
		Step = 42; Wait = 1.f; return;
	}
	if (Step == 42)
	{
		AXeniaCreature* G = NearestSpecies(W, EXeniaSpecies::Glintfin, FVector(6500.f, -14000.f, 0.f));
		if (!G) { Step = 44; return; }
		Fish = G;
		const FVector C = G->GetActorLocation();
		P->SetActorHiddenInGame(false);
		P->TeleportTo(C + FVector(0, 1500.f, 120.f), FRotator::ZeroRotator, false, true);
		SetCam(C + FVector(0, 900.f, 260.f), C + FVector(0, 0, 10.f), 70.f);
		Step = 43; Wait = 1.2f; return;
	}
	if (Step == 43)
	{
		if (AXeniaCreature* G = Fish.Get()) { const FVector C = G->GetActorLocation(); SetCam(C + FVector(0, 1000.f, 300.f), C, 70.f); }
		FScreenshotRequest::RequestScreenshot(TEXT("v17_glintfin.png"), false, false);
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest SHOT v17_glintfin"));
		Step = 47; Wait = 1.f; return;
	}
	if (Step == 47)
	{
		AXeniaCreature* R = NearestSpecies(W, EXeniaSpecies::Lanternray, FVector(-9000.f, -21000.f, 0.f));
		if (!R) { Step = 44; return; }
		Fish = R;
		const FVector C = R->GetActorLocation();
		P->TeleportTo(C + FVector(0, 0, 1500.f), FRotator::ZeroRotator, false, true);
		P->SetActorHiddenInGame(true);
		SetCam(C + R->GetActorForwardVector() * 380.f + R->GetActorRightVector() * 380.f + FVector(0, 0, 330.f), C, 70.f);
		Step = 48; Wait = 1.5f; return;
	}
	if (Step == 48)
	{
		if (AXeniaCreature* R = Fish.Get()) { const FVector C = R->GetActorLocation(); SetCam(C + R->GetActorForwardVector() * 380.f + R->GetActorRightVector() * 380.f + FVector(0, 0, 330.f), C, 70.f); }
		FScreenshotRequest::RequestScreenshot(TEXT("v17_lanternray.png"), false, false);
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest SHOT v17_lanternray"));
		Step = 44; Wait = 1.f; return;
	}
	if (Step == 44)
	{
		AXeniaBuggy* D = Dart.Get();
		if (!D) { Step = 1000; return; }
		P->SetActorHiddenInGame(false);
		FVector O;
		if (!AXeniaBuggy::WaterSpotNear(W, FVector2D(0.f, -12000.f), 250.f, 8000.f, O)) { Step = 1000; return; }
		float By = 0.f, Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = WaterRun(W, Pl, O, k * 30.f, 20000.f); if (R > Br) { Br = R; By = k * 30.f; } }
		Boat = D;
		D->SetActorLocationAndRotation(FVector(O.X, O.Y, Sea(O) + 22.f), FRotator(0, By, 0)); D->StopDead();
		P->TeleportTo(D->GetActorLocation() - D->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(D);
		AXeniaBuggy::TestThrottle = 1.f;
		Step = 45; Wait = 3.0f; return;
	}
	if (Step == 45)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("v17_dart_wake.png"), false, false);
		XENIA_TLOG(LogXeniaTest17, Log, TEXT("XeniaSeaLifeTest SHOT v17_dart_wake kmh=%.0f"), Boat.IsValid() ? Boat->SpeedKmh() : 0.f);
		Step = 46; Wait = 0.8f; return;
	}
	if (Step == 46)
	{
		AXeniaBuggy::TestThrottle = 0.f;
		if (AXeniaBuggy* B = Boat.Get()) B->SetInput(0.f, 0.f, true);
		Step = 1000; return;
	}
}
