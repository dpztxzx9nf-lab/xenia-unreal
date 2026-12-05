#include "XeniaPlanet.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaTypes.h"
#include "XeniaFeel.h"
#include "XeniaWorld.h"
#include "XeniaVoxels.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "XeniaObjects.h"
#include "Misc/CommandLine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPlanet, Log, All);

AXeniaPlanet::AXeniaPlanet()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	WaterMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PlanetWater"));
	WaterMesh->SetupAttachment(RootComponent);
	WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterMesh->SetCanEverAffectNavigation(false);
	WaterMesh->bUseAsyncCooking = true;
}

AXeniaPlanet* AXeniaPlanet::Get(const UWorld* W)
{
	if (!W) return nullptr;
	static TWeakObjectPtr<const UWorld> CachedWorld;
	static TWeakObjectPtr<AXeniaPlanet> Cached;
	if (Cached.IsValid() && CachedWorld.Get() == W && Cached->GetWorld() == W) return Cached.Get();
	if (TActorIterator<AXeniaPlanet> It(W); It)
	{
		CachedWorld = W; Cached = *It;
		return *It;
	}
	return nullptr;
}

float AXeniaPlanet::SphereZAt(float X, float Y, float Height)
{
	const float R = RadiusCm + Height;
	const float D2 = X * X + Y * Y;
	const float Inner = R * R - D2;
	if (Inner <= 0.f) return Height - RadiusCm * 0.05f;
	return -RadiusCm + FMath::Sqrt(Inner);
}

float AXeniaPlanet::FloorZ(float X, float Y) const
{
	if (const UWorld* W = GetWorld())
	{
		FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaFloor), false, this);
		if (W->LineTraceSingleByChannel(H, FVector(X, Y, 40000.f), FVector(X, Y, -40000.f), ECC_Visibility, Q))
			return H.ImpactPoint.Z;
	}
	return GroundZ(X, Y);
}

float AXeniaPlanet::LandZ(float X, float Y) const
{
	return SphereZ(X, Y, XeniaWorld::LandHeight(X, Y));
}

FVector AXeniaPlanet::DryLandNear(const FVector2D& XY, float MinAboveSea) const
{
	for (int32 Ring = 0; Ring < 16; ++Ring)
		for (int32 k = 0; k < (Ring == 0 ? 1 : 12); ++k)
		{
			const float A = k * (2.f * PI / 12.f) + Ring * 0.37f, Rad = Ring * 5000.f;
			const float X = XY.X + FMath::Cos(A) * Rad, Y = XY.Y + FMath::Sin(A) * Rad;
			if (X * X + Y * Y > FMath::Square(XeniaWorld::WorldHalf - 8000.f)) continue;
			const float Z = GroundZ(X, Y);
			const float S = FMath::Max(FMath::Abs(GroundZ(X + 600.f, Y) - Z), FMath::Abs(GroundZ(X, Y + 600.f) - Z));
			if (Z > SeaZ(X, Y) + MinAboveSea && S < 260.f) return FVector(X, Y, Z);
		}
	return FVector(XY.X, XY.Y, FMath::Max(GroundZ(XY.X, XY.Y), SeaZ(XY.X, XY.Y) + MinAboveSea));
}

float AXeniaPlanet::GroundZ(float X, float Y) const
{
	if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
		if (V->IsReady() && V->ContainsXY(X, Y)) return V->SurfaceZ(X, Y);
	return LandZ(X, Y);
}

bool AXeniaPlanet::ColumnHasWater(float X, float Y) const
{
	return GroundZ(X, Y) < SeaZ(X, Y) - 8.f;
}

float AXeniaPlanet::WaterDepthAt(const FVector& P) const
{
	if (!ColumnHasWater(P.X, P.Y)) return 0.f;
	const float Ground = GroundZ(P.X, P.Y);
	if (P.Z < Ground - 85.f) return 0.f;   // inside the rock (the smoothed ground mesh can sit most of a 80 cm cell under the cell surface)
	return FMath::Max(0.f, SeaZ(P.X, P.Y) - P.Z);
}

void AXeniaPlanet::RefreshWater()
{
	BuildWater();
}

void AXeniaPlanet::BeginPlay()
{
	Super::BeginPlay();
	BuildAll();
}

void AXeniaPlanet::ApplyMat(UProceduralMeshComponent* Mesh, const FLinearColor& C, bool bGlow)
{
	if (!Mesh) return;
	UMaterialInterface* Base = nullptr;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
		Base = (bGlow && Hub->GlowMat) ? Hub->GlowMat.Get() : (Hub->ColorMat ? Hub->ColorMat.Get() : Hub->RockMat.Get());
	if (bGlow) { if (UMaterialInterface* Wm = XeniaFeel::LookMat(TEXT("M_XWater"))) { Mesh->SetMaterial(0, Wm); return; } }
	else if (C.A < 0.5f) if (UMaterialInterface* Tm = XeniaFeel::LookMat(TEXT("M_XTerrain")))
	{
		UMaterialInstanceDynamic* L = UMaterialInstanceDynamic::Create(Tm, this);
		L->SetScalarParameterValue(TEXT("UseVC"), 1.f);
		Mesh->SetMaterial(0, L);
		return;
	}
	if (!Base) return;
	UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Base, this);
	MI->SetVectorParameterValue(TEXT("Color"), C);
	MI->SetVectorParameterValue(TEXT("Color2"), C * 0.65f);
	Mesh->SetMaterial(0, MI);
}

void AXeniaPlanet::BuildAll()
{
	BuildLandmarks();
	if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaNoFlora"))) BuildFlora();
	BuildWater();
	Tags.AddUnique(TEXT("Terrain"));

	const float HorizonEye = FMath::Sqrt(2.f * RadiusCm * 180.f);
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaPlanet procedural ready seed=%d radius_km=%.1f landmarks=%d horizon_eye_m=%.0f"),
		XeniaWorld::GetSeed(), RadiusCm / 100000.f, LandmarkCount, HorizonEye / 100.f);
}

namespace
{
	struct FBld
	{
		TArray<FVector> V;
		TArray<int32> T;
		TArray<FVector> N;
		TArray<FVector2D> UV;
		TArray<FLinearColor> C;
		TArray<FProcMeshTangent> Tan;
		void Add(const FVector& P, const FVector& Nn, const FVector2D& U, const FLinearColor& Col)
		{
			V.Add(P); N.Add(Nn); UV.Add(U); C.Add(Col); Tan.Add(FProcMeshTangent(1, 0, 0));
		}
		void Commit(UProceduralMeshComponent* Mesh, bool bCollision, int32& VertCount)
		{
			if (!Mesh || V.Num() < 3) return;
			Mesh->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tan, bCollision);
			Mesh->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			VertCount += V.Num();
		}
	};
}

void AXeniaPlanet::BuildLandmarks()
{
	using namespace XeniaWorld;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	auto Load = [](const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Xenia/Meshes/%s/StaticMeshes/%s.%s"), N, N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	UStaticMesh* Mesa[3] = { Load(TEXT("SM_Mesa0")), Load(TEXT("SM_Mesa1")), Load(TEXT("SM_Mesa2")) };
	UStaticMesh* Spire[2] = { Load(TEXT("SM_Spire0")), Load(TEXT("SM_Spire1")) };
	UMaterialInterface* RockBase = XeniaFeel::LookMat(TEXT("M_XRock"));
	if (!RockBase && Hub) RockBase = Hub->RockMat;

	TMap<int32, UHierarchicalInstancedStaticMeshComponent*> Comps;
	auto Comp = [&](EXeniaBiome B, int32 Kind, UStaticMesh* Mesh) -> UHierarchicalInstancedStaticMeshComponent*
	{
		if (!Mesh) return nullptr;
		const int32 Key = (int32)B * 100 + Kind * 2 + 1;
		if (UHierarchicalInstancedStaticMeshComponent** F = Comps.Find(Key)) return *F;
		UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		H->SetStaticMesh(Mesh);
		H->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		H->SetCollisionObjectType(ECC_WorldStatic);
		H->SetCollisionResponseToAllChannels(ECR_Block);
		H->SetCanEverAffectNavigation(false);
		H->SetCullDistances(0, 900000);
		H->SetupAttachment(RootComponent);
		H->RegisterComponent();
		if (RockBase)
		{
			UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(RockBase, this);
			const FXeniaBiomeInfo& Info = XeniaWorld::BiomeInfo(B);
			MI->SetVectorParameterValue(TEXT("Color"), Kind == 0 ? Info.RockA : Info.RockA * 1.2f);
			MI->SetVectorParameterValue(TEXT("Color2"), Info.RockB);
			H->SetMaterial(0, MI);
		}
		H->ComponentTags.Add(TEXT("XeniaLandmark"));
		XeniaObj::Register(H, Kind == 0 ? XeniaObj::K_Rock : XeniaObj::K_Bluff, FString::Printf(TEXT("planet:%d"), Key));
		Comps.Add(Key, H);
		Landmarks.Add(H);
		return H;
	};

	struct FDens { float Rocks; float Big; int32 Kind; };
	auto Dens = [](EXeniaBiome K) -> FDens
	{
		switch (K)
		{
		case EXeniaBiome::AshDunes:        return { 0.22f, 0.025f, 0 };
		case EXeniaBiome::RustBadlands:    return { 0.40f, 0.100f, 0 };
		case EXeniaBiome::SaltFlats:       return { 0.04f, 0.006f, 0 };
		case EXeniaBiome::BasaltHighlands: return { 0.55f, 0.070f, 1 };
		case EXeniaBiome::ShaleFen:        return { 0.20f, 0.015f, 1 };
		case EXeniaBiome::GlassBarrens:    return { 0.30f, 0.090f, 1 };
		case EXeniaBiome::BoneIsles:       return { 0.35f, 0.060f, 0 };
		case EXeniaBiome::EmberSteppe:     return { 0.25f, 0.030f, 0 };
		default:                           return { 0.00f, 0.000f, 0 };
		}
	};

	FRandomStream Rs(XeniaWorld::GetSeed() ^ 0x130013);
	const int32 NumRocks = Hub ? Hub->Rocks.Num() : 0;
	for (int32 k = 0; k < 5200; ++k)
	{
		const float A = Rs.FRandRange(0.f, 2.f * PI);
		const float R = FMath::Sqrt(Rs.FRandRange(0.f, 1.f)) * WorldHalf * 0.97f;
		const float X = FMath::Cos(A) * R, Y = FMath::Sin(A) * R;
		const float Roll = Rs.FRand(), Yaw = Rs.FRandRange(0.f, 360.f), S1 = Rs.FRand(), S2 = Rs.FRand();
		const EXeniaBiome B = BiomeAt(X, Y);
		const FDens D = Dens(B);
		if (D.Rocks <= 0.f && D.Big <= 0.f) continue;
		const float Z = LandZ(X, Y);
		if (Z < SeaZ(X, Y) + 60.f) continue;
		if (Roll < D.Big)
		{
			UStaticMesh* Ms = D.Kind == 0 ? Mesa[(int32)(S1 * 2.99f)] : Spire[(int32)(S1 * 1.99f)];
			const FVector Sc = D.Kind == 0
				? FVector(FMath::Lerp(12.f, 30.f, S2), FMath::Lerp(12.f, 30.f, S2), FMath::Lerp(10.f, 32.f, S1))
				: FVector(FMath::Lerp(6.f, 14.f, S2), FMath::Lerp(6.f, 14.f, S2), FMath::Lerp(10.f, 30.f, S1));
			if (UHierarchicalInstancedStaticMeshComponent* H = Comp(B, 1 + D.Kind, Ms))
			{
				H->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z - 150.f), Sc), true);
				++LandmarkCount;
			}
		}
		else if (Roll < D.Big + D.Rocks && NumRocks > 0)
		{
			const float Sc = FMath::Lerp(1.5f, 7.f, S2 * S2);
			if (UHierarchicalInstancedStaticMeshComponent* H = Comp(B, 0, Hub->Rocks[(int32)B % NumRocks].Get()))
			{
				H->AddInstance(FTransform(FRotator(S1 * 20.f, Yaw, 0), FVector(X, Y, Z - 30.f * Sc), FVector(Sc)), true);
				++LandmarkCount;
			}
		}
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld procedural landmarks=%d comps=%d"), LandmarkCount, Landmarks.Num());
}

void AXeniaPlanet::BuildFlora()
{
	using namespace XeniaWorld;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Hub->Sphere || !Hub->Cone) return;

	auto Make = [&](const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Col, bool bBlockPeople, uint8 Kind, float Cull = 20000.f, bool bShadow = false) -> UHierarchicalInstancedStaticMeshComponent*
	{
		UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, Name);
		H->SetStaticMesh(Mesh);
		H->SetCollisionObjectType(bBlockPeople ? ECC_WorldStatic : ECC_WorldDynamic);
		H->SetCollisionEnabled(bBlockPeople ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::QueryOnly);
		H->SetCollisionResponseToAllChannels(bBlockPeople ? ECR_Block : ECR_Ignore);
		if (!bBlockPeople) H->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		H->SetCanEverAffectNavigation(false);
		H->SetCullDistances(0, Cull);
		H->SetCastShadow(bShadow);
		H->SetupAttachment(RootComponent);
		H->RegisterComponent();
		if (Hub->ColorMat)
		{
			UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
			MI->SetVectorParameterValue(TEXT("Color"), Col);
			MI->SetVectorParameterValue(TEXT("Color2"), Col * 0.7f);
			H->SetMaterial(0, MI);
		}
		XeniaObj::Register(H, Kind, FString::Printf(TEXT("flora:%s"), Name));
		Landmarks.Add(H);
		return H;
	};

	UHierarchicalInstancedStaticMeshComponent* Brush  = Make(TEXT("Emberbrush"),  Hub->Sphere, FLinearColor(0.86f, 0.32f, 0.10f), false, XeniaObj::K_Plant);
	UHierarchicalInstancedStaticMeshComponent* Tree   = Make(TEXT("SpindleTree"), Hub->Sphere, FLinearColor(0.20f, 0.36f, 0.22f), true,  XeniaObj::K_Tree, 40000.f, true);
	UHierarchicalInstancedStaticMeshComponent* Reed   = Make(TEXT("GlassReed"),   Hub->Cone,   FLinearColor(0.42f, 0.62f, 0.60f), false, XeniaObj::K_Crystal);
	UHierarchicalInstancedStaticMeshComponent* Stones = Hub->Rocks.Num() ? Make(TEXT("LooseRock"), Hub->Rocks[0].Get(), FLinearColor(0.50f, 0.38f, 0.30f), true, XeniaObj::K_Rock, 30000.f) : nullptr;

	struct FD { float Brush, Tree, Reed, Rock; };
	auto Dens = [](EXeniaBiome K) -> FD
	{
		switch (K)
		{
		case EXeniaBiome::AshDunes:        return { 0.22f, 0.03f, 0.00f, 0.06f };
		case EXeniaBiome::RustBadlands:    return { 0.14f, 0.08f, 0.00f, 0.12f };
		case EXeniaBiome::SaltFlats:       return { 0.03f, 0.00f, 0.05f, 0.04f };
		case EXeniaBiome::BasaltHighlands: return { 0.10f, 0.12f, 0.00f, 0.14f };
		case EXeniaBiome::ShaleFen:        return { 0.32f, 0.15f, 0.02f, 0.05f };
		case EXeniaBiome::GlassBarrens:    return { 0.02f, 0.00f, 0.38f, 0.08f };
		case EXeniaBiome::BoneIsles:       return { 0.20f, 0.10f, 0.00f, 0.08f };
		case EXeniaBiome::EmberSteppe:     return { 0.30f, 0.10f, 0.02f, 0.09f };
		default:                           return { 0.00f, 0.00f, 0.00f, 0.00f };
		}
	};

	FRandomStream Fs(XeniaWorld::GetSeed() ^ 0x210021);
	int32 N[4] = { 0, 0, 0, 0 };
	for (int32 k = 0; k < 15000; ++k)
	{
		const float A = Fs.FRandRange(0.f, 2.f * PI);
		const float Rr = FMath::Sqrt(Fs.FRandRange(0.f, 1.f)) * WorldHalf * 0.97f;
		const float X = FMath::Cos(A) * Rr, Y = FMath::Sin(A) * Rr;
		const float Roll = Fs.FRand(), Yaw = Fs.FRandRange(0.f, 360.f), S1 = Fs.FRand(), S2 = Fs.FRand();
		const EXeniaBiome B = BiomeAt(X, Y);
		const FD D = Dens(B);
		if (D.Brush + D.Tree + D.Reed + D.Rock <= 0.f) continue;
		const float Z = LandZ(X, Y);
		if (Z < SeaZ(X, Y) + 40.f) continue;
		if (FMath::Abs(LandZ(X + 250.f, Y) - Z) > 160.f) continue;

		float Acc = D.Brush;
		if (Roll < Acc)
		{
			const float S = FMath::Lerp(1.1f, 2.4f, S1);
			Brush->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z + 20.f * S), FVector(S, S * FMath::Lerp(0.8f, 1.2f, S2), S * 0.6f)), true);
			++N[0]; continue;
		}
		Acc += D.Tree;
		if (Roll < Acc)
		{
			const float S = FMath::Lerp(0.9f, 1.6f, S1), Hh = FMath::Lerp(3.5f, 7.f, S2);
			Tree->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z + 50.f * Hh - 40.f), FVector(S * 1.15f, S * 1.15f, Hh)), true);
			++N[1]; continue;
		}
		Acc += D.Reed;
		if (Roll < Acc)
		{
			const float Hh = FMath::Lerp(1.4f, 3.2f, S1);
			Reed->AddInstance(FTransform(FRotator(S2 * 12.f - 6.f, Yaw, 0), FVector(X, Y, Z + 50.f * Hh - 10.f), FVector(0.22f, 0.22f, Hh)), true);
			++N[2]; continue;
		}
		Acc += D.Rock;
		if (Roll < Acc && Stones)
		{
			const float S = FMath::Lerp(0.7f, 2.4f, S1 * S1);
			Stones->AddInstance(FTransform(FRotator(S2 * 25.f, Yaw, 0), FVector(X, Y, Z - 20.f * S), FVector(S)), true);
			++N[3];
		}
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld procedural flora brush=%d trees=%d reeds=%d rocks=%d"), N[0], N[1], N[2], N[3]);
}

void AXeniaPlanet::BuildWater()
{
	if (IsNetMode(NM_DedicatedServer)) return;
	if (WaterMesh && WaterMesh->GetNumSections() > 0) WaterMesh->ClearMeshSection(0);
	FBld B;
	const float Lift = 1.f;
	auto DepthCol = [](float Depth) -> FLinearColor
	{
		const float T = FMath::Clamp(Depth / 900.f, 0.f, 1.f);
		return FLinearColor(
			FMath::Lerp(0.18f, 0.02f, T),
			FMath::Lerp(0.52f, 0.06f, T),
			FMath::Lerp(0.62f, 0.16f, T),
			FMath::Lerp(0.50f, 0.92f, T));
	};
	auto EmitPoly = [&](const TArray<FVector>& Poly, const TArray<FLinearColor>& Cols, bool bUnder)
	{
		const int32 N = Poly.Num();
		if (N < 3) return;
		const int32 Base = B.V.Num();
		for (int32 i = 0; i < N; ++i)
		{
			const FVector P = Poly[i] + FVector(0, 0, bUnder ? -0.6f : 0.f);
			const FVector Nn = (P - PlanetCenter()).GetSafeNormal() * (bUnder ? -1.f : 1.f);
			B.Add(P, Nn, FVector2D(P.X / 2000.f, P.Y / 2000.f), Cols[i]);
		}
		for (int32 i = 1; i + 1 < N; ++i)
		{
			if (bUnder) { B.T.Add(Base); B.T.Add(Base + i + 1); B.T.Add(Base + i); }
			else        { B.T.Add(Base); B.T.Add(Base + i); B.T.Add(Base + i + 1); }
		}
	};
	auto Cross = [](float X0, float Y0, float G0, float S0, float X1, float Y1, float G1, float S1, float& X, float& Y, float& S)
	{
		const float D0 = G0 - S0, D1 = G1 - S1;
		const float T = FMath::Clamp(D0 / (D0 - D1 + (D0 == D1 ? 1.f : 0.f)), 0.f, 1.f);
		X = FMath::Lerp(X0, X1, T);
		Y = FMath::Lerp(Y0, Y1, T);
		S = FMath::Lerp(S0, S1, T);
	};
	auto CellPoly = [&](float X0, float Y0, float G0, float S0, bool W0,
		float X1, float Y1, float G1, float S1, bool W1,
		float X2, float Y2, float G2, float S2, bool W2,
		float X3, float Y3, float G3, float S3, bool W3)
	{
		const bool W[4] = { W0, W1, W2, W3 };
		const float Xs[4] = { X0, X1, X2, X3 }, Ys[4] = { Y0, Y1, Y2, Y3 };
		const float Gs[4] = { G0, G1, G2, G3 }, Ss[4] = { S0, S1, S2, S3 };
		const int32 NWet = (int32)W0 + (int32)W1 + (int32)W2 + (int32)W3;
		if (NWet == 0) return;
		TArray<FVector> Poly; TArray<FLinearColor> Cols;
		for (int32 i = 0; i < 4; ++i)
		{
			const int32 j = (i + 1) & 3;
			if (W[i])
			{
				Poly.Add(FVector(Xs[i], Ys[i], Ss[i] + Lift));
				Cols.Add(DepthCol(Ss[i] - Gs[i]));
			}
			if (W[i] != W[j])
			{
				float X, Y, S;
				Cross(Xs[i], Ys[i], Gs[i], Ss[i], Xs[j], Ys[j], Gs[j], Ss[j], X, Y, S);
				Poly.Add(FVector(X, Y, S + Lift));
				Cols.Add(DepthCol(0.f));
			}
		}
		EmitPoly(Poly, Cols, false);
		EmitPoly(Poly, Cols, true);
	};
	auto AddGrid = [&](float Xa, float Ya, float Xb, float Yb, float Step, float SkipInside)
	{
		const int32 NX = FMath::Max(1, FMath::RoundToInt((Xb - Xa) / Step));
		const int32 NY = FMath::Max(1, FMath::RoundToInt((Yb - Ya) / Step));
		const int32 VX = NX + 1, VY = NY + 1;
		TArray<float> Gnd; Gnd.SetNumUninitialized(VX * VY);
		TArray<float> Sea; Sea.SetNumUninitialized(VX * VY);
		TArray<uint8> Wet; Wet.SetNumUninitialized(VX * VY);
		for (int32 j = 0; j < VY; ++j)
			for (int32 i = 0; i < VX; ++i)
			{
				const float X = Xa + (Xb - Xa) * (float)i / (float)NX;
				const float Y = Ya + (Yb - Ya) * (float)j / (float)NY;
				const int32 I = i + VX * j;
				Sea[I] = SeaZ(X, Y);
				Gnd[I] = GroundZ(X, Y);
				Wet[I] = ColumnHasWater(X, Y) ? 1 : 0;
			}
		for (int32 j = 0; j < NY; ++j)
			for (int32 i = 0; i < NX; ++i)
			{
				const float CX = Xa + (Xb - Xa) * (i + 0.5f) / (float)NX;
				const float CY = Ya + (Yb - Ya) * (j + 0.5f) / (float)NY;
				if (SkipInside > 0.f && FMath::Max(FMath::Abs(CX), FMath::Abs(CY)) < SkipInside) continue;
				const int32 I00 = i + VX * j, I10 = i + 1 + VX * j, I11 = i + 1 + VX * (j + 1), I01 = i + VX * (j + 1);
				if (!(Wet[I00] | Wet[I10] | Wet[I11] | Wet[I01])) continue;
				const float X00 = Xa + (Xb - Xa) * (float)i / (float)NX;
				const float X10 = Xa + (Xb - Xa) * (float)(i + 1) / (float)NX;
				const float Y00 = Ya + (Yb - Ya) * (float)j / (float)NY;
				const float Y01 = Ya + (Yb - Ya) * (float)(j + 1) / (float)NY;
				CellPoly(
					X00, Y00, Gnd[I00], Sea[I00], Wet[I00] != 0,
					X10, Y00, Gnd[I10], Sea[I10], Wet[I10] != 0,
					X10, Y01, Gnd[I11], Sea[I11], Wet[I11] != 0,
					X00, Y01, Gnd[I01], Sea[I01], Wet[I01] != 0);
			}
	};
	AddGrid(-200000.f, -200000.f, 200000.f, 200000.f, 1500.f, 0.f);
	AddGrid(-XeniaWorld::WorldHalf, -XeniaWorld::WorldHalf, XeniaWorld::WorldHalf, XeniaWorld::WorldHalf, 6000.f, 195000.f);
	B.Commit(WaterMesh, false, VertCount);
	ApplyMat(WaterMesh, FLinearColor(0.07f, 0.32f, 0.5f), true);
	if (WaterMesh)
	{
		WaterMesh->SetCastShadow(false);
		WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWater real verts=%d"), B.V.Num());
}
