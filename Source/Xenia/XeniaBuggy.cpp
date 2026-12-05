#include "XeniaBuggy.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaRattler.h"
#include "XeniaWildlife.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaSynth.h"
#include "XeniaPhysics.h"
#include "XeniaVoxels.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaBuggy, Log, All);

namespace
{
	constexpr float RideH = 72.f;                // actor origin above the ground
	constexpr float HalfL = 125.f, HalfW = 100.f; // wheel contact points
	const FLinearColor Paints[] = { FLinearColor(0.85f, 0.38f, 0.08f), FLinearColor(0.1f, 0.55f, 0.6f), FLinearColor(0.75f, 0.12f, 0.1f), FLinearColor(0.85f, 0.7f, 0.12f) };

	UStaticMeshComponent* Part(AActor* A, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, UMaterialInterface* Mat, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc); C->SetRelativeRotation(Rot); C->SetRelativeScale3D(Scale);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->RegisterComponent();
		return C;
	}
	// the ground a boat meets under (X, Y): the first solid thing below deck height (a trace starting inside something, like
	// a cliff face above the hull, is ignored), else the planet's own seabed height
	float KeelFloor(const UWorld* W, const AXeniaPlanet* Pl, const FVector& At, const AActor* Ignore, const AActor* Ignore2)
	{
		float Floor = Pl ? Pl->LandZ(At.X, At.Y) : -1e9f;
		FHitResult GH; FCollisionQueryParams Q(TEXT("XeniaKeel"), false, Ignore);
		if (Ignore2) Q.AddIgnoredActor(Ignore2);
		if (W->LineTraceSingleByObjectType(GH, At + FVector(0, 0, 90.f), At - FVector(0, 0, 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !GH.bStartPenetrating) Floor = GH.ImpactPoint.Z;   // object type: other boats are not ground
		return Floor;
	}
	UMaterialInstanceDynamic* PaintMat(UObject* Outer, const FLinearColor& C)
	{
		AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Outer);
		if (!Hub || !Hub->ColorMat) return nullptr;
		UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Hub->ColorMat, Outer);
		MI->SetVectorParameterValue(TEXT("Color"), C);
		MI->SetVectorParameterValue(TEXT("Color2"), C * 0.7f);
		return MI;
	}
}

float AXeniaBuggy::TestThrottle = 0.f;
int32 AXeniaBuggy::NumBuggies = 0;
int32 AXeniaBuggy::NumSkiffs = 0;
int32 AXeniaBuggy::NumDarts = 0;

void AXeniaBuggy::SpawnWorldVehicles(UWorld* W)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!W || !Pl || W->GetNetMode() == NM_Client) return;
	NumBuggies = NumSkiffs = NumDarts = 0;
	FRandomStream R(XeniaWorld::GetSeed() ^ 0x0B0661E5);
	TArray<FVector> Placed;
	auto FarFromOthers = [&](const FVector2D& XY, float Gap) { for (const FVector& P : Placed) if (FVector2D::Distance(FVector2D(P), XY) < Gap) return false; return true; };
	auto Spawn = [&](uint8 Craft, const FVector& At, float Yaw)
	{
		const FTransform T(FRotator(0.f, Yaw, 0.f), At);
		AXeniaBuggy* B = W->SpawnActorDeferred<AXeniaBuggy>(AXeniaBuggy::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!B) return false;
		B->Craft = Craft; B->Paint = (uint8)R.RandRange(0, 3); B->bAwaitGround = true;
		UGameplayStatics::FinishSpawningActor(B, T);
		Placed.Add(At);
		return true;
	};
	auto RandXY = [&](float MinFrac)
	{
		const float A = R.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(R.FRandRange(MinFrac, 0.9f)) * XeniaWorld::WorldHalf;
		return FVector2D(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad);
	};
	// Dune Buggies: open country you could actually drive (dunes, flats, steppe, badlands), dry and nearly level for a buggy length round it
	for (int32 Try = 0; Try < 900 && NumBuggies < 16; ++Try)
	{
		const FVector2D XY = RandXY(0.004f);
		const EXeniaBiome Bi = XeniaWorld::BiomeAt(XY.X, XY.Y);
		if (Bi != EXeniaBiome::AshDunes && Bi != EXeniaBiome::SaltFlats && Bi != EXeniaBiome::EmberSteppe && Bi != EXeniaBiome::RustBadlands) continue;
		const float Z0 = Pl->GroundZ(XY.X, XY.Y);
		if (Z0 < Pl->SeaZ(XY.X, XY.Y) + 150.f || !FarFromOthers(XY, 6000.f)) continue;
		float MaxD = 0.f;
		for (int32 d = 0; d < 8 && MaxD < 140.f; ++d)
		{
			const FVector2D Q = XY + FVector2D(FMath::Cos(d * PI / 4.f), FMath::Sin(d * PI / 4.f)) * 700.f;
			if (Pl->ColumnHasWater(Q.X, Q.Y)) { MaxD = 1e9f; break; }
			MaxD = FMath::Max(MaxD, FMath::Abs(Pl->GroundZ(Q.X, Q.Y) - Z0));
		}
		if (MaxD >= 140.f) continue;
		if (Spawn(0, FVector(XY, Z0 + RideH), R.FRandRange(0.f, 360.f))) ++NumBuggies;
	}
	// Sea Skiffs: moored in water deep enough to float, with a real beach a short swim away
	auto DeepHere = [&](const FVector2D& Q, float Min) { return Pl->WaterDepthAt(FVector(Q.X, Q.Y, Pl->GroundZ(Q.X, Q.Y))) > Min; };
	for (int32 Try = 0; Try < 4000 && NumSkiffs < 8; ++Try)
	{
		const FVector2D XY = RandXY(0.004f);
		if (!DeepHere(XY, 220.f) || !FarFromOthers(XY, 9000.f)) continue;   // real water here...
		FVector2D Beach; bool bBeach = false;
		for (float Rr = 1500.f; Rr <= 3000.f && !bBeach; Rr += 500.f)
			for (int32 d = 0; d < 12 && !bBeach; ++d)
			{
				const FVector2D Q = XY + FVector2D(FMath::Cos(d * PI / 6.f), FMath::Sin(d * PI / 6.f)) * Rr;
				if (Pl->GroundZ(Q.X, Q.Y) > Pl->SeaZ(Q.X, Q.Y) + 60.f) { Beach = Q; bBeach = true; }   // ...and dry land a short swim off
			}
		if (!bBeach) continue;
		FVector At;
		if (!WaterSpotNear(W, XY, 160.f, 800.f, At)) continue;
		bool bDeep = DeepHere(FVector2D(At), 160.f);
		const float Bed = Pl->GroundZ(At.X, At.Y);
		for (int32 j = 0; j < 4 && bDeep; ++j)   // the whole hull floats, over a gentle seabed (not the lip of a drop-off)
		{
			const FVector2D Q = FVector2D(At) + FVector2D(FRotator(0, j * 90.f, 0).Vector()) * 280.f;
			bDeep = DeepHere(Q, 120.f) && FMath::Abs(Pl->GroundZ(Q.X, Q.Y) - Bed) < 90.f;
		}
		// and a seabed the far, coarse view of the land agrees with (not a ledge the distant ground mesh smooths away)
		if (bDeep && FMath::Abs(Pl->LandZ(At.X, At.Y) - Bed) > 150.f) bDeep = false;
		if (!bDeep) continue;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(At.Y - Beach.Y, At.X - Beach.X));   // bow out to sea
		if (Spawn(1, At + FVector(0, 0, 22.f), Yaw)) ++NumSkiffs;
	}
	// Sea Darts: out on open, deep water
	for (int32 Try = 0; Try < 600 && NumDarts < 5; ++Try)
	{
		const FVector2D XY = RandXY(0.02f);
		if (Pl->SeaZ(XY.X, XY.Y) - Pl->GroundZ(XY.X, XY.Y) < 500.f || !FarFromOthers(XY, 20000.f)) continue;
		FVector At;
		if (!WaterSpotNear(W, XY, 250.f, 1200.f, At)) continue;
		if (Spawn(2, At + FVector(0, 0, 22.f), R.FRandRange(0.f, 360.f))) ++NumDarts;
	}
	UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaVehicles rule-placed buggies=%d skiffs=%d darts=%d"), NumBuggies, NumSkiffs, NumDarts);
}

bool AXeniaBuggy::GroundReady() const
{
	const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	return !V || !V->IsReady() || !V->ContainsXY(GetActorLocation().X, GetActorLocation().Y) || V->ColumnLoadedAt(GetActorLocation());
}

void AXeniaBuggy::PollGround()
{
	if (bAwaitGround && !Driver && !GroundReady()) return;
	GetWorldTimerManager().ClearTimer(GroundPoll);
	if (!bAwaitGround) return;   // a driver already took it
	bAwaitGround = false;        // the land has streamed in: sit down on it and let physics have the body (it sleeps once settled)
	SettleOnGround();
	Anchor = GetActorLocation(); LastServerLoc = Anchor;
	SetActorTickEnabled(true);
}

AXeniaBuggy::AXeniaBuggy()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(30.f);
	SetNetCullDistanceSquared(FMath::Square(60000.f));
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(185.f, 95.f, 45.f));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Box->SetCanEverAffectNavigation(false);
	Box->SetNotifyRigidBodyCollision(true);   // v0.21: rams come from real contacts
	Box->BodyInstance.bUseCCD = true;
	RootComponent = Box;
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(Box);
}

void AXeniaBuggy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaBuggy, Driver);
	DOREPLIFETIME(AXeniaBuggy, Paint);
	DOREPLIFETIME(AXeniaBuggy, Craft);
}

void AXeniaBuggy::BeginPlay()
{
	Super::BeginPlay();
	Tags.AddUnique(TEXT("XeniaBuggy"));
	Build();
	if (HasAuthority()) SettleOnGround();
	LastServerLoc = GetActorLocation();
	NetLoc = GetActorLocation(); NetRot = GetActorRotation(); Anchor = GetActorLocation();
	Box->OnComponentHit.AddDynamic(this, &AXeniaBuggy::OnBoxHit);
	Box->OnComponentWake.AddDynamic(this, &AXeniaBuggy::OnBoxWake);
	SetupBody(ShouldSimulate());
	if (bAwaitGround && HasAuthority())
	{
		SetActorTickEnabled(false);
		GetWorldTimerManager().SetTimer(GroundPoll, this, &AXeniaBuggy::PollGround, 0.5f, true, FMath::FRandRange(0.1f, 0.5f));
	}
	UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy at=%s paint=%d craft=%d"), *GetActorLocation().ToCompactString(), Paint, Craft);
}

void AXeniaBuggy::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || GetNetMode() == NM_DedicatedServer) return;
	if (IsDart()) { BuildDart(); return; }
	if (IsBoat()) { BuildBoat(); return; }
	UMaterialInterface* Coat = PaintMat(this, Paints[Paint % 4]);
	UMaterialInterface* Steel = PaintMat(this, FLinearColor(0.18f, 0.18f, 0.19f));
	UMaterialInterface* Tyre = PaintMat(this, FLinearColor(0.035f, 0.033f, 0.03f));
	UMaterialInterface* Seat = PaintMat(this, FLinearColor(0.3f, 0.2f, 0.12f));
	// chassis tub, nose wedge, rear engine block
	Part(this, Body, Hub->Cube, FVector(0, 0, -5), FVector(3.3f, 1.7f, 0.35f), Coat);
	Part(this, Body, Hub->Cube, FVector(150, 0, 18), FVector(0.9f, 1.6f, 0.3f), Coat, FRotator(-14, 0, 0));
	Part(this, Body, Hub->Cube, FVector(-130, 0, 40), FVector(0.8f, 1.2f, 0.55f), Steel);
	for (int32 i = 0; i < 2; ++i) Part(this, Body, Hub->Cylinder, FVector(-175, i ? 35.f : -35.f, 70), FVector(0.14f, 0.14f, 0.5f), Steel, FRotator(-30, 0, 0));   // exhausts
	// seat and roll cage
	Part(this, Body, Hub->Cube, FVector(-30, 0, 30), FVector(0.6f, 0.7f, 0.25f), Seat);
	Part(this, Body, Hub->Cube, FVector(-60, 0, 70), FVector(0.15f, 0.7f, 0.6f), Seat);
	for (int32 i = 0; i < 4; ++i)
		Part(this, Body, Hub->Cube, FVector(i < 2 ? 40.f : -80.f, (i % 2) ? 80.f : -80.f, 95), FVector(0.08f, 0.08f, 1.5f), Steel);
	Part(this, Body, Hub->Cube, FVector(-20, 80, 170), FVector(1.3f, 0.08f, 0.08f), Steel);
	Part(this, Body, Hub->Cube, FVector(-20, -80, 170), FVector(1.3f, 0.08f, 0.08f), Steel);
	Part(this, Body, Hub->Cube, FVector(40, 0, 170), FVector(0.08f, 1.7f, 0.08f), Steel);
	Part(this, Body, Hub->Cube, FVector(-80, 0, 170), FVector(0.08f, 1.7f, 0.08f), Steel);
	// headlights
	for (int32 i = 0; i < 2; ++i) Part(this, Body, Hub->Sphere, FVector(185, i ? 55.f : -55.f, 30), FVector(0.22f), AXeniaFX::Glow(this, FLinearColor(1.f, 0.85f, 0.55f), 12.f));
	// four fat wheels
	for (int32 i = 0; i < 4; ++i)
	{
		UStaticMeshComponent* W = Part(this, Body, Hub->Cylinder, FVector(i < 2 ? HalfL : -HalfL, (i % 2) ? HalfW + 10.f : -HalfW - 10.f, -25), FVector(1.15f, 1.15f, 0.45f), Tyre, FRotator(0, 0, 90));
		Wheels.Add(W);
	}
	Lamp = NewObject<UPointLightComponent>(this); Lamp->SetupAttachment(Body); Lamp->SetRelativeLocation(FVector(320, 0, 60));
	Lamp->SetLightColor(FLinearColor(1.f, 0.85f, 0.6f)); Lamp->SetIntensity(0.f); Lamp->SetAttenuationRadius(1600.f); Lamp->SetCastShadows(false); Lamp->RegisterComponent();
}

// v0.16: the Sea Skiff. A chunky open boat: painted hull and bow, wooden deck and bench, an outboard on the back,
// a mast with a glowing cyan light and an orange pennant, and a bow lamp. Same flat shapes as the rest of the world.
void AXeniaBuggy::BuildBoat()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	UMaterialInterface* Hull = PaintMat(this, Paints[Paint % 4]);
	UMaterialInterface* Trim = PaintMat(this, FLinearColor(0.93f, 0.9f, 0.82f));
	UMaterialInterface* Steel = PaintMat(this, FLinearColor(0.18f, 0.18f, 0.19f));
	UMaterialInterface* Wood = PaintMat(this, FLinearColor(0.42f, 0.28f, 0.15f));
	Part(this, Body, Hub->Cube, FVector(0, 0, -8), FVector(3.4f, 1.5f, 0.4f), Hull);                 // hull
	Part(this, Body, Hub->Cone, FVector(172, 0, -8), FVector(1.5f, 1.5f, 1.5f), Hull, FRotator(-90, 0, 0));   // bow
	Part(this, Body, Hub->Cube, FVector(-10, 0, 14), FVector(2.9f, 1.25f, 0.06f), Wood);              // deck
	for (int32 i = 0; i < 2; ++i) Part(this, Body, Hub->Cube, FVector(-5, i ? 72.f : -72.f, 20), FVector(3.3f, 0.08f, 0.22f), Trim);   // gunwales
	Part(this, Body, Hub->Cube, FVector(-70, 0, 32), FVector(0.5f, 1.2f, 0.2f), Wood);                // bench
	Part(this, Body, Hub->Cube, FVector(55, 0, 42), FVector(0.05f, 1.1f, 0.35f), Steel, FRotator(-22, 0, 0));   // windscreen frame
	Part(this, Body, Hub->Cube, FVector(-195, 0, 28), FVector(0.4f, 0.35f, 0.55f), Steel);             // outboard
	Part(this, Body, Hub->Cylinder, FVector(-205, 0, -22), FVector(0.1f, 0.1f, 0.9f), Steel);
	Part(this, Body, Hub->Cylinder, FVector(-208, 0, -62), FVector(0.3f, 0.3f, 0.03f), Steel);
	Part(this, Body, Hub->Cylinder, FVector(-110, 0, 100), FVector(0.05f, 0.05f, 1.7f), Steel);        // mast
	Part(this, Body, Hub->Sphere, FVector(-110, 0, 188), FVector(0.22f), AXeniaFX::Glow(this, FLinearColor(0.2f, 0.9f, 1.f), 10.f));
	Part(this, Body, Hub->Cube, FVector(-110, -22, 160), FVector(0.02f, 0.4f, 0.22f), AXeniaFX::Glow(this, FLinearColor(1.f, 0.5f, 0.1f), 4.f));   // pennant
	Part(this, Body, Hub->Sphere, FVector(250, 0, 8), FVector(0.22f), AXeniaFX::Glow(this, FLinearColor(1.f, 0.85f, 0.55f), 12.f));
	Lamp = NewObject<UPointLightComponent>(this); Lamp->SetupAttachment(Body); Lamp->SetRelativeLocation(FVector(300, 0, 50));
	Lamp->SetLightColor(FLinearColor(0.9f, 0.95f, 1.f)); Lamp->SetIntensity(0.f); Lamp->SetAttenuationRadius(2400.f); Lamp->SetCastShadows(false); Lamp->RegisterComponent();
}

// v0.17: the Sea Dart. A long, low, sharp hull with a red or yellow coat and a white stripe, a tinted canopy,
// twin outboards, a big tail fin and a glowing nose light. It looks fast standing still.
void AXeniaBuggy::BuildDart()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	static const FLinearColor Coats[4] = { FLinearColor(0.85f, 0.1f, 0.08f), FLinearColor(0.95f, 0.72f, 0.05f), FLinearColor(0.08f, 0.45f, 0.85f), FLinearColor(0.9f, 0.9f, 0.88f) };
	UMaterialInterface* Hull = PaintMat(this, Coats[Paint % 4]);
	UMaterialInterface* Stripe = PaintMat(this, FLinearColor(0.96f, 0.94f, 0.88f));
	UMaterialInterface* Steel = PaintMat(this, FLinearColor(0.12f, 0.12f, 0.14f));
	UMaterialInterface* Seat = PaintMat(this, FLinearColor(0.1f, 0.1f, 0.12f));
	Part(this, Body, Hub->Cube, FVector(-10, 0, -8), FVector(4.2f, 1.05f, 0.34f), Hull);                       // long narrow hull
	Part(this, Body, Hub->Cone, FVector(255, 0, -8), FVector(1.05f, 1.05f, 2.2f), Hull, FRotator(-90, 0, 0));   // sharp bow
	Part(this, Body, Hub->Cube, FVector(0, 0, 11), FVector(3.9f, 0.18f, 0.05f), Stripe);                      // white racing stripe
	Part(this, Body, Hub->Cube, FVector(-40, 0, 22), FVector(1.2f, 0.9f, 0.22f), Seat);                         // low seat tub
	Part(this, Body, Hub->Cube, FVector(40, 0, 36), FVector(0.05f, 0.85f, 0.32f), Steel, FRotator(-35, 0, 0));  // raked screen
	for (int32 i = 0; i < 2; ++i) Part(this, Body, Hub->Cube, FVector(-5, i ? 55.f : -55.f, 14), FVector(3.2f, 0.07f, 0.12f), Steel);
	for (int32 i = 0; i < 2; ++i)   // twin outboards
	{
		const float Y = i ? 32.f : -32.f;
		Part(this, Body, Hub->Cube, FVector(-215, Y, 26), FVector(0.4f, 0.26f, 0.5f), Steel);
		Part(this, Body, Hub->Cylinder, FVector(-225, Y, -20), FVector(0.08f, 0.08f, 0.9f), Steel);
		Part(this, Body, Hub->Cylinder, FVector(-228, Y, -60), FVector(0.26f, 0.26f, 0.03f), Steel);
	}
	Part(this, Body, Hub->Cone, FVector(-170, 0, 60), FVector(0.55f, 0.05f, 0.8f), Hull, FRotator(75, 0, 0));    // tail fin
	Part(this, Body, Hub->Sphere, FVector(285, 0, 4), FVector(0.2f), AXeniaFX::Glow(this, FLinearColor(1.f, 0.9f, 0.5f), 14.f));
	for (int32 i = 0; i < 2; ++i) Part(this, Body, Hub->Sphere, FVector(-232, i ? 32.f : -32.f, 4), FVector(0.14f), AXeniaFX::Glow(this, FLinearColor(0.2f, 0.9f, 1.f), 10.f));   // engine glow
	Lamp = NewObject<UPointLightComponent>(this); Lamp->SetupAttachment(Body); Lamp->SetRelativeLocation(FVector(330, 0, 50));
	Lamp->SetLightColor(FLinearColor(1.f, 0.95f, 0.8f)); Lamp->SetIntensity(0.f); Lamp->SetAttenuationRadius(3000.f); Lamp->SetCastShadows(false); Lamp->RegisterComponent();
}

bool AXeniaBuggy::WaterSpotNear(const UWorld* W, const FVector2D& XY, float MinDepth, float Reach, FVector& Out)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!W || !Pl) return false;
	for (float R = 0.f; R <= Reach; R += 400.f)
		for (int32 k = 0; k < (R <= 0.f ? 1 : 16); ++k)
		{
			const float A = k * PI / 8.f + R * 0.0007f;
			const FVector2D P = XY + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
			// the real keel clearance under the hull: the centre and four points round it must all be deep enough
			const float Sea = Pl->SeaZ(P.X, P.Y);
			float Shallow = 1e9f;
			for (int32 j = 0; j < 5; ++j)
			{
				const FVector Q = FVector(P.X, P.Y, Sea) + (j ? FRotator(0, j * 90.f, 0).Vector() * 280.f : FVector::ZeroVector);
				const float Floor = KeelFloor(W, Pl, Q, nullptr, nullptr);
				Shallow = FMath::Min(Shallow, Pl->WaterDepthAt(FVector(Q.X, Q.Y, Floor)));
			}
			if (Shallow < MinDepth) continue;
			// v0.21: the hull is a real body now, so the deck space above the waterline must be clear too
			// (an overhanging rock or wreck would pin it; the old kinematic boat just drove through)
			FCollisionQueryParams OQ(TEXT("XeniaMooring"), false);
			FCollisionObjectQueryParams OT; OT.AddObjectTypesToQuery(ECC_WorldStatic);
			if (W->OverlapAnyTestByObjectType(FVector(P.X, P.Y, Sea + 85.f), FQuat::Identity, OT, FCollisionShape::MakeBox(FVector(280.f, 280.f, 55.f)), OQ)) continue;
			Out = FVector(P.X, P.Y, Sea); return true;
		}
	return false;
}

void AXeniaBuggy::SettleOnGround()
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	FVector L = GetActorLocation();
	FHitResult H; FCollisionQueryParams Q(TEXT("XeniaBuggySettle"), false, this);
	if (IsBoat()) { if (Pl) L.Z = Pl->SeaZ(L.X, L.Y) + 22.f; SetActorLocation(L); return; }
	if (GetWorld()->LineTraceSingleByChannel(H, L + FVector(0, 0, 3000), L - FVector(0, 0, 5000), ECC_WorldStatic, Q)) L.Z = H.ImpactPoint.Z + RideH;
	if (Pl && L.Z < Pl->SeaZ(L.X, L.Y) + 30.f) L.Z = Pl->SeaZ(L.X, L.Y) + 30.f;
	SetActorLocation(L);
}

bool AXeniaBuggy::LocallyDriven() const
{
	return Driver && Driver->IsLocallyControlled();
}

void AXeniaBuggy::PostNetReceiveLocationAndRotation()
{
	// v0.21: watchers smooth toward the server's copy in Tick; the driver's own copy leads
}

void AXeniaBuggy::OnRep_ReplicatedMovement()
{
	if (LocallyDriven()) return;
	const FRepMovement& R = GetReplicatedMovement();
	NetLoc = R.Location; NetRot = R.Rotation; NetVel = R.LinearVelocity; NetAge = 0.f; bNet = true;
}

void AXeniaBuggy::OnRep_Driver()
{
	if (!Driver) { InThrottle = InSteer = 0.f; bInBrake = false; }
	else WakeSim();
}

bool AXeniaBuggy::Enter(AXeniaCharacter* C)
{
	if (!HasAuthority() || !C || C->bDead || Driver || C->Vehicle) return false;
	if (FVector::Dist(C->GetActorLocation(), GetActorLocation()) > UseRange + 150.f) return false;
	Driver = C;
	SetOwner(C->GetController());
	WakeSim();
	if (Box && Box->IsSimulatingPhysics()) Box->WakeAllRigidBodies();
	Box->IgnoreActorWhenMoving(C, true);
	C->SetVehicle(this);
	LastSyncAt = GetWorld()->GetTimeSeconds(); LastServerLoc = GetActorLocation();
	UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy enter %s at=%s"), *C->DisplayName(), *GetActorLocation().ToCompactString());
	return true;
}

void AXeniaBuggy::Exit(bool bForced)
{
	if (!HasAuthority()) return;
	AXeniaCharacter* C = Driver;
	Driver = nullptr;
	SetOwner(nullptr);
	IdleT = 6.f;
	Anchor = GetActorLocation();   // a boat is moored where you leave it
	if (C)
	{
		Box->IgnoreActorWhenMoving(C, false);
		C->SetVehicle(nullptr);
		// step out on the left, onto the ground
		FVector Side = GetActorLocation() - GetActorRightVector() * 230.f;
		FVector Out = Side + FVector(0, 0, 60.f);
		FHitResult H; FCollisionQueryParams Q(TEXT("XeniaBuggyExit"), false, this); Q.AddIgnoredActor(C);
		if (IsBoat())
		{
			// v0.16: step onto the beach if there is one within 12 m, otherwise into the water beside the skiff
			const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
			const float Sea = Pl ? Pl->SeaZ(Side.X, Side.Y) : GetActorLocation().Z;
			Side.Z = Sea; Out = Side + FVector(0, 0, 70.f);
			for (float R = 330.f; R <= 1200.f && Pl; R += 220.f)
				for (int32 k = 0; k < 12; ++k)
				{
					const FVector P = GetActorLocation() + FRotator(0, k * 30.f, 0).Vector() * R;
					const float G = Pl->FloorZ(P.X, P.Y);
					if (G > Pl->SeaZ(P.X, P.Y) + 40.f && G < Pl->SeaZ(P.X, P.Y) + 400.f) { Out = FVector(P.X, P.Y, G + 100.f); R = 99999.f; break; }
				}
			if (!bForced) C->TeleportTo(Out, FRotator(0, GetActorRotation().Yaw, 0), false, true);
			UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy exit %s forced=%d at=%s craft=boat"), *C->DisplayName(), bForced ? 1 : 0, *GetActorLocation().ToCompactString());
			return;
		}
		if (GetWorld()->LineTraceSingleByChannel(H, Side + FVector(0, 0, 400), Side - FVector(0, 0, 2000), ECC_WorldStatic, Q)) Out.Z = FMath::Max(Out.Z, H.ImpactPoint.Z + 100.f);
		if (!bForced) C->TeleportTo(Out, FRotator(0, GetActorRotation().Yaw, 0), false, true);
		UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy exit %s forced=%d at=%s"), *C->DisplayName(), bForced ? 1 : 0, *GetActorLocation().ToCompactString());
	}
}

void AXeniaBuggy::ServerSync_Implementation(FVector_NetQuantize10 Loc, float Yaw, float Pitch, float Roll, FVector_NetQuantize10 V)
{
	if (!Driver) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const float Dt = FMath::Clamp(Now - LastSyncAt, 0.03f, 0.5f);   // a long silence earns no extra distance
	LastSyncAt = Now;
	// trust, but check: no faster than the buggy can go (plus slack for lag); never off the edge of the world
	const float Allowed = TopSpeed() * 1.5f * Dt + 400.f;
	const float Moved = FVector::Dist2D(Loc, GetActorLocation());
	FVector L = Loc;
	L.X = FMath::Clamp(L.X, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	L.Y = FMath::Clamp(L.Y, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	if (Moved > Allowed)
	{
		UE_LOG(LogXeniaBuggy, Warning, TEXT("XeniaBuggy reject sync moved=%.0f allowed=%.0f"), Moved, Allowed);
		L = GetActorLocation() + (FVector(Loc) - GetActorLocation()).GetClampedToMaxSize(Allowed);
	}
	if (IsBoat())
	{
		// v0.16 boats: they stay on the water. A claimed position up the beach, or high above or below the waves, is refused.
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
		if (Pl)
		{
			const float Sea = Pl->SeaZ(L.X, L.Y);
			if (KeelFloor(GetWorld(), Pl, L, this, Driver) > Sea + BoatMaxAboveSea + 60.f) { UE_LOG(LogXeniaBuggy, Warning, TEXT("XeniaBuggy reject boat sync on land at=%s"), *L.ToCompactString()); L = GetActorLocation(); }
			L.Z = FMath::Clamp(L.Z, Sea - 40.f, Sea + 160.f);
		}
	}
	SetActorLocationAndRotation(L, FRotator(FMath::Clamp(Pitch, -60.f, 60.f), Yaw, FMath::Clamp(Roll, -60.f, 60.f)), false, nullptr, ETeleportType::TeleportPhysics);
	Vel = FVector(V).GetClampedToMaxSize(TopSpeed() * 1.3f);
	if (Box)
	{
		Box->ComponentVelocity = Vel;   // watchers extrapolate with it
		if (Box->IsSimulatingPhysics()) Box->SetPhysicsLinearVelocity(Vel);
	}
}

void AXeniaBuggy::ServerRam_Implementation(AActor* R, float Speed)
{
	if (!R || !Driver) return;
	if (const AXeniaRattler* Ra = Cast<AXeniaRattler>(R)) { if (Ra->Health <= 0.f) return; }
	else if (const AXeniaCreature* C = Cast<AXeniaCreature>(R)) { if (C->bDead) return; }
	else return;
	if (FVector::Dist(R->GetActorLocation(), GetActorLocation()) > 700.f) return;
	const float Dmg = FMath::Clamp(FMath::Min(Speed, MaxSpeed) / 18.f, 30.f, 140.f);
	UGameplayStatics::ApplyDamage(R, Dmg, Driver->GetController(), Driver, nullptr);
	UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy ram %s by=%s speed=%.0f dmg=%.0f"), *GetNameSafe(R), *Driver->DisplayName(), Speed, Dmg);
}

// v0.21 TRUE PHYSICS: the buggy and both boats are Chaos rigid bodies. Planet gravity, four raycast springs (buggy),
// eight hull points of buoyancy against the sea and water drag (all crafts), engine and tyre / keel forces. Nothing
// snaps the height. Only the machine in control simulates: the driver's own machine, or the server when nobody (or a
// bot) drives. A remotely-driven vehicle is kinematic on the server, moved by the checked ServerSync.
namespace
{
	constexpr float SuspRest = RideH + 30.f;    // spring length from the wheel mount; ~30 cm compressed at rest
	float MassOf(uint8 Craft) { return Craft == 2 ? 650.f : (Craft == 1 ? 800.f : 900.f); }
}

bool AXeniaBuggy::ShouldSimulate() const
{
	if (!GetActorEnableCollision()) return false;   // a body with no collision would fall through the world
	if (Driver) return Driver->IsLocallyControlled();
	if (bAwaitGround) return false;   // frozen where the rules parked it until its ground exists
	return HasAuthority();
}

void AXeniaBuggy::SetupBody(bool bSim)
{
	if (!Box || bSim == Box->IsSimulatingPhysics()) return;
	if (bSim)
	{
		Box->SetPhysMaterialOverride(XeniaPhysics::PhysMat(XeniaPhysics::PM_Metal));
		Box->SetSimulatePhysics(true);
		Box->SetEnableGravity(false);   // planet gravity is ours
		Box->SetMassOverrideInKg(NAME_None, MassOf(Craft), true);
		Box->SetCenterOfMass(FVector(0.f, 0.f, -28.f));
		Box->SetLinearDamping(0.02f);
		Box->SetAngularDamping(IsBoat() ? 1.2f : 0.8f);
		Box->SetPhysicsLinearVelocity(Vel);
		Box->WakeAllRigidBodies();
	}
	else Box->SetSimulatePhysics(false);
}

void AXeniaBuggy::StopDead()
{
	Vel = FVector::ZeroVector;
	if (Box && Box->IsSimulatingPhysics()) { Box->SetPhysicsLinearVelocity(FVector::ZeroVector); Box->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector); }
}

void AXeniaBuggy::TestDrive(float Throttle, float Steer, bool bBrake, float Secs)
{
	TestTh = Throttle; TestSt = Steer; bTestBr = bBrake; TestT = Secs;
	WakeSim();
	if (Box && Box->IsSimulatingPhysics()) Box->WakeAllRigidBodies();
}

void AXeniaBuggy::WakeSim()
{
	if (!IsActorTickEnabled()) SetActorTickEnabled(true);
}

void AXeniaBuggy::OnBoxWake(UPrimitiveComponent* WakingComp, FName Bone)
{
	(void)WakingComp; (void)Bone;
	WakeSim();
}

void AXeniaBuggy::OnBoxHit(UPrimitiveComponent* Me, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	WakeSim();
	{ static int32 Dbg = 0; if ((Driver || TestT > 0.f) && Dbg++ < 12) UE_LOG(LogXeniaBuggy, Verbose, TEXT("XeniaBuggy hit actor=%s comp=%s at=%s normal=%s me=%s"), *GetNameSafe(Other), *GetNameSafe(OtherComp), *Hit.ImpactPoint.ToCompactString(), *Hit.ImpactNormal.ToCompactString(), *GetActorLocation().ToCompactString()); }
	// a live Rattler or animal hit at speed is rammed and ploughed through, not a wall
	AActor* Rm = Cast<AXeniaRattler>(Other);
	if (const AXeniaRattler* Ra = Cast<AXeniaRattler>(Other); Ra && Ra->Health <= 0.f) Rm = nullptr;
	if (const AXeniaCreature* Cr = Cast<AXeniaCreature>(Other); Cr && !Cr->bDead) Rm = Other;
	const float Sp = PrevVel.Size2D();
	if (!Rm || Sp < 600.f || !Box || !Box->IsSimulatingPhysics()) return;
	if (RamCd <= 0.f && LocallyDriven()) { RamCd = 0.4f; if (HasAuthority()) ServerRam_Implementation(Rm, Sp); else ServerRam(Rm, Sp); }
	Box->SetPhysicsLinearVelocity(PrevVel * 0.85f);
}

void AXeniaBuggy::SimulateBoat(float Dt) { Simulate(Dt); }

void AXeniaBuggy::Simulate(float Dt)
{
	if (!Box || !Box->IsSimulatingPhysics()) return;
	if (!Box->RigidBodyIsAwake()) { Vel = FVector::ZeroVector; return; }   // parked and asleep: costs nothing
	Dt = FMath::Clamp(Dt, 0.001f, 0.05f);
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	const FTransform Tr = Box->GetComponentTransform();
	const FVector L = Tr.GetLocation();
	const FVector Up = -XeniaPhysics::GravityDir(W, L);
	const float M = Box->GetMass();
	const float Wt = M * XeniaPhysics::GravityCm;
	Box->AddForce(-Up * Wt);
	const FVector V = Box->GetPhysicsLinearVelocity();
	FVector Av = Box->GetPhysicsAngularVelocityInDegrees();
	const FVector Fwd = FVector::VectorPlaneProject(Tr.GetUnitAxis(EAxis::X), Up).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(Up, Fwd);
	FCollisionQueryParams Q(TEXT("XeniaBuggy"), false, this);
	if (Driver) Q.AddIgnoredActor(Driver);
	// buoyancy: eight points on the hull bottom, Archimedes per point, so it pitches and rolls on its own
	const float SeaZ = Pl ? Pl->SeaZ(L.X, L.Y) : -1e9f;
	const float Draft = IsBoat() ? 23.f : 15.f;
	float Wet = 0.f, SternWet = 0.f;
	static const float Xs[4] = { 170.f, 60.f, -60.f, -170.f };
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector Pw = Tr.TransformPosition(FVector(Xs[i / 2], (i % 2) ? 85.f : -85.f, -45.f));
		const float D = FMath::Clamp(SeaZ - Pw.Z, 0.f, Draft * 4.f);
		if (D <= 0.f) continue;
		const float F = FMath::Clamp(D / Draft, 0.f, 1.f);
		Wet += F / 8.f;
		if (i >= 6) SternWet += F / 2.f;
		const float Vup = FVector::DotProduct(Box->GetPhysicsLinearVelocityAtPoint(Pw), Up);
		Box->AddForceAtLocation(Up * ((Wt / 8.f) * (D / Draft) - (M / 8.f) * 3.f * F * Vup), Pw);
	}
	// suspension: four raycast springs with dampers (the buggy only; a boat hull rests on its keel)
	int32 NG = 0;
	if (!IsBoat())
	{
		const float K = Wt / 4.f / 30.f;
		const float Dmp = FMath::Sqrt(K * M / 4.f);
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector Pw = Tr.TransformPosition(FVector(i < 2 ? HalfL : -HalfL, (i % 2) ? HalfW : -HalfW, 0.f));
			FHitResult H;
			Comp[i] = 0.f;
			if (!W->LineTraceSingleByChannel(H, Pw, Pw - Up * (SuspRest + 20.f), ECC_WorldStatic, Q) || H.bStartPenetrating) continue;
			if (H.Distance >= SuspRest) continue;
			Comp[i] = SuspRest - H.Distance;
			++NG;
			const float Vup = FVector::DotProduct(Box->GetPhysicsLinearVelocityAtPoint(Pw), Up);
			Box->AddForceAtLocation(Up * FMath::Max(0.f, K * Comp[i] - Dmp * Vup), Pw);
		}
		bGrounded = NG > 0;
		bFloating = NG < 2 && Wet > 0.25f;
	}
	else
	{
		bFloating = KeelFloor(W, Pl, L, this, Driver) < SeaZ - 45.f;
		bGrounded = !bFloating;
	}
	// engine, brakes and grip
	const float Fv = FVector::DotProduct(V, Fwd), Rv = FVector::DotProduct(V, Right);
	const float Sg = Fv >= 0.f ? 1.f : -1.f;
	float A = 0.f, Grip = 0.f, Ctl = 0.f, YawRate = 0.f, Top = 0.f;
	if (!IsBoat())
	{
		Ctl = bFloating ? 1.f : NG / 4.f;
		Top = bFloating ? WaterSpeed : MaxSpeed;
		if (InThrottle > 0.05f) A = Fv < Top ? InThrottle * (Fv < 0.f ? 3200.f : (bFloating ? 600.f : 1500.f)) : 0.f;
		else if (InThrottle < -0.05f) A = Fv > -Top * 0.4f ? InThrottle * (Fv > 0.f ? 3200.f : 900.f) : 0.f;
		else A = -Sg * FMath::Min(bFloating ? 300.f : 450.f, FMath::Abs(Fv) / Dt);
		if (bInBrake) A = -Sg * FMath::Min(3600.f, FMath::Abs(Fv) / Dt);
		Grip = bFloating ? 1.5f : (bInBrake ? 2.5f : 9.f);   // the handbrake lets the back end slide
		const float SpeedK = FMath::Clamp(FMath::Abs(Fv) / 500.f, 0.f, 1.f) * FMath::Lerp(1.f, 0.55f, FMath::Clamp(FMath::Abs(Fv) / MaxSpeed, 0.f, 1.f));
		YawRate = InSteer * (bInBrake ? 120.f : 85.f) * SpeedK * Sg;
	}
	else
	{
		// thrust only while the outboard is in the water: on the sand it just grinds
		Ctl = bFloating ? 1.f : 0.4f;
		Top = bFloating ? TopSpeed() : BoatBeached;
		const bool bProp = SternWet > 0.2f;
		if (InThrottle > 0.05f) A = (Fv < Top && bProp) ? InThrottle * (Fv < 0.f ? 1800.f : (IsDart() ? 1700.f : 950.f)) : 0.f;
		else if (InThrottle < -0.05f) A = (Fv > -Top * 0.35f && bProp) ? InThrottle * (Fv > 0.f ? 1800.f : 520.f) : 0.f;
		else A = -Sg * FMath::Min(bFloating ? 240.f : 700.f, FMath::Abs(Fv) / Dt);
		if (bInBrake) A = -Sg * FMath::Min(1500.f, FMath::Abs(Fv) / Dt);
		if (!bFloating)
		{
			// hull on sand: the higher and drier the sand under the keel, the harder it drags (it grinds to a stop at the waterline, not up the beach)
			const float Dry = FMath::Clamp((KeelFloor(W, Pl, L, this, Driver) - SeaZ) / 100.f, 0.f, 1.f);
			A -= Sg * FMath::Min(900.f + 4000.f * Dry, FMath::Abs(Fv) / Dt);
		}
		Grip = bFloating ? 1.3f : 4.f;   // the keel: the stern slides a little in a turn
		const float Mov = FMath::Clamp(FMath::Abs(Fv) / 450.f, 0.25f, 1.f) * FMath::Lerp(1.f, IsDart() ? 0.45f : 0.6f, FMath::Clamp(FMath::Abs(Fv) / TopSpeed(), 0.f, 1.f));
		YawRate = InSteer * 75.f * Mov * (Fv < -20.f ? -1.f : 1.f) * (bFloating ? 1.f : 0.3f);
	}
	if (FMath::Abs(Fv) > Top) A -= Sg * (FMath::Abs(Fv) - Top) * 2.f;
	// a moored boat rides at anchor: it swings a little but stays where it was left
	if (IsBoat() && !Driver && TestT <= 0.f && bFloating)
	{
		const FVector Off = FVector::VectorPlaneProject(L - Anchor, Up);
		Box->AddForce(-(Off.GetClampedToMaxSize(300.f) * 0.6f + FVector::VectorPlaneProject(V, Up) * 1.2f) * M);
	}
	DbgT -= Dt;
	if ((Driver || TestT > 0.f) && DbgT <= 0.f)
	{
		DbgT = 1.f;
		UE_LOG(LogXeniaBuggy, Verbose, TEXT("XeniaBuggy phys craft=%d fv=%.0f a=%.0f wet=%.2f stern=%.2f ng=%d float=%d in=%.1f/%.1f/%d at=%s"), Craft, Fv, A, Wet, SternWet, NG, bFloating ? 1 : 0, InThrottle, InSteer, bInBrake ? 1 : 0, *L.ToCompactString());
	}
	const float ALat = -Rv * (1.f - FMath::Exp(-Grip * Dt)) / Dt;
	Box->AddForce((Fwd * A + Right * ALat) * (M * Ctl));
	// water drag on whatever is under the surface (a buggy is a brick in the water, a hull slips through)
	if (Wet > 0.f)
	{
		const FVector Vh = FVector::VectorPlaneProject(V, Up);
		Box->AddForce(-Vh * (M * Wet * (IsBoat() ? 0.05f : 0.4f)));
		Av -= Av * FMath::Clamp(Wet * 2.f * Dt, 0.f, 1.f);
	}
	// steering turns the body about the local up
	const float CurYaw = FVector::DotProduct(Av, Up);
	const float NewYaw = FMath::FInterpTo(CurYaw, YawRate, Dt, 8.f * Ctl);
	Av += Up * (NewYaw - CurYaw);
	Box->SetPhysicsAngularVelocityInDegrees(Av);
	// rolled over and stopped: set it back on its wheels after a moment
	if (FVector::DotProduct(Tr.GetUnitAxis(EAxis::Z), Up) < 0.3f && V.Size() < 150.f) FlipT += Dt; else FlipT = 0.f;
	if (FlipT > 2.f)
	{
		FlipT = 0.f;
		SetActorLocationAndRotation(L + Up * 150.f, FRotator(0.f, GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		StopDead();
		UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBuggy righted at=%s"), *L.ToCompactString());
	}
	// the world edge
	if (FMath::Abs(L.X) > XeniaWorld::WorldHalf - 1500.f || FMath::Abs(L.Y) > XeniaWorld::WorldHalf - 1500.f)
	{
		const FVector In(-FMath::Sign(L.X) * (FMath::Abs(L.X) > XeniaWorld::WorldHalf - 1500.f ? 1.f : 0.f), -FMath::Sign(L.Y) * (FMath::Abs(L.Y) > XeniaWorld::WorldHalf - 1500.f ? 1.f : 0.f), 0.f);
		Box->AddForce(In * M * 3000.f);
	}
	RamCd -= Dt;
	PrevVel = V;
	Vel = V;
	// parked and still: let Chaos put it to sleep (a hit or a driver wakes it)
	if (!Driver && TestT <= 0.f && V.Size() < 15.f && Av.Size() < 5.f) ParkT += Dt; else ParkT = 0.f;
	if (ParkT > 2.f) { ParkT = 0.f; Box->PutRigidBodyToSleep(); SetActorTickEnabled(false); }
}

void AXeniaBuggy::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Driver && (Driver->bDead || !IsValid(Driver)) && HasAuthority()) Exit(true);
	if (bAwaitGround && !Driver) { SetActorTickEnabled(false); return; }   // waiting on its ground costs no tick (PollGround checks twice a second)
	else if (bAwaitGround) bAwaitGround = false;
	// v0.22: a parked, sleeping body costs nothing — no SetupBody, no spring traces, no wheel updates
	if (!Driver && TestT <= 0.f && Box && Box->IsSimulatingPhysics() && !Box->RigidBodyIsAwake())
	{
		Vel = FVector::ZeroVector;
		if (Lamp) Lamp->SetIntensity(0.f);
		if (Hum) { Hum->Stop(); Hum = nullptr; }
		SetActorTickEnabled(false);
		return;
	}
	const bool bSim = ShouldSimulate();
	SetupBody(bSim);
	if (!Driver) { InThrottle = InSteer = 0.f; bInBrake = true; }   // parked: the brake is on
	if (TestT > 0.f) { TestT -= Dt; InThrottle = TestTh; InSteer = TestSt; bInBrake = bTestBr; }
	if (bSim)
	{
		Simulate(Dt);
		SyncT -= Dt;
		if (LocallyDriven() && !HasAuthority() && SyncT <= 0.f)
		{
			SyncT = 0.05f;
			const FRotator R = GetActorRotation();
			ServerSync(GetActorLocation(), R.Yaw, R.Pitch, R.Roll, Vel);
		}
	}
	else if (!HasAuthority() && bNet)
	{
		// someone else's vehicle: glide toward the server's copy, a little ahead by its speed
		NetAge = FMath::Min(NetAge + Dt, 0.25f);
		const FVector Want = NetLoc + NetVel * NetAge;
		SetActorLocationAndRotation(FMath::VInterpTo(GetActorLocation(), Want, Dt, 14.f), FMath::RInterpTo(GetActorRotation(), NetRot, Dt, 12.f), false, nullptr, ETeleportType::TeleportPhysics);
		Vel = NetVel;
	}
	LastServerLoc = GetActorLocation();
	if (HasAuthority() && Driver && Vel.Size2D() > 250.f)
	{
		NoiseT -= Dt;
		if (NoiseT <= 0.f)
		{
			NoiseT = 0.7f;
			if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>())
				GM->ReportNoise(GetActorLocation(), IsBoat() ? 2400.f : 2000.f, Driver);
		}
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	// wheels roll, headlights on with a driver, the engine note follows the speed
	const float Sp = FVector::DotProduct(Vel, GetActorForwardVector());
	WheelSpin = FMath::Fmod(WheelSpin + Sp * Dt / 57.f * 57.3f, 360.f);
	for (int32 i = 0; i < Wheels.Num(); ++i)
		if (Wheels[i])
		{
			Wheels[i]->SetRelativeRotation(FRotator(WheelSpin, (i < 2 ? InSteer * 25.f : 0.f), 90.f));
			if (bSim && !IsBoat()) { FVector RL = Wheels[i]->GetRelativeLocation(); RL.Z = -25.f + FMath::Clamp((bGrounded ? Comp[i] : 0.f) - 30.f, -30.f, 30.f); Wheels[i]->SetRelativeLocation(RL); }
		}
	if (Lamp) Lamp->SetIntensity(Driver ? 9000.f : 0.f);
	if (IsBoat())
	{
		// a white wake behind the stern while it moves
		WakeT -= Dt;
		if (WakeT <= 0.f && Vel.Size2D() > 400.f)
		{
			WakeT = 0.09f;
			const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
			FVector At = GetActorLocation() - GetActorForwardVector() * 230.f;
			if (Pl) At.Z = Pl->SeaZ(At.X, At.Y) + 8.f;
			AXeniaFX::Burst(GetWorld(), At, FLinearColor(0.88f, 0.96f, 1.f), 70.f + Vel.Size2D() * (IsDart() ? 0.05f : 0.03f), 0.55f, IsDart() ? 5 : 3);
		}
	}
	if (Driver && !Hum) Hum = XeniaSynth::StartLoop(this, XeniaSynth::EngineRoar, 0.3f, false);
	if (Hum)
	{
		if (!Driver) { Hum->Stop(); Hum = nullptr; }
		else { Hum->SetPitchMultiplier(0.55f + 0.9f * FMath::Clamp(FMath::Abs(Sp) / TopSpeed(), 0.f, 1.f)); Hum->SetVolumeMultiplier(0.18f + 0.25f * FMath::Clamp(FMath::Abs(InThrottle), 0.f, 1.f)); }
	}
}

bool AXeniaBuggy::IsSimulating() const { return Box && Box->IsSimulatingPhysics(); }
