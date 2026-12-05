#pragma once
#include "CoreMinimal.h"

namespace XeniaCaves
{
	// 1 when a point is under a cave ceiling (rock of the matter field over it, a few metres down), else 0
	XENIA_API float CaveFactor(const UWorld* W, const FVector& P);
	// depth (cm) of a point below the terrain surface above it
	XENIA_API float DepthBelowSurface(const UWorld* W, const FVector& P);
	// true when P is in the underground layer (more than 3 m of rock or ground above it)
	inline bool Underground(const UWorld* W, const FVector& P) { return DepthBelowSurface(W, P) > 300.f; }
	// floor under a point that is inside a cave (traces down from just above it)
	XENIA_API bool CaveFloor(const UWorld* W, const FVector& P, FVector& Out);
	// local player only: dim the sky light and fog as you go underground (B = 0 outside .. 1 in a cave)
	XENIA_API void ApplyAmbience(UWorld* W, float B, float Night = 0.f, float Dark = 0.f);   // B: underground blend, Night: Rattler night (raids), Dark: real night
	// v0.11 day and night: 0 day .. 1 full night (a 48-minute day with 14 minutes of night)
	XENIA_API float DarkOf(const UWorld* W);
	// local player only: the air of the biome you stand in (fog colour, thickness x the level fog), eased in by ApplyAmbience
	XENIA_API void SetBiomeAir(const FLinearColor& Tint, float Density);
	extern XENIA_API float ForceDark;   // tests: >= 0 forces the darkness
	constexpr float DayLength = 2880.f, NightLength = 840.f;
}
