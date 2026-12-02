#include "XeniaRattler.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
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
	AIControllerClass = AAIController::StaticClass();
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
}

UStaticMeshComponent* AXeniaRattler::Part(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Loc, const FVector& Scale, const FRotator& Rot, UMaterialInterface* Mat)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
	C->SetCanEverAffectNavigation(false);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(InMesh);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(Scale);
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
	WanderDir = FRotator(0, FMath::FRand() * 360.f, 0).Vector();
	bBuilt = true;
}

void AXeniaRattler::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaRattler, bChasing);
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
		bCrit = Local.X > 28.f && Amount > 5.f;
		if (bCrit) Amount *= Shooter ? Shooter->Weapon().CritMult : 2.f;
	}
	Health -= Amount;
	if (Shooter && Amount > 5.f && Shooter->IsPlayerControlled()) Shooter->ClientHitConfirmed(bCrit, Health <= 0.f);
	if (Health <= 0.f)
	{
		if (Shooter) Shooter->AddKill();
		MulticastDie();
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
	AXeniaFX::Burst(GetWorld(), GetActorLocation(), RattlerGlow, 70.f, 0.3f, 12);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->RattlerDeath, GetActorLocation(), 0.8f);
	if (Visual) Visual->SetVisibility(false, true);
}

void AXeniaRattler::MulticastBite_Implementation()
{
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->Bite, GetActorLocation(), 0.9f);
}

AXeniaCharacter* AXeniaRattler::PickTarget(float& OutDist) const
{
	AXeniaCharacter* Best = nullptr; OutDist = 1e9f;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		if (It->bDead) continue;
		const float D = (It->GetActorLocation() - GetActorLocation()).Size2D();
		if (D < OutDist) { OutDist = D; Best = *It; }
	}
	return Best;
}

void AXeniaRattler::Chase(AXeniaCharacter* P, float Dist, float Dt)
{
	AAIController* AI = Cast<AAIController>(GetController());
	const FVector To = P->GetActorLocation() - GetActorLocation();
	const FVector Dir = FVector(To.X, To.Y, 0).GetSafeNormal();
	if (Dist < 380.f || !AI || bDirect)
	{
		if (AI && Dist < 380.f) AI->StopMovement();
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
	if (Dist < 380.f && AttackCd <= 0.f && GetCharacterMovement()->IsMovingOnGround())
	{
		LaunchCharacter(Dir * 900.f + FVector(0, 0, 380.f), true, true);
		AttackCd = 1.6f;
		Lunge = 0.45f;
	}
	if (Lunge > 0.f && Dist < 140.f)
	{
		UGameplayStatics::ApplyDamage(P, 10.f, GetController(), this, nullptr);
		MulticastBite();
		Lunge = 0.f;
	}
}

void AXeniaRattler::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bBuilt) return;
	AttackCd -= Dt; Flash -= Dt; WanderT -= Dt; Lunge -= Dt; HurtSndT -= Dt;

	if (HasAuthority())
	{
		float Dist = 0.f;
		AXeniaCharacter* P = PickTarget(Dist);
		bChasing = P && (Dist < 3200.f || bAggro);
		if (bChasing) Chase(P, Dist, Dt);
	}
	if (HasAuthority() && !bChasing)
	{
		if (WanderT <= 0.f) { WanderDir = FRotator(0, FMath::FRand() * 360.f, 0).Vector(); WanderT = FMath::FRandRange(2.f, 4.f); }
		if (WanderT > 1.f) AddMovementInput(WanderDir, 0.35f);
	}

	// procedural skitter: alternating tripod gait
	const float Speed = GetVelocity().Size2D();
	const float Amt = FMath::Clamp(Speed / 300.f, 0.12f, 1.f);
	Phase += Dt * (5.f + Speed * 0.035f);
	for (int32 i = 0; i < Hips.Num(); ++i)
	{
		const float Ph = Phase + (((i % 2) + (i / 2)) % 2) * PI;
		const float Swing = FMath::Sin(Ph) * 24.f * Amt;
		const float Lift = FMath::Max(0.f, FMath::Cos(Ph)) * 14.f * Amt;
		Hips[i]->SetRelativeRotation(FRotator(Lift, HipYaw[i] + Swing, 0));
	}
	const float Rattle = FMath::Sin(GetWorld()->GetTimeSeconds() * (bChasing ? 42.f : 6.f));
	for (int32 i = 0; i < Tail.Num(); ++i)
		Tail[i]->SetRelativeRotation(FRotator((i == 0 ? 20.f : 22.f) + (i == 3 ? Rattle * 10.f : 0.f), Rattle * (bChasing ? 5.f : 2.f), 0));
	Visual->SetRelativeLocation(FVector(0, 0, -12 + FMath::Abs(FMath::Sin(Phase * 2.f)) * 3.f * Amt));
	if (BodyMat) BodyMat->SetVectorParameterValue(TEXT("Color"), Flash > 0.f ? FLinearColor(3, 3, 3) : RattlerBody);
	if (GlowMat) GlowMat->SetVectorParameterValue(TEXT("Color"), RattlerGlow * (bChasing ? 1.6f + 1.0f * FMath::Abs(Rattle) : 0.9f));
}
