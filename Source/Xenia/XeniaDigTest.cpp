#include "XeniaDigTest.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaTypes.h"
#include "XeniaUpdate.h"
#include "XeniaVoxels.h"
#include "XeniaSave.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTest9, Log, All);

AXeniaDigTest::AXeniaDigTest() { PrimaryActorTick.bCanEverTick = true; }

void AXeniaDigTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaDigTest"))) return;
	const AXeniaGameMode* GM = PC->GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM || GM->Mode == EXeniaMode::Menu) return;
	if (PC->GetWorld()->SpawnActor<AXeniaDigTest>()) XENIA_TLOG(LogXeniaTest9, Log, TEXT("XeniaDigTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaDigTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	(bOk ? Pass : Fail)++;
	XENIA_TLOG(LogXeniaTest9, Log, TEXT("XeniaDigTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

void AXeniaDigTest::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Wait -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (T > 90.f && Step < 1000) { Check(TEXT("timeout"), false, FString::Printf(TEXT("step=%d"), Step)); Step = 1000; }
	if (Step < 1000 && (!P || P->bDead || T < 3.f || Wait > 0.f)) return;
	if (Step == 1000)
	{
		XENIA_TLOG(LogXeniaTest9, Log, TEXT("XeniaDigTest DONE pass=%d fail=%d"), Pass, Fail);
		Step = 2000;
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	if (Step >= 2000) return;
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());

	switch (Step)
	{
	case 0:
	{
		Check(TEXT("version"), XeniaUpdate::CompareVersions(Xenia::Version, TEXT("0.9")) >= 0, Xenia::Version);
		const FString Join = Xenia::ServerAddress();
		Check(TEXT("join_host"), Join.Contains(TEXT("xenia.thinkcore.io")) && Join.Contains(TEXT("7777")), Join);
		FString Api;
		if (GConfig) GConfig->GetString(TEXT("/Script/Xenia.Account"), TEXT("ApiHost"), Api, GGameIni);
		Check(TEXT("accounts_host"), Api.Contains(TEXT("xenia-api.thinkcore.io")), Api);
		const FString Fallback = Xenia::ServerAddressFallback();
		Check(TEXT("join_fallback_ready"), !Fallback.IsEmpty() && Fallback != Join, TEXT("hidden"));
		P->StartTestItems();
		Check(TEXT("starter_kit"), P->bItems && P->Inv.Num() >= Xenia::HotSlots, FString::Printf(TEXT("inv=%d"), P->Inv.Num()));
		Check(TEXT("ore_item_names"), FCString::Stricmp(Xenia::ItemName(Xenia::IT_Ferrite), TEXT("Ferrite")) == 0
			&& FCString::Stricmp(Xenia::ItemName(Xenia::IT_Voidstone), TEXT("Voidstone")) == 0
			&& Xenia::ItemStack(Xenia::IT_Ferrite) == 50
			&& Xenia::OreTierOfItem(Xenia::IT_Emberite) == 2
			&& Xenia::ItemOfOreTier(1) == Xenia::IT_Cobaltine, FString(Xenia::ItemName(Xenia::IT_Ferrite)));
		Step = 1;
		break;
	}
	case 1:
	{
		Check(TEXT("field_spawned"), V != nullptr, TEXT(""));
		if (!V) { Step = 1000; break; }
		Check(TEXT("field_generated"), V->FieldSeed() != 0 && V->CountMat(AXeniaVoxelField::Dirt) + V->CountMat(AXeniaVoxelField::Stone) > 100,
			FString::Printf(TEXT("seed=%d dirt=%d stone=%d fe=%d co=%d em=%d vo=%d"), V->FieldSeed(), V->CountMat(AXeniaVoxelField::Dirt), V->CountMat(AXeniaVoxelField::Stone),
				V->CountMat(AXeniaVoxelField::Ferrite), V->CountMat(AXeniaVoxelField::Cobaltine), V->CountMat(AXeniaVoxelField::Emberite), V->CountMat(AXeniaVoxelField::Voidstone)));
		Check(TEXT("ore_in_ground"), V->CountMat(AXeniaVoxelField::Ferrite) + V->CountMat(AXeniaVoxelField::Cobaltine) + V->CountMat(AXeniaVoxelField::Emberite) + V->CountMat(AXeniaVoxelField::Voidstone) > 0, TEXT(""));
		// find a ferrite cell, else any solid near the top
		Hole = -1;
		int32 Any = -1;
		const int32 N = AXeniaVoxelField::SX * AXeniaVoxelField::SY * AXeniaVoxelField::SZ;
		for (int32 i = 0; i < N; ++i)
		{
			const uint8 M = V->At(i);
			if (M == AXeniaVoxelField::Air) continue;
			if (Any < 0) Any = i;
			if (M == AXeniaVoxelField::Ferrite || M == AXeniaVoxelField::Cobaltine || M == AXeniaVoxelField::Emberite || M == AXeniaVoxelField::Voidstone) { Hole = i; break; }
		}
		if (Hole < 0) Hole = Any;
		Check(TEXT("found_cell"), Hole >= 0 && V->At(Hole) != AXeniaVoxelField::Air, FString::Printf(TEXT("i=%d mat=%d"), Hole, Hole >= 0 ? (int32)V->At(Hole) : -1));
		BeforeOre = 0;
		for (const FXeniaItem& It : P->Inv) if (Xenia::OreTierOfItem(It.Kind) >= 0) BeforeOre += It.Count;
		NoiseBefore = V->NoiseEvents;
		Step = 2;
		break;
	}
	case 2:
	{
		if (!V || Hole < 0) { Step = 1000; break; }
		const uint8 Was = V->At(Hole);
		const int32 Tier = AXeniaVoxelField::OreTierOfVoxel(Was);
		const bool bDug = V->DigIndex(Hole, P, 9999.f, true);
		Check(TEXT("dig_clears_cell"), bDug && V->At(Hole) == AXeniaVoxelField::Air, FString::Printf(TEXT("was=%d now=%d"), (int32)Was, (int32)V->At(Hole)));
		Check(TEXT("edit_recorded"), V->NumEdits() >= 1, FString::Printf(TEXT("edits=%d"), V->NumEdits()));
		Check(TEXT("noise_hook"), V->NoiseEvents > NoiseBefore, FString::Printf(TEXT("n=%d"), V->NoiseEvents));
		int32 AfterOre = 0;
		for (const FXeniaItem& It : P->Inv) if (Xenia::OreTierOfItem(It.Kind) >= 0) AfterOre += It.Count;
		if (Tier >= 0) Check(TEXT("ore_to_inventory"), AfterOre > BeforeOre, FString::Printf(TEXT("before=%d after=%d tier=%d"), BeforeOre, AfterOre, Tier));
		else Check(TEXT("dirt_no_ore_item"), AfterOre == BeforeOre, FString::Printf(TEXT("before=%d after=%d"), BeforeOre, AfterOre));
		// if we only dug dirt, also dig an ore cell for the inventory check
		if (Tier < 0)
		{
			int32 OreI = -1;
			const int32 N = AXeniaVoxelField::SX * AXeniaVoxelField::SY * AXeniaVoxelField::SZ;
			for (int32 i = 0; i < N; ++i) if (AXeniaVoxelField::OreTierOfVoxel(V->At(i)) >= 0) { OreI = i; break; }
			if (OreI >= 0)
			{
				BeforeOre = AfterOre;
				V->DigIndex(OreI, P, 9999.f, true);
				AfterOre = 0;
				for (const FXeniaItem& It : P->Inv) if (Xenia::OreTierOfItem(It.Kind) >= 0) AfterOre += It.Count;
				Check(TEXT("ore_to_inventory"), AfterOre > BeforeOre, FString::Printf(TEXT("before=%d after=%d"), BeforeOre, AfterOre));
				Hole = OreI;
			}
			else Check(TEXT("ore_to_inventory"), false, TEXT("no ore cell"));
		}
		// persistence: capture, rebuild, hole still air
		FXeniaVoxelSave Snap;
		V->WriteSave(Snap);
		Check(TEXT("save_has_edits"), Snap.Edits.Num() >= 1 && Snap.Seed == V->FieldSeed(), FString::Printf(TEXT("edits=%d"), Snap.Edits.Num()));
		AXeniaVoxelField* V2 = GetWorld()->SpawnActor<AXeniaVoxelField>(AXeniaVoxelField::StaticClass(), FTransform(Snap.Origin + FVector(0, 0, 20000.f)));
		if (V2)
		{
			V2->LoadSave(Snap);
			Check(TEXT("edits_survive_reload"), V2->At(Hole) == AXeniaVoxelField::Air && V2->NumEdits() == Snap.Edits.Num(), FString::Printf(TEXT("mat=%d edits=%d"), (int32)V2->At(Hole), V2->NumEdits()));
			V2->Destroy();
		}
		else Check(TEXT("edits_survive_reload"), false, TEXT("no second field"));
		// rate limit: many forced-off digs in one moment
		int32 Broke = 0;
		const int32 N = AXeniaVoxelField::SX * AXeniaVoxelField::SY * AXeniaVoxelField::SZ;
		for (int32 i = 0; i < N && Broke < 40; ++i)
		{
			if (V->At(i) == AXeniaVoxelField::Air) continue;
			// v0.22: the field is 15 M cells, so check the one cell instead of counting the whole field
			V->DigIndex(i, P, 9999.f, false);
			if (V->At(i) == AXeniaVoxelField::Air) ++Broke;
		}
		Check(TEXT("dig_rate_limit"), Broke <= AXeniaVoxelField::MaxDigsPerSec + 1, FString::Printf(TEXT("broke=%d cap=%d"), Broke, AXeniaVoxelField::MaxDigsPerSec));
		// beam trace hits a remaining solid
		bool bHit = false;
		for (int32 i = 0; i < N; ++i)
		{
			if (V->At(i) == AXeniaVoxelField::Air) continue;
			const FVector C = V->CellCenter(i);
			const FVector Start = C + FVector(0, 0, 400);
			int32 Idx; FVector Hit, Normal; float Dist;
			if (V->TraceBeam(Start, FVector(0, 0, -1), 2000.f, Idx, Hit, Normal, Dist) && Idx == i) { bHit = true; break; }
		}
		Check(TEXT("beam_trace"), bHit, TEXT(""));
		Check(TEXT("outside_not_a_cell"), V->IndexAtWorld(V->FieldOrigin() + FVector(-200, -200, -200)) < 0, TEXT(""));
		Step = 1000;
		break;
	}
	default: break;
	}
}
