#pragma once
#include "CoreMinimal.h"
#include "XeniaTypes.generated.h"

// v0.15: test results also go to a plain file (-XeniaTestLog=<path>), because a Shipping build compiles UE_LOG out
namespace Xenia { XENIA_API void TestFileLog(const FString& Line); }
#define XENIA_TLOG(Cat, Verb, Fmt, ...) do { UE_LOG(Cat, Verb, Fmt, ##__VA_ARGS__); Xenia::TestFileLog(FString::Printf(Fmt, ##__VA_ARGS__)); } while (0)


UENUM()
enum class EXeniaMode : uint8 { Menu, Solo, Coop };   // Solo: offline test range / automated tests only; Coop: the shared server world

// A looted gun. Rolled on the server; everything about it derives from these few bytes,
// so it replicates cheaply and the second player sees exactly the same gun.
USTRUCT()
struct FXeniaGun
{
	GENERATED_BODY()
	UPROPERTY() int32 Seed = 0;
	UPROPERTY() uint8 Maker = 0;    // Xenia::MakerName
	UPROPERTY() uint8 Type = 0;     // base weapon (rifle / scattergun / DMR)
	UPROPERTY() uint8 Rarity = 0;   // 0 Common .. 4 Relic
	UPROPERTY() uint8 Perk = 0;     // Xenia::GunPerkName
	bool operator==(const FXeniaGun& O) const { return Seed == O.Seed && Maker == O.Maker && Type == O.Type && Rarity == O.Rarity && Perk == O.Perk; }
};

// What a player brings into a match. Saved locally, sent to the server when a match starts.
USTRUCT()
struct FXeniaLoadout
{
	GENERATED_BODY()
	UPROPERTY() uint8 Weapon = 0;   // see Xenia::Weapon
	UPROPERTY() uint8 Perk = 0;     // see Xenia::PerkName
	UPROPERTY() uint8 Body = 0;     // 0 Quinn, 1 Manny
	UPROPERTY() uint8 Suit = 0;     // Xenia::SuitColor
	UPROPERTY() uint8 Accent = 0;   // Xenia::AccentColor
	UPROPERTY() FString Name = TEXT("Prospector");
	UPROPERTY() bool bLootGun = false;   // use Gun instead of the stock Weapon
	UPROPERTY() FXeniaGun Gun;
	// permanent upgrades crafted at a workbench (0..Xenia::MaxGear)
	UPROPERTY() uint8 UpPlating = 0;   // +max health
	UPROPERTY() uint8 UpBeam = 0;      // faster mining beam
	UPROPERTY() uint8 UpTuning = 0;    // more gun damage
};

// What a joining player tells the host about their saved profile. The host recomputes Seal from the data (see
// Xenia::SealOf); a hand-edited save fails that check. Spending, banking and loot all happen on the host after this.
USTRUCT()
struct FXeniaProfileClaim
{
	GENERATED_BODY()
	UPROPERTY() TArray<int32> Stock;       // banked ore per tier
	UPROPERTY() TArray<int32> Carried;     // carried (not yet banked) ore per tier
	UPROPERTY() TArray<int32> BagOre;      // ore in a bag left out there last time
	UPROPERTY() TArray<FXeniaGun> Armory;
	UPROPERTY() TArray<FXeniaGun> CarriedGuns;
	UPROPERTY() TArray<FXeniaGun> BagGuns;
	UPROPERTY() FString Seal;              // hex, or "LEGACY" (v0.3 save, not sealed yet) or "TAMPERED"
};

// v0.8 real items: guns, heals, gadgets and gear are things you carry, stock up at base and can lose.
USTRUCT()
struct FXeniaItem
{
	GENERATED_BODY()
	UPROPERTY() uint8 Kind = 0;      // Xenia::EItem (0 = empty slot)
	UPROPERTY() int32 Count = 0;     // stack size (guns: 1)
	UPROPERTY() FXeniaGun Gun;       // Kind == IT_Gun (Seed 0 + Rarity 0 = a plain stock gun)
	UPROPERTY() int32 Mag = 0;       // rounds left in this gun's magazine
	UPROPERTY() uint8 Attach = 0;    // Xenia::EAttach, fitted at a Gear Bench
	UPROPERTY() uint8 Parts = 0;     // v0.11 weapon parts on a gun: 2 bits per slot (barrel, sight, mag, core), 0 = none, 1 or 2 = variant
	UPROPERTY() int32 Uid = 0;       // server-issued id (item log, dupe rollback)
	UPROPERTY() uint8 Mk = 0;        // Step 3: plasma tool level 1..4 (0 on a plasma tool reads as Mk I)
	bool IsEmpty() const { return Kind == 0 || Count <= 0; }
};

// The always-on server's own record of one player, keyed by their Xenia account id. On the server this - not the
// player's local save - is the only truth for their stockpile, carried ore, loot, gear, ammo and progress.
USTRUCT()
struct FXeniaLedger
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() TArray<int32> Bank;
	UPROPERTY() TArray<int32> Carry;
	UPROPERTY() TArray<FXeniaGun> Known;       // guns the server has seen this player own (vouches loot loadouts)
	UPROPERTY() TArray<FXeniaGun> CarryGuns;
	UPROPERTY() TArray<int32> Gear;            // plating, beam, tuning levels
	UPROPERTY() int32 Ammo = 0;                // Charged Rounds packs
	UPROPERTY() int32 Rounds = -1;             // reserve rounds (-1: a record from before v0.6, starts with Xenia::StartRounds)
	UPROPERTY() int32 MagRounds = -1;          // rounds in the magazine
	UPROPERTY() TArray<int32> Pouch;           // v0.10 ammo pouch per Xenia::EAmmo (empty: from before v0.10)
	UPROPERTY() float BeamWear = -1.f;         // mining beam condition 0..100 (-1: new)
	UPROPERTY() uint8 Tut = 0;
	UPROPERTY() int64 LastSeenUnix = 0;
	// v0.8 real items
	UPROPERTY() bool bItemsInit = false;           // got the one-time starter kit
	UPROPERTY() bool bToolsInit = false;           // Step 3: the old built-in beam became a Plasma Tool item (once)
	UPROPERTY() TArray<FXeniaItem> Inv;            // [0..5] hotbar, then the backpack. Nothing is insured; death drops everything carried.
	UPROPERTY() TArray<FXeniaItem> Stash;          // the Storage Crate at base
	UPROPERTY() TArray<FXeniaItem> Blueprint;      // saved loadout (hotbar template) the Gear Bench restocks
	UPROPERTY() int32 PackSlots = 4;
	UPROPERTY() TArray<FXeniaItem> InvAtLogin;     // admin restore points
	UPROPERTY() TArray<FXeniaItem> InvBeforeDeath;
	UPROPERTY() float PlaySeconds = 0.f;           // new-player protection runs out after an hour of play
	UPROPERTY() bool bProtectOff = false;          // ended early (they attacked someone)
};

// One building on a claimed plot (grid cell + edge for walls/doors). Saved in the host's profile.
USTRUCT()
struct FXeniaBasePiece
{
	GENERATED_BODY()
	UPROPERTY() uint8 Type = 0;     // XeniaBase::EPiece
	UPROPERTY() int32 X = 0;        // cell, relative to the plot centre
	UPROPERTY() int32 Y = 0;
	UPROPERTY() uint8 Rot = 0;      // 0..3 (edge pieces: which side of the cell)
	UPROPERTY() uint8 Level = 1;
	UPROPERTY() TArray<float> Stored;   // production waiting to be collected, per ore tier
	UPROPERTY() float HP = -1.f;        // -1 = full (raids damage pieces; repairs persist)
	// v0.22 free-form building: placed anywhere on the plot at any angle (X/Y keep the nearest cell for old code)
	UPROPERTY() bool bFree = false;
	UPROPERTY() FVector Loc = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0.f;
};

USTRUCT()
struct FXeniaBaseSave
{
	GENERATED_BODY()
	UPROPERTY() bool bClaimed = false;
	UPROPERTY() FVector Center = FVector::ZeroVector;   // plot centre (core cell), ground height in Z
	UPROPERTY() int32 CoreTier = 0;
	UPROPERTY() TArray<FXeniaBasePiece> Pieces;
	UPROPERTY() int64 LastSeenUnix = 0;   // for offline production
};

struct FXeniaWeapon
{
	const TCHAR* Name;
	const TCHAR* Blurb;
	float Rate;        // shots per second while held
	float Damage;      // per pellet
	int32 Pellets;
	float Spread;      // base cone (degrees)
	float Kick;        // recoil scale
	float CritMult;    // weak-spot multiplier
	float Range;
	// menu stat bars, 0..1
	float BarDamage, BarRate, BarRange, BarControl;
	int32 Mag = 30;        // magazine size
	float Reload = 2.f;    // seconds
	float Zoom = 1.3f;     // aim-down-sights zoom (FOV divisor); 2+ counts as a scope
	// v0.10 arsenal: each gun has its own ammo, reload style and feel
	uint8 Ammo = 0;        // Xenia::EAmmo
	uint8 ReloadStyle = 0; // Xenia::EReload
	float TacReload = 0.f; // magazine guns: reload time when the mag still has a round in it (0 = same as Reload)
	float Blast = 0.f;     // launcher: splash radius (cm)
	float Pitch = 1.f;     // shot sound pitch
	float Vol = 0.5f;      // shot sound volume
	FLinearColor Tracer = FLinearColor(0.25f, 0.95f, 1.0f);
	const TCHAR* Role = TEXT("");
	float AdsSpeed = 1.f;  // v0.11: aim-down-sights speed multiplier (weapon parts); last, so the positional tables stay valid
};

struct FXeniaRegion
{
	const TCHAR* Name;
	const TCHAR* Desc;
	FVector2D Center;  // world XY
	float Radius;
	bool bLocked;
};

namespace Xenia
{
	constexpr const TCHAR* Version = TEXT("0.26.0");   // keep in step with ProjectVersion in Config/DefaultGame.ini (mismatched builds can't join)
	constexpr int32 NumWeapons = 6;
	// v0.10 ammo: physical item types carried in the ammo pouch (drops on death, lootable, craftable)
	enum EAmmo : uint8 { AM_Light, AM_Heavy, AM_Shells, AM_Cells, AM_Rockets, NumAmmo };
	// v0.10 reload styles
	enum EReload : uint8 { RS_Mag, RS_Shell, RS_Bolt, RS_Heat, RS_Single };
	enum EWeaponType : uint8 { W_Rifle, W_Scatter, W_Longshot, W_Wasp, W_Arc, W_Thumper };
	constexpr int32 NumPerks = 4;
	constexpr int32 NumColors = 8;
	constexpr int32 NumRegions = 6;
	constexpr int32 XeniaVaultRegion = 3;   // v0.11: Ashfall Vault (was the locked Glass Flats)
	constexpr int32 Port = 7777;
	// the always-on world: a headless server (true dedicated build, or the game run with -XeniaServer -nullrhi)
	XENIA_API bool IsServerProcess();
	// address the main menu's JOIN XENIA button uses ([/Script/Xenia.Server] Address in DefaultGame.ini, or -XeniaServerAddr=)
	XENIA_API FString ServerAddress();
	// v0.9 only: a hidden second join target if the hostname cannot be reached (not advertised)
	XENIA_API FString ServerAddressFallback();
	constexpr float MapHalf = 14000.f;   // map covers -MapHalf..MapHalf in X and Y
	// ---- open PvP (v0.7): players can hurt each other anywhere except the safe zone around the landing site
	constexpr float SafeZoneRadius = 5000.f;   // v0.23: 50 m around the world spawn (0, 0): the buggies and the first walk are safe (camps start ~70 m out)
	// v0.25.1: the live world has no starting safe zone (Brock: a protected bubble at the start isn't real). The automated
	// test scenes still stage their fights around the old landing bubble, so it stays on only for them.
	XENIA_API bool SafeZoneOn();
	inline bool InSafeZone(const FVector& P) { return SafeZoneOn() && FVector2D(P.X, P.Y).SizeSquared() < SafeZoneRadius * SafeZoneRadius; }

	XENIA_API const FXeniaWeapon& Weapon(int32 I);
	// ---- ammo and tools (v0.6)
	constexpr int32 StartRounds = 120;      // reserve rounds for a brand-new player
	constexpr int32 MaxRounds = 600;
	constexpr int32 AmmoBoxRounds = 60;     // one crafted ammo box
	constexpr float BeamWearPerSec = 0.6f;  // beam condition lost per second of mining (100 = new)
	inline bool IsScoped(const FXeniaWeapon& W) { return W.Zoom >= 2.f; }
	XENIA_API const TCHAR* PerkName(int32 I);
	XENIA_API const TArray<TPair<FString, FString>>& Controls();   // key, what it does (H card + Esc menu)
	XENIA_API FString ObjectiveName(int32 Step);
	// keyed hash over the economy part of a profile (stockpile, carried ore, armory, carried guns, left-out bag)
	XENIA_API FString SealOf(const FXeniaProfileClaim& C);
	constexpr int32 LegacyTierCap = 5000;   // v0.3 profiles have no seal: accepted once, per ore tier capped (flip AcceptLegacy off for release)
	constexpr bool AcceptLegacy = true;
	XENIA_API const TCHAR* PerkBlurb(int32 I);
	XENIA_API FLinearColor SuitColor(int32 I);
	XENIA_API FLinearColor AccentColor(int32 I);
	XENIA_API const TCHAR* SuitName(int32 I);
	XENIA_API const TCHAR* AccentName(int32 I);
	XENIA_API const FXeniaRegion& Region(int32 I);
	XENIA_API FString ModeName(EXeniaMode M);

	// ---- v0.8 real items (hotbar + backpack, stash in the base's Storage Crate)
	enum EItem : uint8 { IT_None, IT_Gun, IT_MedKit, IT_Stim, IT_Shield, IT_Grenade, IT_Cover, IT_Ferrite, IT_Cobaltine, IT_Emberite, IT_Voidstone, IT_AmmoLight, IT_AmmoHeavy, IT_AmmoShells, IT_AmmoCells, IT_AmmoRockets, IT_Smoke, IT_Mine, IT_Turret, IT_Part, IT_Bedroll, IT_Meat, IT_Hide, IT_Shard, IT_Horn, IT_Wood, IT_Stone, IT_Water, IT_Plasma, NumItemKinds };   // new kinds are appended so older saves keep their numbers
	inline bool IsAmmoItem(int32 K) { return K >= IT_AmmoLight && K <= IT_AmmoRockets; }
	inline int32 AmmoOfItem(int32 K) { return IsAmmoItem(K) ? K - IT_AmmoLight : -1; }
	inline int32 ItemOfAmmo(int32 A) { return IT_AmmoLight + FMath::Clamp(A, 0, (int32)NumAmmo - 1); }
	inline bool IsWildItem(int32 K) { return K >= IT_Meat && K <= IT_Horn; }
	inline bool IsToolItem(int32 K) { return K == IT_Plasma; }   // Step 3: the one tool is the plasma tool (bare hands before it)
	inline bool IsCraftableItem(int32 K) { return K >= IT_MedKit && K < NumItemKinds && !IsToolItem(K) && K != IT_Part && K != IT_Wood && K != IT_Stone && !(K >= IT_Ferrite && K <= IT_Voidstone) && !IsWildItem(K); }
	// v0.15: hides, shards and horns are trade goods: they bank at your plot (and ride a rocket) as ore
	inline int32 WildBankTier(int32 K) { return K == IT_Hide ? 0 : (K == IT_Shard ? 1 : (K == IT_Horn ? 2 : -1)); }
	inline int32 WildBankMult(int32 K) { return K == IT_Hide ? 3 : 2; }
	XENIA_API const TCHAR* AmmoName(int32 A);
	XENIA_API int32 PouchCap(int32 A);
	XENIA_API int32 AmmoCraftCount(int32 A);   // rounds per craft
	XENIA_API int32 StarterAmmo(int32 A);
	inline int32 RefineIn(int32 FromTier) { return FromTier >= 2 ? 6 : 5; }   // Refinery: this many of a tier make one of the next
	XENIA_API const TCHAR* ReloadStyleName(int32 S);
	inline bool IsOreItem(int32 K) { return K >= IT_Ferrite && K <= IT_Voidstone; }
	inline int32 OreTierOfItem(int32 K) { return IsOreItem(K) ? K - IT_Ferrite : -1; }
	inline int32 ItemOfOreTier(int32 T) { return IT_Ferrite + FMath::Clamp(T, 0, 3); }
	enum EAttach : uint8 { AT_None, AT_ExtMag, AT_Grip, AT_Scope, NumAttach };
	constexpr int32 HotSlots = 6;
	constexpr int32 BasePack = 4;
	constexpr int32 MaxPack = 10;
	constexpr int32 MaxStash = 60;
	// v0.22: there is no insured slot. Death drops everything you carry; only the base stash is safe.
	constexpr float ProtectSeconds = 3600.f;  // new players: first hour of play
	constexpr float MaxShield = 50.f;
	XENIA_API const TCHAR* ItemName(int32 Kind);
	// ---- Step 3: bare hands first, then the plasma tool, one item that you make weak (Mk I) and upgrade with what you
	// gather (Mk II-IV). It keeps its two arcs (G switches): the cutting arc mines, the fusing arc builds. Each level cuts
	// harder matter (so deeper ore), reaches farther and makes both arcs stronger. The level lives on the item (FXeniaItem::Mk),
	// so a dropped tool keeps it.
	constexpr int32 MaxPlasmaMk = 4;
	struct FTool
	{
		int32 Mk;          // plasma level 1..4, 0 = bare hands
		int32 Tier;        // the hardest matter it breaks (XeniaMatter::ToolTier)
		float Rock;        // x the cutting rate on rock, soil and ore
		float Wood;        // x on wood, brush and plants
		float Reach;       // cutting reach, cm (bare hands: from your head)
		float Hit;         // damage per second to people and creatures
		float Fuse;        // x the fusing arc's rate (cells laid per second)
		float FuseReach;   // fusing arc reach, cm
		bool bPlasma;      // a plasma tool (beam and both arcs)
	};
	XENIA_API const FTool& HandsTool();
	XENIA_API const FTool& PlasmaMk(int32 Mk);            // clamped to 1..MaxPlasmaMk
	XENIA_API const FTool& ToolOfItem(const FXeniaItem* It);   // nothing or a non-tool in hand is bare hands
	inline const FTool& PlasmaTool() { return PlasmaMk(MaxPlasmaMk); }   // bots, solo and the older test scenes
	XENIA_API FString PlasmaName(int32 Mk);                // "Plasma Tool Mk II"
	XENIA_API FXeniaItem MakePlasma(int32 Mk);
	// cost to make Mk I (Mk = 1) or to upgrade Mk-1 to Mk: wood, stone and ore (Ferrite..Voidstone)
	XENIA_API void ToolCost(int32 Mk, int32& Wood, int32& Stone, int32 Ore[4]);
	inline bool ToolNeedsBench(int32 Mk) { return Mk >= 3; }   // Mk I and II by hand anywhere; III and IV at a Workbench
	XENIA_API FString ToolCostText(int32 Mk);
	XENIA_API FString ToolForTier(int32 Tier);   // what it takes to break matter of this tier
	// true in the real game: everyone starts with bare hands. The older automated test scenes were written around the
	// built-in mining beam and a starter gun, so they keep those (like the old landing safe zone was kept for them).
	XENIA_API bool BareHandsStart();
	XENIA_API const TCHAR* ItemBlurb(int32 Kind);
	XENIA_API int32 ItemStack(int32 Kind);
	XENIA_API void ItemCost(int32 Kind, int32 Out[4]);
	XENIA_API FString ItemLabel(const FXeniaItem& It);
	XENIA_API FString ItemTooltip(const FXeniaItem& It);
	XENIA_API FLinearColor ItemColor(const FXeniaItem& It);
	XENIA_API const TCHAR* AttachName(int32 A);
	XENIA_API const TCHAR* AttachBlurb(int32 A);
	XENIA_API void AttachCost(int32 A, int32 Out[4]);
	XENIA_API void RarityUpCost(int32 ToRarity, int32 Out[4]);
	XENIA_API void PackCost(int32 Slots, int32 Out[4]);   // the next +2 backpack slots
	XENIA_API FXeniaItem MakeItem(int32 Kind, int32 Count);
	XENIA_API FXeniaItem MakeGunItem(const FXeniaGun& G);
	XENIA_API FXeniaItem MakeStockGun(int32 Type);
	inline bool IsStockGun(const FXeniaGun& G) { return G.Seed == 0 && G.Rarity == 0; }
	XENIA_API void ApplyAttach(FXeniaWeapon& W, int32 A);
	XENIA_API FString ItemLog(const FXeniaItem& It);   // compact text for the item log

	// ---- v0.11 weapon parts: four slots, two variants each, every one a trade (see docs/loot-run.md)
	enum EPartSlot : uint8 { PS_Barrel, PS_Sight, PS_Mag, PS_Core, NumPartSlots };
	constexpr int32 NumPartCodes = NumPartSlots * 2;   // code = slot * 2 + (variant - 1)
	inline int32 PartOf(uint8 Parts, int32 Slot) { return (Parts >> (Slot * 2)) & 3; }
	inline uint8 WithPart(uint8 Parts, int32 Slot, int32 Variant) { return (uint8)((Parts & ~(3 << (Slot * 2))) | ((Variant & 3) << (Slot * 2))); }
	XENIA_API const TCHAR* PartSlotName(int32 Slot);
	XENIA_API const TCHAR* PartName(int32 Code);
	XENIA_API FString PartTradeoff(int32 Code);       // "+25% range  -15% handling"
	XENIA_API void PartCost(int32 Code, int32 Out[4]);
	XENIA_API void ApplyPart(FXeniaWeapon& W, int32 Code);
	XENIA_API void ApplyParts(FXeniaWeapon& W, uint8 Parts);
	XENIA_API FXeniaItem MakePart(int32 Code);
	inline int32 PartCodeOf(const FXeniaItem& It) { return It.Kind == IT_Part ? FMath::Clamp((int32)It.Gun.Type, 0, NumPartCodes - 1) : -1; }

	// ---- loot
	constexpr int32 NumMakers = 3;
	constexpr int32 NumRarities = 5;
	constexpr int32 NumGunPerks = 5;
	enum EGunPerk : uint8 { GP_Leech, GP_Overcharge, GP_Steady, GP_Swift, GP_Hunter };
	XENIA_API const TCHAR* MakerName(int32 I);
	XENIA_API const TCHAR* MakerBlurb(int32 I);
	XENIA_API const TCHAR* RarityName(int32 I);
	XENIA_API FLinearColor RarityColor(int32 I);
	XENIA_API const TCHAR* GunPerkName(int32 I);
	XENIA_API FString GunPerkBlurb(const FXeniaGun& G);
	XENIA_API float GunPerkStrength(const FXeniaGun& G);   // 0.6 (Common) .. 1.4 (Relic)
	XENIA_API FXeniaWeapon GunStats(const FXeniaGun& G);
	XENIA_API FString GunName(const FXeniaGun& G);          // "Halvorsen Breaker"
	XENIA_API FXeniaGun RollGun(FRandomStream& R, int32 MinRarity, int32 Luck);
	XENIA_API int32 GunScore(const FXeniaGun& G);           // for "is this better" checks

	// ---- Rattler camps (fixed spots so the menu map can show them). The last three are nests deep in the caves.
	constexpr int32 NumSurfaceCamps = 3;
	constexpr int32 NumCamps = 6;
	XENIA_API const TCHAR* CampName(int32 I);
	XENIA_API FVector2D CampSpot(int32 I);
	inline bool CampInCave(int32 I) { return I >= NumSurfaceCamps; }
	XENIA_API FVector CaveNestSpot(int32 I);   // world point ~1 m above the nest floor (cave camps only)

	// ---- ore: the deeper you dig, the rarer the ore
	constexpr int32 NumOreTiers = 4;
	XENIA_API const TCHAR* OreName(int32 T);
	XENIA_API const TCHAR* OreShort(int32 T);
	XENIA_API FLinearColor OreColor(int32 T);
	XENIA_API int32 OreValue(int32 T);          // stockpile value per unit (base / crafting currency)
	XENIA_API float OreNodeHealth(int32 T);
	XENIA_API int32 OreTierForDepth(float DepthCm);
	XENIA_API const TCHAR* OreDepthLabel(int32 T);
	// world XY -> 0..1 map UV (+X is up, +Y is right)
	inline FVector2D MapUV(const FVector& W) { return FVector2D((W.Y + MapHalf) / (2 * MapHalf), (MapHalf - W.X) / (2 * MapHalf)); }
	constexpr float WorldMapHalf = 500000.f;   // v0.14 world map: the whole 10 x 10 km of walkable ground
	inline FVector2D WorldMapUV(const FVector& W) { return FVector2D((W.Y + WorldMapHalf) / (2 * WorldMapHalf), (WorldMapHalf - W.X) / (2 * WorldMapHalf)); }
}
