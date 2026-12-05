#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "XeniaTypes.h"
#include "XeniaObjects.h"
#include "XeniaSave.generated.h"

// v0.22: one edited cell (index into the voxel field, new material). Grouped by area on save.
USTRUCT()
struct FXeniaVoxelEdit
{
	GENERATED_BODY()
	UPROPERTY() int32 I = 0;      // v0.22 saves: index into the old 300 m landing field
	UPROPERTY() uint8 M = 0;
	UPROPERTY() int64 L = -1;     // v0.23: index into the whole real world
};

USTRUCT()
struct FXeniaAreaEdits
{
	GENERATED_BODY()
	UPROPERTY() int32 AX = 0;
	UPROPERTY() int32 AY = 0;
	UPROPERTY() TArray<FXeniaVoxelEdit> Edits;
};

USTRUCT()
struct FXeniaVoxelSave
{
	GENERATED_BODY()
	UPROPERTY() int32 Seed = 0;
	UPROPERTY() FVector Origin = FVector::ZeroVector;
	UPROPERTY() int32 SX = 0;
	UPROPERTY() int32 SY = 0;
	UPROPERTY() int32 SZ = 0;
	UPROPERTY() TArray<FXeniaVoxelEdit> Edits;
	UPROPERTY() TArray<FXeniaAreaEdits> Areas;
};

// v0.12 raid alerts: one finished Rattler raid on the base (kept for a day, shown to whoever was away)
USTRUCT()
struct FXeniaRaidNews
{
	GENERATED_BODY()
	UPROPERTY() int64 Utc = 0;
	UPROPERTY() uint8 Held = 0;
	UPROPERTY() int32 Broken = 0;
	UPROPERTY() int32 Stolen = 0;
};

UCLASS()
class XENIA_API UXeniaSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() FXeniaLoadout Loadout;
	UPROPERTY() TArray<FXeniaGun> Armory;   // looted guns, newest last (max 24)
	UPROPERTY() int32 CampsCleared = 0;
	// ore stockpile: every unit mined is banked here (feeds the base / crafting loop)
	UPROPERTY() TArray<int32> Stockpile;   // per Xenia::OreName tier
	UPROPERTY() int32 OreValueBanked = 0;
	UPROPERTY() int32 DeepestTier = 0;
	UPROPERTY() FXeniaBaseSave Base;       // the plot this profile hosts (built solo or with a friend)
	UPROPERTY() int32 AmmoPacks = 0;       // crafted Ember Rounds packs
	UPROPERTY() int32 Rounds = -1;         // reserve rounds (-1: a profile from before v0.6 gets the starting kit)
	UPROPERTY() int32 MagRounds = -1;
	UPROPERTY() TArray<int32> Pouch;       // v0.10 ammo pouch per Xenia::EAmmo
	UPROPERTY() float BeamWear = -1.f;     // mining beam condition 0..100
	// carried (not yet banked at your base): what drops in your bag when you go down
	UPROPERTY() TArray<int32> Carried;
	UPROPERTY() TArray<FXeniaGun> CarriedGuns;
	// a bag still lying out there when you quit: put back where it was, timer paused while you're away
	UPROPERTY() TArray<int32> BagOre;
	UPROPERTY() TArray<FXeniaGun> BagGuns;
	UPROPERTY() FVector BagLoc = FVector::ZeroVector;
	UPROPERTY() float BagLeft = 0.f;
	UPROPERTY() bool bBagFromOldWorld = false;   // that bag lies in an older generated world: it is dropped at your next spawn instead
	// first-session objective chain: 0 mine, 1 camp, 2 claim, 3 build, 4 survive a raid, 5 done
	UPROPERTY() uint8 Tut = 0;
	// integrity seal over the economy fields (see Xenia::SealOf). "" = saved by v0.3 (legacy), "TAMPERED" = edited by hand once
	UPROPERTY() FString Seal;
	// on the always-on server itself: every player's record, keyed by account id
	UPROPERTY() TMap<FString, FXeniaLedger> Ledger;
	UPROPERTY() TMap<FString, FString> Bans;   // server: banned account id -> reason (v0.8 admin "ban")
	UPROPERTY() FXeniaVoxelSave VoxelWorld;
	UPROPERTY() TArray<FXeniaObjSave> WorldObjects;   // v0.21 server: world objects that are damaged or gone, until they regrow
	UPROPERTY() TMap<FString, FVector> Bedrolls;      // v0.12 server: account id -> where that player's Sleeping Bag lies
	UPROPERTY() TArray<FXeniaRaidNews> RaidNews;      // v0.12 server: recent raids, newest last (max 12, 24 h)
	UPROPERTY() TMap<FString, int64> LastSeen;        // v0.12 server: account id -> UTC unix seconds they were last online
	// which generated world the world-tied data above (VoxelWorld, WorldObjects, Bedrolls, Base) belongs to.
	// A save from an older world drops that data on load; accounts, ledgers, inventories and stashes are kept.
	UPROPERTY() int32 WorldVersion = 0;
	static constexpr int32 CurrentWorldVersion = 2;   // 1: gemini-work Step 1, one procedural planet generator; 2: epic biomes (new terrain)
	bool bWorldReset = false;   // this session: world-tied data from an older world was dropped on load
	bool bTampered = false;   // this session: the loaded file failed its seal
	FXeniaProfileClaim MakeClaim() const;          // what a joining client tells the host
	FString CurrentSeal() const;                    // sent along with the claim
	int32 StockpileValue() const;
	int32 Ore(int32 T) const { return Stockpile.IsValidIndex(T) ? Stockpile[T] : 0; }

	static UXeniaSave* Get();   // loads once, cached for the session
	// while connected to the always-on server the game works on a throwaway copy (the server owns that progress), so
	// server play never changes this PC's solo save and nothing from the server copy is written to disk
	static void SetServerSession(bool bOn);
	static bool InServerSession();
	static void Store();
	static void MarkDirty();          // store soon (mining banks ore many times a second)
	static void FlushIfDirty(float Dt);
	// message to show on the main menu after a failed join/disconnect
	static FString& PendingNotice();
	static bool IsTestProfile();   // -XeniaProfile=Test* (automated runs may seed ore there)
};
