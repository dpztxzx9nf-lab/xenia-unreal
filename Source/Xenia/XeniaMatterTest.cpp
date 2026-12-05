#include "XeniaMatterTest.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaSave.h"
#include "XeniaTestSeq.h"
#include "XeniaBase.h"
#include "XeniaItems.h"
#include "XeniaCave.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "XeniaCharacter.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaMatterTest, Log, All);

AXeniaMatterTest::AXeniaMatterTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaMatterTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaMatterTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaMatterTest>()) XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest start netmode=%d"), (int32)PC->GetNetMode());
}

FVector AXeniaMatterTest::GroundAt(const FVector& XY) const
{
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaMatterTestGround"), true);
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
	if (GetWorld()->LineTraceSingleByChannel(H, FVector(XY.X, XY.Y, XY.Z + 5000.f), FVector(XY.X, XY.Y, XY.Z - 8000.f), ECC_Visibility, Q)) return H.ImpactPoint;
	return XY;
}

void AXeniaMatterTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaMatterTest::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Wait > 0.f) { Wait -= Dt; return; }
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	switch (Step)
	{
	case 0:
	{
		Check(TEXT("planet"), Pl != nullptr, TEXT(""));
		Check(TEXT("matter_field"), V != nullptr && V->FieldSeed() != 0, V ? FString::Printf(TEXT("seed=%d edits=%d"), V->FieldSeed(), V->NumEdits()) : FString(TEXT("none")));
		if (V)
		{
			Check(TEXT("covers_landing"), V->ContainsXY(0.f, 0.f), FString::Printf(TEXT("origin=%s"), *V->FieldOrigin().ToCompactString()));
			Check(TEXT("solids"), V->CountMat(AXeniaVoxelField::Dirt) + V->CountMat(AXeniaVoxelField::Stone) + V->CountMat(AXeniaVoxelField::Sand) + V->CountMat(AXeniaVoxelField::Bedrock) > 1000,
				FString::Printf(TEXT("dirt=%d stone=%d sand=%d bed=%d wood=%d"), V->CountMat(AXeniaVoxelField::Dirt), V->CountMat(AXeniaVoxelField::Stone), V->CountMat(AXeniaVoxelField::Sand), V->CountMat(AXeniaVoxelField::Bedrock), V->CountMat(AXeniaVoxelField::Wood)));
		}
		Wait = 0.4f; Step = 1; return;
	}
	case 1:
	{
		if (!V) { Step = 90; return; }
		// a cell just under the surface near the landing, away from 0,0 in case a pad sits there
		const FVector Probe(600.f, 600.f, 4000.f);
		int64 I = -1; FVector Hit, N; float Dist;
		if (!V->TraceBeam(Probe, FVector(0, 0, -1), 8000.f, I, Hit, N, Dist) || I < 0)
		{
			Check(TEXT("surface_to_dig"), false, TEXT("no surface"));
			Step = 90; return;
		}
		HoleI = I; HoleWas = V->At(I);
		const bool bDug = V->DigIndex(I, nullptr, 9999.f, true);
		Check(TEXT("dig_anywhere"), bDug && V->At(I) == AXeniaVoxelField::Air, FString::Printf(TEXT("i=%d was=%d now=%d"), I, (int32)HoleWas, (int32)V->At(I)));
		Wait = 0.2f; Step = 2; return;
	}
	case 2:
	{
		if (!V || HoleI < 0) { Step = 90; return; }
		FXeniaVoxelSave S;
		V->WriteSave(S);
		Check(TEXT("area_saves"), (S.Areas.Num() > 0 || S.Edits.Num() > 0) && S.SX == AXeniaVoxelField::SX, FString::Printf(TEXT("areas=%d edits=%d sx=%d"), S.Areas.Num(), S.Edits.Num(), S.SX));
		// fill the hole back, then reload — this is a server restart
		V->SetCellPublic(HoleI, HoleWas ? HoleWas : (uint8)AXeniaVoxelField::Stone);
		V->LoadSave(S);
		Check(TEXT("hole_persists_after_restart"), V->At(HoleI) == AXeniaVoxelField::Air, FString::Printf(TEXT("i=%lld now=%d edits=%d"), (long long)HoleI, (int32)V->At(HoleI), V->NumEdits()));
		Wait = 0.2f; Step = 3; return;
	}
	case 3:
	{
		if (!V) { Step = 90; return; }
		int64 Ground = -1; FVector Hit, N; float Dist;
		V->TraceBeam(FVector(-800.f, 800.f, 4000.f), FVector(0, 0, -1), 8000.f, Ground, Hit, N, Dist);
		const FVector Base = Ground >= 0 ? (V->CellCenter(Ground) + FVector(0, 0, AXeniaVoxelField::CellCm)) : FVector(-800.f, 800.f, 400.f);
		WallBase = V->PlaceColumn(Base, 6, AXeniaVoxelField::Stone);
		if (WallBase < 0) { Check(TEXT("ruin_wall_placed"), false, TEXT("")); Step = 90; return; }
		WallTop = WallBase + (int64)AXeniaVoxelField::SX * AXeniaVoxelField::SY * 5;
		Check(TEXT("ruin_wall_placed"), V->At(WallBase) == AXeniaVoxelField::Stone && V->At(WallTop) == AXeniaVoxelField::Stone,
			FString::Printf(TEXT("base=%lld top=%lld"), (long long)WallBase, (long long)WallTop));
		V->DigIndex(WallBase, nullptr, 9999.f, true);
		const int32 Fell = V->CollapseUnsupported();
		Check(TEXT("wall_base_drops_top"), V->At(WallTop) != AXeniaVoxelField::Stone, FString::Printf(TEXT("top=%d fell=%d"), (int32)V->At(WallTop), Fell));
		Wait = 0.2f; Step = 4; return;
	}
	case 4:
	{
		if (!V) { Step = 90; return; }
		int64 Ground = -1; FVector Hit, N; float Dist;
		V->TraceBeam(FVector(900.f, -700.f, 4000.f), FVector(0, 0, -1), 8000.f, Ground, Hit, N, Dist);
		const FVector G = Ground >= 0 ? V->CellCenter(Ground) : FVector(900.f, -700.f, 200.f);
		BrushI = V->PlaceColumn(G + FVector(0, 0, AXeniaVoxelField::CellCm), 1, AXeniaVoxelField::Brush);
		WoodI = V->PlaceColumn(G + FVector((float)AXeniaVoxelField::CellCm, 0, AXeniaVoxelField::CellCm), 3, AXeniaVoxelField::Wood);
		Check(TEXT("brush_and_wood"), BrushI >= 0 && WoodI >= 0 && V->At(BrushI) == AXeniaVoxelField::Brush && V->At(WoodI) == AXeniaVoxelField::Wood,
			FString::Printf(TEXT("brush=%lld wood=%lld"), (long long)BrushI, (long long)WoodI));
		const int32 Lit = V->IgniteAt(V->CellCenter(BrushI), 90.f);
		Check(TEXT("fire_on_brush"), Lit > 0 && V->IsBurning(BrushI), FString::Printf(TEXT("lit=%d burning=%d"), Lit, V->BurningCount()));
		V->AdvanceFire(3.5f);
		Check(TEXT("fire_spreads_to_wood"), V->IsBurning(WoodI) || V->At(WoodI) == AXeniaVoxelField::Air, FString::Printf(TEXT("wood_mat=%d burning=%d count=%d"), (int32)V->At(WoodI), V->IsBurning(WoodI) ? 1 : 0, V->BurningCount()));
		const int32 Wet = V->DouseAt(V->CellCenter(WoodI), 400.f);
		Check(TEXT("water_stops_fire"), V->BurningCount() == 0, FString::Printf(TEXT("doused=%d left=%d"), Wet, V->BurningCount()));
		// Procedural 3D caves: locate a real underground air cell below the surface
		FVector CaveIn = FVector::ZeroVector;
		bool bFoundCave = false;
		for (int32 dx = -120; dx <= 120 && !bFoundCave; dx += 4)
			for (int32 dy = -120; dy <= 120 && !bFoundCave; dy += 4)
			{
				const float WX = dx * (float)AXeniaVoxelField::CellCm, WY = dy * (float)AXeniaVoxelField::CellCm;
				const float Surf = V->SurfaceZ(WX, WY);
				for (float D = 600.f; D <= 2600.f; D += 160.f)
				{
					const FVector PTest(WX, WY, Surf - D);
					if (V->AtWorld(PTest) == AXeniaVoxelField::Air) { CaveIn = PTest; bFoundCave = true; break; }
				}
			}
		Check(TEXT("cave_is_open_air"), bFoundCave && V->AtWorld(CaveIn) == AXeniaVoxelField::Air, FString::Printf(TEXT("found=%d at=%s"), bFoundCave ? 1 : 0, *CaveIn.ToCompactString()));
		Check(TEXT("cave_feels_underground"), bFoundCave && XeniaCaves::CaveFactor(GetWorld(), CaveIn) > 0.5f, FString::Printf(TEXT("depth=%.0f"), bFoundCave ? XeniaCaves::DepthBelowSurface(GetWorld(), CaveIn) : -1.f));
		Wait = 0.2f; Step = 5; return;
	}
	case 5:
	{
		AXeniaBase* B = AXeniaBase::Get(GetWorld());
		if (!B) { Check(TEXT("base"), false, TEXT("none")); Step = 90; return; }
		FString Why;
		// pieces an earlier run built and saved would stand where this one builds: start from a clear plot
		{
			TArray<AXeniaPiece*> Old;
			for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It) Old.Add(*It);
			for (AXeniaPiece* Pc : Old) B->BreakPiece(Pc, TEXT("test reset"));
			if (Old.Num()) XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest cleared %d saved pieces"), Old.Num());
		}
		if (!B->bClaimed)
		{
			for (const FVector_NetQuantize& S : B->Sites) if (B->TryClaim(nullptr, S, Why)) break;
		}
		Check(TEXT("plot_claimed"), B->bClaimed, FString::Printf(TEXT("sites=%d why=%s"), B->Sites.Num(), *Why));
		if (!B->bClaimed) { Step = 90; return; }
		const FVector C = B->Center;
		// a floor at an odd angle, anywhere on the plot
		FVector L; float Y;
		B->FreeTransform(XeniaBase::P_Floor, GroundAt(C + FVector(900, 300, 0)), 37.f, false, L, Y);
		FString M1; F1 = B->TryBuildFree(nullptr, XeniaBase::P_Floor, L, Y, M1);
		Check(TEXT("free_floor_any_angle"), F1.IsValid() && FMath::Abs(F1->GetActorRotation().Yaw - 37.f) < 0.5f && F1->bFree, M1);
		if (!F1.IsValid()) { Step = 90; return; }
		// soft snap: aim near its edge with any yaw and the wall lines up with the floor
		const FRotator R(0, 37.f, 0);
		const FVector Aim = F1->GetActorLocation() + R.RotateVector(FVector(185.f, 40.f, 0));
		B->FreeTransform(XeniaBase::P_Wall, Aim, 5.f, true, L, Y);
		const FVector Want = F1->GetActorLocation() + R.RotateVector(FVector(200.f, 0, 0));
		Check(TEXT("soft_snap_lines_up"), FMath::Abs(FRotator::NormalizeAxis(Y - 37.f)) < 0.5f && FVector::Dist2D(L, Want) < 2.f, FString::Printf(TEXT("yaw=%.1f off=%.1f"), Y, FVector::Dist2D(L, Want)));
		FString M2; W1 = B->TryBuildFree(nullptr, XeniaBase::P_Wall, L, Y, M2);
		Check(TEXT("wall_on_floor"), W1.IsValid(), M2);
		if (!W1.IsValid()) { Step = 90; return; }
		B->FreeTransform(XeniaBase::P_Wall, W1->GetActorLocation() + FVector(0, 0, 300.f), Y, true, L, Y);
		FString M3; W2 = B->TryBuildFree(nullptr, XeniaBase::P_Wall, L, Y, M3);
		Check(TEXT("stacked_wall_held_up"), W2.IsValid() && W2->GetActorLocation().Z > W1->GetActorLocation().Z + 300.f, M3);
		FString M4;
		const bool bFloat = B->CheckBuildFree(nullptr, XeniaBase::P_Floor, GroundAt(C + FVector(-900, -900, 0)) + FVector(0, 0, 900.f), 0.f, M4);
		Check(TEXT("floating_piece_refused"), !bFloat, M4);
		Wait = 0.2f; Step = 6; return;
	}
	case 6:
	{
		AXeniaBase* B = AXeniaBase::Get(GetWorld());
		if (!B || !W1.IsValid() || !W2.IsValid()) { Step = 90; return; }
		B->BreakPiece(W1.Get(), TEXT("test"));
		const int32 Fell = B->CheckPieceSupport();
		Check(TEXT("top_wall_collapses"), !W2.IsValid() || W2->IsActorBeingDestroyed(), FString::Printf(TEXT("fell=%d"), Fell));
		Check(TEXT("floor_stays"), F1.IsValid() && !F1->IsActorBeingDestroyed(), TEXT(""));
		Check(TEXT("piece_materials"), XeniaBase::PieceMat(XeniaBase::P_Wall) == XeniaMatter::Wood && !XeniaMatter::IsFlammable(XeniaBase::PieceMat(XeniaBase::P_Core)), TEXT(""));
		// a wooden wall standing in brush
		FVector L; float Y;
		B->FreeTransform(XeniaBase::P_Wall, GroundAt(B->Center + FVector(900, -700, 0)), 0.f, false, L, Y);
		FString Mw; W3 = B->TryBuildFree(nullptr, XeniaBase::P_Wall, L, Y, Mw);
		Check(TEXT("free_wall_on_ground"), W3.IsValid(), Mw);
		if (!W3.IsValid() || !V) { Step = 90; return; }
		BrushI = V->PlaceColumn(W3->GetActorLocation() + FVector(60.f, 0, 30.f), 1, AXeniaVoxelField::Brush);
		const int32 Lit = V->IgniteAt(V->CellCenter(BrushI), 50.f);
		V->AdvanceFire(1.2f);
		B->AdvanceFire(1.2f);
		W3HP = W3.IsValid() ? W3->HP : 0.f;
		Check(TEXT("fire_spreads_to_wooden_wall"), W3.IsValid() && W3->IsBurning(), FString::Printf(TEXT("lit=%d brush=%d burning_pieces=%d"), Lit, (int32)V->At(BrushI), B->NumBurning()));
		Wait = 0.7f; Step = 7; return;
	}
	case 7:
	{
		AXeniaBase* B = AXeniaBase::Get(GetWorld());
		if (!B || !V || !W3.IsValid()) { Step = 90; return; }
		Check(TEXT("fire_is_visible"), V->FirePts.Num() > 0, FString::Printf(TEXT("points=%d"), V->FirePts.Num()));
		Check(TEXT("burning_wall_loses_hp"), W3->HP < W3->MaxHP(), FString::Printf(TEXT("hp=%.0f/%.0f"), W3->HP, W3->MaxHP()));
		const int32 Out = AXeniaGrenade::Splash(GetWorld(), W3->GetActorLocation() + FVector(60.f, 0, 60.f));
		Check(TEXT("water_flask_puts_it_out"), !W3->IsBurning() && B->NumBurning() == 0 && V->BurningCount() == 0, FString::Printf(TEXT("doused=%d pieces=%d cells=%d"), Out, B->NumBurning(), V->BurningCount()));
		Check(TEXT("water_flask_item"), Xenia::ItemStack(Xenia::IT_Water) == 4 && Xenia::IsCraftableItem(Xenia::IT_Water) && !Xenia::IsCraftableItem(Xenia::IT_Wood), TEXT(""));
		Step = 90; return;
	}
	case 90:
		XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 99;
		return;
	default: return;
	}
}

// ------------------------------------------------------------------ visual check
AXeniaMatterShots::AXeniaMatterShots() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaMatterShots::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaMatterShots"))) return;
	if (AXeniaMatterShots* S = PC->GetWorld()->SpawnActor<AXeniaMatterShots>()) { S->Wait = 10.f; XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots start")); }
}

FVector AXeniaMatterShots::Ground(float X, float Y) const
{
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaShotsGround"), true);
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (PC->GetPawn()) Q.AddIgnoredActor(PC->GetPawn());
	if (GetWorld()->LineTraceSingleByObjectType(H, FVector(X, Y, 20000.f), FVector(X, Y, -20000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return H.ImpactPoint;
	return FVector(X, Y, 0.f);
}

void AXeniaMatterShots::View(const FVector& From, const FVector& To, float Fov)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!PC) return;
	if (!Cam)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = GetWorld()->SpawnActor<ACameraActor>(From, (To - From).Rotation(), SP);
	}
	if (!Cam) return;
	Cam->SetActorLocationAndRotation(From, (To - From).Rotation());
	Cam->GetCameraComponent()->SetFieldOfView(Fov);
	if (P && P->Cam) { Cam->GetCameraComponent()->PostProcessSettings = P->Cam->PostProcessSettings; Cam->GetCameraComponent()->PostProcessBlendWeight = 1.f; }
	PC->SetViewTarget(Cam);
	if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false;   // the picture, not the interface
	// keep the player out of the picture
	if (P) P->TeleportTo(From - (To - From).GetSafeNormal() * 400.f + FVector(0, 0, 50.f), P->GetActorRotation(), false, true);
}

void AXeniaMatterShots::Shot(const TCHAR* Name)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		PC->ConsoleCommand(FString::Printf(TEXT("HighResShot 1920x1080 filename=%s"), Name), true);
	XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots SHOT %s"), Name);
}

void AXeniaMatterShots::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Wait > 0.f) { Wait -= Dt; return; }
	UWorld* W = GetWorld();
	AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
	AXeniaBase* Bs = AXeniaBase::Get(W);
	XeniaCaves::ForceDark = 0.f;
	if (!V) { XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots DONE (no field)")); Step = 99; SetActorTickEnabled(false); return; }
	const float C = (float)AXeniaVoxelField::CellCm;
	switch (Step)
	{
	case 0:   // the landing, wide
		View(Ground(-2600, 2400) + FVector(0, 0, 700), Ground(2500, -1500) + FVector(0, 0, 100), 80.f);
		Wait = 3.f; Step = 1; return;
	case 1: Shot(TEXT("v22_landing_wide")); Wait = 1.f; Step = 2; return;
	case 2:   // dig a pit into the ground
	{
		A = Ground(2600, 1800);
		const int32 R = 4;
		for (int32 dz = -5; dz <= 1; ++dz) for (int32 dy = -R; dy <= R; ++dy) for (int32 dx = -R; dx <= R; ++dx)
		{
			const FVector P = A + FVector(dx * C, dy * C, dz * C);
			const float Rr = FVector(dx, dy, FMath::Min(dz, 0) * 0.8f).Size();
			if (Rr > R + 0.3f) continue;
			const int64 I = V->IndexAtWorld(P);
			if (I >= 0) V->DigIndex(I, nullptr, 1e6f, true);
		}
		View(A + FVector(-900, -500, 520), A + FVector(0, 0, -150), 70.f);
		Wait = 3.5f; Step = 3; return;
	}
	case 3: Shot(TEXT("v22_dig_pit")); Wait = 1.f; Step = 4; return;
	case 4:   // a stone ruin wall: 7 wide, 7 high
	{
		B = Ground(-2400, -600);
		Cells.Reset();
		for (int32 x = 0; x < 7; ++x)
		{
			const int64 I = V->PlaceColumn(B + FVector(x * C, 0, C * 0.5f), 7, AXeniaVoxelField::Stone);
			if (I >= 0) Cells.Add(I);
		}
		View(B + FVector(3 * C, -1100, 380), B + FVector(3 * C, 0, 260), 70.f);
		Wait = 2.5f; Step = 5; return;
	}
	case 5: Shot(TEXT("v22_wall_standing")); Wait = 0.5f; Step = 6; return;
	case 6:   // mine out its base: the top comes down
		for (int64 I : Cells) V->DigIndex(I, nullptr, 1e6f, true);
		Wait = 0.35f; Step = 7; return;
	case 7: Shot(TEXT("v22_wall_falling")); Wait = 3.5f; Step = 8; return;
	case 8: Shot(TEXT("v22_wall_rubble")); Wait = 0.5f; Step = 10; return;
	case 10:   // fire: brush by a wooden wall on a claimed plot
	{
		if (!Bs) { Step = 20; return; }
		FString Why;
		if (!Bs->bClaimed) for (const FVector_NetQuantize& S : Bs->Sites) if (Bs->TryClaim(nullptr, S, Why)) break;
		if (!Bs->bClaimed) { XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots no plot: %s"), *Why); Step = 20; return; }
		A = Bs->Center + FVector(1000, -900, 0);
		FVector L; float Yw;
		Bs->FreeTransform(XeniaBase::P_Wall, Ground(A.X, A.Y), 20.f, false, L, Yw);
		FString M; Wall = Bs->TryBuildFree(nullptr, XeniaBase::P_Wall, L, Yw, M);
		FVector L2; float Y2;
		Bs->FreeTransform(XeniaBase::P_Wall, Wall.IsValid() ? Wall->GetActorLocation() + FVector(0, 0, 300) : L, Yw, true, L2, Y2);
		Bs->TryBuildFree(nullptr, XeniaBase::P_Wall, L2, Y2, M);
		// a strip of dry brush leading to it
		const FRotator R(0, Yw, 0);
		for (int32 k = 0; k < 9; ++k) for (int32 j = -1; j <= 1; ++j)
		{
			const FVector P = Ground(0, 0) * 0.f + L + R.RotateVector(FVector(120.f + k * C, j * C * 1.2f, 0));
			const FVector G = Ground(P.X, P.Y);
			V->PlaceColumn(G + FVector(0, 0, C * 0.5f), 1, AXeniaVoxelField::Brush);
		}
		B = L + R.RotateVector(FVector(120.f + 8 * C, 0, 60.f));
		V->IgniteAt(B, 100.f);
		View(L + R.RotateVector(FVector(500, -1100, 420)), L + R.RotateVector(FVector(300, 0, 120)), 70.f);
		Wait = 2.5f; Step = 11; return;
	}
	case 11: Shot(TEXT("v22_fire_brush")); Wait = 4.5f; Step = 12; return;
	case 12: Shot(TEXT("v22_fire_reaches_wall")); Wait = 4.f; Step = 13; return;
	case 13: Shot(TEXT("v22_fire_wall_burning")); Wait = 0.2f; Step = 14; return;
	case 14:
		if (Wall.IsValid()) { AXeniaGrenade::Splash(W, Wall->GetActorLocation() + FVector(0, 0, 80)); AXeniaGrenade::Splash(W, Wall->GetActorLocation() + FVector(0, 0, 400)); }
		AXeniaGrenade::Splash(W, B); AXeniaGrenade::Splash(W, (B + (Wall.IsValid() ? Wall->GetActorLocation() : B)) * 0.5f);
		Wait = 0.25f; Step = 15; return;
	case 15: Shot(TEXT("v22_water_splash")); Wait = 3.f; Step = 16; return;
	case 16: Shot(TEXT("v22_fire_out")); Wait = 0.5f; Step = 20; return;
	case 20:   // free-form building: a little angled house
	{
		if (!Bs || !Bs->bClaimed) { Step = 30; return; }
		A = Bs->Center + FVector(-900, 900, 0);
		FVector L; float Yw; FString M;
		Bs->FreeTransform(XeniaBase::P_Floor, Ground(A.X, A.Y), 28.f, false, L, Yw);
		AXeniaPiece* F = Bs->TryBuildFree(nullptr, XeniaBase::P_Floor, L, Yw, M);
		if (!F) { XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots floor: %s"), *M); Step = 30; return; }
		const FRotator R(0, Yw, 0);
		const FVector Fl = F->GetActorLocation();
		auto Put = [&](uint8 T, const FVector& Aim, float Yaw0) { FVector L2; float Y2; FString M2; Bs->FreeTransform(T, Aim, Yaw0, true, L2, Y2); return Bs->TryBuildFree(nullptr, T, L2, Y2, M2); };
		Put(XeniaBase::P_Floor, Fl + R.RotateVector(FVector(380, 0, 0)), Yw);
		Put(XeniaBase::P_Wall, Fl + R.RotateVector(FVector(-190, 0, 0)), Yw);
		Put(XeniaBase::P_Wall, Fl + R.RotateVector(FVector(0, 190, 0)), Yw);
		Put(XeniaBase::P_Wall, Fl + R.RotateVector(FVector(400, 190, 0)), Yw);
		Put(XeniaBase::P_Door, Fl + R.RotateVector(FVector(0, -190, 0)), Yw);
		AXeniaPiece* Top = Put(XeniaBase::P_Wall, Fl + R.RotateVector(FVector(-200, 0, 300)), Yw);
		if (Top) Put(XeniaBase::P_Floor, Top->GetActorLocation() + R.RotateVector(FVector(190, 0, 340)), Yw);
		// and one wall stood free at an odd angle on the bare ground
		FVector L3; float Y3; Bs->FreeTransform(XeniaBase::P_Wall, Ground(A.X - 700, A.Y - 600), 63.f, false, L3, Y3); Bs->TryBuildFree(nullptr, XeniaBase::P_Wall, L3, Y3, M);
		View(Fl + R.RotateVector(FVector(600, -1500, 700)), Fl + R.RotateVector(FVector(100, 100, 150)), 70.f);
		Wait = 2.5f; Step = 21; return;
	}
	case 21: Shot(TEXT("v22_build_freeform")); Wait = 0.5f; Step = 30; return;
	case 30:
	{
		View(FVector(0, 0, 800.f), FVector(2000.f, 0, 200.f), 85.f);
		Wait = 2.5f; Step = 31; return;
	}
	case 31: Shot(TEXT("v22_cave")); Wait = 0.5f; Step = 32; return;
	case 32:
	{
		View(FVector(-900.f, -900.f, 600.f), FVector(0, 0, 0), 75.f);
		Wait = 2.5f; Step = 33; return;
	}
	case 33: Shot(TEXT("v22_cave_mouth")); Wait = 2.f; Step = 98; return;
	case 98:
		XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterShots DONE"));
		Step = 99; SetActorTickEnabled(false); return;
	default: return;
	}
}
