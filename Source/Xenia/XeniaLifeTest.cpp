#include "XeniaLifeTest.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "Kismet/KismetSystemLibrary.h"
#include "XeniaWeather.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaWorld.h"
#include "XeniaWildlife.h"
#include "XeniaGameMode.h"
#include "XeniaRattler.h"
#include "XeniaRattlerAI.h"
#include "XeniaCamp.h"
#include "XeniaCave.h"
#include "XeniaSites.h"
#include "XeniaCharacter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaLifeTest, Log, All);

AXeniaLifeTest::AXeniaLifeTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaLifeTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaLifeTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaLifeTest>()) XENIA_TLOG(LogXeniaLifeTest, Log, TEXT("XeniaLifeTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaLifeTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaLifeTest, Log, TEXT("XeniaLifeTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaLifeTest::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Step >= 1000) return;
	UWorld* W = GetWorld();
	if (!W) return;
	if (Wait > 0.f) { Wait -= Dt; return; }

	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.23")) >= 0, Xenia::Version);
		AXeniaWeather* Wx = XeniaWeather::Get(W);
		Check(TEXT("weather_spawned"), Wx != nullptr, TEXT(""));
		XeniaWeather::Force(W, EXeniaSky::Rain, 0.8f);
		Wait = 0.4f; Step = 1; return;
	}
	if (Step == 1)
	{
		Check(TEXT("rain_is_on"), XeniaWeather::Kind(W) == EXeniaSky::Rain && XeniaWeather::Rain(W) > 0.5f,
			FString::Printf(TEXT("kind=%d rain=%.2f temp=%.0f"), (int32)XeniaWeather::Kind(W), XeniaWeather::Rain(W), XeniaWeather::TempC(W)));
		AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
		int32 Lit = 0;
		if (V)
		{
			// a small brush patch just off the landing, then a storm to put it out
			const FVector At(1800.f, 800.f, 0.f);
			int32 CX, CY, CZ;
			if (V->WorldToCell(At + FVector(0, 0, V->SurfaceZ(At.X, At.Y) - 40.f), CX, CY, CZ))
			{
				for (int32 y = -1; y <= 1; ++y) for (int32 x = -1; x <= 1; ++x)
				{
					const auto I = V->IXYZ(CX + x, CY + y, CZ);
					V->SetCellPublic(I, XeniaMatter::Brush);
					if (V->IgniteCell(I)) ++Lit;
				}
			}
		}
		Lit0 = V ? V->BurningCount() : 0;
		Check(TEXT("test_fire_lit"), Lit0 > 0, FString::Printf(TEXT("lit=%d burning=%d"), Lit, Lit0));
		XeniaWeather::Force(W, EXeniaSky::Storm, 1.f);
		Wait = 3.5f; Step = 2; return;
	}
	if (Step == 2)
	{
		AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
		const int32 Left = V ? V->BurningCount() : -1;
		Check(TEXT("storm_puts_out_fire"), Left >= 0 && Left < Lit0, FString::Printf(TEXT("before=%d after=%d"), Lit0, Left));
		if (V) V->DouseAt(FVector(1800.f, 800.f, V->SurfaceZ(1800.f, 800.f)), 600.f);
		XeniaWeather::Force(W, EXeniaSky::Clear, 0.f);
		const uint8 Dunes = XeniaWorld::BiomeInfo(EXeniaBiome::AshDunes).SurfaceMat;
		const uint8 Fen = XeniaWorld::BiomeInfo(EXeniaBiome::ShaleFen).SurfaceMat;
		const uint8 High = XeniaWorld::BiomeInfo(EXeniaBiome::BasaltHighlands).SurfaceMat;
		Check(TEXT("region_ground_materials"), Dunes == XeniaMatter::Sand && Fen == XeniaMatter::Brush && High == XeniaMatter::Stone,
			FString::Printf(TEXT("dunes=%d fen=%d high=%d"), (int32)Dunes, (int32)Fen, (int32)High));
		const int32 Kites = AXeniaWildlife::CountAlive(W, (int32)EXeniaSpecies::Windkite);
		const int32 Glooms = AXeniaWildlife::CountAlive(W, (int32)EXeniaSpecies::Gloomite);
		Check(TEXT("sky_and_cave_life"), Kites >= 2 && Glooms >= 2, FString::Printf(TEXT("windkite=%d gloomite=%d"), Kites, Glooms));
		AXeniaWildlife* Wild = AXeniaWildlife::Get(W);
		AXeniaCreature* Graz = nullptr;
		const APawn* Me = W->GetFirstPlayerController() ? W->GetFirstPlayerController()->GetPawn() : nullptr;
		const FVector PlayerAt = Me ? Me->GetActorLocation() : FVector::ZeroVector;
		// the nearest land grazer (herds are placed by world rules, so the first one listed can be far off and asleep)
		if (Wild) for (const auto& C : Wild->All)
			if (C.IsValid() && !C->bDead && !C->IsPredator() && !C->IsSea() && !C->IsCave() && !XeniaWild::Species(C->Species).bSky
				&& (!Graz || FVector::DistSquared2D(C->GetActorLocation(), PlayerAt) < FVector::DistSquared2D(Graz->GetActorLocation(), PlayerAt))) Graz = C.Get();
		Check(TEXT("creature_needs"), Graz && Graz->Hunger >= 0.f && Graz->Thirst >= 0.f && Graz->Tired >= 0.f,
			Graz ? FString::Printf(TEXT("hunger=%.1f thirst=%.1f tired=%.1f"), Graz->Hunger, Graz->Thirst, Graz->Tired) : FString(TEXT("none")));
		// walking, not eating: hunger has to climb
		if (Graz) { Graz->SetActive(true); Graz->State = AXeniaCreature::S_Wander; Hunger0 = Graz->Hunger; Graz->TickNeeds(20.f, true); }
		Check(TEXT("needs_grow_over_time"), Graz && Graz->Hunger > Hunger0 + 5.f,
			Graz ? FString::Printf(TEXT("before=%.1f after=%.1f"), Hunger0, Graz->Hunger) : FString(TEXT("none")));
		if (Graz) { Graz->Tired = 90.f; XeniaCaves::ForceDark = 1.f; Graz->SetActive(true); Graz->State = AXeniaCreature::S_Graze; }
		Wait = 2.5f; Step = 3; return;
	}
	if (Step == 3)
	{
		AXeniaWildlife* Wild = AXeniaWildlife::Get(W);
		int32 Asleep = 0;
		if (Wild) for (const auto& C : Wild->All) if (C.IsValid() && C->State == AXeniaCreature::S_Sleep) ++Asleep;
		Check(TEXT("creatures_sleep"), Asleep > 0, FString::Printf(TEXT("asleep=%d"), Asleep));
		XeniaCaves::ForceDark = -1.f;
		AXeniaRattler* R = nullptr;
		// the nearest one: posted guards far off wait, still, for their ground to stream in
		float BestD = 1e12f;
		const APawn* P = W->GetFirstPlayerController() ? W->GetFirstPlayerController()->GetPawn() : nullptr;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It)
			if (It->Health > 0.f && !It->bAwaitGround && P && FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()) < BestD) { BestD = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); R = *It; }
		Hunter = R;
		if (R)
		{
			Rattler0 = R->GetActorLocation();
			NoiseAt = Rattler0 + FVector(1800.f, 0.f, 0.f);
			if (AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>()) GM->ReportNoise(NoiseAt, 2500.f, nullptr);
		}
		Check(TEXT("rattler_present"), R != nullptr, TEXT(""));
		Wait = 2.2f; Step = 4; return;
	}
	if (Step == 4)
	{
		AXeniaRattler* R = Hunter.Get();
		bool bHunt = false; FString Det = TEXT("none");
		if (R)
		{
			const float Moved = FVector::Dist2D(R->GetActorLocation(), Rattler0);
			const float Closer = FVector::Dist2D(R->GetActorLocation(), NoiseAt) < FVector::Dist2D(Rattler0, NoiseAt) - 80.f;
			bHunt = R->bAggro || Closer || Moved > 80.f;
			Det = FString::Printf(TEXT("aggro=%d moved=%.0f closer=%d"), R->bAggro ? 1 : 0, Moved, Closer ? 1 : 0);
		}
		Check(TEXT("loud_noise_draws_a_hunt"), bHunt, Det);
		AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>();
		FVector Loc; float Yaw = 0.f;
		const bool bSafe = GM && GM->FindSafeSpawn(Loc, Yaw);
		bool bLand = false;
		if (bSafe)
		{
			bLand = !XeniaCaves::Underground(W, Loc);
			for (TActorIterator<AXeniaCamp> It(W); It; ++It)
				if (!It->bCleared && FVector::Dist2D(It->GetActorLocation(), Loc) < 4000.f) bLand = false;
		}
		Check(TEXT("random_safe_spawn"), bSafe && bLand && FVector2D(Loc).Size() > 8000.f,
			bSafe ? Loc.ToCompactString() : FString(TEXT("failed")));
		int32 Extra = 0;
		if (AXeniaSite* Town = AXeniaSite::Find(W, 1)) Extra = Town->NumBoxes;
		Check(TEXT("towns_have_streets"), Extra > 40, FString::Printf(TEXT("gilder_boxes=%d"), Extra));
		Step = 1000;
		XENIA_TLOG(LogXeniaLifeTest, Log, TEXT("XeniaLifeTest DONE pass=%d fail=%d"), Pass, Fail);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) { if (APlayerController* PC = W->GetFirstPlayerController()) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); }
	}
}
