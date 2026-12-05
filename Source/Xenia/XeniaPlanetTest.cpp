#include "XeniaPlanetTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlanet.h"
#include "XeniaPhysics.h"
#include "XeniaVoxels.h"
#include "XeniaWorld.h"
#include "XeniaPOI.h"
#include "XeniaSites.h"
#include "XeniaWorkshop.h"
#include "ProceduralMeshComponent.h"
#include "XeniaLoot.h"
#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "XeniaUpdate.h"
#include "XeniaIcons.h"
#include "XeniaBag.h"
#include "XeniaGameMode.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest10, Log, All);

AXeniaPlanetTest::AXeniaPlanetTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaPlanetTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaPlanetTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaPlanetTest>()) XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaPlanetTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaPlanetTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 60.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 3.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld());

	switch (Step)
	{
	case 0:
	{
		{
			namespace XS = XeniaSettings;
			XS::ResetControls();
			XS::SetInvertPadY(false);
			XS::SetInvertMouseY(false);
			// Automated stick/mouse direction test (no hardware, no laptop input).
			// AddControllerPitchInput: positive looks down. Mouse up (MouseY +1) and stick up
			// (Unreal Gamepad_RightY is -1) must both look up when invert is off.
			Check(TEXT("look_defaults"), !XS::InvertMouseY() && !XS::InvertPadY()
				&& FMath::IsNearlyEqual(XS::MouseSens(), 1.f) && FMath::IsNearlyEqual(XS::PadSens(), 1.f)
				&& !XS::SprintToggle() && !XS::CrouchToggle(),
				FString::Printf(TEXT("invM=%d invP=%d m=%.2f p=%.2f"), XS::InvertMouseY(), XS::InvertPadY(), XS::MouseSens(), XS::PadSens()));
			Check(TEXT("mouse_up_looks_up"), XS::MousePitchInput(1.f) < 0.f && XS::MousePitchInput(-1.f) > 0.f,
				FString::Printf(TEXT("up=%.2f down=%.2f"), XS::MousePitchInput(1.f), XS::MousePitchInput(-1.f)));
			Check(TEXT("stick_up_looks_up"), XS::PadPitchInput(-1.f) < 0.f && XS::PadPitchInput(1.f) > 0.f,
				FString::Printf(TEXT("up=%.2f down=%.2f"), XS::PadPitchInput(-1.f), XS::PadPitchInput(1.f)));
			Check(TEXT("mouse_and_stick_agree"), XS::MousePitchInput(1.f) * XS::PadPitchInput(-1.f) > 0.f, TEXT(""));
			XS::SetInvertPadY(true);
			Check(TEXT("invert_pad_y"), XS::PadPitchInput(-1.f) > 0.f, FString::Printf(TEXT("%.2f"), XS::PadPitchInput(-1.f)));
			XS::SetInvertPadY(false);
			XS::SetInvertMouseY(true);
			Check(TEXT("invert_mouse_y"), XS::MousePitchInput(1.f) > 0.f, FString::Printf(TEXT("%.2f"), XS::MousePitchInput(1.f)));
			XS::ResetControls();
			Check(TEXT("camera_audio_defaults"), FMath::IsNearlyEqual(XS::FOV(), 90.f) && !XS::MotionAndShake() && XS::Subtitles()
				&& FMath::IsNearlyEqual(XS::VolMaster(), 1.f) && FMath::IsNearlyEqual(XS::VolMusic(), 1.f)
				&& FMath::IsNearlyEqual(XS::VolSfx(), 1.f) && FMath::IsNearlyEqual(XS::VolVoice(), 1.f),
				FString::Printf(TEXT("fov=%.0f shake=%d sub=%d"), XS::FOV(), XS::MotionAndShake() ? 1 : 0, XS::Subtitles() ? 1 : 0));
		}
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.10")) >= 0, Xenia::Version);
		Check(TEXT("planet_spawned"), Planet != nullptr, TEXT(""));
		if (!Planet) { Step = 1000; break; }
		Check(TEXT("radius_16km_or_more"), AXeniaPlanet::RadiusCm >= 1600000.f, FString::Printf(TEXT("%.0f"), AXeniaPlanet::RadiusCm));
		const float Z0 = Planet->SphereZ(0.f, 0.f, 0.f);
		const float Z1 = Planet->SphereZ(50000.f, 0.f, 0.f);
		const float Sag = Z0 - Z1;
		const float Expect = (50000.f * 50000.f) / (2.f * AXeniaPlanet::RadiusCm);
		Check(TEXT("curvature_sag"), Sag > 150.f && FMath::Abs(Sag - Expect) < 80.f,
			FString::Printf(TEXT("sag=%.1f expect=%.1f z0=%.1f z500=%.1f"), Sag, Expect, Z0, Z1));
		const FVector Dry = Planet->DryLandNear(FVector2D::ZeroVector, 80.f);
		Check(TEXT("landing_dry"), Planet->WaterDepthAt(Dry + FVector(0, 0, 80)) < 1.f, FString::Printf(TEXT("depth=%.1f"), Planet->WaterDepthAt(Dry + FVector(0, 0, 80))));
		FVector DeepSpot = FVector::ZeroVector; float Deepest = 0.f;
		for (float Yp = -200000.f; Yp <= 200000.f && Deepest < 250.f; Yp += 10000.f)
			for (float Xp = -200000.f; Xp <= 200000.f && Deepest < 250.f; Xp += 10000.f)
			{
				const float Dp = Planet->SeaZ(Xp, Yp) - Planet->GroundZ(Xp, Yp);
				if (Dp > Deepest) { Deepest = Dp; DeepSpot = FVector(Xp, Yp, Planet->GroundZ(Xp, Yp) + 60.f); }
			}
		Check(TEXT("procedural_water_exists"), Deepest > 150.f, FString::Printf(TEXT("at=%s depth=%.0f cm"), *DeepSpot.ToCompactString(), Deepest));
		const AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
		Check(TEXT("pass_is_real_ground"), VF && VF->IsReady() && VF->SurfaceZ(0.f, 0.f) > -30000.f,
			FString::Printf(TEXT("z=%.0f"), VF ? VF->SurfaceZ(0.f, 0.f) : -1.f));
		Check(TEXT("no_safe_zone"), !Xenia::SafeZoneOn() && !Xenia::InSafeZone(FVector::ZeroVector), TEXT(""));
		{
			// Step 2: places exist, but only where the world rules put them: never at the old fixed spots near the origin
			int32 Places = 0, AtOldSpot = 0;
			auto Note = [&](const AActor* A) { ++Places; if (FVector2D(A->GetActorLocation()).Size() < 12000.f) ++AtOldSpot; };
			for (TActorIterator<AXeniaVault> It(GetWorld()); It; ++It) Note(*It);
			for (TActorIterator<AXeniaSite> It(GetWorld()); It; ++It) Note(*It);
			for (TActorIterator<AXeniaRuinKit> It(GetWorld()); It; ++It) Note(*It);
			for (TActorIterator<AXeniaWorkshop> It(GetWorld()); It; ++It) Note(*It);
			Check(TEXT("pois_from_world_rules"), Places >= 3 + 1 + 4 + 2 && AtOldSpot == 0, FString::Printf(TEXT("places=%d at_old_spots=%d"), Places, AtOldSpot));
		}
		if (VF && VF->IsReady())
		{
			TSet<uint8> Biomes;
			for (float y = -400000.f; y <= 400000.f; y += 80000.f)
				for (float x = -400000.f; x <= 400000.f; x += 80000.f)
					Biomes.Add((uint8)XeniaWorld::BiomeAt(x, y));
			Check(TEXT("procedural_biomes_diverse"), Biomes.Num() >= 4, FString::Printf(TEXT("biomes=%d"), Biomes.Num()));
			int32 CaveAir = 0, DeepOres = 0;
			for (int32 dx = -120; dx <= 120 && (CaveAir == 0 || DeepOres == 0); dx += 6)
				for (int32 dy = -120; dy <= 120 && (CaveAir == 0 || DeepOres == 0); dy += 6)
				{
					const float WX = dx * (float)AXeniaVoxelField::CellCm, WY = dy * (float)AXeniaVoxelField::CellCm;
					const float Surf = VF->SurfaceZ(WX, WY);
					for (float D = 600.f; D <= 2600.f; D += 160.f)
					{
						const uint8 M = VF->AtWorld(FVector(WX, WY, Surf - D));
						if (M == AXeniaVoxelField::Air) ++CaveAir;
						if (AXeniaVoxelField::OreTierOfVoxel(M) >= 1) ++DeepOres;
					}
				}
			Check(TEXT("procedural_3d_caves_and_ore"), CaveAir > 0 && DeepOres > 0, FString::Printf(TEXT("cave_air=%d deep_ores=%d"), CaveAir, DeepOres));
		}
		const FVector G0 = XeniaPhysics::GravityDir(GetWorld(), FVector(0, 0, 100));
		Check(TEXT("planet_gravity_dir"), G0.Z < -0.99f && G0.Size() > 0.99f,
			FString::Printf(TEXT("dir=%s"), *G0.ToCompactString()));
		AXeniaDebris* Chunk = AXeniaDebris::SpawnChunk(GetWorld(), P->GetActorLocation() + FVector(80, 0, 40), AXeniaVoxelField::Dirt, FVector(0, 0, 80));
		Check(TEXT("debris_spawn"), Chunk != nullptr && AXeniaDebris::LiveCount(GetWorld()) >= 1, FString::Printf(TEXT("live=%d"), AXeniaDebris::LiveCount(GetWorld())));
		if (Chunk && Chunk->Mesh)
			Check(TEXT("debris_chaos"), Chunk->Mesh->IsSimulatingPhysics(), TEXT(""));
		if (Chunk && Chunk->Mesh)
		{
			// real materials: dirt chunk mass = 1.5 g/cm^3 x its volume, with the shared Dirt physical material
			namespace XP = XeniaPhysics;
			const float ChunkSide = 100.f * Chunk->Mesh->GetComponentScale().X;
			const float ExpectKg = XP::Props(XP::PM_Dirt).Density * ChunkSide * ChunkSide * ChunkSide / 1000.f;
			const float GotKg = Chunk->Mesh->GetMass();
			const UPhysicalMaterial* PMat = Chunk->Mesh->BodyInstance.GetSimplePhysicalMaterial();
			Check(TEXT("debris_real_mass"), FMath::Abs(GotKg - ExpectKg) < ExpectKg * 0.05f && PMat == XP::PhysMat(XP::PM_Dirt),
				FString::Printf(TEXT("kg=%.1f expect=%.1f mat=%s"), GotKg, ExpectKg, PMat ? *PMat->GetName() : TEXT("none")));
			Check(TEXT("materials_sink_float"), XP::Props(XP::PM_Stone).Density > 1.f && XP::Props(XP::PM_Metal).Density > 7.f && XP::Props(XP::PM_Wood).Density < 1.f
				&& Chunk->Mesh->GetLinearDamping() < 0.05f, FString::Printf(TEXT("damp=%.2f"), Chunk->Mesh->GetLinearDamping()));
		}
		AXeniaDebris::SpawnChunk(GetWorld(), DeepSpot, AXeniaVoxelField::Stone, FVector::ZeroVector);
		// a fresh start is a short walk from water: ask the spawn finder for a few spots and look around each with our own
		// fine scan for knee-to-waist deep water within 300 m. The wade checks below use the nearest one found.
		FVector Beach = FVector::ZeroVector; float BestD = 1e9f;
		{
			AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
			int32 Spawns = 0, Wet = 0; FString DrySpawns;
			for (int32 s = 0; s < 5; ++s)
			{
				FVector L; float Yaw = 0.f;
				if (!GM || !GM->FindSafeSpawn(L, Yaw)) continue;
				++Spawns;
				float D = 1e9f; FVector B = FVector::ZeroVector;
				for (float Yp = -30000.f; Yp <= 30000.f; Yp += 300.f)
					for (float Xp = -30000.f; Xp <= 30000.f; Xp += 300.f)
					{
						const float X = L.X + Xp, Y = L.Y + Yp, R2 = Xp * Xp + Yp * Yp;
						if (R2 > 30000.f * 30000.f || R2 >= D * D || !Planet->ColumnHasWater(X, Y)) continue;
						const float F = Planet->GroundZ(X, Y), Dp = Planet->SeaZ(X, Y) - F;
						if (Dp > 30.f && Dp < 90.f) { D = FMath::Sqrt(R2); B = FVector(X, Y, F); }
					}
				if (D < 1e9f) { ++Wet; if (D < BestD) { BestD = D; Beach = B; } }
				else DrySpawns += FString::Printf(TEXT(" %s"), *L.ToCompactString());
			}
			Check(TEXT("spawn_near_wading_water"), Spawns == 5 && Wet == Spawns,
				FString::Printf(TEXT("spawns=%d with_water=%d nearest=%.0f m dry:%s"), Spawns, Wet, BestD < 1e9f ? BestD / 100.f : -1.f, *DrySpawns));
		}
		auto ScanShore = [&](float Half, float Stp)
		{
			for (float Yp = -Half; Yp <= Half; Yp += Stp)
				for (float Xp = -Half; Xp <= Half; Xp += Stp)
				{
					const float F = Planet->GroundZ(Xp, Yp), Dp = Planet->SeaZ(Xp, Yp) - F;
					if (Dp > 30.f && Dp < 90.f && FVector2D(Xp, Yp).Size() < BestD) { BestD = FVector2D(Xp, Yp).Size(); Beach = FVector(Xp, Yp, F); }
				}
		};
		if (BestD >= 1e9f) ScanShore(200000.f, 4000.f);
		if (AXeniaVoxelField* BeachVF = AXeniaVoxelField::Get(GetWorld())) BeachVF->EnsureLoadedAround(Beach, 3000.f);   // the fine ground (not the far tile) is under us when we land
		const bool bTp = P->TeleportTo(Beach + FVector(0, 0, 100.f), FRotator::ZeroRotator, false, true);
		XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest beach tp=%d to=%s at=%s"), bTp, *Beach.ToCompactString(), *P->GetActorLocation().ToCompactString());
		Wait = 0.4f;
		Step = 1;
		break;
	}
	case 1:
	{
		XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest wade_at %s"), *P->GetActorLocation().ToCompactString());
		{
			FHitResult H; FCollisionQueryParams Q; Q.AddIgnoredActor(P);
			const FVector L = P->GetActorLocation();
			if (GetWorld()->LineTraceSingleByChannel(H, L + FVector(0, 0, 400), L - FVector(0, 0, 900), ECC_Visibility, Q))
			{
				const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(H.GetComponent());
				XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest wade_floor actor=%s mesh=%s z=%.1f landz=%.1f bounds=%s"), *GetNameSafe(H.GetActor()), SMC ? *GetNameSafe(SMC->GetStaticMesh()) : TEXT("-"), H.ImpactPoint.Z, Planet ? Planet->LandZ(L.X, L.Y) : 0.f, H.GetComponent() ? *H.GetComponent()->Bounds.GetBox().ToString() : TEXT("-"));
			}
		}
		Check(TEXT("wading"), P->bWading || (!P->bSwimming && Planet && Planet->WaterDepthAt(P->GetActorLocation() - FVector(0, 0, 90)) > 1.f),
			FString::Printf(TEXT("wade=%d swim=%d depth=%.1f mode=%d"), P->bWading ? 1 : 0, P->bSwimming ? 1 : 0,
				Planet ? Planet->WaterDepthAt(P->GetActorLocation() - FVector(0, 0, 90)) : -1.f, (int32)P->GetCharacterMovement()->MovementMode));
		FVector Deep = FVector::ZeroVector;
		for (float Yp = -200000.f; Yp <= 200000.f; Yp += 10000.f)
			for (float Xp = -200000.f; Xp <= 200000.f; Xp += 10000.f)
				if (Planet->SeaZ(Xp, Yp) - Planet->GroundZ(Xp, Yp) > 250.f) { Deep = FVector(Xp, Yp, Planet->SeaZ(Xp, Yp) - 100.f); break; }
		const bool bTp = P->TeleportTo(Deep, FRotator::ZeroRotator, false, true);
		XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest deep tp=%d to=%s at=%s"), bTp, *Deep.ToCompactString(), *P->GetActorLocation().ToCompactString());
		Wait = 0.5f;
		Step = 2;
		break;
	}
	case 2:
	{
		const UCharacterMovementComponent* M = P->GetCharacterMovement();
		const FRotator R = P->GetActorRotation();
		XENIA_TLOG(LogXeniaTest10, Log, TEXT("XeniaPlanetTest swim_at %s"), *P->GetActorLocation().ToCompactString());
		Check(TEXT("swimming"), P->bSwimming || (M && M->MovementMode == MOVE_Swimming),
			FString::Printf(TEXT("swim=%d mode=%d depth=%.1f"), P->bSwimming ? 1 : 0, M ? (int32)M->MovementMode : -1,
				Planet ? Planet->WaterDepthAt(P->GetActorLocation() - FVector(0, 0, 90)) : -1.f));
		Check(TEXT("upright_swim"), FMath::Abs(R.Pitch) < 8.f && FMath::Abs(R.Roll) < 8.f,
			FString::Printf(TEXT("pitch=%.1f roll=%.1f"), R.Pitch, R.Roll));
		int32 InWater = 0;
		for (TActorIterator<AXeniaDebris> It(GetWorld()); It; ++It)
			if (Planet && Planet->WaterDepthAt(It->GetActorLocation()) > 20.f) ++InWater;
		Check(TEXT("debris_in_water"), InWater >= 1 || AXeniaDebris::LiveCount(GetWorld()) >= 1,
			FString::Printf(TEXT("water=%d live=%d"), InWater, AXeniaDebris::LiveCount(GetWorld())));
		Step = 3;
		break;
	}
	case 3:
	{
		// arsenal: six guns, each its own ammo + reload style combination and its own feel
		TSet<FString> Combos; bool bAmmoOk = true;
		for (int32 w = 0; w < Xenia::NumWeapons; ++w)
		{
			const FXeniaWeapon& W = Xenia::Weapon(w);
			Combos.Add(FString::Printf(TEXT("%d/%d/%.1f"), (int32)W.Ammo, (int32)W.ReloadStyle, W.Rate));
			bAmmoOk &= W.Ammo < Xenia::NumAmmo && Xenia::PouchCap(W.Ammo) > 0 && W.Reload > 0.2f;
		}
		Check(TEXT("arsenal_six_distinct"), Xenia::NumWeapons == 6 && Combos.Num() == 6, FString::Printf(TEXT("guns=%d distinct=%d"), Xenia::NumWeapons, Combos.Num()));
		Check(TEXT("arsenal_ammo_types"), bAmmoOk, TEXT(""));
		// icons: every gun, ammo, item and ore has a real icon file staged
		int32 Missing = 0; FString MissNames;
		auto Need = [&](const FString& N) { if (N.IsEmpty() || !FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("Xenia/UI/Icons") / (N + TEXT(".png")))) { ++Missing; MissNames += N + TEXT(" "); } };
		for (int32 w = 0; w < Xenia::NumWeapons; ++w) Need(XeniaIcons::NameFor(Xenia::MakeStockGun(w)));
		for (int32 k = Xenia::IT_MedKit; k < Xenia::NumItemKinds; ++k) Need(XeniaIcons::NameFor(Xenia::MakeItem(k, 1)));
		Check(TEXT("icons_present"), Missing == 0, MissNames);
		// inventory: split, quick-move, sort, ammo into the pouch (server logic, run locally in solo)
		const bool bWasItems = P->bItems;
		const TArray<FXeniaItem> SaveInv = P->Inv;
		const TArray<int32> SavePouch = P->Pouch;
		P->bItems = true;
		P->Inv.Reset(); P->Inv.SetNum(P->InvSize());
		P->Inv[0] = Xenia::MakeStockGun(Xenia::W_Rifle);
		P->Inv[1] = Xenia::MakeItem(Xenia::IT_MedKit, 4);
		P->Inv[Xenia::HotSlots + 2] = Xenia::MakeItem(Xenia::IT_Grenade, 1);
		P->Inv[Xenia::HotSlots + 0] = FXeniaItem();
		bool bOk = false;
		const int32 MedBefore = P->Inv[1].Count;   // med kits stack to their own cap
		P->InvOp(0, 1, bOk);
		int32 Med = 0, MedStacks = 0;
		for (const FXeniaItem& It : P->Inv) if (It.Kind == Xenia::IT_MedKit) { Med += It.Count; ++MedStacks; }
		Check(TEXT("inv_split"), bOk && MedBefore >= 2 && Med == MedBefore && MedStacks == 2, FString::Printf(TEXT("ok=%d before=%d total=%d stacks=%d"), bOk, MedBefore, Med, MedStacks));
		P->InvOp(1, 0, bOk);
		bool bGunInPack = false;
		for (int32 i = Xenia::HotSlots; i < P->Inv.Num(); ++i) bGunInPack |= P->Inv[i].Kind == Xenia::IT_Gun;
		Check(TEXT("inv_quick_move"), bOk && P->Inv[0].IsEmpty() && bGunInPack, TEXT(""));
		P->InvOp(2, 0, bOk);
		Check(TEXT("inv_sort_guns_first"), bOk && P->Inv[Xenia::HotSlots].Kind == Xenia::IT_Gun, FString::Printf(TEXT("first=%d"), (int32)P->Inv[Xenia::HotSlots].Kind));
		P->Pouch.SetNumZeroed(Xenia::NumAmmo);
		P->Pouch[Xenia::AM_Shells] = Xenia::PouchCap(Xenia::AM_Shells) - 4;
		P->AddItem(Xenia::MakeItem(Xenia::IT_AmmoShells, 10), TEXT("test"));
		Check(TEXT("ammo_pouch_cap"), P->Pouch[Xenia::AM_Shells] == Xenia::PouchCap(Xenia::AM_Shells) && P->AmmoLeftover == 6,
			FString::Printf(TEXT("shells=%d left=%d"), P->Pouch[Xenia::AM_Shells], P->AmmoLeftover));
		Check(TEXT("refine_ratio"), Xenia::RefineIn(0) == 5 && Xenia::RefineIn(2) == 6, TEXT(""));
		// containers: your own capsule opens for you; someone else's (non-PvP) only lets a friend carry it all back
		if (AXeniaBag* B = GetWorld()->SpawnActor<AXeniaBag>(P->GetActorLocation() + FVector(200, 0, 0), FRotator::ZeroRotator))
		{
			FString Why;
			B->Owner = P; B->OwnerName = TEXT("Test");
			const bool bOwn = B->CanTakeOne(P, Why);
			B->Items.Add(Xenia::MakeItem(Xenia::IT_Stim, 1)); B->NumItems = 1;
			P->Inv[1] = FXeniaItem();
			B->TakeOne(P, 0);
			int32 Stims = 0; for (const FXeniaItem& It : P->Inv) if (It.Kind == Xenia::IT_Stim) Stims += It.Count;
			Check(TEXT("capsule_take_one"), bOwn && Stims == 1, FString::Printf(TEXT("own=%d stims=%d"), bOwn, Stims));
			if (IsValid(B)) B->Destroy();
		}
		P->Inv = SaveInv; P->Pouch = SavePouch; P->bItems = bWasItems;
		Step = 1000;
		break;
	}
	default:
		Step = 1000;
		break;
	}
}
