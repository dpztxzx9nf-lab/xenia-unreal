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
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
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
	UPROPERTY(Replicated) int32 Bank[4] = { 0, 0, 0, 0 };   // server copy of the owner's ore stockpile (spending)
	UPROPERTY(Replicated) int32 Carry[4] = { 0, 0, 0, 0 };  // mined but not banked yet (drops in your bag if you go down)
	UPROPERTY(Replicated) FVector_NetQuantize BagAt;        // your dropped bag (owner only)
	UPROPERTY(Replicated) float BagUntil = 0.f;
	UPROPERTY(Replicated) FString BagWhat;
	TArray<FXeniaGun> CarryGuns;                            // server: looted since the last visit to the base
	TWeakObjectPtr<class AXeniaBag> LastBag;
	bool CarriesAnything() const { return CarryGuns.Num() > 0 || Carry[0] + Carry[1] + Carry[2] + Carry[3] > 0; }
	void RecoverBag(const int32 In[4], const TArray<FXeniaGun>& Guns);
	void ClearBagMarker(class AXeniaBag* B);
	void DropBag();
	void TickDeposit(float Dt);
	// first-session objectives (server drives, owner sees; saved in the player's own profile)
	UPROPERTY(Replicated) uint8 Tut = 0;
	UPROPERTY(Replicated) int32 TutMined = 0;
	static constexpr int32 TutMineGoal = 40;
	void TutEvent(int32 Step);   // camp cleared (1), raid held (4)
	bool bHelpCard = false;      // H
	void RestoreBag(const int32 In[4], const TArray<FXeniaGun>& Guns, const FVector& At, float Left);
	float DepositT = 0.f;
	UPROPERTY(Replicated) float EmberT = 0.f;                // Charged Rounds active (seconds left)

	// --- economy (server)
	bool CanAfford(const int32 C[4]) const { for (int32 t = 0; t < 4; ++t) if (Bank[t] + Carry[t] < C[t]) return false; return true; }
	void Funds(int32 Out[4]) const { for (int32 t = 0; t < 4; ++t) Out[t] = Bank[t] + Carry[t]; }
	void Spend(const int32 C[4]);
	void GrantOre(int32 Tier, int32 N);   // base production, refunds: straight into the stockpile
	float DamageMult() const;
	// --- building (local)
	bool bBuild = false, bBuildOk = false;
	int32 BuildSel = 0; uint8 BuildRot = 0;
	uint8 BuildType = 0; int32 BuildX = 0, BuildY = 0; uint8 BuildR = 0; FVector BuildAt = FVector::ZeroVector;
	FString BuildWhy;
	TWeakObjectPtr<class AXeniaPiece> AimPiece;
	FString BaseMsg; bool bBaseMsgOk = true; float BaseMsgT = 0.f;
	bool bBaseDirty = false;   // the base menu should refresh
	static const uint8* Palette(int32& Num);
	void ToggleBuild();
	void PlaceNow();
	// base actions (any machine: forwards to the server)
	void DoUpgradePiece(class AXeniaPiece* P) { ServerUpgradePiece(P); }
	void DoCoreUp() { ServerCoreUp(); }
	void DoRepairAll() { ServerRepairAll(); }
	float NightT = 0.f;   // local: Rattler-night blend
	void DoCraft(uint8 Kind, uint8 A, uint8 B) { ServerCraft(Kind, A, B); }
	void DoUseAmmo();
	void DoBuild(uint8 Type, int32 X, int32 Y, uint8 Rot, const FVector& At) { ServerBuild(Type, X, Y, Rot, At); }
	void DoRemove(class AXeniaPiece* P) { ServerRemovePiece(P); }
	bool CraftReady(FString& Why) const;   // near a workbench on the plot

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
	UFUNCTION(Client, Reliable) void ClientGetLoot(FXeniaGun G, bool bCarry);
	UFUNCTION(Client, Reliable) void ClientCarryOre(uint8 Tier, int32 N);
	UFUNCTION(Client, Reliable) void ClientDeposit();
	UFUNCTION(Client, Reliable) void ClientBagDropped(const FString& What, int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns, FVector At);
	UFUNCTION(Server, Reliable) void ServerRestoreBag(int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns, FVector At, float Left);
	UFUNCTION(Server, Reliable) void ServerSetTut(uint8 N);
	UFUNCTION(Client, Reliable) void ClientTut(uint8 N, const FString& Msg);
	UFUNCTION(Client, Reliable) void ClientRecoverBag(int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns);
	UFUNCTION(Client, Reliable) void ClientCampCleared(int32 Camp);
	UFUNCTION(Client, Reliable) void ClientBankOre(uint8 Tier, int32 N);
	UFUNCTION(Client, Reliable) void ClientSpend(int32 A, int32 B, int32 C, int32 D);
	UFUNCTION(Client, Reliable) void ClientBaseMsg(const FString& Msg, bool bOk);
	UFUNCTION(Client, Reliable) void ClientGear(uint8 Kind, uint8 Level);
	UFUNCTION(Client, Reliable) void ClientAmmo(int32 Delta);
	UFUNCTION(Server, Reliable) void ServerSyncProfile(const FXeniaProfileClaim& Claim);   // joining client: stockpile / armory / bag, sealed (once per character)
	UFUNCTION(Server, Reliable) void ServerBuild(uint8 Type, int32 X, int32 Y, uint8 Rot, FVector_NetQuantize At);
	UFUNCTION(Server, Reliable) void ServerRemovePiece(class AXeniaPiece* P);
	UFUNCTION(Server, Reliable) void ServerUpgradePiece(class AXeniaPiece* P);
	UFUNCTION(Server, Reliable) void ServerCoreUp();
	UFUNCTION(Server, Reliable) void ServerRepairAll();
	UFUNCTION(Server, Reliable) void ServerCraft(uint8 Kind, uint8 A, uint8 B);
	UFUNCTION(Server, Reliable) void ServerUseAmmo();
	void SyncBank();
	// always-on server: the player's account id (server only), their record, and pushing the server's numbers to their PC
	FString AccountId;
	bool bServerLedger = false;     // this character's economy comes from the server's record, not the player's save
	int32 SrvGear[3] = { 0, 0, 0 };
	int32 SrvAmmo = 0;
	void WriteLedger();
	void LoadLedger(const FString& Id, const FString& Name);
	UFUNCTION(Client, Reliable) void ClientWallet(const FXeniaLedger& L, const FString& Msg);
	// server-side trust state for a joined client (not replicated): what the sealed profile vouched for plus everything the host issued
	TArray<FXeniaGun> KnownGuns;
	void NoteKnownGun(const FXeniaGun& G) { if (KnownGuns.Contains(G)) return; KnownGuns.Add(G); if (KnownGuns.Num() > 96) KnownGuns.RemoveAt(0); }
	bool bProfileSynced = false, bTutSynced = false;
	int32 VerBagOre[4] = { 0, 0, 0, 0 };
	TArray<FXeniaGun> VerBagGuns;
	FString LootToast; FLinearColor LootColor = FLinearColor::White; float LootToastT = 0.f;
	void SetPreviewPose();

private:
	void BindActionKeys();   // (re)binds every key from XeniaSettings; runs again when the player rebinds a key
	TWeakObjectPtr<class UInputComponent> ActionIC; uint32 BoundKeysVer = 0;
	void TickTut(float Dt); void TutAdvance(); void TickLocal(float Dt); void ToggleHelp() { bHelpCard = !bHelpCard; }
	float TutT = 0.f, BagSaveT = 0.f; bool bBagRestoreSent = false;
	void MoveW(float V) { Move(V, 0); } void MoveD(float V) { Move(0, V); }
	void Move(float F, float R); void LookX(float V); void LookY(float V);
	void FireDown() { if (bBuild) { PlaceNow(); return; } bFiring = true; }
	void BuildNext() { if (bBuild) { int32 N; Palette(N); BuildSel = (BuildSel + 1) % N; } }
	void BuildPrev() { if (bBuild) { int32 N; Palette(N); BuildSel = (BuildSel + N - 1) % N; } }
	void BuildRotate() { if (bBuild) BuildRot = (BuildRot + 1) & 3; }
	void RemoveDown();
	void InteractDown();
	void TickBuild(float Dt);
	UPROPERTY() TObjectPtr<class AXeniaGhost> Ghost;
	float PlaceCd = 0.f;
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
