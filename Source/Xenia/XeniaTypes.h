#pragma once
#include "CoreMinimal.h"
#include "XeniaTypes.generated.h"

UENUM()
enum class EXeniaMode : uint8 { Menu, Solo, Coop, Duel };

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
	constexpr int32 NumWeapons = 3;
	constexpr int32 NumPerks = 4;
	constexpr int32 NumColors = 8;
	constexpr int32 NumRegions = 6;
	constexpr int32 Port = 7777;
	constexpr float MapHalf = 14000.f;   // map covers -MapHalf..MapHalf in X and Y

	XENIA_API const FXeniaWeapon& Weapon(int32 I);
	XENIA_API const TCHAR* PerkName(int32 I);
	XENIA_API const TCHAR* PerkBlurb(int32 I);
	XENIA_API FLinearColor SuitColor(int32 I);
	XENIA_API FLinearColor AccentColor(int32 I);
	XENIA_API const TCHAR* SuitName(int32 I);
	XENIA_API const TCHAR* AccentName(int32 I);
	XENIA_API const FXeniaRegion& Region(int32 I);
	XENIA_API FString ModeName(EXeniaMode M);
	// world XY -> 0..1 map UV (+X is up, +Y is right)
	inline FVector2D MapUV(const FVector& W) { return FVector2D((W.Y + MapHalf) / (2 * MapHalf), (MapHalf - W.X) / (2 * MapHalf)); }
}
