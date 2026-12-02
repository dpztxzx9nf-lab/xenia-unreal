#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "XeniaTypes.h"
#include "XeniaCharacter.generated.h"

class USpringArmComponent; class UCameraComponent; class UStaticMeshComponent; class UPointLightComponent; class UAudioComponent; class USpotLightComponent;

// The player (and the duel bot). Networked: the owning client predicts its own shots and
// recoil, the server applies damage, ore and deaths and tells everyone else what happened.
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void Landed(const FHitResult& Hit) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY() TObjectPtr<class UNavigationInvokerComponent> NavInvoker;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Cam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> MuzzleLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> BeamAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpotLightComponent> Lamp;   // helmet lamp, comes on underground

	// --- replicated state
	UPROPERTY(Replicated) float Health = 100.f;
	UPROPERTY(Replicated) float MaxHealth = 100.f;
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	UPROPERTY(ReplicatedUsing = OnRep_Ore) int32 Ore = 0;   // value of everything mined this match
	UPROPERTY(Replicated) int32 OreCount[4] = { 0, 0, 0, 0 };   // units per tier (Xenia::OreName)
	UPROPERTY(Replicated) int32 Kills = 0;     // Rattlers in PvE, players in a duel
	UPROPERTY(Replicated) int32 Deaths = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Loadout) FXeniaLoadout Loadout;
	UPROPERTY(Replicated) bool bBeamOn = false;
	UPROPERTY(Replicated) FVector_NetQuantize BeamEnd;
	UPROPERTY(Replicated) bool bIsBot = false;

	// --- local feedback (HUD)
	float HurtFlash = 0.f, OrePop = 0.f, HitMarker = 0.f, CritMarker = 0.f, KillMarker = 0.f;
	int32 LastOreGain = 0, LastOreTier = 0;
	float CaveT = 0.f;   // 0 outside .. 1 deep in a cave (local estimate, drives lamp/ambience)
	FVector LastHurtFrom = FVector::ZeroVector; float HurtDirT = 0.f;

	bool bAiming() const { return bFiring || bBeam || AimHold > 0.f; }
	float SpreadDeg() const { return Spread; }
	const FXeniaWeapon& Weapon() const { return CurWeapon; }
	int32 WeaponType() const { return Loadout.bLootGun ? Loadout.Gun.Type : Loadout.Weapon; }
	int32 GunPerk() const { return Loadout.bLootGun ? Loadout.Gun.Perk : -1; }
	float GunPerkF() const { return Loadout.bLootGun ? Xenia::GunPerkStrength(Loadout.Gun) : 0.f; }
	FString WeaponLabel() const;
	FLinearColor WeaponColor() const { return Loadout.bLootGun ? Xenia::RarityColor(Loadout.Gun.Rarity) : FLinearColor(1, 0.7f, 0.35f); }
	void RefreshWeapon();
	FString DisplayName() const { return Loadout.Name.IsEmpty() ? TEXT("Prospector") : Loadout.Name; }

	// server-side helpers
	void AddOre(int32 N, int32 Tier = 0);
	void AddKill() { ++Kills; }
	void SetLoadoutServer(const FXeniaLoadout& L);
	void SendSavedLoadout();   // owning client -> server
	void TeleportForRespawn(const FVector& Loc, float Yaw);
	void ReviveNow() { if (bDead) Respawn(); }

	// autopilot / bot hooks
	void SetFiring(bool b) { bFiring = b; }
	void SetBeam(bool b) { bBeam = b; }
	void SetSprint(bool b) { bSprint = b; }

	// local cosmetic preview (menu)
	void ApplyLook();

	UFUNCTION(Client, Unreliable) void ClientHitConfirmed(bool bCrit, bool bKill);
	UFUNCTION(Client, Unreliable) void ClientHurt(float Amount, FVector_NetQuantize From);
	UFUNCTION(Client, Reliable) void ClientGetLoot(FXeniaGun G);
	UFUNCTION(Client, Reliable) void ClientCampCleared(int32 Camp);
	UFUNCTION(Client, Reliable) void ClientBankOre(uint8 Tier, int32 N);
	FString LootToast; FLinearColor LootColor = FLinearColor::White; float LootToastT = 0.f;
	void SetPreviewPose();

private:
	void MoveW(float V) { Move(V, 0); } void MoveD(float V) { Move(0, V); }
	void Move(float F, float R); void LookX(float V); void LookY(float V);
	void FireDown() { bFiring = true; }
	void FireUp() { bFiring = false; }
	void BeamDown() { bBeam = true; }
	void BeamUp() { bBeam = false; }
	void SprintDown() { bSprint = true; } void SprintUp() { bSprint = false; }
	void JumpDown() { Jump(); }
	void JumpUp() { StopJumping(); }

	bool IsLocalShooter() const;   // the machine that decides where this character's shots go
	void FireShot();
	void FireTrace(const FVector& Start, const FVector& Dir, float Range, FHitResult& Hit, FVector& End, bool& bHit) const;
	void ServerApplyShots(const FVector& Start, const TArray<FVector>& Dirs);
	void PlayShotFX(const FVector& Muzzle, const TArray<FVector>& Ends, const TArray<uint8>& Kinds, bool bSound);
	void TickBeamLocal(float Dt);
	void ServerBeamDamage(const FVector& Start, const FVector& Dir, float Dt);
	void DrawBeam(const FVector& End);
	bool AimTraceDir(float Range, FHitResult& Hit, FVector& End, const FVector& Dir) const;
	FVector Muzzle() const;
	FVector AimOrigin() const;
	FRotator AimRotation() const;
	void Die(AController* Killer, AActor* Causer);
	void Respawn();
	void ApplyStats();

	UFUNCTION(Server, Unreliable) void ServerFire(FVector_NetQuantize Start, const TArray<FVector_NetQuantizeNormal>& Dirs);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantize From, const TArray<FVector_NetQuantize>& Ends, const TArray<uint8>& Kinds);
	UFUNCTION(Server, Unreliable) void ServerBeam(FVector_NetQuantize Start, FVector_NetQuantizeNormal Dir, float Dt);
	UFUNCTION(Server, Reliable) void ServerSetBeam(bool bOn);
	UFUNCTION(Server, Reliable) void ServerSetLoadout(const FXeniaLoadout& L);
	UFUNCTION(NetMulticast, Unreliable) void MulticastHurt();
	UFUNCTION(Server, Reliable) void ServerMoveState(bool bInSprint, bool bInAim);
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void OnRep_Ore(int32 OldOre);
	UFUNCTION() void OnRep_Loadout() { ApplyLook(); }

	bool bFiring = false, bBeam = false, bSprint = false, bSentBeam = false;
	float FireCooldown = 0.f, MuzzleTimer = 0.f, AimHold = 0.f, DeadTimer = 0.f, Regen = 0.f, BeamSendT = 0.f, BeamAccum = 0.f, SparkT = 0.f;
	float StepDist = 0.f, HurtSndT = 0.f;
	int32 ShotIndex = 0; float SinceShot = 10.f, KickPitch = 0.f, KickYaw = 0.f, Spread = 0.f, CamPunch = 0.f, HurtShake = 0.f;
	int32 AppliedBody = -1;
	float CaveScanT = 0.f, CaveTarget = 0.f;
	void TickCave(float Dt, bool bLocal);
	bool bRemoteSprint = false, bRemoteAim = false, bSentSprint = false, bSentAim = false;
	float LastServerShot = -10.f;
	FXeniaWeapon CurWeapon = Xenia::Weapon(0);
	int32 ServerShotCount = 0;
};
