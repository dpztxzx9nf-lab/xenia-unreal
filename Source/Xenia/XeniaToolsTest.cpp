#include "XeniaToolsTest.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaTypes.h"
#include "XeniaMatter.h"
#include "XeniaVoxels.h"
#include "XeniaObjects.h"
#include "XeniaBase.h"
#include "XeniaBag.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaToolsTest, Log, All);

AXeniaToolsTest::AXeniaToolsTest() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; }

void AXeniaToolsTest::MaybeStart(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController() || !FParse::Param(FCommandLine::Get(), TEXT("XeniaToolsTest"))) return;
	if (PC->GetWorld()->SpawnActor<AXeniaToolsTest>()) XENIA_TLOG(LogXeniaToolsTest, Log, TEXT("XeniaToolsTest start netmode=%d"), (int32)PC->GetNetMode());
}

void AXeniaToolsTest::Check(const TCHAR* Name, bool bOk, const FString& Detail)
{
	if (bOk) ++Pass; else ++Fail;
	XENIA_TLOG(LogXeniaToolsTest, Log, TEXT("XeniaToolsTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
}

static int32 CountKind(const AXeniaCharacter* P, int32 K) { int32 N = 0; for (const FXeniaItem& It : P->Inv) if (!It.IsEmpty() && It.Kind == K) N += It.Count; return N; }
static int32 SlotOf(const AXeniaCharacter* P, int32 K) { for (int32 i = 0; i < P->Inv.Num(); ++i) if (!P->Inv[i].IsEmpty() && P->Inv[i].Kind == K) return i; return INDEX_NONE; }

// put the player on solid ground at XY, with its ground streamed in
static FVector Stand(AXeniaCharacter* P, const FVector2D& XY)
{
	FVector G = FVector(XY, 0.f);
	if (AXeniaGameMode* GM = P->GetWorld()->GetAuthGameMode<AXeniaGameMode>()) GM->GroundAt(XY, G);
	const FVector At = G + FVector(0, 0, 110.f);
	P->TeleportTo(At, P->GetActorRotation(), false, true);
	P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	return At;
}

// make the ground cell a slanted reach-length ray from the player's eye meets into Mat, then hit it with the held tool for
// Secs through the real server path. Returns what that cell is afterwards; Why is the "too hard" message, if any.
static uint8 HitCell(AXeniaCharacter* P, const FVector2D& Off, uint8 Mat, float Secs, FString& Why, float Lift = 0.f)
{
	Why.Reset();
	AXeniaVoxelField* V = AXeniaVoxelField::Get(P->GetWorld());
	if (!V) return 255;
	const FVector Eye = P->GetPawnViewLocation() + FVector(0, 0, Lift);
	AXeniaVoxelField::FCell I; FVector Hit, N; float D = 0.f;
	FVector Dir = (FVector(Eye.X + Off.X, Eye.Y + Off.Y, V->SurfaceZ(Eye.X + Off.X, Eye.Y + Off.Y) - 40.f) - Eye).GetSafeNormal();
	if (!V->TraceBeam(Eye, Dir, 4000.f, I, Hit, N, D)) return 254;
	V->SetCellPublic(I, Mat);
	for (float t = 0.f; t < Secs; t += 0.05f)
	{
		FString W;
		V->ServerBeam(P, Eye, Dir, 0.05f, &W);
		if (!W.IsEmpty()) Why = W;
		if (V->At(I) == XeniaMatter::Air) break;
	}
	return V->At(I);
}

void AXeniaToolsTest::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Step >= 1000) return;
	T += Dt;
	if (Wait > 0.f) { Wait -= Dt; return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P) { if (T > 60.f) { Check(TEXT("player"), false, TEXT("no pawn")); Step = 999; } return; }
	AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
	if (Step < 999 && (!V || !V->IsReady())) return;
	auto Rock = [&](float Amount, float& Hp0, float& Hp1)
	{
		// the nearest loose rock (a world object): a tool hit through the same server path the beam uses
		UXeniaObjects* O = UXeniaObjects::Get(this);
		UInstancedStaticMeshComponent* C = O ? O->FindSet(XeniaObj::K_Rock, 1) : nullptr;
		Hp0 = Hp1 = -1.f;
		if (!C) return;
		int32 Best = -1; float BD = 1e18f; FTransform Tr;
		for (int32 i = 0; i < C->GetInstanceCount(); ++i) { C->GetInstanceTransform(i, Tr, true); const float D2 = FVector::DistSquared(Tr.GetLocation(), P->GetActorLocation()); if (!O->IsGone(C, i) && D2 < BD) { BD = D2; Best = i; } }
		if (Best < 0) return;
		C->GetInstanceTransform(Best, Tr, true);
		Hp0 = O->HpOf(C, Best);
		O->Damage(C, Best, Amount, P, true, Tr.GetLocation(), FVector::UpVector);
		Hp1 = O->HpOf(C, Best);
	};

	switch (Step)
	{
	case 0:
	{
		// a brand-new player on real items
		P->StartTestItems();
		P->EnsureStarterAmmo(false, TEXT("test"));
		int32 Guns = CountKind(P, Xenia::IT_Gun), Any = 0;
		for (const FXeniaItem& It : P->Inv) Any += !It.IsEmpty();
		Check(TEXT("bare_hands_rule"), Xenia::BareHandsStart(), TEXT(""));
		Check(TEXT("starts_bare_handed"), P->bItems && Guns == 0 && CountKind(P, Xenia::IT_Plasma) == 0 && Any == 0 && !P->Tool().bPlasma && P->Tool().Tier == 0,
			FString::Printf(TEXT("items=%d guns=%d plasma=%d tool_tier=%d hand=\"%s\""), Any, Guns, CountKind(P, Xenia::IT_Plasma), P->Tool().Tier, *P->ToolName()));
		Check(TEXT("no_safe_zone"), !Xenia::SafeZoneOn(), TEXT(""));
		Spot = Stand(P, FVector2D(P->GetActorLocation()) + FVector2D(300.f, 0.f));
		Wait = 1.2f; Step = 1; return;
	}
	case 1:
	{
		FString Why;
		const uint8 S = HitCell(P, FVector2D(110, 0), XeniaMatter::Stone, 3.f, Why);
		Check(TEXT("hands_cant_break_stone"), S == XeniaMatter::Stone && Why.Contains(TEXT("Plasma Tool Mk I")), FString::Printf(TEXT("cell=%d why=\"%s\""), S, *Why));
		Stone0 = P->HasMaterial(Xenia::IT_Stone);
		const uint8 D = HitCell(P, FVector2D(-110, 0), XeniaMatter::Dirt, 3.f, Why);
		Check(TEXT("hands_dig_soft_ground"), D == XeniaMatter::Air && P->HasMaterial(Xenia::IT_Stone) > Stone0, FString::Printf(TEXT("cell=%d stone %d->%d"), D, Stone0, P->HasMaterial(Xenia::IT_Stone)));
		const int32 Wood0 = P->HasMaterial(Xenia::IT_Wood);
		const uint8 B = HitCell(P, FVector2D(0, 110), XeniaMatter::Brush, 3.f, Why);
		Check(TEXT("hands_pull_brush"), B == XeniaMatter::Air && P->HasMaterial(Xenia::IT_Wood) > Wood0, FString::Printf(TEXT("cell=%d wood %d->%d"), B, Wood0, P->HasMaterial(Xenia::IT_Wood)));
		float H0, H1; Rock(100.f, H0, H1);
		Check(TEXT("hands_cant_break_rock"), H0 > 0.f && H1 == H0, FString::Printf(TEXT("hp %.0f->%.0f"), H0, H1));
		// a long cut is the plasma tool's: bare hands reach about an arm
		const uint8 FarCell = HitCell(P, FVector2D(600, 0), XeniaMatter::Dirt, 1.f, Why);
		Check(TEXT("hands_reach_is_short"), FarCell == XeniaMatter::Dirt, FString::Printf(TEXT("cell=%d"), FarCell));
		Step = 2; return;
	}
	case 2:
	{
		// the only tool: a weak Plasma Tool Mk I, made by hand anywhere from what bare hands gather
		bool bStrong = true;
		for (int32 m = 2; m <= Xenia::MaxPlasmaMk; ++m)
		{
			const Xenia::FTool &A = Xenia::PlasmaMk(m - 1), &B = Xenia::PlasmaMk(m);
			bStrong &= B.Rock > A.Rock && B.Reach > A.Reach && B.Fuse > A.Fuse && B.FuseReach > A.FuseReach && B.Tier >= A.Tier;
		}
		Check(TEXT("each_mk_makes_both_arcs_stronger"), bStrong && Xenia::PlasmaMk(1).Tier == 1 && Xenia::PlasmaMk(3).Tier == 3 && Xenia::PlasmaMk(1).bPlasma, TEXT(""));
		int32 Wd, Sn, Ore[4]; Xenia::ToolCost(1, Wd, Sn, Ore);
		Check(TEXT("mk1_costs_only_gathered_basics"), Wd > 0 && Sn > 0 && Ore[0] + Ore[1] + Ore[2] + Ore[3] == 0, Xenia::ToolCostText(1));
		P->AddGathered(Xenia::IT_Wood, Wd, TEXT("test")); P->AddGathered(Xenia::IT_Stone, Sn + 6, TEXT("test"));
		const int32 W0 = P->HasMaterial(Xenia::IT_Wood), S0 = P->HasMaterial(Xenia::IT_Stone);
		bool bOk = false;
		const FString Msg = P->BenchOp(30, 1, 0, bOk);
		const FXeniaItem* H = P->Held();
		Check(TEXT("hand_craft_plasma_mk1"), bOk && H && H->Kind == Xenia::IT_Plasma && P->Tool().Mk == 1 && P->HasMaterial(Xenia::IT_Wood) == W0 - Wd && P->HasMaterial(Xenia::IT_Stone) == S0 - Sn,
			FString::Printf(TEXT("\"%s\" held=%s wood %d->%d stone %d->%d"), *Msg, H ? *Xenia::ItemLabel(*H) : TEXT("-"), W0, P->HasMaterial(Xenia::IT_Wood), S0, P->HasMaterial(Xenia::IT_Stone)));
		FString Why;
		const uint8 S = HitCell(P, FVector2D(0, -110), XeniaMatter::Stone, 4.f, Why);
		Check(TEXT("mk1_cuts_stone"), S == XeniaMatter::Air, FString::Printf(TEXT("cell=%d why=\"%s\""), S, *Why));
		const uint8 C = HitCell(P, FVector2D(110, 110), XeniaMatter::Cobaltine, 3.f, Why);
		Check(TEXT("mk1_cant_cut_cobaltine"), C == XeniaMatter::Cobaltine && Why.Contains(TEXT("Mk II")), FString::Printf(TEXT("cell=%d why=\"%s\""), C, *Why));
		float H0, H1; Rock(100.f, H0, H1);
		Check(TEXT("mk1_breaks_rock"), H0 > 0.f && H1 < H0, FString::Printf(TEXT("hp %.0f->%.0f"), H0, H1));
		// Mk I's cutting arc is short: a cell 12 m below a raised eye is out of reach (Mk IV reaches it later)
		const uint8 FarS = HitCell(P, FVector2D(220, 0), XeniaMatter::Stone, 2.f, Why, 1200.f);
		Check(TEXT("mk1_reach_is_short"), FarS == XeniaMatter::Stone, FString::Printf(TEXT("cell=%d"), FarS));
		// the fusing arc is the same tool: lay mined stone close in, not from far
		FVector At; FString FWhy;
		const FVector Eye = P->GetPawnViewLocation();
		const bool bNear = V->ServerFuse(P, Eye, (FVector(Eye.X + 220.f, Eye.Y + 220.f, V->SurfaceZ(Eye.X + 220.f, Eye.Y + 220.f)) - Eye).GetSafeNormal(), At, FWhy);
		Check(TEXT("mk1_fuses_close"), bNear, FString::Printf(TEXT("why=\"%s\""), *FWhy));
		const FVector Hi = Eye + FVector(0, 0, 800.f);
		const bool bFar = V->ServerFuse(P, Hi, (FVector(Hi.X - 220.f, Hi.Y - 220.f, V->SurfaceZ(Hi.X - 220.f, Hi.Y - 220.f)) - Hi).GetSafeNormal(), At, FWhy);
		Check(TEXT("mk1_fuse_reach_is_short"), !bFar && FWhy.Contains(TEXT("within")), FString::Printf(TEXT("why=\"%s\""), *FWhy));
		// upgrade the same tool with what it cuts: Mk II by hand
		Xenia::ToolCost(2, Wd, Sn, Ore);
		P->AddGathered(Xenia::IT_Stone, Sn, TEXT("test")); P->AddOre(Ore[0], 0);
		const int32 Uid = H ? H->Uid : -1;
		const FString Msg2 = P->BenchOp(30, 2, 0, bOk);
		H = P->Held();
		Check(TEXT("hand_upgrade_mk2_same_tool"), bOk && H && H->Uid == Uid && H->Mk == 2 && CountKind(P, Xenia::IT_Plasma) == 1 && Ore[0] > 0, FString::Printf(TEXT("\"%s\" held=%s"), *Msg2, H ? *Xenia::ItemLabel(*H) : TEXT("-")));
		const uint8 C2 = HitCell(P, FVector2D(-110, 110), XeniaMatter::Cobaltine, 4.f, Why);
		Check(TEXT("mk2_cuts_cobaltine"), C2 == XeniaMatter::Air, FString::Printf(TEXT("cell=%d why=\"%s\""), C2, *Why));
		const uint8 E = HitCell(P, FVector2D(110, -110), XeniaMatter::Emberite, 3.f, Why);
		Check(TEXT("mk2_cant_cut_deep_emberite"), E == XeniaMatter::Emberite && Why.Contains(TEXT("Mk III")), FString::Printf(TEXT("cell=%d why=\"%s\""), E, *Why));
		// Mk III is fitted at a Workbench: not out here
		Xenia::ToolCost(3, Wd, Sn, Ore);
		for (int32 t = 0; t < 4; ++t) P->AddOre(Ore[t], t);
		const FString Msg3 = P->BenchOp(30, 3, 0, bOk);
		Check(TEXT("mk3_needs_bench"), !bOk && Msg3.Contains(TEXT("Workbench")) && P->Held() && P->Held()->Mk == 2, Msg3);
		// walk up to a world workbench (the town and outpost workshops have them)
		AXeniaPiece* Bench = nullptr; float BD = 1e18f;
		for (TActorIterator<AXeniaPiece> It(W); It; ++It) if (It->Type == XeniaBase::P_Workbench) { const float D2 = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D2 < BD) { BD = D2; Bench = *It; } }
		Check(TEXT("world_workbench_exists"), Bench != nullptr, Bench ? Bench->GetActorLocation().ToCompactString() : FString(TEXT("none")));
		if (!Bench) { Step = 999; return; }
		if (V) V->EnsureLoadedAround(Bench->GetActorLocation(), 3000.f);
		Stand(P, FVector2D(Bench->GetActorLocation()) + FVector2D(250.f, 0.f));
		Wait = 1.2f; Step = 3; return;
	}
	case 3:
	{
		bool bOk = false;
		const FString Msg = P->BenchOp(30, 3, 0, bOk);
		Check(TEXT("bench_upgrades_mk3"), bOk && P->Held() && P->Held()->Mk == 3, Msg);
		int32 Wd, Sn, Ore[4]; Xenia::ToolCost(4, Wd, Sn, Ore);
		for (int32 t = 0; t < 4; ++t) P->AddOre(Ore[t], t);
		const FString Msg2 = P->BenchOp(30, 4, 0, bOk);
		Check(TEXT("bench_upgrades_mk4_from_deep_ore"), bOk && P->Held() && P->Held()->Mk == 4 && CountKind(P, Xenia::IT_Plasma) == 1 && Ore[2] > 0 && Ore[3] > 0,
			FString::Printf(TEXT("\"%s\" cost=%s"), *Msg2, *Xenia::ToolCostText(4)));
		// back out to open ground (a town floor sits above the soil) to try it
		Stand(P, FVector2D(Spot));
		Wait = 1.2f; Step = 5; return;
	}
	case 5:
	{
		FString Why;
		const int32 S = SlotOf(P, Xenia::IT_Plasma);
		Check(TEXT("plasma_is_a_hotbar_item"), S != INDEX_NONE && S < Xenia::HotSlots && P->Tool().bPlasma && P->Tool().Mk == 4, FString::Printf(TEXT("slot=%d mk=%d"), S, P->Tool().Mk));
		const uint8 F = HitCell(P, FVector2D(-110, -110), XeniaMatter::Voidstone, 4.f, Why, 900.f);
		Check(TEXT("mk4_cuts_deep_ore_from_far"), F == XeniaMatter::Air, FString::Printf(TEXT("cell=%d why=\"%s\""), F, *Why));
		const uint8 FarS = HitCell(P, FVector2D(0, 220), XeniaMatter::Stone, 3.f, Why, 1200.f);
		Check(TEXT("higher_mk_reaches_farther"), FarS == XeniaMatter::Air, FString::Printf(TEXT("cell=%d why=\"%s\""), FarS, *Why));
		// and it drops with everything else, still Mk IV
		P->ProtectLeft = 0.f; P->bProtectOff = true;
		P->TakeDamage(5000.f, FDamageEvent(), nullptr, nullptr);
		Bag = P->LastBag;
		int32 InBag = 0; if (Bag.IsValid()) for (const FXeniaItem& It : Bag->Items) InBag += It.Kind == Xenia::IT_Plasma;
		Check(TEXT("plasma_drops_on_death"), P->bDead && CountKind(P, Xenia::IT_Plasma) == 0 && InBag == 1, FString::Printf(TEXT("dead=%d carried=%d in_capsule=%d"), P->bDead ? 1 : 0, CountKind(P, Xenia::IT_Plasma), InBag));
		P->ServerPickSpawn(0);
		Step = 4; return;
	}
	case 4:
	{
		if (P->bDead) { if (T > 200.f) { Check(TEXT("respawned"), false, TEXT("still dead")); Step = 999; } return; }
		int32 Any = 0; for (const FXeniaItem& It : P->Inv) Any += !It.IsEmpty();
		Check(TEXT("respawn_bare_handed"), CountKind(P, Xenia::IT_Gun) == 0 && CountKind(P, Xenia::IT_Plasma) == 0 && !P->Tool().bPlasma && P->Tool().Tier == 0,
			FString::Printf(TEXT("items=%d guns=%d hand=\"%s\""), Any, CountKind(P, Xenia::IT_Gun), *P->ToolName()));
		int32 InBag = 0, BagMk = 0; if (Bag.IsValid()) for (const FXeniaItem& It : Bag->Items) if (It.Kind == Xenia::IT_Plasma) { ++InBag; BagMk = It.Mk; }
		Check(TEXT("plasma_waits_in_capsule_still_mk4"), InBag == 1 && BagMk == 4, FString::Printf(TEXT("in_capsule=%d mk=%d"), InBag, BagMk));
		Step = 999; return;
	}
	default:
		Step = 1000;
		XENIA_TLOG(LogXeniaToolsTest, Log, TEXT("XeniaToolsTest DONE pass=%d fail=%d"), Pass, Fail);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
}
