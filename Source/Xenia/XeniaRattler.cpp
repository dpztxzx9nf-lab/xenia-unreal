#include "XeniaRattler.h"
#include "XeniaBase.h"
#include "XeniaCave.h"
#include "XeniaPhysics.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
#include "XeniaRattlerAI.h"
#include "XeniaCamp.h"
#include "XeniaSites.h"
#include "XeniaLoot.h"
#include "XeniaVoxels.h"
#include "XeniaGameState.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "NavigationInvokerComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

static const FLinearColor RattlerBody(0.42f, 0.09f, 0.04f);
static const FLinearColor RattlerGlow(0.55f, 1.0f, 0.12f);
static const FLinearColor SpitterBody(0.16f, 0.04f, 0.22f);
static const FLinearColor SpitterGlow(1.0f, 0.2f, 0.85f);
static const FLinearColor AlphaBody(0.07f, 0.02f, 0.02f);
static const FLinearColor AlphaGlow(1.0f, 0.28f, 0.05f);

AXeniaRattler::AXeniaRattler()
{
	// navmesh is generated only around invokers (cheap: a few tiles instead of the whole map)
	NavInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavInvoker"));
	NavInvoker->SetGenerationRadii(3000.f, 4500.f);
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	GetCapsuleComponent()->InitCapsuleSize(48.f, 40.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	AIControllerClass = AXeniaRattlerAI::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	M->RotationRate = FRotator(0, 540, 0);
	M->MaxWalkSpeed = 470.f;
	M->MaxAcceleration = 2500.f;
	M->GravityScale = 1.6f;
	M->bUseRVOAvoidance = true;
	M->AvoidanceConsiderationRadius = 300.f;
	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
	Visual->SetRelativeLocation(FVector(0, 0, -12));
	GetMesh()->SetVisibility(false);
	Tags.Add(TEXT("Xenia"));
	BodyCol = RattlerBody; GlowCol = RattlerGlow;
}

UStaticMeshComponent* AXeniaRattler::Part(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Loc, const FVector& Sc, const FRotator& Rot, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
	C->SetCanEverAffectNavigation(false);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(InMesh);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(Sc);
	C->SetMaterial(0, Mat);
	C->SetCollisionProfileName(TEXT("NoCollision"));
	C->SetCastShadow(true);
	C->RegisterComponent();
	return C;
}

void AXeniaRattler::BeginPlay()
{
	Super::BeginPlay();
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	UStaticMesh* Shell = Hub->Carapace ? Hub->Carapace.Get() : Hub->Sphere.Get();
	UStaticMesh* HeadM = Hub->RattlerHead ? Hub->RattlerHead.Get() : Hub->Sphere.Get();
	UStaticMesh* Leg = Hub->LegSeg ? Hub->LegSeg.Get() : Hub->Cylinder.Get();
	UStaticMesh* Spike = Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get();
	const float LegLen = Hub->LegSeg ? 100.f : 100.f;
	BodyMat = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
	BodyMat->SetVectorParameterValue(TEXT("Color"), RattlerBody);
	GlowMat = AXeniaFX::Glow(this, RattlerGlow, 1.2f);
	UMaterialInstanceDynamic* Dark = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
	Dark->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.03f, 0.04f));
	UMaterialInstanceDynamic* Belly = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
	Belly->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.5f, 0.25f));

	// body: armored carapace over a pale belly, crystal spines down the back
	Part(TEXT("Belly"), Visual, Hub->Sphere, FVector(0, 0, 8), FVector(1.0f, 0.7f, 0.35f), FRotator::ZeroRotator, Belly);
	Part(TEXT("Shell"), Visual, Shell, FVector(0, 0, 14), FVector(0.6f, 0.55f, 0.62f), FRotator::ZeroRotator, BodyMat);
	for (int32 i = 0; i < 3; ++i)
		Part(*FString::Printf(TEXT("Spine%d"), i), Visual, Spike, FVector(22 - i * 24, 0, 38 - i * 2), FVector(0.32f, 0.32f, 0.42f - i * 0.06f), FRotator(-35, 0, 0), GlowMat);
	Part(TEXT("Head"), Visual, HeadM, FVector(62, 0, 16), FVector(0.34f), FRotator::ZeroRotator, BodyMat);
	Part(TEXT("EyeL"), Visual, Hub->Sphere, FVector(82, 11, 24), FVector(0.08f), FRotator::ZeroRotator, GlowMat);
	Part(TEXT("EyeR"), Visual, Hub->Sphere, FVector(82, -11, 24), FVector(0.08f), FRotator::ZeroRotator, GlowMat);
	Part(TEXT("MandL"), Visual, Spike, FVector(80, 10, 6), FVector(0.5f, 0.5f, 0.22f), FRotator(-90, 18, 0), Dark);
	Part(TEXT("MandR"), Visual, Spike, FVector(80, -10, 6), FVector(0.5f, 0.5f, 0.22f), FRotator(-90, -18, 0), Dark);

	// six two-segment legs on hip pivots
	const FVector FemurDir = FVector(0.55f, 0, 0.8f).GetSafeNormal();
	const FVector TibiaDir = FVector(0.38f, 0, -0.92f).GetSafeNormal();
	const float L1 = 42.f, L2 = 62.f;
	for (int32 i = 0; i < 6; ++i)
	{
		const float Side = (i % 2 == 0) ? 1.f : -1.f;
		const float Row = (i / 2);
		const float Spread = (1.f - Row) * 35.f; // front legs forward, back legs back
		const float Yaw = Side * (90.f - Spread);
		USceneComponent* Hip = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Hip%d"), i));
		Hip->SetupAttachment(Visual);
		Hip->SetRelativeLocation(FVector(30.f - Row * 30.f, Side * 24.f, 12.f));
		Hip->SetRelativeRotation(FRotator(0, Yaw, 0));
		Hip->RegisterComponent();
		Part(*FString::Printf(TEXT("Femur%d"), i), Hip, Leg, FVector::ZeroVector, FVector(0.8f, 0.8f, L1 / LegLen), FRotationMatrix::MakeFromZ(FemurDir).Rotator(), Dark);
		USceneComponent* Knee = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Knee%d"), i));
		Knee->SetupAttachment(Hip);
		Knee->SetRelativeLocation(FemurDir * L1);
		Knee->RegisterComponent();
		Part(*FString::Printf(TEXT("Tibia%d"), i), Knee, Leg, FVector::ZeroVector, FVector(0.6f, 0.6f, L2 / LegLen), FRotationMatrix::MakeFromZ(TibiaDir).Rotator(), BodyMat);
		Hips.Add(Hip);
		HipYaw.Add(Yaw);
	}
	// segmented tail curling up into a glowing crystal rattle
	USceneComponent* Prev = Visual;
	FVector Off(-52, 0, 20);
	for (int32 i = 0; i < 4; ++i)
	{
		USceneComponent* Seg = NewObject<USceneComponent>(this, *FString::Printf(TEXT("TailPivot%d"), i));
		Seg->SetupAttachment(Prev);
		Seg->SetRelativeLocation(Off);
		Seg->SetRelativeRotation(FRotator(i == 0 ? 20.f : 22.f, 0, 0));
		Seg->RegisterComponent();
		if (i < 3)
			Part(*FString::Printf(TEXT("Tail%d"), i), Seg, Shell, FVector(-12, 0, 0), FVector(0.22f - i * 0.04f), FRotator::ZeroRotator, BodyMat);
		else
			Part(TEXT("Rattle"), Seg, Spike, FVector(-4, 0, 0), FVector(0.45f, 0.45f, 0.4f), FRotator(90, 0, 0), GlowMat);
		Tail.Add(Seg);
		Prev = Seg;
		Off = FVector(-22, 0, 0);
	}
	bBuilt = true;
	ApplyKind();
}

void AXeniaRattler::Setup(ERattlerKind InKind, float InScale, AXeniaCamp* InCamp, int32 InCampIndex, int32 InSiteKind, AXeniaSite* InSite)
{
	Kind = InKind; Scale = InScale; Camp = InCamp; CampIndex = InCampIndex;
	SiteKind = InSiteKind; Site = InSite;
	MaxHealth = (Kind == ERattlerKind::Alpha ? 2600.f : (Kind == ERattlerKind::Spitter ? 70.f : 90.f)) * Scale;
	Health = MaxHealth;
}

void AXeniaRattler::OnRep_Kind() { ApplyKind(); }
void AXeniaRattler::OnRep_SiteKind() { ApplyGuardLook(); }

void AXeniaRattler::ApplyKind()
{
	if (!bBuilt) return;
	const bool bAlpha = Kind == ERattlerKind::Alpha;
	BodyCol = bAlpha ? AlphaBody : (Kind == ERattlerKind::Spitter ? SpitterBody : RattlerBody);
	GlowCol = bAlpha ? AlphaGlow : (Kind == ERattlerKind::Spitter ? SpitterGlow : RattlerGlow);
	ApplyGuardLook();
	if (bKindApplied || Kind == ERattlerKind::Biter) return;
	bKindApplied = true;
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (Kind == ERattlerKind::Spitter)
	{
		Visual->SetRelativeScale3D(FVector(0.9f, 0.9f, 1.05f));
		M->MaxWalkSpeed = 430.f;
	}
	else if (bAlpha)
	{
		// the camp leader: twice the size, a crown of burning spines, a ground-slam
		GetCapsuleComponent()->SetCapsuleSize(90.f, 70.f);
		Visual->SetRelativeScale3D(FVector(1.95f));
		Visual->SetRelativeLocation(FVector(0, 0, -45));
		M->MaxWalkSpeed = 520.f;
		M->bUseRVOAvoidance = false;
		AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
		if (Hub)
		{
			UStaticMesh* Spike = Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get();
			// v0.23: a lit bone-and-amber crown (the old unlit glowing fan read as flat yellow triangles up close)
			UMaterialInstanceDynamic* CrownMat = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
			CrownMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.32f, 0.12f));
			for (int32 i = 0; i < 5; ++i)
				Part(*FString::Printf(TEXT("Crown%d"), i), Visual, Spike, FVector(40 - i * 6, (i - 2) * 11.f, 40), FVector(0.22f, 0.22f, 0.5f), FRotator(-15, 0, (i - 2) * 16.f), CrownMat);
			if (Hub->Cylinder)
			{
				SlamRing = Part(TEXT("SlamRing"), RootComponent, Hub->Cylinder, FVector(0, 0, -68), FVector(10.4f, 10.4f, 0.02f), FRotator::ZeroRotator, nullptr);
				SlamMat = AXeniaFX::Glow(this, FLinearColor(1.f, 0.15f, 0.03f), 2.f);
				SlamRing->SetMaterial(0, SlamMat);
				SlamRing->SetCastShadow(false);
				SlamRing->SetVisibility(false);
			}
		}
	}
}


void AXeniaRattler::ApplyGuardLook()
{
	if (!bBuilt || SiteKind < 0) return;
	// posted guards read as iron-dark with an amber rattle, and a banner on the back you can see from far off
	BodyCol = FLinearColor(0.10f, 0.11f, 0.14f);
	GlowCol = FLinearColor(1.f, 0.42f, 0.08f);
	if (BodyMat) BodyMat->SetVectorParameterValue(TEXT("Color"), BodyCol);
	if (bGuardMark) return;
	bGuardMark = true;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	UStaticMesh* Pole = Hub->Cylinder ? Hub->Cylinder.Get() : Hub->Sphere.Get();
	UStaticMesh* Flag = Hub->Cube ? Hub->Cube.Get() : (Hub->Sphere ? Hub->Sphere.Get() : Pole);
	UMaterialInstanceDynamic* FlagMat = AXeniaFX::Glow(this, FLinearColor(1.f, 0.35f, 0.06f), 1.6f);
	Part(TEXT("GuardPole"), Visual, Pole, FVector(-18.f, 0, 70.f), FVector(0.12f, 0.12f, 1.15f), FRotator::ZeroRotator, BodyMat);
	Part(TEXT("GuardFlag"), Visual, Flag, FVector(-18.f, 22.f, 112.f), FVector(0.08f, 0.72f, 0.48f), FRotator::ZeroRotator, FlagMat);
}

void AXeniaRattler::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaRattler, bChasing);
	DOREPLIFETIME(AXeniaRattler, Kind);
	DOREPLIFETIME(AXeniaRattler, bFleeing);
	DOREPLIFETIME(AXeniaRattler, HealthPct);
	DOREPLIFETIME(AXeniaRattler, CampIndex);
	DOREPLIFETIME(AXeniaRattler, SiteKind);
	DOREPLIFETIME(AXeniaRattler, bRaid);
}

float AXeniaRattler::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || Health <= 0.f) return 0.f;
	AXeniaCharacter* Shooter = Cast<AXeniaCharacter>(Causer);
	bool bCrit = false;
	if (Ev.IsOfType(FPointDamageEvent::ClassID))
	{
		// weak spot: the head end of the body
		const FPointDamageEvent& PD = static_cast<const FPointDamageEvent&>(Ev);
		const FVector Local = GetActorTransform().InverseTransformPosition(PD.HitInfo.ImpactPoint);
		const bool bAlpha = Kind == ERattlerKind::Alpha;
		bCrit = Local.X > (bAlpha ? 70.f : 28.f) && (!bAlpha || Local.Z > -10.f) && Amount > 5.f;   // Alpha: only the raised head
		const float Mult = Shooter ? Shooter->Weapon().CritMult : 2.f;
		if (bCrit) Amount *= bAlpha ? 1.f + (Mult - 1.f) * 0.6f : Mult;
	}
	if (bFleeing) Amount *= 1.5f;   // a broken pack is easy prey
	if (Kind == ERattlerKind::Alpha && Shooter && Shooter->GunPerk() == Xenia::GP_Hunter) Amount *= 1.f + 0.35f * Shooter->GunPerkF();
	Amount = FMath::Min(Amount, Health);
	Health -= Amount;
	HealthPct = (uint8)FMath::Clamp(FMath::CeilToInt(100.f * Health / FMath::Max(MaxHealth, 1.f)), 0, 100);
	if (Shooter && Amount > 3.f && Shooter->IsPlayerControlled())
	{
		const FVector HitAt = Ev.IsOfType(FPointDamageEvent::ClassID) ? FVector(static_cast<const FPointDamageEvent&>(Ev).HitInfo.ImpactPoint) : GetActorLocation();
		Shooter->ClientHitConfirmed(bCrit, Health <= 0.f, HitAt, this, Amount, 0);
	}
	if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(GetController())) AI->OnHurt(Shooter);
	if (Camp.IsValid()) Camp->OnMemberHurt(this, Shooter);
	if (Site.IsValid()) Site->AlertGuards(Shooter);
	if (Health <= 0.f)
	{
		if (Shooter) { Shooter->AddKill(); Shooter->LootRounds(Kind == ERattlerKind::Alpha ? 30 : 10, Kind == ERattlerKind::Alpha ? TEXT("Alpha") : TEXT("Rattler")); }
		if (Shooter && Shooter->bItems && CampIndex < 0 && !bRaid && SiteKind < 0) AXeniaLootDrop::DropItemFor(GetWorld(), GetActorLocation(), 0.12f, TEXT("rattler"));   // v0.8: roamers sometimes carry a heal
		if (Shooter && Shooter->bItems && SiteKind >= 0) AXeniaLootDrop::DropItemFor(GetWorld(), GetActorLocation(), 0.55f, TEXT("guard"));   // v0.19: posted guards often drop a heal or ammo
		MulticastDie();
		if (Camp.IsValid()) Camp->OnMemberDied(this, Shooter);
		else if (SiteKind < 0) AXeniaLootDrop::DropFor(GetWorld(), GetActorLocation(), 0, 0, 0.1f, TEXT("roamer"));
		if (Site.IsValid()) Site->RefreshLiveGuards();
		DetachFromControllerPendingDestroy();
		SetLifeSpan(0.05f);
		SetActorEnableCollision(false);
	}
	else
	{
		bAggro = true; // getting shot from range always aggroes
		MulticastHurt();
	}
	return Amount;
}

void AXeniaRattler::MulticastHurt_Implementation()
{
	Flash = 0.08f;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (Hub && HurtSndT <= 0.f) { AXeniaAssetHub::Play(this, Hub->RattlerHurt, GetActorLocation(), 0.6f, 0.15f); HurtSndT = 0.25f; }
}

void AXeniaRattler::MulticastDie_Implementation()
{
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 30), GlowCol, Kind == ERattlerKind::Alpha ? 90.f : 28.f, 0.16f, Kind == ERattlerKind::Alpha ? 30 : 14);   // small core: a big unlit ball reads as a flat pink disc
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->RattlerDeath, GetActorLocation(), 0.8f);
	if (Visual) Visual->SetVisibility(false, true);
}

void AXeniaRattler::MulticastBite_Implementation()
{
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->Bite, GetActorLocation(), 0.9f);
}

void AXeniaRattler::MulticastSlam_Implementation(bool bHit)
{
	if (!bHit) { SlamFx = 0.9f; if (SlamRing) SlamRing->SetVisibility(true); return; }
	SlamFx = 0.f;
	if (SlamRing) SlamRing->SetVisibility(false);
	const FVector G = GetActorLocation() - FVector(0, 0, 60);
	AXeniaFX::Burst(GetWorld(), G, FLinearColor(1.f, 0.35f, 0.08f), 260.f, 0.45f, 26);
	AXeniaFX::Burst(GetWorld(), G, FLinearColor(0.5f, 0.3f, 0.2f), 180.f, 0.6f, 14);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) { AXeniaAssetHub::Play(this, Hub->OreCrack, G, 1.f, 0.f); AXeniaAssetHub::Play(this, Hub->Land, G, 1.f, 0.f); }
}

// v0.16: a Rattler that slipped through the terrain (seen at Z about -70 beside the landing) climbs back out.
// Only when there is nothing under it for 7 m and the surface is right above it, so cave and ruin floors are left alone.
bool AXeniaRattler::FixUnderground()
{
	UWorld* W = GetWorld();
	const FVector L = GetActorLocation();
	if (XeniaCaves::Underground(W, L)) return false;
	FCollisionQueryParams Q(TEXT("XeniaRattlerFix"), false, this);
	FHitResult H;
	if (W->LineTraceSingleByChannel(H, L + FVector(0, 0, 20.f), L - FVector(0, 0, 700.f), ECC_WorldStatic, Q)) return false;   // standing on something
	if (!W->LineTraceSingleByChannel(H, L + FVector(0, 0, 400.f), L - FVector(0, 0, 30.f), ECC_WorldStatic, Q)) return false;   // not buried
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Up;
	if (!W->LineTraceSingleByChannel(Up, L + FVector(0, 0, 2500.f), L, ECC_WorldStatic, Q)) return false;
	const FVector To(L.X, L.Y, Up.ImpactPoint.Z + HalfH + 6.f);
	UE_LOG(LogTemp, Log, TEXT("XeniaRattler underground z=%.0f -> %.0f at=%s"), L.Z, To.Z, *L.ToCompactString());
	TeleportTo(To, GetActorRotation(), false, true);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	++Fixed;
	return true;
}

AXeniaCharacter* AXeniaRattler::PickTarget(float& OutDist, float MaxDist) const
{
	AXeniaCharacter* Best = nullptr; OutDist = MaxDist;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		if (It->bDead || !It->GetController()) continue;   // the menu preview has no controller
		if (Xenia::InSafeZone(It->GetActorLocation())) continue;   // v0.16: nobody is hunted inside the spawn safe zone
		const float D = (It->GetActorLocation() - GetActorLocation()).Size2D();
		if (D >= OutDist) continue;
		// surface Rattlers don't hunt players in the caves below them (and nest Rattlers don't chase up onto the surface)
		if (XeniaCaves::Underground(GetWorld(), It->GetActorLocation()) != XeniaCaves::Underground(GetWorld(), GetActorLocation())) continue;
		OutDist = D; Best = *It;
	}
	return Best;
}

void AXeniaRattler::Pounce(AXeniaCharacter* P, float Dt)
{
	if (!P) return;
	AAIController* AI = Cast<AAIController>(GetController());
	const FVector To = P->GetActorLocation() - GetActorLocation();
	const float Dist = To.Size2D();
	const FVector Dir = FVector(To.X, To.Y, 0).GetSafeNormal();
	const float Reach = Kind == ERattlerKind::Alpha ? 520.f : 380.f;
	if (Dist < Reach || !AI || bDirect)
	{
		if (AI && Dist < Reach) AI->StopMovement();
		AddMovementInput(Dir, 1.f);
		if (bDirect) { RepathT -= Dt; if (RepathT <= 0.f) bDirect = false; }
	}
	else
	{
		RepathT -= Dt;
		if (RepathT <= 0.f)
		{
			RepathT = 0.3f;
			const EPathFollowingRequestResult::Type R = AI->MoveToActor(P, 150.f, true, true, false, nullptr, true);
			if (R == EPathFollowingRequestResult::Failed) { bDirect = true; RepathT = 1.f; }
		}
	}
	if (Kind == ERattlerKind::Alpha) return;   // the Alpha slams and spits instead of lunging
	if (Dist < Reach && AttackCd <= 0.f && GetCharacterMovement()->IsMovingOnGround())
	{
		LaunchCharacter(Dir * 900.f + FVector(0, 0, 380.f), true, true);
		AttackCd = 2.0f;
		Lunge = 0.45f;
	}
	if (Lunge > 0.f && Dist < 140.f && FMath::Abs(To.Z) < 160.f)
	{
		UGameplayStatics::ApplyDamage(P, 8.f * (Scale > 1.f ? 1.15f : 1.f), GetController(), this, nullptr);
		MulticastBite();
		Lunge = 0.f;
	}
}

bool AXeniaRattler::HasLOS(const AActor* T) const
{
	if (!T) return false;
	FHitResult H;
	FCollisionQueryParams Q(TEXT("SpitLOS"), false, this);
	Q.AddIgnoredActor(T);
	return !GetWorld()->LineTraceSingleByChannel(H, GetActorLocation() + FVector(0, 0, 50), T->GetActorLocation() + FVector(0, 0, 40), ECC_Visibility, Q);
}

void AXeniaRattler::SpitAt(const AActor* T, int32 Count)
{
	if (!T) return;
	SpitCd = Kind == ERattlerKind::Alpha ? 2.8f : 2.2f;
	const FVector From = GetActorLocation() + GetActorForwardVector() * 60.f * Visual->GetRelativeScale3D().X + FVector(0, 0, 40);
	for (int32 i = 0; i < Count; ++i)
	{
		FVector Aim = T->GetActorLocation() + FVector(0, 0, 20) + T->GetVelocity() * 0.35f;
		if (i > 0) Aim += FVector(FMath::FRandRange(-220.f, 220.f), FMath::FRandRange(-220.f, 220.f), 0);
		const float Dist = FVector::Dist(From, Aim);
		const float Tof = FMath::Clamp(Dist / 1500.f, 0.35f, 1.5f);
		const FVector G(0, 0, -980.f * 0.6f);
		const FVector V = (Aim - From) / Tof - 0.5f * G * Tof;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaSpit* S = GetWorld()->SpawnActorDeferred<AXeniaSpit>(AXeniaSpit::StaticClass(), FTransform(From), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!S) continue;
		S->Vel = V; S->Origin = From; S->Shooter = this;
		S->Damage = (Kind == ERattlerKind::Alpha ? 10.f : 8.f) * (Scale > 1.f ? 1.15f : 1.f);
		S->FinishSpawning(FTransform(From));
	}
	MulticastBite();
}

void AXeniaRattler::StartSlam()
{
	if (!CanSlam()) return;
	SlamT = 0.9f;   // telegraph: the ring glows, then the ground cracks
	SlamCd = 5.f;
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	MulticastSlam(false);
}

void AXeniaRattler::SetFleeing(bool b)
{
	bFleeing = b;
	GetCharacterMovement()->MaxWalkSpeed = b ? 640.f : (Kind == ERattlerKind::Alpha ? 520.f : (Kind == ERattlerKind::Spitter ? 430.f : 470.f));
}

void AXeniaRattler::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasAuthority())
	{
		// a rattler out where nobody is has only the coarse far ground under it, which holds no pawn: it waits, still, until its land streams in
		const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
		const FVector L = GetActorLocation();
		const bool bWait = V && V->IsReady() && V->ContainsXY(L.X, L.Y) && !V->ColumnLoadedAt(L);
		UCharacterMovementComponent* M = GetCharacterMovement();
		if (bWait && !bAwaitGround) { bAwaitGround = true; M->Velocity = FVector::ZeroVector; M->DisableMovement(); }
		else if (!bWait && bAwaitGround) { bAwaitGround = false; M->SetMovementMode(MOVE_Falling); }
		if (bAwaitGround) return;
	}
	XeniaPhysics::ApplyPawnGravity(this);
	if (!bBuilt) return;
	AttackCd -= Dt; SpitCd -= Dt; SlamCd -= Dt; Flash -= Dt; Lunge -= Dt; HurtSndT -= Dt;
	if (HasAuthority() && bRaid && bSieging && Health > 0.f) TickSiege(Dt);
	if (HasAuthority() && Health > 0.f) { FixT -= Dt; if (FixT <= 0.f) { FixT = 0.5f; FixUnderground(); } }

	if (HasAuthority() && SlamT > 0.f)
	{
		SlamT -= Dt;
		if (SlamT <= 0.f)
		{
			for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			{
				if (It->bDead) continue;
				const FVector D = It->GetActorLocation() - GetActorLocation();
				if (D.Size2D() < 520.f && FMath::Abs(D.Z) < 250.f)
				{
					UGameplayStatics::ApplyDamage(*It, 26.f * Scale, GetController(), this, nullptr);
					It->LaunchCharacter(D.GetSafeNormal2D() * 900.f + FVector(0, 0, 450.f), true, true);
				}
			}
			MulticastSlam(true);
		}
	}
	if (SlamFx > 0.f && SlamRing)
	{
		SlamFx -= Dt;
		const float A = 1.f - FMath::Clamp(SlamFx / 0.9f, 0.f, 1.f);
		SlamRing->SetRelativeScale3D(FVector(10.4f * (0.25f + 0.75f * A), 10.4f * (0.25f + 0.75f * A), 0.02f));
		if (SlamMat) SlamMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.15f, 0.03f) * (1.5f + 6.f * A * (0.6f + 0.4f * FMath::Sin(A * 40.f))));
		if (SlamFx <= 0.f) SlamRing->SetVisibility(false);
	}

	// procedural skitter: alternating tripod gait
	const float Speed = GetVelocity().Size2D();
	const float Amt = FMath::Clamp(Speed / 300.f, 0.12f, 1.f);
	Phase += Dt * (5.f + Speed * 0.035f) / (Kind == ERattlerKind::Alpha ? 1.6f : 1.f);
	for (int32 i = 0; i < Hips.Num(); ++i)
	{
		const float Ph = Phase + (((i % 2) + (i / 2)) % 2) * PI;
		const float Swing = FMath::Sin(Ph) * 24.f * Amt;
		const float Lift = FMath::Max(0.f, FMath::Cos(Ph)) * 14.f * Amt;
		Hips[i]->SetRelativeRotation(FRotator(Lift, HipYaw[i] + Swing, 0));
	}
	const float Rattle = FMath::Sin(GetWorld()->GetTimeSeconds() * (bFleeing ? 60.f : (bChasing ? 42.f : 6.f)));
	for (int32 i = 0; i < Tail.Num(); ++i)
		Tail[i]->SetRelativeRotation(FRotator((i == 0 ? 20.f : 22.f) + (i == 3 ? Rattle * 10.f : 0.f), Rattle * (bChasing ? 5.f : 2.f), 0));
	const float BaseZ = Kind == ERattlerKind::Alpha ? -45.f : -12.f;
	Visual->SetRelativeLocation(FVector(0, 0, BaseZ + FMath::Abs(FMath::Sin(Phase * 2.f)) * 3.f * Amt));
	if (BodyMat) BodyMat->SetVectorParameterValue(TEXT("Color"), Flash > 0.f ? FLinearColor(3, 3, 3) : BodyCol);
	// fleeing: the glow gutters out; chasing: it pulses hot
	const float GlowAmt = bFleeing ? 0.35f + 0.3f * FMath::Abs(Rattle) : (bChasing ? 1.6f + 1.0f * FMath::Abs(Rattle) : 0.9f);
	if (GlowMat) GlowMat->SetVectorParameterValue(TEXT("Color"), GlowCol * GlowAmt);
}

// ---------------------------------------------------------------- spit
AXeniaSpit::AXeniaSpit()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	RootComponent = Ball;
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetCanEverAffectNavigation(false);
	Ball->SetCastShadow(false);
	InitialLifeSpan = 3.f;
}

void AXeniaSpit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaSpit, Vel);
	DOREPLIFETIME(AXeniaSpit, Origin);
}

void AXeniaSpit::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		Ball->SetStaticMesh(Hub->Sphere);
		Ball->SetWorldScale3D(FVector(0.24f));
		Ball->SetMaterial(0, AXeniaFX::Glow(this, FLinearColor(0.9f, 0.25f, 1.f), 6.f));
	}
	if (!HasAuthority()) SetActorLocation(Origin);
}

void AXeniaSpit::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	const FVector From = GetActorLocation();
	FVector V = Vel; V.Z -= 980.f * 0.6f * Dt; Vel = V;
	const FVector To = From + V * Dt;
	if (HasAuthority())
	{
		FHitResult H;
		FCollisionQueryParams Q(TEXT("Spit"), false, this);
		if (Shooter.IsValid()) Q.AddIgnoredActor(Shooter.Get());
		if (GetWorld()->SweepSingleByChannel(H, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(28.f), Q))
		{
			if (AXeniaCharacter* P = Cast<AXeniaCharacter>(H.GetActor()))
			{
				UE_LOG(LogTemp, Log, TEXT("XeniaSpitHit origin=%s at=%s"), *Origin.ToCompactString(), *H.ImpactPoint.ToCompactString());
				UGameplayStatics::ApplyDamage(P, Damage, nullptr, Shooter.IsValid() ? Shooter.Get() : this, nullptr);
			}
			AXeniaFX::Burst(GetWorld(), H.ImpactPoint, FLinearColor(0.9f, 0.25f, 1.f), 26.f, 0.18f, 12);   // small core: a 60 cm unlit ball read as a flat pink disc on screen
			Destroy();
			return;
		}
	}
	SetActorLocation(To);
}

bool AXeniaRattler::bRaidIgnorePlayers = false;

// raid: walk at the base and chew through whatever is in the way. Walls are the point: they're what gets hit first.
void AXeniaRattler::TickSiege(float Dt)
{
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || !B->bClaimed) return;
	SiegeScanT -= Dt; SiegeHitT -= Dt;
	const FVector Me = GetActorLocation();
	if (SiegeScanT <= 0.f || !SiegeTarget.IsValid())
	{
		SiegeScanT = 0.6f;
		// whatever blocks the way to the core first, else the nearest standing piece (floors don't count)
		AXeniaPiece* Best = nullptr; float BD = 1e12f;
		FHitResult H; FCollisionQueryParams Q(TEXT("Siege"), false, this);
		if (GetWorld()->LineTraceSingleByChannel(H, Me + FVector(0, 0, 40), FVector(B->Center.X, B->Center.Y, Me.Z + 40), ECC_Visibility, Q))
			if (AXeniaPiece* P = Cast<AXeniaPiece>(H.GetActor())) if (P->Type != XeniaBase::P_Floor && FVector::Dist2D(H.ImpactPoint, Me) < 900.f) Best = P;
		if (!Best)
			for (AXeniaPiece* P : B->Pieces)
			{
				if (!P || P->Type == XeniaBase::P_Floor || P->IsActorBeingDestroyed()) continue;
				const float D = FVector::DistSquared2D(P->GetActorLocation(), Me);
				if (D < BD) { BD = D; Best = P; }
			}
		SiegeTarget = Best;
	}
	AXeniaPiece* T = SiegeTarget.Get();
	if (!T) return;
	// distance to the piece's surface, not its centre (walls are 4 m long)
	FVector Aim = T->GetActorLocation();
	FHitResult H; FCollisionQueryParams Q(TEXT("SiegeReach"), false, this);
	float Surf = FVector::Dist2D(Aim, Me);
	if (GetWorld()->LineTraceSingleByChannel(H, Me + FVector(0, 0, 40), FVector(Aim.X, Aim.Y, Me.Z + 40), ECC_Visibility, Q))
	{
		if (AXeniaPiece* Hp = Cast<AXeniaPiece>(H.GetActor())) { if (Hp != T && Hp->Type != XeniaBase::P_Floor) { SiegeTarget = Hp; T = Hp; } Surf = H.Distance; Aim = H.ImpactPoint; }
	}
	const bool bSpit = Kind == ERattlerKind::Spitter;
	const float Reach = bSpit ? 1100.f : (Kind == ERattlerKind::Alpha ? 330.f : 170.f);
	const FVector Dir = FVector(Aim.X - Me.X, Aim.Y - Me.Y, 0).GetSafeNormal();
	if (Surf > Reach)
	{
		AddMovementInput(Dir, 1.f);
		// wedged on a rock: step sideways for a moment
		StuckT += Dt;
		if (StuckT > 1.2f) { if (FVector::Dist2D(LastPos, Me) < 60.f) LaunchCharacter(FVector::CrossProduct(Dir, FVector::UpVector) * (FMath::RandBool() ? 500.f : -500.f) + FVector(0, 0, 250), true, false); StuckT = 0.f; LastPos = Me; }
		return;
	}
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, Dir.Rotation().Yaw, 0), Dt, 8.f));
	if (SiegeHitT > 0.f) return;
	const float Dmg = (Kind == ERattlerKind::Alpha ? 70.f : (bSpit ? 14.f : 24.f)) * Scale;
	SiegeHitT = Kind == ERattlerKind::Alpha ? 1.6f : (bSpit ? 1.7f : 1.1f);
	if (bSpit) AXeniaFX::Tracer(GetWorld(), Me + FVector(0, 0, 50), Aim, FLinearColor(0.9f, 0.25f, 1.f), 6.f, 0.25f);
	else { LaunchCharacter(Dir * 300.f + FVector(0, 0, 120.f), true, false); MulticastBite(); }
	UGameplayStatics::ApplyDamage(T, Dmg, GetController(), this, nullptr);
}
