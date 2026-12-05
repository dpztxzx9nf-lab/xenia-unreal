#include "XeniaArtTest.h"
#include "XeniaCharacter.h"
#include "XeniaBase.h"
#include "XeniaPlanet.h"
#include "XeniaFeel.h"
#include "XeniaCave.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaWorld.h"
#include "XeniaPOI.h"
#include "XeniaVoxels.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest13, Log, All);

AXeniaArtTest::AXeniaArtTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaArtTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaArtTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaArtTest>()) XENIA_TLOG(LogXeniaTest13, Log, TEXT("XeniaArtTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaArtTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaTest13, Log, TEXT("XeniaArtTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static float Sat(const FLinearColor& C) { const float Mx = FMath::Max3(C.R, C.G, C.B), Mn = FMath::Min3(C.R, C.G, C.B); return Mx > 1e-4f ? (Mx - Mn) / Mx : 0.f; }

static bool UsesMat(UPrimitiveComponent* C, UMaterialInterface* M)
{
	if (!C || !M) return false;
	for (int32 i = 0; i < C->GetNumMaterials(); ++i)
		if (UMaterialInterface* Mi = C->GetMaterial(i)) if (Mi == M || Mi->GetBaseMaterial() == M->GetBaseMaterial()) return true;
	return false;
}

void AXeniaArtTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 150.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 5.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XeniaCaves::ForceDark = -1.f;
		for (AActor* A : Props) if (A) A->Destroy();
		XENIA_TLOG(LogXeniaTest13, Log, TEXT("XeniaArtTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	UWorld* W = GetWorld();

	if (Step == 0)
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.13")) >= 0, Xenia::Version);
		UMaterialInterface* Terr = XeniaFeel::LookMat(TEXT("M_XTerrain"));
		UMaterialInterface* Water = XeniaFeel::LookMat(TEXT("M_XWater"));
		UMaterialInterface* Prop = XeniaFeel::LookMat(TEXT("M_XColor"));
		UMaterialInterface* Rock = XeniaFeel::LookMat(TEXT("M_XRock"));
		float V = -1.f, V2 = -1.f, V3 = -1.f;
		const bool bTerrP = Terr && Terr->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("UseVC")), V);
		const bool bPropP = Prop && Prop->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Metallic")), V3);
		Check(TEXT("look_materials"), bTerrP && Water && bPropP && Rock, FString::Printf(TEXT("terrain=%d water=%d prop=%d rock=%d sat=%.2f"), Terr ? 1 : 0, Water ? 1 : 0, Prop ? 1 : 0, Rock ? 1 : 0, V2));
		// the ground (the matter field's meshes) uses the textured land material
		int32 TerrHits = 0, GroundMeshes = 0;
		if (AXeniaVoxelField* Vf = AXeniaVoxelField::Get(W))
		{
			TArray<UProceduralMeshComponent*> Gm; Vf->GetComponents(Gm);
			for (UProceduralMeshComponent* M : Gm) if (M->GetNumSections() > 0) { ++GroundMeshes; if (UsesMat(M, Terr)) ++TerrHits; }
		}
		Check(TEXT("ground_textured"), GroundMeshes > 0 && TerrHits == GroundMeshes, FString::Printf(TEXT("textured=%d of %d"), TerrHits, GroundMeshes));
		// v0.25: the old baked landing (terrain, caves, walls, dressing, painted sky) is gone from the level itself
		int32 Baked = 0;
		for (TActorIterator<AStaticMeshActor> It(W); It; ++It) ++Baked;
		Check(TEXT("no_baked_level_meshes"), Baked == 0, FString::Printf(TEXT("static_mesh_actors=%d"), Baked));
		if (AXeniaPlanet* Pl = AXeniaPlanet::Get(W))
		{
			// the walkable world is the voxel field: the planet itself builds no land mesh, only its sea
			int32 LandSections = 0;
			TArray<UProceduralMeshComponent*> PMs; Pl->GetComponents(PMs);
			for (UProceduralMeshComponent* M : PMs) if (M != Pl->WaterMesh) LandSections += M->GetNumSections();
			Check(TEXT("planet_land_replaced"), LandSections == 0 && AXeniaVoxelField::Get(W) != nullptr, FString::Printf(TEXT("land_sections=%d"), LandSections));
			UMaterialInterface* WM = Pl->WaterMesh ? Pl->WaterMesh->GetMaterial(0) : nullptr;
			Check(TEXT("sea_uses_water_material"), WM && Water && WM->GetBaseMaterial() == Water->GetBaseMaterial() && WM->GetBlendMode() == BLEND_Opaque, GetNameSafe(WM));
		}
		else Check(TEXT("planet"), false, TEXT(""));
		// base pieces: footing + deck + trim, plated walls
		AXeniaBase* B = AXeniaBase::Get(W);
		if (!B) { FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; B = W->SpawnActor<AXeniaBase>(AXeniaBase::StaticClass(), FTransform::Identity, SP); }
		auto SpawnPiece = [&](uint8 Type, const FVector& At, float Yaw) -> AXeniaPiece*
		{
			const FTransform Tr(FRotator(0, Yaw, 0), At);
			AXeniaPiece* D = W->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), Tr, B, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!D) return nullptr;
			D->Type = Type; D->Level = 1; D->Stored.SetNumZeroed(4);
			UGameplayStatics::FinishSpawningActor(D, Tr);
			Props.Add(D);
			return D;
		};
		FHitResult H; FCollisionQueryParams Q(TEXT("V13G"), false, P);
		const FVector BaseXY(1800.f, 1800.f, 0.f);
		float GZ = 100.f;
		if (W->LineTraceSingleByChannel(H, BaseXY + FVector(0, 0, 5000), BaseXY - FVector(0, 0, 5000), ECC_Visibility, Q)) GZ = H.ImpactPoint.Z;
		AXeniaPiece* F = nullptr; AXeniaPiece* Wl = nullptr;
		for (int32 x = 0; x < 2; ++x) for (int32 y = 0; y < 2; ++y) { AXeniaPiece* Fp = SpawnPiece(XeniaBase::P_Floor, BaseXY + FVector(x * 400.f, y * 400.f, GZ + 20.f), 0.f); if (!F) F = Fp; }
		Wl = SpawnPiece(XeniaBase::P_Wall, BaseXY + FVector(-200.f, 200.f, GZ + 30.f), 0.f);
		SpawnPiece(XeniaBase::P_Wall, BaseXY + FVector(200.f, 600.f, GZ + 30.f), 90.f);
		SpawnPiece(XeniaBase::P_Drill, BaseXY + FVector(400.f, 0.f, GZ + 30.f), 0.f);
		SpawnPiece(XeniaBase::P_Crate, BaseXY + FVector(0.f, 400.f, GZ + 30.f), 0.f);
		auto NumMeshes = [](AActor* A) { TArray<UStaticMeshComponent*> C; if (A) A->GetComponents(C); return C.Num(); };
		Check(TEXT("floor_has_deck_and_trim"), NumMeshes(F) >= 6, FString::Printf(TEXT("parts=%d"), NumMeshes(F)));
		Check(TEXT("wall_is_plated"), NumMeshes(Wl) >= 6, FString::Printf(TEXT("parts=%d"), NumMeshes(Wl)));
		Step = 1; Wait = 3.f; return;   // let the new ground's collision finish cooking
	}
	if (Step == 1)
	{
		// ---- THE NEW WORLD
		AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
		if (!Pl) { Check(TEXT("planet"), false, TEXT("")); Step = 2; return; }
		Check(TEXT("radius_64km"), AXeniaPlanet::RadiusCm >= 6300000.f, FString::Printf(TEXT("%.0f km"), AXeniaPlanet::RadiusCm / 100000.f));
		// v0.23: the whole walkable world is diggable matter, 10 km across
		const AXeniaVoxelField* VF = AXeniaVoxelField::Get(W);
		const float WKm = float(AXeniaVoxelField::SX) * AXeniaVoxelField::CellCm / 100000.f;
		Check(TEXT("world_ground_10km"), VF && VF->IsReady() && WKm >= 9.9f, FString::Printf(TEXT("ready=%d size_km=%.1f"), VF && VF->IsReady() ? 1 : 0, WKm));
		// no painted ring out to the horizon: nothing visible on the planet but its sea and its real props
		{
			int32 Painted = 0;
			TArray<UProceduralMeshComponent*> PMs; Pl->GetComponents(PMs);
			for (UProceduralMeshComponent* M : PMs) if (M != Pl->WaterMesh && M->IsVisible() && M->GetNumSections() > 0) ++Painted;
			Check(TEXT("no_painted_horizon"), Painted == 0, FString::Printf(TEXT("painted=%d"), Painted));
		}
		// you can walk out there: real collision 2 km north and 4 km east
		int32 Hits = 0; FString HD;
		for (const FVector2D& XY : { FVector2D(0, 200000), FVector2D(400000, 0), FVector2D(-250000, 250000), FVector2D(30000, 30000) })
		{
			FHitResult H2; FCollisionQueryParams Q2(TEXT("V13World"), false, P);
			const float Z = Pl->LandZ(XY.X, XY.Y);
			const bool bHit = W->LineTraceSingleByChannel(H2, FVector(XY, Z + 8000.f), FVector(XY, Z - 8000.f), ECC_Visibility, Q2) && FMath::Abs(H2.ImpactPoint.Z - Z) < 3000.f;
			Hits += bHit ? 1 : 0; HD += FString::Printf(TEXT("%s=%d "), *XY.ToString(), bHit ? 1 : 0);
		}
		Check(TEXT("far_ground_collides"), Hits == 4, HD);
		Check(TEXT("no_safe_zone"), !Xenia::SafeZoneOn(), TEXT(""));
		// a real sea and real coastlines: open water somewhere, and land-to-sea crossings in most directions from the landing
		{
			float Deepest = 0.f;
			for (float X = -480000.f; X <= 480000.f; X += 20000.f) for (float Y = -480000.f; Y <= 480000.f; Y += 20000.f)
				Deepest = FMath::Max(Deepest, Pl->SeaZ(X, Y) - Pl->LandZ(X, Y));
			Check(TEXT("open_ocean"), Deepest > 600.f, FString::Printf(TEXT("deepest_m=%.0f"), Deepest / 100.f));
			int32 Coast = 0;
			for (int32 a = 0; a < 8; ++a)
			{
				const FVector2D Dir(FMath::Cos(a * PI / 4.f), FMath::Sin(a * PI / 4.f));
				bool bLand = false, bSea = false;
				for (float R = 0.f; R < 480000.f; R += 5000.f)
				{
					const FVector2D Q = Dir * R; const float Z = Pl->LandZ(Q.X, Q.Y), S = Pl->SeaZ(Q.X, Q.Y);
					if (Z > S + 100.f) bLand = true; else if (bLand && Z < S - 200.f) { bSea = true; break; }
				}
				Coast += (bLand && bSea) ? 1 : 0;
			}
			Check(TEXT("coastlines"), Coast >= 4, FString::Printf(TEXT("transects=%d of 8"), Coast));
		}
		TSet<int32> Seen; float MinZ = 1e9f, MaxZ = -1e9f;
		for (float X = -480000.f; X <= 480000.f; X += 40000.f) for (float Y = -480000.f; Y <= 480000.f; Y += 40000.f)
		{
			const float Z = Pl->LandZ(X, Y) - Pl->SphereZ(X, Y, 0);
			if (Pl->LandZ(X, Y) > Pl->SeaZ(X, Y)) Seen.Add((int32)XeniaWorld::BiomeAt(X, Y));
			MinZ = FMath::Min(MinZ, Z); MaxZ = FMath::Max(MaxZ, Z);
		}
		// relief: a real peak and trough search (20 m grid over the world, then climb to the exact top and bottom)
		{
			auto H = [&](float X, float Y) { return Pl->LandZ(X, Y) - Pl->SphereZ(X, Y, 0); };
			const float Lim = XeniaWorld::WorldHalf;
			FVector2D Hi(0, 0), Lo(0, 0); float HiZ = -1e9f, LoZ = 1e9f;
			for (float X = -Lim; X <= Lim; X += 2000.f) for (float Y = -Lim; Y <= Lim; Y += 2000.f)
			{
				if (X * X + Y * Y > Lim * Lim) continue;
				const float Z = H(X, Y);
				if (Z > HiZ) { HiZ = Z; Hi = FVector2D(X, Y); }
				if (Z < LoZ) { LoZ = Z; Lo = FVector2D(X, Y); }
			}
			auto Climb = [&](FVector2D& At, float& Z, float Sign)
			{
				for (float Stp = 1000.f; Stp >= 50.f; Stp *= 0.5f)
					for (bool bMoved = true; bMoved;)
					{
						bMoved = false;
						for (int32 a = 0; a < 8; ++a)
						{
							const FVector2D N = At + FVector2D(FMath::Cos(a * PI / 4.f), FMath::Sin(a * PI / 4.f)) * Stp;
							const float Zn = H(N.X, N.Y);
							if (Sign * (Zn - Z) > 0.5f) { At = N; Z = Zn; bMoved = true; }
						}
					}
			};
			Climb(Hi, HiZ, 1.f); Climb(Lo, LoZ, -1.f);
			XENIA_TLOG(LogXeniaTest13, Log, TEXT("XeniaArtTest relief peak=%s %.0f m trough=%s %.0f m (coarse grid said %.0f m)"),
				*Hi.ToString(), HiZ / 100.f, *Lo.ToString(), LoZ / 100.f, (MaxZ - MinZ) / 100.f);
			MinZ = FMath::Min(MinZ, LoZ); MaxZ = FMath::Max(MaxZ, HiZ);
		}
		Check(TEXT("regions_varied"), Seen.Num() >= 7 && MaxZ - MinZ > 15000.f, FString::Printf(TEXT("biomes=%d relief_m=%.0f"), Seen.Num(), (MaxZ - MinZ) / 100.f));
		TSet<uint32> Pals; for (int32 i = 0; i < XeniaWorld::NumBiomes; ++i) Pals.Add(GetTypeHash(XeniaWorld::BiomeInfoByIndex(i).Palette.ToFColor(false)));
		Check(TEXT("signature_palettes"), Pals.Num() >= XeniaWorld::NumBiomes - 1, FString::Printf(TEXT("%d"), Pals.Num()));
		// the area name is the biome you are standing in, wherever that is
		{
			int32 Named = 0, Tried = 0; FString Bad;
			for (float X = -400000.f; X <= 400000.f; X += 100000.f) for (float Y = -400000.f; Y <= 400000.f; Y += 100000.f)
			{
				++Tried;
				const EXeniaBiome Bm = XeniaWorld::BiomeAt(X, Y);
				const FString Want = Bm == EXeniaBiome::Ocean ? FString(TEXT("Open Sea")) : FString(XeniaWorld::BiomeInfo(Bm).Name);
				if (XeniaWorld::AreaName(FVector(X, Y, 0)) == Want && Want.Len() > 3) ++Named; else Bad = XeniaWorld::AreaName(FVector(X, Y, 0));
			}
			Check(TEXT("area_names"), Named == Tried, FString::Printf(TEXT("%d/%d %s"), Named, Tried, *Bad));
		}
		Check(TEXT("landmarks"), Pl->LandmarkCount > 500, FString::Printf(TEXT("%d"), Pl->LandmarkCount));
		Step = 2; return;
	}
	if (Step == 2)
	{
		// ---- Brock's raid "0 / 0 LIGHT AMMO": holding a Breaker, a rejoin sends the menu loadout (VX-9 rifle)
		if (!P->bItems) P->StartTestItems();
		int32 Breaker = 0;
		for (int32 i = 0; i < Xenia::NumWeapons; ++i) if (FString(Xenia::Weapon(i).Name).Contains(TEXT("Scattergun"))) Breaker = i;
		P->Inv[0] = Xenia::MakeStockGun(Breaker); P->Inv[0].Uid = 913013; P->Inv[0].Mag = 2;
		P->EquipSlot(1); P->EquipSlot(0);
		FXeniaLoadout L = P->Loadout; L.Weapon = 0; L.bLootGun = false; L.Gun = FXeniaGun();
		P->SetLoadoutServer(L);
		const int32 BA = Xenia::Weapon(Breaker).Ammo;
		Check(TEXT("rejoin_keeps_held_gun_ammo"), P->WeaponType() == Breaker && P->AmmoType() == BA, FString::Printf(TEXT("weapon=%d (want %d) ammo=%d (want %d) held=%s"), P->WeaponType(), Breaker, P->AmmoType(), BA, *P->HeldName()));
		// out of shells mid-raid: an emergency supply, once per cooldown
		P->SyncPouch();
		if (P->Pouch.IsValidIndex(BA)) P->Pouch[BA] = 0;
		P->Rounds = 0; P->LastEmergencyAmmo = -1000.f;
		const bool bE1 = P->EmergencyAmmo();
		const int32 After1 = P->Pouch.IsValidIndex(BA) ? P->Pouch[BA] : -1;
		if (P->Pouch.IsValidIndex(BA)) P->Pouch[BA] = 0;
		P->Rounds = 0;
		const bool bE2 = P->EmergencyAmmo();
		Check(TEXT("emergency_ammo_once"), bE1 && After1 > 0 && !bE2, FString::Printf(TEXT("first=%d got=%d second=%d"), bE1, After1, bE2));
		// a raid wave tops up defenders near the base
		if (AXeniaBase* Bs = AXeniaBase::Get(W))
		{
			if (P->Pouch.IsValidIndex(BA)) P->Pouch[BA] = 0;
			P->Rounds = 0;
			const FVector Was = P->GetActorLocation();
			P->SetActorLocation(FVector(Bs->Center) + FVector(200, 200, 200), false, nullptr, ETeleportType::TeleportPhysics);
			Bs->RaidResupply();
			P->SyncPouch();
			const int32 Got = P->Pouch.IsValidIndex(BA) ? P->Pouch[BA] : -1;
			P->SetActorLocation(Was, false, nullptr, ETeleportType::TeleportPhysics);
			Check(TEXT("raid_resupply"), Got > 0, FString::Printf(TEXT("pouch=%d"), Got));
		}
		else Check(TEXT("raid_resupply"), false, TEXT("no base"));
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaShots"))) { Step = 1000; return; }
		XeniaCaves::ForceDark = 0.f;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		Step = 10; Shot = 0; Wait = 0.5f; return;
	}
	// ---- screenshots: fixed views, one per step
	struct FView { FVector From, To; const TCHAR* Name; };
	const AXeniaPlanet* Pv = AXeniaPlanet::Get(GetWorld());
	auto G = [&](float X, float Y, float Up) { return FVector(X, Y, (Pv ? Pv->LandZ(X, Y) : 0.f) + Up); };
	const FView Views[] = {
		{ FVector(0, 14000, 6500), G(-200000, 220000, 12000), TEXT("v13_rim_to_highlands") },
		{ G(0, 40000, 30000), G(0, 260000, 0), TEXT("v13_air_north") },
		{ G(150000, 90000, 2500), G(210000, 140000, 0), TEXT("v13_rust_badlands") },
		{ G(250000, 0, 3000), G(250000, -250000, 0), TEXT("v13_east_coast") },
		{ G(-230000, -20000, 1500), G(-280000, -60000, 0), TEXT("v13_shale_fen") },
		{ G(270000, -60000, 1200), G(320000, -110000, 0), TEXT("v13_salt_flats") },
		{ FVector(0, 2500, 900), FVector(0, -9000, 0), TEXT("v13_landing_to_sea") },
		{ FVector(-3500, -2500, 500), FVector(-8000, -6000, -200), TEXT("v13_lagoon_ruin") },
		{ FVector(-500, -500, 700), FVector(6000, 6000, 400), TEXT("v13_mesas") },
		{ FVector(900, 900, 650), FVector(2100, 2100, 100), TEXT("v13_base") },
	};
	const int32 NV = UE_ARRAY_COUNT(Views);
	if (Step == 10)
	{
		if (Shot >= NV || !Cam) { Step = 1000; return; }
		const FView& Vw = Views[Shot];
		Cam->SetActorLocationAndRotation(Vw.From, (Vw.To - Vw.From).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(80.f);
		Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings;
		Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f;
		PC->SetViewTarget(Cam);
		Step = 11; Wait = 1.5f; return;
	}
	if (Step == 11)
	{
		FScreenshotRequest::RequestScreenshot(FString(Views[Shot].Name) + TEXT(".png"), false, false);
		XENIA_TLOG(LogXeniaTest13, Log, TEXT("XeniaArtTest SHOT %s"), Views[Shot].Name);
		++Shot; Step = 10; Wait = 0.6f; return;
	}
}
