#include "XeniaWorld.h"
#include "XeniaPlanet.h"

namespace XeniaWorld
{
static const FXeniaBiomeSite Sites[NumSites] = {
	{ TEXT("Landing Rim"),      TEXT("The old basin wall. Everything you built is inside."), {0, 0},              EXeniaBiome::Rim,             FLinearColor(0.95f, 0.9f, 0.84f, 1.f), FLinearColor(0.1f, 0.095f, 0.09f), FLinearColor(0.34f, 0.32f, 0.3f) },
	{ TEXT("Ash Dunes"),        TEXT("Grey dune seas under a low sun."),                     {-20000, 190000},    EXeniaBiome::AshDunes,        FLinearColor(0.7f, 0.7f, 0.72f, 1.f),  FLinearColor(0.12f, 0.12f, 0.13f), FLinearColor(0.4f, 0.4f, 0.42f) },
	{ TEXT("Rust Badlands"),    TEXT("Terraced red mesas and dry gullies."),                 {210000, 140000},    EXeniaBiome::RustBadlands,    FLinearColor(0.95f, 0.55f, 0.38f, 1.f), FLinearColor(0.22f, 0.09f, 0.05f), FLinearColor(0.55f, 0.3f, 0.18f) },
	{ TEXT("Salt Flats"),       TEXT("A white, dead-flat pan. Nowhere to hide."),            {290000, -90000},    EXeniaBiome::SaltFlats,       FLinearColor(1.45f, 1.45f, 1.42f, 1.f),      FLinearColor(0.5f, 0.5f, 0.5f), FLinearColor(0.8f, 0.8f, 0.78f) },
	{ TEXT("Basalt Highlands"), TEXT("Black ridges and peaks you can see from the landing."), {-200000, 220000}, EXeniaBiome::BasaltHighlands, FLinearColor(0.36f, 0.37f, 0.4f, 1.f),  FLinearColor(0.04f, 0.04f, 0.045f), FLinearColor(0.18f, 0.18f, 0.2f) },
	{ TEXT("Shale Fen"),        TEXT("Low olive marsh with black pools."),                   {-280000, -60000},   EXeniaBiome::ShaleFen,        FLinearColor(0.58f, 0.62f, 0.46f, 0.6f), FLinearColor(0.08f, 0.09f, 0.06f), FLinearColor(0.3f, 0.32f, 0.22f) },
	{ TEXT("Glass Barrens"),    TEXT("Blue-black glassy hills far to the north."),           {60000, 400000},     EXeniaBiome::GlassBarrens,    FLinearColor(0.32f, 0.36f, 0.46f, 0.75f), FLinearColor(0.05f, 0.06f, 0.09f), FLinearColor(0.2f, 0.24f, 0.32f) },
	{ TEXT("Bone Isles"),       TEXT("Pale islands out across the southern sea."),           {40000, -260000},    EXeniaBiome::BoneIsles,       FLinearColor(0.88f, 0.84f, 0.74f, 1.f), FLinearColor(0.3f, 0.28f, 0.24f), FLinearColor(0.7f, 0.66f, 0.58f) },
	{ TEXT("Ember Steppe"),     TEXT("Burnt orange grassless plains to the north-east."),    {330000, 330000},    EXeniaBiome::AshDunes,        FLinearColor(0.85f, 0.62f, 0.45f, 1.f), FLinearColor(0.16f, 0.1f, 0.07f), FLinearColor(0.45f, 0.3f, 0.2f) },
};

const FXeniaBiomeSite& Site(int32 I) { return Sites[FMath::Clamp(I, 0, NumSites - 1)]; }

static float SStep(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }

float Fbm(float X, float Y, int32 Oct)
{
	float Sum = 0.f, Amp = 0.5f, F = 1.f;
	for (int32 o = 0; o < Oct; ++o) { Sum += Amp * FMath::PerlinNoise2D(FVector2D(X * F + 17.3f * o, Y * F - 9.1f * o)); F *= 2.03f; Amp *= 0.5f; }
	return Sum * 1.6f;   // roughly -1..1
}

float CoastYAt(float X)
{
	// straight by the landing (the v0.10 beach and lagoon stay exactly the same), then it bends south on both flanks
	const float Ax = FMath::Abs(X);
	return AXeniaPlanet::CoastY - 160000.f * SStep(30000.f, 320000.f, Ax) + 25000.f * Fbm(X / 90000.f, 3.7f, 3) * SStep(30000.f, 90000.f, Ax);
}

static float KindHeight(EXeniaBiome K, float X, float Y)
{
	const float Xm = X / 100.f, Ym = Y / 100.f;   // metres
	switch (K)
	{
	case EXeniaBiome::Rim:          return 3500.f + 900.f * Fbm(Xm / 120.f, Ym / 120.f, 3);
	case EXeniaBiome::AshDunes:     return 1400.f + 900.f * (0.5f + 0.5f * FMath::Sin((Xm * 0.7f + Ym * 0.5f) / 70.f + 2.5f * Fbm(Xm / 300.f, Ym / 300.f, 2))) + 1200.f * Fbm(Xm / 500.f, Ym / 500.f, 3);
	case EXeniaBiome::RustBadlands:
	{
		const float T = (0.6f + Fbm(Xm / 700.f, Ym / 700.f, 4)) * 9.f;
		const float Fl = FMath::FloorToFloat(T), Fr = T - Fl;
		return 1500.f + 1600.f * (FMath::Max(Fl, -1.f) + SStep(0.75f, 1.f, Fr));
	}
	case EXeniaBiome::SaltFlats:    return 160.f + 60.f * Fbm(Xm / 200.f, Ym / 200.f, 2);
	case EXeniaBiome::BasaltHighlands:
	{
		const float R = 1.f - FMath::Abs(Fbm(Xm / 1400.f, Ym / 1400.f, 5));
		return 4000.f + 32000.f * FMath::Pow(FMath::Max(R, 0.f), 2.2f);
	}
	case EXeniaBiome::ShaleFen:     return 80.f + 380.f * Fbm(Xm / 160.f, Ym / 160.f, 3);   // dips under the sea level: black pools
	case EXeniaBiome::GlassBarrens: return 2500.f + 7000.f * FMath::Abs(Fbm(Xm / 450.f, Ym / 450.f, 4));
	case EXeniaBiome::BoneIsles:    return -1500.f + 6000.f * FMath::Max(0.f, Fbm(Xm / 600.f, Ym / 600.f, 4) + 0.15f);
	}
	return 0.f;
}

int32 NearestSite(float X, float Y)
{
	// a little warp so region borders are organic
	const float Wx = X + 30000.f * Fbm(X / 150000.f, Y / 150000.f, 2), Wy = Y + 30000.f * Fbm(Y / 150000.f + 5.f, X / 150000.f, 2);
	int32 Best = 0; float BD = TNumericLimits<float>::Max();
	for (int32 i = 1; i < NumSites; ++i)
	{
		const float D = FVector2D::DistSquared(FVector2D(Wx, Wy), Sites[i].Center);
		if (D < BD) { BD = D; Best = i; }
	}
	if (FMath::Sqrt(X * X + Y * Y) < 40000.f) return 0;
	return Best;
}

// soft weights across the nearest sites (inverse distance ^4), so heights and colours blend over the borders
static void Weights(float X, float Y, float* W)
{
	const float Wx = X + 30000.f * Fbm(X / 150000.f, Y / 150000.f, 2), Wy = Y + 30000.f * Fbm(Y / 150000.f + 5.f, X / 150000.f, 2);
	float Sum = 0.f;
	for (int32 i = 1; i < NumSites; ++i)
	{
		const float D = FVector2D::Distance(FVector2D(Wx, Wy), Sites[i].Center) / 100000.f + 0.05f;
		W[i] = 1.f / (D * D * D * D * D * D);
		Sum += W[i];
	}
	W[0] = 0.f;
	for (int32 i = 1; i < NumSites; ++i) W[i] /= Sum;
}

float LandHeight(float X, float Y)
{
	float W[NumSites]; Weights(X, Y, W);
	float H = 0.f;
	for (int32 i = 1; i < NumSites; ++i) if (W[i] > 0.002f) H += W[i] * KindHeight(Sites[i].Kind, X, Y);
	const float R = FMath::Sqrt(X * X + Y * Y);
	// the rim plateau that meets the old slice wall (30-48 m), easing into the regions by ~800 m
	const float Ramp = SStep(25000.f, 80000.f, R);
	return FMath::Lerp(KindHeight(EXeniaBiome::Rim, X, Y), H, Ramp);
}

FLinearColor Palette(float X, float Y)
{
	float W[NumSites]; Weights(X, Y, W);
	FLinearColor C(0, 0, 0, 0);
	for (int32 i = 1; i < NumSites; ++i) C += Sites[i].Palette * W[i];
	const float R = FMath::Sqrt(X * X + Y * Y);
	FLinearColor Out = FMath::Lerp(Sites[0].Palette, C, SStep(20000.f, 70000.f, R));
	// the terrain material reads vertex rgb x1.5 (so a palette can also brighten, like the salt pan)
	Out.R /= 1.5f; Out.G /= 1.5f; Out.B /= 1.5f;
	return Out;
}

FString AreaName(const FVector& P)
{
	if (FMath::Abs(P.X) < 15000.f && FMath::Abs(P.Y) < 15000.f) return TEXT("Landing Basin");
	if (P.Y < CoastYAt(P.X) && FMath::Sqrt(P.X * P.X + P.Y * P.Y) > 20000.f)
	{
		const int32 I = NearestSite(P.X, P.Y);
		return Sites[I].Kind == EXeniaBiome::BoneIsles ? FString(Sites[I].Name) : FString(TEXT("The Southern Sea"));
	}
	return Sites[NearestSite(P.X, P.Y)].Name;
}
}
