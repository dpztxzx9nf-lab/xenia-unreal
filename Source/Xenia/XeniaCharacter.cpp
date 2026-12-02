#include "XeniaCharacter.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaOreNode.h"
#include "NavigationInvokerComponent.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InputComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Materials/MaterialInstanceDynamic.h"

static const FLinearColor TracerCol(0.25f, 0.95f, 1.0f);
static const FLinearColor BeamCol(1.0f, 0.55f, 0.1f);

AXeniaCharacter::AXeniaCharacter()
{
	NavInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavInvoker"));
	NavInvoker->SetGenerationRadii(4000.f, 6000.f);
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	M->RotationRate = FRotator(0, 720, 0);
	M->MaxWalkSpeed = 600.f;
	M->JumpZVelocity = 720.f;
	M->AirControl = 0.45f;
	M->GravityScale = 1.6f;
	M->MaxAcceleration = 4096.f;
	M->BrakingDecelerationWalking = 3000.f;
	M->GroundFriction = 10.f;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(RootComponent);
	Boom->TargetArmLength = 380.f;
	Boom->SocketOffset = FVector(0, 70, 60);
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = false;
	Boom->ProbeSize = 10.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Cam->bUsePawnControlRotation = false;
	Cam->FieldOfView = 90.f;

	GetMesh()->SetRelativeLocation(FVector(0, 0, -96));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));

	Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
	Gun->SetCanEverAffectNavigation(false);
	Gun->SetupAttachment(GetMesh(), TEXT("HandGrip_R"));
	Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetCanEverAffectNavigation(false);
	Beam->SetupAttachment(RootComponent);
	Beam->SetUsingAbsoluteLocation(true);
	Beam->SetUsingAbsoluteRotation(true);
	Beam->SetUsingAbsoluteScale(true);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	Beam->SetVisibility(false);

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(RootComponent);
	MuzzleLight->SetIntensity(0.f);
	MuzzleLight->SetAttenuationRadius(600.f);
	MuzzleLight->SetLightColor(FLinearColor(0.4f, 0.9f, 1.f));
	MuzzleLight->SetCastShadows(false);

	BeamAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BeamAudio"));
	BeamAudio->SetupAttachment(RootComponent);
	BeamAudio->bAutoActivate = false;
}

void AXeniaCharacter::BeginPlay()
{
	Super::BeginPlay();
	SpawnLoc = GetActorLocation();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		if (Hub->CharMesh) GetMesh()->SetSkeletalMesh(Hub->CharMesh);
		if (Hub->CharAnim) GetMesh()->SetAnimInstanceClass(Hub->CharAnim);
		UE_LOG(LogTemp, Log, TEXT("XeniaAnim hubanim=%s instance=%s mesh=%s"), Hub->CharAnim ? *Hub->CharAnim->GetName() : TEXT("null"),
			GetMesh()->GetAnimInstance() ? *GetMesh()->GetAnimInstance()->GetClass()->GetName() : TEXT("null"), GetMesh()->GetSkeletalMeshAsset() ? *GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("null"));
		// flat stylized suit colors (ink outlines come from the post-process pass)
		const FLinearColor Suit[] = { FLinearColor(0.42f, 0.44f, 0.5f), FLinearColor(0.02f, 0.3f, 0.36f) };
		for (int32 i = 0; i < GetMesh()->GetNumMaterials() && Hub->ColorMat; ++i)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
			MID->SetVectorParameterValue(TEXT("Color"), Suit[i % 2]);
			GetMesh()->SetMaterial(i, MID);
		}
		if (Hub->GunMesh) Gun->SetStaticMesh(Hub->GunMesh);
		Gun->SetRelativeLocation(FVector::ZeroVector);
		Gun->SetRelativeRotation(FRotator::ZeroRotator);
		if (Hub->Cylinder) Beam->SetStaticMesh(Hub->Cylinder);
		if (Hub->BeamLoop) { BeamAudio->SetSound(Hub->BeamLoop); BeamAudio->SetVolumeMultiplier(0.35f); }
		Beam->SetMaterial(0, AXeniaFX::Glow(this, BeamCol, 4.f));
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

void AXeniaCharacter::SetupPlayerInputComponent(UInputComponent* IC)
{
	Super::SetupPlayerInputComponent(IC);
	IC->BindAxis(TEXT("MoveForward"), this, &AXeniaCharacter::MoveW);
	IC->BindAxis(TEXT("MoveRight"), this, &AXeniaCharacter::MoveD);
	IC->BindAxis(TEXT("Turn"), this, &AXeniaCharacter::LookX);
	IC->BindAxis(TEXT("LookUp"), this, &AXeniaCharacter::LookY);
	IC->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AXeniaCharacter::FireDown);
	IC->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AXeniaCharacter::FireUp);
	IC->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AXeniaCharacter::BeamDown);
	IC->BindKey(EKeys::RightMouseButton, IE_Released, this, &AXeniaCharacter::BeamUp);
	IC->BindKey(EKeys::E, IE_Pressed, this, &AXeniaCharacter::BeamDown);
	IC->BindKey(EKeys::E, IE_Released, this, &AXeniaCharacter::BeamUp);
	IC->BindKey(EKeys::LeftShift, IE_Pressed, this, &AXeniaCharacter::SprintDown);
	IC->BindKey(EKeys::LeftShift, IE_Released, this, &AXeniaCharacter::SprintUp);
	IC->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AXeniaCharacter::JumpDown);
	IC->BindKey(EKeys::SpaceBar, IE_Released, this, &AXeniaCharacter::JumpUp);
	IC->BindKey(EKeys::Escape, IE_Pressed, this, &AXeniaCharacter::QuitGame);
}

void AXeniaCharacter::Move(float F, float R)
{
	if (bDead || !Controller || (F == 0.f && R == 0.f)) return;
	const FRotator Yaw(0, Controller->GetControlRotation().Yaw, 0);
	const FRotationMatrix RM(Yaw);
	if (F != 0.f) AddMovementInput(RM.GetUnitAxis(EAxis::X), F);
	if (R != 0.f) AddMovementInput(RM.GetUnitAxis(EAxis::Y), R);
}

void AXeniaCharacter::LookX(float V) { if (V != 0.f) AddControllerYawInput(V * 0.9f); }
void AXeniaCharacter::LookY(float V) { if (V != 0.f) AddControllerPitchInput(-V * 0.9f); }
void AXeniaCharacter::SprintDown() { bSprint = true; }
void AXeniaCharacter::SprintUp() { bSprint = false; }
void AXeniaCharacter::QuitGame()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
}

FVector AXeniaCharacter::Muzzle() const
{
	// Gun mesh points along +Y in its local space; muzzle sits near the far end.
	if (Gun && Gun->GetStaticMesh())
		return Gun->GetComponentTransform().TransformPosition(FVector(0, 50, 9));
	return GetActorLocation() + GetActorForwardVector() * 60.f + FVector(0, 0, 40);
}

bool AXeniaCharacter::AimTrace(float Range, FHitResult& Hit, FVector& End) const
{
	return AimTraceDir(Range, Hit, End, Cam->GetForwardVector());
}

bool AXeniaCharacter::AimTraceDir(float Range, FHitResult& Hit, FVector& End, const FVector& Dir) const
{
	const FVector CamLoc = Cam->GetComponentLocation();
	// start in front of the character so we never hit ourselves
	const FVector Start = CamLoc + Dir * (Boom->TargetArmLength + 40.f);
	End = CamLoc + Dir * Range;
	FCollisionQueryParams Q(TEXT("XeniaAim"), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Q))
	{
		End = Hit.ImpactPoint;
		return true;
	}
	return false;
}

void AXeniaCharacter::OnHitConfirmed(bool bCrit, bool bKill)
{
	HitMarker = 0.15f;
	if (bCrit) CritMarker = 0.2f;
	if (bKill) KillMarker = 0.35f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		USoundBase* S = bKill ? Hub->KillConfirm.Get() : (bCrit ? Hub->CritConfirm.Get() : Hub->HitConfirm.Get());
		if (S) UGameplayStatics::PlaySound2D(this, S, bKill ? 0.7f : (bCrit ? 0.5f : 0.35f), FMath::FRandRange(0.97f, 1.03f));
	}
}

// Valorant-style pattern: first bullet is perfect, then a steady climb, then a side-to-side wander.
static FVector2D RecoilPattern(int32 I)
{
	const float Pitch = FMath::Min(I, 7) * 0.42f + FMath::Max(0, I - 7) * 0.08f;
	const float Yaw = I > 7 ? FMath::Sin((I - 7) * 0.8f) * 1.1f : (I > 3 ? 0.12f * (I - 3) : 0.f);
	return FVector2D(Pitch, Yaw);
}

void AXeniaCharacter::FireShot()
{
	if (SinceShot > 0.32f) ShotIndex = 0;
	const FVector2D Pat = RecoilPattern(ShotIndex);
	const FVector2D Prev = ShotIndex > 0 ? RecoilPattern(ShotIndex - 1) : FVector2D::ZeroVector;
	++ShotIndex; SinceShot = 0.f;
	// camera follows 65% of the pattern (kick), the rest shows up as bullets leaving the crosshair
	const FVector2D Step = (Pat - Prev) * 0.65f;
	if (Controller)
	{
		FRotator CR = Controller->GetControlRotation();
		CR.Pitch += Step.X; CR.Yaw += Step.Y;
		Controller->SetControlRotation(CR);
	}
	KickPitch += Step.X; KickYaw += Step.Y;
	CamPunch = 1.f;
	Spread = FMath::Min(1.6f, ShotIndex <= 1 ? 0.f : Spread + 0.18f);
	FHitResult Hit; FVector End;
	const FRotator Off(Pat.X * 0.35f + FMath::FRandRange(-Spread, Spread) * 0.5f, Pat.Y * 0.35f + FMath::FRandRange(-Spread, Spread) * 0.5f, 0);
	const bool bHit = AimTraceDir(20000.f, Hit, End, (Cam->GetComponentRotation() + Off).Vector());
	const FVector M = Muzzle();
	AXeniaFX::Tracer(GetWorld(), M, End, TracerCol, 3.f, 0.06f);
	MuzzleLight->SetWorldLocation(M);
	MuzzleLight->SetIntensity(6000.f);
	MuzzleTimer = 0.04f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->ShotSounds), M, 0.45f, 0.05f);
	if (bHit)
	{
		const bool bFlesh = Hit.GetActor() && Hit.GetActor()->IsA<APawn>();
		AXeniaFX::Burst(GetWorld(), Hit.ImpactPoint, bFlesh ? FLinearColor(1.f, 0.45f, 0.08f) : TracerCol, bFlesh ? 34.f : 22.f, bFlesh ? 0.16f : 0.12f, bFlesh ? 5 : 3);
		if (AActor* A = Hit.GetActor())
		{
						if (GetWorld()->GetTimeSeconds() - LastHitLog > 0.5f) { LastHitLog = GetWorld()->GetTimeSeconds(); UE_LOG(LogTemp, Log, TEXT("XeniaShotHit %s"), *A->GetName()); }
			const float Before = A->CanBeDamaged() ? 1.f : 0.f;
			UGameplayStatics::ApplyPointDamage(A, 22.f, Cam->GetForwardVector(), Hit, GetController(), this, nullptr);
		}
	}
}

void AXeniaCharacter::TickBeam(float Dt)
{
	FHitResult Hit; FVector End;
	const bool bHit = AimTrace(2200.f, Hit, End);
	const FVector M = Muzzle();
	const FVector D = End - M;
	const float Len = FMath::Max(D.Size(), 1.f);
	const float Wob = 1.f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 60.f);
	Beam->SetVisibility(true);
	Beam->SetWorldLocationAndRotation((M + End) * 0.5f, FRotationMatrix::MakeFromZ(D).Rotator());
	Beam->SetWorldScale3D(FVector(0.05f * Wob, 0.05f * Wob, Len / 100.f));
	MuzzleLight->SetWorldLocation(M);
	MuzzleLight->SetLightColor(FLinearColor(1.f, 0.6f, 0.2f));
	MuzzleLight->SetIntensity(2500.f * Wob);
	if (bHit)
	{
		static float SparkT = 0.f;
		SparkT -= Dt;
		if (SparkT <= 0.f) { AXeniaFX::Burst(GetWorld(), Hit.ImpactPoint, BeamCol, 30.f, 0.15f, 2); SparkT = 0.05f; }
		if (AActor* A = Hit.GetActor())
		{
			if (GetWorld()->GetTimeSeconds() - LastHitLog > 0.5f) { LastHitLog = GetWorld()->GetTimeSeconds(); UE_LOG(LogTemp, Log, TEXT("XeniaBeamHit %s"), *A->GetName()); }
		}
		if (AActor* A = Hit.GetActor())
			UGameplayStatics::ApplyPointDamage(A, (A->IsA<AXeniaOreNode>() ? 160.f : 20.f) * Dt, D.GetSafeNormal(), Hit, GetController(), this, nullptr);
	}
}

float AXeniaCharacter::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (bDead) return 0.f;
	Health = FMath::Max(0.f, Health - Amount);
	HurtFlash = 0.35f;
	Regen = 4.f;
	HurtShake = 0.25f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->PlayerHurt, GetActorLocation(), 0.8f);
	if (Health <= 0.f)
	{
		bDead = true;
		DeadTimer = 3.f;
		bFiring = bBeam = false;
		GetMesh()->SetVisibility(false, true);
		BeamAudio->Stop();
		AXeniaFX::Burst(GetWorld(), GetActorLocation(), FLinearColor(1, 0.2f, 0.1f), 160.f, 0.5f, 10);
		GetCharacterMovement()->DisableMovement();
	}
	return Amount;
}

void AXeniaCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	StepDist = 0.f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->Land, GetActorLocation() - FVector(0, 0, 90), 0.5f);
}

void AXeniaCharacter::Respawn()
{
	bDead = false;
	Health = MaxHealth;
	SetActorLocation(SpawnLoc, false, nullptr, ETeleportType::TeleportPhysics);
	GetMesh()->SetVisibility(true, true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void AXeniaCharacter::Tick(float Dt)
{
	Super::Tick(Dt);
	HurtFlash = FMath::Max(0.f, HurtFlash - Dt);
	OrePop = FMath::Max(0.f, OrePop - Dt);
	HitMarker = FMath::Max(0.f, HitMarker - Dt);
	if (bDead)
	{
		Beam->SetVisibility(false);
		DeadTimer -= Dt;
		if (DeadTimer <= 0.f) Respawn();
		return;
	}
	Regen -= Dt;
	if (Regen <= 0.f) Health = FMath::Min(MaxHealth, Health + 12.f * Dt);

	UCharacterMovementComponent* M = GetCharacterMovement();
	const bool bAim = bFiring || bBeam;
	AimHold = bAim ? 0.6f : FMath::Max(0.f, AimHold - Dt);
	// while shooting/mining, face the camera direction (shooter style); otherwise face movement
	M->bOrientRotationToMovement = !bAiming();
	M->bUseControllerDesiredRotation = bAiming();
	M->MaxWalkSpeed = bAiming() ? 480.f : (bSprint ? 950.f : 600.f);
	Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, bAiming() ? 300.f : 380.f, Dt, 10.f);
	Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, bSprint && !bAiming() && GetVelocity().Size2D() > 700.f ? 98.f : 90.f, Dt, 6.f));

	FireCooldown -= Dt;
	if (bFiring && FireCooldown <= 0.f)
	{
		FireShot();
		FireCooldown = 1.f / 9.f;
	}
	if (bBeam) TickBeam(Dt); else Beam->SetVisibility(false);
	if (bBeam && !BeamAudio->IsPlaying()) BeamAudio->Play();
	if (!bBeam && BeamAudio->IsPlaying()) BeamAudio->Stop();

	// footsteps
	if (M->IsMovingOnGround())
	{
		StepDist += GetVelocity().Size2D() * Dt;
		if (StepDist > (bSprint ? 210.f : 165.f))
		{
			StepDist = 0.f;
			if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
				AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->Steps), GetActorLocation() - FVector(0, 0, 90), 0.3f, 0.1f);
		}
	}

	if (MuzzleTimer > 0.f)
	{
		MuzzleTimer -= Dt;
		if (MuzzleTimer <= 0.f && !bBeam) MuzzleLight->SetIntensity(0.f);
	}
	else if (!bBeam) MuzzleLight->SetIntensity(0.f);
	if (!bBeam) MuzzleLight->SetLightColor(FLinearColor(0.4f, 0.9f, 1.f));

	SinceShot += Dt;
	if (!bFiring) Spread = FMath::Max(0.f, Spread - Dt * 4.f);
	// recover the camera kick once the trigger is released
	if (SinceShot > 0.12f && (KickPitch != 0.f || KickYaw != 0.f) && Controller)
	{
		const float K = FMath::Min(1.f, Dt * 9.f);
		FRotator CR = Controller->GetControlRotation();
		CR.Pitch -= KickPitch * K; CR.Yaw -= KickYaw * K;
		Controller->SetControlRotation(CR);
		KickPitch *= (1.f - K); KickYaw *= (1.f - K);
		if (FMath::Abs(KickPitch) < 0.01f) { KickPitch = 0.f; KickYaw = 0.f; }
	}
	CamPunch = FMath::Max(0.f, CamPunch - Dt * 14.f);
	HurtShake = FMath::Max(0.f, HurtShake - Dt);
	const float Sh = HurtShake * 24.f;
	Cam->SetRelativeLocation(FVector(-6.f * CamPunch, FMath::FRandRange(-Sh, Sh), FMath::FRandRange(-Sh, Sh)));
	CritMarker = FMath::Max(0.f, CritMarker - Dt);
	KillMarker = FMath::Max(0.f, KillMarker - Dt);

}
