#include "XeniaLoot.h"
#include "XeniaBase.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaLoot, Log, All);

AXeniaLootDrop::AXeniaLootDrop()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(RootComponent);
	GunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GunMesh"));
	GunMesh->SetupAttachment(Pivot);
	GunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunMesh->SetCanEverAffectNavigation(false);
	Pillar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pillar"));
	Pillar->SetupAttachment(RootComponent);
	Pillar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pillar->SetCanEverAffectNavigation(false);
	Pillar->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(0, 0, 80));
	Light->SetAttenuationRadius(500.f);
	Light->SetCastShadows(false);
	InitialLifeSpan = 150.f;
	NetCullDistanceSquared = 15000.f * 15000.f;
}

void AXeniaLootDrop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaLootDrop, Gun);
	DOREPLIFETIME(AXeniaLootDrop, For);
}

void AXeniaLootDrop::BeginPlay() { Super::BeginPlay(); Build(); }
void AXeniaLootDrop::OnRep_Gun() { bBuilt = false; Build(); }

void AXeniaLootDrop::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || bBuilt) return;
	bBuilt = true;
	const FLinearColor C = Xenia::RarityColor(Gun.Rarity);
	if (Hub->GunMesh) GunMesh->SetStaticMesh(Hub->GunMesh);
	const FVector Scales[] = { FVector(1.6f), FVector(2.1f, 1.25f, 2.f), FVector(1.45f, 2.1f, 1.5f) };
	GunMesh->SetRelativeScale3D(Scales[FMath::Clamp<int32>(Gun.Type, 0, 2)]);
	GunMesh->SetRelativeLocation(FVector(0, 0, 70));
	if (Hub->Cylinder)
	{
		Pillar->SetStaticMesh(Hub->Cylinder);
		const float Tall = 3.f + Gun.Rarity * 2.f;   // rarer = taller beam, visible from farther
		Pillar->SetRelativeScale3D(FVector(0.12f + 0.03f * Gun.Rarity, 0.12f + 0.03f * Gun.Rarity, Tall));
		Pillar->SetRelativeLocation(FVector(0, 0, Tall * 50.f));
		Pillar->SetMaterial(0, AXeniaFX::Glow(this, C, 1.1f + Gun.Rarity * 0.35f));
	}
	Light->SetLightColor(C);
	Light->SetIntensity(4000.f + 3000.f * Gun.Rarity);
}

void AXeniaLootDrop::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; PickT -= Dt;
	Pivot->SetRelativeRotation(FRotator(0, T * 70.f, 0));
	Pivot->SetRelativeLocation(FVector(0, 0, FMath::Sin(T * 2.2f) * 10.f));
	// a listen-server host still has the second player's instanced drop in its world: hide it locally
	const bool bMine = !For || For->IsLocallyControlled();
	if (bMine != !IsHidden()) SetActorHiddenInGame(!bMine);
	if (!HasAuthority() || PickT > 0.f) return;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		AXeniaCharacter* P = *It;
		if (P->bDead || P->bIsBot || !P->IsPlayerControlled()) continue;
		if (For && For != P) continue;
		if (FVector::DistSquared2D(P->GetActorLocation(), GetActorLocation()) > 170.f * 170.f || FMath::Abs(P->GetActorLocation().Z - GetActorLocation().Z) > 260.f) continue;
		const bool bCarry = AXeniaBase::Get(GetWorld()) != nullptr;
		if (bCarry) P->CarryGuns.Add(Gun);
		P->NoteKnownGun(Gun);
		P->ClientGetLoot(Gun, bCarry);
		UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot pickup %s %s %s %s by %s"), Xenia::RarityName(Gun.Rarity), *Xenia::GunName(Gun), Xenia::GunPerkName(Gun.Perk), *GetName(), *P->DisplayName());
		Destroy();
		return;
	}
}

int32 AXeniaLootDrop::LiveCount(UWorld* W)
{
	int32 N = 0;
	for (TActorIterator<AXeniaLootDrop> It(W); It; ++It) ++N;
	return N;
}

void AXeniaLootDrop::DropFor(UWorld* W, const FVector& Loc, int32 MinRarity, int32 Luck, float Chance, const TCHAR* Why)
{
	if (!W) return;
	static FRandomStream R(FPlatformTime::Cycles());
	TArray<AXeniaCharacter*> Humans;
	for (TActorIterator<AXeniaCharacter> It(W); It; ++It) if (!It->bIsBot && It->IsPlayerControlled()) Humans.Add(*It);
	const bool bCoop = Humans.Num() > 1;
	int32 i = 0;
	for (AXeniaCharacter* H : Humans)
	{
		if (R.FRand() > Chance) continue;
		const FXeniaGun G = Xenia::RollGun(R, MinRarity, Luck + (bCoop ? 1 : 0));
		const FVector Off = bCoop ? FVector(0, (i++ == 0 ? -90.f : 90.f), 0) : FVector::ZeroVector;
		// settle on the ground (the corpse may have died mid-lunge or on a slope)
		FVector At = Loc + Off;
		{
			FHitResult GH; FCollisionQueryParams GQ(TEXT("LootGround"), false);
			for (AXeniaCharacter* HH : Humans) GQ.AddIgnoredActor(HH);
			if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 300), At - FVector(0, 0, 3000), ECC_WorldStatic, GQ)) At = GH.ImpactPoint + FVector(0, 0, 30);
		}
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaLootDrop* D = W->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(At));
		if (!D) continue;
		D->Gun = G;
		if (bCoop)
		{
			// instanced: each player sees and gets only their own roll
			D->For = H;
			D->SetOwner(H->GetController());
			D->bOnlyRelevantToOwner = true;
		}
		D->FinishSpawning(FTransform(At));
		UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot drop why=%s rarity=%s gun=%s perk=%s for=%s"), Why, Xenia::RarityName(G.Rarity), *Xenia::GunName(G), Xenia::GunPerkName(G.Perk), *H->DisplayName());
	}
}
