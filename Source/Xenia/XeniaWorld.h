#pragma once
#include "CoreMinimal.h"

// Step 1: One unified Minecraft-style procedural planet generator (smooth, non-blocky, layered real matter).
// Everything — terrain elevation, coastlines, oceans, lakes, biomes, strata, 3D caves, and ore veins —
// comes deterministically from seeded noise and geology/climate rules. Zero hand-placed POIs or slices.
enum class EXeniaBiome : uint8
{
	Ocean,
	AshDunes,
	RustBadlands,
	SaltFlats,
	Volcanic,        // was Basalt Highlands: ash land, black cliffs, lava rivers, Emberite
	Swamp,           // was Shale Fen
	CrystalForest,   // was Glass Barrens
	Coast,           // was Bone Isles
	EmberSteppe,     // amber plains, the calm country around town
	GlowJungle,      // epic biomes: giant trees, lights up at night
	FrozenPeaks,     // epic biomes: snow, ice cliffs and ice caves
	MushroomGrove,   // epic biomes: giant mushrooms
	NumBiomes
};

struct FXeniaBiomeInfo
{
	EXeniaBiome Kind;
	const TCHAR* Name;
	const TCHAR* Blurb;
	FLinearColor Palette;  // vertex tint on M_XTerrain (alpha: 1 dry .. 0 wet)
	FLinearColor RockA;
	FLinearColor RockB;
	uint8 SurfaceMat;      // XeniaMatter::EMat
	uint8 SubsoilMat;      // XeniaMatter::EMat
};

struct FXeniaClimate
{
	float Continent = 0.f;  // -1 (deep ocean) .. +1 (highland interior)
	float Temp = 0.f;       // -1 (cold) .. +1 (hot)
	float Moisture = 0.f;   // -1 (arid) .. +1 (wet)
	float Erosion = 0.f;    // -1 (flat pan) .. +1 (rugged peaks/canyons)
	float Weirdness = 0.f;  // -1 .. +1 (exotic crystal/mesas)
};

namespace XeniaWorld
{
	constexpr float WorldHalf = 500000.f;   // 5 km radius: full walkable/diggable world
	constexpr float FarRange = 4000000.f;   // 40 km reference
	constexpr int32 NumBiomes = (int32)EXeniaBiome::NumBiomes;

	XENIA_API void SetSeed(int32 InSeed);
	XENIA_API int32 GetSeed();

	XENIA_API const FXeniaBiomeInfo& BiomeInfo(EXeniaBiome K);
	XENIA_API const FXeniaBiomeInfo& BiomeInfoByIndex(int32 I);

	// Pure seeded 2D / 3D noise
	XENIA_API float Fbm(float X, float Y, int32 Oct = 4);
	XENIA_API float Fbm3(float X, float Y, float Z, int32 Oct = 3);
	XENIA_API float Ridged(float X, float Y, int32 Oct = 4);

	// Climate & biome selection from rules
	XENIA_API FXeniaClimate ClimateAt(float X, float Y);
	XENIA_API void BiomeWeights(float X, float Y, float OutWeights[NumBiomes]);
	XENIA_API EXeniaBiome BiomeAt(float X, float Y);

	// Surface elevation above the sphere datum (cm), surface albedo, and top matter
	XENIA_API float LandHeight(float X, float Y);
	XENIA_API FLinearColor Palette(float X, float Y);
	XENIA_API uint8 GroundMat(float X, float Y);
	XENIA_API FString AreaName(const FVector& P);
	// epic biomes: cliff rock tint, how wild a spot is (0 the calm middle .. 1 the far rim), and lava channels
	XENIA_API FLinearColor CliffColor(float X, float Y);
	XENIA_API float Wildness(float X, float Y);
	XENIA_API bool LavaAt(float X, float Y);
	// the air of a place: fog colour and how thick it is (1 = the plain sky), blended across biome edges
	XENIA_API FLinearColor BiomeAir(float X, float Y, float& OutDensity);
	// how dangerous a biome is by itself, 0 calm (plains, coast) .. 1 (the Cinder Wastes), blended across edges
	XENIA_API float BiomeDanger(float X, float Y);

	// Unified 3D cave density (< 0 = carved cave air), fast solidity check, and layered material + ore-vein evaluation
	XENIA_API float CaveDensityAt(float WX, float WY, float WZ, float SurfaceZ, float SeaZ);
	XENIA_API bool IsSolidProcedural(int32 GZ, float WX, float WY, float WZ, float SurfaceZ, float SeaZ);
	XENIA_API uint8 SampleVoxel(int32 GX, int32 GY, int32 GZ, float WX, float WY, float WZ, float SurfaceZ, float SeaZ, EXeniaBiome Biome, bool bShore);
	// Coarse 3D check whether an underground chunk can intersect a procedural cave surface
	XENIA_API bool ChunkHasCaveSurface(int32 X0, int32 Y0, int32 Z0, int32 ChunkSize, float CellCm, float OX, float OY, float OZ, const float* ColHeights, int32 ColStride, float SeaZ);
}
