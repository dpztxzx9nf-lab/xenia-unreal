#include "XeniaWorldTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaPlanet.h"
#include "XeniaVoxels.h"
#include "XeniaSites.h"
#include "XeniaPOI.h"
#include "XeniaTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "XeniaObjects.h"
#include "XeniaGameState.h"
#include "XeniaPhysics.h"
#include "XeniaSave.h"
#include "XeniaLoot.h"
#include "XeniaBuggy.h"
#include "Components/InstancedStaticMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest21, Log, All);

AXeniaWorldTest::AXeniaWorldTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaWorldTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaWorldTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaWorldTest>()) XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaWorldTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaWorldTest::CollectWaterPlaces()
{
	Places.Reset(); PlaceNames.Reset();
	UWorld* W = GetWorld();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;
	auto Add = [&](const FVector& At, const FString& Name)
	{
		for (const FVector& E : Places) if (FVector::Dist2D(E, At) < 400.f) return;
		Places.Add(At);
		PlaceNames.Add(Name);
	};
	FVector DeepSpot = FVector::ZeroVector; float DeepMax = 0.f;
	for (float y = -200000.f; y <= 200000.f; y += 10000.f)
		for (float x = -200000.f; x <= 200000.f; x += 10000.f)
		{
			const float Dp = Pl->SeaZ(x, y) - Pl->GroundZ(x, y);
			if (Dp > DeepMax) { DeepMax = Dp; DeepSpot = FVector(x, y, Pl->GroundZ(x, y) + 60.f); }
		}
	if (DeepMax > 150.f) Add(DeepSpot, TEXT("procedural ocean"));
	// a second, separate body of water: the deepest spot at least 500 m from the first
	FVector Deep2 = FVector::ZeroVector; float Deep2Max = 0.f;
	for (float y = -200000.f; y <= 200000.f; y += 10000.f)
		for (float x = -200000.f; x <= 200000.f; x += 10000.f)
		{
			if (DeepMax > 150.f && FVector2D::Distance(FVector2D(x, y), FVector2D(DeepSpot)) < 50000.f) continue;
			const float Dp = Pl->SeaZ(x, y) - Pl->GroundZ(x, y);
			if (Dp > Deep2Max) { Deep2Max = Dp; Deep2 = FVector(x, y, Pl->GroundZ(x, y) + 60.f); }
		}
	if (Deep2Max > 150.f) Add(Deep2, TEXT("second sea"));
	for (TActorIterator<AXeniaSite> It(W); It; ++It)
	{
		const FVector At = It->GetActorLocation();
		bool bWet = Pl->WaterDepthAt(At) > 30.f;
		if (!bWet)
			for (int32 k = 0; k < 8 && !bWet; ++k)
			{
				const float A = k * PI / 4.f;
				const FVector P = At + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * FMath::Min(It->Radius(), 2000.f);
				bWet = Pl->WaterDepthAt(P) > 30.f || Pl->WaterDepthAt(FVector(P.X, P.Y, Pl->SeaZ(P.X, P.Y) - 80.f)) > 30.f;
			}
		if (bWet || It->Kind == 0) Add(At, AXeniaSite::KindName(It->Kind));
	}
	for (TActorIterator<AXeniaRuinKit> It(W); It; ++It)
	{
		const FVector At = It->GetActorLocation();
		if (Pl->WaterDepthAt(At) > 30.f || Pl->WaterDepthAt(At - FVector(0, 0, 80.f)) > 30.f)
			Add(At, AXeniaRuinKit::KindName(It->Kind));
	}
}

void AXeniaWorldTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	UWorld* W = GetWorld();
	AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (P && Step < 1000) P->Health = P->MaxHealth;
	if (T > 180.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d place=%d"), Step, PlaceI)); Step = 1000; }
	// drive swim probes even during the wait (rise, and a forward push so we can tell if we're stuck)
	if (P && !P->bDead && (Step == 4 || Step == 6 || Step == 12) && Wait > 0.f)
	{
		P->bPressedJump = true;
		P->AddMovementInput(P->GetActorForwardVector(), 1.f);
		if (UCharacterMovementComponent* M = P->GetCharacterMovement())
		{
			FVector V = M->Velocity;
			if (V.Size2D() < 80.f) V += P->GetActorForwardVector() * 200.f;
			if (V.Z < 80.f) V.Z += 160.f;
			M->Velocity = V;
		}
	}
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;

	if (GetNetMode() == NM_Client)
	{
		if (Step == 0)
		{
			CollectWaterPlaces();
			Check(TEXT("net_water_places"), Places.Num() >= 1, FString::Printf(TEXT("n=%d"), Places.Num()));
			Step = 1000;
		}
		if (Step == 1000)
		{
			XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest DONE pass=%d fail=%d"), Pass, Fail);
			if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
			Step = 1001;
		}
		return;
	}

	if (Step == 0)
	{
		CollectWaterPlaces();
		Check(TEXT("planet"), Pl != nullptr, TEXT(""));
		Check(TEXT("water_places"), Places.Num() >= 2, FString::Printf(TEXT("n=%d"), Places.Num()));
		for (int32 i = 0; i < Places.Num(); ++i)
			XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest place[%d]=%s at=%s depth=%.0f"), i, *PlaceNames[i], *Places[i].ToCompactString(), Pl ? Pl->WaterDepthAt(Places[i]) : -1.f);
		// open water beside the sunken ruin: must swim, then rise toward the surface
		if (Pl && Places.Num() > 0)
		{
			const FVector Open = Places[0];
			const float Sea = Pl->SeaZ(Open.X, Open.Y);
			const float DeepZ = FMath::Max(Pl->GroundZ(Open.X, Open.Y) + 120.f, Sea - 380.f);
			P->TeleportTo(FVector(Open.X, Open.Y, DeepZ), FRotator::ZeroRotator, false, true);
		}
		Step = 1; Wait = 0.25f; return;
	}
	if (Step == 1)
	{
		const UCharacterMovementComponent* M = P->GetCharacterMovement();
		Check(TEXT("open_water_swims"), P->bSwimming || (M && M->MovementMode == MOVE_Flying) || (M && M->MovementMode == MOVE_Swimming),
			FString::Printf(TEXT("swim=%d mode=%d depth=%.1f"), P->bSwimming ? 1 : 0, M ? (int32)M->MovementMode : -1,
				Pl ? Pl->WaterDepthAt(P->GetActorLocation() - FVector(0, 0, 90.f)) : -1.f));
		ProbeStart = P->GetActorLocation();
		Step = 2; Wait = 1.6f; return;
	}
	if (Step == 2)
	{
		const float Rose = P->GetActorLocation().Z - ProbeStart.Z;
		const float SeaNow = Pl ? Pl->SeaZ(P->GetActorLocation().X, P->GetActorLocation().Y) : 0.f;
		const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const float HeadDepth = SeaNow - (P->GetActorLocation().Z + HalfH);
		Check(TEXT("rise_in_open_water"), Rose > 40.f && HeadDepth < 30.f,
			FString::Printf(TEXT("dz=%.0f head_depth=%.0f start=%s now=%s"), Rose, HeadDepth, *ProbeStart.ToCompactString(), *P->GetActorLocation().ToCompactString()));
		{   // v0.23 diagnostics: what is under the lagoon here
			const AXeniaVoxelField* VF = AXeniaVoxelField::Get(W);
			const FVector At = ProbeStart;
			FHitResult DH; FCollisionQueryParams DQ(TEXT("V23Floor"), true, P);
			const bool bHit = W->LineTraceSingleByChannel(DH, FVector(At.X, At.Y, 3000.f), FVector(At.X, At.Y, -8000.f), ECC_WorldStatic, DQ);
			XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest DIAG lagoon vox_surface=%.0f land=%.0f sea=%.0f water=%.0f trace=%d z=%.0f comp=%s cell_below=%d"),
				VF ? VF->SurfaceZ(At.X, At.Y) : -1.f, Pl ? Pl->LandZ(At.X, At.Y) : -1.f, Pl ? Pl->SeaZ(At.X, At.Y) : -1.f, Pl ? Pl->WaterDepthAt(At) : -1.f,
				bHit ? 1 : 0, bHit ? DH.ImpactPoint.Z : 0.f, bHit ? *GetNameSafe(DH.GetComponent()) : TEXT("-"),
				VF ? (int32)VF->AtWorld(FVector(At.X, At.Y, (VF ? VF->SurfaceZ(At.X, At.Y) : 0.f) - 100.f)) : -1);
		}
		// into the sunken ruin itself
		if (Pl && Places.Num() > 0) P->TeleportTo(Places[0] + FVector(0, 0, 80.f), FRotator::ZeroRotator, false, true);
		Step = 5; Wait = 0.5f; return;
	}
	if (Step == 5)
	{
		Check(TEXT("ruin_swims"), P->bSwimming, FString::Printf(TEXT("swim=%d mode=%d at=%s"), P->bSwimming ? 1 : 0,
			P->GetCharacterMovement() ? (int32)P->GetCharacterMovement()->MovementMode : -1, *P->GetActorLocation().ToCompactString()));
		ProbeStart = P->GetActorLocation();
		Step = 6; Wait = 1.3f; return;
	}
	if (Step == 6)
	{
		const float Moved = FVector::Dist(P->GetActorLocation(), ProbeStart);
		Check(TEXT("ruin_not_stuck"), Moved > 80.f,
			FString::Printf(TEXT("moved=%.0f start=%s now=%s swim=%d"), Moved, *ProbeStart.ToCompactString(), *P->GetActorLocation().ToCompactString(), P->bSwimming ? 1 : 0));
		PlaceI = 0;
		Step = 10; return;
	}
	if (Step == 10)
	{
		if (PlaceI >= Places.Num()) { Step = 20; return; }
		const FVector At = Places[PlaceI];
		// start in the water beside (or at) the place
		FVector Wet = At;
		if (Pl)
		{
			const float Sea = Pl->SeaZ(At.X, At.Y);
			if (Pl->WaterDepthAt(FVector(At.X, At.Y, Sea - 160.f)) > 80.f)
				Wet = FVector(At.X, At.Y, Sea - 160.f);
			else
			{
				bool bFound = false;
				for (int32 k = 0; k < 12 && !bFound; ++k)
				{
					const float A = k * PI / 6.f;
					const FVector Q = At + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 1200.f;
					const float S = Pl->SeaZ(Q.X, Q.Y);
					if (Pl->WaterDepthAt(FVector(Q.X, Q.Y, S - 160.f)) > 80.f) { Wet = FVector(Q.X, Q.Y, S - 160.f); bFound = true; }
				}
				if (!bFound) Wet = FVector(At.X, At.Y, Sea - 80.f);
			}
		}
		P->TeleportTo(Wet, FRotator(0, 40.f * PlaceI, 0), false, true);
		Step = 11; Wait = 0.45f; return;
	}
	if (Step == 11)
	{
		ProbeStart = P->GetActorLocation();
		Step = 12; Wait = 1.1f; return;
	}
	if (Step == 12)
	{
		const float Moved = FVector::Dist(P->GetActorLocation(), ProbeStart);
		const FString Tag = FString::Printf(TEXT("move_%s"), *PlaceNames[PlaceI]);
		Check(*Tag, Moved > 70.f,
			FString::Printf(TEXT("moved=%.0f swim=%d at=%s"), Moved, P->bSwimming ? 1 : 0, *P->GetActorLocation().ToCompactString()));
		++PlaceI;
		Step = 10; return;
	}
	if (Step == 20)
	{
		// walk out: a wading shelf, then dry land at the landing
		if (Pl)
		{
			// a wading shelf near the landing (fine search, as before), else the nearest one anywhere so the exit steps still run
			// a wading shelf is a thin band along a shore, so a coarse grid steps right over it: find where sea meets land
			// on a coarse grid, then walk that edge in 40 cm steps for water 30-90 cm deep (nearest to the player first)
			FVector Beach = FVector::ZeroVector; float Best = 1e9f;
			const FVector2D From(P->GetActorLocation());
			auto Depth = [&](float X, float Y) { return Pl->SeaZ(X, Y) - Pl->GroundZ(X, Y); };
			const float Half = 200000.f, Stp = 2000.f;
			int32 Shores = 0;
			for (float Yp = -Half; Yp <= Half; Yp += Stp)
				for (float Xp = -Half; Xp <= Half; Xp += Stp)
				{
					if (Depth(Xp, Yp) <= 0.f) continue;
					for (const FVector2D& Dir : { FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1) })
					{
						const FVector2D A(Xp, Yp), B = A + Dir * Stp;
						if (Depth(B.X, B.Y) > 0.f) continue;
						++Shores;
						for (float t = 0.f; t <= Stp; t += 40.f)
						{
							const FVector2D Q = A + Dir * t;
							const float Dp = Depth(Q.X, Q.Y), D = FVector2D::Distance(Q, From);
							if (Dp > 30.f && Dp < 90.f && D < Best) { Best = D; Beach = FVector(Q.X, Q.Y, Pl->GroundZ(Q.X, Q.Y) + 100.f); }
						}
					}
				}
			Check(TEXT("exit_beach_found"), Best < 1e9f, FString::Printf(TEXT("dist=%.0f shores=%d"), Best, Shores));
			if (Best < 1e9f)
			{
				if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld())) VF->EnsureLoadedAround(Beach, 3000.f);
				P->TeleportTo(Beach, FRotator::ZeroRotator, false, true);
			}
		}
		Step = 21; Wait = 0.5f; return;
	}
	if (Step == 21)
	{
		Check(TEXT("exit_to_wading"), P->bWading || !P->bSwimming,
			FString::Printf(TEXT("wade=%d swim=%d mode=%d"), P->bWading ? 1 : 0, P->bSwimming ? 1 : 0,
				P->GetCharacterMovement() ? (int32)P->GetCharacterMovement()->MovementMode : -1));
		if (Pl)
		{
			const FVector Dry = Pl->DryLandNear(FVector2D(0, 0), 60.f) + FVector(0, 0, 120.f);
			if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld())) VF->EnsureLoadedAround(Dry, 3000.f);
			P->TeleportTo(Dry, FRotator::ZeroRotator, false, true);
		}
		Step = 22; Wait = 0.4f; return;
	}
	if (Step == 22)
	{
		Check(TEXT("exit_to_dry_land"), !P->bSwimming && !P->bWading && P->GetCharacterMovement() && P->GetCharacterMovement()->MovementMode != MOVE_Flying,
			FString::Printf(TEXT("swim=%d wade=%d mode=%d"), P->bSwimming ? 1 : 0, P->bWading ? 1 : 0,
				P->GetCharacterMovement() ? (int32)P->GetCharacterMovement()->MovementMode : -1));
		Step = 30; return;
	}
	// ---------------------------------------------------------------- v0.21 the real world
	UXeniaObjects* O = UXeniaObjects::Get(this);
	auto OreSum = [&]() { return P->OreCount[0] + P->OreCount[1] + P->OreCount[2] + P->OreCount[3]; };
	auto ItemCount = [&](int32 K) { int32 N = 0; if (P) for (const FXeniaItem& It : P->Inv) if (It.Kind == K) N += It.Count; return N; };
	auto YieldSum = [&]() { return OreSum() + (P ? P->WoodCount + P->StoneCount : 0) + ItemCount(Xenia::IT_Stone) + ItemCount(Xenia::IT_Wood); };
	if (Step == 30)
	{
		Check(TEXT("world_objects_registered"), O && O->NumSets() >= 20 && O->NumInstances() >= 1000,   // plants stream in round you now (epic biomes), not the whole planet at once
			FString::Printf(TEXT("sets=%d instances=%d"), O ? O->NumSets() : 0, O ? O->NumInstances() : 0));
		// the nearest loose rock to the landing: stand beside it and mine it with a real trace
		UInstancedStaticMeshComponent* C = O ? O->FindSet(XeniaObj::K_Rock, 50) : nullptr;
		float Best = 1e12f;
		if (C) for (int32 i = 0; i < C->GetInstanceCount(); ++i)
		{
			FTransform Tr; C->GetInstanceTransform(i, Tr, true);
			const float D = Tr.GetLocation().SizeSquared2D();
			if (D < Best && Tr.GetScale3D().X < 1.6f && !O->IsGone(C, i)) { Best = D; ObjI = i; ObjAt = Tr.GetLocation(); }   // not one an earlier run broke (it regrows later)
		}
		ObjC = C;
		Check(TEXT("rock_found"), C && ObjI >= 0, FString::Printf(TEXT("idx=%d at=%s"), ObjI, *ObjAt.ToCompactString()));
		if (C && ObjI >= 0) P->TeleportTo(ObjAt + FVector(-260.f, 0.f, 160.f), FRotator::ZeroRotator, false, true);
		Ore0 = YieldSum();
		Step = 31; Wait = 0.6f; return;
	}
	if (Step == 31)
	{
		UInstancedStaticMeshComponent* C = ObjC.Get();
		int32 Hits = 0; float Hp0 = -1.f, Hp1 = -1.f;
		if (C && O)
		{
			Hp0 = O->HpOf(C, ObjI);
			FTransform Tr; C->GetInstanceTransform(ObjI, Tr, true);
			const FVector From = P->GetActorLocation() + FVector(0, 0, 40.f);
			for (int32 k = 0; k < 6; ++k)
			{
				FHitResult H; FCollisionQueryParams Q(TEXT("V21Mine"), false, P);
				if (GetWorld()->LineTraceSingleByChannel(H, From, Tr.GetLocation() + FVector(0, 0, 20.f), ECC_Visibility, Q) && H.GetComponent() == C && H.Item == ObjI)
				{ XeniaObj::Damage(H, 60.f, P, true); ++Hits; }
			}
			Hp1 = O->HpOf(C, ObjI);
		}
		Check(TEXT("beam_trace_mines_rock"), Hits >= 1 && Hp1 < Hp0 && YieldSum() > Ore0,
			FString::Printf(TEXT("hits=%d hp %.0f->%.0f yield %d->%d"), Hits, Hp0, Hp1, Ore0, YieldSum()));
		// finish it with the beam: it breaks, disappears and drops chunks
		if (C && O) O->Damage(C, ObjI, 100000.f, P, true, ObjAt, FVector::UpVector);
		Step = 32; Wait = 0.4f; return;
	}
	if (Step == 32)
	{
		UInstancedStaticMeshComponent* C = ObjC.Get();
		int32 Chunks = 0;
		AXeniaDebris* Near = nullptr;
		for (TActorIterator<AXeniaDebris> It(GetWorld()); It; ++It) if (It->IsPickup()) { ++Chunks; Near = *It; }
		FTransform Tr; if (C) C->GetInstanceTransform(ObjI, Tr, true);
		Check(TEXT("rock_breaks"), C && O && O->IsGone(C, ObjI) && Tr.GetLocation().Z < ObjAt.Z - 10000.f, FString::Printf(TEXT("gone=%d z=%.0f"), C && O && O->IsGone(C, ObjI) ? 1 : 0, Tr.GetLocation().Z));
		Check(TEXT("rock_drops_chunks"), Chunks >= 1, FString::Printf(TEXT("chunks=%d"), Chunks));
		Ore0 = YieldSum();
		if (Near) P->TeleportTo(Near->GetActorLocation() + FVector(0, 0, 100.f), FRotator::ZeroRotator, false, true);
		Step = 33; Wait = 1.2f; return;
	}
	if (Step == 33)
	{
		if (YieldSum() <= Ore0 && ChunkTries++ < 10)
		{
			// a chunk can still be tumbling down the slope: walk onto it again
			for (TActorIterator<AXeniaDebris> It(GetWorld()); It; ++It) if (It->IsPickup()) { P->TeleportTo(It->GetActorLocation() + FVector(0, 0, 100.f), FRotator::ZeroRotator, false, true); break; }
			Wait = 0.3f; return;
		}
		Check(TEXT("chunk_pickup"), YieldSum() > Ore0, FString::Printf(TEXT("yield %d->%d"), Ore0, YieldSum()));
		// a plant is harvested, a tree is felled by gunfire, a site wall is broken by a blast
		int32 Ok = 0; FString D;
		for (uint8 K : { (uint8)XeniaObj::K_Plant, (uint8)XeniaObj::K_Tree, (uint8)XeniaObj::K_Crystal })
		{
			UInstancedStaticMeshComponent* C = O ? O->FindSet(K, 5) : nullptr;
			const int32 Before = OreSum();
			if (C) { O->Damage(C, 0, 100000.f, P, K != XeniaObj::K_Tree, FVector::ZeroVector, FVector::UpVector); }
			const bool bGone = C && O->IsGone(C, 0);
			Ok += bGone ? 1 : 0;
			D += FString::Printf(TEXT("%s=%d(yield+%d) "), XeniaObj::Info(K).Name, bGone ? 1 : 0, YieldSum() - Before);
		}
		Check(TEXT("plants_trees_reeds_break"), Ok == 3, D);
		UInstancedStaticMeshComponent* Wall = O ? O->FindSet(XeniaObj::K_Stone, 10) : nullptr;
		const int32 TargetIdx = 0;
		int32 Broke = 0, Hits = 0; float Hp0 = -1.f, Hp1 = -1.f;
		if (Wall && Wall->GetInstanceCount() > TargetIdx)
		{
			FTransform Tr; Wall->GetInstanceTransform(TargetIdx, Tr, true);
			const int32 Gone0 = O->NumGone();
			Hp0 = O->HpOf(Wall, TargetIdx);
			for (int32 k = 0; k < 40 && !O->IsGone(Wall, TargetIdx); ++k) Hits += XeniaObj::Radial(GetWorld(), Tr.GetLocation(), 500.f, 400.f, P);
			Hp1 = O->HpOf(Wall, TargetIdx);
			Broke = O->NumGone() - Gone0;
		}
		Check(TEXT("blast_breaks_walls"), Broke >= 1, FString::Printf(TEXT("walls_broken=%d hits=%d hp %.0f->%.0f set=%s"), Broke, Hits, Hp0, Hp1, Wall ? *Wall->GetName() : TEXT("none")));
		if (O) O->SaveNow();
		const UXeniaSave* Sv = UXeniaSave::Get();
		Check(TEXT("changes_saved"), Sv && O && Sv->WorldObjects.Num() == O->NumChanged() && O->NumChanged() >= 5, FString::Printf(TEXT("saved=%d changed=%d"), Sv ? Sv->WorldObjects.Num() : -1, O ? O->NumChanged() : -1));
		AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
		Check(TEXT("changes_replicated_array"), GS && O && GS->ObjDeltas.Items.Num() == O->NumChanged(), FString::Printf(TEXT("deltas=%d"), GS ? GS->ObjDeltas.Items.Num() : -1));
		P->TeleportTo(FVector(0, 0, 200.f), FRotator::ZeroRotator, false, true);
		if (O) O->ForceRegrowAll();
		Step = 34; Wait = 3.f; return;
	}
	if (Step == 34)
	{
		UInstancedStaticMeshComponent* C = ObjC.Get();
		FTransform Tr; if (C) C->GetInstanceTransform(ObjI, Tr, true);
		Check(TEXT("regrows"), O && O->NumChanged() == 0 && C && !O->IsGone(C, ObjI) && FVector::Dist(Tr.GetLocation(), ObjAt) < 5.f,
			FString::Printf(TEXT("changed=%d z=%.0f"), O ? O->NumChanged() : -1, Tr.GetLocation().Z));
		// loot is a real body: dropped from 4 m it falls and settles on the ground; over the sea it floats
		const AXeniaPlanet* Pz = AXeniaPlanet::Get(GetWorld());
		if (!Pz) { Step = 1000; return; }
		FVector Land = Pz->DryLandNear(FVector2D(6000.f, 6000.f), 100.f);
		float BestSlope = 1e9f;
		for (int32 a = 0; a < 16; ++a)
		{
			const float Ang = a * PI * 0.125f;
			const float R = 4000.f + (a % 4) * 3000.f;
			const float Tx = FMath::Cos(Ang) * R, Ty = FMath::Sin(Ang) * R;
			const float Gz = Pz->GroundZ(Tx, Ty);
			if (Gz < Pz->SeaZ(Tx, Ty) + 120.f) continue;
			const float Sl = FMath::Max(FMath::Abs(Pz->GroundZ(Tx + 150.f, Ty) - Pz->GroundZ(Tx - 150.f, Ty)),
				FMath::Abs(Pz->GroundZ(Tx, Ty + 150.f) - Pz->GroundZ(Tx, Ty - 150.f)));
			if (Sl < BestSlope) { BestSlope = Sl; Land = FVector(Tx, Ty, Gz); }
		}
		if (AXeniaVoxelField* Vf = AXeniaVoxelField::Get(GetWorld())) Vf->EnsureLoadedAround(Land, 3500.f);
		{
			FHitResult GH; FCollisionQueryParams GQ(TEXT("V21LootGround"), false, P);
			GQ.AddIgnoredActor(Pz);
			if (GetWorld()->LineTraceSingleByChannel(GH, Land + FVector(0, 0, 8000.f), Land - FVector(0, 0, 8000.f), ECC_WorldStatic, GQ)) Land = GH.ImpactPoint;
		}
		FVector SeaAt = Places.Num() ? FVector(Places[0].X, Places[0].Y, Pz->SeaZ(Places[0].X, Places[0].Y)) : FVector(0.f, -150000.f, Pz->SeaZ(0.f, -150000.f));
		if (AXeniaVoxelField* Vf = AXeniaVoxelField::Get(GetWorld())) Vf->EnsureLoadedAround(SeaAt, 2500.f);
		LootGround = Land;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		LootA = GetWorld()->SpawnActor<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), Land + FVector(0, 0, 400.f), FRotator::ZeroRotator, SP);
		LootB = GetWorld()->SpawnActor<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), SeaAt + FVector(0, 0, 300.f), FRotator::ZeroRotator, SP);
		bool bHasBuggy = false;
		for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It) { bHasBuggy = true; break; }
		if (!bHasBuggy)
		{
			if (AXeniaBuggy* B = GetWorld()->SpawnActor<AXeniaBuggy>(AXeniaBuggy::StaticClass(), Land + FVector(450.f, 0.f, 120.f), FRotator::ZeroRotator, SP))
				B->Tags.Add(TEXT("V21TestTempBuggy"));
		}
		Step = 35; Wait = 5.f; return;
	}
	if (Step == 35)
	{
		const AXeniaPlanet* Pz = AXeniaPlanet::Get(GetWorld());
		AXeniaLootDrop* A = Cast<AXeniaLootDrop>(LootA.Get());
		AXeniaLootDrop* B = Cast<AXeniaLootDrop>(LootB.Get());
		float Gap = 9999.f;
		if (A)
		{
			FHitResult GH; FCollisionQueryParams GQ(TEXT("V21Loot"), false, A);
			if (Pz) GQ.AddIgnoredActor(Pz);
			const FVector L = A->GetActorLocation();
			if (GetWorld()->LineTraceSingleByChannel(GH, L + FVector(0, 0, 200.f), L - FVector(0, 0, 3000.f), ECC_WorldStatic, GQ)) Gap = L.Z - GH.ImpactPoint.Z;
		}
		Check(TEXT("loot_falls_and_settles"), A && Gap > -5.f && Gap < 60.f && A->IsSettled(), FString::Printf(TEXT("gap=%.0f settled=%d dropped=%.0f land=%s"), Gap, A && A->IsSettled() ? 1 : 0, A ? LootGround.Z + 400.f - A->GetActorLocation().Z : -1.f, *LootGround.ToCompactString()));
		const float Above = B && Pz ? B->GetActorLocation().Z - Pz->SeaZ(B->GetActorLocation().X, B->GetActorLocation().Y) : -9999.f;
		Check(TEXT("loot_floats_on_sea"), B && Above > -40.f && Above < 60.f, FString::Printf(TEXT("above_sea=%.0f"), Above));
		if (B) B->Destroy();
		int32 Parked = 0, Asleep = 0;
		for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It)
		{
			if (It->Driver) continue;
			++Parked;
			if (!It->IsActorTickEnabled()) ++Asleep;
		}
		Check(TEXT("parked_vehicles_stop_tick"), Parked > 0 && Asleep >= Parked - 2, FString::Printf(TEXT("asleep=%d parked=%d"), Asleep, Parked));
		Check(TEXT("settled_loot_stops_tick"), A && A->IsTickAsleep() && A->IsSettled(), FString::Printf(TEXT("tick=%d settled=%d"), A && A->IsActorTickEnabled() ? 1 : 0, A && A->IsSettled() ? 1 : 0));
		if (A && P)
		{
			A->ItemKind = 0;
			FRandomStream Rng(7); A->Gun = Xenia::RollGun(Rng, 0, 0);
			const FVector At = A->GetActorLocation() + FVector(0, 0, 90.f);
			P->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
			if (UPrimitiveComponent* Cap = P->GetCapsuleComponent()) Cap->UpdateOverlaps();
			if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(A->GetRootComponent())) Root->UpdateOverlaps();
			A->ScanOverlaps();
		}
		Step = 36; Wait = 1.5f; return;
	}
	if (Step == 36)
	{
		AXeniaLootDrop* A = Cast<AXeniaLootDrop>(LootA.Get());
		Check(TEXT("loot_pickup_from_overlap"), !IsValid(A), FString::Printf(TEXT("loot_still=%s"), *GetNameSafe(A)));
		if (IsValid(A)) A->Destroy();
		for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(TEXT("V21TestTempBuggy"))) It->Destroy();
		Step = 1000; return;
	}
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest21, Log, TEXT("XeniaWorldTest DONE pass=%d fail=%d"), Pass, Fail);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		Step = 1001;
	}
}

// while waiting on a rise/move probe, keep driving the pawn
