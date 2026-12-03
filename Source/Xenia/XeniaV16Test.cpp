#include "XeniaV16Test.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaGameMode.h"
#include "XeniaPlanet.h"
#include "XeniaRattler.h"
#include "XeniaBuggy.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest16, Log, All);

AXeniaV16Test::AXeniaV16Test() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaV16Test::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaV16Test"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaV16Test>()) XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaV16Test start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaV16Test::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaV16Test %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static void Drive(AXeniaBuggy* B, float Th, float St, bool bBr, float Secs)
{
	for (int32 i = 0; i < FMath::RoundToInt(Secs * 60.f); ++i) { B->SetInput(Th, St, bBr); B->Simulate(1.f / 60.f); }
}

static AXeniaBuggy* NearestSkiff(UWorld* W, const FVector& To)
{
	AXeniaBuggy* B = nullptr;
	for (TActorIterator<AXeniaBuggy> It(W); It; ++It) if (It->IsBoat() && (!B || FVector::Dist(It->GetActorLocation(), To) < FVector::Dist(B->GetActorLocation(), To))) B = *It;
	return B;
}

void AXeniaV16Test::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (FMath::FloorToInt(T / 3.f) != FMath::FloorToInt((T - Dt) / 3.f)) Xenia::TestFileLog(FString::Printf(TEXT("XeniaV16Test tick T=%.0f step=%d"), T, Step));
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 200.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest16, Log, TEXT("XeniaV16Test DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Rat.IsValid()) Rat->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaV06Quit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;

	// ---- 1. Rattlers and the spawn safe zone
	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.16")) >= 0, Xenia::Version);
		const FVector2D Spot(1200.f, 300.f);
		FloorZ0 = Pl->FloorZ(Spot.X, Spot.Y);
		P->TeleportTo(FVector(Spot.X, Spot.Y, FloorZ0 + 120.f), FRotator::ZeroRotator, false, true);
		P->Health = P->MaxHealth; P->Shield = 0.f; HpBefore = P->Health;
		const FTransform Tr(FRotator::ZeroRotator, FVector(Spot.X + 130.f, Spot.Y, FloorZ0 - 70.f));   // buried 70 cm under the ground, beside the player
		if (AXeniaRattler* R = W->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), Tr, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{ R->Setup(ERattlerKind::Biter, 1.f, nullptr, -1); R->FinishSpawning(Tr); Rat = R; }
		Check(TEXT("safe_spot"), Xenia::InSafeZone(P->GetActorLocation()) && Rat.IsValid(), FString::Printf(TEXT("floor=%.0f rat=%d"), FloorZ0, Rat.IsValid()));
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
		Check(TEXT("no_bites_in_safe_zone"), P->Health >= HpBefore, FString::Printf(TEXT("hp=%.0f/%.0f"), P->Health, HpBefore));
		AXeniaRattler* R = Rat.Get();
		const float Dist = R ? FVector::Dist2D(R->GetActorLocation(), P->GetActorLocation()) : -1.f;
		// the guard itself: damage straight from a Rattler (bite, spit and slam all come this way) does nothing inside the zone
		P->Health = P->MaxHealth; const float H0 = P->Health;
		UGameplayStatics::ApplyDamage(P, 8.f, nullptr, R, nullptr);
		Check(TEXT("safe_zone_blocks_rattler_damage"), P->Health >= H0, FString::Printf(TEXT("hp=%.0f dist=%.0f"), P->Health, Dist));
		// ... and outside it a Rattler still hurts
		const FVector Out = Pl->DryLandNear(FVector2D(7000.f, 2500.f), 100.f);
		P->TeleportTo(FVector(Out.X, Out.Y, Pl->FloorZ(Out.X, Out.Y) + 120.f), FRotator::ZeroRotator, false, true);
		P->Health = P->MaxHealth; const float H1 = P->Health;
		UGameplayStatics::ApplyDamage(P, 8.f, nullptr, R, nullptr);
		Check(TEXT("rattler_damage_outside_works"), !Xenia::InSafeZone(P->GetActorLocation()) && P->Health < H1, FString::Printf(TEXT("hp=%.0f"), P->Health));
		// random Rattler spawns keep out of the zone
		if (R) R->Destroy();
		AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>();
		P->TeleportTo(FVector(0.f, 0.f, Pl->FloorZ(0.f, 0.f) + 120.f), FRotator::ZeroRotator, false, true);
		TSet<AActor*> Old; for (TActorIterator<AXeniaRattler> It(W); It; ++It) Old.Add(*It);
		if (GM) for (int32 i = 0; i < 12; ++i) GM->SpawnRattler(false);
		int32 New = 0, InZone = 0;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (!Old.Contains(*It)) { ++New; if (FVector2D(It->GetActorLocation()).Size() < Xenia::SafeZoneRadius + 1000.f) ++InZone; }
		Check(TEXT("random_spawns_avoid_safe_zone"), GM && InZone == 0, FString::Printf(TEXT("new=%d in_zone=%d"), New, InZone));
		for (TActorIterator<AXeniaRattler> It(W); It; ++It) if (!Old.Contains(*It)) It->Destroy();
		Step = 10; Wait = 0.5f; return;
	}

	// ---- 2. the Sea Skiff
	if (Step == 10)
	{
		int32 N = 0, Wet = 0, AtSea = 0; float MinDepth = 1e9f;
		for (TActorIterator<AXeniaBuggy> It(W); It; ++It)
		{
			if (!It->IsBoat()) continue;
			++N;
			const FVector L = It->GetActorLocation();
			const float Depth = Pl->WaterDepthAt(FVector(L.X, L.Y, Pl->FloorZ(L.X, L.Y)));
			MinDepth = FMath::Min(MinDepth, Depth); Wet += Depth > 100.f;
			AtSea += FMath::Abs(L.Z - Pl->SeaZ(L.X, L.Y)) < 80.f;
		}
		Check(TEXT("skiffs_moored_in_water"), N >= 4 && Wet == N && AtSea == N, FString::Printf(TEXT("skiffs=%d wet=%d at_sea=%d min_depth=%.0f"), N, Wet, AtSea, N ? MinDepth : 0.f));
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
		// out to open water, bow pointing out to sea (south)
		FVector Sea;
		if (!AXeniaBuggy::WaterSpotNear(W, FVector2D(0.f, -9000.f), 300.f, 8000.f, Sea)) Sea = B->GetActorLocation();
		B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, -90.f, 0));
		B->Vel = FVector::ZeroVector;
		Drive(B, 0.f, 0.f, true, 0.5f);
		const FVector A0 = B->GetActorLocation();
		Drive(B, 1.f, 0.f, false, 4.f);
		const FVector A1 = B->GetActorLocation();
		Check(TEXT("skiff_drives"), FVector::Dist2D(A0, A1) > 4500.f && B->SpeedKmh() > 55.f && B->IsFloating(), FString::Printf(TEXT("moved_m=%.1f kmh=%.0f floating=%d"), FVector::Dist2D(A0, A1) / 100.f, B->SpeedKmh(), B->IsFloating()));
		const float Above = A1.Z - Pl->SeaZ(A1.X, A1.Y);
		Check(TEXT("skiff_rides_the_waves"), Above > -10.f && Above < 80.f, FString::Printf(TEXT("above_sea=%.0f"), Above));
		Check(TEXT("driver_rides_along"), FVector::Dist(P->GetActorLocation(), A1) < 300.f, FString::Printf(TEXT("dist=%.0f"), FVector::Dist(P->GetActorLocation(), A1)));
		Check(TEXT("faster_than_buggy_afloat"), B->SpeedKmh() > AXeniaBuggy::WaterSpeed * 0.036f * 1.5f, FString::Printf(TEXT("kmh=%.0f buggy_afloat=%.0f"), B->SpeedKmh(), AXeniaBuggy::WaterSpeed * 0.036f));
		const float Y0 = B->GetActorRotation().Yaw;
		Drive(B, 1.f, 1.f, false, 2.f);
		Check(TEXT("skiff_steers"), FMath::Abs(FMath::FindDeltaAngleDegrees(Y0, B->GetActorRotation().Yaw)) > 40.f, FString::Printf(TEXT("yaw %.0f -> %.0f"), Y0, B->GetActorRotation().Yaw));
		Drive(B, 0.f, 0.f, true, 3.f);
		Check(TEXT("skiff_brakes"), B->SpeedKmh() < 4.f, FString::Printf(TEXT("kmh=%.1f"), B->SpeedKmh()));
		// head for the shore (north): the beach stops it
		B->SetActorLocationAndRotation(FVector(Sea.X, Sea.Y, Pl->SeaZ(Sea.X, Sea.Y) + 22.f), FRotator(0, 90.f, 0));
		B->Vel = FVector::ZeroVector;
		Drive(B, 1.f, 0.f, false, 12.f);
		const FVector Sh = B->GetActorLocation();
		const float G = Pl->FloorZ(Sh.X, Sh.Y), Sz = Pl->SeaZ(Sh.X, Sh.Y);
		Check(TEXT("shore_stops_skiff"), G < Sz + AXeniaBuggy::BoatMaxAboveSea + 40.f && B->SpeedKmh() < 15.f && Sh.Y < 3000.f, FString::Printf(TEXT("ground_above_sea=%.0f kmh=%.0f at=%s"), G - Sz, B->SpeedKmh(), *Sh.ToCompactString()));
		// the server's own checks on what a driver's machine claims
		Drive(B, 0.f, 0.f, true, 1.f);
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
		Step = 11; Wait = 2.5f; return;
	}
	if (Step == 11)
	{
		// a swimmer can climb back aboard; and nothing else changed: the Dune Buggy still works
		AXeniaBuggy* B = Boat.Get();
		int32 Buggies = 0; for (TActorIterator<AXeniaBuggy> It(W); It; ++It) Buggies += !It->IsBoat();
		Check(TEXT("buggies_still_there"), Buggies >= 12, FString::Printf(TEXT("buggies=%d"), Buggies));
		if (B)
		{
			P->TeleportTo(B->GetActorLocation() + B->GetActorRightVector() * 220.f + FVector(0, 0, 60.f), FRotator::ZeroRotator, false, true);
			P->ServerBuggyUse_Implementation(B);
			Check(TEXT("reboard_from_water"), P->Vehicle == B, FString::Printf(TEXT("vehicle=%d"), P->Vehicle == B));
			P->ServerBuggyUse_Implementation(nullptr);
		}
		Step = 1000; return;
	}
}
