#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "XeniaCharacter.generated.h"

class USpringArmComponent; class UCameraComponent; class UStaticMeshComponent; class UPointLightComponent; class UAudioComponent;

UCLASS()
class XENIA_API AXeniaCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	AXeniaCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void SetupPlayerInputComponent(UInputComponent* IC) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY() TObjectPtr<class UNavigationInvokerComponent> NavInvoker;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> MuzzleLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> BeamAudio;
	virtual void Landed(const FHitResult& Hit) override;

	float Health = 100.f, MaxHealth = 100.f;
	int32 Ore = 0, Kills = 0;
	float HurtFlash = 0.f, OrePop = 0.f, HitMarker = 0.f;
	int32 LastOreGain = 0;
	bool bDead = false;
	bool bAiming() const { return bFiring || bBeam || AimHold > 0.f; }

	void AddOre(int32 N) { Ore += N; LastOreGain = N; OrePop = 1.2f; }
	void AddKill() { ++Kills; }
	void OnHitConfirmed(bool bCrit, bool bKill);
	float CritMarker = 0.f, KillMarker = 0.f;
	float SpreadDeg() const { return Spread; }
	void SetFiring(bool b) { bFiring = b; }
	void SetBeam(bool b) { bBeam = b; }

private:
	void MoveW(float V) { Move(V, 0); } void MoveD(float V) { Move(0, V); }
	void Move(float F, float R); void LookX(float V); void LookY(float V);
	void FireDown() { bFiring = true; }
	void FireUp() { bFiring = false; }
	void BeamDown() { bBeam = true; }
	void BeamUp() { bBeam = false; }
	void SprintDown(); void SprintUp();
	void JumpDown() { Jump(); }
	void JumpUp() { StopJumping(); }
	void QuitGame();
	void FireShot();
	void TickBeam(float Dt);
	bool AimTrace(float Range, FHitResult& Hit, FVector& End) const;
	bool AimTraceDir(float Range, FHitResult& Hit, FVector& End, const FVector& Dir) const;
	FVector Muzzle() const;
	void Respawn();

	bool bFiring = false, bBeam = false, bSprint = false;
	float FireCooldown = 0.f, MuzzleTimer = 0.f, AimHold = 0.f, Recoil = 0.f, DeadTimer = 0.f, Regen = 0.f;
	FVector SpawnLoc = FVector::ZeroVector;
	float LastHitLog = 0.f;
	float StepDist = 0.f;
	int32 ShotIndex = 0; float SinceShot = 10.f, KickPitch = 0.f, KickYaw = 0.f, Spread = 0.f, CamPunch = 0.f, HurtShake = 0.f;
};
