#include "XeniaBotController.h"
#include "XeniaCharacter.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Navigation/PathFollowingComponent.h"

AXeniaBotController::AXeniaBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;
}

AXeniaCharacter* AXeniaBotController::FindEnemy() const
{
	AXeniaCharacter* Me = Cast<AXeniaCharacter>(GetPawn());
	AXeniaCharacter* Best = nullptr; float BD = 1e12f;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Me || It->bDead) continue;
		const float D = FVector::DistSquared(It->GetActorLocation(), Me->GetActorLocation());
		if (D < BD) { BD = D; Best = *It; }
	}
	return Best;
}

void AXeniaBotController::Tick(float Dt)
{
	Super::Tick(Dt);
	AXeniaCharacter* Me = Cast<AXeniaCharacter>(GetPawn());
	if (!Me) return;
	if (Me->bDead) { Me->SetFiring(false); SeenT = 0.f; return; }
	AXeniaCharacter* E = FindEnemy();
	if (!E) { Me->SetFiring(false); return; }

	const FVector Eye = Me->Cam->GetComponentLocation();
	const FVector Target = E->GetActorLocation() + FVector(0, 0, 35) + E->GetVelocity() * 0.08f;
	FHitResult H;
	FCollisionQueryParams Q(TEXT("BotLOS"), false, Me);
	const bool bLOS = !GetWorld()->LineTraceSingleByChannel(H, Me->GetActorLocation() + FVector(0, 0, 60), Target, ECC_Visibility, Q) || H.GetActor() == E;
	const float Dist = FVector::Dist2D(Me->GetActorLocation(), E->GetActorLocation());

	// movement: close in without LOS; otherwise hold 700-1500 and strafe
	RepathT -= Dt;
	if (!bLOS || Dist > 2200.f)
	{
		if (RepathT <= 0.f) { MoveToActor(E, 900.f, true, true, false, nullptr, true); RepathT = 0.5f; }
	}
	else
	{
		if (RepathT <= 0.f) { StopMovement(); RepathT = 0.5f; }
		StrafeT -= Dt;
		if (StrafeT <= 0.f) { StrafeDir = FMath::RandBool() ? 1.f : -1.f; StrafeT = FMath::FRandRange(0.5f, 1.4f); }
		const FVector To = (E->GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, To) * StrafeDir;
		const float In = Dist > 1500.f ? 0.7f : (Dist < 700.f ? -0.7f : 0.f);
		Me->AddMovementInput((Side + To * In).GetSafeNormal(), 1.f);
		JumpT -= Dt;
		if (JumpT <= 0.f) { Me->Jump(); JumpT = FMath::FRandRange(2.5f, 6.f); }
	}

	// aim: smooth turn toward the target plus an error that shrinks while tracking
	const FRotator Want = (Target - Eye).Rotation();
	if (!bAimInit) { Aim = GetControlRotation(); bAimInit = true; }
	SeenT = bLOS ? SeenT + Dt : 0.f;
	if (SeenT < Dt * 1.5f) AimErr = FRotator(FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-9.f, 9.f), 0);
	AimErr = FMath::RInterpTo(AimErr, FRotator(FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(-1.9f, 1.9f), 0), Dt, 1.2f);
	Aim = FMath::RInterpConstantTo(Aim, Want + AimErr, Dt, 185.f);
	SetControlRotation(Aim);

	// fire in bursts once it has had a moment to react
	const float Off = FMath::Abs(FRotator::NormalizeAxis(Aim.Yaw - Want.Yaw)) + FMath::Abs(FRotator::NormalizeAxis(Aim.Pitch - Want.Pitch));
	const bool bCan = bLOS && SeenT > 0.55f && Off < 7.f && Dist < 4000.f;
	if (!bCan) { bBursting = false; BurstT = 0.f; Me->SetFiring(false); return; }
	BurstT -= Dt;
	if (BurstT <= 0.f) { bBursting = !bBursting; BurstT = bBursting ? FMath::FRandRange(0.4f, 0.7f) : FMath::FRandRange(0.4f, 0.65f); }
	Me->SetFiring(bBursting);
}
