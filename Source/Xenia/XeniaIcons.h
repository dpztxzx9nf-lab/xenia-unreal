#pragma once
#include "CoreMinimal.h"
#include "XeniaTypes.h"

class UTexture2D;
struct FSlateBrush;

// v0.10 item icons: flat silhouettes drawn by Tools/generators/gen_icons.py, shipped as loose PNGs
// (Content/Xenia/UI/Icons, staged as UFS) and loaded once at runtime. The HUD and menus draw the rarity frame around them.
namespace XeniaIcons
{
	XENIA_API FString NameFor(const FXeniaItem& It);         // "gun_rifle", "ammo_shells", ...
	XENIA_API FString NameForAmmo(int32 A);
	XENIA_API UTexture2D* Get(const FString& Name);           // null on a dedicated server or if the file is missing
	XENIA_API UTexture2D* For(const FXeniaItem& It);
	XENIA_API const FSlateBrush* Brush(const FString& Name);  // null if the icon is missing
	XENIA_API FLinearColor FrameColor(const FXeniaItem& It);  // rarity for guns, the item's own color otherwise
	XENIA_API int32 NumLoaded();
}
