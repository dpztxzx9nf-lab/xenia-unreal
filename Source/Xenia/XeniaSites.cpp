#include "XeniaSites.h"
#include "XeniaPOI.h"
#include "XeniaCharacter.h"
#include "XeniaExtract.h"
#include "XeniaFX.h"
#include "XeniaLoot.h"
#include "XeniaRattler.h"
#include "XeniaRattlerAI.h"
#include "XeniaPlanet.h"
#include "XeniaBase.h"
#include "XeniaTypes.h"
#include "XeniaWorld.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaSite, Log, All);

namespace
{
	constexpr float RampRise = 520.f;      // Echo Spire: how far each flight climbs
	constexpr int32 SpireFlights = 10;
	constexpr float SpireHalf = 1100.f;    // the flights run round a square this far from the core
}

float AXeniaSite::RestockSecs = 540.f;

void AXeniaSite::TestClearLoot() { for (TWeakObjectPtr<AActor>& A : Loot) if (A.IsValid()) A->Destroy(); Loot.Reset(); LootT = 0.f; }

AXeniaSite::AXeniaSite()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AXeniaSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AXeniaSite, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AXeniaSite, FootDepth, COND_InitialOnly);
	DOREPLIFETIME(AXeniaSite, LiveGuards);
}

const TCHAR* AXeniaSite::KindName(int32 K)
{
	static const TCHAR* N[NumKinds] = { TEXT("The Marigold"), TEXT("Gilder's Rest"), TEXT("Echo Spire") };
	return N[FMath::Clamp(K, 0, NumKinds - 1)];
}

const TCHAR* AXeniaSite::KindBlurb(int32 K)
{
	static const TCHAR* N[NumKinds] =
	{
		TEXT("A trader's ship wrecked in the shallows off a beach. The captain's cabin still holds a chest, and the old pier is a dock for boats."),
		TEXT("A frontier town near the coast: clinic, garage, diner, the marshal's safe and a water tower you can climb."),
		TEXT("A black tower on the high ground, seen from far off. Climb the ramp to the top for the best view and the best loot nearby."),
	};
	return N[FMath::Clamp(K, 0, NumKinds - 1)];
}

float AXeniaSite::Radius() const { return Kind == 0 ? 3600.f : (Kind == 1 ? 3800.f : 2200.f); }
float AXeniaSite::TopHeight() const { return Kind == 0 ? 330.f : (Kind == 1 ? 700.f : SpireFlights * RampRise); }

AXeniaSite* AXeniaSite::Find(const UWorld* W, int32 K)
{
	for (TActorIterator<AXeniaSite> It(const_cast<UWorld*>(W)); It; ++It) if (It->Kind == K) return *It;
	return nullptr;
}

float AXeniaSite::FarOut(const UWorld* W, const FVector& At)
{
	const AXeniaSite* Town = W ? Find(W, 1) : nullptr;
	if (!Town) return 0.f;
	const float D = FVector2D::Distance(FVector2D(At), FVector2D(Town->GetActorLocation()));
	return FMath::Clamp((D - FarNear) / (FarFull - FarNear), 0.f, 1.f);
}

void AXeniaSite::B(UInstancedStaticMeshComponent* M, float X, float Y, float Z, float SX, float SY, float SZ, float Yaw, float Pitch, float Roll)
{
	XeniaKit::Box(M, FVector(X, Y, Z), FVector(SX, SY, SZ), FRotator(Pitch, Yaw, Roll));
	++NumBoxes;
}

void AXeniaSite::AddLight(const FVector& At, const FLinearColor& C, float I, float R)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UPointLightComponent* P = NewObject<UPointLightComponent>(this);
	P->SetupAttachment(RootComponent); P->SetRelativeLocation(At);
	P->SetIntensity(I); P->SetAttenuationRadius(R); P->SetLightColor(C); P->SetCastShadows(false);
	P->RegisterComponent();
	Lights.Add(P); LightBase.Add(I);
}

// a stepped foundation: a flat top at the origin, then layers dropping 40 cm at a time to meet the ground, so nothing needs climbing
void AXeniaSite::Plinth(float SX, float SY)
{
	const int32 N = FMath::Clamp(FMath::CeilToInt(FootDepth / 40.f), 1, 14);
	for (int32 k = 0; k < N; ++k)
	{
		const float Top = -40.f * k, H = FootDepth + Top;
		if (H <= 1.f) break;
		B(Wall, 0, 0, Top - H * 0.5f, SX + 640.f * k, SY + 640.f * k, H);
	}
}

// four walls with a doorway, a lintel and a roof
void AXeniaSite::Hut(float CX, float CY, float SX, float SY, float H, int32 DoorSide, float DoorW, UInstancedStaticMeshComponent* Walls, UInstancedStaticMeshComponent* RoofM)
{
	const float T = 40.f, DH = 250.f;
	auto AlongX = [&](float Y, bool bDoor)
	{
		if (!bDoor) { B(Walls, CX, Y, H * 0.5f, SX, T, H); return; }
		const float Seg = (SX - DoorW) * 0.5f;
		B(Walls, CX - SX * 0.5f + Seg * 0.5f, Y, H * 0.5f, Seg, T, H);
		B(Walls, CX + SX * 0.5f - Seg * 0.5f, Y, H * 0.5f, Seg, T, H);
		B(Walls, CX, Y, (DH + H) * 0.5f, DoorW + 2.f, T, H - DH);
	};
	auto AlongY = [&](float X, bool bDoor)
	{
		if (!bDoor) { B(Walls, X, CY, H * 0.5f, T, SY, H); return; }
		const float Seg = (SY - DoorW) * 0.5f;
		B(Walls, X, CY - SY * 0.5f + Seg * 0.5f, H * 0.5f, T, Seg, H);
		B(Walls, X, CY + SY * 0.5f - Seg * 0.5f, H * 0.5f, T, Seg, H);
		B(Walls, X, CY, (DH + H) * 0.5f, T, DoorW + 2.f, H - DH);
	};
	AlongX(CY - SY * 0.5f, DoorSide == 3); AlongX(CY + SY * 0.5f, DoorSide == 2);
	AlongY(CX + SX * 0.5f, DoorSide == 0); AlongY(CX - SX * 0.5f, DoorSide == 1);
	B(RoofM, CX, CY, H + 15.f, SX + 90.f, SY + 90.f, 30.f);
}

void AXeniaSite::BeginPlay()
{
	Super::BeginPlay();
	Build();
	UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite %s at=%s boxes=%d foot=%.0f"), KindName(Kind), *GetActorLocation().ToCompactString(), NumBoxes, FootDepth);
	if (HasAuthority()) { SpawnLoot(); SpawnGuards(); }
}

void AXeniaSite::Build()
{
	FLinearColor Cw, Ct, Cr, Cg;
	switch (Kind)
	{
	case 0: Cw = FLinearColor(0.30f, 0.18f, 0.09f); Ct = FLinearColor(0.88f, 0.84f, 0.70f); Cr = FLinearColor(0.7f, 0.12f, 0.1f); Cg = FLinearColor(1.f, 0.6f, 0.2f); break;
	case 1: Cw = FLinearColor(0.72f, 0.5f, 0.3f); Ct = FLinearColor(0.2f, 0.36f, 0.5f); Cr = FLinearColor(0.75f, 0.14f, 0.1f); Cg = FLinearColor(1.f, 0.8f, 0.3f); break;
	default: Cw = FLinearColor(0.09f, 0.1f, 0.14f); Ct = FLinearColor(0.3f, 0.36f, 0.44f); Cr = FLinearColor(0.95f, 0.42f, 0.04f); Cg = FLinearColor(0.2f, 0.9f, 1.f); break;
	}
	Wall = XeniaKit::MakeIsm(this, TEXT("SiteWall"), Cw, false, true);
	Tin = XeniaKit::MakeIsm(this, TEXT("SiteTin"), Ct, false, true);
	Red = XeniaKit::MakeIsm(this, TEXT("SiteRed"), Cr, false, true);
	Glow = XeniaKit::MakeIsm(this, TEXT("SiteGlow"), Cg, true, false);
	NumBoxes = 0;
	if (Kind == 0) BuildWreck(); else if (Kind == 1) BuildTown(); else BuildSpire();
	BuildStreets();
}

// ------------------------------------------------------------------ the Marigold: local +X along the ship, Z = 0 at the sea surface, the pier runs out of the stern (-X)
void AXeniaSite::BuildWreck()
{
	const float F = FootDepth;
	FRandomStream R(1800);
	// the keel on the seabed and a broken ring of ribs standing out of the water
	B(Wall, 0, 0, -F + 60.f, 4200.f, 200.f, 120.f);
	for (int32 i = 0; i < 10; ++i)
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float X = -2000.f + i * 440.f;
			const float Len = (F + 130.f) * (i < 4 ? 1.f : (i < 7 ? R.FRandRange(0.55f, 0.9f) : R.FRandRange(0.3f, 0.6f)));   // the bow is more broken
			B(Wall, X, s * 520.f, -F + Len * 0.5f, 60.f, 60.f, Len, 0.f, 0.f, s * 12.f);
			if (i % 2 == 0 && i < 6) B(Wall, X + 220.f, s * 560.f, -90.f, 380.f, 36.f, 150.f);   // planking between the ribs
		}
	// the stern deck, level, and the bow deck, tilted up
	B(Wall, -800.f, 0, 110.f, 2800.f, 1100.f, 40.f);
	B(Tin, 1480.f, 0, 262.f, 1750.f, 1000.f, 36.f, 0.f, 9.f);
	B(Red, -900.f, 560.f, 150.f, 2200.f, 36.f, 60.f); B(Red, -800.f, -560.f, 150.f, 1500.f, 36.f, 60.f);   // red gunwales, one side broken
	// the captain's cabin on the stern deck, door facing the bow, with half its roof gone
	B(Wall, -2100.f, 335.f, 340.f, 40.f, 430.f, 420.f); B(Wall, -2100.f, -335.f, 340.f, 40.f, 430.f, 420.f); B(Wall, -2100.f, 0, 520.f, 40.f, 240.f, 60.f);   // back wall with a door onto the pier
	B(Wall, -1500.f, 540.f, 340.f, 1200.f, 40.f, 420.f); B(Wall, -1500.f, -540.f, 340.f, 1200.f, 40.f, 420.f);
	B(Wall, -900.f, 330.f, 340.f, 40.f, 440.f, 420.f); B(Wall, -900.f, -330.f, 340.f, 40.f, 440.f, 420.f); B(Wall, -900.f, 0, 520.f, 40.f, 230.f, 60.f);
	B(Tin, -1600.f, 270.f, 565.f, 1000.f, 540.f, 30.f, 0.f, 0.f, 5.f);
	// a glowing mark on the floor where the chest is
	B(Glow, -1500.f, 0, 134.f, 160.f, 160.f, 4.f);
	B(Red, -1500.f, 0, 160.f, 140.f, 90.f, 60.f);   // the chest
	// the broken mast, a torn sail and a lantern
	B(Wall, 150.f, 0, 1350.f, 70.f, 70.f, 2500.f, 0.f, 0.f, 7.f);
	B(Wall, 190.f, 0, 1900.f, 60.f, 1000.f, 50.f, 0.f, 0.f, 7.f);
	B(Tin, 190.f, 20.f, 1450.f, 18.f, 820.f, 880.f, 0.f, 0.f, 7.f);
	B(Glow, 350.f, 0, 2560.f, 90.f, 90.f, 130.f);
	AddLight(FVector(350, 0, 2560), FLinearColor(1.f, 0.55f, 0.2f), 9000.f, 2600.f);
	// a fallen spar, barrels and crates on the deck
	B(Wall, 700.f, -250.f, 160.f, 900.f, 50.f, 50.f, 14.f, 4.f);
	B(Red, -300.f, 330.f, 180.f, 110.f, 110.f, 110.f, 20.f); B(Wall, -120.f, 380.f, 170.f, 90.f, 90.f, 90.f, -15.f); B(Tin, -420.f, -380.f, 175.f, 100.f, 100.f, 100.f, 35.f);
	// the pier: planks on posts running out of the stern, a bollard and a lamp at the end, a gangway down into the water
	B(Wall, -3450.f, 0, 108.f, 2700.f, 330.f, 34.f);
	for (int32 i = 0; i < 6; ++i) for (int32 s = -1; s <= 1; s += 2) B(Wall, -2300.f - i * 480.f, s * 150.f, (125.f - F) * 0.5f, 44.f, 44.f, F + 125.f);
	B(Red, -4300.f, 140.f, 150.f, 60.f, 60.f, 90.f); B(Red, -4300.f, -140.f, 150.f, 60.f, 60.f, 90.f);
	B(Wall, -4700.f, 160.f, 380.f, 36.f, 36.f, 500.f); B(Glow, -4700.f, 160.f, 660.f, 90.f, 90.f, 90.f);
	AddLight(FVector(-4700, 160, 660), FLinearColor(1.f, 0.7f, 0.35f), 4500.f, 1500.f);
	XeniaKit::Ramp(Wall, FVector(-5600.f, 0, -110.f), FVector(-4800.f, 0, 125.f), 300.f);   // the gangway: down from the pier end into the water
	// a boarding ramp from the water up to the stern deck
	XeniaKit::Ramp(Wall, FVector(450.f, 1550.f, -110.f), FVector(450.f, 580.f, 130.f), 280.f);
	NumBoxes += 2;
}

// ------------------------------------------------------------------ Gilder's Rest
void AXeniaSite::BuildTown()
{
	Plinth(6400.f, 5600.f);
	FRandomStream R(1810);
	// low perimeter wall with four gates
	for (int32 side = 0; side < 4; ++side)
	{
		const bool bX = side < 2; const float Sg = (side & 1) ? 1.f : -1.f;
		const float Half = bX ? 3000.f : 2600.f;
		for (float P = -Half + 250.f; P < Half - 250.f; P += 900.f)
		{
			if (FMath::Abs(P + 450.f) < 500.f || R.FRand() < 0.2f) continue;   // the gate in the middle of each side, and a few gaps
			if (bX) B(Wall, P + 450.f, Sg * 2650.f, 70.f, 780.f, 40.f, 140.f); else B(Wall, Sg * 3050.f, P + 450.f, 70.f, 40.f, 780.f, 140.f);
		}
	}
	// the clinic (north): a red cross on the roof
	Hut(0, 2000, 1400, 1000, 300, 3, 260, Tin, Red);
	B(Red, 0, 2000, 390.f, 360.f, 90.f, 60.f); B(Red, 0, 2000, 390.f, 90.f, 360.f, 60.f);
	B(Glow, 0, 2000, 40.f, 150.f, 150.f, 4.f);
	B(Wall, 300, 2300, 60.f, 400.f, 100.f, 90.f);   // a bunk
	// the garage (west): open front, a wrecked buggy shell inside, tin roof
	Hut(-2200, 0, 1500, 1300, 340, 0, 760, Tin, Wall);
	B(Red, -2300, -100, 100.f, 420.f, 220.f, 120.f, 10.f); B(Tin, -2250, -100, 190.f, 200.f, 200.f, 60.f, 10.f);
	B(Wall, -2700, 450, 60.f, 160.f, 160.f, 120.f); B(Red, -2650, 300, 50.f, 100.f, 100.f, 100.f, 25.f);
	B(Glow, -2300, 450, 40.f, 140.f, 140.f, 4.f);
	// the diner (south-east): a counter, stools and a glowing sign
	Hut(2000, -1800, 1500, 1100, 300, 1, 260, Wall, Red);
	B(Tin, 2000, -2000, 55.f, 1000.f, 90.f, 110.f);
	for (int32 k = 0; k < 4; ++k) B(Red, 1650.f + k * 230.f, -1890.f, 40.f, 60.f, 60.f, 80.f);
	B(Glow, 2000, -1800, 700.f, 700.f, 50.f, 160.f); B(Wall, 2000, -1800, 520.f, 40.f, 40.f, 260.f);
	B(Glow, 1700, -1800, 40.f, 150.f, 150.f, 4.f);
	// the marshal's office (south): a safe with a red stripe
	Hut(-600, -2000, 1300, 1000, 300, 2, 260, Wall, Tin);
	B(Tin, -600, -2300, 80.f, 170.f, 170.f, 160.f); B(Red, -600, -2215, 100.f, 150.f, 8.f, 40.f);
	B(Glow, -600, -2000, 40.f, 140.f, 140.f, 4.f);
	// the water tower (north-east): four legs, a deck at 7 m, the tank, and a beacon; a long ramp climbs to the deck
	for (int32 k = 0; k < 4; ++k) B(Tin, 2500.f + (k & 1 ? 360.f : -360.f), 2000.f + (k & 2 ? 360.f : -360.f), 350.f, 60.f, 60.f, 700.f);
	B(Tin, 2500, 2000, 685.f, 900.f, 900.f, 30.f);
	B(Tin, 2500, 2000, 1150.f, 620.f, 620.f, 900.f); B(Red, 2500, 2000, 1450.f, 640.f, 640.f, 90.f); B(Red, 2500, 2000, 1000.f, 640.f, 640.f, 90.f);
	B(Wall, 2500, 2000, 1850.f, 740.f, 740.f, 60.f, 45.f); B(Wall, 2500, 2000, 2250.f, 50.f, 50.f, 780.f);
	B(Glow, 2500, 2000, 2700.f, 130.f, 130.f, 130.f);
	AddLight(FVector(2500, 2000, 2700), FLinearColor(1.f, 0.18f, 0.1f), 14000.f, 4000.f);
	XeniaKit::Ramp(Wall, FVector(2500, -1000, 0), FVector(2500, 1550, 700), 280.f);
	B(Wall, 2500, 2440.f, 715.f, 900.f, 30.f, 60.f); B(Wall, 2940.f, 2000.f, 715.f, 30.f, 900.f, 60.f); B(Wall, 2060.f, 2000.f, 715.f, 30.f, 900.f, 60.f);
	NumBoxes += 2;
	// the plaza: a fire pit, a pump, crates and sandbags
	FirePos = FVector(0, 0, 30);
	for (int32 k = 0; k < 8; ++k) { const float A = k * PI / 4.f; B(Tin, 150.f * FMath::Cos(A), 150.f * FMath::Sin(A), 30.f, 70.f, 70.f, 60.f, FMath::RadiansToDegrees(A)); }
	B(Glow, 0, 0, 35.f, 130.f, 130.f, 60.f);
	AddLight(FVector(0, 0, 160), FLinearColor(1.f, 0.55f, 0.18f), 6000.f, 1800.f);
	B(Wall, -300, 1000, 60.f, 140.f, 140.f, 120.f, 20.f); B(Red, -120, 1050, 50.f, 100.f, 100.f, 100.f, -10.f); B(Tin, 1100, 300, 55.f, 110.f, 110.f, 110.f, 40.f);
	B(Wall, -1100, -700, 50.f, 400.f, 90.f, 100.f, 25.f); B(Wall, 900, -700, 50.f, 350.f, 90.f, 100.f, -20.f);
	B(Tin, 700, 1100, 200.f, 50.f, 50.f, 400.f); B(Red, 700, 1100, 420.f, 160.f, 24.f, 40.f);   // a pump post with a red flag
	// the gate sign: a tall post with a glowing board at the south gate
	B(Wall, 0, -2850.f, 310.f, 60.f, 60.f, 700.f); B(Red, 0, -2850.f, 620.f, 520.f, 30.f, 160.f); B(Glow, 0, -2865.f, 620.f, 440.f, 6.f, 100.f);
}

// ------------------------------------------------------------------ Echo Spire
void AXeniaSite::BuildSpire()
{
	Plinth(2800.f, 2800.f);
	const float Top = SpireFlights * RampRise;
	B(Wall, 0, 0, Top * 0.5f, 560.f, 560.f, Top);                    // the core
	for (int32 k = 1; k <= 3; ++k) B(Red, 0, 0, Top * k / 4.f, 640.f, 640.f, 150.f);   // hazard bands
	const FVector C[4] = { FVector(-SpireHalf, -SpireHalf, 0), FVector(SpireHalf, -SpireHalf, 0), FVector(SpireHalf, SpireHalf, 0), FVector(-SpireHalf, SpireHalf, 0) };
	for (int32 i = 0; i <= SpireFlights; ++i)
	{
		const FVector P = C[i % 4]; const float Z = i * RampRise;
		B(Tin, P.X, P.Y, Z - 15.f, 460.f, 460.f, 30.f);                // landing
		if (i > 0) B(Tin, P.X, P.Y, Z * 0.5f, 120.f, 120.f, Z);       // pillar
		B(Glow, P.X, P.Y, Z + 2.f, 380.f, 380.f, 4.f);                 // cyan inlay: the way up
	}
	for (int32 s = 0; s < SpireFlights; ++s)
	{
		const FVector A = C[s % 4] + FVector(0, 0, s * RampRise), E = C[(s + 1) % 4] + FVector(0, 0, (s + 1) * RampRise);
		XeniaKit::Ramp(Tin, A, E, 320.f); ++NumBoxes;
		const FVector D = E - A; const float Run = FVector2D(D.X, D.Y).Size();
		const FVector Out = FVector(D.Y, -D.X, 0.f).GetSafeNormal();   // outside of the loop
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, Run)), Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
		const FVector M = (A + E) * 0.5f + Out * 175.f + FVector(0, 0, 45.f);
		B(Wall, M.X, M.Y, M.Z, Run + 40.f, 30.f, 90.f, Yaw, Pitch);   // an outer rail
	}
	// the top: a platform, a low parapet with a gap at the landing, a dish, a mast and the beacon
	B(Tin, 0, 0, Top - 20.f, 1920.f, 1920.f, 40.f);
	B(Wall, 0, -945.f, Top + 45.f, 1920.f, 30.f, 90.f); B(Wall, -945.f, 0, Top + 45.f, 30.f, 1920.f, 90.f);
	B(Wall, -250.f, 945.f, Top + 45.f, 1420.f, 30.f, 90.f); B(Wall, 945.f, -250.f, Top + 45.f, 30.f, 1420.f, 90.f);
	B(Tin, -450.f, -450.f, Top + 420.f, 700.f, 36.f, 700.f, 35.f, 0.f, 25.f);
	B(Wall, -450.f, -450.f, Top + 140.f, 80.f, 80.f, 280.f);
	B(Wall, 0, 0, Top + 900.f, 90.f, 90.f, 1800.f);
	B(Glow, 0, 0, Top + 1880.f, 190.f, 190.f, 190.f);
	B(Glow, 0, 0, Top + 6.f, 700.f, 700.f, 4.f);
	AddLight(FVector(0, 0, Top + 1950.f), FLinearColor(0.2f, 0.9f, 1.f), 90000.f, 9000.f);
	AddLight(FVector(0, 0, Top + 200.f), FLinearColor(0.4f, 0.9f, 1.f), 3500.f, 1800.f);
	// a cache by the foot of the ramp
	B(Red, -650.f, -1500.f, 55.f, 170.f, 120.f, 110.f, 15.f); B(Glow, -650.f, -1500.f, 112.f, 150.f, 100.f, 4.f);
}

// ------------------------------------------------------------------ loot, discovery, life
void AXeniaSite::SpawnLoot()
{
	FRandomStream R(8100 + Kind * 101 + LootSpawns * 17);
	const FTransform AT = GetActorTransform();
	auto Drop = [&](const FVector& Local, const FXeniaItem& It, const FXeniaGun* G)
	{
		const FTransform TT(AT.TransformPosition(Local));
		AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), TT);
		if (!D) return;
		if (G) D->Gun = *G;
		else { D->Full = It; D->ItemKind = It.Kind; D->ItemCount = It.Count; }
		D->FinishSpawning(TT);
		D->SetLifeSpan(0.f);   // a loot drop normally times out after 150 s; a place's loot stays until it is taken
		Loot.Add(D);
	};
	// DESIGN item 1: a place far from town rolls rarer guns (the same rule as every other drop)
	const float FarK = FarOut(GetWorld(), GetActorLocation());
	auto Gun = [&](const FVector& L, int32 MinRarity) { int32 Luck = 1; AXeniaLootDrop::FarRoll(FarK, MinRarity, Luck); const FXeniaGun G = Xenia::RollGun(R, MinRarity, Luck); Drop(L, FXeniaItem(), &G); };
	auto Item = [&](const FVector& L, int32 K, int32 N) { Drop(L, Xenia::MakeItem(K, N), nullptr); };
	auto Part = [&](const FVector& L) { Drop(L, Xenia::MakePart(R.RandRange(0, Xenia::NumPartCodes - 1)), nullptr); };
	if (Kind == 0)   // the Marigold: the captain's chest, the cargo, the pier
	{
		Gun(FVector(-1500, 0, 205), 2); Part(FVector(-1400, 240, 175));
		Item(FVector(-300, -150, 175), Xenia::IT_Cobaltine, 6);
		Item(FVector(1450, 0, 340), Xenia::IT_AmmoCells, 40);
		Item(FVector(-4500, 60, 165), Xenia::IT_MedKit, 1); Item(FVector(-4000, -60, 165), Xenia::IT_Smoke, 2);
	}
	else if (Kind == 1)   // Gilder's Rest: a little of everything, the best behind the marshal's office
	{
		Item(FVector(0, 2000, 40), Xenia::IT_MedKit, 2); Item(FVector(250, 2200, 140), Xenia::IT_Stim, 1); Item(FVector(-250, 2250, 40), Xenia::IT_Shield, 1);
		Item(FVector(-2300, 450, 40), Xenia::IT_AmmoHeavy, 40); Item(FVector(-2700, -300, 40), Xenia::IT_AmmoShells, 24); Item(FVector(-1800, -400, 40), Xenia::IT_Grenade, 2);
		Item(FVector(-2500, 300, 40), Xenia::IT_Plasma, 1);   // Step 3: a worn Plasma Tool Mk I in the garage
		Item(FVector(1900, -1600, 40), Xenia::IT_Meat, 3); Item(FVector(2100, -1600, 40), Xenia::IT_AmmoLight, 60);
		Gun(FVector(-600, -2000, 40), 2); Part(FVector(-900, -2150, 40));
		Part(FVector(2300, 1620, 745)); Item(FVector(2700, 1620, 745), Xenia::IT_Smoke, 2);
		Item(FVector(200, 0, 140), Xenia::IT_AmmoLight, 30);
	}
	else   // Echo Spire: a cache at the foot, supplies half way, the best gun at the top
	{
		Item(FVector(-650, -1350, 150), Xenia::IT_Smoke, 2); Item(FVector(-450, -1350, 150), Xenia::IT_Plasma, 1);   // Step 3: a Mk I at the foot
		Item(FVector(SpireHalf, -SpireHalf, 5 * RampRise + 40.f), Xenia::IT_AmmoCells, 40); Item(FVector(SpireHalf + 40.f, -SpireHalf + 80.f, 5 * RampRise + 40.f), Xenia::IT_MedKit, 2);
		Gun(FVector(-300, -300, SpireFlights * RampRise + 60.f), 3); Part(FVector(350, -350, SpireFlights * RampRise + 40.f)); Part(FVector(-350, 350, SpireFlights * RampRise + 40.f));
	}
	++LootSpawns;
	UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite %s loot spawn=%d drops=%d far=%.2f"), KindName(Kind), LootSpawns, Loot.Num(), FarK);
}

void AXeniaSite::Tick(float Dt)
{
	Super::Tick(Dt);
	Anim += Dt;
	if (HasAuthority())
	{
		Loot.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
		if (Loot.Num() == 0) { LootT += Dt; if (LootT >= RestockSecs) { LootT = 0.f; SpawnLoot(); if (GuardCount() == 0) SpawnGuards(); } }   // a picked-over place restocks after 9 minutes, and so do its guards
		else LootT = 0.f;
		ScanT += Dt;
		if (ScanT >= 0.5f)
		{
			ScanT = 0.f;
			Found.RemoveAll([](const TWeakObjectPtr<AXeniaCharacter>& C) { return !C.IsValid(); });
			for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			{
				AXeniaCharacter* C = *It;
				if (!XeniaHaul::IsHumanAlive(C) || FVector::Dist(C->GetActorLocation(), GetActorLocation()) > Radius() + TopHeight()) continue;
				if (FVector::Dist2D(C->GetActorLocation(), GetActorLocation()) > Radius()) continue;
				if (LiveGuards > 0) AlertGuards(C);
				if (Found.Contains(C)) continue;
				Found.Add(C);
				const TCHAR* GuardNote = LiveGuards > 0 ? TEXT(" It's guarded.") : TEXT("");
				C->ClientBaseMsg(FString::Printf(TEXT("DISCOVERED: %s. %s%s"), KindName(Kind), KindBlurb(Kind), GuardNote), true);
				UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite discovered %s by %s guarded=%d"), KindName(Kind), *C->DisplayName(), LiveGuards);
			}
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		for (int32 i = 0; i < Lights.Num(); ++i)
			if (Lights[i])
			{
				const float Ph = Anim * (Kind == 2 ? 1.6f : 7.f) + i * 1.7f;
				const float K = Kind == 2 ? 0.55f + 0.45f * FMath::Sin(Ph) * FMath::Sin(Ph) : 0.8f + 0.2f * FMath::Sin(Ph) * FMath::Sin(Ph * 1.7f);
				Lights[i]->SetIntensity(LightBase[i] * K);
			}
		if (Kind == 1 && Anim - SmokeT > 0.7f)
		{
			SmokeT = Anim;
			if (const APawn* Pw = UGameplayStatics::GetPlayerPawn(this, 0))
				if (FVector::Dist(Pw->GetActorLocation(), GetActorLocation()) < 12000.f)
					AXeniaFX::Burst(GetWorld(), GetActorTransform().TransformPosition(FirePos + FVector(0, 0, 120)), FLinearColor(0.55f, 0.52f, 0.5f), 70.f, 1.6f, 2);
		}
	}
}

// ------------------------------------------------------------------ placement
namespace
{
	// Step 2: the ground comes from the world rules themselves (the voxel surface), the same before and after it streams in:
	// a trace would depend on what happens to be loaded, and could land on the coarse far surface
	bool GroundOrPlanet(UWorld* W, const AXeniaPlanet* Pl, float X, float Y, float& Z)
	{
		Z = Pl->GroundZ(X, Y); return true;
	}
	float Seabed(UWorld* W, float X, float Y, float Sea)
	{
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
		return Pl ? Pl->GroundZ(X, Y) : Sea - 4000.f;
	}

	// a flat, dry patch near Target big enough for a HalfX x HalfY footprint; relaxes the flatness limit if it has to
	bool FindFlat(UWorld* W, const AXeniaPlanet* Pl, const FVector2D& Target, float HalfX, float HalfY, int32 MaxRing, FVector& OutOrigin, float& OutMin, FVector2D& Info)
	{
		const float Spreads[5] = { 150.f, 260.f, 380.f, 520.f, 700.f };
		float BestSpread = 1e9f; int32 Misses = 0, Tried = 0;
		for (int32 sp = 0; sp < 5; ++sp)
			for (int32 Ring = 0; Ring < MaxRing; ++Ring)
				for (int32 k = 0; k < (Ring == 0 ? 1 : 12); ++k)
				{
					const float A = k * (2.f * PI / 12.f) + Ring * 0.41f, Rad = Ring * 1800.f;
					const FVector2D C = Target + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rad;
					float Lo = 1e9f, Hi = -1e9f; bool bOk = true;
					for (int32 j = 0; j < 9 && bOk; ++j)
					{
						float Z;
						if (!GroundOrPlanet(W, Pl, C.X + ((j % 3) - 1) * HalfX, C.Y + ((j / 3) - 1) * HalfY, Z) || Z < Pl->SeaZ(C.X, C.Y) + 150.f) { bOk = false; ++Misses; break; }
						Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
					}
					if (bOk) { ++Tried; BestSpread = FMath::Min(BestSpread, Hi - Lo); }
					if (!bOk || Hi - Lo > Spreads[sp]) continue;
					OutOrigin = FVector(C.X, C.Y, Hi + 10.f); OutMin = Lo; Info = FVector2D(Hi - Lo, Ring);
					return true;
				}
		UE_LOG(LogXeniaSite, Warning, TEXT("XeniaSite FindFlat failed near %s: spots_with_full_ground=%d misses=%d best_spread=%.0f"), *Target.ToString(), Tried, Misses, BestSpread);
		return false;
	}

	// open water for the wreck: deep enough along the whole ship and pier. Local +X is the ship's length; yaw -90 turns the pier toward the beach.
	bool FindWreck(UWorld* W, const AXeniaPlanet* Pl, const FVector2D& Target, float Yaw, FVector& OutOrigin, float& OutFoot, FVector2D& Info, int32 MaxRing = 30)
	{
		const float Lims[2][2] = { { 190.f, 900.f }, { 110.f, 1500.f } };
		const FVector2D Local[] = { {-5200, 0}, {-3800, 0}, {-2400, 0}, {-1200, 0}, {0, 0}, {1200, 0}, {2200, 0}, {-800, 560}, {-800, -560}, {1400, 480}, {1400, -480} };
		for (int32 lim = 0; lim < 2; ++lim)
			for (int32 Ring = 0; Ring < MaxRing; ++Ring)
				for (int32 k = 0; k < (Ring == 0 ? 1 : 12); ++k)
				{
					const float A = k * (2.f * PI / 12.f) + Ring * 0.37f, Rad = Ring * 700.f;
					const FVector2D C = Target + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rad;
					const float Sea = Pl->SeaZ(C.X, C.Y);
					float Deep = 0.f; bool bOk = true;
					for (int32 j = 0; j < UE_ARRAY_COUNT(Local) && bOk; ++j)
					{
						const FVector2D P = C + FVector2D(Local[j]).GetRotated(Yaw);
						const float D = Sea - Seabed(W, P.X, P.Y, Sea);
						if (j >= 3 && Pl->WaterDepthAt(FVector(P.X, P.Y, Sea - D)) < 60.f) { bOk = false; break; }
						if (D < Lims[lim][0] || D > Lims[lim][1]) bOk = false;
						Deep = FMath::Max(Deep, D);
					}
					if (!bOk) continue;
					OutOrigin = FVector(C.X, C.Y, Sea); OutFoot = Deep + 50.f; Info = FVector2D(Deep, Ring);
					return true;
				}
		return false;
	}
}


int32 AXeniaSite::GuardCount() const
{
	int32 N = 0;
	UWorld* W = GetWorld();
	if (!W) return 0;
	for (TActorIterator<AXeniaRattler> It(const_cast<UWorld*>(W)); It; ++It)
		if (It->SiteKind == Kind && It->Health > 0.f) ++N;
	return N;
}

void AXeniaSite::RefreshLiveGuards()
{
	if (!HasAuthority()) return;
	LiveGuards = (uint8)FMath::Clamp(GuardCount(), 0, 255);
}

void AXeniaSite::AlertGuards(AActor* Toward)
{
	if (!HasAuthority() || !Toward) return;
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
	{
		if (It->SiteKind != Kind || It->Health <= 0.f) continue;
		if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(It->GetController())) AI->Alert(Toward);
	}
}

void AXeniaSite::SpawnGuards()
{
	if (!HasAuthority()) return;
	// local posts: hold the approaches and the loot rooms. Z is above the floor so they land on the plinth, deck or pier.
	struct FPost { FVector L; int32 Kind; bool bOnGround = false; };
	TArray<FPost> Posts;
	if (Kind == 0)   // the Marigold: pier, open deck, just outside the cabin
	{
		Posts = { {FVector(-3000.f, 80.f, 180.f), 0}, {FVector(-200.f, 220.f, 200.f), 1}, {FVector(-800.f, 80.f, 200.f), 0} };
	}
	else if (Kind == 1)   // Gilder's Rest: south gate, plaza, clinic, garage, office
	{
		Posts = {
			{FVector(500.f, -2700.f, 90.f), 0}, {FVector(200.f, 200.f, 90.f), 1},
			{FVector(0.f, 1550.f, 90.f), 0}, {FVector(-1700.f, 80.f, 90.f), 1}, {FVector(-600.f, -1550.f, 90.f), 0}
		};
	}
	else   // Echo Spire: two at the foot, one on the mid landing
	{
		Posts = { {FVector(0.f, -1400.f, 90.f), 0}, {FVector(1100.f, 200.f, 90.f), 1}, {FVector(SpireHalf, -SpireHalf, 5 * RampRise + 90.f), 0} };
	}
	// DESIGN item 1: a place far from town is held by more and tougher guards (up to three more, on a ring around it)
	const float FarK = FarOut(GetWorld(), GetActorLocation());
	const float GuardScale = 1.f + 0.6f * FarK;
	if (Kind != 1)
		for (int32 e = 0, NE = FMath::RoundToInt(FarK * 3.f); e < NE; ++e)
		{
			const float A = (e + 0.5f) * 2.f * PI / FMath::Max(1, NE);
			Posts.Add({ FVector(FMath::Cos(A) * 1800.f, FMath::Sin(A) * 1800.f, 0.f), e % 2, true });
		}
	int32 N = 0;
	for (const FPost& P : Posts)
	{
		FVector W = GetActorTransform().TransformPosition(P.L);
		if (P.bOnGround) if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld())) W.Z = Pl->GroundZ(W.X, W.Y) + 90.f;   // the ring posts stand on the land itself
		if (Xenia::InSafeZone(W)) continue;
		const FTransform T(FRotator(0, FMath::FRand() * 360.f, 0), W);
		AXeniaRattler* R = GetWorld()->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!R) continue;
		R->Setup((ERattlerKind)P.Kind, GuardScale, nullptr, -1, Kind, this);
		R->FinishSpawning(T);
		++N;
	}
	RefreshLiveGuards();
	UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite %s guards=%d"), KindName(Kind), N);
}

int32 AXeniaSite::SpawnAll(UWorld* W)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!W || !Pl || !W->GetAuthGameMode()) return 0;
	int32 N = 0;
	auto Place = [&](int32 Kind, const FVector& At, float Yaw, float Foot, const FVector2D& Info)
	{
		const FTransform T(FRotator(0, Yaw, 0), At);
		if (AXeniaSite* S = W->SpawnActorDeferred<AXeniaSite>(AXeniaSite::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			S->Kind = (uint8)Kind; S->FootDepth = Foot; S->LastPlaceInfo = Info;
			UGameplayStatics::FinishSpawningActor(S, T);
			++N;
			UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite placed %s at=%s yaw=%.0f foot=%.0f info=%s"), KindName(Kind), *At.ToCompactString(), Yaw, Foot, *Info.ToString());
		}
	};
	// Step 2: every place comes from the world rules (seeded), none from fixed coordinates
	FVector At; float Lo = 0.f, Foot = 0.f; FVector2D Info;
	FRandomStream R(XeniaWorld::GetSeed() ^ 0x517E5);
	const float Lim = XeniaWorld::WorldHalf * 0.85f;
	auto Rand = [&]() { const float A = R.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(R.FRandRange(0.01f, 1.f)) * Lim; return FVector2D(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad); };
	auto Sea = [&](const FVector2D& P) { return Pl->LandZ(P.X, P.Y) < Pl->SeaZ(P.X, P.Y) - 150.f; };
	// spread of the ground over a footprint (9 points); 1e9 if any of it is wet or low
	auto Spread = [&](const FVector2D& C, float HX, float HY)
	{
		float Lo2 = 1e9f, Hi2 = -1e9f;
		for (int32 j = 0; j < 9; ++j)
		{
			const float Z = Pl->LandZ(C.X + ((j % 3) - 1) * HX, C.Y + ((j / 3) - 1) * HY);
			if (Z < Pl->SeaZ(C.X, C.Y) + 150.f) return 1e9f;
			Lo2 = FMath::Min(Lo2, Z); Hi2 = FMath::Max(Hi2, Z);
		}
		return Hi2 - Lo2;
	};
	auto NearSea = [&](const FVector2D& C, float Rr, FVector2D* Dir)
	{
		for (int32 d = 0; d < 16; ++d)
		{
			const FVector2D U(FMath::Cos(d * PI / 8.f), FMath::Sin(d * PI / 8.f));
			if (Sea(C + U * Rr)) { if (Dir) *Dir = U; return true; }
		}
		return false;
	};
	TArray<FVector2D> Taken;
	auto Clear = [&](const FVector2D& C, float Gap) { for (const FVector2D& T : Taken) if (FVector2D::Distance(T, C) < Gap) return false; return true; };

	// Gilder's Rest: a frontier town grows on flat, dry, open country within a short walk of the sea
	{
		FVector2D Best = FVector2D::ZeroVector; float BestS = 1e9f;
		for (int32 k = 0; k < 900; ++k)
		{
			const FVector2D C = Rand();
			const EXeniaBiome B = XeniaWorld::BiomeAt(C.X, C.Y);
			if (B == EXeniaBiome::Ocean || B == EXeniaBiome::CrystalForest || B == EXeniaBiome::Volcanic || B == EXeniaBiome::FrozenPeaks || B == EXeniaBiome::MushroomGrove || B == EXeniaBiome::GlowJungle) continue;
			if (k < 600 && XeniaWorld::Wildness(C.X, C.Y) > 0.35f) continue;   // epic biomes: the town grows in the calm middle (the wild ring is farther out)
			if (!NearSea(C, 6500.f, nullptr) && !NearSea(C, 9000.f, nullptr)) continue;
			const float S = Spread(C, 3200.f, 2800.f);
			if (S < BestS) { BestS = S; Best = C; }
			if (BestS < 120.f) break;
		}
		if (BestS < 600.f && FindFlat(W, Pl, Best, 3200.f, 2800.f, 6, At, Lo, Info)) { Place(1, At, R.FRandRange(0.f, 360.f), At.Z - Lo + 50.f, Info); Taken.Add(FVector2D(At)); }
		else UE_LOG(LogXeniaSite, Warning, TEXT("XeniaSite no spot for Gilder's Rest (best spread %.0f)"), BestS);
	}
	// Echo Spire: a landmark tower raised on the highest ground with a flat enough footing, to be seen from far off
	{
		TArray<FVector> Highs;
		for (int32 k = 0; k < 600; ++k) { const FVector2D C = Rand(); Highs.Add(FVector(C, Pl->LandZ(C.X, C.Y))); }
		Highs.Sort([](const FVector& A, const FVector& B) { return A.Z > B.Z; });
		bool bDone = false; int32 Fits = 0;
		for (const FVector& H : Highs)
		{
			if (!Clear(FVector2D(H), 20000.f) || Spread(FVector2D(H), 1300.f, 1300.f) > 380.f) continue;
			if (++Fits > 12) break;   // the exact fit is the costly part: a dozen of the highest candidates is plenty
			if (FindFlat(W, Pl, FVector2D(H), 1300.f, 1300.f, 3, At, Lo, Info)) { Place(2, At, 0.f, At.Z - Lo + 50.f, Info); Taken.Add(FVector2D(At)); bDone = true; break; }
		}
		if (!bDone) UE_LOG(LogXeniaSite, Warning, TEXT("XeniaSite no spot for Echo Spire"));
	}
	// the Marigold: a ship wrecked in sheltered water just off a real beach, its pier reaching toward the shore
	{
		bool bDone = false; int32 Wrecks = 0;
		for (int32 k = 0; k < 2500 && !bDone; ++k)
		{
			const FVector2D C = Rand();
			if (!Sea(C) || !Clear(C, 15000.f)) continue;
			FVector2D ToBeach = FVector2D::ZeroVector;
			bool bBeach = false;
			for (float Rr = 4000.f; Rr <= 7000.f && !bBeach; Rr += 1500.f)
				for (int32 d = 0; d < 16 && !bBeach; ++d)
				{
					const FVector2D U(FMath::Cos(d * PI / 8.f), FMath::Sin(d * PI / 8.f));
					const FVector2D Q = C + U * Rr;
					if (Pl->LandZ(Q.X, Q.Y) > Pl->SeaZ(Q.X, Q.Y) + 60.f) { ToBeach = U; bBeach = true; }
				}
			if (!bBeach) continue;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToBeach.Y, ToBeach.X)) + 180.f;   // local -X (the pier) points at the beach
			if (++Wrecks > 40) break;
			if (FindWreck(W, Pl, C, Yaw, At, Foot, Info, 4)) { Place(0, At, Yaw, Foot, Info); Taken.Add(FVector2D(At)); bDone = true; }
		}
		if (!bDone) UE_LOG(LogXeniaSite, Warning, TEXT("XeniaSite no spot for the Marigold"));
	}
	UE_LOG(LogXeniaSite, Log, TEXT("XeniaSites placed=%d"), N);
	return N;
}

void AXeniaSite::BuildStreets()
{
	// Street, block and building density follows common OpenStreetMap village patterns
	// (short blocks, a clear street grid, buildings facing the street). This is not a copy of a real town.
	// Map data credit: OpenStreetMap contributors (https://www.openstreetmap.org/copyright).
	if (Kind == 1)
	{
		const float Block = 900.f, Street = 380.f, Step = Block + Street;
		const float Ox = 2400.f, Oy = -200.f;   // out from the original plaza so loot rooms stay put
		for (int32 j = 0; j < 3; ++j)
			for (int32 i = 0; i < 3; ++i)
			{
				const float CX = Ox + (i - 1) * Step, CY = Oy + (j - 1) * Step;
				const float SX = 500.f + ((i + j) % 2) * 80.f, SY = 400.f, H = 300.f + (i % 2) * 50.f;
				// keep the water tower and its ramp clear (the ramp runs x 2360..2640, y -1000..1550; the tower to y 2450)
				if (CX + SX * 0.5f > 2200.f && CX - SX * 0.5f < 2800.f && CY + SY * 0.5f > -1100.f && CY - SY * 0.5f < 2500.f) continue;
				Hut(CX, CY, SX, SY, H, i % 4, 140.f, Wall, Tin);
			}
	}
	else if (Kind == 0)
	{
		Hut(-3000.f, 980.f, 380.f, 300.f, 240.f, 0, 120.f, Wall, Tin);
		Hut(-3000.f, -980.f, 360.f, 280.f, 220.f, 0, 120.f, Wall, Tin);
	}
	else
	{
		Hut(620.f, 820.f, 360.f, 300.f, 280.f, 3, 120.f, Wall, Tin);
		Hut(-520.f, 860.f, 340.f, 280.f, 260.f, 2, 120.f, Wall, Tin);
	}
	// v0.24: a first cluster of real free-form pieces at Gilder's Rest (floors and walls you can break).
	// The older instanced-box huts stay as the street density until the whole town is rebuilt.
	if (Kind == 1 && HasAuthority())
	{
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
		const FTransform WT = GetActorTransform();
		int32 N = 0;
		auto Put = [&](uint8 Type, float LX, float LY, float Yaw)
		{
			FVector W = WT.TransformPosition(FVector(LX, LY, 0.f));
			const float Z = Pl ? Pl->GroundZ(W.X, W.Y) : W.Z;
			W.Z = Z + (Type == XeniaBase::P_Floor ? 10.f : 4.f);
			if (AXeniaPiece::SpawnPlace(GetWorld(), Type, W, WT.Rotator().Yaw + Yaw)) ++N;
		};
		// a small courtyard east of the plaza: two floors and four walls, like a stall
		Put(XeniaBase::P_Floor, 1400.f, -200.f, 0.f);
		Put(XeniaBase::P_Floor, 1800.f, -200.f, 0.f);
		Put(XeniaBase::P_Wall, 1400.f, 0.f, 0.f);
		Put(XeniaBase::P_Wall, 1800.f, 0.f, 0.f);
		Put(XeniaBase::P_Wall, 1600.f, -400.f, 90.f);
		Put(XeniaBase::P_Door, 1600.f, 200.f, 90.f);
		UE_LOG(LogXeniaSite, Log, TEXT("XeniaSite place_pieces=%d at Gilder's Rest"), N);
	}
}

