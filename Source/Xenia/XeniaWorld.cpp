#include "XeniaWorld.h"
#include "XeniaMatter.h"
#include "XeniaPlanet.h"

namespace
{
	int32 WorldSeed = 41771;

	float SeedPhaseX() { return (float)((WorldSeed * 1103515245u + 12345u) & 0xFFFF) * 0.03125f; }
	float SeedPhaseY() { return (float)((WorldSeed * 214013u + 2531011u) & 0xFFFF) * 0.03125f; }
	float SeedPhaseZ() { return (float)((WorldSeed * 1664525u + 1013904223u) & 0xFFFF) * 0.03125f; }

	// Epic biomes (December 5, 2026): each one its own world at a glance. Palette is the ground's vertex tint on
	// M_XTerrain (rgb scaled by 1.5 in the material; alpha 1 dry .. 0 wet), RockA/RockB the cliffs and boulders.
	const FXeniaBiomeInfo Biomes[XeniaWorld::NumBiomes] = {
		{ EXeniaBiome::Ocean,         TEXT("Open Sea"),          TEXT("Deep teal waters and coastal shelves."),                       FLinearColor(0.62f, 0.54f, 0.36f, 0.35f), FLinearColor(0.24f, 0.22f, 0.20f), FLinearColor(0.50f, 0.45f, 0.38f), XeniaMatter::Sand,  XeniaMatter::Stone },
		{ EXeniaBiome::AshDunes,      TEXT("Ash Dunes"),         TEXT("Pale gold dune seas under a low sun."),                        FLinearColor(0.88f, 0.66f, 0.36f, 1.0f),  FLinearColor(0.40f, 0.30f, 0.18f), FLinearColor(0.85f, 0.70f, 0.45f), XeniaMatter::Sand,  XeniaMatter::Sand  },
		{ EXeniaBiome::RustBadlands,  TEXT("Rust Canyons"),      TEXT("Terraced red mesas, iron strata and dry gullies."),            FLinearColor(0.78f, 0.22f, 0.08f, 1.0f),  FLinearColor(0.35f, 0.08f, 0.04f), FLinearColor(0.80f, 0.30f, 0.12f), XeniaMatter::Dirt,  XeniaMatter::Stone },
		{ EXeniaBiome::SaltFlats,     TEXT("Salt Flats"),        TEXT("Blinding mineral pans with exposed crust."),                   FLinearColor(1.38f, 1.38f, 1.35f, 1.0f),  FLinearColor(0.55f, 0.50f, 0.48f), FLinearColor(0.92f, 0.90f, 0.86f), XeniaMatter::Sand,  XeniaMatter::Stone },
		{ EXeniaBiome::Volcanic,      TEXT("Cinder Wastes"),     TEXT("Black ash, basalt cliffs and rivers of molten Emberite."),     FLinearColor(0.08f, 0.07f, 0.075f, 1.0f), FLinearColor(0.03f, 0.025f, 0.03f), FLinearColor(0.16f, 0.09f, 0.08f), XeniaMatter::Stone, XeniaMatter::Stone },
		{ EXeniaBiome::Swamp,         TEXT("Gloom Mire"),        TEXT("Murky green pools, drowned roots and thick fog."),             FLinearColor(0.20f, 0.30f, 0.12f, 0.35f), FLinearColor(0.10f, 0.12f, 0.06f), FLinearColor(0.22f, 0.24f, 0.12f), XeniaMatter::Brush, XeniaMatter::Dirt  },
		{ EXeniaBiome::CrystalForest, TEXT("Crystal Forest"),    TEXT("Groves of glowing cyan crystal on blue-grey stone."),          FLinearColor(0.26f, 0.34f, 0.66f, 0.80f), FLinearColor(0.10f, 0.12f, 0.30f), FLinearColor(0.35f, 0.50f, 0.85f), XeniaMatter::Stone, XeniaMatter::Stone },
		{ EXeniaBiome::Coast,         TEXT("Teal Coast"),        TEXT("White sand, palms and limestone isles in a teal sea."),        FLinearColor(1.10f, 1.00f, 0.78f, 1.0f),  FLinearColor(0.50f, 0.46f, 0.38f), FLinearColor(0.95f, 0.90f, 0.78f), XeniaMatter::Sand,  XeniaMatter::Stone },
		{ EXeniaBiome::EmberSteppe,   TEXT("Amber Plains"),      TEXT("Warm grass plains, brush and lone trees: the calm country."),  FLinearColor(0.82f, 0.58f, 0.20f, 0.9f),  FLinearColor(0.35f, 0.20f, 0.08f), FLinearColor(0.70f, 0.48f, 0.22f), XeniaMatter::Dirt,  XeniaMatter::Dirt  },
		{ EXeniaBiome::GlowJungle,    TEXT("Glowwood Jungle"),   TEXT("Giant trees over a teal floor that lights up at night."),      FLinearColor(0.08f, 0.40f, 0.26f, 0.55f), FLinearColor(0.10f, 0.22f, 0.13f), FLinearColor(0.20f, 0.36f, 0.22f), XeniaMatter::Dirt,  XeniaMatter::Dirt  },
		{ EXeniaBiome::FrozenPeaks,   TEXT("Frostspire Peaks"),  TEXT("Snowfields, blue ice cliffs and ice caves."),                  FLinearColor(1.36f, 1.42f, 1.50f, 1.0f),  FLinearColor(0.50f, 0.68f, 0.86f), FLinearColor(0.78f, 0.90f, 1.00f), XeniaMatter::Snow,  XeniaMatter::Ice   },
		{ EXeniaBiome::MushroomGrove, TEXT("Sporecap Grove"),    TEXT("Violet moss under mushrooms the size of towers."),             FLinearColor(0.44f, 0.22f, 0.52f, 0.7f),  FLinearColor(0.22f, 0.14f, 0.26f), FLinearColor(0.42f, 0.28f, 0.46f), XeniaMatter::Dirt,  XeniaMatter::Dirt  },
	};

	float SStep(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}
}

namespace XeniaWorld
{
void SetSeed(int32 InSeed)
{
	WorldSeed = (InSeed == 0) ? 41771 : InSeed;
}

int32 GetSeed()
{
	return WorldSeed;
}

const FXeniaBiomeInfo& BiomeInfo(EXeniaBiome K)
{
	return Biomes[FMath::Clamp((int32)K, 0, NumBiomes - 1)];
}

const FXeniaBiomeInfo& BiomeInfoByIndex(int32 I)
{
	return Biomes[FMath::Clamp(I, 0, NumBiomes - 1)];
}

float Fbm(float X, float Y, int32 Oct)
{
	const float Px = SeedPhaseX(), Py = SeedPhaseY();
	float Sum = 0.f, Amp = 0.5f, F = 1.f, Norm = 0.f;
	for (int32 o = 0; o < Oct; ++o)
	{
		Sum += Amp * FMath::PerlinNoise2D(FVector2D(X * F + Px + 17.3f * o, Y * F + Py - 9.1f * o));
		Norm += Amp;
		F *= 2.03f;
		Amp *= 0.5f;
	}
	return (Norm > 0.f) ? (Sum / Norm) * 1.45f : 0.f;
}

float Ridged(float X, float Y, int32 Oct)
{
	const float Px = SeedPhaseX() + 43.7f, Py = SeedPhaseY() - 29.3f;
	float Sum = 0.f, Amp = 0.5f, F = 1.f, Norm = 0.f;
	for (int32 o = 0; o < Oct; ++o)
	{
		const float N = 1.f - FMath::Abs(FMath::PerlinNoise2D(FVector2D(X * F + Px + 13.1f * o, Y * F + Py + 7.7f * o)));
		Sum += Amp * N * N;
		Norm += Amp;
		F *= 2.07f;
		Amp *= 0.5f;
	}
	return (Norm > 0.f) ? (Sum / Norm) : 0.f;
}

float Fbm3(float X, float Y, float Z, int32 Oct)
{
	const float Px = SeedPhaseX(), Py = SeedPhaseY(), Pz = SeedPhaseZ();
	float Sum = 0.f, Amp = 0.5f, F = 1.f, Norm = 0.f;
	for (int32 o = 0; o < Oct; ++o)
	{
		Sum += Amp * FMath::PerlinNoise3D(FVector(X * F + Px + 19.1f * o, Y * F + Py - 11.7f * o, Z * F + Pz + 5.3f * o));
		Norm += Amp;
		F *= 2.05f;
		Amp *= 0.5f;
	}
	return (Norm > 0.f) ? (Sum / Norm) * 1.55f : 0.f;
}

FXeniaClimate ClimateAt(float X, float Y)
{
	const float Xm = X * 0.01f;   // metres
	const float Ym = Y * 0.01f;
	// Domain warp so biome borders curve organically
	const float Wx = Xm + 220.f * Fbm(Xm / 800.f + 3.1f, Ym / 800.f - 2.7f, 2);
	const float Wy = Ym + 220.f * Fbm(Ym / 800.f - 6.4f, Xm / 800.f + 4.9f, 2);

	// epic biomes: smaller climate cells than v0.26 (a 5 km world holds a dozen biomes, each a few hundred metres to
	// a kilometre or two across, so a short walk crosses into a different world)
	FXeniaClimate C;
	C.Continent = Fbm(Wx / 1700.f + 11.3f, Wy / 1700.f + 5.7f, 4);
	C.Temp      = Fbm(Wx / 1050.f - 17.1f, Wy / 1050.f + 23.4f, 3);
	C.Moisture  = Fbm(Wx / 950.f + 31.7f, Wy / 950.f - 14.2f, 3);
	C.Erosion   = Fbm(Wx / 900.f - 41.9f, Wy / 900.f - 8.6f, 3);
	C.Weirdness = Fbm(Wx / 1000.f + 53.2f, Wy / 1000.f + 19.8f, 3);
	return C;
}

// epic biomes: the calm middle of the world (where the town grows) out to the wild rim, with a little noise so the
// rings are not circles
float Wildness(float X, float Y)
{
	const float R = FVector2D(X, Y).Size() / WorldHalf;
	return FMath::Clamp(R + 0.18f * Fbm(X * 0.01f / 900.f - 71.3f, Y * 0.01f / 900.f + 37.9f, 2), 0.f, 1.f);
}

// the Cinder Wastes' lava rivers: thin winding bands of one noise field's zero line
static float LavaBand(float Xm, float Ym)
{
	return FMath::Abs(Fbm(Xm / 360.f + 91.7f, Ym / 360.f - 63.1f, 3));
}

static float BiomeTerrainHeight(EXeniaBiome K, float Xm, float Ym, const FXeniaClimate& C)
{
	switch (K)
	{
	case EXeniaBiome::Ocean:
		return -2800.f + 1400.f * Fbm(Xm / 700.f, Ym / 700.f, 3);
	case EXeniaBiome::AshDunes:
	{
		const float Rip = 0.5f + 0.5f * FMath::Sin((Xm * 0.72f + Ym * 0.48f) / 65.f + 2.6f * Fbm(Xm / 260.f, Ym / 260.f, 2));
		return 750.f + 950.f * Rip + 1100.f * Fbm(Xm / 460.f, Ym / 460.f, 3);
	}
	case EXeniaBiome::RustBadlands:
	{
		const float T = (0.55f + Fbm(Xm / 520.f, Ym / 520.f, 4)) * 8.f;
		const float Fl = FMath::FloorToFloat(T), Fr = T - Fl;
		return 1100.f + 1450.f * (FMath::Max(Fl, -0.5f) + SStep(0.74f, 1.f, Fr));
	}
	case EXeniaBiome::SaltFlats:
		return 150.f + 55.f * Fbm(Xm / 180.f, Ym / 180.f, 2);
	case EXeniaBiome::Volcanic:
	{
		// black ridges and cones, with lava rivers cut down into them
		const float R = Ridged(Xm / 700.f, Ym / 700.f, 4);
		const float Cone = FMath::Pow(FMath::Max(0.f, Fbm(Xm / 420.f + 7.f, Ym / 420.f - 3.f, 2)), 2.f);
		const float Cut = 1.f - SStep(0.03f, 0.09f, LavaBand(Xm, Ym));
		return 1600.f + 7500.f * FMath::Pow(FMath::Clamp(R, 0.f, 1.f), 1.8f) + 9000.f * Cone - 1400.f * Cut;
	}
	case EXeniaBiome::Swamp:
		return -60.f + 460.f * Fbm(Xm / 150.f, Ym / 150.f, 3);   // dips below sea level into marsh pools
	case EXeniaBiome::CrystalForest:
		return 1600.f + 6200.f * FMath::Abs(Fbm(Xm / 390.f, Ym / 390.f, 4));
	case EXeniaBiome::Coast:
	{
		const float Peak = Fbm(Xm / 280.f, Ym / 280.f, 4) + 0.18f;
		return -1100.f + 4200.f * FMath::Max(0.f, Peak);
	}
	case EXeniaBiome::GlowJungle:
		// deep green hills and gullies under the canopy
		return 900.f + 2600.f * (0.5f + 0.5f * Fbm(Xm / 380.f, Ym / 380.f, 4)) + 1500.f * Ridged(Xm / 260.f, Ym / 260.f, 2);
	case EXeniaBiome::FrozenPeaks:
	{
		// the tallest ground in the world: sharp ridges and sheer ice cliffs
		const float R = Ridged(Xm / 800.f + 5.f, Ym / 800.f - 9.f, 5);
		return 3000.f + 30000.f * FMath::Pow(FMath::Clamp(R, 0.f, 1.f), 2.2f);
	}
	case EXeniaBiome::MushroomGrove:
		return 700.f + 1100.f * (0.5f + 0.5f * Fbm(Xm / 300.f, Ym / 300.f, 3));
	case EXeniaBiome::EmberSteppe:
	default:
		return 650.f + 1400.f * (0.5f + 0.5f * Fbm(Xm / 480.f, Ym / 480.f, 3)) + 500.f * C.Erosion;
	}
}

void BiomeWeights(float X, float Y, float OutWeights[NumBiomes])
{
	for (int32 i = 0; i < NumBiomes; ++i) OutWeights[i] = 0.f;
	const FXeniaClimate C = ClimateAt(X, Y);
	const float Wild = Wildness(X, Y);

	// Ocean vs coast vs continental land from continentality
	const float OceanW = SStep(-0.08f, -0.28f, C.Continent);
	const float CoastBand = SStep(-0.24f, -0.12f, C.Continent) * (1.f - SStep(-0.06f, 0.04f, C.Continent));   // epic biomes: a beach strip, not a quarter of the world
	const float LandW = SStep(-0.14f, 0.06f, C.Continent);

	OutWeights[(int32)EXeniaBiome::Ocean] = OceanW * (1.f - 0.65f * SStep(0.1f, 0.45f, C.Temp));
	OutWeights[(int32)EXeniaBiome::Coast] = CoastBand * SStep(-0.35f, 0.25f, C.Temp + 0.3f * C.Weirdness);

	if (LandW > 0.001f)
	{
		// Score each land biome softly in climate space (Gaussian affinity). The last column is how wild the biome is:
		// the calm plains, dunes and coast around the middle, the jungle and grove further out, and the frozen peaks,
		// crystal forest and cinder wastes on the wild rim (DESIGN.md: the wildest ones are farther from town).
		struct FTarget { EXeniaBiome B; float T, M, E, W, Wild, Sharp; };
		static const FTarget Targets[] = {
			{ EXeniaBiome::EmberSteppe,   +0.10f, +0.00f, -0.10f, +0.00f, 0.00f, 3.0f },
			{ EXeniaBiome::AshDunes,      +0.50f, -0.50f, -0.10f, -0.10f, 0.20f, 3.6f },
			{ EXeniaBiome::RustBadlands,  +0.30f, -0.30f, +0.50f, +0.10f, 0.35f, 3.6f },
			{ EXeniaBiome::SaltFlats,     +0.40f, -0.60f, -0.60f, -0.30f, 0.30f, 5.0f },
			{ EXeniaBiome::Swamp,         +0.00f, +0.60f, -0.40f, -0.10f, 0.40f, 3.6f },
			{ EXeniaBiome::GlowJungle,    +0.35f, +0.55f, +0.10f, +0.10f, 0.50f, 3.4f },
			{ EXeniaBiome::MushroomGrove, -0.10f, +0.35f, +0.00f, +0.50f, 0.60f, 3.6f },
			{ EXeniaBiome::CrystalForest, -0.30f, -0.10f, +0.20f, +0.60f, 0.75f, 3.6f },
			{ EXeniaBiome::FrozenPeaks,   -0.60f, +0.10f, +0.50f, -0.10f, 0.85f, 3.4f },
			{ EXeniaBiome::Volcanic,      +0.55f, -0.20f, +0.40f, -0.30f, 0.95f, 3.4f },
		};
		float LandSum = 0.f;
		float Raw[NumBiomes] = {};
		for (const FTarget& T : Targets)
		{
			const float D2 = FMath::Square(C.Temp - T.T)
			               + FMath::Square(C.Moisture - T.M)
			               + FMath::Square(C.Erosion - T.E)
			               + FMath::Square(C.Weirdness - T.W)
			               + 2.5f * FMath::Square(Wild - T.Wild);
			const float W = FMath::Exp(-T.Sharp * D2);
			Raw[(int32)T.B] = W;
			LandSum += W;
		}
		if (LandSum > 1e-5f)
		{
			// sharpen the mix so each biome holds its own ground and the borders are a short walk, not a blur
			float Sharp = 0.f;
			for (int32 i = 0; i < NumBiomes; ++i) { Raw[i] = FMath::Pow(Raw[i] / LandSum, 3.f); Sharp += Raw[i]; }
			for (int32 i = 0; i < NumBiomes; ++i) OutWeights[i] += LandW * (Raw[i] / FMath::Max(Sharp, 1e-6f));
		}
	}

	float Total = 0.f;
	for (int32 i = 0; i < NumBiomes; ++i) Total += OutWeights[i];
	if (Total <= 1e-5f)
	{
		OutWeights[(int32)EXeniaBiome::EmberSteppe] = 1.f;
	}
	else
	{
		const float Inv = 1.f / Total;
		for (int32 i = 0; i < NumBiomes; ++i) OutWeights[i] *= Inv;
	}
}

EXeniaBiome BiomeAt(float X, float Y)
{
	float W[NumBiomes];
	BiomeWeights(X, Y, W);
	int32 Best = (int32)EXeniaBiome::EmberSteppe;
	float BestW = -1.f;
	for (int32 i = 0; i < NumBiomes; ++i)
	{
		if (W[i] > BestW) { BestW = W[i]; Best = i; }
	}
	return (EXeniaBiome)Best;
}

float LandHeight(float X, float Y)
{
	const float Xm = X * 0.01f;
	const float Ym = Y * 0.01f;
	const FXeniaClimate C = ClimateAt(X, Y);
	float W[NumBiomes];
	BiomeWeights(X, Y, W);

	float H = 0.f;
	for (int32 i = 0; i < NumBiomes; ++i)
	{
		if (W[i] > 0.002f) H += W[i] * BiomeTerrainHeight((EXeniaBiome)i, Xm, Ym, C);
	}
	// Smooth continental shelf lift so inland plateaus sit solidly above sea level and ocean basins stay submerged
	const float Shelf = 1100.f * SStep(-0.18f, 0.25f, C.Continent) - 900.f * SStep(-0.12f, -0.45f, C.Continent);
	// Fine micro-relief (rocks/ripples) everywhere
	const float Micro = 95.f * Fbm(Xm / 38.f, Ym / 38.f, 2);
	return H + Shelf + Micro;
}

FLinearColor Palette(float X, float Y)
{
	float W[NumBiomes];
	BiomeWeights(X, Y, W);
	FLinearColor C(0, 0, 0, 0);
	for (int32 i = 0; i < NumBiomes; ++i)
	{
		C += Biomes[i].Palette * W[i];
	}
	// lava rivers glow in the cinder wastes
	if (W[(int32)EXeniaBiome::Volcanic] > 0.5f && LavaAt(X, Y)) C = FMath::Lerp(C, FLinearColor(2.2f, 0.55f, 0.08f, 1.f), W[(int32)EXeniaBiome::Volcanic]);
	// M_XTerrain scales vertex rgb by 1.5x
	C.R /= 1.5f;
	C.G /= 1.5f;
	C.B /= 1.5f;
	return C;
}

FLinearColor BiomeAir(float X, float Y, float& OutDensity)
{
	// in EXeniaBiome order: (fog colour, thickness)
	static const FLinearColor Air[NumBiomes] = {
		FLinearColor(0.45f, 0.58f, 0.78f, 1.0f),   // ocean
		FLinearColor(0.72f, 0.60f, 0.44f, 1.2f),   // ash dunes: dusty
		FLinearColor(0.78f, 0.50f, 0.34f, 1.1f),   // rust canyons
		FLinearColor(0.80f, 0.83f, 0.86f, 0.8f),   // salt flats: clear and bright
		FLinearColor(0.60f, 0.24f, 0.12f, 2.4f),   // cinder wastes: red smoke
		FLinearColor(0.38f, 0.47f, 0.30f, 2.8f),   // gloom mire: murky green
		FLinearColor(0.55f, 0.58f, 0.98f, 1.3f),   // crystal forest: violet-blue shimmer
		FLinearColor(0.45f, 0.66f, 0.76f, 0.9f),   // teal coast
		FLinearColor(0.82f, 0.63f, 0.40f, 1.0f),   // amber plains
		FLinearColor(0.28f, 0.62f, 0.50f, 2.0f),   // glowwood jungle: humid teal
		FLinearColor(0.76f, 0.86f, 1.00f, 1.5f),   // frostspire peaks: cold haze
		FLinearColor(0.68f, 0.40f, 0.76f, 1.8f),   // sporecap grove: spore pink
	};
	float W[NumBiomes];
	BiomeWeights(X, Y, W);
	FLinearColor C(0, 0, 0, 0); float Sum = 0.f;
	for (int32 b = 0; b < NumBiomes; ++b) { C += Air[b] * W[b]; Sum += W[b]; }
	if (Sum <= 0.f) { OutDensity = 1.f; return Air[0]; }
	C /= Sum;
	OutDensity = C.A;
	return FLinearColor(C.R, C.G, C.B, 1.f);
}

float BiomeDanger(float X, float Y)
{
	// in EXeniaBiome order: ocean, ash dunes, rust canyons, salt flats, cinder wastes, gloom mire, crystal forest, teal coast,
	// amber plains, glowwood jungle, frostspire peaks, sporecap grove
	static const float Danger[NumBiomes] = { 0.f, 0.2f, 0.25f, 0.1f, 1.f, 0.6f, 0.5f, 0.f, 0.f, 0.6f, 0.8f, 0.5f };
	float W[NumBiomes];
	BiomeWeights(X, Y, W);
	float D = 0.f, Sum = 0.f;
	for (int32 b = 0; b < NumBiomes; ++b) { D += Danger[b] * W[b]; Sum += W[b]; }
	return Sum > 0.f ? D / Sum : 0.f;
}

FLinearColor CliffColor(float X, float Y)
{
	float W[NumBiomes];
	BiomeWeights(X, Y, W);
	FLinearColor C(0, 0, 0, 0);
	for (int32 i = 0; i < NumBiomes; ++i) C += Biomes[i].RockB * W[i];
	C.A = 1.f;
	return C;
}

bool LavaAt(float X, float Y)
{
	return BiomeAt(X, Y) == EXeniaBiome::Volcanic && LavaBand(X * 0.01f, Y * 0.01f) < 0.04f;
}

uint8 GroundMat(float X, float Y)
{
	return BiomeInfo(BiomeAt(X, Y)).SurfaceMat;
}

FString AreaName(const FVector& P)
{
	const EXeniaBiome B = BiomeAt(P.X, P.Y);
	if (B == EXeniaBiome::Ocean) return TEXT("Open Sea");
	return BiomeInfo(B).Name;
}

	float Noise3(float X, float Y, float Z)
	{
		return FMath::PerlinNoise3D(FVector(X + SeedPhaseX(), Y + SeedPhaseY(), Z + SeedPhaseZ())) * 1.55f;
	}

float CaveDensityAt(float WX, float WY, float WZ, float SurfaceZ, float SeaZ)
{
	const float Depth = SurfaceZ - WZ;
	if (Depth <= 50.f) return 1.f;

	// Avoid carving open pockets immediately beneath deep ocean water so seabeds stay watertight
	if (SurfaceZ < SeaZ - 60.f && Depth < 550.f) return 1.f;

	const float Xm = WX * 0.01f;
	const float Ym = WY * 0.01f;
	const float Zm = WZ * 0.01f;

	// 1. Spaghetti / noodle tunnels: intersection of two 3D noise zero-isosurfaces (1 octave each for fast meshing)
	const float N1 = Noise3(Xm / 26.f + 4.2f, Ym / 26.f - 1.9f, Zm / 20.f + 7.1f);
	const float N2 = Noise3(Xm / 26.f - 9.7f, Ym / 26.f + 6.3f, Zm / 20.f - 3.5f);
	const float Tube = (N1 * N1 + N2 * N2) - 0.045f;   // negative inside tunnel
	if (Tube < 0.f && Depth >= 420.f) return Tube;

	// 2. Cheese caverns: larger subterranean chambers deeper down
	const float CavernNoise = Fbm3(Xm / 48.f + 15.f, Ym / 48.f - 11.f, Zm / 32.f + 2.f, 2);
	const float DepthBias = SStep(500.f, 1800.f, Depth);
	const float Cavern = (0.48f - 0.14f * DepthBias) - CavernNoise;   // negative inside cavern

	const float RawCave = FMath::Min(Tube, Cavern);
	if (Depth >= 420.f) return RawCave;

	// Allow natural cave entrances to break through hillsides/slopes where mouth mask is high
	const float MouthMask = FMath::PerlinNoise2D(FVector2D(Xm / 95.f + 21.f + SeedPhaseX(), Ym / 95.f - 13.f + SeedPhaseY())) * 1.45f;
	const float SurfaceFade = SStep(80.f, 420.f, Depth + (MouthMask > 0.26f ? 290.f : 0.f));

	// Mix toward solid (+1) very close to flat plains unless a mouth opens
	return FMath::Lerp(0.5f, RawCave, SurfaceFade);
}

bool IsSolidProcedural(int32 GZ, float WX, float WY, float WZ, float SurfaceZ, float SeaZ)
{
	if (GZ <= 1) return true;
	if (SurfaceZ - WZ < 0.f) return false;
	return CaveDensityAt(WX, WY, WZ, SurfaceZ, SeaZ) >= 0.f;
}

uint8 SampleVoxel(int32 GX, int32 GY, int32 GZ, float WX, float WY, float WZ, float SurfaceZ, float SeaZ, EXeniaBiome Biome, bool bShore)
{
	if (GZ <= 1) return XeniaMatter::Bedrock;
	const float Depth = SurfaceZ - WZ;
	if (Depth < 0.f) return XeniaMatter::Air;

	if (CaveDensityAt(WX, WY, WZ, SurfaceZ, SeaZ) < 0.f) return XeniaMatter::Air;

	const FXeniaBiomeInfo& Info = BiomeInfo(Biome);
	const float Xm = WX * 0.01f;
	const float Ym = WY * 0.01f;
	const float Zm = WZ * 0.01f;
	const bool bFrozen = Biome == EXeniaBiome::FrozenPeaks;

	// Surface & subsoil layers
	if (Depth < 160.f)
	{
		if (!bFrozen && (bShore || SurfaceZ < SeaZ + 110.f)) return XeniaMatter::Sand;
		// Steep rock outcrops expose crystal at the surface in the Crystal Forest
		if (Biome == EXeniaBiome::CrystalForest && Noise3(Xm / 9.f, Ym / 9.f, Zm / 9.f) > 0.42f)
			return XeniaMatter::Crystal;
		// the cinder wastes' lava rivers run over molten Emberite
		if (Biome == EXeniaBiome::Volcanic && LavaBand(Xm, Ym) < 0.04f) return XeniaMatter::Emberite;
		return Info.SurfaceMat;
	}
	// Frostspire Peaks: ice under the snow, all the way down past the shallow caves (the ice caves)
	if (bFrozen && Depth < 1100.f) return XeniaMatter::Ice;
	if (Depth < 440.f)
	{
		// Shallow Ferrite veins in the Rust Canyons and Amber Plains; Emberite near the surface in the cinder wastes
		if (Depth >= 180.f)
		{
			if (Biome == EXeniaBiome::Volcanic && Noise3(Xm / 7.5f + 5.3f, Ym / 7.5f - 2.9f, Zm / 6.0f + 4.1f) > 0.62f) return XeniaMatter::Emberite;
			const float FeBoost = (Biome == EXeniaBiome::RustBadlands || Biome == EXeniaBiome::EmberSteppe) ? 0.06f : 0.f;
			if (Noise3(Xm / 8.5f + 2.1f, Ym / 8.5f - 4.7f, Zm / 6.5f + 1.3f) > 0.50f - FeBoost) return XeniaMatter::Ferrite;
		}
		return (bShore || SurfaceZ < SeaZ + 110.f) ? XeniaMatter::Sand : Info.SubsoilMat;
	}

	// Deep rock strata + lazy 3D ore veins by depth and biome
	if (Depth >= 2000.f)
	{
		const float VoBoost = (Biome == EXeniaBiome::CrystalForest) ? 0.06f : 0.f;
		if (Noise3(Xm / 12.5f - 37.f, Ym / 12.5f - 23.f, Zm / 9.5f - 11.f) > 0.56f - VoBoost)
			return (Biome == EXeniaBiome::CrystalForest && ((GX + GY + GZ) & 1)) ? XeniaMatter::Crystal : XeniaMatter::Voidstone;
	}
	if (Depth >= 1300.f)
	{
		const float EmBoost = (Biome == EXeniaBiome::AshDunes || Biome == EXeniaBiome::EmberSteppe) ? 0.05f : (Biome == EXeniaBiome::Volcanic ? 0.12f : 0.f);
		if (Noise3(Xm / 11.5f + 29.f, Ym / 11.5f + 21.f, Zm / 8.5f + 9.f) > 0.53f - EmBoost) return XeniaMatter::Emberite;
	}
	if (Depth >= 650.f)
	{
		const float CoBoost = (Biome == EXeniaBiome::Volcanic || Biome == EXeniaBiome::Swamp || Biome == EXeniaBiome::FrozenPeaks) ? 0.05f : 0.f;
		if (Noise3(Xm / 10.5f - 17.f, Ym / 10.5f + 13.f, Zm / 8.0f - 5.f) > 0.50f - CoBoost) return XeniaMatter::Cobaltine;
	}
	if (Depth >= 180.f)
	{
		const float FeBoost = (Biome == EXeniaBiome::RustBadlands || Biome == EXeniaBiome::EmberSteppe) ? 0.05f : 0.f;
		if (Noise3(Xm / 9.0f + 11.f, Ym / 9.0f - 7.f, Zm / 7.0f + 3.f) > 0.48f - FeBoost) return XeniaMatter::Ferrite;
	}

	// Occasional crystal pockets in the Crystal Forest's deep rock
	if (Biome == EXeniaBiome::CrystalForest && Depth >= 700.f && Noise3(Xm / 12.5f - 37.f, Ym / 12.5f - 23.f, Zm / 9.5f - 11.f) > 0.46f)
		return XeniaMatter::Crystal;

	return XeniaMatter::Stone;
}

bool ChunkHasCaveSurface(int32 X0, int32 Y0, int32 Z0, int32 ChunkSize, float CellCm, float OX, float OY, float OZ, const float* ColHeights, int32 ColStride, float SeaZ)
{
	// Probe a 5x5x5 lattice across the full chunk (0..ChunkSize) to detect any open 3D cave pocket quickly.
	const int32 Step = FMath::Max(1, ChunkSize / 4);
	for (int32 lz = 0; lz <= ChunkSize; lz += Step)
	{
		const int32 GZ = Z0 + lz;
		if (GZ <= 1) continue;
		const float WZ = OZ + (GZ + 0.5f) * CellCm;
		for (int32 ly = 0; ly <= ChunkSize; ly += Step)
		{
			const int32 Cy = FMath::Min(ly, ColStride - 1);
			for (int32 lx = 0; lx <= ChunkSize; lx += Step)
			{
				const float Surf = ColHeights[FMath::Min(lx, ColStride - 1) + ColStride * Cy];
				if (WZ > Surf + CellCm * 2.f) continue;
				const float WX = OX + (X0 + lx + 0.5f) * CellCm;
				const float WY = OY + (Y0 + ly + 0.5f) * CellCm;
				if (CaveDensityAt(WX, WY, WZ, Surf, SeaZ) < 0.14f) return true;
			}
		}
	}
	return false;
}
}
