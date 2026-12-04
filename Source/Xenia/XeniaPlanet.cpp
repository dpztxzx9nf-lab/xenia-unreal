#include "XeniaPlanet.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaLoot.h"
#include "XeniaTypes.h"
#include "XeniaFeel.h"
#include "XeniaWorld.h"
#include "XeniaVoxels.h"
#include "TimerManager.h"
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
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPlanet, Log, All);

AXeniaPlanet::AXeniaPlanet()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;

	auto Make = [this](const TCHAR* N) -> UProceduralMeshComponent*
	{
		UProceduralMeshComponent* M = CreateDefaultSubobject<UProceduralMeshComponent>(N);
		M->SetupAttachment(RootComponent);
		M->SetCollisionObjectType(ECC_WorldStatic);
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetCollisionResponseToAllChannels(ECR_Block);
		M->SetCanEverAffectNavigation(true);
		M->bUseAsyncCooking = true;
		return M;
	};
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	LandMesh = Make(TEXT("PlanetLand"));
	BasinMesh = Make(TEXT("PlanetBasin"));
	PassMesh = Make(TEXT("PlanetPass"));
	ShaftMesh = Make(TEXT("PlanetShaft"));
	RuinMesh = Make(TEXT("PlanetRuin"));
	FarMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PlanetFar"));
	FarMesh->SetupAttachment(RootComponent);
	FarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarMesh->SetCanEverAffectNavigation(false);
	LandMesh->SetCanEverAffectNavigation(false);   // 10 km of ground: keep the nav build on the slice
	WaterMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PlanetWater"));
	WaterMesh->SetupAttachment(RootComponent);
	WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterMesh->SetCanEverAffectNavigation(false);
	WaterMesh->bUseAsyncCooking = true;
}

AXeniaPlanet* AXeniaPlanet::Get(const UWorld* W)
{
	if (!W) return nullptr;
	// v0.23 perf: remember the planet instead of walking every actor on each call (the voxel mesher asks thousands of times)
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

float AXeniaPlanet::SphereZ(float X, float Y, float Height) const
{
	const float R = RadiusCm + Height;
	const float D2 = X * X + Y * Y;
	const float Inner = R * R - D2;
	if (Inner <= 0.f) return Height - RadiusCm * 0.05f;
	return -RadiusCm + FMath::Sqrt(Inner);
}

float AXeniaPlanet::FloorZ(float X, float Y) const
{
	// the baked 300 m slice terrain sits over the planet basin: trace for the real floor
	if (const UWorld* W = GetWorld())
	{
		FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaFloor), false, this);
		if (W->LineTraceSingleByChannel(H, FVector(X, Y, 9000.f), FVector(X, Y, -4000.f), ECC_Visibility, Q)) return H.ImpactPoint.Z;
	}
	return LandZ(X, Y);
}

float AXeniaPlanet::LandZ(float X, float Y) const
{
	const float Sph = SphereZ(X, Y, 0.f);
	const float R = FMath::Sqrt(X * X + Y * Y);
	if (R < XeniaWorld::SliceKeep)
	{
		// the landing slice: exactly the v0.10 shape (near-shore basin south of the beach)
		if (Y < CoastY + BeachWidth)
		{
			// v0.10: a wading shelf (knee to waist deep) past the edge of the landing slab, then the drop-off into swimming water
			const float D = CoastY + BeachWidth - Y;
			const float Shelf = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(D / 1600.f, 0.f, 1.f)) * 60.f;
			const float Off = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((D - 1600.f) / 1000.f, 0.f, 1.f)) * (BasinDepth - 60.f);
			return Sph - Shelf - Off;
		}
		return Sph;
	}
	// v0.13 the new world: the southern sea with a real coastline, regions on the land side
	const float Cy = XeniaWorld::CoastYAt(X);
	const float Dl = Y - Cy;   // > 0: the land side
	float Sea;
	{
		const float D = Cy + BeachWidth - Y;
		const float Shelf = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(D / 1600.f, 0.f, 1.f)) * 60.f;
		const float Off = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((D - 1600.f) / 1000.f, 0.f, 1.f)) * (BasinDepth - 60.f);
		const float Deep = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((-Dl - 20000.f) / 180000.f, 0.f, 1.f)) * 2500.f;
		Sea = Sph - Shelf - Off - Deep;
		// the Bone Isles rise out of the sea
		const FVector2D Isle = XeniaWorld::Site(7).Center;
		const float Di = FVector2D::Distance(FVector2D(X, Y), Isle);
		if (Di < 150000.f)
		{
			const float Fall = 1.f - FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Di - 50000.f) / 90000.f, 0.f, 1.f));
			const float IsleH = FMath::Lerp(-3200.f, -600.f + 5200.f * FMath::Max(0.f, XeniaWorld::Fbm(X / 60000.f, Y / 60000.f, 4) + 0.2f), Fall);
			Sea = FMath::Max(Sea, Sph + IsleH);
		}
	}
	float H = FMath::Lerp(60.f, XeniaWorld::LandHeight(X, Y), FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Dl / 25000.f, 0.f, 1.f)));
	H *= FMath::SmoothStep(0.f, 1.f, FMath::Clamp((R - 11000.f) / 3500.f, 0.f, 1.f));   // rise to meet the old slice wall
	const float Land = Sph + H;
	const float K = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Dl + 1500.f) / 2000.f, 0.f, 1.f));
	return FMath::Lerp(Sea, Land, K);
}

FVector AXeniaPlanet::DryLandNear(const FVector2D& XY, float MinAboveSea) const
{
	for (int32 Ring = 0; Ring < 12; ++Ring)
		for (int32 k = 0; k < (Ring == 0 ? 1 : 12); ++k)
		{
			const float A = k * (2.f * PI / 12.f) + Ring * 0.37f, Rad = Ring * 6000.f;
			const float X = XY.X + FMath::Cos(A) * Rad, Y = XY.Y + FMath::Sin(A) * Rad;
			const float Z = LandZ(X, Y);
			// flat enough to stand a ruin on
			const float S = FMath::Max(FMath::Abs(LandZ(X + 600.f, Y) - Z), FMath::Abs(LandZ(X, Y + 600.f) - Z));
			if (Z > SeaZ(X, Y) + MinAboveSea && S < 260.f) return FVector(X, Y, Z);
		}
	return FVector(XY.X, XY.Y, FMath::Max(LandZ(XY.X, XY.Y), SeaZ(XY.X, XY.Y) + MinAboveSea));
}

float AXeniaPlanet::GroundZ(float X, float Y) const
{
	if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
		if (V->IsReady() && V->ContainsXY(X, Y)) return V->SurfaceZ(X, Y);
	return LandZ(X, Y);
}

bool AXeniaPlanet::ColumnHasWater(float X, float Y) const
{
	const float Surface = SeaZ(X, Y);
	const float Ground = GroundZ(X, Y);
	if (Ground >= Surface - 8.f) return false;
	// the baked landing pad can sit a few tens of cm below sea and still be dry sand.
	// a dug pit or the real lagoon (deeper than that) fills with water.
	const float R = FMath::Sqrt(X * X + Y * Y);
	if (R < 23000.f && Y > CoastY + BeachWidth && Ground >= Surface - 60.f) return false;
	return true;
}

float AXeniaPlanet::WaterDepthAt(const FVector& P) const
{
	if (!ColumnHasWater(P.X, P.Y)) return 0.f;
	const float Ground = GroundZ(P.X, P.Y);
	if (P.Z < Ground - 40.f) return 0.f;   // under the bed: a cave or tunnel, not the sea
	return FMath::Max(0.f, SeaZ(P.X, P.Y) - P.Z);
}

void AXeniaPlanet::RefreshWater()
{
	BuildWater();
}

bool AXeniaPlanet::IsInShaft(const FVector& P) const
{
	const FVector Path[] = {
		FVector(4800.f, 150.f, 40.f), FVector(4550.f, -50.f, -180.f),
		FVector(4300.f, -350.f, -480.f), FVector(4100.f, -700.f, -780.f),
		FVector(4000.f, -1000.f, -940.f)
	};
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector A = Path[i], B = Path[i + 1], AB = B - A;
		const float L2 = AB.SizeSquared();
		const float U = L2 > 1.f ? FMath::Clamp(FVector::DotProduct(P - A, AB) / L2, 0.f, 1.f) : 0.f;
		if (FVector::Dist(P, A + AB * U) < 220.f) return true;
	}
	return false;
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
	// v0.13: land uses the textured terrain material (vertex colour = wet/dry shade), the sea a dark glossy water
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
	OpenSliceWalls();
	// v0.23: the whole walkable world is real matter (AXeniaVoxelField). The old heightmap land, the baked basin,
	// the box-built pass, shaft and sunken ruin are gone; what you walk on everywhere is cells you can dig.
	BuildLandmarks();
	if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaNoFlora"))) BuildFlora();   // perf diagnostics only
	BuildWater();
	// v0.23: the ruin's box mesh is gone but its spot stays the deep dive point of the lagoon (tests, map, loot)
	{ const FVector2D C = RuinXY(); RuinLoot = FVector(C.X, C.Y, LandZ(C.X, C.Y) + 60.f); }
	if (HasAuthority()) SpawnRuinLoot();   // v0.23: still a prize at the bottom of the lagoon
	Tags.AddUnique(TEXT("Terrain"));
	if (ShaftMesh) ShaftMesh->ComponentTags.AddUnique(TEXT("XeniaCave"));
	Tags.AddUnique(TEXT("XeniaCave")); // so a ceiling trace inside the shaft counts as a cave
	// don't tag the whole actor if that would make open-air traces under the cap count as cave —
	// CaveFactor checks the actor tag of the hit. The cap could be hit from underground wrongly.
	// Keep the cave tag only on the shaft component: CaveFactor uses H.GetActor(), not the component.
	// So we add a child actor? Simpler: leave actor tag off, and rely on depth + HUD mouth marker.
	Tags.Remove(TEXT("XeniaCave"));

	const float HorizonEye = FMath::Sqrt(2.f * RadiusCm * 180.f); // ~1.8 m eye
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaPlanet ready radius_km=%.1f verts=%d world_verts=%d landmarks=%d walls_opened=%d horizon_eye_m=%.0f coast_y=%.0f ruin=%s pass=%s mesa_shaft=%s"),
		RadiusCm / 100000.f, VertCount, WorldVerts, LandmarkCount, WallsOpened, HorizonEye / 100.f, CoastY,
		*RuinLoot.ToCompactString(), *PassAt.ToCompactString(), *ShaftMouthAt.ToCompactString());
}

// --- mesh helpers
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
		void Quad(int32 A, int32 B, int32 Cc, int32 D)
		{
			T.Add(A); T.Add(B); T.Add(Cc);
			T.Add(A); T.Add(Cc); T.Add(D);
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

// v0.13 THE NEW WORLD: 10 km of walkable, colliding ground around the untouched landing slice
void AXeniaPlanet::BuildWorld()
{
	using namespace XeniaWorld;
	const float Step = 5000.f;     // 50 m: the slice edge (150 m) is a grid line, so the two meet exactly
	const float Sq = 15000.f;      // the baked slice square
	const int32 N = FMath::RoundToInt(2.f * WorldHalf / Step) + 1;
	// the baked slice terrain: grid vertices on its edge copy its height so the two join without a step
	UStaticMeshComponent* Slice = nullptr;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It && !Slice; ++It)
		if (UStaticMeshComponent* C = It->GetStaticMeshComponent())
			if (C->GetStaticMesh() && C->GetStaticMesh()->GetName() == TEXT("SM_Terrain")) Slice = C;
	auto XAt = [&](int32 i) { return -WorldHalf + (i - 1) * Step; };
	const int32 M = N + 2;
	TArray<float> Hs; Hs.SetNumUninitialized(M * M);
	int32 Edge = 0;
	for (int32 j = 0; j < M; ++j)
		for (int32 i = 0; i < M; ++i)
		{
			const float X = XAt(i), Y = XAt(j);
			float Z = LandZ(X, Y);
			if (Slice && FMath::Abs(X) <= Sq && FMath::Abs(Y) <= Sq)
			{
				FHitResult H;
				const float Cx = FMath::Clamp(X, -Sq + 30.f, Sq - 30.f), Cy = FMath::Clamp(Y, -Sq + 30.f, Sq - 30.f);
				if (Slice->LineTraceComponent(H, FVector(Cx, Cy, 20000.f), FVector(Cx, Cy, -20000.f), FCollisionQueryParams(SCENE_QUERY_STAT(XeniaSliceEdge), true)))
				{ Z = H.ImpactPoint.Z - 15.f; ++Edge; }
			}
			Hs[j * M + i] = Z;
		}
	FBld B;
	B.V.Reserve(N * N);
	for (int32 j = 1; j <= N; ++j)
		for (int32 i = 1; i <= N; ++i)
		{
			const float X = XAt(i), Y = XAt(j), Z = Hs[j * M + i];
			const FVector Nn = FVector(-(Hs[j * M + i + 1] - Hs[j * M + i - 1]) / (2.f * Step), -(Hs[(j + 1) * M + i] - Hs[(j - 1) * M + i]) / (2.f * Step), 1.f).GetSafeNormal();
			FLinearColor Col = Palette(X, Y);
			const float Sea = SeaZ(X, Y);
			if (Z < Sea - 30.f) { Col = Col * 0.5f; Col.A = 0.3f; }
			else if (Z < Sea + 150.f) Col.A = FMath::Min(Col.A, 0.6f);
			B.Add(FVector(X, Y, Z), Nn, FVector2D(X / 400.f, Y / 400.f), Col);
		}
	auto In = [&](float X, float Y) { return FMath::Abs(X) <= Sq + 1.f && FMath::Abs(Y) <= Sq + 1.f; };
	for (int32 j = 0; j < N - 1; ++j)
		for (int32 i = 0; i < N - 1; ++i)
		{
			const float X0 = XAt(i + 1), Y0 = XAt(j + 1), X1 = X0 + Step, Y1 = Y0 + Step;
			if (In(X0, Y0) && In(X1, Y0) && In(X0, Y1) && In(X1, Y1)) continue;   // under the baked slice
			const float Cx = (X0 + X1) * 0.5f, Cy = (Y0 + Y1) * 0.5f;
			if (Cx * Cx + Cy * Cy > WorldHalf * WorldHalf) continue;
			const int32 A = j * N + i;
			B.Quad(A, A + N, A + N + 1, A + 1);
		}
	B.Commit(LandMesh, true, VertCount);
	WorldVerts = B.V.Num();
	ApplyMat(LandMesh, FLinearColor(0.48f, 0.24f, 0.15f, 0.f), false);
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld ground grid=%dx%d tris=%d slice_edge_samples=%d slice_found=%d"), N, N, B.T.Num() / 3, Edge, Slice ? 1 : 0);
}

// the horizon: coarse rings from 5 km out to 40 km (no collision; clients only)
void AXeniaPlanet::BuildFar()
{
	using namespace XeniaWorld;
	FBld B;
	const int32 Rings = 34, Segs = 192;
	for (int32 r = 0; r <= Rings; ++r)
	{
		const float U = (float)r / Rings;
		const float Rad = FMath::Lerp(WorldHalf - 2500.f, FarRange, FMath::Pow(U, 1.7f));
		const float E = FMath::Max(2000.f, Rad * 0.01f);
		for (int32 s = 0; s <= Segs; ++s)
		{
			const float A = (2.f * PI * s) / Segs;
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
			const float Z = LandZ(X, Y) - 40.f;
			const FVector Nn = (FVector(-(LandZ(X + E, Y) - LandZ(X - E, Y)) / (2.f * E), -(LandZ(X, Y + E) - LandZ(X, Y - E)) / (2.f * E), 1.f).GetSafeNormal() + (FVector(X, Y, Z) - PlanetCenter()).GetSafeNormal() - FVector::UpVector).GetSafeNormal();
			FLinearColor Col = Palette(X, Y);
			if (Z < SeaZ(X, Y) - 30.f) { Col = Col * 0.5f; Col.A = 0.3f; }
			B.Add(FVector(X, Y, Z), Nn, FVector2D(s / (float)Segs, U), Col);
		}
	}
	const int32 Stride = Segs + 1;
	for (int32 r = 0; r < Rings; ++r)
		for (int32 s = 0; s < Segs; ++s)
			B.Quad(r * Stride + s, r * Stride + s + 1, (r + 1) * Stride + s + 1, (r + 1) * Stride + s);
	B.Commit(FarMesh, false, VertCount);
	ApplyMat(FarMesh, FLinearColor(0.48f, 0.24f, 0.15f, 0.f), false);
	FarMesh->SetCastShadow(false);
}

// rocks, mesas and spires in every region (same seed on server and clients; near ones collide)
void AXeniaPlanet::BuildLandmarks()
{
	using namespace XeniaWorld;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	auto Load = [](const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Xenia/Meshes/%s/StaticMeshes/%s.%s"), N, N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	UStaticMesh* Mesa[3] = { Load(TEXT("SM_Mesa0")), Load(TEXT("SM_Mesa1")), Load(TEXT("SM_Mesa2")) };
	UStaticMesh* Spire[2] = { Load(TEXT("SM_Spire0")), Load(TEXT("SM_Spire1")) };
	UMaterialInterface* RockBase = XeniaFeel::LookMat(TEXT("M_XRock"));
	if (!RockBase && Hub) RockBase = Hub->RockMat;
	const bool bClient = !IsNetMode(NM_DedicatedServer);
	TMap<int32, UHierarchicalInstancedStaticMeshComponent*> Comps;
	auto Comp = [&](int32 Site, int32 Kind, UStaticMesh* Mesh, bool bCollide) -> UHierarchicalInstancedStaticMeshComponent*
	{
		if (!Mesh) return nullptr;
		const int32 Key = Site * 100 + Kind * 2 + (bCollide ? 1 : 0);
		if (UHierarchicalInstancedStaticMeshComponent** F = Comps.Find(Key)) return *F;
		UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		H->SetStaticMesh(Mesh);
		H->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		H->SetCollisionObjectType(ECC_WorldStatic);
		H->SetCollisionResponseToAllChannels(ECR_Block);
		H->SetCanEverAffectNavigation(false);
		H->SetCullDistances(0, bCollide ? 900000 : 0);
		H->SetupAttachment(RootComponent);
		H->RegisterComponent();
		if (RockBase)
		{
			UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(RockBase, this);
			const FXeniaBiomeSite& S = XeniaWorld::Site(Site);
			MI->SetVectorParameterValue(TEXT("Color"), Kind == 0 ? S.RockA : S.RockA * 1.2f);
			MI->SetVectorParameterValue(TEXT("Color2"), S.RockB);
			H->SetMaterial(0, MI);
		}
		H->ComponentTags.Add(TEXT("XeniaLandmark"));
		// v0.21: near rocks, mesas and spires are real world objects (they collide, so they exist on the server too)
		if (bCollide) XeniaObj::Register(H, Kind == 0 ? XeniaObj::K_Rock : XeniaObj::K_Bluff, FString::Printf(TEXT("planet:%d"), Key));
		Comps.Add(Key, H);
		Landmarks.Add(H);
		return H;
	};
	// how busy each region is: rocks, and big landmarks (0 mesa, 1 spire)
	struct FDens { float Rocks; float Big; int32 Kind; };
	auto Dens = [](EXeniaBiome K) -> FDens
	{
		switch (K)
		{
		case EXeniaBiome::AshDunes: return { 0.25f, 0.025f, 0 };
		case EXeniaBiome::RustBadlands: return { 0.4f, 0.1f, 0 };
		case EXeniaBiome::SaltFlats: return { 0.04f, 0.006f, 0 };
		case EXeniaBiome::BasaltHighlands: return { 0.55f, 0.07f, 1 };
		case EXeniaBiome::ShaleFen: return { 0.2f, 0.015f, 1 };
		case EXeniaBiome::GlassBarrens: return { 0.3f, 0.09f, 1 };
		case EXeniaBiome::BoneIsles: return { 0.35f, 0.06f, 0 };
		default: return { 0.2f, 0.f, 0 };
		}
	};
	FRandomStream Rs(130013);
	const int32 NumRocks = Hub ? Hub->Rocks.Num() : 0;
	auto Place = [&](float X, float Y, bool bNear)
	{
		const int32 Site = NearestSite(X, Y);
		const FDens D = Dens(XeniaWorld::Site(Site).Kind);
		const float Roll = Rs.FRand(), Yaw = Rs.FRandRange(0.f, 360.f), S1 = Rs.FRand(), S2 = Rs.FRand();
		const float Z = LandZ(X, Y);
		if (Z < SeaZ(X, Y) + 60.f) return;
		for (int32 i = 1; i < NumSites; ++i) if (FVector2D::DistSquared(FVector2D(X, Y), XeniaWorld::Site(i).Center) < 9000.f * 9000.f) return;   // keep POIs clear
		if (Roll < D.Big)
		{
			UStaticMesh* Ms = D.Kind == 0 ? Mesa[(int32)(S1 * 2.99f)] : Spire[(int32)(S1 * 1.99f)];
			const float Far = bNear ? 1.f : 2.2f;
			const FVector Sc = D.Kind == 0 ? FVector(FMath::Lerp(12.f, 30.f, S2), FMath::Lerp(12.f, 30.f, S2), FMath::Lerp(10.f, 32.f, S1)) * Far : FVector(FMath::Lerp(6.f, 14.f, S2), FMath::Lerp(6.f, 14.f, S2), FMath::Lerp(10.f, 30.f, S1)) * Far;
			if (UHierarchicalInstancedStaticMeshComponent* H = Comp(Site, 1 + D.Kind, Ms, bNear))
			{ H->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z - 150.f * Far), Sc), true); ++LandmarkCount; }
		}
		else if (bNear && Roll < D.Big + D.Rocks && NumRocks > 0)
		{
			const float Sc = FMath::Lerp(1.5f, 7.f, S2 * S2);
			if (UHierarchicalInstancedStaticMeshComponent* H = Comp(Site, 0, Hub->Rocks[Site % NumRocks].Get(), true))
			{ H->AddInstance(FTransform(FRotator(S1 * 20.f, Yaw, 0), FVector(X, Y, Z - 30.f * Sc), FVector(Sc)), true); ++LandmarkCount; }
		}
	};
	for (int32 k = 0; k < 5200; ++k)
	{
		const float A = Rs.FRandRange(0.f, 2.f * PI), R = FMath::Sqrt(Rs.FRandRange(0.f, 1.f)) * WorldHalf * 0.97f;
		if (R < 30000.f) { Rs.FRand(); Rs.FRand(); Rs.FRand(); Rs.FRand(); continue; }
		Place(FMath::Cos(A) * R, FMath::Sin(A) * R, true);
	}
	if (bClient)
		for (int32 k = 0; k < 2400; ++k)
		{
			const float A = Rs.FRandRange(0.f, 2.f * PI), R = FMath::Lerp(WorldHalf, 2400000.f, FMath::Pow(Rs.FRand(), 1.5f));
			Place(FMath::Cos(A) * R, FMath::Sin(A) * R, false);
		}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld landmarks=%d comps=%d"), LandmarkCount, Landmarks.Num());
}

// v0.21 THE REAL WORLD: plants, trees, glass reeds and loose rocks across every region (and around the landing, so
// the first minute has something to mine). Same seed on the server and every client. All are world objects.
void AXeniaPlanet::BuildFlora()
{
	using namespace XeniaWorld;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Hub->Sphere || !Hub->Cone) return;
	UStaticMeshComponent* Slice = nullptr;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It && !Slice; ++It)
		if (UStaticMeshComponent* C = It->GetStaticMeshComponent())
			if (C->GetStaticMesh() && C->GetStaticMesh()->GetName() == TEXT("SM_Terrain")) Slice = C;
	auto GroundAt = [&](float X, float Y) -> float
	{
		if (Slice && FMath::Abs(X) < 15000.f && FMath::Abs(Y) < 15000.f)
		{
			FHitResult H;
			if (Slice->LineTraceComponent(H, FVector(X, Y, 20000.f), FVector(X, Y, -20000.f), FCollisionQueryParams(SCENE_QUERY_STAT(XeniaFlora), true))) return H.ImpactPoint.Z;
		}
		return LandZ(X, Y);
	};
	// perf pass: small things fade out sooner and only trees cast shadows (the landing basin was the costliest scene)
	auto Make = [&](const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Col, bool bGlow, bool bBlockPeople, uint8 Kind, float Cull = 20000.f, bool bShadow = false) -> UHierarchicalInstancedStaticMeshComponent*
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
		if (bGlow) H->SetMaterial(0, AXeniaFX::Glow(this, Col, 3.f));
		else if (Hub->ColorMat)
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
	UHierarchicalInstancedStaticMeshComponent* Brush = Make(TEXT("Emberbrush"), Hub->Sphere, FLinearColor(0.86f, 0.32f, 0.1f), false, false, XeniaObj::K_Plant);
	UHierarchicalInstancedStaticMeshComponent* Tree = Make(TEXT("SpindleTree"), Hub->Sphere, FLinearColor(0.2f, 0.36f, 0.22f), false, true, XeniaObj::K_Tree, 40000.f, true);   // v0.23: rounded spindle trees, not black spikes
	UHierarchicalInstancedStaticMeshComponent* Reed = Make(TEXT("GlassReed"), Hub->Cone, FLinearColor(0.42f, 0.62f, 0.6f), false, false, XeniaObj::K_Crystal);   // v0.23: muted, not neon
	UHierarchicalInstancedStaticMeshComponent* Stones = Hub->Rocks.Num() ? Make(TEXT("LooseRock"), Hub->Rocks[0].Get(), FLinearColor(0.5f, 0.38f, 0.3f), false, true, XeniaObj::K_Rock, 30000.f) : nullptr;
	struct FD { float Brush, Tree, Reed, Rock; };
	auto Dens = [](EXeniaBiome K) -> FD
	{
		switch (K)
		{
		case EXeniaBiome::AshDunes: return { 0.22f, 0.03f, 0.f, 0.06f };
		case EXeniaBiome::RustBadlands: return { 0.14f, 0.08f, 0.f, 0.12f };
		case EXeniaBiome::SaltFlats: return { 0.03f, 0.f, 0.05f, 0.04f };
		case EXeniaBiome::BasaltHighlands: return { 0.1f, 0.12f, 0.f, 0.14f };
		case EXeniaBiome::ShaleFen: return { 0.32f, 0.15f, 0.02f, 0.05f };
		case EXeniaBiome::GlassBarrens: return { 0.02f, 0.f, 0.38f, 0.08f };
		case EXeniaBiome::BoneIsles: return { 0.2f, 0.1f, 0.f, 0.08f };
		default: return { 0.35f, 0.05f, 0.03f, 0.08f };
		}
	};
	FRandomStream Fs(210021);
	int32 N[4] = { 0, 0, 0, 0 };
	auto Place = [&](float X, float Y, bool bLanding)
	{
		const float Roll = Fs.FRand(), Yaw = Fs.FRandRange(0.f, 360.f), S1 = Fs.FRand(), S2 = Fs.FRand();
		const float R = FMath::Sqrt(X * X + Y * Y);
		if (R < 3600.f) return;   // the spawn safe zone stays clear
		const float Z = GroundAt(X, Y);
		if (Z < SeaZ(X, Y) + 40.f) return;
		if (FMath::Abs(GroundAt(X + 250.f, Y) - Z) > 160.f) return;   // not on a cliff face
		for (int32 i = 1; i < NumSites; ++i) if (FVector2D::DistSquared(FVector2D(X, Y), XeniaWorld::Site(i).Center) < 4000.f * 4000.f) return;
		const FD D = bLanding ? FD{ 0.3f, 0.06f, 0.04f, 0.2f } : Dens(XeniaWorld::Site(NearestSite(X, Y)).Kind);
		float Acc = D.Brush;
		if (Roll < Acc) { const float S = FMath::Lerp(1.1f, 2.4f, S1); Brush->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z + 20.f * S), FVector(S, S * FMath::Lerp(0.8f, 1.2f, S2), S * 0.6f)), true); ++N[0]; return; }
		Acc += D.Tree;
		if (Roll < Acc) { const float S = FMath::Lerp(0.9f, 1.6f, S1), Hh = FMath::Lerp(3.5f, 7.f, S2); Tree->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z + 50.f * Hh - 40.f), FVector(S * 1.15f, S * 1.15f, Hh)), true); ++N[1]; return; }
		Acc += D.Reed;
		if (Roll < Acc) { const float Hh = FMath::Lerp(1.4f, 3.2f, S1); Reed->AddInstance(FTransform(FRotator(S2 * 12.f - 6.f, Yaw, 0), FVector(X, Y, Z + 50.f * Hh - 10.f), FVector(0.22f, 0.22f, Hh)), true); ++N[2]; return; }
		Acc += D.Rock;
		if (Roll < Acc && Stones) { const float S = FMath::Lerp(0.7f, 2.4f, S1 * S1); Stones->AddInstance(FTransform(FRotator(S2 * 25.f, Yaw, 0), FVector(X, Y, Z - 20.f * S), FVector(S)), true); ++N[3]; }
	};
	for (int32 k = 0; k < 900; ++k)   // the landing basin: within 150 m
	{
		const float A = Fs.FRandRange(0.f, 2.f * PI), Rr = FMath::Lerp(3600.f, 15000.f, FMath::Sqrt(Fs.FRand()));
		Place(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, true);
	}
	for (int32 k = 0; k < 14000; ++k)
	{
		const float A = Fs.FRandRange(0.f, 2.f * PI), Rr = FMath::Sqrt(Fs.FRandRange(0.f, 1.f)) * WorldHalf * 0.97f;
		Place(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, false);
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld flora brush=%d trees=%d reeds=%d rocks=%d"), N[0], N[1], N[2], N[3]);
}

// the v0.9 slice had hidden boundary walls at +-145 m. The world goes on now.
void AXeniaPlanet::OpenSliceWalls()
{
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh()) continue;
		const FVector S = It->GetActorScale3D();
		const FVector L = It->GetActorLocation();
		const bool bWallShape = FMath::Max(S.X, S.Y) >= 100.f && S.Z >= 40.f && FMath::Min(S.X, S.Y) <= 10.f;
		const bool bAtEdge = FMath::Max(FMath::Abs(L.X), FMath::Abs(L.Y)) > 12000.f;
		if (bWallShape && bAtEdge && (It->IsHidden() || !C->IsVisible() || C->GetStaticMesh()->GetName().Contains(TEXT("Cube"))))
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			++WallsOpened;
		}
	}
	// the sky planet and moon sat 3-6 km out: fine when the world was 300 m, inside the new one. Push them 60x farther
	// and 60x bigger (same size in the sky) and keep them out of the fog.
	int32 Sky = 0;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		const UMaterialInterface* Mt = C ? C->GetMaterial(0) : nullptr;
		if (!Mt || It->GetActorLocation().Size() < 100000.f) continue;
		const FString N = Mt->GetName();
		if (!N.StartsWith(TEXT("MI_Planet")) && !N.StartsWith(TEXT("MI_Moon"))) continue;
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		It->SetActorLocation(It->GetActorLocation() * 60.f);
		It->SetActorScale3D(It->GetActorScale3D() * 60.f);
		++Sky;
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWorld slice walls opened=%d sky_bodies_moved=%d"), WallsOpened, Sky);
}

void AXeniaPlanet::BuildBasin()
{
	// dense walkable beach and seabed from the landing-side shore out past the ruin
	FBld B;
	const int32 Ny = 16, Nx = 24;
	const float Y0 = CoastY + BeachWidth; // dry edge
	const float Y1 = -16000.f;            // past the ruin, still near-field
	const float X0 = -9000.f, X1 = 9000.f;
	for (int32 iy = 0; iy <= Ny; ++iy)
	{
		const float V = (float)iy / (float)Ny;
		const float Y = FMath::Lerp(Y0, Y1, V * V); // more samples near the beach
		for (int32 ix = 0; ix <= Nx; ++ix)
		{
			const float U = (float)ix / (float)Nx;
			const float X = FMath::Lerp(X0, X1, U);
			const float Z = LandZ(X, Y);
			const FVector P(X, Y, Z);
			FVector Nn = (P - PlanetCenter()).GetSafeNormal();
			const float Wet = FMath::Clamp((CoastY - Y) / 2000.f, 0.f, 1.f);
			FLinearColor Col = FMath::Lerp(XeniaWorld::Palette(0.f, 0.f), XeniaWorld::Palette(0.f, 0.f) * 0.5f, Wet); Col.A = 1.f - 0.75f * Wet;   // wet seabed: darker and glossier (alpha = dry)
			B.Add(P, Nn, FVector2D(U, V), Col);
		}
	}
	const int32 Stride = Nx + 1;
	for (int32 iy = 0; iy < Ny; ++iy)
		for (int32 ix = 0; ix < Nx; ++ix)
			B.Quad(iy * Stride + ix, iy * Stride + ix + 1, (iy + 1) * Stride + ix + 1, (iy + 1) * Stride + ix);
	B.Commit(BasinMesh, true, VertCount);
	ApplyMat(BasinMesh, FLinearColor(0.7f, 0.55f, 0.3f, 0.f), false);
}

void AXeniaPlanet::BuildWater()
{
	// v0.24: the sea is no longer a painted disc floating above the sand. It fills real low
	// ground, meets the shoreline flush (no side wall), and is darker in the deep. The underside
	// is a real surface so diving does not look through a one-sided sheet. Swimming uses the
	// same ColumnHasWater / WaterDepthAt test.
	if (IsNetMode(NM_DedicatedServer)) return;   // the server swims by WaterDepthAt; the mesh is only for eyes
	if (WaterMesh && WaterMesh->GetNumSections() > 0) WaterMesh->ClearMeshSection(0);
	FBld B;
	const float Lift = 1.f;   // 1 cm above the sea plane so it does not z-fight the beach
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
			else { B.T.Add(Base); B.T.Add(Base + i); B.T.Add(Base + i + 1); }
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
		int32 NWet = (int32)W0 + (int32)W1 + (int32)W2 + (int32)W3;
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
	// tight grid over the landing lagoon, then coarser rings for the rest of the walkable sea
	AddGrid(-30000.f, -30000.f, 30000.f, 30000.f, 200.f, 0.f);
	AddGrid(-200000.f, -200000.f, 200000.f, 200000.f, 1500.f, 29000.f);
	AddGrid(-XeniaWorld::WorldHalf - 80000.f, -XeniaWorld::WorldHalf - 80000.f,
		XeniaWorld::WorldHalf + 80000.f, XeniaWorld::WorldHalf + 80000.f, 8000.f, 190000.f);
	// far horizon sea, clipped to real low ground (no painted sheet over land)
	{
		TArray<float> Radii;
		for (float R = FMath::Max(200000.f, XeniaWorld::WorldHalf * 0.4f); R < XeniaWorld::FarRange; R = R < 600000.f ? R + 20000.f : R * 1.12f) Radii.Add(R);
		Radii.Add(XeniaWorld::FarRange);
		const int32 Segs = 128;
		TArray<float> SX, SY, SG, SS; TArray<uint8> SW;
		const int32 Stride = Segs + 1;
		SX.SetNum(Radii.Num() * Stride); SY.SetNum(SX.Num()); SG.SetNum(SX.Num()); SS.SetNum(SX.Num()); SW.SetNum(SX.Num());
		for (int32 r = 0; r < Radii.Num(); ++r)
			for (int32 s = 0; s <= Segs; ++s)
			{
				const float A = (2.f * PI * s) / Segs;
				const float X = FMath::Cos(A) * Radii[r], Y = FMath::Sin(A) * Radii[r];
				const int32 I = s + Stride * r;
				SX[I] = X; SY[I] = Y; SS[I] = SeaZ(X, Y); SG[I] = GroundZ(X, Y); SW[I] = ColumnHasWater(X, Y) ? 1 : 0;
			}
		for (int32 r = 0; r + 1 < Radii.Num(); ++r)
			for (int32 s = 0; s < Segs; ++s)
			{
				const int32 I00 = s + Stride * r, I10 = s + 1 + Stride * r, I11 = s + 1 + Stride * (r + 1), I01 = s + Stride * (r + 1);
				if (!(SW[I00] | SW[I10] | SW[I11] | SW[I01])) continue;
				CellPoly(
					SX[I00], SY[I00], SG[I00], SS[I00], SW[I00] != 0,
					SX[I10], SY[I10], SG[I10], SS[I10], SW[I10] != 0,
					SX[I11], SY[I11], SG[I11], SS[I11], SW[I11] != 0,
					SX[I01], SY[I01], SG[I01], SS[I01], SW[I01] != 0);
			}
	}
	B.Commit(WaterMesh, false, VertCount);
	ApplyMat(WaterMesh, FLinearColor(0.07f, 0.32f, 0.5f), true);
	if (WaterMesh)
	{
		WaterMesh->SetCastShadow(false);
		WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaWater real verts=%d"), B.V.Num());
}

void AXeniaPlanet::BuildPass()
{
	// two ridges with a walkable gap, inland north of the landing site
	FBld B;
	const FVector2D C = PassXY();
	PassAt = FVector(C.X, C.Y, SphereZ(C.X, C.Y, 0.f));
	auto Ridge = [&](float XOff, float YLen, float Height, float Width)
	{
		const int32 Ns = 10, Nw = 4;
		const int32 Base = B.V.Num();
		for (int32 i = 0; i <= Ns; ++i)
		{
			const float V = (float)i / (float)Ns;
			const float Y = C.Y + FMath::Lerp(-YLen, YLen, V);
			for (int32 k = 0; k <= Nw; ++k)
			{
				const float U = (float)k / (float)Nw;
				const float X = C.X + XOff + FMath::Lerp(-Width, Width, U);
				const float Peak = 1.f - FMath::Abs(2.f * U - 1.f);
				const float Z = SphereZ(X, Y, 0.f) + Height * Peak * (0.7f + 0.3f * FMath::Sin(V * PI));
				B.Add(FVector(X, Y, Z), FVector::UpVector, FVector2D(U, V), FLinearColor::White);
			}
		}
		const int32 Stride = Nw + 1;
		for (int32 i = 0; i < Ns; ++i)
			for (int32 k = 0; k < Nw; ++k)
			{
				const int32 A = Base + i * Stride + k;
				B.Quad(A, A + 1, A + Stride + 1, A + Stride);
			}
	};
	Ridge(-700.f, 2200.f, 1800.f, 500.f);
	Ridge(+700.f, 2200.f, 1800.f, 500.f);
	B.Commit(PassMesh, true, VertCount);
	ApplyMat(PassMesh, FLinearColor(0.36f, 0.18f, 0.12f, 0.f), false);
	if (PassMesh) PassMesh->ComponentTags.Add(TEXT("Terrain"));
}

void AXeniaPlanet::BuildShaft()
{
	// walkable tube from the west face of the mesa (v0.9 dig site) down into Glimmer Hollow
	const FVector Path[] = {
		FVector(4800.f, 150.f, 40.f),
		FVector(4550.f, -50.f, -180.f),
		FVector(4300.f, -350.f, -480.f),
		FVector(4100.f, -700.f, -780.f),
		FVector(4000.f, -1000.f, -940.f)
	};
	const int32 Np = UE_ARRAY_COUNT(Path);
	ShaftMouthAt = Path[0];
	FBld B;
	const int32 Sides = 10;
	const float Rad = 160.f;
	TArray<FVector> Centers;
	for (int32 i = 0; i < Np; ++i) Centers.Add(Path[i]);
	for (int32 i = 0; i < Np; ++i)
	{
		FVector Fwd;
		if (i < Np - 1) Fwd = (Centers[i + 1] - Centers[i]).GetSafeNormal();
		else Fwd = (Centers[i] - Centers[i - 1]).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(Fwd, FVector::UpVector).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Right, Fwd).GetSafeNormal();
		for (int32 s = 0; s <= Sides; ++s)
		{
			const float A = (2.f * PI * s) / Sides;
			const FVector P = Centers[i] + (Right * FMath::Cos(A) + Up * FMath::Sin(A)) * Rad;
			B.Add(P, (Centers[i] - P).GetSafeNormal(), FVector2D(s / (float)Sides, (float)i / (Np - 1)), FLinearColor(0.8f, 0.8f, 0.8f));
		}
	}
	const int32 Stride = Sides + 1;
	for (int32 i = 0; i < Np - 1; ++i)
		for (int32 s = 0; s < Sides; ++s)
		{
			// inward-facing (we are inside the tube): reverse winding
			const int32 A = i * Stride + s;
			B.T.Add(A); B.T.Add(A + Stride); B.T.Add(A + 1);
			B.T.Add(A + 1); B.T.Add(A + Stride); B.T.Add(A + Stride + 1);
		}
	B.Commit(ShaftMesh, true, VertCount);
	ApplyMat(ShaftMesh, FLinearColor(0.2f, 0.11f, 0.09f, 0.f), false);
	if (ShaftMesh)
	{
		ShaftMesh->ComponentTags.Add(TEXT("XeniaCave"));
		ShaftMesh->SetCanEverAffectNavigation(true);
	}
}

void AXeniaPlanet::BuildRuin()
{
	FBld B;
	const FVector2D C = RuinXY();
	const float FloorZ = this->FloorZ(C.X, C.Y) + 20.f;
	RuinLoot = FVector(C.X, C.Y, FloorZ + 40.f);
	auto Box = [&](const FVector& At, const FVector& Ext, const FLinearColor& Col)
	{
		const FVector H = Ext * 0.5f;
		const FVector P[8] = {
			At + FVector(-H.X, -H.Y, -H.Z), At + FVector(H.X, -H.Y, -H.Z),
			At + FVector(H.X,  H.Y, -H.Z), At + FVector(-H.X,  H.Y, -H.Z),
			At + FVector(-H.X, -H.Y,  H.Z), At + FVector(H.X, -H.Y,  H.Z),
			At + FVector(H.X,  H.Y,  H.Z), At + FVector(-H.X,  H.Y,  H.Z)
		};
		const int32 Base = B.V.Num();
		const FVector FacesN[6] = { FVector(0,0,-1), FVector(0,0,1), FVector(0,-1,0), FVector(0,1,0), FVector(-1,0,0), FVector(1,0,0) };
		const int32 Faces[6][4] = { {0,3,2,1},{4,5,6,7},{0,1,5,4},{3,7,6,2},{0,4,7,3},{1,2,6,5} };
		for (int32 f = 0; f < 6; ++f)
		{
			const int32 I0 = B.V.Num();
			for (int32 k = 0; k < 4; ++k) B.Add(P[Faces[f][k]], FacesN[f], FVector2D((float)(k & 1), (float)((k >> 1) & 1)), Col);
			B.Quad(I0, I0 + 1, I0 + 2, I0 + 3);
		}
		(void)Base;
	};
	const FLinearColor Stone(0.35f, 0.32f, 0.28f);
	Box(FVector(C.X, C.Y, FloorZ + 15.f), FVector(420.f, 420.f, 30.f), Stone); // plinth
	Box(FVector(C.X - 180.f, C.Y - 80.f, FloorZ + 220.f), FVector(70.f, 70.f, 400.f), Stone);
	Box(FVector(C.X + 180.f, C.Y - 80.f, FloorZ + 220.f), FVector(70.f, 70.f, 400.f), Stone);
	// fallen lintel on the plinth, not a lid under the surface: a swimmer must be able to rise
	Box(FVector(C.X + 30.f, C.Y + 120.f, FloorZ + 50.f), FVector(420.f, 70.f, 50.f), Stone);
	Box(FVector(C.X + 40.f, C.Y + 200.f, FloorZ + 90.f), FVector(80.f, 60.f, 160.f), Stone * 0.8f); // fallen drum
	B.Commit(RuinMesh, true, VertCount);
	ApplyMat(RuinMesh, Stone, false);
}

void AXeniaPlanet::SpawnRuinLoot()
{
	if (!GetWorld()) return;
	// unowned drop so anyone can pick it up (DropFor only rolls when a human is already in the world)
	FRandomStream R(91010);
	// v0.23: sit it on the real (voxel) lagoon floor; wait until that ground exists or the drop falls through the world
	const AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
	if (!VF || !VF->IsReady())
	{
		FTimerHandle Th; GetWorldTimerManager().SetTimer(Th, this, &AXeniaPlanet::SpawnRuinLoot, 1.f, false);
		return;
	}
	RuinLoot.Z = VF->SurfaceZ(RuinLoot.X, RuinLoot.Y) + 60.f;
	const FXeniaGun G = Xenia::RollGun(R, 2, 1);
	const FTransform T(RuinLoot);
	if (AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), T))
	{
		D->Gun = G;
		D->FinishSpawning(T);
		UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaPlanet ruin loot rarity=%s gun=%s at=%s"), Xenia::RarityName(G.Rarity), *Xenia::GunName(G), *RuinLoot.ToCompactString());
	}
	if (AXeniaLootDrop* Item = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(RuinLoot + FVector(70, 0, 0))))
	{
		Item->ItemKind = Xenia::IT_MedKit;
		Item->ItemCount = 1;
		Item->FinishSpawning(FTransform(RuinLoot + FVector(70, 0, 0)));
	}
}
