#include "XeniaTypes.h"

namespace Xenia
{
static const FXeniaWeapon Weapons[NumWeapons] = {
	{ TEXT("VX-9 Rifle"),        TEXT("Full-auto all-rounder. First shot is dead-on; learn the climb."), 9.f, 22.f, 1, 0.f, 1.0f, 2.0f, 20000.f, 0.55f, 0.9f, 0.75f, 0.6f },
	{ TEXT("Breaker Scattergun"), TEXT("Eight pellets. Deletes Rattlers up close, useless far away."),    1.6f, 11.f, 8, 4.5f, 2.2f, 1.5f, 4000.f, 0.95f, 0.25f, 0.2f, 0.55f },
	{ TEXT("Longshot DMR"),       TEXT("Slow and heavy. A weak-spot hit is 2.5x. One-tap if you're good."), 2.2f, 64.f, 1, 0.f, 2.8f, 2.5f, 30000.f, 0.85f, 0.35f, 1.0f, 0.4f },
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
	{ TEXT("Glass Flats"),     TEXT("Coming soon: deep ore and storms."), {-10500, 9000}, 3200.f, true },
	{ TEXT("Spire Canyon"),    TEXT("Coming soon: Rattler camps and the first boss."), {10000, -9500}, 3200.f, true },
	{ TEXT("The Sunken Hive"), TEXT("Coming soon: a raid for 1 or 2 players."), {11000, 10500}, 3000.f, true },
};
const FXeniaRegion& Region(int32 I) { return Regions[FMath::Clamp(I, 0, NumRegions - 1)]; }

FString ModeName(EXeniaMode M)
{
	switch (M)
	{
	case EXeniaMode::Solo: return TEXT("SOLO");
	case EXeniaMode::Coop: return TEXT("CO-OP");
	case EXeniaMode::Duel: return TEXT("1v1 DUEL");
	default: return TEXT("MENU");
	}
}
}
