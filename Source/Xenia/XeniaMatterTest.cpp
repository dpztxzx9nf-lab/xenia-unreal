#include "XeniaMatterTest.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"
#include "XeniaSave.h"
#include "XeniaTestSeq.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaMatterTest, Log, All);

AXeniaMatterTest::AXeniaMatterTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaMatterTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaMatterTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaMatterTest>()) XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest start netmode=%d"), (int32)PC->GetNetMode());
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
		int32 I = -1; FVector Hit, N; float Dist;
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
		Check(TEXT("area_saves"), S.Areas.Num() > 0 && S.SX == AXeniaVoxelField::SX, FString::Printf(TEXT("areas=%d edits=%d sx=%d"), S.Areas.Num(), S.Edits.Num(), S.SX));
		// fill the hole back, then reload — this is a server restart
		V->SetCellPublic(HoleI, HoleWas ? HoleWas : (uint8)AXeniaVoxelField::Stone);
		V->LoadSave(S);
		Check(TEXT("hole_persists_after_restart"), V->At(HoleI) == AXeniaVoxelField::Air, FString::Printf(TEXT("i=%d now=%d edits=%d"), HoleI, (int32)V->At(HoleI), V->NumEdits()));
		Wait = 0.2f; Step = 3; return;
	}
	case 3:
	{
		if (!V) { Step = 90; return; }
		int32 Ground = -1; FVector Hit, N; float Dist;
		V->TraceBeam(FVector(-800.f, 800.f, 4000.f), FVector(0, 0, -1), 8000.f, Ground, Hit, N, Dist);
		const FVector Base = Ground >= 0 ? (V->CellCenter(Ground) + FVector(0, 0, AXeniaVoxelField::CellCm)) : FVector(-800.f, 800.f, 400.f);
		WallBase = V->PlaceColumn(Base, 6, AXeniaVoxelField::Stone);
		if (WallBase < 0) { Check(TEXT("ruin_wall_placed"), false, TEXT("")); Step = 90; return; }
		WallTop = WallBase + AXeniaVoxelField::SX * AXeniaVoxelField::SY * 5;
		Check(TEXT("ruin_wall_placed"), V->At(WallBase) == AXeniaVoxelField::Stone && V->At(WallTop) == AXeniaVoxelField::Stone,
			FString::Printf(TEXT("base=%d top=%d"), WallBase, WallTop));
		V->DigIndex(WallBase, nullptr, 9999.f, true);
		const int32 Fell = V->CollapseUnsupported();
		Check(TEXT("wall_base_drops_top"), V->At(WallTop) != AXeniaVoxelField::Stone, FString::Printf(TEXT("top=%d fell=%d"), (int32)V->At(WallTop), Fell));
		Wait = 0.2f; Step = 4; return;
	}
	case 4:
	{
		if (!V) { Step = 90; return; }
		int32 Ground = -1; FVector Hit, N; float Dist;
		V->TraceBeam(FVector(900.f, -700.f, 4000.f), FVector(0, 0, -1), 8000.f, Ground, Hit, N, Dist);
		const FVector G = Ground >= 0 ? V->CellCenter(Ground) : FVector(900.f, -700.f, 200.f);
		BrushI = V->PlaceColumn(G + FVector(0, 0, AXeniaVoxelField::CellCm), 1, AXeniaVoxelField::Brush);
		WoodI = V->PlaceColumn(G + FVector((float)AXeniaVoxelField::CellCm, 0, AXeniaVoxelField::CellCm), 3, AXeniaVoxelField::Wood);
		Check(TEXT("brush_and_wood"), BrushI >= 0 && WoodI >= 0 && V->At(BrushI) == AXeniaVoxelField::Brush && V->At(WoodI) == AXeniaVoxelField::Wood,
			FString::Printf(TEXT("brush=%d wood=%d"), BrushI, WoodI));
		const int32 Lit = V->IgniteAt(V->CellCenter(BrushI), 90.f);
		Check(TEXT("fire_on_brush"), Lit > 0 && V->IsBurning(BrushI), FString::Printf(TEXT("lit=%d burning=%d"), Lit, V->BurningCount()));
		V->AdvanceFire(3.5f);
		Check(TEXT("fire_spreads_to_wood"), V->IsBurning(WoodI) || V->At(WoodI) == AXeniaVoxelField::Air, FString::Printf(TEXT("wood_mat=%d burning=%d count=%d"), (int32)V->At(WoodI), V->IsBurning(WoodI) ? 1 : 0, V->BurningCount()));
		const int32 Wet = V->DouseAt(V->CellCenter(WoodI), 400.f);
		Check(TEXT("water_stops_fire"), V->BurningCount() == 0, FString::Printf(TEXT("doused=%d left=%d"), Wet, V->BurningCount()));
		Step = 90; return;
	}
	case 90:
		XENIA_TLOG(LogXeniaMatterTest, Log, TEXT("XeniaMatterTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 99;
		return;
	default: return;
	}
}
