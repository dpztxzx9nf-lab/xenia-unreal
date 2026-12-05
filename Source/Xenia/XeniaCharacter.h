#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "XeniaCharacter.generated.h"

class USpringArmComponent; class UCameraComponent; class UStaticMeshComponent; class UPointLightComponent; class UAudioComponent; class USpotLightComponent; class USceneComponent;

// The player. Networked: the owning client predicts its own shots and
// recoil, the server applies damage, ore and deaths and tells everyone else what happened.
UCLASS()
class XENIA_API AXeniaCharacter : public ACharacter
{
	GENERATED_BODY()
	friend class AXeniaGunTest;   // the automated v0.6 checks drive input handlers directly
public:
	AXeniaCharacter();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float Dt) override;
	void TickWater(float Dt);
	void TickLava(float Dt);   // the Cinder Wastes: standing in a lava river burns (server)
	float LavaT = 0.f;
	bool bWading = false, bSwimming = false;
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
	UPROPERTY(Replicated) int32 WoodCount = 0;
	UPROPERTY(Replicated) int32 StoneCount = 0;
	void AddGathered(int32 Kind, int32 N, const TCHAR* Why);   // v0.22: wood, stone or ore from the material table
	UPROPERTY(Replicated) int32 Kills = 0;     // Rattlers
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
	bool CarriesAnything() const { return CarryGuns.Num() > 0 || Carry[0] + Carry[1] + Carry[2] + Carry[3] > 0 || CarriesItems(); }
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

	// --- ammo and tools (v0.6). The server owns every number here; the owner's PC only predicts the magazine.
	UPROPERTY(Replicated) int32 Mag = -1;           // rounds in the magazine (owner only; -1 until the first gun is seated)
	UPROPERTY(Replicated) int32 Rounds = Xenia::StartRounds;   // reserve rounds for the held gun's ammo type (owner only; mirrors Pouch)
	UPROPERTY(Replicated) TArray<int32> Pouch;      // v0.10 ammo pouch, one count per Xenia::EAmmo (owner only)
	int32 AmmoType() const { return Weapon().Ammo; }
	void SyncPouch();                              // server: folds Rounds changes into the pouch and points Rounds at the held gun's type
	void AddPouch(int32 A, int32 N);               // server
	void SeedPouch(const TArray<int32>& From, int32 LegacyRounds);   // server: from the ledger / save (empty: starter ammo)
	int32 PouchType = -1, PouchSeen = 0;
	float HeatAcc = 0.f; int32 HeatShots = 0; float BoltT = 0.f;
	float ReloadTimeFor(int32 MagNow) const;
	void PlayReloadCue(int32 Kind);                // local sound: 0 mag, 1 shell, 2 bolt, 3 vent, 4 rocket
	UFUNCTION(Client, Unreliable) void ClientReloadCue(uint8 Kind);
	UPROPERTY(Replicated) float BeamWear = 100.f;   // mining beam condition 0..100 (owner only)
	// v0.25: the one plasma tool. Always in hand (a fixed slot: never dropped, never looted).
	// Cutting arc (default) cuts real ground; fusing arc melts mined stone or ore into place as real, supported ground.
	UPROPERTY(Replicated) bool bFuseArc = false;
	void ToggleArc();
	UFUNCTION(Server, Reliable) void ServerSetArc(bool bFuse);
	bool TakeMaterial(int32 Kind, int32 N);          // server: spend mined material from the pack (items or counters)
	int32 HasMaterial(int32 Kind) const;
	float FuseT = 0.f;                               // server: time to the next fused cell
	UPROPERTY(Replicated) int32 ShotsTaken = 0;     // fire requests the server has processed (owner only; lines up the prediction)
	UPROPERTY(Replicated) bool bReloading = false;  // everyone (the reload pose)
	int32 MagSize() const { return FMath::Max(1, Weapon().Mag); }
	int32 ShownMag() const;                        // what the HUD shows: the server's count minus shots still in flight
	bool InfiniteRounds() const;                   // the test range
	void LootRounds(int32 N, const TCHAR* Why);    // server: rounds picked up (Rattlers, camps)
	void ReseatMag();                              // server: the gun changed; old rounds go back to the reserve
	void SetAmmoState(int32 InRounds, int32 InMag, float InWear);   // server: from the save / the account record
	int32 SeatedGun = INT32_MIN;
	TMap<int32, int32> GunMags;                    // server: rounds left in the magazines of guns you switched away from (v0.7: no free refills)
	int32 StoredMagRounds() const { int32 N = 0; for (const TPair<int32, int32>& It : GunMags) N += It.Value; return N; }
	// open PvP (v0.7)
	bool PvPAllowed(const AXeniaCharacter* Other) const;
	TWeakObjectPtr<AXeniaCharacter> LastPvPAttacker; float LastPvPHitAt = -100.f;
	bool bPvPDeath = false;
	void TickAmmoServer(float Dt);
	float ReloadLeft = 0.f, ReloadDur = 0.f;       // server
	float LocalReloadT = 0.f, LocalReloadDur = 0.f; // owner (HUD bar and the gun pose)
	int32 ShotsSent = 0; float SincePendingT = 0.f; // owner
	int32 RejectedShots = 0;                       // server: fire requests turned down (empty mag / reloading)
	float DryT = 0.f;
	UFUNCTION(Server, Reliable) void ServerReload();
	UFUNCTION(Client, Unreliable) void ClientRounds(int32 N, const FString& Why);
	void StartReload();                            // any machine: asks the server (and predicts the bar)
	bool StartReloadServer();
	bool CanShootNow() const { return bIsBot || (HoldingGun() && ShownMag() > 0 && ((!bReloading && LocalReloadT <= 0.f) || Weapon().ReloadStyle == Xenia::RS_Shell)); }
	void TestRawFire();                            // automated test only: send a fire request whatever the local magazine says
	void SaveAmmoLocal();                          // host / solo: keep rounds and beam condition in the profile


	// --- v0.8 real items. The server owns the inventory; the owner's PC gets a copy for the hotbar and Tab screen.
	UPROPERTY(Replicated) TArray<FXeniaItem> Inv;            // [0..5] hotbar, then the backpack (owner only). Death drops all of it.
	UPROPERTY(Replicated) TArray<FXeniaItem> Stash;          // the Storage Crate at base (owner only)
	UPROPERTY(Replicated) TArray<FXeniaItem> Blueprint;      // saved loadout the Gear Bench restocks (owner only)
	UPROPERTY(Replicated) uint8 HotSel = 0;                  // selected hotbar slot
	UPROPERTY(Replicated) uint8 HeldTool = Xenia::MaxPlasmaMk;   // Step 3: plasma level in hand (0 = bare hands), for everyone (Inv is owner-only)
	UPROPERTY(Replicated) bool bItems = false;               // this character plays with real items (the always-on world, -XeniaItemsTest)
	UPROPERTY(Replicated) bool bHoldingGun = true;           // everyone: hide the gun while a heal / gadget is in hand
	UPROPERTY(Replicated) float Shield = 0.f;
	UPROPERTY(Replicated) float ItemUseT = 0.f;              // channel time left (med kit, shield cell) (owner only)
	UPROPERTY(Replicated) float ItemUseDur = 0.f;
	UPROPERTY(Replicated) float StimT = 0.f;                 // stim speed burst
	UPROPERTY(Replicated) float ProtectLeft = 0.f;           // new-player protection, seconds left
	UPROPERTY(Replicated) int32 PackSlots = Xenia::BasePack;
	float PlaySeconds = 0.f; bool bProtectOff = false;
	TArray<FXeniaItem> InvAtLogin, InvBeforeDeath;           // admin restore points
	bool bToolsInit = false;                                 // Step 3 migration done (see InitItems)
	uint8 UseKind = 0;                                       // what the channel will apply
	int32 InvSize() const { return Xenia::HotSlots + PackSlots; }
	const FXeniaItem* Held() const { return Inv.IsValidIndex(HotSel) && !Inv[HotSel].IsEmpty() ? &Inv[HotSel] : nullptr; }
	// Step 3: what you are hitting with (a held tool, else bare hands; bots and the older test scenes keep the built-in beam)
	const Xenia::FTool& Tool() const;
	FString ToolName() const;
	float ToolRange(const FVector& From) const;   // trace length from From (the camera) that reaches Tool().Reach past your head
	bool HoldingGun() const { if (!bItems) return true; const FXeniaItem* H = Held(); return H && H->Kind == Xenia::IT_Gun; }
	bool CarriesItems() const { for (int32 i = 1; i < Inv.Num(); ++i) if (!Inv[i].IsEmpty()) return true; return false; }
	bool IsProtected() const { return ProtectLeft > 0.f; }
	// server
	void InitItems(const FXeniaLedger& E);
	void StartTestItems();                                   // -XeniaItemsTest: a fresh kit without an account
	bool AddItem(FXeniaItem It, const TCHAR* Why);           // stacks, then the first free slot; false if there's no room
	bool CanAdd(const FXeniaItem& It) const;
	void EquipSlot(int32 Slot);
	void SyncHeldMag();                                      // the live magazine back into the held gun item
	void UseItemServer();
	void FinishUse();
	void TickItemsServer(float Dt);
	bool StashAdd(FXeniaItem It);
	bool NearPiece(uint8 Type, float Range) const;
	void EndProtection(const TCHAR* Why);
	FString BenchOp(uint8 Op, uint8 A, uint8 B, bool& bOk);  // Gear Bench actions (returns the message)
	bool CanPayTool(int32 Mk) const;   // Step 3: make Mk I or upgrade to Mk: wood, stone and ore from the bag first, then banked ore
	void PayTool(int32 Mk);
	FString Restock(bool& bOk);
	int32 RestoreInv(bool bDeath);
	void MoveItemsToCapsule(class AXeniaBag* Bag);                           // admin: back to the login / pre-death inventory
	// rate limit for reliable server calls (anti-spam): about 8 a second with bursts of 20
	bool RpcGate(const TCHAR* What);
	float RpcTokens = 20.f, RpcLastT = 0.f; int32 RpcDropped = 0;
	float FullMsgT = 0.f;
	float LootScanT = 0.f;   // v0.23: proximity loot pickup
	UFUNCTION(Server, Reliable) void ServerSelectSlot(uint8 Slot);
	UFUNCTION(Server, Reliable) void ServerUseItem();
	UFUNCTION(Server, Reliable) void ServerMoveItem(uint8 From, uint8 To);
	UFUNCTION(Server, Reliable) void ServerDropItem(uint8 Slot);
	UFUNCTION(Server, Reliable) void ServerStoreItem(uint8 Slot);
	UFUNCTION(Server, Reliable) void ServerTakeStash(uint8 Index);
	UFUNCTION(Server, Reliable) void ServerBench(uint8 Op, uint8 A, uint8 B);
	// any machine
	void SelectSlot(int32 Slot);
	void NextSlot(int32 Dir);
	void UseHeld();
	void DoMoveItem(int32 From, int32 To) { ServerMoveItem((uint8)From, (uint8)To); }
	void DoDropItem(int32 Slot) { ServerDropItem((uint8)Slot); }
	void DoStore(int32 Slot) { ServerStoreItem((uint8)Slot); }
	void DoTake(int32 Index) { ServerTakeStash((uint8)Index); }
	void DoBench(uint8 Op, uint8 A, uint8 B) { ServerBench(Op, A, B); }
	// v0.10 Fortnite-easy inventory: 0 split slot A in half, 1 quick-move slot A (hotbar <-> backpack), 2 auto-sort the backpack,
	// 3 auto-sort the crate, 4 take everything from the crate (server checks you're at the crate)
	UFUNCTION(Server, Reliable) void ServerInvOp(uint8 Op, uint8 A);
	void DoInvOp(uint8 Op, int32 A = 0) { ServerInvOp(Op, (uint8)FMath::Clamp(A, 0, 255)); }
	FString InvOp(uint8 Op, uint8 A, bool& bOk);
	// v0.10 containers: loot capsules open with E. 0 take item Index, 1 take everything
	UFUNCTION(Server, Reliable) void ServerBagOp(class AXeniaBag* Bag, uint8 Op, uint8 Index);
	int32 AmmoLeftover = 0;                        // server: what the last ammo AddItem couldn't fit in the pouch
	float MedCd = 0.f;                             // server: Med station heal cooldown
	// v0.10 E-to-use: the station or container you're looking at (local)
	TWeakObjectPtr<AActor> FocusUse;
	int32 FocusType = -1;                          // XeniaBase piece type, or 100 = loot capsule
	float FocusScanT = 0.f, LastHurtT = -100.f;
	void TickFocus(float Dt);
	// --- v0.14 vehicles: riding a Dune Buggy (XeniaBuggy.cpp drives it; the character just sits in it)
	UPROPERTY(ReplicatedUsing = OnRep_Vehicle) TObjectPtr<class AXeniaBuggy> Vehicle;
	UFUNCTION() void OnRep_Vehicle();
	void SetVehicle(class AXeniaBuggy* B);   // server
	void ApplyVehicleState();               // both sides: seat in / step out
	UFUNCTION(Server, Reliable) void ServerBuggyUse(class AXeniaBuggy* B);   // null = get out
	UFUNCTION(Server, Reliable) void ServerTestTeleport(FVector To);         // only on a host started with -XeniaNetTestHost
	void TickDriving(float Dt);
	bool TryUse();                                 // E pressed: open what you're looking at (false = nothing there)
	FString UsePrompt() const;
	UPROPERTY(ReplicatedUsing = OnRep_Attach) uint8 CurAttach = 0;   // attachment on the gun in hand
	UPROPERTY(ReplicatedUsing = OnRep_Attach) uint8 CurParts = 0;    // v0.11 weapon parts on the gun in hand
	// --- v0.11 the loot run: rocket pads and the portal (implemented in XeniaExtract.cpp)
	UFUNCTION(Server, Reliable) void ServerPadOp(class AXeniaRocketPad* Pad, uint8 Which);
	UFUNCTION(Server, Reliable) void ServerPortal(class AXeniaPortal* Portal);
	// --- v0.11 lamp: you choose to light up (and be seen). Everyone sees a lit lamp from far away.
	UPROPERTY(Replicated) bool bLampOn = false;
	bool bLampUserOff = false, bLampAutoDone = false; float LampSendT = 0.f;
	UFUNCTION(Server, Reliable) void ServerSetLamp(bool bOn);
	void LampDown();
	float DarkT = 0.f;                             // local: 0 day .. 1 full night
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LampLens;
	// --- v0.11 hit feedback: damage numbers that float off the target
	struct FHitNum { FVector At; float Dmg; float T; uint8 Flags; };
	TArray<FHitNum> HitNums;
	float ShieldBreakT = 0.f, HeadT = 0.f;
	// --- v0.11 death screen: a short kill cam from the killer's side
	UFUNCTION(Client, Reliable) void ClientKilledBy(AActor* Killer, const FString& Name, const FString& GunName, float KHP, float KShield, bool bHead);
	TWeakObjectPtr<AActor> KillerActor;
	FString KillerName, KillerGun; float KillerHP = 0.f, KillerShield = 0.f; bool bKillerHead = false;
	float DeathCamT = -1.f;                        // local: seconds since death (-1 = off)
	bool LastHitWasHead = false;                   // server: the killing blow was a headshot
	void TickDeathCam(float Dt);
	static constexpr float WastedTime = 1.4f;
	static constexpr float KillCamTime = 3.6f;
	// --- v0.12 death and respawn rules: pick where you come back, see what you lost and kept
	UPROPERTY(Replicated) uint8 SpawnPick = 0;     // 0 base (or the landing site if there is none), 1 landing site, 2 your Sleeping Bag
	UPROPERTY(Replicated) bool bHasBedroll = false;
	UPROPERTY(Replicated) FVector_NetQuantize BedrollAt;
	UFUNCTION(Server, Reliable) void ServerPickSpawn(uint8 Pick);
	UFUNCTION(Client, Reliable) void ClientDeathSummary(const FString& Lost, const FString& Kept);
	FString DeathLost, DeathKept;                  // local: shown on the death screen
	void EnsureStarterAmmo(bool bTell, const TCHAR* Why = TEXT("starter"));   // server: never come back with a gun and nothing to shoot
	bool EmergencyAmmo();                          // server, v0.13: out of ammo for the held gun -> a small free supply (cooldown)
	float LastEmergencyAmmo = -1000.f;
	static constexpr float EmergencyAmmoCooldown = 120.f;
	// --- v0.12 raid alerts: what happened to the base while you were away (times sent as UTC, shown in local time)
	UFUNCTION(Client, Reliable) void ClientRaidAlert(const TArray<int64>& Utc, const TArray<uint8>& Held, const TArray<int32>& Broken, const TArray<int32>& Stolen);
	FString RaidAlertText; float RaidAlertT = 0.f; // local
	// --- v0.12 gun feel: a camera punch on big hits (your screen only)
	float FovPunch = 0.f, FovPunchApplied = 0.f;
	void PlayShotLayers(const FVector& Muzzle);
	static uint8 SurfaceOf(const UWorld* W, bool bHit, const FHitResult& H);   // 0 miss 1 stone 2 flesh 3 metal 4 ore 5 dirt 6 water
	UFUNCTION() void OnRep_Attach() { RefreshWeapon(); }
	float ItemCd = 0.f, ItemLocalNext = 0.f; int32 EquippedUid = 0; bool bProtectWarned = false;

	// --- aim down sights (local; the server only hears it for movement speed)
	bool bAds = false, bAdsHeld = false;
	float AdsT = 0.f;                              // 0 hip .. 1 fully aimed (smooth blend)
	void SetAds(bool b) { bAds = b && !bDead && !bBuild; }
	float AdsSpreadMul() const { return FMath::Lerp(1.f, 0.4f, AdsT); }
	float AimFov() const;                          // target camera FOV right now
	bool IsScopedNow() const { return AdsT > 0.5f && Xenia::IsScoped(Weapon()); }
	float SensH() const; float SensV() const;      // current look sensitivity (hip / ADS / scope)
	// game feel
	float HitStopT = 0.f, ShakeT = 0.f, ShakeAmp = 0.f, ReloadPose = 0.f;
	TWeakObjectPtr<AActor> HitStopVictim;
	FVector2D PadMove = FVector2D::ZeroVector, PadLook = FVector2D::ZeroVector; float PadAccelT = 0.f;
	void TickPad(float Dt);
	void TickFeel(float Dt);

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
	float BuildYawOff = 0.f; FVector BuildLoc = FVector::ZeroVector; float BuildYaw = 0.f; bool bBuildSnap = false;   // v0.22 free-form placement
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
	float UnderT = 0.f;  // v0.24: 0 above water .. 1 underwater (local camera tint)
	float AirScanT = 0.f; // epic biomes: when the local view last looked up the biome air
	FVector LastHurtFrom = FVector::ZeroVector; float HurtDirT = 0.f;

	bool bAiming() const { return bFiring || bBeam || bAds || AimHold > 0.f; }
	float SpreadDeg() const { return Spread; }
	const FXeniaWeapon& Weapon() const { return CurWeapon; }
	int32 WeaponType() const { return Loadout.bLootGun ? Loadout.Gun.Type : Loadout.Weapon; }
	int32 GunPerk() const { return Loadout.bLootGun ? Loadout.Gun.Perk : -1; }
	float GunPerkF() const { return Loadout.bLootGun ? Xenia::GunPerkStrength(Loadout.Gun) : 0.f; }
	FString WeaponLabel() const;
	FLinearColor WeaponColor() const { return Loadout.bLootGun ? Xenia::RarityColor(Loadout.Gun.Rarity) : FLinearColor(1, 0.7f, 0.35f); }
	void RefreshWeapon();
	FString DisplayName() const { return Loadout.Name.IsEmpty() ? TEXT("Prospector") : Loadout.Name; }
	FString HeldName() const { return (Inv.IsValidIndex(HotSel) && Inv[HotSel].Kind == Xenia::IT_Gun) ? Xenia::GunName(Inv[HotSel].Gun) : FString(Xenia::Weapon(WeaponType()).Name); }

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

	UFUNCTION(Client, Unreliable) void ClientHitConfirmed(bool bCrit, bool bKill, FVector_NetQuantize At, AActor* Victim, float Dmg, uint8 Flags);   // Flags: 1 shield hit, 2 shield broke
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
	UFUNCTION(Server, Reliable) void ServerHarvest(class AXeniaCreature* C);   // v0.15: E on a carcass
	UFUNCTION(Client, Reliable) void ClientBaseMsg(const FString& Msg, bool bOk);
	UFUNCTION(Client, Reliable) void ClientGear(uint8 Kind, uint8 Level);
	UFUNCTION(Client, Reliable) void ClientAmmo(int32 Delta);
	UFUNCTION(Server, Reliable) void ServerBuild(uint8 Type, int32 X, int32 Y, uint8 Rot, FVector_NetQuantize At);
	UFUNCTION(Server, Reliable) void ServerBuildFree(uint8 Type, FVector_NetQuantize Loc, float Yaw);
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
	void FireDown() { if (Vehicle) return; if (bBuild) { PlaceNow(); return; } if (!HoldingGun()) { if (bItems && (!Held() || Xenia::IsToolItem(Held()->Kind))) { bBeam = true; bToolClick = true; return; } UseHeld(); return; } bFiring = true; }   // Step 3: empty hands or a tool: click to hit
	void AdsDown() { if (XeniaSettings::AdsToggle()) SetAds(!bAds); else { bAdsHeld = true; SetAds(true); } }
	void AdsUp() { if (!XeniaSettings::AdsToggle()) { bAdsHeld = false; SetAds(false); } }
	void ReloadDown() { if (!bBuild) StartReload(); }
	void PadMoveX(float V) { PadMove.X = V; } void PadMoveY(float V) { PadMove.Y = V; }
	void PadLookX(float V) { PadLook.X = V; } void PadLookY(float V) { PadLook.Y = V; }
	void PadInteract() { if (bBuild) RemoveDown(); else if (!TryUse()) InteractDown(); }
	void BuildNext() { if (bBuild) { int32 N; Palette(N); BuildSel = (BuildSel + 1) % N; } else NextSlot(1); }
	void BuildPrev() { if (bBuild) { int32 N; Palette(N); BuildSel = (BuildSel + N - 1) % N; } else NextSlot(-1); }
	void BuildRotate() { if (bBuild) { BuildRot = (BuildRot + 1) & 3; BuildYawOff = FMath::Fmod(BuildYawOff + 15.f, 360.f); } }
	void RemoveDown();
	void InteractDown();
	void TickBuild(float Dt);
	UPROPERTY() TObjectPtr<class AXeniaGhost> Ghost;
	float PlaceCd = 0.f;
	void FireUp() { bFiring = false; if (bToolClick) { bToolClick = false; bBeam = false; } }
	bool bToolClick = false;   // the hit was started with the fire button
	void BeamDown() { if (TryUse()) return; if (Vehicle) return; bBeam = true; }
	void BeamUp() { bBeam = false; }
	void SprintDown() { if (XeniaSettings::SprintToggle()) bSprint = !bSprint; else bSprint = true; }
	void SprintUp() { if (!XeniaSettings::SprintToggle()) bSprint = false; }
	void CrouchDown() { if (XeniaSettings::CrouchToggle()) { if (bIsCrouched) UnCrouch(); else Crouch(); } else Crouch(); }
	void CrouchUp() { if (!XeniaSettings::CrouchToggle()) UnCrouch(); }
	void MeleeDown();
	void DoMelee();
	UFUNCTION(Server, Reliable) void ServerMelee();
	UFUNCTION(NetMulticast, Unreliable) void MulticastMelee(bool bHit, FVector_NetQuantize At);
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
	UFUNCTION(Server, Reliable) void ServerMoveState(bool bInSprint, bool bInAim, bool bInAds);
	UFUNCTION() void OnRep_Dead();
	UFUNCTION() void OnRep_Ore(int32 OldOre);
	UFUNCTION() void OnRep_Loadout() { ApplyLook(); RefreshWeapon(); }

	bool bFiring = false, bBeam = false, bSprint = false, bSentBeam = false;
	float MeleeCd = 0.f;
	float FireCooldown = 0.f, MuzzleTimer = 0.f, AimHold = 0.f, DeadTimer = 0.f, Regen = 0.f, BeamSendT = 0.f, BeamAccum = 0.f, SparkT = 0.f;
	float StepDist = 0.f, HurtSndT = 0.f;
	int32 ShotIndex = 0; float SinceShot = 10.f, KickPitch = 0.f, KickYaw = 0.f, Spread = 0.f, CamPunch = 0.f, HurtShake = 0.f;
	int32 AppliedBody = -1;
	float CaveScanT = 0.f, CaveTarget = 0.f;
	void TickCave(float Dt, bool bLocal);
	// server safety net: a body inside solid rock (spawned before its ground had collision, or pushed through it) is
	// lifted to the nearest open air above it instead of falling on through the world
	void TickUnbury(float Dt);
	float BuriedT = 0.f;
	float PadUsedT = 0.f;
	bool bRemoteSprint = false, bRemoteAim = false, bSentSprint = false, bSentAim = false, bRemoteAds = false, bSentAds = false;
	float LastServerShot = -10.f;
	FXeniaWeapon CurWeapon = Xenia::Weapon(0);
	int32 ServerShotCount = 0;
};
