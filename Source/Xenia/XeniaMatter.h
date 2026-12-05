#pragma once
#include "CoreMinimal.h"
#include "XeniaTypes.h"

// v0.22: one material table for everything — ground, rocks, trees, walls, building pieces, loose objects.
// Weight, strength, burn/melt behaviour and yields live here. Trees give wood, stone gives stone.
namespace XeniaMatter
{
	enum EMat : uint8
	{
		Air = 0,
		Dirt = 1,
		Stone = 2,
		Ferrite = 3,
		Cobaltine = 4,
		Emberite = 5,
		Voidstone = 6,
		Sand = 7,
		Wood = 8,
		Bedrock = 9,
		Water = 10,
		Brush = 11,
		Metal = 12,
		Crystal = 13,
		Snow = 14,      // epic biomes: frozen ground (dug by hand, yields nothing)
		Ice = 15,       // epic biomes: frozen cliffs and ice caves (Mk I, yields nothing)
		Num
	};

	struct FInfo
	{
		const TCHAR* Name;
		int32 HP;              // damage to break one cell (~80 cm)
		float Density;         // relative mass
		bool bSolid;
		bool bDiggable;
		bool bFlammable;
		float BurnSec;         // seconds of fire to consume a cell / object unit
		int32 YieldItem;       // Xenia::EItem, or 0 for none
		int32 YieldCount;
		int32 OreTier;         // 0..3 or -1
		FLinearColor Color;
	};

	XENIA_API const FInfo& Info(uint8 M);
	XENIA_API inline bool IsSolid(uint8 M) { return Info(M).bSolid; }
	XENIA_API inline bool IsDiggable(uint8 M) { return Info(M).bDiggable; }
	XENIA_API inline bool IsFlammable(uint8 M) { return Info(M).bFlammable; }
	XENIA_API inline int32 HP(uint8 M) { return Info(M).HP; }
	XENIA_API inline FLinearColor Color(uint8 M) { return Info(M).Color; }
	XENIA_API uint8 FromObjectKind(uint8 Kind);   // XeniaObj::EKind -> material
	// Step 3: the tool tier (Xenia::FTool::Tier) it takes to break: soil, sand, brush and wood by hand; stone and Ferrite with a
	// Plasma Tool Mk I; Cobaltine and metal with Mk II; Emberite, Voidstone and crystal (the deep strata) with Mk III.
	XENIA_API int32 ToolTier(uint8 M);
}
