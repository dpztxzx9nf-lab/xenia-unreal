#pragma once
#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class UCameraComponent; class UFont;

// v0.6 game-feel pass: the look of the world (light, fog, post), the UI font, and hit sparks. Local only: the headless
// server never calls any of this.
namespace XeniaFeel
{
	XENIA_API class UMaterialInterface* LookMat(const TCHAR* Name);   // v0.13: /Game/Xenia/Materials/<Name> (null if missing)
	XENIA_API void SpawnClouds(class UWorld* W);   // v0.14: big comic clouds (client only, once per world)
	XENIA_API void ApplyWorldLook(UWorld* W);              // sun, sky and fog tuning, once per world (before cave ambience reads its base values)
	XENIA_API void ApplyCameraPost(UCameraComponent* Cam); // the player camera's grade: bloom, vignette, contrast, no motion blur
	XENIA_API void ImpactSparks(UWorld* W, const FVector& At, const FLinearColor& C, float Scale = 1.f);
	XENIA_API FSlateFontInfo MenuFont(int32 Size, bool bBold = true);   // Rajdhani (SIL Open Font License), falls back to the engine font
	XENIA_API UFont* HudFont(UFont* EngineFont, bool bBold = true);    // same face for the canvas HUD, sized to match EngineFont
	XENIA_API bool HasCustomFont();
}
