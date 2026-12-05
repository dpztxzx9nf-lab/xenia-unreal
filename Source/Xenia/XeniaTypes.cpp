#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "Misc/SecureHash.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "CoreGlobals.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "HAL/FileManager.h"

void Xenia::TestFileLog(const FString& Line)
{
	static FString Path; static bool bInit = false;
	if (!bInit) { bInit = true; FParse::Value(FCommandLine::Get(), TEXT("XeniaTestLog="), Path); }
	if (Path.IsEmpty()) return;
	FFileHelper::SaveStringToFile(FDateTime::Now().ToString(TEXT("%H:%M:%S ")) + Line + LINE_TERMINATOR, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

namespace Xenia
{
// v0.10 arsenal: six guns, one job each (docs/arsenal.md). Positional fields: see FXeniaWeapon.
static const FXeniaWeapon Weapons[NumWeapons] = {
	{ TEXT("VX-9 Rifle"),          TEXT("Full-auto all-rounder. First shot is dead-on; learn the climb."),            9.f,  22.f, 1, 0.f,  1.0f,  2.0f, 20000.f, 0.55f, 0.9f,  0.75f, 0.6f,  30, 1.9f, 1.35f,
	  AM_Light,   RS_Mag,    1.4f,  0.f,   1.0f,  0.45f, FLinearColor(0.25f, 0.95f, 1.0f), TEXT("Mid-range all-rounder") },
	{ TEXT("Breaker Scattergun"),  TEXT("Eight pellets. Deletes Rattlers up close. Loads shell by shell: fire to stop loading."), 1.6f, 11.f, 8, 4.5f, 2.2f, 1.5f, 4000.f, 0.95f, 0.25f, 0.2f, 0.55f, 6, 0.5f, 1.2f,
	  AM_Shells,  RS_Shell,  0.f,   0.f,   0.8f,  0.7f,  FLinearColor(1.0f, 0.6f, 0.2f),   TEXT("Close-range burst") },
	{ TEXT("Longshot Bolt Rifle"), TEXT("One heavy round, then work the bolt. A weak-spot hit is 2.5x and drops anyone."), 0.9f, 92.f, 1, 0.f, 3.2f, 2.5f, 32000.f, 1.0f, 0.15f, 1.0f, 0.35f, 5, 2.8f, 3.0f,
	  AM_Heavy,   RS_Bolt,   0.f,   0.f,   0.6f,  0.75f, FLinearColor(1.0f, 0.97f, 0.9f),  TEXT("Long-range pick") },
	{ TEXT("Wasp SMG"),            TEXT("Very fast, light kick, short reach. Made for hip-fire in caves and tight fights."), 14.f, 12.f, 1, 1.4f, 0.55f, 1.6f, 9000.f, 0.35f, 1.0f, 0.35f, 0.8f, 40, 1.6f, 1.15f,
	  AM_Light,   RS_Mag,    1.15f, 0.f,   1.35f, 0.35f, FLinearColor(0.75f, 1.0f, 0.3f),  TEXT("Close-range sprayer") },
	{ TEXT("Arc Caster"),          TEXT("Energy bolts with no recoil. Builds heat instead of using a magazine: let it cool or press reload to vent."), 6.f, 21.f, 1, 0.f, 0.4f, 1.8f, 12000.f, 0.5f, 0.6f, 0.5f, 0.95f, 24, 2.2f, 1.4f,
	  AM_Cells,   RS_Heat,   1.2f,  0.f,   1.8f,  0.4f,  FLinearColor(0.75f, 0.4f, 1.0f),  TEXT("Steady laser, overheats") },
	{ TEXT("Thumper Launcher"),    TEXT("Hand-loads one rocket at a time. Big splash: breaks up Rattler packs."), 0.8f, 110.f, 1, 0.f, 4.0f, 1.0f, 6000.f, 1.0f, 0.1f, 0.45f, 0.3f, 1, 2.4f, 1.2f,
	  AM_Rockets, RS_Single, 0.f,   380.f, 0.45f, 0.9f,  FLinearColor(1.0f, 0.3f, 0.15f),  TEXT("Splash damage, slow") },
};
const FXeniaWeapon& Weapon(int32 I) { return Weapons[FMath::Clamp(I, 0, NumWeapons - 1)]; }

static const TCHAR* Perks[NumPerks] = { TEXT("Tough"), TEXT("Runner"), TEXT("Prospector"), TEXT("Medic") };
static const TCHAR* PerkBlurbs[NumPerks] = {
	TEXT("+25 max health."),
	TEXT("+12% move and sprint speed."),
	TEXT("Mining beam 60% faster, +1 ore per cracked node."),
	TEXT("Healing starts sooner and runs twice as fast."),
};
const TCHAR* PerkName(int32 I) { return Perks[FMath::Clamp(I, 0, NumPerks - 1)]; }
const TCHAR* PerkBlurb(int32 I) { return PerkBlurbs[FMath::Clamp(I, 0, NumPerks - 1)]; }

static const FLinearColor Suits[NumColors] = {
	{0.02f, 0.30f, 0.36f}, {0.45f, 0.03f, 0.04f}, {0.60f, 0.38f, 0.04f}, {0.20f, 0.06f, 0.42f},
	{0.12f, 0.40f, 0.04f}, {0.30f, 0.55f, 0.70f}, {0.05f, 0.05f, 0.06f}, {0.70f, 0.20f, 0.06f} };
static const TCHAR* SuitNames[NumColors] = { TEXT("Teal"), TEXT("Crimson"), TEXT("Gold"), TEXT("Violet"), TEXT("Lime"), TEXT("Ice"), TEXT("Graphite"), TEXT("Sunset") };
static const FLinearColor Accents[NumColors] = {
	{0.42f, 0.44f, 0.50f}, {0.03f, 0.03f, 0.035f}, {0.80f, 0.80f, 0.78f}, {0.55f, 0.40f, 0.10f},
	{0.45f, 0.18f, 0.08f}, {0.03f, 0.06f, 0.20f}, {0.62f, 0.55f, 0.42f}, {0.60f, 0.25f, 0.32f} };
static const TCHAR* AccentNames[NumColors] = { TEXT("Steel"), TEXT("Black"), TEXT("White"), TEXT("Brass"), TEXT("Copper"), TEXT("Navy"), TEXT("Bone"), TEXT("Rose") };
FLinearColor SuitColor(int32 I) { return Suits[FMath::Clamp(I, 0, NumColors - 1)]; }
FLinearColor AccentColor(int32 I) { return Accents[FMath::Clamp(I, 0, NumColors - 1)]; }
const TCHAR* SuitName(int32 I) { return SuitNames[FMath::Clamp(I, 0, NumColors - 1)]; }
const TCHAR* AccentName(int32 I) { return AccentNames[FMath::Clamp(I, 0, NumColors - 1)]; }

static const FXeniaRegion Regions[NumRegions] = {
	{ TEXT("Landing Basin"),   TEXT("Your drop zone. Ore crystals ring the basin."), {0, 0}, 2600.f, false },
	{ TEXT("Rattler Burrows"), TEXT("Packs roam the dunes. Bring a friend or a Scattergun."), {5200, 2400}, 3000.f, false },
	{ TEXT("Crystal Shelf"),   TEXT("Rich ore under the mesas."), {-4600, -3200}, 2600.f, false },
	{ TEXT("Ashfall Vault"),   TEXT("A buried vault: the best loot on the planet, a secret way in, and a hidden way home."), {-10500, 9000}, 3200.f, false },
	{ TEXT("Spire Canyon"),    TEXT("Coming soon: the first boss, the Rattler Matriarch."), {10000, -9500}, 3200.f, true },
	{ TEXT("The Sunken Hive"), TEXT("Coming soon: a raid for 1 or 2 players."), {11000, 10500}, 3000.f, true },
};
const FXeniaRegion& Region(int32 I) { return Regions[FMath::Clamp(I, 0, NumRegions - 1)]; }

FString ModeName(EXeniaMode M)
{
	switch (M)
	{
	case EXeniaMode::Solo: return TEXT("TEST RANGE");
	case EXeniaMode::Coop: return TEXT("XENIA");
	default: return TEXT("MENU");
	}
}

// ---------------------------------------------------------------- loot
static const TCHAR* Makers[NumMakers] = { TEXT("Halvorsen"), TEXT("Scrapwright"), TEXT("Choirworks") };
static const TCHAR* MakerBlurbs[NumMakers] = {
	TEXT("Heavy industrial. Hits like a truck, kicks like one."),
	TEXT("Salvaged and fast. Sprays a lot, never stops."),
	TEXT("Tuned crystal optics. Weak spots sing."),
};
const TCHAR* MakerName(int32 I) { return Makers[FMath::Clamp(I, 0, NumMakers - 1)]; }
const TCHAR* MakerBlurb(int32 I) { return MakerBlurbs[FMath::Clamp(I, 0, NumMakers - 1)]; }

static const TCHAR* Rarities[NumRarities] = { TEXT("Common"), TEXT("Uncommon"), TEXT("Rare"), TEXT("Epic"), TEXT("Legendary") };
static const FLinearColor RarityCols[NumRarities] = { {0.85f, 0.87f, 0.9f}, {0.25f, 0.95f, 0.3f}, {0.2f, 0.55f, 1.f}, {0.72f, 0.3f, 1.f}, {1.f, 0.55f, 0.08f} };
const TCHAR* RarityName(int32 I) { return Rarities[FMath::Clamp(I, 0, NumRarities - 1)]; }
FLinearColor RarityColor(int32 I) { return RarityCols[FMath::Clamp(I, 0, NumRarities - 1)]; }

static const TCHAR* GunPerks[NumGunPerks] = { TEXT("Leech"), TEXT("Overcharge"), TEXT("Steady"), TEXT("Swift"), TEXT("Hunter") };
const TCHAR* GunPerkName(int32 I) { return GunPerks[FMath::Clamp(I, 0, NumGunPerks - 1)]; }
float GunPerkStrength(const FXeniaGun& G) { return 0.6f + 0.2f * FMath::Clamp<int32>(G.Rarity, 0, NumRarities - 1); }
FString GunPerkBlurb(const FXeniaGun& G)
{
	const float F = GunPerkStrength(G);
	switch (G.Perk)
	{
	case GP_Leech: return FString::Printf(TEXT("Heals you for %.0f%% of the damage you deal."), 6.f * F);
	case GP_Overcharge: return FString::Printf(TEXT("Every 5th shot hits for %.1fx."), 1.5f + 0.5f * F);
	case GP_Steady: return FString::Printf(TEXT("%.0f%% less recoil."), 40.f * F);
	case GP_Swift: return FString::Printf(TEXT("+%.0f%% move speed while equipped."), 10.f * F);
	default: return FString::Printf(TEXT("+%.0f%% damage to camp Alphas."), 35.f * F);
	}
}

static const TCHAR* TypeShort[NumWeapons] = { TEXT("VX Rifle"), TEXT("Breaker"), TEXT("Longshot"), TEXT("Wasp"), TEXT("Arc Caster"), TEXT("Thumper") };
FString GunName(const FXeniaGun& G) { return FString::Printf(TEXT("%s %s"), MakerName(G.Maker), TypeShort[FMath::Clamp<int32>(G.Type, 0, NumWeapons - 1)]); }

FXeniaWeapon GunStats(const FXeniaGun& G)
{
	FXeniaWeapon W = Weapon(G.Type);
	static const float RarityDmg[NumRarities] = { 1.f, 1.08f, 1.16f, 1.26f, 1.4f };
	FRandomStream S(G.Seed);
	const float Jit = 0.96f + 0.08f * S.FRand();   // small per-gun variation
	switch (G.Maker)
	{
	case 0: W.Damage *= 1.25f; W.Rate *= 0.82f; W.Kick *= 1.3f; W.Mag = W.Mag <= 1 ? W.Mag : FMath::Max(2, FMath::RoundToInt(W.Mag * 0.8f)); W.Reload *= 1.1f; break;   // Halvorsen: heavy, small mag
	case 1: W.Damage *= 0.85f; W.Rate *= 1.3f; W.Spread += 0.6f; W.Kick *= 0.8f; W.Mag = W.Mag <= 1 ? W.Mag : FMath::RoundToInt(W.Mag * 1.4f); W.Reload *= 0.9f; break; // Scrapwright: drum mags
	default: W.CritMult += 0.6f; W.Spread *= 0.5f; W.Rate *= 0.92f; W.Kick *= 0.85f; W.Zoom += 0.3f; break;                                      // Choirworks: better optics
	}
	// rarer guns carry a bit more and reload a bit faster
	const int32 Rr = FMath::Clamp<int32>(G.Rarity, 0, NumRarities - 1);
	if (W.Mag > 1) W.Mag = FMath::Max(2, FMath::RoundToInt(W.Mag * (1.f + 0.08f * Rr)));
	W.Reload *= 1.f - 0.05f * Rr; W.TacReload *= 1.f - 0.05f * Rr;
	W.Damage *= RarityDmg[FMath::Clamp<int32>(G.Rarity, 0, NumRarities - 1)] * Jit;
	if (G.Perk == GP_Steady) W.Kick *= FMath::Max(0.3f, 1.f - 0.4f * GunPerkStrength(G));
	W.BarDamage = FMath::Clamp(W.BarDamage * W.Damage / Weapon(G.Type).Damage, 0.05f, 1.f);
	W.BarRate = FMath::Clamp(W.BarRate * W.Rate / Weapon(G.Type).Rate, 0.05f, 1.f);
	W.BarControl = FMath::Clamp(W.BarControl / FMath::Max(0.3f, W.Kick / Weapon(G.Type).Kick), 0.05f, 1.f);
	return W;
}

FXeniaGun RollGun(FRandomStream& R, int32 MinRarity, int32 Luck)
{
	FXeniaGun G;
	G.Seed = R.RandHelper(0x7fffffff);
	G.Maker = R.RandHelper(NumMakers);
	G.Type = R.RandHelper(NumWeapons);
	G.Perk = R.RandHelper(NumGunPerks);
	static const int32 W[NumRarities] = { 50, 28, 14, 6, 2 };
	int32 Roll = R.RandHelper(100), Rar = 0;
	for (int32 Acc = 0; Rar < NumRarities - 1; ++Rar) { Acc += W[Rar]; if (Roll < Acc) break; }
	for (int32 i = 0; i < Luck; ++i) if (R.FRand() < 0.35f) ++Rar;   // co-op bonus and big kills push rarity up
	G.Rarity = FMath::Clamp(FMath::Max(Rar, MinRarity), 0, NumRarities - 1);
	return G;
}

int32 GunScore(const FXeniaGun& G) { return G.Rarity * 100 + (G.Seed % 50); }

// ---------------------------------------------------------------- camps
static const TCHAR* Camps[NumCamps] = { TEXT("Burrow Camp"), TEXT("Shelf Camp"), TEXT("Dune Camp"), TEXT("Hollow Nest"), TEXT("Warren Nest"), TEXT("Throat Nest") };
static const FVector2D CampSpots[NumSurfaceCamps] = { {6400.f, 3300.f}, {-5600.f, -4300.f}, {1500.f, -6800.f} };
const TCHAR* CampName(int32 I) { return Camps[FMath::Clamp(I, 0, NumCamps - 1)]; }
FVector CaveNestSpot(int32 I) { (void)I; return FVector::ZeroVector; }
FVector2D CampSpot(int32 I) { return CampInCave(I) ? FVector2D(CaveNestSpot(I)) : CampSpots[FMath::Clamp(I, 0, NumSurfaceCamps - 1)]; }

// ---------------------------------------------------------------- ore tiers
static const TCHAR* OreNames[NumOreTiers] = { TEXT("Ferrite"), TEXT("Cobaltine"), TEXT("Emberite"), TEXT("Voidstone") };
static const TCHAR* OreShorts[NumOreTiers] = { TEXT("FE"), TEXT("CO"), TEXT("EM"), TEXT("VO") };
static const TCHAR* OreDepths[NumOreTiers] = { TEXT("surface"), TEXT("shallow caves"), TEXT("deep caves"), TEXT("the deepest pockets") };
const TCHAR* OreName(int32 T) { return OreNames[FMath::Clamp(T, 0, NumOreTiers - 1)]; }
const TCHAR* OreShort(int32 T) { return OreShorts[FMath::Clamp(T, 0, NumOreTiers - 1)]; }
const TCHAR* OreDepthLabel(int32 T) { return OreDepths[FMath::Clamp(T, 0, NumOreTiers - 1)]; }
FLinearColor OreColor(int32 T)
{
	static const FLinearColor C[NumOreTiers] = { {0.1f, 0.9f, 1.f}, {0.15f, 0.35f, 1.f}, {1.f, 0.42f, 0.05f}, {0.7f, 0.15f, 1.f} };
	return C[FMath::Clamp(T, 0, NumOreTiers - 1)];
}
int32 OreValue(int32 T) { static const int32 V[NumOreTiers] = { 1, 3, 8, 20 }; return V[FMath::Clamp(T, 0, NumOreTiers - 1)]; }
float OreNodeHealth(int32 T) { static const float V[NumOreTiers] = { 300.f, 420.f, 560.f, 750.f }; return V[FMath::Clamp(T, 0, NumOreTiers - 1)]; }
int32 OreTierForDepth(float DepthCm) { return DepthCm < 400.f ? 0 : DepthCm < 1300.f ? 1 : DepthCm < 2300.f ? 2 : 3; }
}

const TArray<TPair<FString, FString>>& Xenia::Controls()
{
	// rebuilt only when the player rebinds a key
	static TArray<TPair<FString, FString>> C; static uint32 Ver = 0;
	if (Ver == XeniaSettings::KeysVersion() && C.Num()) return C;   // (the ADS mode bumps KeysVersion too)
	Ver = XeniaSettings::KeysVersion();
	namespace XS = XeniaSettings;
	C = {
		{ TEXT("WASD"), TEXT("move") }, { TEXT("Mouse"), TEXT("aim / look") }, { XS::KeyLabel(XS::Jump), TEXT("jump") }, { XS::KeyLabel(XS::Sprint), TEXT("sprint") },
		{ TEXT("Left click"), TEXT("shoot (also chips ore)") }, { TEXT("Right click"), XS::AdsToggle() ? TEXT("aim down sights (toggle)") : TEXT("aim down sights (hold)") },
		{ XS::KeyLabel(XS::Reload), TEXT("reload (rounds: loot Rattlers, craft at a Gear Bench)") }, { XS::KeyLabel(XS::Beam), TEXT("mining beam; repairs your base pieces; harvests an animal you shot") },
		{ TEXT("1-6 / Wheel"), TEXT("hotbar: pick a gun, heal or gadget (click uses heals and gadgets)") }, { TEXT("Tab"), TEXT("inventory: backpack, Storage Crate, Gear Bench, players") },
		{ TEXT("M"), TEXT("map: camps, caves, your loot capsule (press again for the whole world)") },
		{ XS::KeyLabel(XS::Build), TEXT("build mode (first click claims a plot)") }, { TEXT("Wheel / Q"), FString::Printf(TEXT("(build mode) pick a piece      %s  rotate      %s  remove"), *XS::KeyLabel(XS::Rotate), *XS::KeyLabel(XS::Remove)) },
		{ XS::KeyLabel(XS::Interact), TEXT("use: stations, Dune Buggies, base menu on your plot") },
		{ TEXT("In a buggy"), FString::Printf(TEXT("WASD drive, %s handbrake, %s get out"), *XS::KeyLabel(XS::Jump), *XS::KeyLabel(XS::Interact)) },
		{ XS::KeyLabel(XS::Help), TEXT("this controls card") }, { TEXT("Esc"), TEXT("menu (loadout, settings, main menu, quit)") },
		{ TEXT("Controller"), TEXT("RT shoot, LT aim, X reload, RB beam, A jump, L3 sprint, Y interact, Start menu") },
	};
	return C;
}

FString Xenia::ObjectiveName(int32 Step)
{
	switch (Step)
	{
	case 0: return TEXT("Mine ore");
	case 1: return TEXT("Clear a Rattler camp");
	case 2: return TEXT("Claim a plot");
	case 3: return TEXT("Build defenses");
	case 4: return TEXT("Survive a Rattler night");
	default: return TEXT("Done");
	}
}

// Keyed hash (SHA-1 over key + canonical text). It stops hand-edited saves and naive modified clients; it is a deterrent,
// not proof against someone who extracts the key from the game (see docs/epic-early-access.md).
FString Xenia::SealOf(const FXeniaProfileClaim& C)
{
	auto Ints = [](FString& Out, const TArray<int32>& A) { Out += TEXT("["); for (int32 i = 0; i < 4; ++i) Out += FString::Printf(TEXT("%d,"), A.IsValidIndex(i) ? A[i] : 0); Out += TEXT("]"); };
	auto Guns = [](FString& Out, const TArray<FXeniaGun>& A)
	{
		Out += FString::Printf(TEXT("{%d:"), A.Num());
		for (const FXeniaGun& G : A) Out += FString::Printf(TEXT("%d.%d.%d.%d.%d;"), G.Seed, (int32)G.Maker, (int32)G.Type, (int32)G.Rarity, (int32)G.Perk);
		Out += TEXT("}");
	};
	FString T = TEXT("xenia-seal-v1|");
	Ints(T, C.Stock); Ints(T, C.Carried); Ints(T, C.BagOre);
	Guns(T, C.Armory); Guns(T, C.CarriedGuns); Guns(T, C.BagGuns);
	T += TEXT("|k9f3Qz7vXe1LmT0rUa5NwB2yHc8Dj4Vp");
	FTCHARToUTF8 U(*T);
	uint8 H[20];
	FSHA1::HashBuffer(U.Get(), (uint64)U.Length(), H);
	return BytesToHex(H, 20);
}

bool Xenia::IsServerProcess()
{
	static int32 Cached = -1;
	if (Cached < 0) Cached = (IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("XeniaServer"))) ? 1 : 0;
	return Cached == 1;
}

FString Xenia::ServerAddress()
{
	FString A;
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaServerAddr="), A) && !A.IsEmpty()) return A;
	if (GConfig && GConfig->GetString(TEXT("/Script/Xenia.Server"), TEXT("Address"), A, GGameIni) && !A.IsEmpty()) return A;
	return TEXT("xenia.thinkcore.io:7777");
}

FString Xenia::ServerAddressFallback()
{
	// assembled so the public tree does not contain the raw join address (v0.9 only)
	return FString::Printf(TEXT("%d.%d.%d.%d:%d"), 2, 31, 65, 115, Port);
}

// ------------------------------------------------------------------ v0.8 real items
const TCHAR* Xenia::ItemName(int32 K)
{
	static const TCHAR* N[NumItemKinds] = { TEXT("Empty"), TEXT("Gun"), TEXT("Med Kit"), TEXT("Stim"), TEXT("Shield Cell"), TEXT("Grenade"), TEXT("Deployable Cover"), TEXT("Ferrite"), TEXT("Cobaltine"), TEXT("Emberite"), TEXT("Voidstone"),
		TEXT("Light Ammo"), TEXT("Heavy Ammo"), TEXT("Shells"), TEXT("Energy Cells"), TEXT("Rockets"), TEXT("Smoke Grenade"), TEXT("Tripwire Mine"), TEXT("Sentry Turret"), TEXT("Weapon Part"), TEXT("Sleeping Bag"), TEXT("Raw Meat"), TEXT("Hide"), TEXT("Glass Shard"), TEXT("Stalkhorn Horn"), TEXT("Wood"), TEXT("Stone"), TEXT("Water Flask"), TEXT("Plasma Tool") };
	return N[FMath::Clamp(K, 0, NumItemKinds - 1)];
}

const TCHAR* Xenia::ItemBlurb(int32 K)
{
	switch (K)
	{
	case IT_MedKit: return TEXT("Heals 60 over 3 s (hold still-ish). Stacks to 3.");
	case IT_Stim: return TEXT("Instant +25 health and a burst of speed. Stacks to 5.");
	case IT_Shield: return TEXT("+25 shield (max 50) over 1.5 s. Shields soak damage first. Stacks to 4.");
	case IT_Grenade: return TEXT("Throw: explodes after 2 s, hurts Rattlers (and players outside the safe zone). Stacks to 4.");
	case IT_Cover: return TEXT("Drops a 3 m wall in front of you for 90 s. Stops bullets and acid. Stacks to 2.");
	case IT_Gun: return TEXT("A real gun: it drops if you go down.");
	case IT_Ferrite: case IT_Cobaltine: case IT_Emberite: case IT_Voidstone:
		return TEXT("Mined from the ground. Banks automatically when you walk onto your plot, or store it in a crate. Stacks to 50.");
	case IT_AmmoLight: return TEXT("For the VX-9 Rifle and the Wasp SMG. Goes in your ammo pouch; drops if you go down.");
	case IT_AmmoHeavy: return TEXT("For the Longshot Bolt Rifle. Goes in your ammo pouch; drops if you go down.");
	case IT_AmmoShells: return TEXT("For the Breaker Scattergun. Goes in your ammo pouch; drops if you go down.");
	case IT_AmmoCells: return TEXT("Powers the Arc Caster: one cell every 24 bolts. Goes in your ammo pouch; drops if you go down.");
	case IT_AmmoRockets: return TEXT("For the Thumper Launcher. Goes in your ammo pouch; drops if you go down.");
	case IT_Smoke: return TEXT("Throw: a thick grey cloud 12 m wide for 14 s. Nobody sees through it, turrets included. Stacks to 3.");
	case IT_Mine: return TEXT("Place on the ground: arms after 3 s, then blows when anyone else walks within 2.5 m (it clicks first). Stacks to 3.");
	case IT_Turret: return TEXT("Place it: a sentry that shoots anyone else in sight within 25 m for 75 s. Loud and easy to spot. Stacks to 1.");
	case IT_Part: return TEXT("A weapon part. Fit it to a gun at the Weapon bench; every part is a trade.");
	case IT_Bedroll: return TEXT("Place it out in the world: when you go down you can come back here instead of at your base. One per player; others can shoot it to pieces.");
	case IT_Meat: return TEXT("From a hunted animal. Eat it (click) for +20 health. Stacks to 5.");
	case IT_Hide: return TEXT("A tough animal hide. Banks at your plot as 3 Ferrite each (or ride a rocket home). Stacks to 10.");
	case IT_Shard: return TEXT("A crystal shard off a Glassback's back. Banks at your plot as 2 Cobaltine each. Stacks to 10.");
	case IT_Horn: return TEXT("A Stalkhorn's horn: proof you hunted the hunter. Banks at your plot as 2 Emberite each. Stacks to 5.");
	case IT_Wood: return TEXT("Wood from a tree, brush or timber. Used to build and it burns. Stacks to 50.");
	case IT_Stone: return TEXT("Stone dug from the ground or broken from rock. Stacks to 50.");
	case IT_Water: return TEXT("Throw: splashes water 4 m wide and puts fires out. Stacks to 4.");
	case IT_Plasma: return TEXT("Hold E to use it. G switches the tight cutting arc (mines) and the soft fusing arc (lays mined stone or Ferrite into place). Upgrade it with what you gather: each Mk cuts harder rock, reaches farther and fuses faster. It drops with everything else when you die.");
	default: return TEXT("");
	}
}

int32 Xenia::ItemStack(int32 K)
{
	switch (K) { case IT_MedKit: return 3; case IT_Stim: return 5; case IT_Shield: return 4; case IT_Grenade: return 4; case IT_Cover: return 2; case IT_Smoke: return 3; case IT_Mine: return 3; case IT_Turret: return 1; case IT_Part: return 1; case IT_Bedroll: return 1; case IT_Meat: return 5; case IT_Hide: return 10; case IT_Shard: return 10; case IT_Horn: return 5; case IT_Water: return 4; case IT_Wood: case IT_Stone: case IT_Ferrite: case IT_Cobaltine: case IT_Emberite: case IT_Voidstone: return 50;
	case IT_AmmoLight: return 120; case IT_AmmoHeavy: return 30; case IT_AmmoShells: return 32; case IT_AmmoCells: return 12; case IT_AmmoRockets: return 6; default: return 1; }
}

void Xenia::ItemCost(int32 K, int32 Out[4])
{
	static const int32 C[NumItemKinds][4] = { {0,0,0,0}, {20,0,0,0}, {14,3,0,0}, {8,2,0,0}, {10,4,0,0}, {12,3,0,0}, {18,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0},
		{6,0,0,0}, {6,3,0,0}, {8,1,0,0}, {4,2,1,0}, {10,4,2,0}, {10,2,0,0}, {16,6,1,0}, {30,14,6,0}, {0,0,0,0}, {30,8,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {3,0,0,0}, {0,0,0,0} };   // plasma tool: ToolCost
	const int32 i = FMath::Clamp(K, 0, NumItemKinds - 1);
	for (int32 t = 0; t < 4; ++t) Out[t] = C[i][t];
}

FString Xenia::ItemLabel(const FXeniaItem& It)
{
	if (It.IsEmpty()) return TEXT("");
	if (It.Kind == IT_Gun)
	{
		FString N = IsStockGun(It.Gun) ? FString(Weapon(It.Gun.Type).Name) : FString::Printf(TEXT("%s %s"), RarityName(It.Gun.Rarity), *GunName(It.Gun));
		if (It.Attach) N += FString::Printf(TEXT(" + %s"), AttachName(It.Attach));
		int32 NP = 0; for (int32 s = 0; s < NumPartSlots; ++s) NP += PartOf(It.Parts, s) ? 1 : 0;
		if (NP) N += FString::Printf(TEXT(" [%d part%s]"), NP, NP > 1 ? TEXT("s") : TEXT(""));
		return N;
	}
	if (It.Kind == IT_Part) return PartName(PartCodeOf(It));
	if (It.Kind == IT_Plasma) return PlasmaName(It.Mk);
	return It.Count > 1 ? FString::Printf(TEXT("%s x%d"), ItemName(It.Kind), It.Count) : FString(ItemName(It.Kind));
}

FString Xenia::ItemTooltip(const FXeniaItem& It)
{
	if (It.IsEmpty()) return TEXT("");
	FString S = ItemLabel(It);
	if (It.Kind == IT_Gun)
	{
		const FXeniaWeapon& W = GunStats(It.Gun);
		S += FString::Printf(TEXT("\n%s\n%s\nDamage %.0f   Rate %.1f/s   %s %d\n%s %.1fs   Range %.0f m\nAmmo: %s"),
			W.Role, W.Blurb, W.Damage * W.Pellets, W.Rate, W.ReloadStyle == RS_Heat ? TEXT("Heat") : TEXT("Mag"), W.Mag,
			ReloadStyleName(W.ReloadStyle), W.ReloadStyle == RS_Shell ? W.Reload : W.Reload, W.Range / 100.f, AmmoName(W.Ammo));
		if (It.Attach) S += FString::Printf(TEXT("\nAttachment: %s"), AttachName(It.Attach));
		for (int32 s = 0; s < NumPartSlots; ++s) if (const int32 V = PartOf(It.Parts, s)) S += FString::Printf(TEXT("\n%s: %s (%s)"), PartSlotName(s), PartName(s * 2 + V - 1), *PartTradeoff(s * 2 + V - 1));
	}
	else
	{
		S += TEXT("\n");
		S += ItemBlurb(It.Kind);
		if (ItemStack(It.Kind) > 1) S += FString::Printf(TEXT("\nStack %d / %d"), It.Count, ItemStack(It.Kind));
	}
	return S;
}

FLinearColor Xenia::ItemColor(const FXeniaItem& It)
{
	switch (It.Kind)
	{
	case IT_Gun: return IsStockGun(It.Gun) ? FLinearColor(0.85f, 0.88f, 0.92f) : RarityColor(It.Gun.Rarity);
	case IT_MedKit: return FLinearColor(0.35f, 1.f, 0.45f);
	case IT_Stim: return FLinearColor(1.f, 0.85f, 0.25f);
	case IT_Shield: return FLinearColor(0.3f, 0.65f, 1.f);
	case IT_Grenade: return FLinearColor(1.f, 0.45f, 0.2f);
	case IT_Cover: return FLinearColor(0.75f, 0.75f, 0.8f);
	case IT_Ferrite: case IT_Cobaltine: case IT_Emberite: case IT_Voidstone: return OreColor(OreTierOfItem(It.Kind));
	case IT_AmmoLight: return FLinearColor(1.f, 0.85f, 0.4f);
	case IT_AmmoHeavy: return FLinearColor(0.45f, 0.95f, 0.75f);
	case IT_AmmoShells: return FLinearColor(1.f, 0.4f, 0.3f);
	case IT_AmmoCells: return FLinearColor(0.75f, 0.45f, 1.f);
	case IT_AmmoRockets: return FLinearColor(1.f, 0.55f, 0.2f);
	case IT_Smoke: return FLinearColor(0.7f, 0.72f, 0.75f);
	case IT_Mine: return FLinearColor(1.f, 0.3f, 0.25f);
	case IT_Turret: return FLinearColor(0.95f, 0.75f, 0.3f);
	case IT_Part: return FLinearColor(0.55f, 0.9f, 1.f);
	case IT_Bedroll: return FLinearColor(0.6f, 0.75f, 0.45f);
	case IT_Meat: return FLinearColor(1.f, 0.42f, 0.38f);
	case IT_Hide: return FLinearColor(0.85f, 0.62f, 0.38f);
	case IT_Shard: return FLinearColor(0.35f, 0.95f, 1.f);
	case IT_Horn: return FLinearColor(0.95f, 0.88f, 0.7f);
	case IT_Wood: return FLinearColor(0.55f, 0.32f, 0.14f);
	case IT_Stone: return FLinearColor(0.45f, 0.42f, 0.38f);
	case IT_Water: return FLinearColor(0.3f, 0.65f, 1.f);
	case IT_Plasma: return FLinearColor(0.35f, 0.9f, 1.f);
	default: return FLinearColor(1, 1, 1, 0.3f);
	}
}

const TCHAR* Xenia::AttachName(int32 A) { static const TCHAR* N[] = { TEXT("none"), TEXT("Extended Mag"), TEXT("Steady Grip"), TEXT("Long Scope") }; return N[FMath::Clamp(A, 0, NumAttach - 1)]; }
const TCHAR* Xenia::AttachBlurb(int32 A) { static const TCHAR* N[] = { TEXT(""), TEXT("+50% magazine"), TEXT("-30% recoil and spread"), TEXT("2.2x zoom when aiming") }; return N[FMath::Clamp(A, 0, NumAttach - 1)]; }
void Xenia::AttachCost(int32 A, int32 Out[4]) { static const int32 C[NumAttach][4] = { {0,0,0,0}, {30,10,0,0}, {25,12,0,0}, {20,8,4,0} }; const int32 i = FMath::Clamp(A, 0, NumAttach - 1); for (int32 t = 0; t < 4; ++t) Out[t] = C[i][t]; }
void Xenia::RarityUpCost(int32 To, int32 Out[4]) { static const int32 C[5][4] = { {0,0,0,0}, {30,8,0,0}, {40,25,6,0}, {0,50,25,5}, {0,80,60,25} }; const int32 i = FMath::Clamp(To, 1, 4); for (int32 t = 0; t < 4; ++t) Out[t] = C[i][t]; }
void Xenia::PackCost(int32 Slots, int32 Out[4]) { const int32 Step = FMath::Max(0, (Slots - BasePack) / 2); Out[0] = 40 + 30 * Step; Out[1] = 10 + 15 * Step; Out[2] = Step >= 2 ? 10 * (Step - 1) : 0; Out[3] = 0; }

FXeniaItem Xenia::MakeItem(int32 Kind, int32 Count) { FXeniaItem It; It.Kind = (uint8)FMath::Clamp(Kind, 0, NumItemKinds - 1); It.Count = FMath::Clamp(Count, 0, ItemStack(Kind)); return It; }
FXeniaItem Xenia::MakeGunItem(const FXeniaGun& G) { FXeniaItem It; It.Kind = IT_Gun; It.Count = 1; It.Gun = G; It.Mag = 0; return It; }
FXeniaItem Xenia::MakeStockGun(int32 Type) { FXeniaGun G; G.Type = (uint8)FMath::Clamp(Type, 0, NumWeapons - 1); return MakeGunItem(G); }

void Xenia::ApplyAttach(FXeniaWeapon& W, int32 A)
{
	switch (A)
	{
	case AT_ExtMag: W.Mag = FMath::CeilToInt(W.Mag * 1.5f); break;
	case AT_Grip: W.Kick *= 0.7f; W.Spread *= 0.7f; break;
	case AT_Scope: W.Zoom = FMath::Max(W.Zoom, 2.2f); break;
	default: break;
	}
}

FString Xenia::ItemLog(const FXeniaItem& It)
{
	if (It.IsEmpty()) return TEXT("-");
	if (It.Kind == IT_Gun) return FString::Printf(TEXT("gun#%d(t%d r%d m%d s%d a%d mag%d)"), It.Uid, It.Gun.Type, It.Gun.Rarity, It.Gun.Maker, It.Gun.Seed, It.Attach, It.Mag);
	return FString::Printf(TEXT("%s#%d x%d"), ItemName(It.Kind), It.Uid, It.Count);
}

// ------------------------------------------------------------------ v0.10 ammo
const TCHAR* Xenia::AmmoName(int32 A) { return ItemName(ItemOfAmmo(A)); }
int32 Xenia::PouchCap(int32 A) { static const int32 C[NumAmmo] = { 360, 60, 64, 24, 8 }; return C[FMath::Clamp(A, 0, (int32)NumAmmo - 1)]; }
int32 Xenia::AmmoCraftCount(int32 A) { static const int32 C[NumAmmo] = { 40, 10, 8, 3, 1 }; return C[FMath::Clamp(A, 0, (int32)NumAmmo - 1)]; }
int32 Xenia::StarterAmmo(int32 A) { static const int32 C[NumAmmo] = { 120, 15, 16, 4, 2 }; return C[FMath::Clamp(A, 0, (int32)NumAmmo - 1)]; }
const TCHAR* Xenia::ReloadStyleName(int32 S)
{
	switch (S) { case RS_Shell: return TEXT("Per shell"); case RS_Bolt: return TEXT("Bolt reload"); case RS_Heat: return TEXT("Vent"); case RS_Single: return TEXT("Hand-load"); default: return TEXT("Reload"); }
}

// ------------------------------------------------------------------ v0.11 weapon parts
const TCHAR* Xenia::PartSlotName(int32 Slot) { static const TCHAR* N[NumPartSlots] = { TEXT("Barrel"), TEXT("Sight"), TEXT("Mag"), TEXT("Core") }; return N[FMath::Clamp(Slot, 0, NumPartSlots - 1)]; }
const TCHAR* Xenia::PartName(int32 C)
{
	static const TCHAR* N[NumPartCodes] = { TEXT("Long Barrel"), TEXT("Short Barrel"), TEXT("Red Dot Sight"), TEXT("4x Scope"), TEXT("Drum Mag"), TEXT("Quick Mag"), TEXT("Overclock Core"), TEXT("Stabilizer Core") };
	return N[FMath::Clamp(C, 0, NumPartCodes - 1)];
}
FString Xenia::PartTradeoff(int32 C)
{
	switch (FMath::Clamp(C, 0, NumPartCodes - 1))
	{
	case 0: return TEXT("+30% range, -20% spread / -20% aim speed");
	case 1: return TEXT("+25% aim speed, +10% fire rate / -30% range, +20% spread");
	case 2: return TEXT("+35% aim speed, -15% spread when aimed / zoom 1.2x only");
	case 3: return TEXT("3.5x zoom / -40% aim speed, +25% hip spread");
	case 4: return TEXT("+60% magazine / +35% reload time, -10% aim speed");
	case 5: return TEXT("-35% reload time / -25% magazine");
	case 6: return TEXT("+20% fire rate / +40% recoil, +15% spread");
	default: return TEXT("-40% recoil, -25% spread / -15% fire rate");
	}
}
void Xenia::PartCost(int32 C, int32 Out[4])
{
	static const int32 K[NumPartCodes][4] = { {24,10,2,0}, {20,8,0,0}, {18,8,0,0}, {22,12,4,0}, {26,10,2,0}, {22,10,2,0}, {10,16,8,2}, {14,14,6,0} };
	const int32 i = FMath::Clamp(C, 0, NumPartCodes - 1);
	for (int32 t = 0; t < 4; ++t) Out[t] = K[i][t];
}
void Xenia::ApplyPart(FXeniaWeapon& W, int32 C)
{
	switch (C)
	{
	case 0: W.Range *= 1.3f; W.Spread *= 0.8f; W.AdsSpeed *= 0.8f; break;
	case 1: W.AdsSpeed *= 1.25f; W.Rate *= 1.1f; W.Range *= 0.7f; W.Spread *= 1.2f; break;
	case 2: W.AdsSpeed *= 1.35f; W.Spread *= 0.85f; W.Zoom = FMath::Min(W.Zoom, 1.2f); break;
	case 3: W.Zoom = 3.5f; W.AdsSpeed *= 0.6f; W.Spread *= 1.25f; break;
	case 4: W.Mag = FMath::Max(W.Mag + 1, FMath::CeilToInt(W.Mag * 1.6f)); W.Reload *= 1.35f; W.TacReload *= 1.35f; W.AdsSpeed *= 0.9f; break;
	case 5: W.Reload *= 0.65f; W.TacReload *= 0.65f; W.Mag = FMath::Max(1, FMath::FloorToInt(W.Mag * 0.75f)); break;
	case 6: W.Rate *= 1.2f; W.Kick *= 1.4f; W.Spread *= 1.15f; break;
	case 7: W.Kick *= 0.6f; W.Spread *= 0.75f; W.Rate *= 0.85f; break;
	default: break;
	}
}
void Xenia::ApplyParts(FXeniaWeapon& W, uint8 Parts)
{
	for (int32 s = 0; s < NumPartSlots; ++s) if (const int32 V = PartOf(Parts, s)) ApplyPart(W, s * 2 + V - 1);
}
FXeniaItem Xenia::MakePart(int32 C) { FXeniaItem It; It.Kind = IT_Part; It.Count = 1; It.Gun.Type = (uint8)FMath::Clamp(C, 0, NumPartCodes - 1); return It; }

bool Xenia::SafeZoneOn()
{
	return false;   // No starting safe zone in the rebuilt procedural world.
}

// ---- Step 3: bare hands, then the plasma tool Mk I..IV
namespace
{
	//                           mk tier  rock   wood   reach    hit   fuse  fuse reach plasma
	const Xenia::FTool GHands = { 0, 0, 0.35f, 0.30f,  280.f, 22.f, 0.f,    0.f, false };
	const Xenia::FTool GPlasma[Xenia::MaxPlasmaMk] = {
		{ 1, 1, 0.45f, 0.45f,  900.f, 10.f, 0.40f, 450.f, true },    // Mk I: stone and Ferrite, close in
		{ 2, 2, 0.65f, 0.65f, 1400.f, 14.f, 0.60f, 600.f, true },    // Mk II: Cobaltine and metal
		{ 3, 3, 0.85f, 0.85f, 1800.f, 17.f, 0.80f, 750.f, true },    // Mk III: the deep Emberite, Voidstone and crystal
		{ 4, 3, 1.00f, 1.00f, 2200.f, 20.f, 1.00f, 900.f, true } };  // Mk IV: the full tool (the old built-in beam)
	const TCHAR* GRoman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV") };
}
const Xenia::FTool& Xenia::HandsTool() { return GHands; }
const Xenia::FTool& Xenia::PlasmaMk(int32 Mk) { return GPlasma[FMath::Clamp(Mk, 1, MaxPlasmaMk) - 1]; }
const Xenia::FTool& Xenia::ToolOfItem(const FXeniaItem* It) { return It && !It->IsEmpty() && It->Kind == IT_Plasma ? PlasmaMk(It->Mk) : GHands; }
FString Xenia::PlasmaName(int32 Mk) { return FString::Printf(TEXT("Plasma Tool Mk %s"), GRoman[FMath::Clamp(Mk, 1, MaxPlasmaMk) - 1]); }
FXeniaItem Xenia::MakePlasma(int32 Mk) { FXeniaItem It = MakeItem(IT_Plasma, 1); It.Mk = (uint8)FMath::Clamp(Mk, 1, MaxPlasmaMk); return It; }
FString Xenia::ToolForTier(int32 T)
{
	if (T <= 0) return TEXT("bare hands");
	for (int32 m = 1; m <= MaxPlasmaMk; ++m) if (PlasmaMk(m).Tier >= T) return PlasmaName(m);
	return PlasmaName(MaxPlasmaMk);
}
void Xenia::ToolCost(int32 Mk, int32& Wood, int32& Stone, int32 Ore[4])
{
	Wood = 0; Stone = 0; Ore[0] = Ore[1] = Ore[2] = Ore[3] = 0;
	switch (Mk)
	{
	case 1: Wood = 6; Stone = 8; break;                    // what bare hands gather: brush, branches, dug soil
	case 2: Stone = 4; Ore[0] = 10; break;                 // Ferrite, which Mk I cuts
	case 3: Ore[0] = 8; Ore[1] = 12; break;                // Cobaltine, which Mk II cuts
	case 4: Ore[1] = 6; Ore[2] = 10; Ore[3] = 6; break;    // Emberite and Voidstone from the deep strata, which Mk III cuts
	default: break;
	}
}
FString Xenia::ToolCostText(int32 Mk)
{
	int32 W, S, O[4]; ToolCost(Mk, W, S, O);
	FString T;
	auto Add = [&](int32 N, const TCHAR* Name) { if (N > 0) T += FString::Printf(TEXT("%s%d %s"), T.IsEmpty() ? TEXT("") : TEXT(", "), N, Name); };
	Add(W, TEXT("Wood")); Add(S, TEXT("Stone"));
	for (int32 t = 0; t < 4; ++t) Add(O[t], ItemName(ItemOfOreTier(t)));
	return T;
}
bool Xenia::BareHandsStart()
{
	static int32 Cached = -1;
	if (Cached < 0)
	{
		// any of the older automated scenes (-Xenia...Test, ...Verify, ...Shots, ...Demo, ...Tour, ...Bench) keeps the built-in
		// beam and starter gun they were written for; the tools test and real play start bare-handed
		Cached = 1;
		TArray<FString> Tok; FString(FCommandLine::Get()).ParseIntoArrayWS(Tok);
		for (FString T : Tok)
		{
			T.RemoveFromStart(TEXT("-"));
			if (!T.StartsWith(TEXT("Xenia")) || T.Contains(TEXT("=")) || T.Equals(TEXT("XeniaToolsTest"))) continue;   // not -XeniaProfile=Test
			for (const TCHAR* E : { TEXT("Test"), TEXT("Verify"), TEXT("Shots"), TEXT("Demo"), TEXT("Tour"), TEXT("Bench") }) if (T.EndsWith(E)) Cached = 0;
		}
	}
	return Cached == 1;
}
