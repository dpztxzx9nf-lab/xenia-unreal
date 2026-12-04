#pragma once
#include "CoreMinimal.h"

// v0.13 THE NEW WORLD: the home globe grows to a 64 km radius. Around the untouched landing slice
// (bases, plots, stashes, pads and the vault stay exactly where they were) lie biome regions,
// each with its own shape and signature palette, a southern sea with real coastlines, inland
// pools and far mountains on the horizon. Everything here is pure maths (no actors), so the
// server and every client build the same ground. See docs/planet.md.
enum class EXeniaBiome : uint8 { Rim, AshDunes, RustBadlands, SaltFlats, BasaltHighlands, ShaleFen, GlassBarrens, BoneIsles };

struct FXeniaBiomeSite
{
	const TCHAR* Name;
	const TCHAR* Blurb;
	FVector2D Center;      // cm
	EXeniaBiome Kind;
	FLinearColor Palette;  // vertex tint on the terrain material (alpha: 1 dry .. 0 wet)
	FLinearColor RockA, RockB;
};

namespace XeniaWorld
{
	constexpr float WorldHalf = 500000.f;   // 5 km: the dense walkable, colliding ground
	constexpr float FarRange = 4000000.f;   // 40 km: visual ring out to the horizon
	constexpr float SliceKeep = 13000.f;    // inside this the old landing slice rules
	constexpr float RealHalf = 60000.f;     // v0.23: the real, diggable ground is this square (1.2 km) around the landing
	constexpr int32 NumSites = 9;
	XENIA_API const FXeniaBiomeSite& Site(int32 I);
	// height above the sphere (cm) for land north of the coast, ignoring the sea
	XENIA_API float LandHeight(float X, float Y);
	// the coastline (y, cm) at a given x: straight by the slice, swinging south on the flanks
	XENIA_API float CoastYAt(float X);
	XENIA_API int32 NearestSite(float X, float Y);
	XENIA_API FLinearColor Palette(float X, float Y);
	// v0.24: the surface material for this region (XeniaMatter::EMat)
	XENIA_API uint8 GroundMat(float X, float Y);
	// player-facing area name ("Landing Basin" inside the slice)
	XENIA_API FString AreaName(const FVector& P);
	XENIA_API float Fbm(float X, float Y, int32 Oct);
}
