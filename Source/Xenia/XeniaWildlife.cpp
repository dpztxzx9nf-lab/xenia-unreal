#include "XeniaWildlife.h"
#include "XeniaCharacter.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaSynth.h"
#include "XeniaTypes.h"
#include "XeniaLoot.h"
#include "XeniaItems.h"
#include "XeniaBuggy.h"
#include "XeniaWeather.h"
#include "XeniaCave.h"
#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaWild, Log, All);

// ------------------------------------------------------------------ species
const XeniaWild::FSpecies& XeniaWild::Species(EXeniaSpecies S)
{
	static const FSpecies T[(int32)EXeniaSpecies::Num] = {
		//  name            pred   HP     walk   run    size  legs   body                                 belly                              accent                           glow   sea   sky   cave
		{ TEXT("Dunehorn"),   false, 70.f,  140.f, 900.f,  1.0f, 1.0f, FLinearColor(0.8f, 0.4f, 0.14f),  FLinearColor(0.96f, 0.82f, 0.58f), FLinearColor(0.16f, 0.1f, 0.08f), false, false, false, false },
		{ TEXT("Glassback"),  false, 90.f,  120.f, 820.f,  1.15f, 0.9f, FLinearColor(0.5f, 0.58f, 0.78f), FLinearColor(0.86f, 0.9f, 0.97f),  FLinearColor(0.2f, 0.92f, 1.f),  true, false, false, false },
		{ TEXT("Fen Strider"),false, 55.f,  160.f, 1000.f, 0.85f, 1.6f, FLinearColor(0.34f, 0.5f, 0.16f), FLinearColor(0.78f, 0.82f, 0.5f),  FLinearColor(0.95f, 0.75f, 0.15f), false, false, false, false },
		{ TEXT("Stalkhorn"),  true,  220.f, 190.f, 1150.f, 1.3f, 0.85f, FLinearColor(0.34f, 0.07f, 0.12f), FLinearColor(0.58f, 0.24f, 0.2f), FLinearColor(0.3f, 1.f, 0.88f), true, false, false, false },
		{ TEXT("Glintfin"),   false, 25.f,  220.f, 1500.f, 1.0f, 0.f,  FLinearColor(0.42f, 0.78f, 0.84f), FLinearColor(0.96f, 0.98f, 0.98f), FLinearColor(1.f, 0.55f, 0.15f),   false, true, false, false },
		{ TEXT("Lanternray"), false, 70.f,  160.f, 900.f,  1.0f, 0.f,  FLinearColor(0.12f, 0.22f, 0.55f), FLinearColor(0.7f, 0.8f, 0.95f),   FLinearColor(0.25f, 0.95f, 1.f),  true, true, false, false },
		{ TEXT("Reefjaw"),    true,  260.f, 380.f, 1500.f, 1.0f, 0.f,  FLinearColor(0.2f, 0.26f, 0.36f),  FLinearColor(0.93f, 0.9f, 0.82f),  FLinearColor(1.f, 0.25f, 0.15f),  true, true, false, false },
		{ TEXT("Windkite"),   false, 40.f,  260.f, 1600.f, 0.7f, 0.f,  FLinearColor(0.85f, 0.9f, 0.95f),  FLinearColor(0.95f, 0.98f, 1.f),   FLinearColor(0.4f, 0.85f, 1.f),  true, false, true, false },
		{ TEXT("Gloomite"),   false, 45.f,  110.f, 700.f,  0.7f, 0.8f, FLinearColor(0.18f, 0.1f, 0.28f),  FLinearColor(0.45f, 0.25f, 0.55f), FLinearColor(0.7f, 0.25f, 1.f),  true, false, false, true },
	};
	return T[FMath::Clamp((int32)S, 0, (int32)EXeniaSpecies::Num - 1)];
}

const TCHAR* XeniaWild::Name(EXeniaSpecies S) { return Species(S).Name; }
float XeniaWild::SeaOff(EXeniaSpecies S) { return S == EXeniaSpecies::Glintfin ? 10.f : (S == EXeniaSpecies::Lanternray ? 2.f : -5.f); }

namespace
{
	UStaticMeshComponent* Part(AActor* A, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, UMaterialInterface* Mat, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc); C->SetRelativeRotation(Rot); C->SetRelativeScale3D(Scale);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(true);
		C->RegisterComponent();
		return C;
	}
	USceneComponent* Pivot(AActor* A, USceneComponent* Parent, const FVector& Loc)
	{
		USceneComponent* C = NewObject<USceneComponent>(A);
		C->SetupAttachment(Parent);
		C->SetRelativeLocation(Loc);
		C->RegisterComponent();
		return C;
	}
	UMaterialInstanceDynamic* Paint(UObject* Outer, const FLinearColor& C, float Glow = 0.f)
	{
		AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Outer);
		if (!Hub || !Hub->ColorMat) return nullptr;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hub->ColorMat, Outer);
		M->SetVectorParameterValue(TEXT("Color"), C);
		M->SetScalarParameterValue(TEXT("Roughness"), 0.85f);
		if (Glow > 0.f) M->SetScalarParameterValue(TEXT("Glow"), Glow);
		return M;
	}
	bool HumanOk(const AXeniaCharacter* H) { return H && !H->bDead && !H->IsHidden(); }
	// the real ground under X,Y: like AXeniaPlanet::FloorZ, but an object query for static world geometry only.
	// (FloorZ traces the Visibility channel, which hits animals and players: an animal standing under its own
	// trace climbed on top of itself, step after step, up into the sky.)
	float GroundAt(const UWorld* W, const AXeniaPlanet* Pl, float X, float Y, const AActor* Ignore = nullptr)
	{
		if (W && Pl)
		{
			FHitResult H; FCollisionQueryParams Q(TEXT("XeniaWildFloor"), false, Pl);
			if (Ignore) Q.AddIgnoredActor(Ignore);
			const float L = Pl->LandZ(X, Y);   // the regions sit far above and below the landing (highlands at +220 m)
			if (W->LineTraceSingleByObjectType(H, FVector(X, Y, FMath::Max(9000.f, L + 6000.f)), FVector(X, Y, FMath::Min(-4000.f, L - 6000.f)), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return H.ImpactPoint.Z;
		}
		return Pl ? Pl->LandZ(X, Y) : 0.f;
	}
	// deeper than 40 cm of water (the landing basin sits below the planet's sea sphere but is dry: ask the planet)
	// deep enough for a fish, a ray or a shark to swim in
	// (the floor is traced down from just above the waves, like the boats do: GroundAt starts far above the water and would
	//  stop on a cliff or an overhang over the lagoon)
	bool Deep(const AXeniaPlanet* Pl, float X, float Y, float Min = 150.f)
	{
		if (!Pl) return false;
		const float Sea = Pl->SeaZ(X, Y);
		float Floor = Pl->LandZ(X, Y);
		FHitResult H; FCollisionQueryParams Q(TEXT("XeniaSeaFloor"), false, Pl);
		if (Pl->GetWorld()->LineTraceSingleByObjectType(H, FVector(X, Y, Sea + 90.f), FVector(X, Y, Sea - 4000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !H.bStartPenetrating) Floor = H.ImpactPoint.Z;
		return Pl->WaterDepthAt(FVector(X, Y, Floor)) > Min;
	}
	bool Wet(const AXeniaPlanet* Pl, float X, float Y) { return Pl && Pl->WaterDepthAt(FVector(X, Y, GroundAt(Pl->GetWorld(), Pl, X, Y))) > 40.f; }
	// a cave floor under (X,Y) near height Z, from the voxel rules themselves (works before the chunk has a mesh):
	// open air with rock under it and two more open cells over it. Returns false if there is no such floor within reach.
	bool CaveFloorNear(const UWorld* W, float X, float Y, float Z, float Up, float Down, float& OutZ)
	{
		const AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
		if (!V || !V->IsReady()) return false;
		const float C = (float)AXeniaVoxelField::CellCm;
		const float Z0 = FMath::FloorToFloat(Z / C) * C + 0.5f * C;   // a cell centre near Z
		for (float Cz = Z0 + Up; Cz >= Z0 - Down; Cz -= C)
		{
			if (XeniaMatter::IsSolid(V->AtWorld(FVector(X, Y, Cz)))) continue;
			if (!XeniaMatter::IsSolid(V->AtWorld(FVector(X, Y, Cz - C)))) continue;
			if (XeniaMatter::IsSolid(V->AtWorld(FVector(X, Y, Cz + C))) || XeniaMatter::IsSolid(V->AtWorld(FVector(X, Y, Cz + 2.f * C)))) continue;
			OutZ = Cz - 0.5f * C;
			return true;
		}
		return false;
	}
}

// ------------------------------------------------------------------ creature
AXeniaCreature::AXeniaCreature()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(10.f);
	SetMinNetUpdateFrequency(2.f);
	NetCullDistanceSquared = 45000.f * 45000.f;   // 450 m
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetupAttachment(Root);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Capsule->SetCollisionObjectType(ECC_Pawn);
	Capsule->SetCollisionResponseToAllChannels(ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);    // ground traces (ours, loot, buildings) see through animals
	Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
	Capsule->SetCanEverAffectNavigation(false);
	Capsule->SetGenerateOverlapEvents(false);
}

void AXeniaCreature::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaCreature, Species);
	DOREPLIFETIME(AXeniaCreature, State);
	DOREPLIFETIME(AXeniaCreature, bDead);
	DOREPLIFETIME(AXeniaCreature, bHarvested);
}

void AXeniaCreature::BeginPlay()
{
	Super::BeginPlay();
	ApplyShape();
	if (HasAuthority())
	{
		Health = XeniaWild::Species(Species).HP;
		Goal = GetActorLocation();
		if (Home.IsZero()) Home = GetActorLocation();
		ThinkT = FMath::FRand() * 0.25f;
		CallT = FMath::FRandRange(4.f, 30.f);
		StateT = FMath::FRandRange(1.f, 6.f);
	}
	Build();
	LastVisPos = GetActorLocation();
}

float AXeniaCreature::Radius() const
{
	switch (Species)
	{
	case EXeniaSpecies::Glintfin: return 30.f;
	case EXeniaSpecies::Lanternray: return 75.f;
	case EXeniaSpecies::Reefjaw: return 95.f;
	default: return 60.f * XeniaWild::Species(Species).Size;
	}
}

void AXeniaCreature::OnRep_Species() { ApplyShape(); bBuilt = false; Build(); }

void AXeniaCreature::ApplyShape()
{
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	const float S = Sp.Size, LegH = 80.f * Sp.LegLen;
	const bool bPred = Sp.bPredator;
	if (Sp.bSea)
	{
		const float R = Species == EXeniaSpecies::Glintfin ? 26.f : (Species == EXeniaSpecies::Lanternray ? 60.f : 45.f);
		const float HH = Species == EXeniaSpecies::Glintfin ? 55.f : (Species == EXeniaSpecies::Lanternray ? 90.f : 140.f);
		Capsule->SetCapsuleSize(R, HH);
		Capsule->SetRelativeLocation(FVector::ZeroVector);
		Capsule->SetRelativeRotation(FRotator(90.f, 0, 0));
		return;
	}
	Capsule->SetCapsuleSize((bPred ? 36.f : 42.f) * S, (bPred ? 115.f : 95.f) * S);
	Capsule->SetRelativeLocation(FVector(0, 0, (LegH + 35.f) * S));
	Capsule->SetRelativeRotation(FRotator(90.f, 0, 0));   // lying along the body
}

void AXeniaCreature::Build()
{
	if (bBuilt || GetNetMode() == NM_DedicatedServer) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Hub->Sphere || !Hub->Cylinder || !Hub->Cone) return;
	bBuilt = true;
	if (Visual) { TArray<USceneComponent*> Kids; Visual->GetChildrenComponents(true, Kids); for (USceneComponent* K : Kids) K->DestroyComponent(); Visual->DestroyComponent(); }
	Legs.Reset();
	if (XeniaWild::Species(Species).bSea) { BuildSea(Hub); if (bDead) OnRep_Dead(); return; }
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	const bool bPred = Sp.bPredator;
	const float LegH = 80.f * Sp.LegLen, BodyZ = LegH + 35.f;
	Visual = Pivot(this, Root, FVector::ZeroVector);
	Visual->SetRelativeScale3D(FVector(Sp.Size));
	BodyMat = Paint(this, Sp.Body);
	UMaterialInterface* Belly = Paint(this, Sp.Belly);
	UMaterialInterface* Acc = Paint(this, Sp.Accent, Sp.bGlowAccent ? 0.35f : 0.f);
	UMaterialInterface* Dark = Paint(this, FLinearColor(0.07f, 0.05f, 0.05f));
	UMaterialInterface* Ivory = Paint(this, FLinearColor(0.92f, 0.86f, 0.7f));
	// body
	Part(this, Visual, Hub->Sphere, FVector(0, 0, BodyZ), bPred ? FVector(2.1f, 0.72f, 0.62f) : FVector(1.7f, 0.8f, 0.75f), BodyMat);
	Part(this, Visual, Hub->Sphere, FVector(0, 0, BodyZ - 14.f), bPred ? FVector(1.7f, 0.6f, 0.45f) : FVector(1.4f, 0.66f, 0.55f), Belly);
	if (Species == EXeniaSpecies::Glassback)
		for (int32 i = 0; i < 5; ++i)
			Part(this, Visual, Hub->Cone, FVector(-55.f + i * 27.f, (i % 2) ? 8.f : -8.f, BodyZ + 38.f), FVector(0.16f, 0.16f, 0.42f + 0.12f * (i == 2)), Acc, FRotator(0, 0, (i % 2) ? 14.f : -14.f));
	if (bPred)
		for (int32 i = 0; i < 4; ++i)   // a ridge of dark spines
			Part(this, Visual, Hub->Cone, FVector(-60.f + i * 32.f, 0, BodyZ + 28.f), FVector(0.12f, 0.12f, 0.3f), Dark, FRotator(-25.f, 0, 0));
	// neck and head (the head pivots: down to graze, up to look, forward to bite)
	const float NeckLen = Species == EXeniaSpecies::FenStrider ? 1.1f : (bPred ? 0.45f : 0.65f);
	Part(this, Visual, Hub->Cylinder, FVector(bPred ? 95.f : 70.f, 0, BodyZ + (bPred ? 8.f : 22.f)), FVector(0.3f, 0.3f, NeckLen), BodyMat, FRotator(bPred ? -70.f : -40.f, 0, 0));
	HeadPivot = Pivot(this, Visual, FVector(bPred ? 120.f : 85.f + 20.f * (NeckLen - 0.65f), 0, BodyZ + (bPred ? 15.f : 30.f + 45.f * (NeckLen - 0.65f))));
	Part(this, HeadPivot, Hub->Sphere, FVector(30.f, 0, 8.f), bPred ? FVector(0.75f, 0.42f, 0.36f) : FVector(0.58f, 0.36f, 0.36f), BodyMat);
	Part(this, HeadPivot, Hub->Sphere, FVector(bPred ? 70.f : 60.f, 0, -2.f), FVector(0.34f, 0.26f, 0.22f), Belly);
	if (bPred)
	{
		Part(this, HeadPivot, Hub->Cone, FVector(62.f, 0, 34.f), FVector(0.16f, 0.16f, 0.75f), Ivory, FRotator(-62.f, 0, 0));   // the horn, forward
		for (int32 s = -1; s <= 1; s += 2) Part(this, HeadPivot, Hub->Sphere, FVector(52.f, s * 14.f, 18.f), FVector(0.09f), Acc);   // eyes
	}
	else
	{
		for (int32 s = -1; s <= 1; s += 2)
			Part(this, HeadPivot, Hub->Cone, FVector(22.f, s * 13.f, 40.f), FVector(0.09f, 0.09f, Species == EXeniaSpecies::Dunehorn ? 0.5f : 0.3f), Species == EXeniaSpecies::Glassback ? Acc : Sp.Accent.R > 0.5f ? Acc : Dark, FRotator(-20.f, 0, s * 22.f));
		for (int32 s = -1; s <= 1; s += 2) Part(this, HeadPivot, Hub->Sphere, FVector(46.f, s * 15.f, 14.f), FVector(0.07f), Dark);
	}
	// legs: hip pivots with a straight leg and a hoof
	const float HipX = bPred ? 65.f : 55.f;
	for (int32 i = 0; i < 4; ++i)
	{
		USceneComponent* Hip = Pivot(this, Visual, FVector(i < 2 ? HipX : -HipX, (i % 2) ? 24.f : -24.f, LegH));
		Part(this, Hip, Hub->Cylinder, FVector(0, 0, -LegH * 0.5f), FVector(0.15f, 0.15f, LegH / 100.f), BodyMat);
		Part(this, Hip, Hub->Cylinder, FVector(0, 0, -LegH + 4.f), FVector(0.19f, 0.19f, 0.08f), Dark);
		Legs.Add(Hip);
	}
	TailPivot = Pivot(this, Visual, FVector(bPred ? -115.f : -88.f, 0, BodyZ + 10.f));
	Part(this, TailPivot, Hub->Cone, FVector(bPred ? -45.f : -22.f, 0, 0), FVector(0.12f, 0.12f, bPred ? 1.0f : 0.45f), bPred ? BodyMat : Belly, FRotator(90.f, 0, 0));
	if (bDead) OnRep_Dead();
}

// v0.17: the sea creatures, in the same flat shapes with bold colours as the land herds.
void AXeniaCreature::BuildSea(AXeniaAssetHub* Hub)
{
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	Visual = Pivot(this, Root, FVector::ZeroVector);
	BodyMat = Paint(this, Sp.Body);
	UMaterialInterface* Belly = Paint(this, Sp.Belly);
	UMaterialInterface* Acc = Paint(this, Sp.Accent, Sp.bGlowAccent ? 0.45f : 0.f);
	UMaterialInterface* Dark = Paint(this, FLinearColor(0.05f, 0.05f, 0.07f));
	UMaterialInterface* Ivory = Paint(this, FLinearColor(0.96f, 0.93f, 0.85f));
	if (Species == EXeniaSpecies::Glintfin)
	{
		Part(this, Visual, Hub->Sphere, FVector(0, 0, 0), FVector(0.95f, 0.3f, 0.42f), BodyMat);
		Part(this, Visual, Hub->Sphere, FVector(4, 0, -9), FVector(0.8f, 0.26f, 0.3f), Belly);
		Part(this, Visual, Hub->Cone, FVector(-4, 0, 22), FVector(0.3f, 0.04f, 0.34f), Acc, FRotator(20.f, 0, 0));   // dorsal fin
		Part(this, Visual, Hub->Cone, FVector(8, 22, -8), FVector(0.14f, 0.04f, 0.14f), Acc, FRotator(0, 0, -60.f));
		Part(this, Visual, Hub->Cone, FVector(8, -22, -8), FVector(0.14f, 0.04f, 0.14f), Acc, FRotator(0, 0, 60.f));
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Sphere, FVector(38, s * 12.f, 8), FVector(0.07f), Dark);
		TailPivot = Pivot(this, Visual, FVector(-42, 0, 0));
		Part(this, TailPivot, Hub->Cone, FVector(-14, 0, 0), FVector(0.34f, 0.04f, 0.3f), Acc, FRotator(90.f, 0, 0));
	}
	else if (Species == EXeniaSpecies::Lanternray)
	{
		Part(this, Visual, Hub->Sphere, FVector(0, 0, 0), FVector(1.5f, 1.9f, 0.16f), BodyMat);
		Part(this, Visual, Hub->Sphere, FVector(0, 0, -5), FVector(1.3f, 1.6f, 0.12f), Belly);
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Sphere, FVector(-12, s * 88.f, 0), FVector(0.6f, 0.8f, 0.1f), BodyMat);
		Part(this, Visual, Hub->Sphere, FVector(62, 0, 4), FVector(0.4f, 0.5f, 0.14f), BodyMat);
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Cone, FVector(80, s * 20.f, 6), FVector(0.08f, 0.08f, 0.3f), BodyMat, FRotator(-80.f, 0, 0));
		for (int32 i = 0; i < 6; ++i) Part(this, Visual, Hub->Sphere, FVector(-30.f + (i % 3) * 30.f, (i < 3 ? 1 : -1) * (24.f + (i % 3) * 8.f), 14), FVector(0.1f), Acc);   // lanterns
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Sphere, FVector(70, s * 26.f, 8), FVector(0.07f), Dark);
		TailPivot = Pivot(this, Visual, FVector(-72, 0, 0));
		Part(this, TailPivot, Hub->Cone, FVector(-70, 0, 0), FVector(0.06f, 0.06f, 1.4f), Belly, FRotator(90.f, 0, 0));
	}
	else   // Reefjaw
	{
		Part(this, Visual, Hub->Sphere, FVector(0, 0, 0), FVector(2.6f, 0.62f, 0.58f), BodyMat);
		Part(this, Visual, Hub->Sphere, FVector(10, 0, -14), FVector(2.1f, 0.55f, 0.4f), Belly);
		Part(this, Visual, Hub->Sphere, FVector(112, 0, 2), FVector(0.9f, 0.55f, 0.5f), BodyMat);
		Part(this, Visual, Hub->Cone, FVector(-5, 0, 52), FVector(0.6f, 0.07f, 0.95f), BodyMat, FRotator(12.f, 0, 0));      // the dorsal fin: the thing you see
		Part(this, Visual, Hub->Cone, FVector(-120, 0, 24), FVector(0.25f, 0.05f, 0.3f), BodyMat, FRotator(12.f, 0, 0));
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Cone, FVector(40, s * 48.f, -12), FVector(0.45f, 0.05f, 0.5f), BodyMat, FRotator(0, 0, -s * 80.f));
		for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Sphere, FVector(138, s * 26.f, 16), FVector(0.1f), Acc);   // red eyes
		HeadPivot = Pivot(this, Visual, FVector(100, 0, -14));   // the lower jaw
		Part(this, HeadPivot, Hub->Sphere, FVector(24, 0, -6), FVector(0.8f, 0.42f, 0.16f), Belly);
		for (int32 i = 0; i < 5; ++i) for (int32 s = -1; s <= 1; s += 2) Part(this, HeadPivot, Hub->Cone, FVector(8.f + i * 9.f, s * 14.f, 4.f), FVector(0.05f, 0.05f, 0.15f), Ivory);
		for (int32 i = 0; i < 4; ++i) for (int32 s = -1; s <= 1; s += 2) Part(this, Visual, Hub->Cone, FVector(112.f + i * 8.f, s * 14.f, -2.f), FVector(0.05f, 0.05f, 0.14f), Ivory, FRotator(180.f, 0, 0));
		TailPivot = Pivot(this, Visual, FVector(-135, 0, 0));
		Part(this, TailPivot, Hub->Cone, FVector(-32, 0, 14), FVector(0.7f, 0.07f, 0.55f), BodyMat, FRotator(90.f, 0, 0));
		Part(this, TailPivot, Hub->Cone, FVector(-26, 0, -12), FVector(0.4f, 0.06f, 0.35f), BodyMat, FRotator(90.f, 0, 0));
	}
}

void AXeniaCreature::AnimateSea(float Dt)
{
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	const FVector Loc = GetActorLocation();
	const float Inst = FVector::Dist2D(Loc, LastVisPos) / FMath::Max(Dt, 0.001f);
	LastVisPos = Loc;
	VisSpeed = FMath::FInterpTo(VisSpeed, FMath::Min(Inst, Sp.Run * 1.3f), Dt, 6.f);
	const float Now = GetWorld()->GetTimeSeconds();
	Phase += Dt * VisSpeed / 160.f * PI;
	if (TailPivot) TailPivot->SetRelativeRotation(FRotator(0, FMath::Sin(Now * (3.f + VisSpeed / 140.f) + GetUniqueID()) * (14.f + FMath::Min(VisSpeed / 40.f, 22.f)), 0));
	BiteAnim = FMath::Max(0.f, BiteAnim - Dt * 3.f);
	if (HeadPivot) HeadPivot->SetRelativeRotation(FRotator(-5.f + (State == S_Attack || BiteAnim > 0.f ? 38.f * FMath::Max(BiteAnim, 0.35f) : 0.f), 0, 0));   // the jaw gapes on a bite
	if (Visual)
	{
		DeadLean = FMath::FInterpTo(DeadLean, bDead ? 180.f : 0.f, Dt, 4.f);
		float Hop = 0.f;   // fleeing fish skip over the water
		if (Species == EXeniaSpecies::Glintfin && State == S_Flee && VisSpeed > 400.f) Hop = FMath::Abs(FMath::Sin(Phase * 2.f)) * 55.f;
		const float Bob = 4.f * FMath::Sin(Now * 1.7f + GetUniqueID());
		Visual->SetRelativeLocation(FVector(0, 0, Bob + Hop));
		Visual->SetRelativeRotation(FRotator(Hop > 5.f ? -18.f : 0.f, 0, DeadLean));
		Visual->SetRelativeScale3D(FVector(Sp.Size * (bHarvested ? 0.55f : 1.f)));
	}
	// a little white wake behind anything that is swimming fast
	FxT -= Dt;
	if (FxT <= 0.f && VisSpeed > 350.f && !bDead)
	{
		FxT = Species == EXeniaSpecies::Reefjaw ? 0.18f : 0.28f;
		FVector At = Loc + GetActorForwardVector() * (Species == EXeniaSpecies::Reefjaw ? 110.f : 30.f);
		if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld())) At.Z = Pl->SeaZ(At.X, At.Y) + 6.f;
		AXeniaFX::Burst(GetWorld(), At, FLinearColor(0.9f, 0.97f, 1.f), Species == EXeniaSpecies::Reefjaw ? 60.f : 28.f, 0.4f, 2);
	}
	if (HurtFlash > 0.f)
	{
		HurtFlash -= Dt;
		if (BodyMat) BodyMat->SetScalarParameterValue(TEXT("Glow"), FMath::Max(0.f, HurtFlash) * 4.f);
	}
}

void AXeniaCreature::MoveSea(float Dt)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl) return;
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	float Want = 0.f;
	switch (State)
	{
	case S_Wander: Want = Sp.Walk; break;
	case S_Flee: case S_Hunt: Want = Sp.Run; break;
	default: Want = 0.f; break;
	}
	Speed = FMath::FInterpTo(Speed, Want, Dt, Want > Speed ? (State == S_Flee || State == S_Hunt ? 5.f : 2.5f) : 6.f);
	FVector Me = GetActorLocation();
	float Yaw = GetActorRotation().Yaw;
	FVector Face = Goal;
	if (State == S_Alert) Face = FleeFrom;
	if (State == S_Attack && Prey.IsValid()) Face = Prey->GetActorLocation();
	const FVector2D To(Face - Me);
	if (To.SizeSquared() > 40.f * 40.f) Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), (State == S_Flee || State == S_Hunt ? 300.f : 100.f) * Dt);
	FVector Next = Me;
	if (Speed > 1.f)
	{
		Next = Me + FRotator(0, Yaw, 0).Vector() * Speed * Dt;
		// stay in deep water (no beaching), and the shark keeps out of the safe zone unless it is already chasing
		if (!Deep(Pl, Next.X, Next.Y, 110.f) || (IsPredator() && Xenia::InSafeZone(Next) && State != S_Hunt))
		{
			Next = Me; Speed = FMath::Max(0.f, Speed - Sp.Run * 4.f * Dt);
			Goal = State == S_Flee ? Me + (Me - FleeFrom).GetSafeNormal2D().RotateAngleAxis((GetUniqueID() & 1) ? 80.f : -80.f, FVector::UpVector) * 2500.f : PickWander();
		}
		const float Lim = XeniaWorld::WorldHalf - 2500.f;
		Next.X = FMath::Clamp(Next.X, -Lim, Lim); Next.Y = FMath::Clamp(Next.Y, -Lim, Lim);
	}
	Next.Z = Pl->SeaZ(Next.X, Next.Y) + XeniaWild::SeaOff(Species);
	SetActorLocationAndRotation(Next, FRotator(0, Yaw, 0));
}

void AXeniaCreature::OnRep_Dead()
{
	if (bDead && Capsule)
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);   // walk up to it to harvest
		Capsule->SetCollisionObjectType(ECC_PhysicsBody);                 // and drive over it
	}
}

void AXeniaCreature::PostNetReceiveLocationAndRotation()
{
	const FRepMovement& RM = GetReplicatedMovement();
	NetTarget = RM.Location; NetYaw = RM.Rotation.Yaw;
	if (!bHasNetTarget || FVector::DistSquared(NetTarget, GetActorLocation()) > 2000.f * 2000.f)
	{
		bHasNetTarget = true;
		SetActorLocationAndRotation(NetTarget, FRotator(0, NetYaw, 0));
		LastVisPos = NetTarget;
	}
}

void AXeniaCreature::SetActive(bool b)
{
	if (b == bActive) return;
	bActive = b;
	SetActorTickInterval(b ? 0.f : 1.f);
	if (!b) { Speed = 0.f; if (!bDead && State != S_Eat) State = S_Graze; }
}

bool AXeniaCreature::WetAt(const FVector& P) const
{
	return Wet(AXeniaPlanet::Get(GetWorld()), P.X, P.Y);
}

FVector AXeniaCreature::PickWander() const
{
	const AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld());
	FVector C = Home;
	if (Wild && Wild->Herds.IsValidIndex(Herd)) C = Wild->Herds[Herd].Center;
	const bool bSea = IsSea();
	if (IsCave()) return C + FVector(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 0.f);   // its own chamber
	const float R = bSea ? (IsPredator() ? 9000.f : 2200.f) : (IsPredator() ? 4500.f : 1600.f);
	for (int32 k = 0; k < 6; ++k)
	{
		const FVector P = C + FVector(FMath::FRandRange(-R, R), FMath::FRandRange(-R, R), 0.f);
		if (bSea ? (Deep(AXeniaPlanet::Get(GetWorld()), P.X, P.Y, 150.f) && !(IsPredator() && Xenia::InSafeZone(P))) : (!WetAt(P) && !(IsPredator() && Xenia::InSafeZone(P)))) return P;
	}
	return Home;
}

void AXeniaCreature::Spook(const FVector& From, float Secs, bool bTellHerd)
{
	if (!HasAuthority() || bDead || IsPredator()) return;
	const bool bWas = State == S_Flee;
	State = S_Flee; FleeFrom = From; StateT = FMath::Max(StateT * (bWas ? 1.f : 0.f), Secs);
	FVector Away = (GetActorLocation() - From).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = GetActorForwardVector();
	const float Jit = (GetUniqueID() % 7 - 3) * 6.f;   // each animal fans out a little
	Goal = GetActorLocation() + Away.RotateAngleAxis(Jit, FVector::UpVector) * 3000.f;
	if (bTellHerd && HerdSpookT <= 0.f)
	{
		HerdSpookT = 3.f;
		if (AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld())) Wild->SpookHerd(Herd, From, this);
		MulticastCall(1);
	}
}

void AXeniaCreature::Hunt(AActor* Target)
{
	if (!HasAuthority() || bDead || !IsPredator() || !Target) return;
	Prey = Target; State = S_Hunt; ChaseT = 0.f;
}

void AXeniaCreature::TickNeeds(float Dt, bool bActiveThink)
{
	if (bDead) return;
	const float Temp = XeniaWeather::TempC(GetWorld());
	const float Rain = XeniaWeather::Rain(GetWorld());
	const float Dark = XeniaCaves::DarkOf(GetWorld());
	Hunger = FMath::Min(100.f, Hunger + Dt * (IsPredator() ? 1.1f : 0.55f));
	Thirst = FMath::Min(100.f, Thirst + Dt * (Temp > 28.f ? 1.0f : 0.45f));
	Tired  = FMath::Min(100.f, Tired  + Dt * ((Rain > 0.4f || Dark > 0.55f) ? 0.7f : 0.28f));
	// only eating feeds: a grazer cropping the ground, a predator at its kill (an idle predator is not eating, so it gets hungry and hunts)
	if (State == S_Eat || (State == S_Graze && !IsPredator())) Hunger = FMath::Max(0.f, Hunger - Dt * 7.f);
	if (IsSea() || WetAt(GetActorLocation())) Thirst = FMath::Max(0.f, Thirst - Dt * 18.f);
	if (State == S_Sleep) { Tired = FMath::Max(0.f, Tired - Dt * 10.f); }
	(void)bActiveThink;
}

void AXeniaCreature::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasAuthority() && !bDead)
	{
		TickNeeds(Dt, bActive);
		if (bActive)
		{
			HerdSpookT -= Dt; AttackCd -= Dt;
			ThinkT -= Dt;
			if (ThinkT <= 0.f) { ThinkT = 0.25f; if (IsPredator()) ThinkPredator(); else ThinkGrazer(); }
			MoveServer(Dt);
		}
	}
	else if (bHasNetTarget && !bDead)
	{
		SetActorLocation(FMath::VInterpTo(GetActorLocation(), NetTarget, Dt, 8.f));
		SetActorRotation(FRotator(0, FMath::FixedTurn(GetActorRotation().Yaw, NetYaw, 360.f * Dt), 0));
	}
	if (GetNetMode() != NM_DedicatedServer) Animate(Dt);
}

void AXeniaCreature::ThinkGrazer()
{
	AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld());
	const FVector Me = GetActorLocation();
	const float Step = 0.25f;
	StateT -= Step; CallT -= Step;
	// the closest person (running or driving scares from further away)
	AXeniaCharacter* H = nullptr; float HD = 1e9f;
	if (Wild) for (const TWeakObjectPtr<AXeniaCharacter>& W : Wild->Humans) if (AXeniaCharacter* C = W.Get(); HumanOk(C)) { const float D = FVector::Dist2D(C->GetActorLocation(), Me); if (D < HD) { HD = D; H = C; } }
	const bool bFast = H && (H->GetVelocity().Size2D() > 450.f || H->Vehicle != nullptr);
	if (H && HD < (bFast ? 2800.f : 1500.f)) { Spook(H->GetActorLocation(), FMath::FRandRange(6.f, 9.f), true); }
	else if (Wild && State != S_Flee)
		for (const TWeakObjectPtr<AXeniaCreature>& W : Wild->All)
			if (const AXeniaCreature* C = W.Get(); C && C->IsPredator() && C->IsSea() == IsSea() && !C->bDead && FVector::DistSquared2D(C->GetActorLocation(), Me) < 3000.f * 3000.f) { Spook(C->GetActorLocation(), 8.f, true); break; }
	const float Dark = XeniaCaves::DarkOf(GetWorld());
	if (State != S_Flee && State != S_Alert)
	{
		if ((Tired > 75.f || (Dark > 0.55f && Tired > 20.f)) && !IsSea())
		{ State = S_Sleep; Goal = Home; StateT = 10.f; return; }
		if (Thirst > 70.f && !IsSea() && !IsCave())
		{
			State = S_Wander; StateT = 8.f;
			Goal = Me + FVector(FMath::FRandRange(-2500.f, 2500.f), FMath::FRandRange(-2500.f, 2500.f), 0.f);
		}
	}
	switch (State)
	{
	case S_Sleep:
		if (StateT <= 0.f && Tired < 35.f && Dark < 0.45f) { State = S_Graze; StateT = FMath::FRandRange(3.f, 7.f); }
		break;
	case S_Flee:
		if (StateT <= 0.f) { State = S_Alert; StateT = 2.5f; break; }
		if (FVector::Dist2D(Goal, Me) < 800.f) Goal = Me + (Me - FleeFrom).GetSafeNormal2D() * 3000.f;
		break;
	case S_Alert:
		if (H && HD < 3000.f) { FleeFrom = H->GetActorLocation(); StateT = FMath::Max(StateT, 1.f); }
		if (StateT <= 0.f) { State = S_Graze; StateT = FMath::FRandRange(3.f, 7.f); }
		break;
	case S_Wander:
		if (H && HD < 3000.f) { State = S_Alert; StateT = 2.5f; FleeFrom = H->GetActorLocation(); break; }
		if (StateT <= 0.f || FVector::Dist2D(Goal, Me) < 120.f) { State = S_Graze; StateT = FMath::FRandRange(3.f, 8.f); }
		break;
	default:   // grazing
		State = S_Graze;
		if (H && HD < 3000.f) { State = S_Alert; StateT = 2.5f; FleeFrom = H->GetActorLocation(); break; }
		if (StateT <= 0.f) { State = S_Wander; Goal = PickWander(); StateT = FMath::FRandRange(4.f, 9.f); }
		break;
	}
	if (CallT <= 0.f)
	{
		CallT = FMath::FRandRange(12.f, 35.f);
		if (H && HD < 9000.f && (State == S_Graze || State == S_Wander)) MulticastCall(0);
	}
}

void AXeniaCreature::ThinkPredator()
{
	AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld());
	const FVector Me = GetActorLocation();
	const float Step = 0.25f;
	StateT -= Step; CallT -= Step;
	auto Valid = [&](AActor* A) -> bool
	{
		if (!A) return false;
		if (const AXeniaCharacter* C = Cast<AXeniaCharacter>(A))
		{
			if (!HumanOk(C) || Xenia::InSafeZone(C->GetActorLocation())) return false;
			if (IsSea()) return (C->Vehicle && C->Vehicle->IsBoat()) || WetAt(C->GetActorLocation());   // swimmers, waders and anyone in a boat
			return !C->Vehicle;
		}
		if (const AXeniaCreature* C = Cast<AXeniaCreature>(A)) return !C->bDead && C != this && C->IsSea() == IsSea();
		return false;
	};
	AActor* P = Prey.Get();
	if (AActor* A = Attacker.Get(); Valid(A) && FVector::Dist2D(A->GetActorLocation(), Me) < 15000.f) P = A;   // whoever shot it
	else Attacker = nullptr;
	if (P && !Valid(P))
	{
		if (const AXeniaCreature* C = Cast<AXeniaCreature>(P); C && C->bDead) { State = S_Eat; StateT = 15.f; Goal = Me; }   // its kill
		P = nullptr;
	}
	if (P && (FVector::Dist2D(P->GetActorLocation(), Me) > 9000.f || ChaseT > 35.f)) { P = nullptr; Attacker = nullptr; State = S_Wander; Goal = PickWander(); StateT = 8.f; }
	if (!P && Wild)
	{
		float Best = 1e9f;   // a person who walks up is fair game, even mid-meal
		for (const TWeakObjectPtr<AXeniaCharacter>& W : Wild->Humans)
			if (AXeniaCharacter* C = W.Get(); Valid(C)) { const float D = FVector::Dist2D(C->GetActorLocation(), Me); if (D < (IsSea() ? 4500.f : 2500.f) && D < Best) { Best = D; P = C; } }
		if (!P && State != S_Eat && StateT <= 0.f)
			for (const TWeakObjectPtr<AXeniaCreature>& W : Wild->All)
				if (AXeniaCreature* C = W.Get(); C && !C->IsPredator() && Valid(C)) { const float D = FVector::Dist2D(C->GetActorLocation(), Me); if (D < 6000.f && D < Best) { Best = D; P = C; } }
		// v0.24: rival predators of the same kind fight when both are hungry
		if (!P && Hunger > 60.f)
			for (const TWeakObjectPtr<AXeniaCreature>& W : Wild->All)
				if (AXeniaCreature* C = W.Get(); C && C != this && C->Species == Species && C->Herd != Herd && Valid(C) && C->Hunger > 40.f)
				{ const float D = FVector::Dist2D(C->GetActorLocation(), Me); if (D < 5000.f && D < Best) { Best = D; P = C; } }
		if (P) ChaseT = 0.f;
	}
	Prey = P;
	if (P)
	{
		const AXeniaCharacter* PH = Cast<AXeniaCharacter>(P);
		const float Reach = Radius() + (Cast<AXeniaCreature>(P) ? Cast<AXeniaCreature>(P)->Radius() : 45.f) + 140.f + (PH && PH->Vehicle ? 230.f : 0.f);
		const float D = FVector::Dist2D(P->GetActorLocation(), Me);
		const bool bLevel = FMath::Abs(P->GetActorLocation().Z - (Cast<AXeniaCharacter>(P) ? 90.f : 0.f) - Me.Z) < 260.f;   // no biting from the top of a cliff
		ChaseT += Step;
		Goal = P->GetActorLocation();
		State = D < Reach && bLevel ? S_Attack : S_Hunt;
		if (State == S_Attack && AttackCd <= 0.f)
		{
			AttackCd = 1.1f; ++Bites;
			const bool bHuman = Cast<AXeniaCharacter>(P) != nullptr;
			P->TakeDamage(bHuman ? (IsSea() ? 22.f : 18.f) : 45.f, FDamageEvent(), nullptr, this);
			MulticastCall(3);
			UE_LOG(LogXeniaWild, Log, TEXT("XeniaWild bite %s -> %s"), SpeciesName(), *(bHuman ? Cast<AXeniaCharacter>(P)->DisplayName() : FString(Cast<AXeniaCreature>(P)->SpeciesName())));
		}
		if (CallT <= 0.f) { CallT = FMath::FRandRange(6.f, 12.f); MulticastCall(2); }
		return;
	}
	switch (State)
	{
	case S_Eat:
		if (StateT <= 0.f) { State = S_Wander; Goal = PickWander(); StateT = 20.f; }   // not hungry for a while
		break;
	case S_Wander:
		if (StateT <= 0.f || FVector::Dist2D(Goal, Me) < 200.f) { State = S_Graze; StateT = FMath::FRandRange(4.f, 9.f); }
		break;
	default:
		State = S_Graze;
		if (StateT <= 0.f) { State = S_Wander; Goal = PickWander(); StateT = FMath::FRandRange(8.f, 16.f); }
		break;
	}
	if (CallT <= 0.f)
	{
		CallT = FMath::FRandRange(14.f, 30.f);
		bool bNear = false;
		if (Wild) for (const TWeakObjectPtr<AXeniaCharacter>& W : Wild->Humans) if (const AXeniaCharacter* C = W.Get(); HumanOk(C) && FVector::Dist2D(C->GetActorLocation(), Me) < 8000.f) bNear = true;
		if (bNear) MulticastCall(2);   // you hear it before you see it
	}
}

void AXeniaCreature::MoveServer(float Dt)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl) return;
	if (IsSea()) { MoveSea(Dt); return; }
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	if (IsSky())
	{
		float Want = 0.f;
		if (State == S_Wander) Want = Sp.Walk;
		else if (State == S_Flee || State == S_Hunt) Want = Sp.Run;
		Speed = FMath::FInterpTo(Speed, Want, Dt, 3.f);
		FVector Me = GetActorLocation();
		float Yaw = GetActorRotation().Yaw;
		const FVector2D To(Goal - Me);
		if (To.SizeSquared() > 40.f * 40.f) Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), 180.f * Dt);
		FVector Next = Me;
		if (Speed > 1.f) Next = Me + FRotator(0, Yaw, 0).Vector() * Speed * Dt;
		const float Ground = GroundAt(GetWorld(), Pl, Next.X, Next.Y, this);
		const float Alt = State == S_Sleep ? Ground + 280.f : (Home.Z > Ground + 400.f ? Home.Z : Ground + 1400.f);
		Next.Z = FMath::FInterpTo(Me.Z, Alt, Dt, 1.4f);
		const float Lim = XeniaWorld::WorldHalf - 2500.f;
		Next.X = FMath::Clamp(Next.X, -Lim, Lim); Next.Y = FMath::Clamp(Next.Y, -Lim, Lim);
		SetActorLocationAndRotation(Next, FRotator(0, Yaw, 0));
		return;
	}
	float Want = 0.f;
	switch (State)
	{
	case S_Wander: Want = Sp.Walk; break;
	case S_Flee: Want = Sp.Run; break;
	case S_Hunt: Want = Sp.Run; break;
	default: Want = 0.f; break;
	}
	Speed = FMath::FInterpTo(Speed, Want, Dt, Want > Speed ? (State == S_Flee || State == S_Hunt ? 5.f : 2.5f) : 6.f);
	FVector Me = GetActorLocation();
	float Yaw = GetActorRotation().Yaw;
	FVector Face = Goal;
	if (State == S_Alert) Face = FleeFrom;
	if (State == S_Attack && Prey.IsValid()) Face = Prey->GetActorLocation();
	const FVector2D To(Face - Me);
	if (To.SizeSquared() > 40.f * 40.f) Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), (State == S_Flee || State == S_Hunt ? 420.f : 140.f) * Dt);
	FVector Next = Me;
	if (Speed > 1.f)
	{
		Next = Me + FRotator(0, Yaw, 0).Vector() * Speed * Dt;
		// no swimming, no climbing cliffs (mesas, crater walls), and predators keep out of the safe zone unless chasing
		// a cave creature walks the cave floor it is on (the planet's surface is far over its head); no floor ahead is a wall
		float GZ = 0.f;
		const bool bFloor = IsCave() ? CaveFloorNear(GetWorld(), Next.X, Next.Y, Me.Z + 1.f, 90.f, 200.f, GZ) : (GZ = GroundAt(GetWorld(), Pl, Next.X, Next.Y, this), true);
		const float Rise = bFloor ? GZ - Me.Z : 1e9f;
		if ((!IsCave() && WetAt(Next)) || Rise > 45.f + 1.2f * FVector::Dist2D(Next, Me) || (IsPredator() && Xenia::InSafeZone(Next) && State != S_Hunt))
		{
			Next = Me; Speed = FMath::Max(0.f, Speed - Sp.Run * 4.f * Dt);   // frame-rate independent
			Goal = State == S_Flee ? Me + (Me - FleeFrom).GetSafeNormal2D().RotateAngleAxis((GetUniqueID() & 1) ? 80.f : -80.f, FVector::UpVector) * 2500.f : PickWander();   // fleeing into a wall or water: break sideways
		}
		else Next.Z = GZ;
		const float Lim = XeniaWorld::WorldHalf - 2500.f;
		Next.X = FMath::Clamp(Next.X, -Lim, Lim); Next.Y = FMath::Clamp(Next.Y, -Lim, Lim);
	}
	else
	{
		GroundT -= Dt;   // standing: re-settle on the ground now and then (dug voxels, a buggy parked on the spot)
		if (GroundT <= 0.f)
		{
			GroundT = 1.f;
			float Fz;
			if (!IsCave()) Next.Z = GroundAt(GetWorld(), Pl, Me.X, Me.Y, this);
			else if (CaveFloorNear(GetWorld(), Me.X, Me.Y, Me.Z + 1.f, 90.f, 600.f, Fz)) Next.Z = Fz;   // the floor dug out from under it: drop to the next
		}
	}
	SetActorLocationAndRotation(Next, FRotator(0, Yaw, 0));
}

void AXeniaCreature::Animate(float Dt)
{
	if (!bBuilt) { Build(); if (!bBuilt) return; }
	if (IsSea()) { AnimateSea(Dt); return; }
	const XeniaWild::FSpecies& Sp = XeniaWild::Species(Species);
	const FVector Loc = GetActorLocation();
	const float Inst = FVector::Dist2D(Loc, LastVisPos) / FMath::Max(Dt, 0.001f);
	LastVisPos = Loc;
	VisSpeed = FMath::FInterpTo(VisSpeed, FMath::Min(Inst, Sp.Run * 1.3f), Dt, 6.f);
	const float Stride = 170.f * Sp.LegLen * Sp.Size;
	Phase += Dt * VisSpeed / Stride * PI;
	const float Amp = FMath::Clamp(VisSpeed / (Sp.Run * 0.5f), 0.f, 1.f) * 38.f;
	const bool bGallop = VisSpeed > Sp.Walk * 2.f;
	for (int32 i = 0; i < Legs.Num(); ++i)
	{
		// walk: diagonal pairs; gallop: front pair then back pair
		const float Off = bGallop ? (i < 2 ? 0.f : PI) + (i % 2) * 0.35f : ((i == 0 || i == 3) ? 0.f : PI);
		if (Legs[i]) Legs[i]->SetRelativeRotation(FRotator(FMath::Sin(Phase + Off) * Amp, 0, 0));
	}
	// head: down to graze or eat, up and still when alert, a lunge on a bite
	BiteAnim = FMath::Max(0.f, BiteAnim - Dt * 3.f);
	float HeadPitch = 0.f;
	if (State == S_Graze || State == S_Eat) HeadPitch = -55.f + 8.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.f + GetUniqueID());
	else if (State == S_Alert) HeadPitch = 18.f;
	else if (State == S_Flee || State == S_Hunt) HeadPitch = -10.f;
	if (HeadPivot)
	{
		const FRotator Cur = HeadPivot->GetRelativeRotation();
		HeadPivot->SetRelativeRotation(FRotator(FMath::FInterpTo(Cur.Pitch, HeadPitch, Dt, 4.f), 0, 0));
		HeadPivot->SetRelativeLocation(HeadPivot->GetRelativeLocation() * FVector(0, 1, 1) + FVector((Sp.bPredator ? 120.f : 85.f) + BiteAnim * 30.f, 0, 0) + FVector(Species == EXeniaSpecies::FenStrider ? 9.f : 0.f, 0, 0));
	}
	if (TailPivot) TailPivot->SetRelativeRotation(FRotator(0, FMath::Sin(GetWorld()->GetTimeSeconds() * (VisSpeed > 50.f ? 9.f : 2.5f) + GetUniqueID()) * 18.f, 0));
	// body bob when running; dead: roll onto the side
	if (Visual)
	{
		DeadLean = FMath::FInterpTo(DeadLean, bDead ? 88.f : 0.f, Dt, 5.f);
		const float Bob = bGallop ? FMath::Abs(FMath::Sin(Phase)) * 10.f : 0.f;
		Visual->SetRelativeLocation(FVector(0, 0, Bob + (bDead ? -25.f * Sp.Size * (DeadLean / 88.f) : 0.f)));
		Visual->SetRelativeRotation(FRotator(0, 0, DeadLean));
		Visual->SetRelativeScale3D(FVector(Sp.Size * (bHarvested ? 0.55f : 1.f)));
	}
	if (HurtFlash > 0.f)
	{
		HurtFlash -= Dt;
		if (BodyMat) BodyMat->SetScalarParameterValue(TEXT("Glow"), FMath::Max(0.f, HurtFlash) * 4.f);
	}
}

void AXeniaCreature::MulticastCall_Implementation(uint8 Kind)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const float Sz = XeniaWild::Species(Species).Size;
	const FVector At = GetActorLocation() + FVector(0, 0, 120.f * Sz);
	switch (Kind)
	{
	case 0: XeniaSynth::PlayAt(this, XeniaSynth::GrazerCall, At, 0.55f, FMath::FRandRange(0.9f, 1.1f) / Sz); break;
	case 1: XeniaSynth::PlayAt(this, XeniaSynth::GrazerCall, At, 0.8f, 1.5f / Sz); break;   // alarm: a sharp, high hoot
	case 2: XeniaSynth::PlayAt(this, XeniaSynth::Growl, At, 0.9f, FMath::FRandRange(0.9f, 1.05f), true); break;
	case 3: BiteAnim = 1.f; XeniaSynth::PlayAt(this, XeniaSynth::Growl, At, 0.7f, 1.4f); break;
	default: break;
	}
}

void AXeniaCreature::MulticastHurt_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	HurtFlash = 0.18f;
	XeniaSynth::PlayAt(this, IsPredator() ? XeniaSynth::Growl : XeniaSynth::Yelp, GetActorLocation() + FVector(0, 0, 100.f), 0.7f, IsPredator() ? 1.25f : FMath::FRandRange(0.9f, 1.1f));
}

float AXeniaCreature::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || bDead || Amount <= 0.f) return 0.f;
	AXeniaCharacter* Shooter = Cast<AXeniaCharacter>(Causer);
	if (!Shooter && Causer) Shooter = Cast<AXeniaCharacter>(Causer->GetOwner());
	bool bCrit = false;
	FVector HitAt = GetActorLocation() + FVector(0, 0, 100.f);
	if (Ev.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PD = static_cast<const FPointDamageEvent&>(Ev);
		HitAt = PD.HitInfo.ImpactPoint;
		const FVector Local = GetActorTransform().InverseTransformPosition(HitAt);
		bCrit = Local.X > (IsSea() ? 50.f : 85.f) * XeniaWild::Species(Species).Size;   // the head end
		if (bCrit) Amount *= Shooter ? Shooter->Weapon().CritMult : 2.f;
	}
	Amount = FMath::Min(Amount, Health);
	Health -= Amount;
	if (Shooter && Shooter->IsPlayerControlled() && Amount > 0.5f) Shooter->ClientHitConfirmed(bCrit, Health <= 0.f, HitAt, this, Amount, 0);
	MulticastHurt();
	if (Health <= 0.f) { Die(Causer); return Amount; }
	if (IsPredator()) { if (Causer && Causer != this) Attacker = Shooter ? (AActor*)Shooter : Causer; }
	else Spook(Causer ? Causer->GetActorLocation() : GetActorLocation() - GetActorForwardVector() * 500.f, 9.f, true);
	return Amount;
}

void AXeniaCreature::Die(AActor* Killer)
{
	if (bDead) return;
	bDead = true; State = S_Dead; Speed = 0.f; Prey = nullptr; Attacker = nullptr;
	OnRep_Dead();
	SetActorTickInterval(0.f);
	SetLifeSpan(300.f);
	if (AXeniaCreature* K = Cast<AXeniaCreature>(Killer)) ++K->Kills;
	if (!IsPredator()) if (AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld())) Wild->SpookHerd(Herd, GetActorLocation(), this);
	const AXeniaCharacter* KC = Cast<AXeniaCharacter>(Killer);
	UE_LOG(LogXeniaWild, Log, TEXT("XeniaWild kill %s by %s at %s area=%s"), SpeciesName(), KC ? *KC->DisplayName() : *GetNameSafe(Killer ? Killer->GetClass() : nullptr), *GetActorLocation().ToCompactString(), *XeniaWorld::AreaName(GetActorLocation()));
}

void AXeniaCreature::Harvest(AXeniaCharacter* By)
{
	if (!HasAuthority() || !bDead || bHarvested || !By || By->bDead) return;
	if (FVector::Dist2D(By->GetActorLocation(), GetActorLocation()) > HarvestRange + Radius() + 150.f + (By->Vehicle ? 300.f : 0.f)) return;
	bHarvested = true;
	TArray<TPair<int32, int32>> Loot;
	switch (Species)
	{
	case EXeniaSpecies::Dunehorn:   Loot = { { Xenia::IT_Meat, 2 }, { Xenia::IT_Hide, 2 } }; break;
	case EXeniaSpecies::Glassback:  Loot = { { Xenia::IT_Meat, 1 }, { Xenia::IT_Hide, 1 }, { Xenia::IT_Shard, FMath::RandRange(2, 3) } }; break;
	case EXeniaSpecies::FenStrider: Loot = { { Xenia::IT_Meat, 2 }, { Xenia::IT_Hide, 1 } }; break;
	case EXeniaSpecies::Glintfin:   Loot = { { Xenia::IT_Meat, 1 } }; break;
	case EXeniaSpecies::Lanternray: Loot = { { Xenia::IT_Meat, 1 }, { Xenia::IT_Hide, 1 }, { Xenia::IT_Shard, FMath::RandRange(3, 4) } }; break;
	case EXeniaSpecies::Reefjaw:    Loot = { { Xenia::IT_Meat, 2 }, { Xenia::IT_Hide, 3 }, { Xenia::IT_Shard, 2 } }; break;
	case EXeniaSpecies::Windkite:   Loot = { { Xenia::IT_Meat, 1 }, { Xenia::IT_Hide, 1 } }; break;
	case EXeniaSpecies::Gloomite:   Loot = { { Xenia::IT_Meat, 1 }, { Xenia::IT_Shard, 2 } }; break;
	default:                        Loot = { { Xenia::IT_Meat, 2 }, { Xenia::IT_Hide, 3 }, { Xenia::IT_Horn, 1 } }; break;
	}
	FString Got;
	for (const TPair<int32, int32>& L : Loot)
	{
		const FXeniaItem It = Xenia::MakeItem(L.Key, L.Value);
		if (!By->bItems || !By->AddItem(It, TEXT("harvest")))
		{
			// no room: it waits on the ground for you
			const FVector At = GetActorLocation() + FVector(FMath::FRandRange(-80.f, 80.f), FMath::FRandRange(-80.f, 80.f), 40.f);
			if (AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(At)))
			{
				D->ItemKind = (uint8)L.Key; D->ItemCount = L.Value; D->For = By;
				D->FinishSpawning(FTransform(At));
			}
		}
		Got += FString::Printf(TEXT("%s%d %s"), Got.IsEmpty() ? TEXT("") : TEXT(", "), L.Value, Xenia::ItemName(L.Key));
	}
	By->ClientBaseMsg(FString::Printf(TEXT("Harvested the %s: %s"), SpeciesName(), *Got), true);
	UE_LOG(LogXeniaWild, Log, TEXT("XeniaWild harvest %s by %s: %s"), SpeciesName(), *By->DisplayName(), *Got);
	SetLifeSpan(6.f);
}

// ------------------------------------------------------------------ the herds
AXeniaWildlife::AXeniaWildlife()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

AXeniaWildlife* AXeniaWildlife::Get(const UWorld* W)
{
	if (!W) return nullptr;
	static TWeakObjectPtr<AXeniaWildlife> Cached;
	if (Cached.IsValid() && Cached->GetWorld() == W) return Cached.Get();
	TActorIterator<AXeniaWildlife> It(const_cast<UWorld*>(W));
	Cached = It ? *It : nullptr;
	return Cached.Get();
}

int32 AXeniaWildlife::CountAlive(const UWorld* W, int32 S)
{
	int32 N = 0;
	if (W) for (TActorIterator<AXeniaCreature> It(const_cast<UWorld*>(W)); It; ++It) if (!It->bDead && (S < 0 || (int32)It->Species == S)) ++N;
	return N;
}

AXeniaCreature* AXeniaWildlife::SpawnOne(EXeniaSpecies S, const FVector& At, int32 HerdIdx)
{
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	FVector P = At;
	if (Pl)
	{
		if (XeniaWild::Species(S).bSea) P.Z = Pl->SeaZ(P.X, P.Y) + XeniaWild::SeaOff(S);
		else if (XeniaWild::Species(S).bCave) { /* keep the chamber height passed in */ }
		else if (XeniaWild::Species(S).bSky) P.Z = GroundAt(W, Pl, P.X, P.Y) + 1400.f;
		else P.Z = GroundAt(W, Pl, P.X, P.Y);
	}
	AXeniaCreature* C = W->SpawnActorDeferred<AXeniaCreature>(AXeniaCreature::StaticClass(), FTransform(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), P), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!C) return nullptr;
	C->Species = S; C->Herd = HerdIdx; C->Home = Herds.IsValidIndex(HerdIdx) ? Herds[HerdIdx].Home : P;
	if (XeniaWild::Species(S).bSky) C->Home.Z = P.Z;
	if (XeniaWild::Species(S).bCave) C->Home = P;
	C->FinishSpawning(FTransform(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), P));
	All.Add(C);
	++NumSpawned;
	return C;
}

void AXeniaWildlife::SpawnAll(UWorld* W)
{
	if (!W || Get(W)) return;
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Pl) return;
	AXeniaWildlife* Wild = W->SpawnActor<AXeniaWildlife>();
	if (!Wild) return;
	FRandomStream R(15015);
	auto AddHerd = [&](EXeniaSpecies S, const FVector2D& XY, int32 N, const TCHAR* Where)
	{
		// a dry, fairly flat home (not a mesa top or a crater wall): spiral out until the ground around is level
		FVector Home = Pl->DryLandNear(XY, 200.f);
		for (int32 k = 0; k < 24; ++k)
		{
			const float A = k * 2.4f, Rr = 1500.f * k;
			const FVector C = k == 0 ? Home : Pl->DryLandNear(XY + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr, 200.f);
			const float Z0 = GroundAt(W, Pl, C.X, C.Y);
			float MaxD = 0.f;
			for (int32 d = 0; d < 8; ++d) { const float B = d * PI / 4.f; MaxD = FMath::Max(MaxD, FMath::Abs(GroundAt(W, Pl, C.X + FMath::Cos(B) * 1500.f, C.Y + FMath::Sin(B) * 1500.f) - Z0)); }
			if (MaxD < 300.f && !Wet(Pl, C.X, C.Y)) { Home = C; break; }
		}
		FHerd H{ S, Home, Home, N, 0.f, Where };
		const int32 Idx = Wild->Herds.Add(H);
		const float Spread = XeniaWild::Species(S).bPredator ? 0.f : 900.f;
		for (int32 i = 0; i < N; ++i)
		{
			FVector P = Home + FVector(R.FRandRange(-Spread, Spread), R.FRandRange(-Spread, Spread), 0.f);
			if (Wet(Pl, P.X, P.Y)) P = Home;
			Wild->SpawnOne(S, P, Idx);
		}
	};
	auto GrazerFor = [](EXeniaBiome B)
	{
		if (B == EXeniaBiome::SaltFlats || B == EXeniaBiome::CrystalForest || B == EXeniaBiome::Volcanic || B == EXeniaBiome::FrozenPeaks) return EXeniaSpecies::Glassback;
		if (B == EXeniaBiome::Swamp || B == EXeniaBiome::Coast || B == EXeniaBiome::GlowJungle || B == EXeniaBiome::MushroomGrove) return EXeniaSpecies::FenStrider;
		return EXeniaSpecies::Dunehorn;
	};
	// every grazer gets at least one herd in its own country, however the random spots fall
	{
		FRandomStream Rg(XeniaWorld::GetSeed() ^ 0x6A2D);
		const EXeniaSpecies Grazers[] = { EXeniaSpecies::Dunehorn, EXeniaSpecies::Glassback, EXeniaSpecies::FenStrider };
		for (EXeniaSpecies Gz : Grazers)
			for (int32 k = 0; k < 600; ++k)
			{
				const float Ang = Rg.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(Rg.FRandRange(0.02f, 0.85f)) * XeniaWorld::WorldHalf;
				const FVector2D XY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
				const EXeniaBiome B = XeniaWorld::BiomeAt(XY.X, XY.Y);
				if (B == EXeniaBiome::Ocean || GrazerFor(B) != Gz) continue;
				AddHerd(Gz, XY, Rg.RandRange(4, 7), XeniaWorld::BiomeInfo(B).Name);
				break;
			}
	}
	// Rule-driven wildlife distribution across procedural biomes and open waters
	FRandomStream Rs(XeniaWorld::GetSeed() ^ 0x5177);
	for (int32 Sample = 0; Sample < 28 && Wild->Herds.Num() < 24; ++Sample)
	{
		const float Ang = Rs.FRandRange(0.f, 2.f * PI);
		const float Rad = FMath::Sqrt(Rs.FRandRange(0.02f, 0.85f)) * XeniaWorld::WorldHalf;
		const FVector2D XY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		const EXeniaBiome B = XeniaWorld::BiomeAt(XY.X, XY.Y);
		const TCHAR* Nm = XeniaWorld::BiomeInfo(B).Name;
		if (B == EXeniaBiome::Ocean)
		{
			FVector Spot;
			if (!AXeniaBuggy::WaterSpotNear(W, XY, 260.f, 30000.f, Spot)) continue;
			const int32 Roll = Sample % 5;
			const EXeniaSpecies Sp = (Roll == 0) ? EXeniaSpecies::Reefjaw : ((Roll == 1) ? EXeniaSpecies::Lanternray : EXeniaSpecies::Glintfin);
			const int32 Count = (Sp == EXeniaSpecies::Reefjaw) ? 1 : ((Sp == EXeniaSpecies::Lanternray) ? 2 : 6);
			FHerd H{ Sp, Spot, Spot, Count, 0.f, Nm };
			const int32 Idx = Wild->Herds.Add(H);
			const float Spread = Sp == EXeniaSpecies::Reefjaw ? 0.f : 700.f;
			for (int32 i = 0; i < Count; ++i)
			{
				FVector P = Spot + FVector(R.FRandRange(-Spread, Spread), R.FRandRange(-Spread, Spread), 0.f);
				if (!Deep(Pl, P.X, P.Y, 150.f)) P = Spot;
				Wild->SpawnOne(Sp, P, Idx);
			}
			continue;
		}
		const EXeniaSpecies G = GrazerFor(B);
		bool bPred = false;
		bPred = (B == EXeniaBiome::RustBadlands || B == EXeniaBiome::Volcanic || B == EXeniaBiome::CrystalForest || B == EXeniaBiome::EmberSteppe || B == EXeniaBiome::GlowJungle || B == EXeniaBiome::FrozenPeaks);
		AddHerd(G, XY, R.RandRange(4, 7), Nm);
		if (bPred && (Sample % 2 == 0)) AddHerd(EXeniaSpecies::Stalkhorn, XY + FVector2D(3500.f, -3500.f), 1, Nm);
	}
	// Windkites ride the updrafts over the highest dry ground (ridges, highlands, barrens): the tallest few spots found, kept well apart
	{
		FRandomStream Rk(XeniaWorld::GetSeed() ^ 0x4B17E);
		TArray<FVector> Tops;
		for (int32 k = 0; k < 400; ++k)
		{
			const float Ang = Rk.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(Rk.FRandRange(0.01f, 0.85f)) * XeniaWorld::WorldHalf;
			const FVector2D XY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
			const float H = XeniaWorld::LandHeight(XY.X, XY.Y);
			if (H < 300.f || Wet(Pl, XY.X, XY.Y)) continue;
			Tops.Add(FVector(XY, H));
		}
		Tops.Sort([](const FVector& A, const FVector& B) { return A.Z > B.Z; });
		TArray<FVector2D> Flocks;
		for (const FVector& T : Tops)
		{
			if (Flocks.Num() >= 4) break;
			bool bNear = false; for (const FVector2D& F : Flocks) bNear |= FVector2D::Distance(F, FVector2D(T)) < 40000.f;
			if (bNear) continue;
			Flocks.Add(FVector2D(T));
			AddHerd(EXeniaSpecies::Windkite, FVector2D(T), 2 + (Flocks.Num() % 2), XeniaWorld::BiomeInfo(XeniaWorld::BiomeAt(T.X, T.Y)).Name);
		}
	}
	// Reefjaws patrol deep open water (deeper than 5 m), each its own range, well apart
	{
		FRandomStream Rj(XeniaWorld::GetSeed() ^ 0x5EA7A);
		int32 Sharks = 0; for (const FHerd& H : Wild->Herds) Sharks += H.Species == EXeniaSpecies::Reefjaw;
		TArray<FVector2D> Ranges;
		for (int32 k = 0; k < 600 && Sharks < 3; ++k)
		{
			const float Ang = Rj.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(Rj.FRandRange(0.01f, 0.85f)) * XeniaWorld::WorldHalf;
			const FVector2D XY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
			if (!Deep(Pl, XY.X, XY.Y, 500.f)) continue;
			bool bNear = false; for (const FVector2D& F : Ranges) bNear |= FVector2D::Distance(F, XY) < 60000.f;
			for (const FHerd& H : Wild->Herds) bNear |= H.Species == EXeniaSpecies::Reefjaw && FVector2D::Distance(FVector2D(H.Home), XY) < 60000.f;
			if (bNear) continue;
			Ranges.Add(XY);
			const FVector Spot(XY, Pl->SeaZ(XY.X, XY.Y));
			FHerd H{ EXeniaSpecies::Reefjaw, Spot, Spot, 1, 0.f, TEXT("the open sea") };
			Wild->SpawnOne(EXeniaSpecies::Reefjaw, Spot, Wild->Herds.Add(H));
			++Sharks;
		}
	}
	// Gloomites nest in real cave chambers: open air on rock, with headroom, at least 3 m under the land (found from the voxel rules)
	{
		FRandomStream Rg(XeniaWorld::GetSeed() ^ 0x6100A);
		TArray<FVector> Nests;
		const float Cell = (float)AXeniaVoxelField::CellCm;
		const AXeniaVoxelField* V = AXeniaVoxelField::Get(W);
		for (int32 k = 0; k < 700 && Nests.Num() < 6 && V && V->IsReady(); ++k)
		{
			const float Ang = Rg.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(Rg.FRandRange(0.005f, 0.85f)) * XeniaWorld::WorldHalf;
			const FVector2D XY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
			if (!V->ContainsXY(XY.X, XY.Y)) continue;
			bool bNear = false; for (const FVector& N : Nests) bNear |= FVector2D::Distance(FVector2D(N), XY) < 25000.f;
			if (bNear) continue;
			const float Top = V->SurfaceZ(XY.X, XY.Y);
			float Fz;
			if (!CaveFloorNear(W, XY.X, XY.Y, Top - 300.f, 0.f, 2400.f, Fz)) continue;
			if (Top - Fz < 300.f + Cell || XeniaCaves::Underground(W, FVector(XY, Fz + 100.f)) == false) continue;
			// a chamber, not a crack: room to move on the same floor a couple of metres each way
			int32 Room = 0; float Gz;
			for (int32 d = 0; d < 4; ++d)
				Room += CaveFloorNear(W, XY.X + FMath::Cos(d * HALF_PI) * 200.f, XY.Y + FMath::Sin(d * HALF_PI) * 200.f, Fz + 1.f, 90.f, 120.f, Gz) ? 1 : 0;
			if (Room < 3) continue;
			Nests.Add(FVector(XY, Fz));
			FHerd H{ EXeniaSpecies::Gloomite, FVector(XY, Fz), FVector(XY, Fz), 3, 0.f, TEXT("the caves") };
			const int32 Idx = Wild->Herds.Add(H);
			for (int32 i = 0; i < 3; ++i) Wild->SpawnOne(EXeniaSpecies::Gloomite, FVector(XY, Fz), Idx);
		}
		UE_LOG(LogXeniaWild, Log, TEXT("XeniaWildlife gloomite nests=%d"), Nests.Num());
	}
	int32 Pred = 0; for (const FHerd& H : Wild->Herds) if (XeniaWild::Species(H.Species).bPredator) ++Pred;
	UE_LOG(LogXeniaWild, Log, TEXT("XeniaWildlife procedural herds=%d animals=%d predators=%d"), Wild->Herds.Num(), Wild->NumSpawned, Pred);
}

void AXeniaWildlife::SpookHerd(int32 HerdIdx, const FVector& From, AXeniaCreature* Except)
{
	if (HerdIdx < 0) return;
	for (const TWeakObjectPtr<AXeniaCreature>& W : All)
		if (AXeniaCreature* C = W.Get(); C && C != Except && C->Herd == HerdIdx && !C->bDead && C->State != AXeniaCreature::S_Flee)
		{
			C->SetActive(true);
			C->Spook(From, FMath::FRandRange(6.f, 9.f), false);
		}
}

void AXeniaWildlife::HearNoise(const FVector& At, float Radius, AActor* Source)
{
	// gunshots: grazers within half again the noise radius bolt; predators come to look
	for (const TWeakObjectPtr<AXeniaCreature>& W : All)
	{
		AXeniaCreature* C = W.Get();
		if (!C || C->bDead) continue;
		const float D = FVector::Dist2D(C->GetActorLocation(), At);
		if (!C->IsPredator()) { if (D < Radius * 1.5f) { C->SetActive(true); C->Spook(At, FMath::FRandRange(7.f, 10.f), true); } }
		else if (D < Radius * 2.f && !C->Prey.IsValid() && C->State != AXeniaCreature::S_Eat && !Xenia::InSafeZone(At))
		{
			C->SetActive(true);
			if (AActor* S = Source) C->Hunt(S);
			else { C->Goal = At; C->State = AXeniaCreature::S_Hunt; C->StateT = 15.f; }
		}
	}
}

void AXeniaWildlife::Tick(float Dt)
{
	Super::Tick(Dt);
	UWorld* W = GetWorld();
	ScanT -= Dt; HerdT -= Dt; RefillT -= Dt;
	if (ScanT <= 0.f)
	{
		ScanT = 0.5f;
		Humans.Reset();
		for (TActorIterator<AXeniaCharacter> It(W); It; ++It) if (!It->bDead && !It->bIsBot) Humans.Add(*It);
		// wake what's near a player; everything else sleeps (no thinking, no moving, no network traffic)
		All.RemoveAll([](const TWeakObjectPtr<AXeniaCreature>& C) { return !C.IsValid(); });
		for (const TWeakObjectPtr<AXeniaCreature>& CW : All)
		{
			AXeniaCreature* C = CW.Get();
			if (C->bDead) continue;
			bool bNear = false;
			for (const TWeakObjectPtr<AXeniaCharacter>& H : Humans) if (H.IsValid() && FVector::DistSquared2D(H->GetActorLocation(), C->GetActorLocation()) < 50000.f * 50000.f) { bNear = true; break; }
			C->SetActive(bNear);
		}
	}
	if (HerdT <= 0.f)
	{
		// each herd's centre drifts slowly, and follows its members when they've run
		HerdT = 2.f;
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
		for (int32 h = 0; h < Herds.Num(); ++h)
		{
			FVector Sum = FVector::ZeroVector; int32 N = 0;
			for (const TWeakObjectPtr<AXeniaCreature>& CW : All) if (const AXeniaCreature* C = CW.Get(); C && !C->bDead && C->Herd == h && C->bActive) { Sum += C->GetActorLocation(); ++N; }
			FHerd& H = Herds[h];
			if (N > 0) H.Center = FMath::Lerp(H.Center, Sum / N, 0.5f);
			FVector Next = H.Center + FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 0.f);
			if ((Next - H.Home).Size2D() > 9000.f) Next = FMath::Lerp(Next, H.Home, 0.1f);
			if (XeniaWild::Species(H.Species).bSea ? Deep(Pl, Next.X, Next.Y, 150.f) : !Wet(Pl, Next.X, Next.Y)) H.Center = Next;
		}
	}
	if (RefillT <= 0.f)
	{
		// a herd that lost members refills slowly, out of sight
		RefillT = 20.f;
		for (int32 h = 0; h < Herds.Num(); ++h)
		{
			FHerd& H = Herds[h];
			int32 N = 0;
			for (const TWeakObjectPtr<AXeniaCreature>& CW : All) if (const AXeniaCreature* C = CW.Get(); C && !C->bDead && C->Herd == h) ++N;
			if (N >= H.Want) { H.RespawnT = 0.f; continue; }
			H.RespawnT += 20.f;
			if (H.RespawnT < 180.f) continue;
			bool bSeen = false;
			for (const TWeakObjectPtr<AXeniaCharacter>& P : Humans) if (P.IsValid() && FVector::Dist2D(P->GetActorLocation(), H.Home) < 25000.f) bSeen = true;
			if (bSeen) continue;
			H.RespawnT = 0.f;
			if (SpawnOne(H.Species, H.Home, h)) ++NumRespawned;
		}
	}
	// v0.24: the world goes on without you. Far animals stay visually asleep (bActive=false) but
	// they still get hungry, sleep at night, and predators take a kill now and then.
	SimT -= Dt;
	if (SimT <= 0.f)
	{
		SimT = 2.f;
		const float Dark = XeniaCaves::DarkOf(W);
		AXeniaCreature* Hungry = nullptr;
		for (const TWeakObjectPtr<AXeniaCreature>& CW : All)
		{
			AXeniaCreature* C = CW.Get();
			if (!C || C->bDead || C->bActive) continue;
			if (!C->IsPredator() && !C->IsSea() && Dark > 0.55f && C->State != AXeniaCreature::S_Sleep)
			{ C->State = AXeniaCreature::S_Sleep; C->StateT = 12.f; }
			else if (C->State == AXeniaCreature::S_Sleep && Dark < 0.45f && C->Tired < 35.f) C->State = AXeniaCreature::S_Graze;   // and wake at dawn
			if (C->IsPredator() && C->Hunger > 80.f && !Hungry) Hungry = C;
		}
		if (Hungry)
		{
			AXeniaCreature* Meal = nullptr; float Best = 8000.f;
			for (const TWeakObjectPtr<AXeniaCreature>& CW : All)
			{
				AXeniaCreature* C = CW.Get();
				if (!C || C->bDead || C->bActive || C->IsPredator() || C->IsSea() != Hungry->IsSea()) continue;
				const float D = FVector::Dist2D(C->GetActorLocation(), Hungry->GetActorLocation());
				if (D < Best) { Best = D; Meal = C; }
			}
			if (Meal)
			{
				Meal->Die(Hungry);
				Hungry->State = AXeniaCreature::S_Eat; Hungry->Hunger = 12.f; Hungry->StateT = 16.f;
				UE_LOG(LogXeniaWild, Log, TEXT("XeniaWild far_kill %s ate %s at=%s"), Hungry->SpeciesName(), Meal->SpeciesName(), *Meal->GetActorLocation().ToCompactString());
			}
		}
	}
}
