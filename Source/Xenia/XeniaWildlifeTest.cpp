#include "XeniaWildlifeTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlayerController.h"
#include "XeniaGameMode.h"
#include "XeniaPlanet.h"
#include "XeniaWildlife.h"
#include "XeniaExtract.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "XeniaCave.h"
#include "XeniaVoxels.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/DamageType.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest15, Log, All);

AXeniaWildlifeTest::AXeniaWildlifeTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaWildlifeTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaWildlifeTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaWildlifeTest>()) XENIA_TLOG(LogXeniaTest15, Log, TEXT("XeniaWildlifeTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaWildlifeTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest15, Log, TEXT("XeniaWildlifeTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static void Put(AXeniaCharacter* C, const FVector& At)
{
	if (!C) return;
	if (AXeniaVoxelField* VF = AXeniaVoxelField::Get(C->GetWorld())) VF->EnsureLoadedAround(At, 3000.f);   // far ground is query-only: load the real ground first
	C->TeleportTo(At, C->GetActorRotation(), false, true);
	C->GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

static TArray<AXeniaCreature*> HerdOf(AXeniaWildlife* Wild, int32 H)
{
	TArray<AXeniaCreature*> Out;
	if (Wild) for (const TWeakObjectPtr<AXeniaCreature>& C : Wild->All) if (C.IsValid() && !C->bDead && C->Herd == H) Out.Add(C.Get());
	return Out;
}

// where a herd's animals really are (the herd centre only follows them while someone is near)
static FVector HerdMid(AXeniaWildlife* Wild, int32 H)
{
	FVector S = FVector::ZeroVector; int32 N = 0;
	for (AXeniaCreature* C : HerdOf(Wild, H)) { S += C->GetActorLocation(); ++N; }
	return N ? S / N : (Wild && Wild->Herds.IsValidIndex(H) ? Wild->Herds[H].Center : FVector::ZeroVector);
}

// a spot about R from A on A's own level (animals can stand on mesas; don't drop the player off the edge)
static FVector LevelSpotNear(const AXeniaPlanet* Pl, const AActor* A, float R)
{
	const FVector L = A->GetActorLocation();
	for (int32 d = 0; d < 16; ++d)
	{
		const float B = d * PI / 8.f;
		const FVector C = L + FVector(FMath::Cos(B), FMath::Sin(B), 0.f) * R;
		if (FMath::Abs(Pl->FloorZ(C.X, C.Y) - Pl->FloorZ(L.X, L.Y)) < 80.f) return FVector(C.X, C.Y, L.Z + 120.f);
	}
	return L + FVector(R, 0, 150.f);
}

static int32 Fleeing(const TArray<AXeniaCreature*>& Hs) { int32 N = 0; for (const AXeniaCreature* C : Hs) if (C->State == AXeniaCreature::S_Flee) ++N; return N; }

static int32 WildCountKind(const AXeniaCharacter* P, int32 K) { int32 N = 0; for (const FXeniaItem& It : P->Inv) if (It.Kind == K) N += It.Count; return N; }

void AXeniaWildlifeTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	if (FMath::FloorToInt(T / 3.f) != FMath::FloorToInt((T - Dt) / 3.f)) Xenia::TestFileLog(FString::Printf(TEXT("XeniaWildlifeTest tick T=%.0f step=%d"), T, Step));
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 240.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step == 100 && Wait > 0.f) ++Shot;   // net client: count frames while waiting
	if (Step < 1000 && (!P || T < 5.f || Wait > 0.f)) return;
	if (Step < 1000 && P->bDead) { Check(TEXT("player_died"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest15, Log, TEXT("XeniaWildlifeTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (Dummy.IsValid()) Dummy->Destroy();
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	AXeniaWildlife* Wild = AXeniaWildlife::Get(W);
	if (!Pl) return;
	auto Ground = [&](const FVector2D& XY) { FVector G = Pl->DryLandNear(XY, 100.f); G.Z = Pl->FloorZ(G.X, G.Y); return G; };
	AXeniaCharacter* D = Dummy.Get();

	// ---- as a network client: the animals near us replicate, move and are built (not just invisible capsules)
	if (Step == 0 && GetNetMode() == NM_Client)
	{
		Before.Reset();
		int32 N = 0, Built = 0;
		for (TActorIterator<AXeniaCreature> It(W); It; ++It) { ++N; Before.Add(It->GetActorLocation()); Built += It->GetComponents().Num() > 10; }
		Check(TEXT("net_animals_replicated"), N >= 5, FString::Printf(TEXT("n=%d"), N));
		Check(TEXT("net_animals_have_bodies"), N > 0 && Built == N, FString::Printf(TEXT("built=%d/%d"), Built, N));
		Step = 100; Wait = 12.f; PollT = 0.f; Shot = 0; return;
	}
	if (Step == 100)
	{
		XENIA_TLOG(LogXeniaTest15, Log, TEXT("XeniaWildlifeTest INFO net_client_fps=%.1f"), Shot / 12.f);
		int32 i = 0, Moved = 0;
		for (TActorIterator<AXeniaCreature> It(W); It; ++It, ++i) if (Before.IsValidIndex(i) && FVector::Dist2D(Before[i], It->GetActorLocation()) > 100.f) ++Moved;
		Check(TEXT("net_animals_move"), Moved >= 1, FString::Printf(TEXT("moved=%d/%d"), Moved, i));
		Step = 1000; return;
	}

	switch (Step)
	{
	case 0:
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.15")) >= 0, Xenia::Version);
		Check(TEXT("wild_items"), Xenia::IsWildItem(Xenia::IT_Meat) && Xenia::IsWildItem(Xenia::IT_Horn) && !Xenia::IsCraftableItem(Xenia::IT_Hide) && FString(Xenia::ItemName(Xenia::IT_Meat)) == TEXT("Raw Meat") && Xenia::WildBankTier(Xenia::IT_Hide) == 0, TEXT(""));
		// ---- the planet is alive
		const int32 All = AXeniaWildlife::CountAlive(W), Pr = AXeniaWildlife::CountAlive(W, (int32)EXeniaSpecies::Stalkhorn);
		bool bEvery = true; FString Per;
		for (int32 s = 0; s < (int32)EXeniaSpecies::Num; ++s) { const int32 N = AXeniaWildlife::CountAlive(W, s); bEvery &= N > 0; Per += FString::Printf(TEXT("%s=%d "), XeniaWild::Name((EXeniaSpecies)s), N); }
		Check(TEXT("wildlife_spawned"), Wild && All >= 80 && Pr >= 4 && bEvery, FString::Printf(TEXT("all=%d herds=%d %s"), All, Wild ? Wild->Herds.Num() : 0, *Per));
		{
			// rule-placed homes: Gloomites down in real cave chambers, Windkites riding high over the land
			int32 Gl = 0, GlDeep = 0, Wk = 0, WkHigh = 0; const AXeniaPlanet* Pz = AXeniaPlanet::Get(GetWorld());
			for (TActorIterator<AXeniaCreature> It(GetWorld()); It; ++It)
			{
				const FVector L = It->GetActorLocation();
				if (It->Species == EXeniaSpecies::Gloomite) { ++Gl; GlDeep += XeniaCaves::Underground(GetWorld(), L); }
				if (It->Species == EXeniaSpecies::Windkite && Pz) { ++Wk; WkHigh += L.Z > Pz->GroundZ(L.X, L.Y) + 800.f; }
			}
			Check(TEXT("cave_and_sky_homes"), Gl >= 2 && GlDeep == Gl && Wk >= 2 && WkHigh == Wk, FString::Printf(TEXT("gloomites=%d underground=%d windkites=%d aloft=%d"), Gl, GlDeep, Wk, WkHigh));
		}
		if (!Wild) { Step = 1000; return; }
		// no landing: a fresh wild spawn is a short walk from grazing animals
		float Nearest = 1e9f; FVector SpawnAt = FVector::ZeroVector; float SpawnYaw = 0.f;
		const AXeniaGameMode* SGM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
		const bool bSpawn = SGM && SGM->FindSafeSpawn(SpawnAt, SpawnYaw);
		if (bSpawn) for (const TWeakObjectPtr<AXeniaCreature>& C : Wild->All)
			if (C.IsValid() && !C->IsPredator() && !C->IsSea() && !C->IsCave()) Nearest = FMath::Min(Nearest, FVector::Dist2D(C->GetActorLocation(), SpawnAt));
		Check(TEXT("spawn_near_life"), bSpawn && Nearest < 45000.f, FString::Printf(TEXT("spawn=%s nearest_m=%.0f"), *SpawnAt.ToCompactString(), Nearest / 100.f));
		// the right animals in the right places: every grazing herd is the species its biome calls for, and it is really there
		{
			bool bRight = true; int32 Herds = 0; TSet<uint8> Biomes; FString RegTxt;
			for (const AXeniaWildlife::FHerd& H : Wild->Herds)
			{
				if (H.Species != EXeniaSpecies::Dunehorn && H.Species != EXeniaSpecies::Glassback && H.Species != EXeniaSpecies::FenStrider) continue;
				// the biome the herd was placed for (its home may sit just over an edge after moving to flat dry ground)
				EXeniaBiome Bm = XeniaWorld::BiomeAt(H.Home.X, H.Home.Y);
				for (int32 b = 0; b < XeniaWorld::NumBiomes; ++b) if (H.Where == XeniaWorld::BiomeInfoByIndex(b).Name) Bm = (EXeniaBiome)b;
				const EXeniaSpecies Want = (Bm == EXeniaBiome::SaltFlats || Bm == EXeniaBiome::CrystalForest || Bm == EXeniaBiome::Volcanic || Bm == EXeniaBiome::FrozenPeaks) ? EXeniaSpecies::Glassback
					: (Bm == EXeniaBiome::Swamp || Bm == EXeniaBiome::Coast || Bm == EXeniaBiome::GlowJungle || Bm == EXeniaBiome::MushroomGrove) ? EXeniaSpecies::FenStrider : EXeniaSpecies::Dunehorn;
				int32 N = 0;
				for (const TWeakObjectPtr<AXeniaCreature>& C : Wild->All) if (C.IsValid() && C->Species == H.Species && FVector2D::Distance(FVector2D(C->GetActorLocation()), FVector2D(H.Home)) < 20000.f) ++N;
				const bool bOk = H.Species == Want && N >= 4;
				bRight &= bOk; ++Herds; Biomes.Add((uint8)Bm);
				if (!bOk || RegTxt.Len() < 300) RegTxt += FString::Printf(TEXT("%s:%s=%d%s "), XeniaWorld::BiomeInfo(Bm).Name, XeniaWild::Name(H.Species), N, H.Species == Want ? TEXT("") : TEXT("(wrong)"));
			}
			Check(TEXT("region_species"), bRight && Herds >= 6 && Biomes.Num() >= 3, FString::Printf(TEXT("herds=%d biomes=%d %s"), Herds, Biomes.Num(), *RegTxt));
		}
		// far-away animals sleep (the player is at the landing)
		int32 NFarAwake = 0, NFar = 0;
		for (const TWeakObjectPtr<AXeniaCreature>& C : Wild->All) if (C.IsValid() && FVector::Dist2D(C->GetActorLocation(), P->GetActorLocation()) > 60000.f) { ++NFar; NFarAwake += C->bActive; }
		Check(TEXT("far_animals_sleep"), NFar > 40 && NFarAwake == 0, FString::Printf(TEXT("far=%d awake=%d"), NFar, NFarAwake));

		// ---- traps: the owner in a new body (respawn / rejoin) is still the owner
		TrapSpot = Ground(FVector2D(-42000.f, -30000.f));
		Check(TEXT("trap_spot_on_dry_land"), !Pl || Pl->WaterDepthAt(TrapSpot + FVector(0, 0, 20)) < 1.f, TrapSpot.ToCompactString());
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		D = W->SpawnActor<AXeniaCharacter>(AXeniaCharacter::StaticClass(), TrapSpot + FVector(0, 9000, 200), FRotator::ZeroRotator, SP);
		if (!D) { Check(TEXT("spawn_second_player"), false, TEXT("")); Step = 1000; return; }
		D->Loadout.Name = TEXT("Dummy"); D->EndProtection(TEXT("test")); P->EndProtection(TEXT("test"));
		Dummy = D;
		SP.Owner = P;
		AXeniaTurret* Tu = W->SpawnActor<AXeniaTurret>(AXeniaTurret::StaticClass(), TrapSpot, FRotator::ZeroRotator, SP);
		if (!Tu) { Check(TEXT("turret_spawn"), false, TEXT("")); Step = 1000; return; }
		Tu->SetPlacer(P);
		Tu->Placer.Reset();   // the body that placed it is gone (died, or logged out and came back)
		Turret = Tu;
		P->Health = P->MaxHealth; P->Shield = 0.f; HpBefore = P->Health;
		Put(P, TrapSpot + FVector(700, 0, 120));
		Wait = 2.5f; Step = 1; return;
	}
	case 1:
	{
		AXeniaTurret* Tu = Turret.Get();
		Check(TEXT("turret_owner_key_matches_new_body"), Tu && Xenia::TrapOwnerKey(P) == Tu->PlacerKey && Tu->PlacerNow() == P, FString::Printf(TEXT("key=%s"), Tu ? *Tu->PlacerKey : TEXT("-")));
		Check(TEXT("turret_ignores_owner_after_respawn"), Tu && Tu->Shots == 0 && P->Health >= HpBefore, FString::Printf(TEXT("shots=%d hp=%.0f"), Tu ? Tu->Shots : -1, P->Health));
		if (!Tu || !D) { Step = 4; return; }
		D->Health = D->MaxHealth = 100.f; D->Shield = 0.f;
		Put(D, TrapSpot + FVector(-700, 0, 120));
		Wait = 2.f; Step = 2; return;
	}
	case 2:
	{
		AXeniaTurret* Tu = Turret.Get();
		Check(TEXT("turret_still_shoots_others"), Tu && Tu->Shots > 0 && D && D->Health < 100.f, FString::Printf(TEXT("shots=%d hp=%.0f"), Tu ? Tu->Shots : -1, D ? D->Health : -1.f));
		if (Tu) Tu->Destroy();
		if (D) Put(D, TrapSpot + FVector(0, 9000, 200));
		const FVector M = Ground(FVector2D(TrapSpot.X, TrapSpot.Y + 3000.f));
		FActorSpawnParameters SP; SP.Owner = P; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaMine* Mi = W->SpawnActor<AXeniaMine>(AXeniaMine::StaticClass(), M, FRotator::ZeroRotator, SP);
		if (!Mi) { Check(TEXT("mine_spawn"), false, TEXT("")); Step = 4; return; }
		Mi->SetPlacer(P); Mi->Placer.Reset(); Mine = Mi;
		P->Health = P->MaxHealth; HpBefore = P->Health;
		Put(P, M + FVector(60, 0, 110));
		Wait = AXeniaMine::ArmTime + 1.5f; Step = 3; return;
	}
	case 3:
	{
		AXeniaMine* Mi = Mine.Get();
		Check(TEXT("mine_ignores_owner_after_respawn"), Mi && !Mi->bBlown && P->Health >= HpBefore, FString::Printf(TEXT("blown=%d hp=%.0f"), Mi ? Mi->bBlown : 1, P->Health));
		Put(P, P->GetActorLocation() + FVector(-1500, 0, 100));
		if (Mi && D) { D->Health = 100.f; D->Shield = 0.f; Put(D, Mi->GetActorLocation() + FVector(40, 0, 110)); }
		Wait = 2.f; Step = 4; return;
	}
	case 4:
	{
		AXeniaMine* Mi = Mine.Get();
		Check(TEXT("mine_still_blows_on_others"), (!Mi || Mi->bBlown) && D && D->Health < 100.f, FString::Printf(TEXT("blown=%d hp=%.0f"), Mi ? Mi->bBlown : 1, D ? D->Health : -1.f));
		if (D) D->Destroy();
		Dummy = nullptr;
		P->Health = P->MaxHealth;
		// ---- a herd by the landing: stand 60 m off and watch
		// herds are placed by world rules (sea life, flocks and predators too): watch the two nearest land grazing herds of 3 or more
		{
			TArray<TPair<float, int32>> Gr;
			for (int32 h = 0; h < Wild->Herds.Num(); ++h)
			{
				const XeniaWild::FSpecies& Sp = XeniaWild::Species(Wild->Herds[h].Species);
				if (Sp.bPredator || Sp.bSea || Sp.bSky || Sp.bCave || HerdOf(Wild, h).Num() < 3) continue;
				bool bNearPred = false;   // a predator next door keeps a herd on edge: watch a quiet one
				for (const TWeakObjectPtr<AXeniaCreature>& Q : Wild->All)
					if (Q.IsValid() && Q->IsPredator() && !Q->IsSea() && FVector::Dist2D(Q->GetActorLocation(), HerdMid(Wild, h)) < 9000.f) bNearPred = true;
				if (!bNearPred) Gr.Add({ FVector::Dist2D(Wild->Herds[h].Center, P->GetActorLocation()), h });
			}
			Gr.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			HA = Gr.Num() > 0 ? Gr[0].Value : 0; HB = Gr.Num() > 1 ? Gr[1].Value : HA;
		}
		TArray<AXeniaCreature*> H = HerdOf(Wild, HA);
		if (H.Num() < 3) { Check(TEXT("grazing_herd"), false, FString::Printf(TEXT("n=%d"), H.Num())); Step = 1000; return; }
		const FVector C = HerdMid(Wild, HA);
		const FVector Off = (FVector(C.X, C.Y, 0.f).GetSafeNormal2D()) * -6000.f;
		Put(P, Ground(FVector2D(C.X + Off.X, C.Y + Off.Y)) + FVector(0, 0, 120));
		Before.Reset(); for (AXeniaCreature* A : H) Before.Add(A->GetActorLocation());
		Wait = 14.f; Step = 5; return;
	}
	case 5:
	{
		TArray<AXeniaCreature*> H = HerdOf(Wild, HA);
		int32 Moved = 0; int32 Grazing = 0;
		for (int32 i = 0; i < H.Num() && i < Before.Num(); ++i) { Moved += FVector::Dist2D(H[i]->GetActorLocation(), Before[i]) > 150.f; Grazing += H[i]->State == AXeniaCreature::S_Graze; }
		Check(TEXT("grazers_wander"), Moved >= 1, FString::Printf(TEXT("moved=%d/%d grazing_now=%d"), Moved, H.Num(), Grazing));
		Check(TEXT("herd_calm_at_60m"), Fleeing(H) == 0, FString::Printf(TEXT("fleeing=%d"), Fleeing(H)));
		if (H.Num() == 0) { Step = 1000; return; }
		AXeniaCreature* Nr = H[0];
		for (AXeniaCreature* A : H) if (FVector::Dist2D(A->GetActorLocation(), P->GetActorLocation()) < FVector::Dist2D(Nr->GetActorLocation(), P->GetActorLocation())) Nr = A;
		const FVector To = (Nr->GetActorLocation() - P->GetActorLocation()).GetSafeNormal2D();
		Put(P, Nr->GetActorLocation() - To * 700.f + FVector(0, 0, 120));   // walk right up to it
		Wait = 1.f; Step = 6; return;
	}
	case 6:
	{
		TArray<AXeniaCreature*> H = HerdOf(Wild, HA);
		Check(TEXT("herd_bolts_from_player"), Fleeing(H) >= FMath::Min(3, H.Num()), FString::Printf(TEXT("fleeing=%d/%d"), Fleeing(H), H.Num()));
		FleeP = P->GetActorLocation();
		DistBefore = 0.f; for (AXeniaCreature* A : H) DistBefore += FVector::Dist2D(A->GetActorLocation(), P->GetActorLocation()) / FMath::Max(1, H.Num());
		Wait = 3.f; Step = 7; return;
	}
	case 7:
	{
		TArray<AXeniaCreature*> H = HerdOf(Wild, HA);
		float After = 0.f; for (AXeniaCreature* A : H) After += FVector::Dist2D(A->GetActorLocation(), P->GetActorLocation()) / FMath::Max(1, H.Num());
		FString St = FString::Printf(TEXT("p_moved=%.0f "), FVector::Dist2D(FleeP, P->GetActorLocation())); for (AXeniaCreature* A : H) St += FString::Printf(TEXT("%d/%.0f/%.0f "), A->State, A->Speed, FVector::Dist2D(A->GetActorLocation(), P->GetActorLocation()) / 100.f);
		Check(TEXT("herd_runs_away"), After > DistBefore + 1000.f, FString::Printf(TEXT("avg_dist_m %.0f -> %.0f state/speed %s"), DistBefore / 100.f, After / 100.f, *St));
		// the other landing herd: 35 m off, then a gunshot
		const FVector C = HerdMid(Wild, HB);
		const FVector Off = (FVector(C.X, C.Y, 0.f).GetSafeNormal2D()) * -3500.f;
		Put(P, Ground(FVector2D(C.X + Off.X, C.Y + Off.Y)) + FVector(0, 0, 120));
		Wait = 1.f; Step = 8; return;
	}
	case 8:
	{
		TArray<AXeniaCreature*> H = HerdOf(Wild, HB);
		const int32 Was = Fleeing(H);
		if (AXeniaGameMode* GM = W->GetAuthGameMode<AXeniaGameMode>()) GM->ReportNoise(P->GetActorLocation(), 3200.f, P);
		Check(TEXT("herd_calm_before_shot"), Was == 0, FString::Printf(TEXT("fleeing=%d"), Was));
		Wait = 0.6f; Step = 9; return;
	}
	case 9:
	{
		TArray<AXeniaCreature*> H = HerdOf(Wild, HB);
		Check(TEXT("gunshot_spooks_herd"), H.Num() > 0 && Fleeing(H) >= FMath::Min(3, H.Num()), FString::Printf(TEXT("fleeing=%d/%d"), Fleeing(H), H.Num()));
		// ---- the landing Stalkhorn and a lone grazer
		AXeniaCreature* Pr = nullptr;
		for (int32 h = 0; h < Wild->Herds.Num() && !Pr; ++h) if (Wild->Herds[h].Species == EXeniaSpecies::Stalkhorn) { TArray<AXeniaCreature*> M = HerdOf(Wild, h); if (M.Num()) Pr = M[0]; }
		if (!Pr) { Check(TEXT("predator_found"), false, TEXT("")); Step = 1000; return; }
		Pred = Pr;
		const FVector PL = Pr->GetActorLocation();
		Put(P, Ground(FVector2D(PL.X + 4500.f, PL.Y)) + FVector(0, 0, 120));
		AXeniaCreature* G = Wild->SpawnOne(EXeniaSpecies::Dunehorn, Ground(FVector2D(PL.X, PL.Y + 1400.f)), -1);
		Prey = G;
		Pr->StateT = 0.f; Pr->ChaseT = 0.f;
		bHunted = false; PollT = 0.f;
		Step = 10; return;
	}
	case 10:
	{
		AXeniaCreature* Pr = Pred.Get(); AXeniaCreature* G = Prey.Get();
		PollT += Dt;
		if (Pr && G && Pr->Prey.Get() == G) bHunted = true;
		if (!Pr || !G || G->bDead || PollT > 40.f)
		{
			Check(TEXT("predator_hunts_grazer"), bHunted, FString::Printf(TEXT("t=%.1f"), PollT));
			Check(TEXT("predator_kills_grazer"), G && G->bDead, FString::Printf(TEXT("t=%.1f bites=%d dist_m=%.0f"), PollT, Pr ? Pr->Bites : -1, Pr && G ? FVector::Dist2D(Pr->GetActorLocation(), G->GetActorLocation()) / 100.f : -1.f));
			if (!Pr) { Step = 1000; return; }
			if (G && !G->bDead) G->Die(Pr);
			// walk up to it (outside the safe zone)
			P->Health = P->MaxHealth; P->Shield = 0.f; HpBefore = P->Health;
			Put(P, LevelSpotNear(Pl, Pr, 600.f));
			PollT = 0.f; Step = 11;
		}
		return;
	}
	case 11:
	{
		AXeniaCreature* Pr = Pred.Get();
		PollT += Dt;
		if (!Pr) { Step = 1000; return; }
		if (P->Health < HpBefore || PollT > 10.f)
		{
			Check(TEXT("predator_attacks_player"), P->Health < HpBefore, FString::Printf(TEXT("t=%.1f hp=%.0f state=%d dist=%.0f dz=%.0f"), PollT, P->Health, Pr->State, FVector::Dist2D(P->GetActorLocation(), Pr->GetActorLocation()), P->GetActorLocation().Z - Pr->GetActorLocation().Z));
			P->Health = P->MaxHealth;
			Put(P, Pr->GetActorLocation() + FVector(-2500, 0, 140));
			FHitResult H; H.ImpactPoint = Pr->GetActorLocation() + FVector(0, 0, 100.f); H.Location = H.ImpactPoint;
			UGameplayStatics::ApplyPointDamage(Pr, 30.f, FVector(1, 0, 0), H, P->GetController(), P, UDamageType::StaticClass());
			Check(TEXT("predator_turns_on_shooter"), Pr->Attacker.Get() == P && !Pr->bDead, FString::Printf(TEXT("hp=%.0f"), Pr->Health));
			UGameplayStatics::ApplyPointDamage(Pr, 1000.f, FVector(1, 0, 0), H, P->GetController(), P, UDamageType::StaticClass());
			Check(TEXT("predator_dies"), Pr->bDead && Pr->State == AXeniaCreature::S_Dead, TEXT(""));
			// harvest: stand next to it, look at it
			P->bItems = true; P->Inv.Reset(); P->Inv.SetNum(P->InvSize()); P->HotSel = 0;
			Put(P, LevelSpotNear(Pl, Pr, 200.f));
			if (PC) PC->SetControlRotation((Pr->GetActorLocation() - P->GetActorLocation()).Rotation());
			Wait = 0.8f; Step = 12;
		}
		return;
	}
	case 12:
	{
		AXeniaCreature* Pr = Pred.Get();
		if (!Pr) { Step = 1000; return; }
		Check(TEXT("harvest_prompt"), P->UsePrompt().Contains(TEXT("HARVEST THE STALKHORN")), FString::Printf(TEXT("'%s' dist=%.0f dz=%.0f"), *P->UsePrompt(), FVector::Dist2D(P->GetActorLocation(), Pr->GetActorLocation()), P->GetActorLocation().Z - Pr->GetActorLocation().Z));
		P->ServerHarvest(Pr);   // as if E was pressed
		const int32 Meat = WildCountKind(P, Xenia::IT_Meat), Hide = WildCountKind(P, Xenia::IT_Hide), Horn = WildCountKind(P, Xenia::IT_Horn);
		Check(TEXT("harvest_gives_loot"), Pr->bHarvested && Meat == 2 && Hide == 3 && Horn == 1, FString::Printf(TEXT("meat=%d hide=%d horn=%d"), Meat, Hide, Horn));
		P->ServerHarvest(Pr);
		Check(TEXT("harvest_only_once"), WildCountKind(P, Xenia::IT_Meat) == 2, TEXT(""));
		const FXeniaHaul Hl = XeniaHaul::Peek(P);
		Check(TEXT("hide_banks_as_ore"), Hl.Ore.Num() > 0 && Hl.Ore[0] >= 9 && Hl.Value() > 0, FString::Printf(TEXT("ore0=%d value=%d"), Hl.Ore.Num() ? Hl.Ore[0] : -1, Hl.Value()));
		// eat the meat
		int32 Slot = -1; for (int32 i = 0; i < P->Inv.Num(); ++i) if (P->Inv[i].Kind == Xenia::IT_Meat) { Slot = i; break; }
		if (Slot > 0) { Swap(P->Inv[0], P->Inv[Slot]); }
		P->HotSel = 0; P->Health = 50.f;
		P->UseItemServer();
		Check(TEXT("eat_meat_heals"), FMath::IsNearlyEqual(P->Health, 70.f) && WildCountKind(P, Xenia::IT_Meat) == 1, FString::Printf(TEXT("hp=%.0f meat_left=%d"), P->Health, WildCountKind(P, Xenia::IT_Meat)));
		P->Health = P->MaxHealth;
		Check(TEXT("wildlife_still_populated"), AXeniaWildlife::CountAlive(W) >= 75, FString::Printf(TEXT("alive=%d"), AXeniaWildlife::CountAlive(W)));
		Put(P, Ground(FVector2D(0, 300)) + FVector(0, 0, 120));
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 1000; return; }
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
		Shot = 0; Wait = 1.f; Step = 20; return;
	}
	default: break;
	}

	// ---- screenshots (-XeniaShots with -RenderOffscreen): a herd of each kind, and a Stalkhorn
	if (Step == 20 || Step == 21)
	{
		struct FView { int32 Herd; const TCHAR* Name; float Back, Up; };
		TArray<FView> Views;
		auto FirstHerd = [&](EXeniaSpecies S, int32 Skip) { for (int32 h = 0; h < Wild->Herds.Num(); ++h) if (Wild->Herds[h].Species == S && HerdOf(Wild, h).Num() > 0 && Skip-- <= 0) return h; return -1; };
		Views.Add({ 1, TEXT("v15_dunehorn_herd"), 1600.f, 350.f });
		Views.Add({ FirstHerd(EXeniaSpecies::Glassback, 0), TEXT("v15_glassback_herd"), 2200.f, 400.f });
		Views.Add({ FirstHerd(EXeniaSpecies::FenStrider, 0), TEXT("v15_fen_striders"), 2000.f, 350.f });
		Views.Add({ FirstHerd(EXeniaSpecies::Stalkhorn, 1), TEXT("v15_stalkhorn"), 800.f, 450.f });
		Views.Add({ FirstHerd(EXeniaSpecies::Dunehorn, 3), TEXT("v15_dunehorn_far"), 1500.f, 250.f });
		if (Shot >= Views.Num() || !Cam) { Step = 1000; return; }
		const FView& Vw = Views[Shot];
		TArray<AXeniaCreature*> M = HerdOf(Wild, Vw.Herd);
		if (M.Num() == 0) { ++Shot; return; }
		if (Step == 20)
		{
			// move the player close so the herd wakes up and moves, then frame it
			FVector C = FVector::ZeroVector; for (AXeniaCreature* A : M) C += A->GetActorLocation(); C /= M.Num();
			Put(P, Ground(FVector2D(C.X + 9000.f, C.Y)) + FVector(0, 0, 150));
			const FVector From2 = C + FVector(-Vw.Back * 0.7f, -Vw.Back * 0.7f, 0.f);
			const FVector From(From2.X, From2.Y, FMath::Max3<double>(Pl->FloorZ(From2.X, From2.Y), Pl->SeaZ(From2.X, From2.Y), C.Z) + Vw.Up);
			Cam->SetActorLocationAndRotation(From, (C + FVector(0, 0, 90) - From).Rotation());
			Cam->GetCameraComponent()->SetFieldOfView(70.f);
			Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
			Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
			if (PC) PC->SetViewTarget(Cam);
			Step = 21; Wait = 2.5f; return;
		}
		FScreenshotRequest::RequestScreenshot(FString(Vw.Name) + TEXT(".png"), false, false);
		XENIA_TLOG(LogXeniaTest15, Log, TEXT("XeniaWildlifeTest SHOT %s"), Vw.Name);
		++Shot; Step = 20; Wait = 0.6f; return;
	}
}
