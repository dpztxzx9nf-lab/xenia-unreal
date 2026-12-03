#include "XeniaPlanet.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaLoot.h"
#include "XeniaTypes.h"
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
	WaterMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PlanetWater"));
	WaterMesh->SetupAttachment(RootComponent);
	WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterMesh->SetCanEverAffectNavigation(false);
	WaterMesh->bUseAsyncCooking = true;
}

AXeniaPlanet* AXeniaPlanet::Get(const UWorld* W)
{
	if (!W) return nullptr;
	if (TActorIterator<AXeniaPlanet> It(W); It) return *It;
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
	// near-shore basin: ramp the existing flat patch down into the water south of the beach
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

float AXeniaPlanet::WaterDepthAt(const FVector& P) const
{
	// only the coastal basin and the open sea south of the beach are swimable this slice
	if (P.Y > CoastY + BeachWidth) return 0.f;
	const float Surface = SeaZ(P.X, P.Y);
	return FMath::Max(0.f, Surface - P.Z);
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
	if (!Base) return;
	UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Base, this);
	MI->SetVectorParameterValue(TEXT("Color"), C);
	MI->SetVectorParameterValue(TEXT("Color2"), C * 0.65f);
	Mesh->SetMaterial(0, MI);
}

void AXeniaPlanet::BuildAll()
{
	BuildBasin();
	BuildCap();
	BuildWater();
	BuildPass();
	BuildShaft();
	BuildRuin();
	if (HasAuthority()) SpawnRuinLoot();
	Tags.AddUnique(TEXT("Terrain"));
	if (ShaftMesh) ShaftMesh->ComponentTags.AddUnique(TEXT("XeniaCave"));
	Tags.AddUnique(TEXT("XeniaCave")); // so a ceiling trace inside the shaft counts as a cave
	// don't tag the whole actor if that would make open-air traces under the cap count as cave —
	// CaveFactor checks the actor tag of the hit. The cap could be hit from underground wrongly.
	// Keep the cave tag only on the shaft component: CaveFactor uses H.GetActor(), not the component.
	// So we add a child actor? Simpler: leave actor tag off, and rely on depth + HUD mouth marker.
	Tags.Remove(TEXT("XeniaCave"));

	const float HorizonEye = FMath::Sqrt(2.f * RadiusCm * 180.f); // ~1.8 m eye
	UE_LOG(LogXeniaPlanet, Log, TEXT("XeniaPlanet ready radius_km=%.1f verts=%d horizon_eye_m=%.0f coast_y=%.0f ruin=%s pass=%s mesa_shaft=%s"),
		RadiusCm / 100000.f, VertCount, HorizonEye / 100.f, CoastY,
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

void AXeniaPlanet::BuildCap()
{
	// spherical land cap around the existing slice, hole in the middle so the baked landscape stays in charge
	FBld B;
	const int32 Rings = 14;
	const int32 Segs = 48;
	const bool bFarVisual = !IsNetMode(NM_DedicatedServer);
	const int32 UseRings = bFarVisual ? Rings : 8;
	const float R0 = InnerFlat;
	const float R1 = CapRange;
	for (int32 r = 0; r <= UseRings; ++r)
	{
		const float U = (float)r / (float)UseRings;
		// more rings near the inner edge, coarser farther out (LOD)
		const float T = U * U;
		const float Rad = FMath::Lerp(R0, R1, T);
		for (int32 s = 0; s <= Segs; ++s)
		{
			const float A = (2.f * PI * s) / Segs;
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
			const float Z = LandZ(X, Y);
			const FVector P(X, Y, Z);
			const FVector Nn = (P - PlanetCenter()).GetSafeNormal();
			const bool bBeach = Y < CoastY + BeachWidth;
			const FLinearColor Col = bBeach
				? FLinearColor(0.72f, 0.58f, 0.32f)
				: FLinearColor(0.45f, 0.22f, 0.14f);
			B.Add(P, Nn, FVector2D(s / (float)Segs, U), Col);
		}
	}
	const int32 Stride = Segs + 1;
	for (int32 r = 0; r < UseRings; ++r)
		for (int32 s = 0; s < Segs; ++s)
			B.Quad(r * Stride + s, r * Stride + s + 1, (r + 1) * Stride + s + 1, (r + 1) * Stride + s);
	// collision only on the nearer half of the cap
	LandMesh->CreateMeshSection_LinearColor(0, B.V, B.T, B.N, B.UV, B.C, B.Tan, true);
	LandMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	VertCount += B.V.Num();
	ApplyMat(LandMesh, FLinearColor(0.48f, 0.24f, 0.15f), false);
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
			const FLinearColor Col = FMath::Lerp(FLinearColor(0.78f, 0.64f, 0.36f), FLinearColor(0.18f, 0.22f, 0.16f), Wet);
			B.Add(P, Nn, FVector2D(U, V), Col);
		}
	}
	const int32 Stride = Nx + 1;
	for (int32 iy = 0; iy < Ny; ++iy)
		for (int32 ix = 0; ix < Nx; ++ix)
			B.Quad(iy * Stride + ix, iy * Stride + ix + 1, (iy + 1) * Stride + ix + 1, (iy + 1) * Stride + ix);
	B.Commit(BasinMesh, true, VertCount);
	ApplyMat(BasinMesh, FLinearColor(0.7f, 0.55f, 0.3f), false);
}

void AXeniaPlanet::BuildWater()
{
	FBld B;
	const int32 Rings = 10, Segs = 36;
	// a half-cap of water south of the coast, plus a little wrap so the horizon reads as a curve
	const float R0 = 200.f;
	const float R1 = CapRange;
	for (int32 r = 0; r <= Rings; ++r)
	{
		const float U = (float)r / (float)Rings;
		const float Rad = FMath::Lerp(R0, R1, U * U);
		for (int32 s = 0; s <= Segs; ++s)
		{
			const float A = PI + (PI * s) / Segs; // southern half, plus a bit of east/west
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
			// keep the near edge at the coastline, far rings follow the sphere
			const float YUse = (r == 0) ? FMath::Min(Y, CoastY) : Y;
			const float Z = SeaZ(X, YUse) + 4.f; // a hair above the seabed at the shore
			const FVector P(X, YUse, Z);
			B.Add(P, FVector::UpVector, FVector2D(s / (float)Segs, U), FLinearColor(0.08f, 0.28f, 0.42f, 0.65f));
		}
	}
	const int32 Stride = Segs + 1;
	for (int32 r = 0; r < Rings; ++r)
		for (int32 s = 0; s < Segs; ++s)
			B.Quad(r * Stride + s, r * Stride + s + 1, (r + 1) * Stride + s + 1, (r + 1) * Stride + s);
	B.Commit(WaterMesh, false, VertCount);
	ApplyMat(WaterMesh, FLinearColor(0.07f, 0.32f, 0.5f), true);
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
				B.Add(FVector(X, Y, Z), FVector::UpVector, FVector2D(U, V), FLinearColor(0.38f, 0.2f, 0.14f));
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
	ApplyMat(PassMesh, FLinearColor(0.36f, 0.18f, 0.12f), false);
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
			B.Add(P, (Centers[i] - P).GetSafeNormal(), FVector2D(s / (float)Sides, (float)i / (Np - 1)), FLinearColor(0.22f, 0.12f, 0.1f));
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
	ApplyMat(ShaftMesh, FLinearColor(0.2f, 0.11f, 0.09f), false);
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
	Box(FVector(C.X, C.Y - 80.f, FloorZ + 430.f), FVector(420.f, 70.f, 50.f), Stone); // lintel
	Box(FVector(C.X + 40.f, C.Y + 200.f, FloorZ + 90.f), FVector(80.f, 60.f, 160.f), Stone * 0.8f); // fallen drum
	B.Commit(RuinMesh, true, VertCount);
	ApplyMat(RuinMesh, Stone, false);
}

void AXeniaPlanet::SpawnRuinLoot()
{
	if (!GetWorld()) return;
	// unowned drop so anyone can pick it up (DropFor only rolls when a human is already in the world)
	FRandomStream R(91010);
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
