#include "XeniaExtract.h"
#include "XeniaCharacter.h"
#include "XeniaRattler.h"
#include "XeniaItems.h"
#include "XeniaPlanet.h"
#include "XeniaSites.h"
#include "XeniaWorkshop.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaSynth.h"
#include "XeniaSave.h"
#include "XeniaGameMode.h"
#include "XeniaGameState.h"
#include "XeniaPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaExtract, Log, All);

namespace
{
	UMaterialInterface* SmokeBase(const UObject* Ctx, bool& bTranslucent)
	{
		static TWeakObjectPtr<UMaterialInterface> M; static bool bTried = false, bTr = false;
		if (!bTried)
		{
			bTried = true;
			if (UMaterialInterface* L = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Xenia/Materials/M_XSmoke.M_XSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { M = L; bTr = true; }
		}
		bTranslucent = bTr && M.IsValid();
		if (bTranslucent) return M.Get();
		AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Ctx);
		return Hub ? Hub->ColorMat.Get() : nullptr;
	}

	UMaterialInstanceDynamic* SmokeMat(UObject* Outer, const FLinearColor& C, float Opacity)
	{
		bool bTr = false;
		UMaterialInterface* B = SmokeBase(Outer, bTr);
		if (!B) return nullptr;
		UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(B, Outer);
		MI->SetVectorParameterValue(TEXT("Color"), C);
		MI->SetVectorParameterValue(TEXT("Color2"), C * 0.8f);
		MI->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		return MI;
	}

	UStaticMeshComponent* AddPart(AActor* A, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, UMaterialInterface* Mat, bool bCollide)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bCollide) C->SetCollisionProfileName(TEXT("BlockAll"));
		C->SetCanEverAffectNavigation(false);
		C->RegisterComponent();
		return C;
	}

	UMaterialInstanceDynamic* Solid(UObject* Outer, const FLinearColor& C)
	{
		AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Outer);
		if (!Hub || !Hub->ColorMat) return nullptr;
		UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Hub->ColorMat, Outer);
		MI->SetVectorParameterValue(TEXT("Color"), C);
		MI->SetVectorParameterValue(TEXT("Color2"), C * 0.7f);
		return MI;
	}

	bool IsDedicated(const UObject* O) { return O->GetWorld() && O->GetWorld()->GetNetMode() == NM_DedicatedServer; }

	bool HostileTo(const AXeniaCharacter* Owner, const AActor* Other, const FString& OwnerKey)
	{
		if (!Other || Other == Owner) return false;
		if (const AXeniaCharacter* Me = Cast<AXeniaCharacter>(Other); Me && !OwnerKey.IsEmpty() && Xenia::TrapOwnerKey(Me) == OwnerKey) return false;   // the owner in a new body
		if (const AXeniaRattler* R = Cast<AXeniaRattler>(Other)) return R->Health > 0.f;
		const AXeniaCharacter* C = Cast<AXeniaCharacter>(Other);
		if (!C || C->bDead) return false;
		// traps keep working when their owner is far away (even at home): only the target's side counts
		const AXeniaGameState* GS = C->GetWorld() ? C->GetWorld()->GetGameState<AXeniaGameState>() : nullptr;
		if (!GS || !GS->bPvP || C->IsProtected()) return false;
		return !Xenia::InSafeZone(C->GetActorLocation());
	}
}

FString Xenia::TrapOwnerKey(const AXeniaCharacter* C)
{
	if (!C) return FString();
	if (!C->AccountId.IsEmpty()) return TEXT("a:") + C->AccountId;
	if (const AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(C->GetController()); PC && !PC->AccountId.IsEmpty()) return TEXT("a:") + PC->AccountId;
	return TEXT("n:") + C->DisplayName();
}

static AXeniaCharacter* FindTrapOwner(const UWorld* W, const TWeakObjectPtr<AXeniaCharacter>& Placer, const FString& Key)
{
	if (AXeniaCharacter* P = Placer.Get(); P && !P->bDead) return P;
	if (W && !Key.IsEmpty())
		for (TActorIterator<AXeniaCharacter> It(W); It; ++It)
			if (!It->bDead && !It->bIsBot && Xenia::TrapOwnerKey(*It) == Key) return *It;
	return nullptr;
}

void AXeniaMine::SetPlacer(AXeniaCharacter* C) { Placer = C; PlacerKey = Xenia::TrapOwnerKey(C); }
AXeniaCharacter* AXeniaMine::PlacerNow() const { return FindTrapOwner(GetWorld(), Placer, PlacerKey); }
void AXeniaTurret::SetPlacer(AXeniaCharacter* C) { Placer = C; PlacerKey = Xenia::TrapOwnerKey(C); }
AXeniaCharacter* AXeniaTurret::PlacerNow() const { return FindTrapOwner(GetWorld(), Placer, PlacerKey); }

// ------------------------------------------------------------------ haul
bool FXeniaHaul::IsEmpty() const
{
	for (int32 v : Ore) if (v > 0) return false;
	for (const FXeniaItem& It : Items) if (!It.IsEmpty()) return false;
	return true;
}

int32 FXeniaHaul::Value() const
{
	int32 V = 0;
	for (int32 t = 0; t < Ore.Num() && t < 4; ++t) V += Ore[t] * Xenia::OreValue(t);
	for (const FXeniaItem& It : Items)
		if (!It.IsEmpty()) V += It.Kind == Xenia::IT_Gun ? 40 + 40 * It.Gun.Rarity : (It.Kind == Xenia::IT_Part ? 35 : 8 * It.Count);
	return V;
}

FString FXeniaHaul::Text() const
{
	FString S;
	for (int32 t = 0; t < Ore.Num() && t < 4; ++t) if (Ore[t] > 0) S += FString::Printf(TEXT("%s%d %s"), S.IsEmpty() ? TEXT("") : TEXT(", "), Ore[t], Xenia::OreShort(t));
	int32 N = 0; for (const FXeniaItem& It : Items) if (!It.IsEmpty()) ++N;
	if (N) S += FString::Printf(TEXT("%s%d item%s"), S.IsEmpty() ? TEXT("") : TEXT(", "), N, N > 1 ? TEXT("s") : TEXT(""));
	return S.IsEmpty() ? FString(TEXT("nothing")) : S;
}

namespace XeniaHaul
{
bool IsHumanAlive(const AXeniaCharacter* C) { return C && !C->bDead && !C->bIsBot && IsValid(C); }

FXeniaHaul Peek(const AXeniaCharacter* P)
{
	FXeniaHaul H; H.Ore.SetNumZeroed(4);
	if (!P) return H;
	for (int32 t = 0; t < 4; ++t) H.Ore[t] += P->Carry[t];
	for (int32 i = 0; i < P->Inv.Num(); ++i)
	{
		const FXeniaItem& It = P->Inv[i];
		if (It.IsEmpty()) continue;
		const int32 Tier = Xenia::OreTierOfItem(It.Kind);
		const int32 WT = Xenia::WildBankTier(It.Kind);
		if (Tier >= 0) H.Ore[Tier] += It.Count;
		else if (WT >= 0) H.Ore[WT] += It.Count * Xenia::WildBankMult(It.Kind);
		else if (i >= Xenia::HotSlots) H.Items.Add(It);
	}
	return H;
}

FXeniaHaul TakeFrom(AXeniaCharacter* P)
{
	FXeniaHaul H = Peek(P);
	if (!P || !P->HasAuthority()) return H;
	for (int32 t = 0; t < 4; ++t) P->Carry[t] = 0;
	P->CarryGuns.Reset();
	for (int32 i = 0; i < P->Inv.Num(); ++i)
	{
		FXeniaItem& It = P->Inv[i];
		if (It.IsEmpty()) continue;
		if (Xenia::IsOreItem(It.Kind) || Xenia::WildBankTier(It.Kind) >= 0 || i >= Xenia::HotSlots) { XeniaItems::Log(P, TEXT("haul_load"), It); It = FXeniaItem(); }
	}
	P->bHoldingGun = P->HoldingGun();
	if (P->IsLocallyControlled()) { UXeniaSave* S = UXeniaSave::Get(); S->Carried.SetNumZeroed(Xenia::NumOreTiers); for (int32& c : S->Carried) c = 0; S->CarriedGuns.Reset(); UXeniaSave::MarkDirty(); }
	P->WriteLedger();
	return H;
}

void Deliver(AXeniaCharacter* To, const FXeniaHaul& H, const FString& Msg)
{
	if (!To || !To->HasAuthority()) return;
	for (int32 t = 0; t < H.Ore.Num() && t < 4; ++t)
		if (H.Ore[t] > 0) { To->Bank[t] += H.Ore[t]; To->ClientBankOre((uint8)t, H.Ore[t]); }
	int32 Lost = 0;
	for (const FXeniaItem& It : H.Items)
	{
		if (It.IsEmpty()) continue;
		FXeniaItem Copy = It;
		if (To->StashAdd(Copy)) XeniaItems::Log(To, TEXT("haul_home"), Copy);
		else if (To->AddItem(Copy, TEXT("haul_home_pack"))) {}
		else { ++Lost; XeniaItems::Log(To, TEXT("haul_lost_full"), Copy); }
	}
	To->WriteLedger();
	FString M = Msg;
	if (Lost) M += FString::Printf(TEXT(" (%d item%s didn't fit in your crate)"), Lost, Lost > 1 ? TEXT("s") : TEXT(""));
	To->ClientBaseMsg(M, true);
	if (FXeniaLedger* L = UXeniaSave::Get()->Ledger.Find(To->AccountId)) if (To->bServerLedger) To->ClientWallet(*L, M);
	To->bBaseDirty = true;
}

float BootSeconds(const FXeniaHaul& H, int32 Seed)
{
	float Over = 0.f;
#if !UE_BUILD_SHIPPING
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaBootSecs="), Over) && Over > 0.f) return Over;
#endif
	FRandomStream R(Seed);
	return FMath::Clamp(60.f + H.Value() / 12.f + R.FRandRange(0.f, 15.f), 60.f, 120.f);
}

FVector DrySpot(UWorld* W, const FVector2D& Want, float& OutZ)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	OutZ = 0.f;
	if (!Pl) return FVector(Want, 0.f);
	FVector2D Best = Want; float BestScore = 1e9f; float BestZ = Pl->FloorZ(Want.X, Want.Y);
	for (int32 Ring = 0; Ring <= 4; ++Ring)
		for (int32 k = 0; k < (Ring ? 8 : 1); ++k)
		{
			const FVector2D C = Want + (Ring ? FVector2D(FMath::Cos(k * PI / 4.f), FMath::Sin(k * PI / 4.f)) * Ring * 900.f : FVector2D::ZeroVector);
			const float Z0 = Pl->FloorZ(C.X, C.Y);
			if (Z0 < Pl->SeaZ(C.X, C.Y) + 80.f) continue;
			float Lo = Z0, Hi = Z0;
			for (int32 c = 0; c < 4; ++c) { const float Z = Pl->FloorZ(C.X + (c & 1 ? 700.f : -700.f), C.Y + (c & 2 ? 700.f : -700.f)); Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z); }
			const float Score = (Hi - Lo) + Ring * 60.f;
			if (Score < BestScore) { BestScore = Score; Best = C; BestZ = Z0; }
		}
	OutZ = BestZ;
	return FVector(Best, BestZ);
}
}

// ------------------------------------------------------------------ smoke
AXeniaSmoke::AXeniaSmoke()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	InitialLifeSpan = Life + 0.5f;
}

void AXeniaSmoke::BeginPlay()
{
	Super::BeginPlay();
	XeniaSynth::PlayAt(this, XeniaSynth::SmokePop, GetActorLocation(), 0.9f, 1.f, true);
	if (IsDedicated(this)) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Hub->Sphere) return;
	FRandomStream R(GetUniqueID());
	for (int32 i = 0; i < 14; ++i)
	{
		const FVector Off = FVector(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f), R.FRandRange(0.f, 0.7f)) * FVector(Radius * 0.6f, Radius * 0.6f, Radius * 0.8f);
		UMaterialInstanceDynamic* M = SmokeMat(this, FLinearColor(0.42f, 0.43f, 0.45f) * R.FRandRange(0.85f, 1.1f), 0.f);
		UStaticMeshComponent* C = AddPart(this, RootComponent, Hub->Sphere, Off, FVector(0.1f), M, false);
		C->SetCastShadow(false);
		Puffs.Add(C); PuffOff.Add(Off); PuffSize.Add(R.FRandRange(5.f, 8.f)); Mats.Add(M);
	}
}

void AXeniaSmoke::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	const float Grow = FMath::Clamp(Age / 1.6f, 0.f, 1.f), Fade = FMath::Clamp((Life - Age) / 2.5f, 0.f, 1.f);
	for (int32 i = 0; i < Puffs.Num(); ++i)
	{
		if (!Puffs[i]) continue;
		const float S = PuffSize[i] * FMath::Lerp(0.25f, 1.f, FMath::Sqrt(Grow)) * (1.f + 0.04f * Age);
		Puffs[i]->SetRelativeScale3D(FVector(S));
		Puffs[i]->SetRelativeLocation(PuffOff[i] * FMath::Lerp(0.3f, 1.f, Grow) + FVector(0, 0, 12.f * Age));
		if (Mats[i]) Mats[i]->SetScalarParameterValue(TEXT("Opacity"), 0.85f * Fade * FMath::Min(1.f, Grow * 2.f));
		if (Fade <= 0.05f) Puffs[i]->SetVisibility(false);
	}
}

bool AXeniaSmoke::BlocksSight(const UWorld* W, const FVector& A, const FVector& B)
{
	if (!W) return false;
	for (TActorIterator<AXeniaSmoke> It(const_cast<UWorld*>(W)); It; ++It)
	{
		if (It->Age < 0.8f || It->Age > Life - 1.5f) continue;
		const FVector C = It->GetActorLocation() + FVector(0, 0, Radius * 0.35f);
		const FVector P = FMath::ClosestPointOnSegment(C, A, B);
		if (FVector::DistSquared(P, C) < Radius * Radius) return true;
	}
	return false;
}

int32 AXeniaSmoke::NumLive(const UWorld* W)
{
	int32 N = 0;
	if (W) for (TActorIterator<AXeniaSmoke> It(const_cast<UWorld*>(W)); It; ++It) ++N;
	return N;
}

// ------------------------------------------------------------------ mine
AXeniaMine::AXeniaMine()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Blink = CreateDefaultSubobject<UPointLightComponent>(TEXT("Blink"));
	Blink->SetupAttachment(Body);
	Blink->SetIntensity(0.f); Blink->SetAttenuationRadius(140.f); Blink->SetCastShadows(false);
	Blink->SetLightColor(FLinearColor(1.f, 0.1f, 0.05f));
	InitialLifeSpan = 900.f;
}

void AXeniaMine::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		Body->SetStaticMesh(Hub->Cylinder);
		Body->SetWorldScale3D(FVector(0.32f, 0.32f, 0.06f));
		Body->SetMaterial(0, Solid(this, FLinearColor(0.08f, 0.08f, 0.07f)));
	}
}

void AXeniaMine::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (Blink) Blink->SetIntensity(T > ArmTime && FMath::Frac(T * 0.8f) < 0.08f ? 400.f : 0.f);
	if (!HasAuthority() || bBlown) return;
	if (FuseT >= 0.f) { FuseT -= Dt; if (FuseT <= 0.f) Blow(); return; }
	if (T < ArmTime) return;
	const FVector At = GetActorLocation();
	AXeniaCharacter* Own = PlacerNow();
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (!HostileTo(Own, *It, PlacerKey) || FVector::DistSquared(It->GetActorLocation(), At) > Trigger * Trigger) continue;
		FuseT = 0.35f;
		MulticastClick();
		UE_LOG(LogXeniaExtract, Log, TEXT("XeniaTrap mine tripped by=%s"), *GetNameSafe(*It));
		return;
	}
}

void AXeniaMine::MulticastClick_Implementation() { XeniaSynth::PlayAt(this, XeniaSynth::TrapClick, GetActorLocation(), 1.f); }

float AXeniaMine::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (HasAuthority() && !bBlown && Amount > 0.f && FuseT < 0.f) FuseT = 0.05f;
	return Amount;
}

void AXeniaMine::Blow()
{
	if (bBlown) return;
	bBlown = true;
	const FVector At = GetActorLocation();
	AXeniaCharacter* Own = PlacerNow();
	AController* Inst = Own ? Own->GetController() : nullptr;
	int32 Hits = 0;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), At);
		if (D > Blast || *It == Own) continue;
		if (const AXeniaCharacter* Me = Cast<AXeniaCharacter>(*It); Me && !PlacerKey.IsEmpty() && Xenia::TrapOwnerKey(Me) == PlacerKey) continue;
		if (Cast<AXeniaCharacter>(*It) && !HostileTo(Own, *It, PlacerKey)) continue;
		const float Amt = Damage * FMath::Lerp(1.f, 0.35f, D / Blast);
		It->TakeDamage(Amt, FDamageEvent(UXeniaBlastDamage::StaticClass()), Inst, this);   // the mine itself is the causer (its owner may be anywhere)
		++Hits;
	}
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaTrap mine blew hits=%d"), Hits);
	MulticastBoom(At);
	SetLifeSpan(0.3f);
	Body->SetVisibility(false);
}

void AXeniaMine::MulticastBoom_Implementation(FVector_NetQuantize At)
{
	AXeniaFX::Burst(GetWorld(), At, FLinearColor(1.f, 0.5f, 0.2f), 260.f, 0.35f, 6);
	XeniaSynth::PlayAt(this, XeniaSynth::Liftoff, At, 0.6f, 2.2f, true);
}

// ------------------------------------------------------------------ turret
AXeniaTurret::AXeniaTurret()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	Legs = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Legs"));
	RootComponent = Legs;
	Legs->SetCollisionProfileName(TEXT("BlockAll"));
	Legs->SetCanEverAffectNavigation(false);
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Legs);
	Head->SetCollisionProfileName(TEXT("BlockAll"));
	Barrel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Barrel"));
	Barrel->SetupAttachment(Head);
	Barrel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Eye = CreateDefaultSubobject<UPointLightComponent>(TEXT("Eye"));
	Eye->SetupAttachment(Head);
	Eye->SetIntensity(1800.f); Eye->SetAttenuationRadius(420.f); Eye->SetCastShadows(false);
	Eye->SetLightColor(FLinearColor(1.f, 0.6f, 0.15f));
	InitialLifeSpan = Life;
}

void AXeniaTurret::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaTurret, AimYaw);
}

void AXeniaTurret::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		Legs->SetStaticMesh(Hub->Cone); Legs->SetWorldScale3D(FVector(0.6f, 0.6f, 0.9f));
		Legs->SetMaterial(0, Solid(this, FLinearColor(0.12f, 0.12f, 0.11f)));
		Head->SetStaticMesh(Hub->Cube); Head->SetRelativeLocation(FVector(0, 0, 70.f)); Head->SetRelativeScale3D(FVector(0.8f, 0.5f, 0.45f));
		Head->SetMaterial(0, Solid(this, FLinearColor(0.2f, 0.19f, 0.16f)));
		Barrel->SetStaticMesh(Hub->Cylinder); Barrel->SetRelativeLocation(FVector(70.f, 0, 0)); Barrel->SetRelativeRotation(FRotator(-90, 0, 0)); Barrel->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.9f));
		Barrel->SetMaterial(0, Solid(this, FLinearColor(0.05f, 0.05f, 0.05f)));
		Eye->SetRelativeLocation(FVector(45.f, 0, 25.f));
	}
}

AActor* AXeniaTurret::PickTarget() const
{
	AXeniaCharacter* Own = PlacerNow();
	const FVector From = Head->GetComponentLocation() + FVector(0, 0, 20);
	AActor* Best = nullptr; float BestD = Range;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (!HostileTo(Own, *It, PlacerKey)) continue;
		const FVector To = It->GetActorLocation() + FVector(0, 0, 40);
		const float D = FVector::Dist(From, To);
		if (D >= BestD) continue;
		if (AXeniaSmoke::BlocksSight(GetWorld(), From, To)) continue;
		FHitResult H; FCollisionQueryParams Q(TEXT("XeniaTurret"), false, this); Q.AddIgnoredActor(*It); if (Own) Q.AddIgnoredActor(Own);
		if (GetWorld()->LineTraceSingleByChannel(H, From, To, ECC_Visibility, Q)) continue;
		Best = *It; BestD = D;
	}
	return Best;
}

void AXeniaTurret::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	Head->SetWorldRotation(FRotator(0, FMath::FInterpTo(Head->GetComponentRotation().Yaw, AimYaw, Dt, 12.f), 0));
	if (!HasAuthority()) return;
	ShotT -= Dt;
	if (ShotT > 0.f) return;
	ShotT = ShotEvery;
	AActor* Tgt = PickTarget();
	if (!Tgt) { AimYaw += 25.f * ShotEvery; return; }
	const FVector From = Head->GetComponentLocation() + FVector(0, 0, 20);
	const FVector To = Tgt->GetActorLocation() + FVector(0, 0, 40);
	AimYaw = (To - From).Rotation().Yaw;
	AXeniaCharacter* Own = PlacerNow();
	Tgt->TakeDamage(ShotDamage, FDamageEvent(UXeniaBlastDamage::StaticClass()), Own ? Own->GetController() : nullptr, this);
	++Shots;
	MulticastShot(From + (To - From).GetSafeNormal() * 80.f, To);
}

void AXeniaTurret::MulticastShot_Implementation(FVector_NetQuantize From, FVector_NetQuantize To)
{
	AXeniaFX::Tracer(GetWorld(), From, To, FLinearColor(1.f, 0.65f, 0.2f), 2.f, 0.06f);
	XeniaSynth::PlayAt(this, XeniaSynth::TurretShot, From, 0.7f, FMath::FRandRange(0.95f, 1.05f), true);
}

float AXeniaTurret::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || Amount <= 0.f) return 0.f;
	HP -= Amount;
	if (HP <= 0.f) { AXeniaFX::Burst(GetWorld(), GetActorLocation(), FLinearColor(1.f, 0.6f, 0.2f), 180.f, 0.3f, 5); Destroy(); }
	return Amount;
}

// ------------------------------------------------------------------ rocket pad
const TCHAR* AXeniaRocketPad::PadName(int32 I) { static const TCHAR* N[NumPads] = { TEXT("Spire Pad"), TEXT("Hive Pad") }; return N[FMath::Clamp(I, 0, NumPads - 1)]; }
FVector2D AXeniaRocketPad::PadXY(int32 I) { static const FVector2D P[NumPads] = { FVector2D(9800.f, -8800.f), FVector2D(10200.f, 9600.f) }; return P[FMath::Clamp(I, 0, NumPads - 1)]; }

AXeniaRocketPad::AXeniaRocketPad()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;   // the smoke column and the roar carry across the whole map
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaRocketPad::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaRocketPad, PadIndex);
	DOREPLIFETIME(AXeniaRocketPad, Phase);
	DOREPLIFETIME(AXeniaRocketPad, BootLeft);
	DOREPLIFETIME(AXeniaRocketPad, BootTotal);
	DOREPLIFETIME(AXeniaRocketPad, LaunchedBy);
	DOREPLIFETIME(AXeniaRocketPad, bContested);
	DOREPLIFETIME(AXeniaRocketPad, LiftT);
}

void AXeniaRocketPad::BeginPlay()
{
	Super::BeginPlay();
	Tags.AddUnique(TEXT("XeniaRocketPad"));
	Build();
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract pad=%s at=%s"), PadName(PadIndex), *GetActorLocation().ToCompactString());
}

void AXeniaRocketPad::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	UMaterialInterface* Concrete = Solid(this, FLinearColor(0.16f, 0.155f, 0.15f));
	UMaterialInterface* Steel = Solid(this, FLinearColor(0.32f, 0.33f, 0.34f));
	UMaterialInterface* Hull = Solid(this, FLinearColor(0.55f, 0.54f, 0.5f));
	UMaterialInterface* Rust = Solid(this, FLinearColor(0.3f, 0.16f, 0.09f));
	// deck: 18 m slab that reaches 6 m down so it sits on any slope
	Deck = AddPart(this, RootComponent, Hub->Cube, FVector(0, 0, -300.f), FVector(18.f, 18.f, 6.f), Concrete, true);
	for (int32 c = 0; c < 4; ++c)   // corner posts with dim amber lamps
		AddPart(this, RootComponent, Hub->Cube, FVector(c & 1 ? 820.f : -820.f, c & 2 ? 820.f : -820.f, 60.f), FVector(0.4f, 0.4f, 1.2f), Rust, true);
	// gantry tower
	AddPart(this, RootComponent, Hub->Cube, FVector(-520.f, 0, 900.f), FVector(1.2f, 1.2f, 18.f), Steel, true);
	AddPart(this, RootComponent, Hub->Cube, FVector(-330.f, 0, 1500.f), FVector(2.6f, 0.5f, 0.4f), Steel, true);
	// the rocket
	RocketRoot = NewObject<USceneComponent>(this); RocketRoot->SetupAttachment(RootComponent); RocketRoot->RegisterComponent();
	RocketParts.Add(AddPart(this, RocketRoot, Hub->Cylinder, FVector(0, 0, 800.f), FVector(2.4f, 2.4f, 13.f), Hull, true));
	RocketParts.Add(AddPart(this, RocketRoot, Hub->Cone, FVector(0, 0, 1600.f), FVector(2.4f, 2.4f, 3.f), Rust, false));
	for (int32 f = 0; f < 3; ++f)
	{
		const float A = f * 120.f;
		RocketParts.Add(AddPart(this, RocketRoot, Hub->Cube, FRotator(0, A, 0).RotateVector(FVector(150.f, 0, 260.f)), FVector(1.4f, 0.12f, 2.6f), Rust, false));
		RocketParts.Last()->SetRelativeRotation(FRotator(0, A, 0));
	}
	Flame = AddPart(this, RocketRoot, Hub->Cone, FVector(0, 0, 80.f), FVector(1.6f, 1.6f, 2.6f), AXeniaFX::Glow(this, FLinearColor(1.f, 0.55f, 0.2f), 18.f), false);
	Flame->SetRelativeRotation(FRotator(180.f, 0, 0));
	Flame->SetVisibility(false); Flame->SetCastShadow(false);
	Engine = NewObject<UPointLightComponent>(this); Engine->SetupAttachment(RocketRoot); Engine->SetRelativeLocation(FVector(0, 0, 60.f));
	Engine->SetLightColor(FLinearColor(1.f, 0.5f, 0.18f)); Engine->SetIntensity(0.f); Engine->SetAttenuationRadius(6000.f); Engine->SetCastShadows(false); Engine->RegisterComponent();
	DeckLight = NewObject<UPointLightComponent>(this); DeckLight->SetupAttachment(RootComponent); DeckLight->SetRelativeLocation(FVector(0, 0, 400.f));
	DeckLight->SetLightColor(FLinearColor(1.f, 0.7f, 0.4f)); DeckLight->SetIntensity(1200.f); DeckLight->SetAttenuationRadius(1400.f); DeckLight->SetCastShadows(false); DeckLight->RegisterComponent();
	if (IsDedicated(this)) return;
	// the smoke column: 18 puffs that rise up to 90 m while the engines boot
	FRandomStream R(PadIndex * 77 + 5);
	for (int32 i = 0; i < 18; ++i)
	{
		UMaterialInstanceDynamic* M = SmokeMat(this, FLinearColor(0.36f, 0.35f, 0.34f) * R.FRandRange(0.8f, 1.1f), 0.f);
		UStaticMeshComponent* C = AddPart(this, RootComponent, Hub->Sphere, FVector(R.FRandRange(-300.f, 300.f), R.FRandRange(-300.f, 300.f), i * 500.f), FVector(4.f), M, false);
		C->SetCastShadow(false); C->SetVisibility(false);
		Puffs.Add(C); PuffMats.Add(M);
	}
}

void AXeniaRocketPad::SetBootFx(bool bOn)
{
	if (bFxOn == bOn) return;
	bFxOn = bOn;
	if (Flame) Flame->SetVisibility(bOn);
	for (UStaticMeshComponent* C : Puffs) if (C) C->SetVisibility(bOn);
	if (IsDedicated(this)) return;
	if (bOn && !Roar) Roar = XeniaSynth::StartLoop(this, XeniaSynth::EngineRoar, 1.6f, true);
	else if (!bOn && Roar) { Roar->Stop(); Roar->DestroyComponent(); Roar = nullptr; }
}

void AXeniaRocketPad::OnRep_Phase()
{
	if (Phase == EPadPhase::Liftoff) XeniaSynth::PlayAt(this, XeniaSynth::Liftoff, GetActorLocation() + FVector(0, 0, 300), 1.5f, 1.f, true);
}

bool AXeniaRocketPad::OnPad(const AXeniaCharacter* C) const
{
	return C && FVector::Dist2D(C->GetActorLocation(), GetActorLocation()) < HoldRadius && FMath::Abs(C->GetActorLocation().Z - GetActorLocation().Z) < 900.f;
}

FString AXeniaRocketPad::StatusText() const
{
	switch (Phase)
	{
	case EPadPhase::Booting: return FString::Printf(TEXT("%s: ENGINES BOOTING  %d s%s"), PadName(PadIndex), FMath::CeilToInt(BootLeft), bContested ? TEXT("  (CONTESTED: clear the pad)") : TEXT(""));
	case EPadPhase::Liftoff: return FString::Printf(TEXT("%s: LIFTOFF"), PadName(PadIndex));
	case EPadPhase::Abandoned: return FString::Printf(TEXT("%s: a loaded rocket sits here, unclaimed"), PadName(PadIndex));
	default: return FString::Printf(TEXT("%s: ready"), PadName(PadIndex));
	}
}

FString AXeniaRocketPad::Op(AXeniaCharacter* P, uint8 Which, bool& bOk)
{
	bOk = false;
	if (!HasAuthority() || !XeniaHaul::IsHumanAlive(P)) return FString();
	if (FVector::Dist(P->GetActorLocation(), GetActorLocation()) > UseRange + 600.f) return TEXT("Walk up to the rocket pad");
	const int32 Seed = (int32)(GetWorld()->GetTimeSeconds() * 1000.f) ^ (PadIndex * 7919);
	if (Which == 2)
	{
		if (Phase != EPadPhase::Abandoned) return TEXT("There's no unclaimed rocket here");
		Launcher = P; LaunchedBy = P->DisplayName(); Phase = EPadPhase::Booting; BootTotal = BootLeft = FMath::Min(60.f, XeniaHaul::BootSeconds(Cargo, Seed)); ContestT = 0.f; StillT.Reset();
		UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract claim pad=%s by=%s cargo=%s boot=%.0f"), PadName(PadIndex), *LaunchedBy, *Cargo.Text(), BootLeft);
		bOk = true; return TEXT("You claimed the rocket. Engines booting: hold the pad until liftoff.");
	}
	if (Phase != EPadPhase::Idle) return TEXT("This rocket is already booting");
	FXeniaHaul H;
	if (Which == 0)
	{
		H = XeniaHaul::Peek(P);
		if (H.IsEmpty()) return TEXT("Nothing to send home: carry ore or put items in your backpack first. (Or fake a launch as bait.)");
		H = XeniaHaul::TakeFrom(P);
		bFake = false;
	}
	else bFake = true;
	Cargo = H;
	Launcher = P; LaunchedBy = P->DisplayName();
	Phase = EPadPhase::Booting;
	BootTotal = BootLeft = XeniaHaul::BootSeconds(bFake ? XeniaHaul::Peek(P) : Cargo, Seed);
	ContestT = 0.f; StillT.Reset(); LastBeep = -1;
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract boot pad=%s by=%s fake=%d cargo=%s boot=%.0f"), PadName(PadIndex), *LaunchedBy, bFake ? 1 : 0, *Cargo.Text(), BootLeft);
	bOk = true;
	return bFake ? FString::Printf(TEXT("Decoy launch: the engines roar for %d s with an empty hold. Set your traps."), FMath::CeilToInt(BootLeft))
		: FString::Printf(TEXT("Haul loaded (%s). Engines booting for %d s: hold the pad until liftoff."), *Cargo.Text(), FMath::CeilToInt(BootLeft));
}

void AXeniaRocketPad::Resolve()
{
	AXeniaCharacter* L = Launcher.Get();
	const bool bLauncherOn = XeniaHaul::IsHumanAlive(L) && OnPad(L);
	TArray<AXeniaCharacter*> Rivals;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (*It != L && XeniaHaul::IsHumanAlive(*It) && OnPad(*It)) Rivals.Add(*It);
	if (bLauncherOn && Rivals.Num() && ContestT < 90.f) { bContested = true; return; }   // hold at the last seconds until the pad is clear
	bContested = false;
	AXeniaCharacter* Win = nullptr;
	if (bLauncherOn) Win = L;
	else if (Rivals.Num())
	{
		Rivals.Sort([this](const AXeniaCharacter& A, const AXeniaCharacter& B) { return FVector::DistSquared(A.GetActorLocation(), GetActorLocation()) < FVector::DistSquared(B.GetActorLocation(), GetActorLocation()); });
		Win = Rivals[0];
	}
	if (!Win)
	{
		Phase = EPadPhase::Abandoned; BootLeft = 0.f;
		UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract abandoned pad=%s cargo=%s"), PadName(PadIndex), *Cargo.Text());
		if (L) L->ClientBaseMsg(TEXT("Nobody held the pad: the rocket didn't launch. Its hold is up for grabs."), false);
		return;
	}
	Phase = EPadPhase::Liftoff; LiftT = 0.f; ++Launches;
	LastWinner = Win->DisplayName(); LastValue = Cargo.Value();
	const FString What = Cargo.Text();
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract liftoff pad=%s to=%s launcher=%s fake=%d value=%d cargo=%s"), PadName(PadIndex), *LastWinner, *LaunchedBy, bFake ? 1 : 0, LastValue, *What);
	if (Win == L)
		XeniaHaul::Deliver(Win, Cargo, bFake ? TEXT("Decoy launch complete. Nothing was aboard.") : FString::Printf(TEXT("Liftoff! Your haul is home: %s"), *What));
	else
	{
		XeniaHaul::Deliver(Win, Cargo, Cargo.IsEmpty() ? FString::Printf(TEXT("You took %s's rocket... it was a decoy. Empty hold."), *LaunchedBy) : FString::Printf(TEXT("You took %s's rocket! Their haul is yours: %s"), *LaunchedBy, *What));
		if (L) L->ClientBaseMsg(FString::Printf(TEXT("%s took your rocket at liftoff%s"), *LastWinner, bFake ? TEXT(" (it was your decoy)") : TEXT("")), false);
	}
	Cargo = FXeniaHaul(); bFake = false;
}

void AXeniaRocketPad::MulticastCamperNoise_Implementation(FVector_NetQuantize At) { XeniaSynth::PlayAt(this, XeniaSynth::Rattle, At, 1.4f, FMath::FRandRange(0.9f, 1.1f), false); }
void AXeniaRocketPad::MulticastBeep_Implementation(int32 Secs) { XeniaSynth::PlayAt(this, XeniaSynth::BootBeep, GetActorLocation() + FVector(0, 0, 200), 1.2f, Secs <= 3 ? 1.3f : 1.f, true); }

void AXeniaRocketPad::Tick(float Dt)
{
	Super::Tick(Dt);
	FxT += Dt;
	const bool bBoot = Phase == EPadPhase::Booting;
	const bool bLift = Phase == EPadPhase::Liftoff;
	SetBootFx(bBoot || (bLift && LiftT < 14.f));
	if (Engine) Engine->SetIntensity(bBoot ? 60000.f * (0.8f + 0.2f * FMath::Sin(FxT * 23.f)) * FMath::Clamp(1.2f - BootLeft / FMath::Max(BootTotal, 1.f), 0.3f, 1.f) : (bLift && LiftT < 8.f ? 200000.f : 0.f));
	if (Flame && (bBoot || bLift)) Flame->SetRelativeScale3D(FVector(1.6f, 1.6f, (bLift ? 6.f : 2.6f) * (0.85f + 0.15f * FMath::Sin(FxT * 31.f))));
	if (bFxOn)
	{
		for (int32 i = 0; i < Puffs.Num(); ++i)
		{
			if (!Puffs[i]) continue;
			const float Speed = bLift ? 520.f : 340.f;
			const float H = FMath::Fmod(i * 500.f + FxT * Speed, 9000.f);
			const float S = 4.f + H / 9000.f * 14.f;
			const FVector Drift(FMath::Sin(i * 1.7f) * 300.f + H * 0.12f, FMath::Cos(i * 2.3f) * 300.f, H + 200.f);
			Puffs[i]->SetRelativeLocation(Drift);
			Puffs[i]->SetRelativeScale3D(FVector(S));
			if (PuffMats[i]) PuffMats[i]->SetScalarParameterValue(TEXT("Opacity"), 0.7f * FMath::Clamp(1.2f - H / 9000.f, 0.f, 1.f) * FMath::Clamp(H / 600.f, 0.f, 1.f));
		}
	}
	if (RocketRoot)
	{
		if (bLift)
		{
			LocalLift += Dt; if (FMath::Abs(LocalLift - LiftT) > 1.f) LocalLift = LiftT;
			const float t = LocalLift; RocketRoot->SetRelativeLocation(FVector(0, 0, 0.5f * 600.f * t * t)); RocketRoot->SetVisibility(t < 12.f, true);
		}
		else { LocalLift = 0.f; RocketRoot->SetRelativeLocation(FVector::ZeroVector); RocketRoot->SetVisibility(true, true); }
	}
	if (!HasAuthority()) return;
	if (bLift)
	{
		LiftT += Dt;
		if (LiftT > 30.f) { Phase = EPadPhase::Idle; LiftT = 0.f; LaunchedBy.Reset(); Launcher = nullptr; }
		return;
	}
	if (!bBoot) return;
	BootLeft = FMath::Max(0.f, BootLeft - Dt);
	const int32 Secs = FMath::CeilToInt(BootLeft);
	if (Secs <= 10 && Secs != LastBeep) { LastBeep = Secs; MulticastBeep(Secs); }
	// campers give themselves away: anyone but the launcher standing still near a booting rocket starts to rattle and breathe
	NoiseScanT -= Dt;
	if (NoiseScanT <= 0.f)
	{
		NoiseScanT = 1.f;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		{
			AXeniaCharacter* C = *It;
			if (C == Launcher.Get() || !XeniaHaul::IsHumanAlive(C) || FVector::Dist(C->GetActorLocation(), GetActorLocation()) > 4500.f) { StillT.Remove(C); continue; }
			float& S = StillT.FindOrAdd(C);
			S = C->GetVelocity().Size2D() < 60.f ? S + 1.f : 0.f;
			if (S >= 12.f && FMath::RoundToInt(S) % 5 == 2) { MulticastCamperNoise(C->GetActorLocation()); UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract camper noise at pad=%s who=%s still=%.0f"), PadName(PadIndex), *C->DisplayName(), S); }
		}
	}
	if (BootLeft > 0.f) return;
	if (bContested) ContestT += Dt;
	Resolve();
}

// ------------------------------------------------------------------ portal
AXeniaPortal::AXeniaPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaPortal, Charge);
}

void AXeniaPortal::BeginPlay()
{
	Super::BeginPlay();
	Tags.AddUnique(TEXT("XeniaPortal"));
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	Ring = AddPart(this, RootComponent, Hub->Cylinder, FVector(0, 0, 160.f), FVector(2.6f, 2.6f, 0.15f), Solid(this, FLinearColor(0.12f, 0.1f, 0.14f)), false);
	Ring->SetRelativeRotation(FRotator(90.f, 0, 0));
	Core = AddPart(this, RootComponent, Hub->Sphere, FVector(0, 0, 160.f), FVector(1.6f, 0.2f, 2.2f), AXeniaFX::Glow(this, FLinearColor(0.55f, 0.3f, 1.f), 5.f), false);
	Core->SetCastShadow(false);
	Glow = NewObject<UPointLightComponent>(this); Glow->SetupAttachment(RootComponent); Glow->SetRelativeLocation(FVector(0, 0, 160.f));
	Glow->SetLightColor(FLinearColor(0.55f, 0.3f, 1.f)); Glow->SetIntensity(900.f); Glow->SetAttenuationRadius(700.f); Glow->SetCastShadows(false); Glow->RegisterComponent();
	if (!IsDedicated(this)) Hum = XeniaSynth::StartLoop(this, XeniaSynth::PortalHum, 0.35f, false);
}

FString AXeniaPortal::Start(AXeniaCharacter* P, bool& bOk)
{
	bOk = false;
	if (!HasAuthority() || !XeniaHaul::IsHumanAlive(P)) return FString();
	if (FVector::Dist(P->GetActorLocation(), GetActorLocation()) > UseRange + 150.f) return TEXT("Step into the portal ring");
	if (User.IsValid() && User.Get() != P) return TEXT("Someone else is opening the portal");
	User = P; UserHealth = P->Health; Charge = 0.01f;
	MulticastOpen(GetActorLocation());
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract portal start by=%s"), *P->DisplayName());
	bOk = true;
	return FString::Printf(TEXT("The portal is opening (%d s). Stay inside and don't get hit."), FMath::RoundToInt(OpenTime));
}

void AXeniaPortal::MulticastOpen_Implementation(FVector_NetQuantize At) { XeniaSynth::PlayAt(this, XeniaSynth::PortalOpen, At, 1.4f, 1.f, true); }

FVector AXeniaPortal::HomeFor(const AXeniaCharacter* P)
{
	UWorld* W = P ? P->GetWorld() : nullptr;
	if (!W) return FVector::ZeroVector;
	if (const AXeniaBedroll* B = AXeniaBedroll::Find(W, AXeniaBedroll::KeyOf(P))) return B->GetActorLocation() + FVector(0.f, 0.f, 120.f);
	FVector At = FVector::ZeroVector;
	if (const AXeniaWorkshop* S = AXeniaWorkshop::Find(W, 1)) At = S->GetActorTransform().TransformPosition(FVector(900.f, 0.f, 0.f));   // out front of the open side
	else if (const AXeniaSite* T = AXeniaSite::Find(W, 1)) At = T->GetActorLocation();
	if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(W)) At.Z = Pl->GroundZ(At.X, At.Y);
	return At + FVector(0.f, 0.f, 120.f);
}


void AXeniaPortal::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Core) { Core->AddLocalRotation(FRotator(0, 0, Dt * (40.f + 400.f * Charge))); }
	if (Glow) Glow->SetIntensity(900.f + 40000.f * Charge);
	if (!HasAuthority()) return;
	AXeniaCharacter* P = User.Get();
	if (!P) { Charge = 0.f; return; }
	if (!XeniaHaul::IsHumanAlive(P) || FVector::Dist(P->GetActorLocation(), GetActorLocation()) > UseRange + 150.f || P->Health < UserHealth - 0.5f)
	{
		P->ClientBaseMsg(TEXT("The portal closed: you left the ring or got hit"), false);
		User = nullptr; Charge = 0.f; return;
	}
	Charge = FMath::Min(1.f, Charge + Dt / OpenTime);
	if (Charge < 1.f) return;
	const FXeniaHaul H = XeniaHaul::TakeFrom(P);
	++Uses;
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaExtract portal home by=%s value=%d cargo=%s"), *P->DisplayName(), H.Value(), *H.Text());
	XeniaHaul::Deliver(P, H, FString::Printf(TEXT("Through the portal: you and your haul are home (%s)"), *H.Text()));
	const FVector Home = HomeFor(P);
	P->TeleportForRespawn(Home, 0.f);
	User = nullptr; Charge = 0.f;
}

// ------------------------------------------------------------------ the character's side (RPCs live here to keep the loot run together)
void AXeniaCharacter::ServerPadOp_Implementation(AXeniaRocketPad* Pad, uint8 Which)
{
	if (!RpcGate(TEXT("ServerPadOp")) || !Pad) return;
	bool bOk = false;
	const FString M = Pad->Op(this, Which, bOk);
	if (!M.IsEmpty()) ClientBaseMsg(M, bOk);
}

void AXeniaCharacter::ServerPortal_Implementation(AXeniaPortal* Portal)
{
	if (!RpcGate(TEXT("ServerPortal")) || !Portal) return;
	bool bOk = false;
	const FString M = Portal->Start(this, bOk);
	if (!M.IsEmpty()) ClientBaseMsg(M, bOk);
}

// ------------------------------------------------------------------ v0.12 Sleeping Bag (respawn point)
AXeniaBedroll::AXeniaBedroll()
{
	bReplicates = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Pillow = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pillow"));
	Pillow->SetupAttachment(Body);
	Pillow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AXeniaBedroll::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		Body->SetStaticMesh(Hub->Cube);
		Body->SetWorldScale3D(FVector(1.9f, 0.8f, 0.14f));
		Body->SetMaterial(0, Solid(this, FLinearColor(0.16f, 0.2f, 0.14f)));
		Pillow->SetStaticMesh(Hub->Cube);
		Pillow->SetRelativeLocation(FVector(38.f, 0.f, 60.f));
		Pillow->SetRelativeScale3D(FVector(0.22f, 0.8f, 1.2f));
		Pillow->SetMaterial(0, Solid(this, FLinearColor(0.32f, 0.3f, 0.24f)));
	}
}

void AXeniaBedroll::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaBedroll, OwnerName);
}

FString AXeniaBedroll::KeyOf(const AXeniaCharacter* C) { return !C ? FString() : (C->AccountId.IsEmpty() ? C->DisplayName() : C->AccountId); }

AXeniaBedroll* AXeniaBedroll::Find(const UWorld* W, const FString& Id)
{
	if (!W || Id.IsEmpty()) return nullptr;
	for (TActorIterator<AXeniaBedroll> It(const_cast<UWorld*>(W)); It; ++It) if (It->OwnerId == Id && !It->IsActorBeingDestroyed()) return *It;
	return nullptr;
}

static void SyncBedroll(AXeniaCharacter* C, const AXeniaBedroll* B)
{
	if (!C) return;
	C->bHasBedroll = B != nullptr;
	C->BedrollAt = B ? B->GetActorLocation() : FVector::ZeroVector;
	if (!B && C->SpawnPick == 2) C->SpawnPick = 0;
}

AXeniaBedroll* AXeniaBedroll::Place(AXeniaCharacter* By, const FVector& At, float Yaw, FString& Why)
{
	UWorld* W = By ? By->GetWorld() : nullptr;
	if (!W) return nullptr;
	if (Xenia::InSafeZone(At)) { Why = TEXT("The landing site is already a respawn point"); return nullptr; }
	for (TActorIterator<AXeniaRocketPad> It(W); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), At) < MinPadDist) { Why = TEXT("Too close to a rocket pad"); return nullptr; }
	if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(W)) if (Pl->WaterDepthAt(At + FVector(0, 0, 5.f)) > 30.f) { Why = TEXT("Not under water"); return nullptr; }
	const FString Id = KeyOf(By);
	if (AXeniaBedroll* Old = Find(W, Id)) Old->Destroy();
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaBedroll* B = W->SpawnActor<AXeniaBedroll>(AXeniaBedroll::StaticClass(), At + FVector(0, 0, 8.f), FRotator(0, Yaw, 0), SP);
	if (!B) { Why = TEXT("No room there"); return nullptr; }
	B->OwnerId = Id; B->OwnerName = By->DisplayName();
	if (UXeniaSave* S = UXeniaSave::Get()) { S->Bedrolls.Add(Id, B->GetActorLocation()); UXeniaSave::MarkDirty(); }
	SyncBedroll(By, B);
	By->SpawnPick = 2;
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaBedroll placed by=%s at=%s"), *By->DisplayName(), *B->GetActorLocation().ToCompactString());
	return B;
}

void AXeniaBedroll::SpawnSaved(UWorld* W)
{
	UXeniaSave* S = UXeniaSave::Get();
	if (!W || !S) return;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const TPair<FString, FVector>& E : S->Bedrolls)
		if (AXeniaBedroll* B = W->SpawnActor<AXeniaBedroll>(AXeniaBedroll::StaticClass(), E.Value, FRotator::ZeroRotator, SP)) { B->OwnerId = E.Key; B->OwnerName = TEXT("someone"); }
	if (S->Bedrolls.Num()) UE_LOG(LogXeniaExtract, Log, TEXT("XeniaBedroll restored=%d"), S->Bedrolls.Num());
}

float AXeniaBedroll::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || Amount <= 0.f || IsActorBeingDestroyed()) return 0.f;
	if (Xenia::InSafeZone(GetActorLocation())) return 0.f;
	HP -= Amount;
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 30), FLinearColor(0.35f, 0.33f, 0.25f), 40.f, 0.3f, 6);
	if (HP > 0.f) return Amount;
	UE_LOG(LogXeniaExtract, Log, TEXT("XeniaBedroll destroyed owner=%s by=%s"), *OwnerName, *GetNameSafe(Causer));
	if (UXeniaSave* S = UXeniaSave::Get()) { S->Bedrolls.Remove(OwnerId); UXeniaSave::MarkDirty(); }
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (AXeniaBedroll::KeyOf(*It) == OwnerId) { SyncBedroll(*It, nullptr); It->ClientBaseMsg(TEXT("Your Sleeping Bag was destroyed"), false); }
	Destroy();
	return Amount;
}

// called by the character when it joins or respawns
void XeniaBedrollSync(AXeniaCharacter* C) { if (C && C->HasAuthority()) SyncBedroll(C, AXeniaBedroll::Find(C->GetWorld(), AXeniaBedroll::KeyOf(C))); }
