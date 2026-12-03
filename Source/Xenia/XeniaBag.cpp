#include "XeniaBag.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "XeniaItems.h"
#include "XeniaSave.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaBag, Log, All);

AXeniaBag::AXeniaBag()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;   // small, and the owner's marker should never pop
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	RootComponent = Pivot;
	auto Mk = [this](const TCHAR* N) { UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(N); C->SetupAttachment(Pivot); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); return C; };
	Sack = Mk(TEXT("Sack")); Knot = Mk(TEXT("Knot")); Pillar = Mk(TEXT("Pillar"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Pivot);
	Light->SetRelativeLocation(FVector(0, 0, 120));
	Light->SetIntensity(5000.f); Light->SetAttenuationRadius(700.f); Light->SetCastShadows(false);
	Light->SetLightColor(FLinearColor(1.f, 0.6f, 0.2f));
}

void AXeniaBag::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaBag, bPvPDrop);
	DOREPLIFETIME(AXeniaBag, Ore);
	DOREPLIFETIME(AXeniaBag, NumGuns);
	DOREPLIFETIME(AXeniaBag, OwnerName);
	DOREPLIFETIME(AXeniaBag, ExpireAt);
	DOREPLIFETIME(AXeniaBag, NumItems);
	DOREPLIFETIME(AXeniaBag, Items);
}

int32 AXeniaBag::Value() const { int32 V = 0; for (int32 t = 0; t < 4; ++t) V += Ore[t] * Xenia::OreValue(t); return V; }

FString AXeniaBag::Contents() const
{
	FString S;
	for (int32 t = 0; t < 4; ++t) if (Ore[t] > 0) S += FString::Printf(TEXT("%s%d %s"), S.IsEmpty() ? TEXT("") : TEXT(", "), Ore[t], Xenia::OreShort(t));
	if (NumGuns > 0) S += FString::Printf(TEXT("%s%d gun%s"), S.IsEmpty() ? TEXT("") : TEXT(", "), NumGuns, NumGuns > 1 ? TEXT("s") : TEXT(""));
	if (NumItems > 0) S += FString::Printf(TEXT("%s%d item%s"), S.IsEmpty() ? TEXT("") : TEXT(", "), NumItems, NumItems > 1 ? TEXT("s") : TEXT(""));
	return S.IsEmpty() ? FString(TEXT("empty")) : S;
}

void AXeniaBag::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AXeniaBag::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || bBuilt) return;
	bBuilt = true;
	// a standing loot capsule: dark shell, glowing cyan core band and cap, under a tall pillar you can see from far off
	const FLinearColor Core(0.3f, 0.95f, 1.f);
	Sack->SetStaticMesh(Hub->Cylinder); Sack->SetRelativeLocation(FVector(0, 0, 60)); Sack->SetRelativeScale3D(FVector(0.55f, 0.55f, 1.1f));
	if (Hub->ColorMat) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hub->ColorMat, this); M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.13f, 0.17f)); Sack->SetMaterial(0, M); }
	Knot->SetStaticMesh(Hub->Sphere); Knot->SetRelativeLocation(FVector(0, 0, 118)); Knot->SetRelativeScale3D(FVector(0.5f, 0.5f, 0.32f));
	Knot->SetMaterial(0, AXeniaFX::Glow(this, Core, 4.f));
	Pillar->SetStaticMesh(Hub->Cylinder); Pillar->SetRelativeLocation(FVector(0, 0, 1100)); Pillar->SetRelativeScale3D(FVector(0.12f, 0.12f, 20.f));
	Pillar->SetMaterial(0, AXeniaFX::Glow(this, Core, 3.f));
	Light->SetLightColor(Core);
}

void AXeniaBag::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (!bBuilt) Build();
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const float Left = ExpireAt - Now;
	// bob, and blink the pillar in the last 30 seconds
	if (Knot) Knot->SetRelativeLocation(FVector(0, 0, 118 + 5.f * FMath::Sin(T * 2.5f)));
	if (Pillar) Pillar->SetVisibility(Left > 30.f || FMath::Frac(T * 2.f) < 0.6f);
	if (!HasAuthority()) return;
	PickT -= Dt;
	if (ExpireAt > 0.f && Left <= 0.f)
	{
		UE_LOG(LogXeniaBag, Log, TEXT("XeniaBag expired owner=%s contents=%s"), *OwnerName, *Contents());
		if (Items.Num() > 0 || !OwnerAccount.IsEmpty()) { SealAndReturn(); return; }
		if (AXeniaGameState* G = GetWorld()->GetGameState<AXeniaGameState>()) G->AddFeed(FString::Printf(TEXT("%s's bag crumbled away"), *OwnerName));
		if (AXeniaCharacter* O = Owner.Get()) O->ClearBagMarker(this);
		Destroy();
		return;
	}
}

void AXeniaBag::TakeAll(AXeniaCharacter* P)
{
	if (!HasAuthority() || !P || P->bDead || IsPendingKillPending()) return;
	const bool bOwnerHere = Owner.IsValid() && !Owner->IsPendingKillPending();
	if (bPvPDrop && P != Owner.Get())
	{
		// open PvP: whoever walks over the bag of a player who was killed by another player takes the ore.
		// Guns are tied to their owner's armory, so they still go back to the owner (or to the taker if the owner left).
		const int32 None[4] = { 0, 0, 0, 0 };
		GiveItems(P);   // v0.8: real items belong to whoever opens a PvP capsule
		P->RecoverBag(Ore, bOwnerHere ? TArray<FXeniaGun>() : Guns);
		for (const FXeniaGun& G : Guns) if (!bOwnerHere) P->NoteKnownGun(G);
		P->ClientBaseMsg(FString::Printf(TEXT("You looted %s's bag: %s"), *OwnerName, *Contents()), true);
		if (bOwnerHere)
		{
			Owner->RecoverBag(None, Guns);
			Owner->ClearBagMarker(this);
			Owner->ClientBaseMsg(FString::Printf(TEXT("%s looted your bag%s"), *P->DisplayName(), Guns.Num() ? TEXT(" (your guns came back to you)") : TEXT("")), false);
		}
		if (AXeniaGameState* G = GetWorld()->GetGameState<AXeniaGameState>()) G->AddFeed(FString::Printf(TEXT("%s looted %s's bag"), *P->DisplayName(), *OwnerName));
		UE_LOG(LogXeniaBag, Log, TEXT("XeniaBag looted owner=%s by=%s contents=%s pvp=1"), *OwnerName, *P->DisplayName(), *Contents());
		AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 60), FLinearColor(1.f, 0.6f, 0.2f), 60.f, 0.3f, 10);
		Destroy();
		return;
	}
	// your friend can carry your bag back for you: it always goes to its owner if they're still here
	AXeniaCharacter* To = bOwnerHere ? Owner.Get() : P;
	GiveItems(To);
	To->RecoverBag(Ore, Guns);
	To->ClearBagMarker(this);
	const FString Who = P == To ? FString(TEXT("")) : FString::Printf(TEXT(" (carried back by %s)"), *P->DisplayName());
	To->ClientBaseMsg(FString::Printf(TEXT("Bag recovered: %s%s"), *Contents(), *Who), true);
	if (P != To) P->ClientBaseMsg(FString::Printf(TEXT("You recovered %s's bag"), *OwnerName), true);
	UE_LOG(LogXeniaBag, Log, TEXT("XeniaBag recovered owner=%s by=%s contents=%s"), *OwnerName, *P->DisplayName(), *Contents());
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 60), FLinearColor(1.f, 0.6f, 0.2f), 60.f, 0.3f, 10);
	Destroy();
	return;
}

bool AXeniaBag::IsEmptyNow() const
{
	if (Items.Num() || Guns.Num()) return false;
	for (int32 t = 0; t < 4; ++t) if (Ore[t] > 0) return false;
	return true;
}

bool AXeniaBag::CanTakeOne(const AXeniaCharacter* P, FString& Why) const
{
	const bool bOwnerHere = Owner.IsValid() && !Owner->IsPendingKillPending();
	if (bPvPDrop || !bOwnerHere || P == Owner.Get()) return true;
	Why = FString::Printf(TEXT("This is %s's capsule: TAKE ALL carries it back to them"), *OwnerName);
	return false;
}

void AXeniaBag::TakeOne(AXeniaCharacter* P, int32 Index)
{
	if (!HasAuthority() || !P || P->bDead || !Items.IsValidIndex(Index)) return;
	FString Why;
	if (!CanTakeOne(P, Why)) { P->ClientBaseMsg(Why, false); return; }
	FXeniaItem It = Items[Index];
	if (!P->CanAdd(It)) { P->ClientBaseMsg(TEXT("No room: free a hotbar or backpack slot"), false); return; }
	P->AddItem(It, TEXT("capsule_take"));
	if (Xenia::IsAmmoItem(It.Kind) && P->AmmoLeftover > 0) Items[Index].Count = P->AmmoLeftover;
	else Items.RemoveAt(Index);
	NumItems = Items.Num();
	UE_LOG(LogXeniaBag, Log, TEXT("XeniaBag take_one owner=%s by=%s item=%s"), *OwnerName, *P->DisplayName(), *Xenia::ItemLog(It));
	if (IsEmptyNow())
	{
		if (AXeniaCharacter* O = Owner.Get()) O->ClearBagMarker(this);
		Destroy();
	}
}

void AXeniaBag::GiveItems(AXeniaCharacter* To)
{
	if (!To || Items.Num() == 0) return;
	int32 Overflow = 0;
	for (const FXeniaItem& It : Items)
	{
		if (To->bItems && To->AddItem(It, TEXT("capsule")))
		{
			if (Xenia::IsAmmoItem(It.Kind) && To->AmmoLeftover > 0) { FXeniaItem Rest = It; Rest.Count = To->AmmoLeftover; if (To->StashAdd(Rest)) ++Overflow; }
			continue;
		}
		// no room on them: it goes home to their crate instead of vanishing
		if (To->StashAdd(It)) { ++Overflow; XeniaItems::Log(To, TEXT("capsule_to_crate"), It); }
		else XeniaItems::Log(To, TEXT("capsule_lost_full"), It);
	}
	if (Overflow) To->ClientBaseMsg(FString::Printf(TEXT("%d item%s didn't fit and went to your Storage Crate"), Overflow, Overflow > 1 ? TEXT("s") : TEXT("")), true);
	Items.Reset(); NumItems = 0;
}

void AXeniaBag::SealAndReturn()
{
	AXeniaCharacter* O = Owner.Get();
	if (O && O->IsPendingKillPending()) O = nullptr;
	int32 Ret = 0;
	if (O && O->bItems)
	{
		for (const FXeniaItem& It : Items) { if (O->StashAdd(It)) ++Ret; XeniaItems::Log(O, TEXT("capsule_sealed_home"), It); }
		for (int32 t = 0; t < 4; ++t) if (Ore[t] > 0) O->GrantOre(t, Ore[t]);
		O->ClearBagMarker(this);
		O->ClientBaseMsg(FString::Printf(TEXT("Your loot capsule sealed and went home: %s is in your Storage Crate"), *Contents()), true);
	}
	else if (!OwnerAccount.IsEmpty())
	{
		// the owner is offline: straight into their record on the server
		if (FXeniaLedger* L = UXeniaSave::Get()->Ledger.Find(OwnerAccount))
		{
			for (const FXeniaItem& It : Items) if (L->Stash.Num() < Xenia::MaxStash) { L->Stash.Add(It); ++Ret; XeniaItems::LogText(FString::Printf(TEXT("capsule_sealed_home_offline acct=%s item=%s"), *OwnerAccount, *Xenia::ItemLog(It))); }
			L->Bank.SetNumZeroed(4);
			for (int32 t = 0; t < 4; ++t) L->Bank[t] += Ore[t];
			UXeniaSave::MarkDirty();
		}
	}
	UE_LOG(LogXeniaBag, Log, TEXT("XeniaBag sealed owner=%s returned_items=%d contents=%s"), *OwnerName, Ret, *Contents());
	if (AXeniaGameState* G = GetWorld()->GetGameState<AXeniaGameState>()) G->AddFeed(FString::Printf(TEXT("%s's loot capsule sealed and went home"), *OwnerName));
	Items.Reset(); NumItems = 0;
	Destroy();
}
