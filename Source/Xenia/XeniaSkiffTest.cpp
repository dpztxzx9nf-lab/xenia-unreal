#include "XeniaSkiffTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaGameMode.h"
#include "XeniaPlanet.h"
#include "XeniaRattler.h"
#include "XeniaBuggy.h"
#include "XeniaVoxels.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest16, Log, All);

AXeniaSkiffTest::AXeniaSkiffTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaSkiffTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaSkiffTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaSkiffTest>()) XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaSkiffTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

// how far open water (deeper than 90 cm) runs from 'From' along 'Yaw', up to 'Max' cm
static float SkiffWaterRun(UWorld* W, const AXeniaPlanet* Pl, const FVector& From, float Yaw, float Max)
{
	const FVector Dir = FRotator(0, Yaw, 0).Vector();
	// v0.23: a clear run means clear water AND nothing in the way (a wreck, a pier post) at hull height
	{
		const float Sea0 = Pl->SeaZ(From.X, From.Y);
		const FVector A(From.X, From.Y, Sea0 + 40.f);
		FHitResult OH; FCollisionQueryParams OQ(TEXT("V16Obst"), false);
		FCollisionObjectQueryParams OO; OO.AddObjectTypesToQuery(ECC_WorldStatic); OO.AddObjectTypesToQuery(ECC_WorldDynamic);
		if (W->SweepSingleByObjectType(OH, A + Dir * 300.f, A + Dir * Max, FQuat::Identity, OO, FCollisionShape::MakeSphere(110.f), OQ) && !OH.bStartPenetrating)
			Max = FMath::Min(Max, 300.f + OH.Distance - 200.f);
	}
	for (float D = 200.f; D <= Max; D += 200.f)
	{
		const FVector P = From + Dir * D;
		const float Sea = Pl->SeaZ(P.X, P.Y);
		float Floor = Pl->LandZ(P.X, P.Y);
		FHitResult GH; FCollisionQueryParams Q(TEXT("V16Run"), false);
		if (W->LineTraceSingleByObjectType(GH, FVector(P.X, P.Y, Sea + 90.f), FVector(P.X, P.Y, Sea - 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !GH.bStartPenetrating) Floor = GH.ImpactPoint.Z;
		if (Pl->WaterDepthAt(FVector(P.X, P.Y, Floor)) < 90.f) return D - 200.f;
	}
	return Max;
}

static AXeniaBuggy* NearestSkiff(UWorld* W, const FVector& To)
{
	AXeniaBuggy* B = nullptr;
	for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->Craft == 1 && (!B || FVector::Dist(It->GetActorLocation(), To) < FVector::Dist(B->GetActorLocation(), To))) B = *It;
	return B;
}

void AXeniaSkiffTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (Seq.Tick(Dt)) return;   // v0.21: a driving sequence is running in real time
	if (FMath::FloorToInt(T / 3.f) != FMath::FloorToInt((T - Dt) / 3.f)) Xenia::TestFileLog(FString::Printf(TEXT("XeniaSkiffTest tick T=%.0f step=%d"), T, Step));
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (Step >= 33 && Step <= 35 && Cam && Boat.IsValid())
	{
		const AXeniaBuggy* Bt = Boat.Get(); const FVector C = Bt->GetActorLocation(), F = Bt->GetActorForwardVector(), R = Bt->GetActorRightVector();
		const FVector From = C - F * 800.f + R * 220.f + FVector(0, 0, 330.f);
		Cam->SetActorLocationAndRotation(From, (C + F * 250.f + FVector(0, 0, 60.f) - From).Rotation());
	}
	if (T > 200.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Rat.IsValid()) Rat->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;

	// ---- as a network client: skiffs replicate as boats with bodies; get in, drive with the real tick path, get out; the server agrees
	if (Step == 0 && GetNetMode() == NM_Client) { Step = 100; return; }
	if (Step == 100)
	{
		int32 N = 0, Built = 0;
		AXeniaBuggy* B = NearestSkiff(W, P->GetActorLocation());
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->Craft == 1) { ++N; Built += It->GetComponents().Num() > 10; }
		Check(TEXT("net_skiffs_replicated"), N >= 4 && Built == N, FString::Printf(TEXT("skiffs=%d built=%d"), N, Built));
		if (!B) { Step = 1000; return; }
		Boat = B;
		P->ServerTestTeleport(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80));
		Step = 101; Wait = 2.f; return;
	}
	if (Step == 101) { if (AXeniaBuggy* B = Boat.Get()) P->ServerBuggyUse(B); Step = 102; Wait = 1.5f; return; }
	if (Step == 102)
	{
		AXeniaBuggy* B = Boat.Get();
		Check(TEXT("net_board_skiff"), B && P->Vehicle == B && B->Driver == P && P->GetAttachParentActor() == B, FString::Printf(TEXT("vehicle=%d attached=%d"), B && P->Vehicle == B, B && P->GetAttachParentActor() == B));
		if (!B || P->Vehicle != B) { Step = 1000; return; }
		{ float By = 0.f, Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = SkiffWaterRun(W, Pl, B->GetActorLocation(), k * 30.f, 6000.f); if (R > Br) { Br = R; By = k * 30.f; } } B->SetActorRotation(FRotator(0, By, 0)); }   // bow along the longest clear run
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
		Check(TEXT("net_skiff_drives"), Moved > 1500.f, FString::Printf(TEXT("moved_m=%.1f kmh=%.0f"), Moved / 100.f, B->SpeedKmh()));
		Check(TEXT("net_skiff_driver_rides_along"), FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 300.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), B->GetActorLocation())));
		Step = 104; Wait = 3.5f; return;
	}
	if (Step == 104)
	{
		AXeniaBuggy* B = Boat.Get();
		if (!B) { Step = 1000; return; }
		NetStart = B->GetActorLocation();
		P->ServerBuggyUse(nullptr);
		Step = 105; Wait = 2.5f; return;
	}
	if (Step == 105)
	{
		AXeniaBuggy* B = Boat.Get();
		if (!B) { Step = 1000; return; }
		const float Drift = FVector::Dist2D(NetStart, B->GetActorLocation());
		Check(TEXT("net_skiff_server_agrees"), Drift < 500.f, FString::Printf(TEXT("drift=%.0f"), Drift));
		Check(TEXT("net_skiff_exit"), !P->Vehicle && P->GetAttachParentActor() == nullptr && FVector::Dist2D(P->GetActorLocation(), B->GetActorLocation()) < 1500.f, FString::Printf(TEXT("vehicle=%d attached=%d dist=%.0f"), P->Vehicle != nullptr, P->GetAttachParentActor() != nullptr, FVector::Dist2D(P->GetActorLocation(), B->GetActorLocation())));
		Step = 1000; return;
	}

	// ---- 1. Rattlers and the spawn safe zone
	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.16")) >= 0, Xenia::Version);
		// near the landing, over solid rock (a cave right under it would hold a slipped Rattler up on its roof)
		FVector2D Spot(1200.f, 300.f);
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W))
		{
			VF->EnsureLoadedAround(FVector(Spot, 0.f), 6000.f);
			for (int32 k = 0; k < 24; ++k)
			{
				const FVector2D C = FVector2D(1200.f, 300.f) + FVector2D(FMath::Cos(k * 0.785f), FMath::Sin(k * 0.785f)) * (k / 8) * 900.f;
				const float F = Pl->FloorZ(C.X + 130.f, C.Y);
				bool bSolid = true;
				for (float D = 100.f; D < 900.f && bSolid; D += 80.f) bSolid = XeniaMatter::IsSolid(VF->AtWorld(FVector(C.X + 130.f, C.Y, F - D)));
				if (bSolid) { Spot = C; break; }
			}
		}
		FloorZ0 = Pl->FloorZ(Spot.X, Spot.Y);
		P->TeleportTo(FVector(Spot.X, Spot.Y, FloorZ0 + 120.f), FRotator::ZeroRotator, false, true);
		P->Health = P->MaxHealth; P->Shield = 0.f; HpBefore = P->Health;
		const FTransform Tr(FRotator::ZeroRotator, FVector(Spot.X + 130.f, Spot.Y, FloorZ0 - 70.f));   // buried 70 cm under the ground, beside the player
		if (AXeniaRattler* R = W->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), Tr, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{ R->Setup(ERattlerKind::Biter, 1.f, nullptr, -1); R->FinishSpawning(Tr); Rat = R; }
		Check(TEXT("rattler_beside_spawn"), !Xenia::InSafeZone(P->GetActorLocation()) && Rat.IsValid(), FString::Printf(TEXT("floor=%.0f rat=%d"), FloorZ0, Rat.IsValid()));
		Step = 1; Wait = 4.f; return;
	}
	if (Step == 1)
	{
		AXeniaRattler* R = Rat.Get();
		const float Z = R ? R->GetActorLocation().Z : -9999.f;
		Check(TEXT("buried_rattler_climbs_out"), R && R->Fixed > 0 && Z > FloorZ0 - 10.f, FString::Printf(TEXT("z=%.0f floor=%.0f fixed=%d"), Z, FloorZ0, R ? R->Fixed : -1));
		Step = 2; Wait = 5.f; return;   // now let it stand next to the player for a while
	}
	if (Step == 2)
	{
		// no safe zone: a Rattler that climbed out beside a fresh spawn can hurt you there
		AXeniaRattler* R = Rat.Get();
		const float Dist = R ? FVector::Dist2D(R->GetActorLocation(), P->GetActorLocation()) : -1.f;
		P->Health = P->MaxHealth; const float H0 = P->Health;
		UGameplayStatics::ApplyDamage(P, 8.f, nullptr, R, nullptr);
		Check(TEXT("rattler_damage_at_spawn_works"), P->Health < H0, FString::Printf(TEXT("hp=%.0f/%.0f dist=%.0f"), P->Health, H0, Dist));
		// ... and the same out in the open
		const FVector Out = Pl->DryLandNear(FVector2D(7000.f, 2500.f), 100.f);
		P->TeleportTo(FVector(Out.X, Out.Y, Pl->FloorZ(Out.X, Out.Y) + 120.f), FRotator::ZeroRotator, false, true);
		P->Health = P->MaxHealth; const float H1 = P->Health;
		UGameplayStatics::ApplyDamage(P, 8.f, nullptr, R, nullptr);
		Check(TEXT("rattler_damage_outside_works"), P->Health < H1, FString::Printf(TEXT("hp=%.0f"), P->Health));
		// random Rattler spawns don't pop in on top of the players (they come from a few dozen metres out)
		if (R) R->Destroy();
		AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>();
		P->TeleportTo(FVector(0.f, 0.f, Pl->FloorZ(0.f, 0.f) + 120.f), FRotator::ZeroRotator, false, true);
		TSet<AActor*> Old; for (TActorIterator<AXeniaRattler> It(W); It; ++It) Old.Add(*It);
		if (GM) for (int32 i = 0; i < 12; ++i) GM->SpawnRattler(false);
		int32 New = 0, Close = 0; float Nearest = 1e9f;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (!Old.Contains(*It))
		{
			++New;
			const float D2 = FVector::Dist2D(It->GetActorLocation(), P->GetActorLocation());
			Nearest = FMath::Min(Nearest, D2);
			if (D2 < 3000.f) ++Close;
		}
		Check(TEXT("random_spawns_keep_their_distance"), GM && New > 0 && Close == 0, FString::Printf(TEXT("new=%d within_30m=%d nearest=%.0f"), New, Close, Nearest));
		for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (!Old.Contains(*It)) It->Destroy();
		Step = 10; Wait = 0.5f; return;
	}

	// ---- 2. the Sea Skiff
	if (Step == 10)
	{
		int32 N = 0, Wet = 0, AtSea = 0; float MinDepth = 1e9f;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It)
		{
			if (It->Craft != 1) continue;
			++N;
			const FVector L = It->GetActorLocation();
			float Floor = Pl->LandZ(L.X, L.Y);
			{ FHitResult GH; FCollisionQueryParams GQ(TEXT("V16Floor"), false, *It); if (W->LineTraceSingleByObjectType(GH, L + FVector(0, 0, 90.f), L - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), GQ) && !GH.bStartPenetrating && !(GH.GetComponent() && GH.GetComponent()->ComponentHasTag(TEXT("XeniaFlora")))) Floor = GH.ImpactPoint.Z; }
			Floor = FMath::Max(Floor, Pl->GroundZ(L.X, L.Y) - 80.f);   // a drowned tree or the smoothed mesh is not the sea floor
			const float Depth = Pl->WaterDepthAt(FVector(L.X, L.Y, Floor));
			XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest INFO skiff at=%s depth=%.0f sea=%.0f floor=%.0f ground=%.0f land=%.0f"), *L.ToCompactString(), Depth, Pl->SeaZ(L.X, L.Y), Floor, Pl->GroundZ(L.X, L.Y), Pl->LandZ(L.X, L.Y));
			MinDepth = FMath::Min(MinDepth, Depth); Wet += Depth > 60.f;   // afloat (a rock under a mooring can leave under a metre)
			AtSea += FMath::Abs(L.Z - Pl->SeaZ(L.X, L.Y)) < 80.f;
		}
		Check(TEXT("skiffs_moored_in_water"), N >= 4 && Wet == N && AtSea == N && MinDepth > 60.f, FString::Printf(TEXT("skiffs=%d wet=%d at_sea=%d min_depth=%.0f"), N, Wet, AtSea, N ? MinDepth : 0.f));
		AXeniaBuggy* B = NearestSkiff(W, FVector::ZeroVector);
		if (!B) { Check(TEXT("skiff_found"), false, TEXT("")); Step = 1000; return; }
		Boat = B;
		// too far away: refused
		P->TeleportTo(B->GetActorLocation() + FVector(3000.f, 0, 400.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		Check(TEXT("boarding_range_enforced"), !P->Vehicle && !B->Driver, FString::Printf(TEXT("vehicle=%d"), P->Vehicle != nullptr));
		// next to it: in
		P->TeleportTo(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		Check(TEXT("board"), P->Vehicle == B && B->Driver == P && P->GetAttachParentActor() == B && B->IsBoat(), FString::Printf(TEXT("vehicle=%d driver=%d attached=%d"), P->Vehicle == B, B->Driver == P, P->GetAttachParentActor() == B));
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (*It != B) It->SetActorEnableCollision(false);   // other moored boats are not part of this drive
		B->SetActorEnableCollision(true);
		// the skiff's own mooring is open water; point the bow along the longest clear run
		const FVector Sea = B->GetActorLocation();
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(Sea, 12000.f);   // the beach must exist to be traced
		float BestYaw = 0.f, BestRun = -1.f, ShoreYaw = 0.f, ShoreRun = 1e9f;
		for (int32 k = 0; k < 12; ++k)
		{
			const float Yw = k * 30.f, Run = SkiffWaterRun(W, Pl, Sea, Yw, 9000.f);
			if (Run > BestRun) { BestRun = Run; BestYaw = Yw; }
			// v0.21: a real beach, not a sandbar a real hull coasts over: dry land rises just past where the water ends
			// traced, not the analytic height (that is only a broad guide near the landing basin)
			bool bBeach = false;
			for (float Ex : { 300.f, 600.f, 900.f, 1400.f })
			{
				const FVector Past = Sea + FRotator(0, Yw, 0).Vector() * (Run + Ex);
				FHitResult Hg; FCollisionQueryParams Qg(SCENE_QUERY_STAT(XeniaSkiffBeach), false, B);
				if (W->LineTraceSingleByObjectType(Hg, FVector(Past.X, Past.Y, Sea.Z + 6000.f), FVector(Past.X, Past.Y, Sea.Z - 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Qg)
					&& Hg.ImpactPoint.Z > Pl->SeaZ(Past.X, Past.Y) + 120.f) { bBeach = true; break; }
			}
			if (Run >= 1500.f && Run < ShoreRun && bBeach) { ShoreRun = Run; ShoreYaw = Yw; }
		}
		XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest INFO mooring=%s best_yaw=%.0f run_m=%.0f shore_yaw=%.0f shore_run_m=%.0f"), *Sea.ToCompactString(), BestYaw, BestRun / 100.f, ShoreYaw, ShoreRun / 100.f);
		// v0.21: the skiff is a Chaos body floating on its own buoyancy, so each leg runs in real time
		struct FV16 { FVector A0, A1; float Y0 = 0.f; };
		TSharedRef<FV16> S = MakeShared<FV16>();
		Seq.Reset();
		Seq.Add([B, Pl, Sea, BestYaw]() { B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, BestYaw, 0)); B->StopDead(); B->TestDrive(0.f, 0.f, true, 1.f); return 1.f; });
		Seq.Add([B, S, BestRun]() { S->A0 = B->GetActorLocation(); const float Secs = FMath::Clamp(FMath::Sqrt(BestRun * 0.8f / 475.f), 1.f, 4.f); B->TestDrive(1.f, 0.f, false, Secs); return Secs; });
		Seq.Add([this, B, P, Pl, S, BestRun]()
		{
			const FVector A0 = S->A0, A1 = B->GetActorLocation();
			Check(TEXT("skiff_drives"), FVector::Dist2D(A0, A1) > FMath::Min(4500.f, BestRun * 0.55f) && B->SpeedKmh() > 40.f && B->IsFloating(), FString::Printf(TEXT("moved_m=%.1f kmh=%.0f floating=%d"), FVector::Dist2D(A0, A1) / 100.f, B->SpeedKmh(), B->IsFloating()));
			const float Above = A1.Z - Pl->SeaZ(A1.X, A1.Y);
			Check(TEXT("skiff_rides_the_waves"), Above > -10.f && Above < 80.f, FString::Printf(TEXT("above_sea=%.0f"), Above));
			Check(TEXT("driver_rides_along"), FVector::Dist(P->GetActorLocation(), A1) < 300.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), A1)));
			Check(TEXT("faster_than_buggy_afloat"), B->SpeedKmh() > AXeniaBuggy::WaterSpeed * 0.036f * 1.5f, FString::Printf(TEXT("kmh=%.0f buggy_afloat=%.0f"), B->SpeedKmh(), AXeniaBuggy::WaterSpeed * 0.036f));
			Check(TEXT("skiff_chaos_body"), B->IsSimulating(), FString::Printf(TEXT("simulating=%d"), B->IsSimulating() ? 1 : 0));
			S->Y0 = B->GetActorRotation().Yaw;
			B->TestDrive(1.f, 1.f, false, 2.f); return 2.f;
		});
		Seq.Add([this, B, S]()
		{
			Check(TEXT("skiff_steers"), FMath::Abs(FMath::FindDeltaAngleDegrees(S->Y0, B->GetActorRotation().Yaw)) > 40.f, FString::Printf(TEXT("yaw %.0f -> %.0f"), S->Y0, B->GetActorRotation().Yaw));
			B->TestDrive(0.f, 0.f, true, 3.f); return 3.f;
		});
		Seq.Add([this, B, Pl, Sea, ShoreYaw, ShoreRun]()
		{
			Check(TEXT("skiff_brakes"), B->SpeedKmh() < 4.f, FString::Printf(TEXT("kmh=%.1f"), B->SpeedKmh()));
			// head for the shore: the beach stops it
			B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, ShoreYaw, 0));
			B->StopDead();
			const float Secs = FMath::Min(14.f, ShoreRun / 600.f + 3.f);
			B->TestDrive(1.f, 0.f, false, Secs); return Secs;
		});
		Seq.Add([this, B, P, W, Pl, Sea, ShoreRun]()
		{
			const FVector Sh = B->GetActorLocation();
			float G = Pl->LandZ(Sh.X, Sh.Y); { FHitResult GH; FCollisionQueryParams GQ(TEXT("V16Shore"), false, B); GQ.AddIgnoredActor(P); if (W->LineTraceSingleByObjectType(GH, Sh + FVector(0, 0, 90.f), Sh - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), GQ) && !GH.bStartPenetrating && !(GH.GetComponent() && GH.GetComponent()->ComponentHasTag(TEXT("XeniaFlora")))) G = GH.ImpactPoint.Z; }
			const float Sz = Pl->SeaZ(Sh.X, Sh.Y);
			// v0.21: a real hull can coast over a sandbar with momentum, so the check is the physics one: it never ends up
			// driving on dry land, and with its prop out of the water on the shallows it comes to a stop
			Check(TEXT("shore_stops_skiff"), ShoreRun < 1e8f && (G < Sz + AXeniaBuggy::BoatMaxAboveSea + 40.f || Sh.Z < Sz + 60.f) && B->SpeedKmh() < 15.f, FString::Printf(TEXT("ground_above_sea=%.0f hull_above_sea=%.0f kmh=%.0f ran_m=%.0f of %.0f"), G - Sz, Sh.Z - Sz, B->SpeedKmh(), FVector::Dist2D(Sh, Sea) / 100.f, ShoreRun / 100.f));
			B->TestDrive(0.f, 0.f, true, 1.f); return 1.f;
		});
		Seq.Add([this, B, P, W, Pl, Sea]()
		{
			B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, -90.f, 0));
			const FVector Before = B->GetActorLocation();
			B->ServerSync_Implementation(Before + FVector(1000000.f, 0, 0), 0.f, 0.f, 0.f, FVector::ZeroVector);
			const float Jump = FVector::Dist2D(Before, B->GetActorLocation());
			Check(TEXT("server_rejects_boat_teleport"), Jump < 10000.f, FString::Printf(TEXT("moved=%.0f"), Jump));
			B->SetActorLocationAndRotation(Before, FRotator(0, -90.f, 0));
			B->ServerSync_Implementation(Before + FVector(0, -150.f, 0), -90.f, 0.f, 0.f, FVector(0, -500.f, 0));
			const float Step1 = FVector::Dist2D(Before, B->GetActorLocation());
			Check(TEXT("server_accepts_honest_move"), Step1 > 100.f && Step1 < 200.f, FString::Printf(TEXT("moved=%.0f"), Step1));
			const FVector Land = Pl->DryLandNear(FVector2D(0.f, 3000.f), 250.f);
			B->SetActorLocationAndRotation(FVector(Land.X, Land.Y, Land.Z + 40.f), FRotator(0, 90.f, 0));
			const FVector OnLand = B->GetActorLocation();
			B->ServerSync_Implementation(OnLand + FVector(150.f, 0, 0), 90.f, 0.f, 0.f, FVector(500.f, 0, 0));
			Check(TEXT("server_refuses_boat_on_land"), FVector::Dist2D(OnLand, B->GetActorLocation()) < 5.f, FString::Printf(TEXT("moved=%.0f land_above_sea=%.0f"), FVector::Dist2D(OnLand, B->GetActorLocation()), Pl->FloorZ(Land.X, Land.Y) - Pl->SeaZ(Land.X, Land.Y)));
			// out of the water and get out: onto the beach when there is one close, otherwise into the sea beside it
			B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, -90.f, 0));
			P->ServerBuggyUse_Implementation(nullptr);
			Check(TEXT("skiff_exit"), !P->Vehicle && !B->Driver && P->GetAttachParentActor() == nullptr && P->GetCharacterMovement()->IsComponentTickEnabled() && FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 1500.f,
				FString::Printf(TEXT("vehicle=%d attached=%d dist=%.0f"), P->Vehicle != nullptr, P->GetAttachParentActor() != nullptr, FVector::Dist(P->GetActorLocation(), B->GetActorLocation())));
			return 0.f;
		});
		Step = 11; Wait = 2.5f; return;
	}

	if (Step == 12)
	{
		// there is a real sea to boat around in: flood fill (6 m grid, +-300 m) from open water south of the landing
		// (the rules put skiffs on real shores, so start beside one)
		FVector O; bool bO = false;
		for (TActorIterator<AXeniaBuggy> It(W); It && !bO; ++It) if (It->Craft == 1) bO = AXeniaBuggy::WaterSpotNear(W, FVector2D(It->GetActorLocation()), 250.f, 8000.f, O);
		if (!bO) { Check(TEXT("open_sea_to_boat_around"), false, TEXT("no deep water by any moored skiff")); Step = 1000; return; }
		const float Cell = 600.f; const int32 Half = 50;
		TSet<int64> Seen; TArray<FIntPoint> Q; Q.Add(FIntPoint(0, 0)); Seen.Add((int64)1000 * 100000 + 1000);
		auto Wet = [&](int32 gx, int32 gy)
		{
			const float X = O.X + gx * Cell, Y = O.Y + gy * Cell, Sea = Pl->SeaZ(X, Y);
			float Floor = Pl->LandZ(X, Y);
			FHitResult GH; FCollisionQueryParams GQ(TEXT("V16Flood"), false);
			if (W->LineTraceSingleByObjectType(GH, FVector(X, Y, Sea + 90.f), FVector(X, Y, Sea - 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), GQ) && !GH.bStartPenetrating) Floor = GH.ImpactPoint.Z;
			return Pl->WaterDepthAt(FVector(X, Y, Floor)) > 90.f && Floor < Sea - 60.f;
		};
		float MaxDist = 0.f; int32 Cells = 0;
		for (int32 qi = 0; qi < Q.Num() && Cells < 40000; ++qi)
		{
			const FIntPoint C = Q[qi]; ++Cells;
			MaxDist = FMath::Max(MaxDist, FVector2D(C.X, C.Y).Size() * Cell);
			for (int32 d = 0; d < 4; ++d)
			{
				const FIntPoint N(C.X + (d == 0) - (d == 1), C.Y + (d == 2) - (d == 3));
				if (FMath::Abs(N.X) > Half || FMath::Abs(N.Y) > Half) continue;
				const int64 K = (int64)(N.X + 1000) * 100000 + (N.Y + 1000);
				if (Seen.Contains(K)) continue;
				Seen.Add(K);
				if (Wet(N.X, N.Y)) Q.Add(N);
			}
		}
		Check(TEXT("open_sea_to_boat_around"), Cells > 1500 && MaxDist > 20000.f, FString::Printf(TEXT("cells=%d (%.0f m2 each 36) farthest_m=%.0f"), Cells, 36.f, MaxDist / 100.f));
		Step = 1000; return;
	}

	// ---- screenshots (-XeniaShots with -RenderOffscreen): moored skiffs, then one under way with its wake
	if (Step == 30)
	{
		FVector O;
		if (!AXeniaBuggy::WaterSpotNear(W, FVector2D(0.f, -12000.f), 250.f, 8000.f, O)) { Step = 12; return; }
		float Br = -1.f; for (int32 k = 0; k < 12; ++k) { const float R = SkiffWaterRun(W, Pl, O, k * 30.f, 9000.f); if (R > Br) { Br = R; BestYaw16 = k * 30.f; } }
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
		// a moored skiff at the landing shore, from the water side
		AXeniaBuggy* M = NearestSkiff(W, FVector(0.f, -5400.f, 0.f));
		if (M)
		{
			P->TeleportTo(M->GetActorLocation() + FVector(0, 0, 400.f), FRotator::ZeroRotator, false, true);
			const FVector C = M->GetActorLocation(), F = M->GetActorForwardVector(), R = M->GetActorRightVector();
			const FVector From = C + F * 700.f + R * 520.f + FVector(0, 0, 230.f);
			Cam->SetActorLocationAndRotation(From, (C + FVector(0, 0, 60.f) - From).Rotation());
			Cam->GetCameraComponent()->SetFieldOfView(70.f);
			Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
			Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
			if (PC) PC->SetViewTarget(Cam);
		}
		Step = 31; Wait = 3.f; return;
	}
	if (Step == 31)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("v16_skiff_moored.png"), false, false);
		XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest SHOT v16_skiff_moored"));
		Step = 32; Wait = 1.f; return;
	}
	if (Step == 32)
	{
		FVector O;
		AXeniaBuggy* B = NearestSkiff(W, FVector(0.f, -12000.f, 0.f));
		if (!B || !AXeniaBuggy::WaterSpotNear(W, FVector2D(0.f, -12000.f), 250.f, 8000.f, O)) { Step = 1000; return; }
		Boat = B;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (*It != B) It->SetActorEnableCollision(false);
		B->SetActorEnableCollision(true);
		B->SetActorLocationAndRotation(FVector(O.X, O.Y, O.Z + 22.f), FRotator(0, BestYaw16, 0));
		B->StopDead();
		P->TeleportTo(B->GetActorLocation() - B->GetActorRightVector() * 250.f + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		P->ServerBuggyUse_Implementation(B);
		Cam->GetCameraComponent()->SetFieldOfView(75.f);
		AXeniaBuggy::TestThrottle = 1.f;
		Step = 33; Wait = 3.2f; return;
	}
	if (Step == 33)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("v16_skiff_wake.png"), false, false);
		XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaSkiffTest SHOT v16_skiff_wake kmh=%.0f"), Boat.IsValid() ? Boat->SpeedKmh() : 0.f);
		Step = 34; Wait = 0.8f; return;
	}
	if (Step == 34)
	{
		AXeniaBuggy::TestThrottle = 0.f;
		if (AXeniaBuggy* B = Boat.Get()) { B->SetInput(0.f, 0.f, true); }
		Step = 12; return;
	}
	if (Step == 11)
	{
		// a swimmer can climb back aboard; and nothing else changed: the Dune Buggy still works
		AXeniaBuggy* B = Boat.Get();
		int32 Buggies = 0; for (TActorIterator<AXeniaBuggy> It(W); It; ++It) Buggies += (It->Craft == 0);
		Check(TEXT("buggies_still_there"), Buggies >= 12, FString::Printf(TEXT("buggies=%d"), Buggies));
		if (B)
		{
			P->TeleportTo(B->GetActorLocation() + B->GetActorRightVector() * 220.f + FVector(0, 0, 60.f), FRotator::ZeroRotator, false, true);
			P->ServerBuggyUse_Implementation(B);
			Check(TEXT("reboard_from_water"), P->Vehicle == B, FString::Printf(TEXT("vehicle=%d"), P->Vehicle == B));
			P->ServerBuggyUse_Implementation(nullptr);
		}
		Step = FParse::Param(FCommandLine::Get(), TEXT("XeniaShots")) ? 30 : 12; Wait = 0.2f; return;
	}
}
