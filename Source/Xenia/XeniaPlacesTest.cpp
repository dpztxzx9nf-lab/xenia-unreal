#include "XeniaPlacesTest.h"
#include "XeniaLoot.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaGameMode.h"
#include "XeniaPlanet.h"
#include "XeniaSites.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "XeniaVoxels.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UnrealClient.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest18, Log, All);

AXeniaPlacesTest::AXeniaPlacesTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaPlacesTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPlacesTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaPlacesTest>()) XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaPlacesTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

namespace
{
	// one walking leg: teleport to Start (site-local x, y, floor z), then walk the waypoints in order (a named waypoint is a check)
	struct FWp { float X, Y, Z; const TCHAR* Name; };
	struct FLeg { int32 Kind; FVector Start; float Limit; TArray<FWp> Wps; const TCHAR* LootCheck; };

	const TArray<FLeg>& Legs()
	{
		static TArray<FLeg> L;
		if (L.Num()) return L;
		const float H = 520.f, D = 1100.f;
		{   // Echo Spire: foot of the ramp to the top, one flight at a time
			FLeg S{ 2, FVector(-D, -D - 500.f, 0), 130.f, {}, TEXT("spire_loot_picked_up") };
			const float Cx[4] = { -D, D, D, -D }, Cy[4] = { -D, -D, D, D };
			S.Wps.Add({ Cx[0], Cy[0], 0.f, TEXT("spire_foot") });
			for (int32 f = 1; f <= 10; ++f) S.Wps.Add({ Cx[f % 4], Cy[f % 4], f * H, f == 5 ? TEXT("spire_halfway_up") : nullptr });
			S.Wps.Add({ -300.f, -300.f, 10 * H, TEXT("spire_top") });
			S.Wps.Add({ 350.f, -350.f, 10 * H, nullptr });
			L.Add(S);
		}
		// the Marigold: from the water up the gangway, along the pier and in through the cabin's back door
		L.Add({ 0, FVector(-6500.f, 0, 0), 40.f, { {-5800.f, 0, -1e9f, nullptr}, {-4900.f, 0, 125.f, TEXT("marigold_gangway")}, {-3000.f, 0, 125.f, TEXT("marigold_pier_walk")}, {-2300.f, 0, 125.f, nullptr}, {-1900.f, 0, 130.f, TEXT("marigold_cabin_back_door")}, {-1450.f, 100.f, 130.f, TEXT("marigold_chest")} }, TEXT("marigold_loot_picked_up") });
		// Gilder's Rest: the south gate to the plaza, then each building and the water tower
		L.Add({ 1, FVector(500.f, -3500.f, 0), 40.f, { {500.f, -2700.f, 0, TEXT("town_south_gate")}, {500.f, -500.f, 0, TEXT("town_plaza")} }, nullptr });
		L.Add({ 1, FVector(0, 900.f, 0), 25.f, { {0, 1400.f, 0, nullptr}, {0, 2050.f, 0, TEXT("town_clinic")} }, TEXT("town_clinic_loot_picked_up") });
		L.Add({ 1, FVector(-900.f, 300.f, 0), 25.f, { {-1700.f, 150.f, 0, nullptr}, {-2300.f, 440.f, 0, TEXT("town_garage")} }, TEXT("town_garage_loot_picked_up") });
		L.Add({ 1, FVector(800.f, -1740.f, 0), 25.f, { {1500.f, -1740.f, 0, nullptr}, {2000.f, -1600.f, 0, TEXT("town_diner")} }, TEXT("town_diner_loot_picked_up") });
		L.Add({ 1, FVector(-600.f, -1100.f, 0), 25.f, { {-600.f, -1600.f, 0, nullptr}, {-600.f, -2010.f, 0, TEXT("town_office")} }, TEXT("town_office_loot_picked_up") });
		L.Add({ 1, FVector(2500.f, -900.f, 0), 50.f, { {2500.f, 0, 270.f, nullptr}, {2500.f, 1500.f, 685.f, TEXT("town_tower_ramp")}, {2300.f, 1620.f, 700.f, TEXT("town_tower_deck")} }, TEXT("town_tower_loot_picked_up") });
		return L;
	}

	int32 Bits(const AXeniaCharacter* P) { int32 N = 0; for (const FXeniaItem& It : P->Inv) if (!It.IsEmpty()) N += FMath::Max(1, It.Count); return N; }
}

void AXeniaPlacesTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (FMath::FloorToInt(T / 2.f) != FMath::FloorToInt((T - Dt) / 2.f))
	{
		AXeniaPlayerController* PC0 = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
		const AXeniaCharacter* P0 = PC0 ? Cast<AXeniaCharacter>(PC0->GetPawn()) : nullptr;
		XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest tick T=%.0f step=%d leg=%d wp=%d at=%s mode=%d swim=%d"), T, Step, Leg, Wp, P0 ? *P0->GetActorLocation().ToCompactString() : TEXT("-"), P0 ? (int32)P0->GetCharacterMovement()->MovementMode : -1, P0 ? (int32)P0->bSwimming : -1);
	}
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (P && Step < 1000) P->Health = P->MaxHealth;
	if (T > 480.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d leg=%d wp=%d"), Step, Leg, Wp)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		AXeniaSite::RestockSecs = 540.f;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;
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

	// ---- as a network client: the places replicate and build themselves
	if (Step == 0 && GetNetMode() == NM_Client) { Step = 100; return; }
	if (Step == 100)
	{
		int32 N = 0, Built = 0, Seen = 0;
		for (TActorIterator<AXeniaSite> It(W); It; ++It) { ++N; Seen |= 1 << It->Kind; Built += It->NumBoxes > 40 && It->GetComponents().Num() >= 5; }
		Check(TEXT("net_sites_replicated"), N == 3 && Seen == 7 && Built == 3, FString::Printf(TEXT("sites=%d kinds=%d built=%d"), N, Seen, Built));
		Step = 1000; return;
	}

	// ---- step 0: the places exist, in the right kind of spot, with loot
	if (Step == 0)
	{
		P->bItems = true; P->Inv.Reset(); P->Inv.SetNum(P->InvSize()); P->HotSel = 0;
		AXeniaSite* S[3]; for (int32 k = 0; k < 3; ++k) S[k] = AXeniaSite::Find(W, k);
		Check(TEXT("three_sites_exist"), S[0] && S[1] && S[2], FString::Printf(TEXT("marigold=%d town=%d spire=%d"), S[0] != nullptr, S[1] != nullptr, S[2] != nullptr));
		if (!S[0] || !S[1] || !S[2]) { Step = 1000; return; }
		Check(TEXT("sites_have_names_and_blurbs"), FCString::Strlen(AXeniaSite::KindName(0)) > 3 && FCString::Strlen(AXeniaSite::KindBlurb(2)) > 30, AXeniaSite::KindName(0));
		// Step 2: no landing to measure from: the spire stands on high ground (above most of the land) and the wreck lies off a real beach
		const FVector Sp = S[2]->GetActorLocation();
		int32 Land = 0, Lower = 0;
		for (int32 k = 0; k < 400; ++k)
		{
			const float A = k * 2.39996f, Rad = FMath::Sqrt((k + 0.5f) / 400.f) * XeniaWorld::WorldHalf * 0.85f;
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad, Z = Pl->LandZ(X, Y);
			if (Z < Pl->SeaZ(X, Y) + 150.f) continue;
			++Land; if (Z < Sp.Z) ++Lower;
		}
		Check(TEXT("spire_on_high_ground"), Land > 0 && Lower >= Land * 0.75f, FString::Printf(TEXT("higher_than=%d/%d of the land"), Lower, Land));
		const FVector M = S[0]->GetActorLocation();
		const float Depth = Pl->SeaZ(M.X, M.Y) - (M.Z - S[0]->FootDepth);
		Check(TEXT("marigold_sits_in_the_sea"), FMath::Abs(M.Z - Pl->SeaZ(M.X, M.Y)) < 5.f && S[0]->FootDepth > 150.f && S[0]->FootDepth < 1600.f, FString::Printf(TEXT("keel_depth=%.0f foot=%.0f"), Depth, S[0]->FootDepth));
		float Beach = 1e9f;
		for (float Rr = 1000.f; Rr <= 9000.f && Beach > 1e8f; Rr += 500.f)
			for (int32 d = 0; d < 24; ++d)
			{
				const FVector2D Q = FVector2D(M) + FVector2D(FMath::Cos(d * PI / 12.f), FMath::Sin(d * PI / 12.f)) * Rr;
				if (Pl->LandZ(Q.X, Q.Y) > Pl->SeaZ(Q.X, Q.Y) + 60.f) { Beach = Rr; break; }
			}
		Check(TEXT("marigold_lies_off_a_beach"), Beach < 9000.f, FString::Printf(TEXT("beach_m=%.0f at=%s"), Beach / 100.f, *M.ToCompactString()));
		for (int32 k = 0; k < 3; ++k) Check(k == 0 ? TEXT("marigold_built") : (k == 1 ? TEXT("town_built") : TEXT("spire_built")), S[k]->NumBoxes > 40, FString::Printf(TEXT("boxes=%d foot=%.0f"), S[k]->NumBoxes, S[k]->FootDepth));
		Check(TEXT("each_site_has_its_own_loot"), S[0]->LootCount() >= 5 && S[1]->LootCount() >= 12 && S[2]->LootCount() >= 5, FString::Printf(TEXT("marigold=%d town=%d spire=%d"), S[0]->LootCount(), S[1]->LootCount(), S[2]->LootCount()));
		bool bFar = true; for (int32 a = 0; a < 3; ++a) for (int32 b = a + 1; b < 3; ++b) bFar &= FVector::Dist(S[a]->GetActorLocation(), S[b]->GetActorLocation()) > 6000.f;
		Check(TEXT("sites_do_not_overlap"), bFar, TEXT(""));
		// DESIGN item 1: loot rarer and danger higher the farther from town
		{
			const FVector Town = S[1]->GetActorLocation();
			FVector2D Out = (FVector2D(S[0]->GetActorLocation()) - FVector2D(Town)).GetSafeNormal();   // toward the wreck
			if (Out.IsNearlyZero()) Out = FVector2D(1.f, 0.f);
			float Prev = -1.f; bool bClimbs = true; FString Seq;
			for (int32 km = 0; km <= 4; ++km)
			{
				const FVector2D Q = FVector2D(Town) + Out * (km * 100000.f);
				const float F = AXeniaSite::FarOut(W, FVector(Q.X, Q.Y, 0.f));
				bClimbs &= F >= Prev; Prev = F; Seq += FString::Printf(TEXT("%d km=%.2f "), km, F);
			}
			Check(TEXT("far_out_climbs_from_town"), bClimbs && AXeniaSite::FarOut(W, Town) == 0.f && Prev == 1.f, Seq);
			// the same roll many times by town and far out: the rarity floor and the average climb
			auto AvgRarity = [](float F, int32& Floor)
			{
				FRandomStream R(4242); int32 Sum = 0; Floor = 99;
				for (int32 i = 0; i < 400; ++i) { int32 Mn = 0, Lk = 0; AXeniaLootDrop::FarRoll(F, Mn, Lk); const int32 Rr = Xenia::RollGun(R, Mn, Lk).Rarity; Sum += Rr; Floor = FMath::Min(Floor, Rr); }
				return Sum / 400.f;
			};
			int32 F0 = 0, F5 = 0, F1 = 0;
			const float A0 = AvgRarity(0.f, F0), A5 = AvgRarity(0.5f, F5), A1 = AvgRarity(1.f, F1);
			Check(TEXT("loot_rarer_far_from_town"), A0 < A5 && A5 < A1 && F0 == 0 && F1 >= 2, FString::Printf(TEXT("avg town=%.2f mid=%.2f far=%.2f floor town=%d far=%d"), A0, A5, A1, F0, F1));
			const AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>();
			const int32 CapTown = GM ? GM->RoamerCap(Town) : 0, CapFar = GM ? GM->RoamerCap(FVector(FVector2D(Town) + Out * 400000.f, 0.f)) : 0;
			Check(TEXT("danger_higher_far_from_town"), CapTown <= 4 && CapFar >= 9 && CapFar > CapTown, FString::Printf(TEXT("roamer_cap town=%d far=%d marigold_far=%.2f"), CapTown, CapFar, AXeniaSite::FarOut(W, S[0]->GetActorLocation())));
		}
		Leg = 0; Wp = 0; LegT = 0.f; Step = 10; Wait = 0.2f; return;
	}

	// ---- steps 10..: walk the legs
	if (Step == 10)
	{
		const TArray<FLeg>& L = Legs();
		if (Leg >= L.Num()) { Step = 20; return; }
		const FLeg& G = L[Leg];
		AXeniaSite* S = AXeniaSite::Find(W, G.Kind);
		if (!S) { Check(TEXT("leg_site"), false, FString::Printf(TEXT("leg=%d"), Leg)); Step = 1000; return; }
		FVector Start = S->GetActorTransform().TransformPosition(FVector(G.Start.X, G.Start.Y, 0));
		Start.Z = S->GetActorLocation().Z + G.Start.Z + (G.Kind == 0 ? 60.f : 140.f);
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(Start, 6000.f);   // the places are far off: bring their ground in first
		P->TeleportTo(Start, FRotator::ZeroRotator, false, true);
		P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		LootBefore = S->LootCount(); Wp = 0; LegT = 0.f; StuckT = 0.f; LastP = Start; JumpT = 0.f;
		Step = 11; Wait = 0.8f; return;
	}
	if (Step == 11)
	{
		const TArray<FLeg>& L = Legs();
		const FLeg& G = L[Leg];
		AXeniaSite* S = AXeniaSite::Find(W, G.Kind);
		LegT += Dt; StuckT += Dt; JumpT -= Dt;
		auto Finish = [&](bool bOk)
		{
			if (!bOk) Check(*FString::Printf(TEXT("leg%d_%s"), Leg, G.Wps.IsValidIndex(Wp) && G.Wps[Wp].Name ? G.Wps[Wp].Name : TEXT("timeout")), false, FString::Printf(TEXT("at=%s wp=%d z=%.0f"), *P->GetActorLocation().ToCompactString(), Wp, P->GetActorLocation().Z - S->GetActorLocation().Z));
			Step = 12; Wait = 1.2f;
		};
		if (LegT > G.Limit) { Finish(false); return; }
		if (!G.Wps.IsValidIndex(Wp)) { Finish(true); return; }
		const FWp& Q = G.Wps[Wp];
		const FVector Tgt = S->GetActorTransform().TransformPosition(FVector(Q.X, Q.Y, 0));
		FVector D = Tgt - P->GetActorLocation(); D.Z = 0.f;
		const float Dist = D.Size();
		const float Floor = S->GetActorLocation().Z + Q.Z;
		const bool bZ = Q.Z < -1e8f || FMath::Abs(P->GetActorLocation().Z - 90.f - Floor) < 170.f;
		if (Dist < 130.f && bZ)
		{
			if (Q.Name) Check(Q.Name, true, FString::Printf(TEXT("t=%.1f z=%.0f"), LegT, P->GetActorLocation().Z - S->GetActorLocation().Z));
			++Wp; StuckT = 0.f; LastP = P->GetActorLocation(); return;
		}
		if (Dist > 1.f) P->AddMovementInput(D / Dist, 1.f);
		if (StuckT > 1.5f)
		{
			if (FVector::Dist(LastP, P->GetActorLocation()) < 60.f && JumpT <= 0.f) { P->Jump(); JumpT = 1.f; }
			StuckT = 0.f; LastP = P->GetActorLocation();
		}
		return;
	}
	if (Step == 12)   // let the pickups happen, then check the leg's loot
	{
		const FLeg& G = Legs()[Leg];
		AXeniaSite* S = AXeniaSite::Find(W, G.Kind);
		if (G.LootCheck) Check(G.LootCheck, S && S->LootCount() < LootBefore, FString::Printf(TEXT("before=%d after=%d"), LootBefore, S ? S->LootCount() : -1));
		if (G.LootCheck && S && S->LootCount() >= LootBefore)
		{   // v0.23 diagnostics: where is the loot the walk should have crossed
			FString Where; int32 Nn = 0;
			for (TActorIterator<AXeniaLootDrop> It(W); It && Nn < 6; ++It)
				if (FVector::Dist2D(It->GetActorLocation(), S->GetActorLocation()) < 3000.f)
				{ Where += FString::Printf(TEXT("[%s] "), *S->GetActorTransform().InverseTransformPosition(It->GetActorLocation()).ToCompactString()); ++Nn; }
			XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest DIAG %s player_local=%s loot_local=%s"), G.LootCheck, *S->GetActorTransform().InverseTransformPosition(P->GetActorLocation()).ToCompactString(), *Where);
		}
		if (G.Kind == 0 && G.LootCheck && FCString::Strstr(G.LootCheck, TEXT("pier"))) Check(TEXT("marigold_discovered_on_arrival"), S && S->HasFound(P), TEXT(""));
		if (G.Kind == 1 && G.LootCheck && FCString::Strstr(G.LootCheck, TEXT("tower"))) Check(TEXT("town_discovered_on_arrival"), S && S->HasFound(P), TEXT(""));
		if (G.Kind == 2) Check(TEXT("spire_discovered_on_arrival"), S && S->HasFound(P), TEXT(""));
		BagTotal += Bits(P); P->Inv.Reset(); P->Inv.SetNum(P->InvSize());   // an empty bag for the next leg, so a full backpack never hides a loot check
		++Leg; Step = 10; return;
	}

	// ---- step 20: a picked-over place restocks; the items really landed in the bag
	if (Step == 20)
	{
		Check(TEXT("loot_went_into_the_bag"), BagTotal >= 10, FString::Printf(TEXT("items=%d"), BagTotal));
		AXeniaSite* S = AXeniaSite::Find(W, 0);
		AXeniaSite::RestockSecs = 2.f;
		S->TestClearLoot();
		Step = 21; Wait = 4.f; return;
	}
	if (Step == 21)
	{
		AXeniaSite* S = AXeniaSite::Find(W, 0);
		Check(TEXT("picked_over_site_restocks"), S->LootCount() >= 5 && S->LootSpawns >= 2, FString::Printf(TEXT("loot=%d spawns=%d"), S->LootCount(), S->LootSpawns));
		AXeniaSite::RestockSecs = 540.f;
		Step = FParse::Param(FCommandLine::Get(), TEXT("XeniaShots")) ? 40 : 1000; Wait = 0.2f; return;
	}

	// ---- screenshots (-XeniaShots with -RenderOffscreen)
	auto Shot = [&](const TCHAR* Name, int32 Kind, const FVector& FromLocal, const FVector& AtLocal, float Fov)
	{
		const AXeniaSite* S = AXeniaSite::Find(W, Kind);
		if (!S) return;
		const FTransform T0 = S->GetActorTransform();
		P->SetActorHiddenInGame(true);
		if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(W)) VF->EnsureLoadedAround(T0.TransformPosition(AtLocal), 3000.f);
		P->TeleportTo(T0.TransformPosition(AtLocal) + FVector(0, 0, 3000.f), FRotator::ZeroRotator, false, true);
		SetCam(T0.TransformPosition(FromLocal), T0.TransformPosition(AtLocal), Fov);
	};
	static const TCHAR* Names[6] = { TEXT("v18_marigold_far"), TEXT("v18_marigold_deck"), TEXT("v18_town"), TEXT("v18_town_tower"), TEXT("v18_spire_far"), TEXT("v18_spire_top") };
	if (Step >= 40 && Step < 52)
	{
		const int32 I = (Step - 40) / 2;
		if ((Step & 1) == 0)
		{
			switch (I)
			{
			case 0: Shot(Names[0], 0, FVector(-1500.f, 9000.f, 700.f), FVector(-500.f, 0, 700.f), 70.f); break;
			case 1: Shot(Names[1], 0, FVector(3200.f, 1500.f, 650.f), FVector(-900.f, 0, 350.f), 75.f); break;
			case 2: Shot(Names[2], 1, FVector(-7500.f, -8500.f, 1100.f), FVector(500.f, 200.f, 500.f), 70.f); break;
			case 3: Shot(Names[3], 1, FVector(600.f, -300.f, 330.f), FVector(2500.f, 1500.f, 900.f), 80.f); break;
			case 4: Shot(Names[4], 2, FVector(-6200.f, -9500.f, 600.f), FVector(0, 0, 2800.f), 62.f); break;
			default: Shot(Names[5], 2, FVector(500.f, -600.f, 5200.f + 400.f), FVector(-4000.f, 6000.f, 5200.f - 800.f), 85.f); break;
			}
			++Step; Wait = 2.0f; return;
		}
		FScreenshotRequest::RequestScreenshot(FString(Names[I]) + TEXT(".png"), false, false);
		XENIA_TLOG(LogXeniaTest18, Log, TEXT("XeniaPlacesTest SHOT %s"), Names[I]);
		++Step; Wait = 1.2f; if (I == 5) Step = 1000; return;
	}
}
