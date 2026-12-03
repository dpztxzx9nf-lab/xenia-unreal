#include "XeniaBuggy.h"
#include "XeniaCharacter.h"
#include "XeniaRattler.h"
#include "XeniaWildlife.h"
#include "XeniaPlanet.h"
#include "XeniaWorld.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaSynth.h"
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
			if (Shallow >= MinDepth) { Out = FVector(P.X, P.Y, Sea); return true; }
		}
	return false;
}

void AXeniaBuggy::SimulateBoat(float Dt)
{
	Dt = FMath::Min(Dt, 0.05f);
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	const FVector L = GetActorLocation();
	const float Yaw0 = GetActorRotation().Yaw;
	const FVector Fwd = FRotator(0, Yaw0, 0).Vector(), Right = FRotator(0, Yaw0 + 90.f, 0).Vector();
	FCollisionQueryParams Q(TEXT("XeniaBoat"), false, this);
	if (Driver) Q.AddIgnoredActor(Driver);
	// what is under the keel
	const float GroundZ = KeelFloor(W, Pl, L, this, Driver);
	const float SeaZ = Pl ? Pl->SeaZ(L.X, L.Y) : 0.f;
	bFloating = GroundZ < SeaZ - 45.f;
	const float Top = bFloating ? TopSpeed() : BoatBeached;
	float Fv = FVector::DotProduct(Vel, Fwd), Rv = FVector::DotProduct(Vel, Right);
	if (InThrottle > 0.05f) Fv += InThrottle * (Fv < 0.f ? 1800.f : (IsDart() ? 1700.f : 950.f)) * Dt;
	else if (InThrottle < -0.05f) Fv += InThrottle * (Fv > 0.f ? 1800.f : 520.f) * Dt;
	else Fv = FMath::FInterpConstantTo(Fv, 0.f, Dt, bFloating ? 240.f : 700.f);
	if (bInBrake) Fv = FMath::FInterpConstantTo(Fv, 0.f, Dt, 1500.f);
	Fv = FMath::Clamp(Fv, -Top * 0.35f, Top);
	Rv *= FMath::Exp(-1.3f * Dt);   // the stern slides a little in a turn
	// a boat turns while it moves (a little even when nearly still, so you can swing the bow round)
	const float Mov = FMath::Clamp(FMath::Abs(Fv) / 450.f, 0.25f, 1.f) * FMath::Lerp(1.f, IsDart() ? 0.45f : 0.6f, FMath::Clamp(FMath::Abs(Fv) / TopSpeed(), 0.f, 1.f));
	const float Yaw = Yaw0 + InSteer * 75.f * Mov * (Fv < -20.f ? -1.f : 1.f) * Dt;
	const FVector Fwd2 = FRotator(0, Yaw, 0).Vector(), Right2 = FRotator(0, Yaw + 90.f, 0).Vector();
	FVector H = Fwd2 * Fv + Right2 * Rv;
	FVector NewL = L + H * Dt;
	// rocks, walls, animals: bump and slow down
	FHitResult Hit;
	FCollisionObjectQueryParams OQ; OQ.AddObjectTypesToQuery(ECC_WorldStatic); OQ.AddObjectTypesToQuery(ECC_WorldDynamic); OQ.AddObjectTypesToQuery(ECC_Pawn);
	if (H.SizeSquared2D() > 1.f && W->SweepSingleByObjectType(Hit, L + FVector(0, 0, 40.f), NewL + FVector(0, 0, 40.f), FRotator(0, Yaw, 0).Quaternion(), OQ, FCollisionShape::MakeBox(FVector(190.f, 80.f, 20.f)), Q) && !Hit.bStartPenetrating)
	{
		// v0.17: a live animal or Rattler in the way is rammed at speed (and ploughed through), not a wall
		AActor* Rm = Cast<AXeniaRattler>(Hit.GetActor());
		if (const AXeniaCreature* Cr = Cast<AXeniaCreature>(Hit.GetActor()); Cr && !Cr->bDead) Rm = Hit.GetActor();
		const float RamSp = H.Size2D();
		if (Rm && RamCd <= 0.f && RamSp > 600.f && LocallyDriven()) { RamCd = 0.4f; if (HasAuthority()) ServerRam_Implementation(Rm, RamSp); else ServerRam(Rm, RamSp); }
		if (Rm && RamSp >= 600.f) H *= 0.9f;
		else {
		const FVector N = FVector(Hit.ImpactNormal.X, Hit.ImpactNormal.Y, 0.f).GetSafeNormal();
		const float Into = FVector::DotProduct(H, N);
		{ static int32 Dbg = 0; if (Dbg++ < 6) UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBoat bump actor=%s comp=%s at=%s normal=%s boat=%s"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), *Hit.ImpactPoint.ToCompactString(), *Hit.ImpactNormal.ToCompactString(), *L.ToCompactString()); }
		if (Into < 0.f) H -= N * Into * 1.2f;
		H *= 0.55f; Fv *= 0.55f;
		NewL = FVector(Hit.Location.X, Hit.Location.Y, L.Z) + N * 5.f + H * Dt;
		}
	}
	// the shore: it will not climb the beach (the server refuses the same thing)
	if (Pl)
	{
		const float NG = KeelFloor(W, Pl, NewL, this, Driver);
		if (NG > Pl->SeaZ(NewL.X, NewL.Y) + BoatMaxAboveSea) { static int32 Dbg2 = 0; if (Dbg2++ < 4) UE_LOG(LogXeniaBuggy, Log, TEXT("XeniaBoat shore ng=%.0f sea=%.0f at=%s"), NG, Pl->SeaZ(NewL.X, NewL.Y), *NewL.ToCompactString()); NewL = L; H *= 0.2f; Fv *= 0.2f; }
	}
	NewL.X = FMath::Clamp(NewL.X, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	NewL.Y = FMath::Clamp(NewL.Y, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	const float Now = W->GetTimeSeconds();
	const float WantZ = (bFloating ? Pl->SeaZ(NewL.X, NewL.Y) + 22.f + 6.f * FMath::Sin(Now * 1.9f) : FMath::Max(GroundZ + 18.f, Pl->SeaZ(NewL.X, NewL.Y) + 10.f));
	NewL.Z = FMath::FInterpTo(L.Z, WantZ, Dt, 5.f);
	Vel = FVector(H.X, H.Y, 0.f);
	RamCd -= Dt;
	const float Sp = FMath::Clamp(Fv / TopSpeed(), -1.f, 1.f);
	const FRotator Cur = GetActorRotation();
	const FRotator Want(bFloating ? -5.f * FMath::Max(0.f, Sp) + 2.f * FMath::Sin(Now * 1.3f) : 0.f, Yaw, bFloating ? -InSteer * 9.f * FMath::Abs(Sp) + 2.5f * FMath::Sin(Now * 1.7f) : 0.f);
	SetActorLocationAndRotation(NewL, FRotator(FMath::FInterpTo(Cur.Pitch, Want.Pitch, Dt, 5.f), Yaw, FMath::FInterpTo(Cur.Roll, Want.Roll, Dt, 5.f)), false, nullptr, ETeleportType::TeleportPhysics);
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
	if (LocallyDriven()) return;   // the driver's own copy leads; the server only checks it
	Super::PostNetReceiveLocationAndRotation();
}

void AXeniaBuggy::OnRep_ReplicatedMovement()
{
	if (LocallyDriven()) return;
	Super::OnRep_ReplicatedMovement();
}

void AXeniaBuggy::OnRep_Driver()
{
	if (!Driver) { InThrottle = InSteer = 0.f; bInBrake = false; }
}

bool AXeniaBuggy::Enter(AXeniaCharacter* C)
{
	if (!HasAuthority() || !C || C->bDead || Driver || C->Vehicle) return false;
	if (FVector::Dist(C->GetActorLocation(), GetActorLocation()) > UseRange + 150.f) return false;
	Driver = C;
	SetOwner(C->GetController());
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
	IdleT = 6.f;   // keep settling on the server for a bit (it may still be rolling)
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
	const float Dt = FMath::Max(0.03f, Now - LastSyncAt);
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

void AXeniaBuggy::Simulate(float Dt)
{
	if (IsBoat()) { SimulateBoat(Dt); return; }
	Dt = FMath::Min(Dt, 0.05f);
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	FVector L = GetActorLocation();
	const float Yaw0 = GetActorRotation().Yaw;
	const FVector Fwd = FRotator(0, Yaw0, 0).Vector(), Right = FRotator(0, Yaw0 + 90.f, 0).Vector();
	// ground under the four wheels
	FCollisionQueryParams Q(TEXT("XeniaBuggy"), false, this);
	if (Driver) Q.AddIgnoredActor(Driver);
	float Hz[4]; int32 NHit = 0; float GSum = 0.f;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector P = L + Fwd * (i < 2 ? HalfL : -HalfL) + Right * ((i % 2) ? HalfW : -HalfW);
		FHitResult H;
		if (W->LineTraceSingleByChannel(H, FVector(P.X, P.Y, L.Z + 160.f), FVector(P.X, P.Y, L.Z - 600.f), ECC_WorldStatic, Q)) { Hz[i] = H.ImpactPoint.Z; GSum += Hz[i]; ++NHit; }
		else Hz[i] = L.Z - 600.f;
	}
	float GroundZ = NHit ? GSum / NHit : -1e9f;
	if (NHit < 4 && Pl) GroundZ = FMath::Max(GroundZ, Pl->LandZ(L.X, L.Y));
	const float SeaZ = Pl ? Pl->SeaZ(L.X, L.Y) : -1e9f;
	bFloating = GroundZ < SeaZ - 40.f;
	const float Base = bFloating ? SeaZ + 30.f : GroundZ + RideH;
	// throttle, brakes, grip
	float Fv = FVector::DotProduct(Vel, Fwd), Rv = FVector::DotProduct(Vel, Right);
	const float Top = bFloating ? WaterSpeed : MaxSpeed;
	if (InThrottle > 0.05f) Fv += InThrottle * (Fv < 0.f ? 3200.f : (bFloating ? 600.f : 1500.f)) * Dt;
	else if (InThrottle < -0.05f) Fv += InThrottle * (Fv > 0.f ? 3200.f : 900.f) * Dt;
	else Fv = FMath::FInterpConstantTo(Fv, 0.f, Dt, bFloating ? 300.f : 450.f);
	if (bInBrake) Fv = FMath::FInterpConstantTo(Fv, 0.f, Dt, 3600.f);
	Fv = FMath::Clamp(Fv, -Top * 0.4f, Top);
	if (FMath::Abs(Fv) > Top) Fv = FMath::FInterpTo(Fv, Top * FMath::Sign(Fv), Dt, 2.f);
	const float Grip = bFloating ? 1.5f : (bInBrake ? 2.5f : 9.f);   // the handbrake lets the back end slide
	if (bGrounded || bFloating) Rv *= FMath::Exp(-Grip * Dt);
	// steering: tighter at low speed, none when stopped
	const float SpeedK = FMath::Clamp(FMath::Abs(Fv) / 500.f, 0.f, 1.f) * FMath::Lerp(1.f, 0.55f, FMath::Clamp(FMath::Abs(Fv) / MaxSpeed, 0.f, 1.f));
	float Yaw = Yaw0;
	if (bGrounded || bFloating) Yaw += InSteer * (bInBrake ? 120.f : 85.f) * SpeedK * FMath::Sign(Fv == 0.f ? 1.f : Fv) * Dt;
	const FVector Fwd2 = FRotator(0, Yaw, 0).Vector(), Right2 = FRotator(0, Yaw + 90.f, 0).Vector();
	FVector H = (bGrounded || bFloating) ? Fwd2 * Fv + Right2 * Rv : FVector(Vel.X, Vel.Y, 0.f);
	// hills slow you down going up, speed you up going down
	float Pitch = 0.f, Roll = 0.f;
	if (NHit == 4 && !bFloating)
	{
		Pitch = FMath::RadiansToDegrees(FMath::Atan2(((Hz[0] + Hz[1]) - (Hz[2] + Hz[3])) * 0.5f, 2.f * HalfL));
		Roll = FMath::RadiansToDegrees(FMath::Atan2(((Hz[0] + Hz[2]) - (Hz[1] + Hz[3])) * 0.5f, 2.f * HalfW));
		if (bGrounded) H -= Fwd2 * 980.f * FMath::Sin(FMath::DegreesToRadians(Pitch)) * 0.55f * Dt;
	}
	// vertical: stick to the ground, fly off crests, fall, land
	float Vz = Vel.Z;
	float Z = L.Z;
	if (bFloating) { Z = FMath::FInterpTo(Z, Base + 8.f * FMath::Sin(W->GetTimeSeconds() * 2.f), Dt, 4.f); Vz = 0.f; bGrounded = false; }
	else if (bGrounded && Base <= Z + 60.f && Base >= Z - 35.f - FMath::Max(0.f, -Vz) * Dt && !(Vz > 300.f && Z + Vz * Dt > Base + 10.f))
	{
		Vz = (Base - Z) / Dt * 0.6f + Vz * 0.4f;   // keeps a little upward speed for jumps off crests
		Z = Base;
	}
	else
	{
		Vz -= 980.f * 1.4f * Dt;
		Z += Vz * Dt;
		if (Z <= Base) { if (Vz < -700.f && Driver) AXeniaFX::Burst(W, L - FVector(0, 0, RideH), FLinearColor(0.6f, 0.5f, 0.38f), 120.f, 0.5f, 8); Z = Base; Vz = 0.f; bGrounded = true; }
		else bGrounded = false;
	}
	if (!bGrounded && !bFloating && Z <= Base + 2.f) bGrounded = true;
	FVector NewL(L.X + H.X * Dt, L.Y + H.Y * Dt, Z);
	// bump into rocks, walls and Rattlers
	FHitResult Hit;
	FCollisionObjectQueryParams OQ; OQ.AddObjectTypesToQuery(ECC_WorldStatic); OQ.AddObjectTypesToQuery(ECC_WorldDynamic); OQ.AddObjectTypesToQuery(ECC_Pawn);
	const FQuat Qr = FRotator(0, Yaw, 0).Quaternion();
	if (H.SizeSquared2D() > 1.f && W->SweepSingleByObjectType(Hit, L + FVector(0, 0, 40.f), NewL + FVector(0, 0, 40.f), Qr, OQ, FCollisionShape::MakeBox(FVector(175.f, 85.f, 25.f)), Q) && !Hit.bStartPenetrating)
	{
		AActor* R = Cast<AXeniaRattler>(Hit.GetActor());
		if (const AXeniaCreature* C = Cast<AXeniaCreature>(Hit.GetActor()); C && !C->bDead) R = Hit.GetActor();   // v0.15: animals too
		const float Sp = H.Size2D();
		if (R && RamCd <= 0.f && Sp > 600.f && LocallyDriven()) { RamCd = 0.4f; if (HasAuthority()) ServerRam_Implementation(R, Sp); else ServerRam(R, Sp); }
		if (!R || Sp < 600.f)
		{
			const FVector N = FVector(Hit.ImpactNormal.X, Hit.ImpactNormal.Y, 0.f).GetSafeNormal();
			if (Hit.ImpactNormal.Z < 0.6f)   // a wall, not a ramp
			{
				const float Into = FVector::DotProduct(H, N);
				if (Into < 0.f) H -= N * Into * 1.3f;
				H *= 0.6f;
				NewL = FVector(Hit.Location.X, Hit.Location.Y, Z) + N * 5.f + H * Dt;
			}
		}
		else H *= 0.85f;   // plough through the Rattler
	}
	RamCd -= Dt;
	NewL.X = FMath::Clamp(NewL.X, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	NewL.Y = FMath::Clamp(NewL.Y, -XeniaWorld::WorldHalf + 1500.f, XeniaWorld::WorldHalf - 1500.f);
	Vel = FVector(H.X, H.Y, Vz);
	const FRotator Cur = GetActorRotation();
	const FRotator Want(bFloating ? 2.f * FMath::Sin(W->GetTimeSeconds() * 1.3f) : (bGrounded ? Pitch : Cur.Pitch), Yaw, bFloating ? 3.f * FMath::Sin(W->GetTimeSeconds() * 1.7f) : (bGrounded ? Roll : Cur.Roll));
	SetActorLocationAndRotation(NewL, FRotator(FMath::FInterpTo(Cur.Pitch, Want.Pitch, Dt, 10.f), Yaw, FMath::FInterpTo(Cur.Roll, Want.Roll, Dt, 10.f)), false, nullptr, ETeleportType::TeleportPhysics);
}

void AXeniaBuggy::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Driver && (Driver->bDead || !IsValid(Driver)) && HasAuthority()) Exit(true);
	if (LocallyDriven())
	{
		Simulate(Dt);
		SyncT -= Dt;
		if (!HasAuthority() && SyncT <= 0.f)
		{
			SyncT = 0.05f;
			const FRotator R = GetActorRotation();
			ServerSync(GetActorLocation(), R.Yaw, R.Pitch, R.Roll, Vel);
		}
	}
	else if (HasAuthority() && !Driver && IdleT > 0.f)
	{
		IdleT -= Dt;
		InThrottle = InSteer = 0.f; bInBrake = true;
		Simulate(Dt);
	}
	else if (!HasAuthority() && Driver)
	{
		// someone else is driving: spin the wheels by how far it moved
		Vel = (GetActorLocation() - LastServerLoc) / FMath::Max(Dt, 0.001f);
	}
	LastServerLoc = GetActorLocation();
	if (GetNetMode() == NM_DedicatedServer) return;
	// wheels roll, headlights on with a driver, the engine note follows the speed
	const float Sp = FVector::DotProduct(Vel, GetActorForwardVector());
	WheelSpin = FMath::Fmod(WheelSpin + Sp * Dt / 57.f * 57.3f, 360.f);
	for (int32 i = 0; i < Wheels.Num(); ++i)
		if (Wheels[i]) Wheels[i]->SetRelativeRotation(FRotator(WheelSpin, (i < 2 ? InSteer * 25.f : 0.f), 90.f));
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
