#include "XeniaMatter.h"
#include "XeniaObjects.h"

namespace
{
	const XeniaMatter::FInfo MatterTable[XeniaMatter::Num] = {
		// name            hp    dens  solid  dig    flam   burn  yield              n  ore  color
		{ TEXT("Air"),      0,   0.00f, false, false, false, 0.f,  0,                 0, -1, FLinearColor(0, 0, 0, 0) },
		{ TEXT("Dirt"),    80,   1.20f, true,  true,  false, 0.f,  Xenia::IT_Stone,   1, -1, FLinearColor(0.42f, 0.28f, 0.16f) },
		{ TEXT("Stone"),  160,   2.40f, true,  true,  false, 0.f,  Xenia::IT_Stone,   1, -1, FLinearColor(0.40f, 0.33f, 0.28f) },
		{ TEXT("Ferrite"),200,   3.20f, true,  true,  false, 0.f,  Xenia::IT_Ferrite, 1,  0, Xenia::OreColor(0) },
		{ TEXT("Cobaltine"),280, 3.40f, true,  true,  false, 0.f,  Xenia::IT_Cobaltine,1, 1, Xenia::OreColor(1) },
		{ TEXT("Emberite"),360,  3.10f, true,  true,  false, 0.f,  Xenia::IT_Emberite, 1,  2, Xenia::OreColor(2) },
		{ TEXT("Voidstone"),450, 3.80f, true,  true,  false, 0.f,  Xenia::IT_Voidstone,1,  3, Xenia::OreColor(3) },
		{ TEXT("Sand"),    50,   1.40f, true,  true,  false, 0.f,  Xenia::IT_Stone,   1, -1, FLinearColor(0.82f, 0.64f, 0.38f) },
		{ TEXT("Wood"),    90,   0.70f, true,  true,  true,  6.f,  Xenia::IT_Wood,    1, -1, FLinearColor(0.55f, 0.32f, 0.14f) },
		{ TEXT("Bedrock"),  0,   4.00f, true,  false, false, 0.f,  0,                 0, -1, FLinearColor(0.08f, 0.07f, 0.09f) },
		{ TEXT("Water"),    0,   1.00f, false, false, false, 0.f,  0,                 0, -1, FLinearColor(0.05f, 0.35f, 0.42f, 0.6f) },
		{ TEXT("Brush"),   40,   0.25f, true,  true,  true,  3.f,  Xenia::IT_Wood,    1, -1, FLinearColor(0.95f, 0.45f, 0.12f) },
		{ TEXT("Metal"),  320,   4.20f, true,  true,  false, 0.f,  Xenia::IT_Cobaltine,1,  1, FLinearColor(0.60f, 0.62f, 0.66f) },
		{ TEXT("Crystal"),300,   2.80f, true,  true,  false, 0.f,  Xenia::IT_Voidstone,1,  3, FLinearColor(0.30f, 0.90f, 1.00f) },
		{ TEXT("Snow"),    30,   0.50f, true,  true,  false, 0.f,  0,                 0, -1, FLinearColor(0.92f, 0.96f, 1.00f) },
		{ TEXT("Ice"),    120,   0.92f, true,  true,  false, 0.f,  0,                 0, -1, FLinearColor(0.55f, 0.80f, 0.95f) },
	};
}

const XeniaMatter::FInfo& XeniaMatter::Info(uint8 M)
{
	return MatterTable[FMath::Clamp((int32)M, 0, (int32)Num - 1)];
}

uint8 XeniaMatter::FromObjectKind(uint8 Kind)
{
	switch (Kind)
	{
	case XeniaObj::K_Plant: return Brush;
	case XeniaObj::K_Tree: return Wood;
	case XeniaObj::K_Crystal:
	case XeniaObj::K_Trim: return Crystal;
	case XeniaObj::K_Metal: return Metal;
	case XeniaObj::K_Stone:
	case XeniaObj::K_Rock:
	case XeniaObj::K_Bluff: return Stone;
	default: return Stone;
	}
}

int32 XeniaMatter::ToolTier(uint8 M)
{
	switch (M)
	{
	case Stone: case Ferrite: case Ice: return 1;
	case Cobaltine: case Metal: return 2;
	case Emberite: case Voidstone: case Crystal: return 3;
	default: return 0;   // dirt, sand, brush, wood, snow
	}
}
