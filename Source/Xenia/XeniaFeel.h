#pragma once
#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class UCameraComponent; class UFont;

// v0.6 game-feel pass: the look of the world (light, fog, post), the UI font, and hit sparks. Local only: the headless
// server never calls any of this.
namespace XeniaFeel
{
	XENIA_API class UMaterialInterface* LookMat(const TCHAR* Name);   // v0.13: /Game/Xenia/Materials/<Name> (null if missing)
	XENIA_API void SpawnClouds(class UWorld* W);   // v0.24: engine VolumetricCloud only (client, once per world)
	XENIA_API void ApplyWorldLook(UWorld* W);              // v0.24: Lumen + SkyAtmosphere + fog + one post volume, once per world
	XENIA_API void ApplyCameraPost(UCameraComponent* Cam); // v0.24: motion blur from settings only; the grade lives on the post volume
	XENIA_API void ImpactSparks(UWorld* W, const FVector& At, const FLinearColor& C, float Scale = 1.f);
	XENIA_API FSlateFontInfo MenuFont(int32 Size, bool bBold = true);   // Rajdhani (SIL Open Font License), falls back to the engine font
	XENIA_API UFont* HudFont(UFont* EngineFont, bool bBold = true);    // same face for the canvas HUD, sized to match EngineFont
	XENIA_API bool HasCustomFont();
}
