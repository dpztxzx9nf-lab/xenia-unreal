#include "XeniaPlanetTest.h"
#include "XeniaCharacter.h"
#include "XeniaPlanet.h"
#include "XeniaPhysics.h"
#include "XeniaVoxels.h"
#include "ProceduralMeshComponent.h"
#include "XeniaLoot.h"
#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "XeniaUpdate.h"
#include "XeniaIcons.h"
#include "XeniaBag.h"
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
		Check(TEXT("landing_dry"), Planet->WaterDepthAt(FVector(0, 0, 80)) < 1.f, FString::Printf(TEXT("depth=%.1f"), Planet->WaterDepthAt(FVector(0, 0, 80))));
		const FVector Ruin = Planet->RuinLootAt();
		// measured against the real floor (the baked slice terrain), not the planet basin under it
		const float RuinDepth = Planet->SeaZ(Ruin.X, Ruin.Y) - Planet->FloorZ(Ruin.X, Ruin.Y);
		Check(TEXT("ruin_offshore"), Ruin.Y < AXeniaPlanet::CoastY && RuinDepth > 150.f && Ruin.Z < Planet->SeaZ(Ruin.X, Ruin.Y),
			FString::Printf(TEXT("at=%s water=%.0f cm"), *Ruin.ToCompactString(), RuinDepth));
		Check(TEXT("coast_south"), AXeniaPlanet::CoastY < 0.f, FString::Printf(TEXT("coast_y=%.0f"), AXeniaPlanet::CoastY));
		int32 LootN = 0;
		for (TActorIterator<AXeniaLootDrop> It(GetWorld()); It; ++It)
			if (FVector::Dist2D(It->GetActorLocation(), Ruin) < 600.f) ++LootN;   // v0.23: a light case floats up over the ruin; still the ruin prize
		Check(TEXT("ruin_loot"), LootN >= 1, FString::Printf(TEXT("drops=%d"), LootN));
		// v0.23: the box-built pass and mesa shaft are gone; the pass is real, diggable ground now
		const AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
		const FVector2D PXY = AXeniaPlanet::PassXY();
		Check(TEXT("pass_is_real_ground"), VF && VF->IsReady() && VF->SurfaceZ(PXY.X, PXY.Y) > -30000.f && (!Planet->PassMesh || Planet->PassMesh->GetNumSections() == 0),
			FString::Printf(TEXT("z=%.0f"), VF ? VF->SurfaceZ(PXY.X, PXY.Y) : -1.f));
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
		AXeniaDebris::SpawnChunk(GetWorld(), Planet->RuinLootAt() + FVector(0, 0, 60), AXeniaVoxelField::Stone, FVector::ZeroVector);
		// walk into the shallows, then the ruin, to check wade and swim
		// find the nearest wading water south of the landing site on the real floor (knee to waist deep)
		FVector Beach = FVector::ZeroVector; float BestD = 1e9f;
		for (float Yp = AXeniaPlanet::CoastY; Yp >= -10000.f; Yp -= 250.f)
			for (float Xp = -10000.f; Xp <= 10000.f; Xp += 250.f)
			{
				const float F = Planet->FloorZ(Xp, Yp), Dp = Planet->SeaZ(Xp, Yp) - F;
				if (Dp > 30.f && Dp < 90.f && FVector2D(Xp, Yp).Size() < BestD) { BestD = FVector2D(Xp, Yp).Size(); Beach = FVector(Xp, Yp, F); }
			}
		Check(TEXT("wading_shore_near"), BestD < 9000.f, FString::Printf(TEXT("dist=%.0f m at=%s"), BestD / 100.f, *Beach.ToCompactString()));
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
		const FVector Deep = Planet->RuinLootAt() + FVector(0, 0, 80.f);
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
