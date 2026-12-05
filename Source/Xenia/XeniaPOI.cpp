#include "XeniaPOI.h"
#include "XeniaCharacter.h"
#include "XeniaSites.h"
#include "XeniaExtract.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaLoot.h"
#include "XeniaTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "XeniaObjects.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPOI, Log, All);

// ------------------------------------------------------------------ kit helpers
void XeniaKit::Box(UInstancedStaticMeshComponent* M, const FVector& C, const FVector& Size, const FRotator& R)
{
	if (!M) return;
	M->AddInstance(FTransform(R, C, Size / 100.f));   // the engine cube is 100 cm
}

void XeniaKit::Ramp(UInstancedStaticMeshComponent* M, const FVector& A, const FVector& B, float Width)
{
	const FVector D = B - A;
	const float Run = FVector2D(D.X, D.Y).Size();
	const float Len = D.Size();
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, Run));
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	const FRotator R(Pitch, Yaw, 0.f);
	// sink the slab by half its thickness so the walking surface runs from A to B
	const FVector Up = R.RotateVector(FVector::UpVector);
	Box(M, (A + B) * 0.5f - Up * 15.f, FVector(Len + 20.f, Width, 30.f), R);
}

UInstancedStaticMeshComponent* XeniaKit::MakeIsm(AActor* Owner, const TCHAR* Name, const FLinearColor& Col, bool bGlow, bool bCollide)
{
	UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(Owner, Name);
	M->SetupAttachment(Owner->GetRootComponent());
	M->SetCanEverAffectNavigation(bCollide);
	if (bCollide)
	{
		M->SetCollisionObjectType(ECC_WorldStatic);
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetCollisionResponseToAllChannels(ECR_Block);
	}
	else
	{
		// v0.21: no decorative-only geometry. Trim and glow can be shot and mined, but people walk through it.
		M->SetCollisionObjectType(ECC_WorldDynamic);
		M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		M->SetCollisionResponseToAllChannels(ECR_Ignore);
		M->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	M->SetCastShadow(!bGlow);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Owner))
	{
		if (Hub->Cube) M->SetStaticMesh(Hub->Cube);
		if (bGlow) M->SetMaterial(0, AXeniaFX::Glow(Owner, Col, 8.f));
		else if (Hub->ColorMat)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Hub->ColorMat, Owner);
			D->SetVectorParameterValue(TEXT("Color"), Col);
			D->SetVectorParameterValue(TEXT("Color2"), Col * 0.75f);
			M->SetMaterial(0, D);
		}
	}
	M->RegisterComponent();
	{
		// v0.21: every kit piece is a real world object. The set name is the same on every machine.
		const FVector L = Owner->GetActorLocation();
		XeniaObj::Register(M, XeniaObj::KindForIsmName(Name), FString::Printf(TEXT("%s@%d,%d,%d"), Name, FMath::RoundToInt(L.X / 100.f), FMath::RoundToInt(L.Y / 100.f), FMath::RoundToInt(L.Z / 100.f)));
	}
	return M;
}

// ------------------------------------------------------------------ the Ashfall Vault
AXeniaVault::AXeniaVault()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.f;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AXeniaVault* AXeniaVault::Get(const UWorld* W)
{
	if (!W) return nullptr;
	if (TActorIterator<AXeniaVault> It(W); It) return *It;
	return nullptr;
}

FVector AXeniaVault::CoreCenter() const { return GetActorTransform().TransformPosition(FVector(1100.f, 0.f, 0.f)); }
FVector AXeniaVault::DuctMouth() const { return GetActorTransform().TransformPosition(FVector(HalfX + 150.f, 0.f, 40.f)); }
TArray<FVector> AXeniaVault::Exits() const
{
	const FTransform T = GetActorTransform();
	return { T.TransformPosition(FVector(-HalfX - 150.f, 0, 60)), T.TransformPosition(FVector(HalfX + 150.f, 1050.f, 60)), DuctMouth(), T.TransformPosition(FVector(0, -HalfY - 200.f, FloorH + 150.f)) };
}
int32 AXeniaVault::NumBoxes() const { return (Stone ? Stone->GetInstanceCount() : 0) + (Metal ? Metal->GetInstanceCount() : 0) + (Trim ? Trim->GetInstanceCount() : 0); }

void AXeniaVault::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (HasAuthority())
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Portal = GetWorld()->SpawnActor<AXeniaPortal>(AXeniaPortal::StaticClass(), CoreCenter() + GetActorForwardVector() * 300.f + FVector(0, 0, 10.f), GetActorRotation(), SP);
		SpawnLoot();
	}
	UE_LOG(LogXeniaPOI, Log, TEXT("XeniaPOI vault at=%s boxes=%d portal=%d"), *GetActorLocation().ToCompactString(), NumBoxes(), Portal.IsValid() ? 1 : 0);
}

void AXeniaVault::Build()
{
	const FLinearColor StoneCol(0.13f, 0.125f, 0.12f), MetalCol(0.075f, 0.08f, 0.09f);
	Stone = XeniaKit::MakeIsm(this, TEXT("VaultStone"), StoneCol, false, true);
	Metal = XeniaKit::MakeIsm(this, TEXT("VaultMetal"), MetalCol, false, true);
	Trim = XeniaKit::MakeIsm(this, TEXT("VaultTrim"), FLinearColor(1.f, 0.32f, 0.12f), true, false);
	const float HX = HalfX, HY = HalfY, H = FloorH, T = Wall;
	auto S = [&](float X0, float X1, float Y0, float Y1, float Z0, float Z1, UInstancedStaticMeshComponent* M)
	{
		XeniaKit::Box(M, FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f), FVector(X1 - X0, Y1 - Y0, Z1 - Z0));
	};
	// foundation (deep, so slopes never show under it) and the roof
	S(-HX - 60, HX + 60, -HY - 60, HY + 60, -1200.f, 0.f, Stone);
	S(-HX, HX, -HY, HY, 2 * H, 2 * H + 40.f, Stone);
	// ---- outer walls, ground floor: front door (-X), back door (+X, Y 900..1200) and the low crawl duct (+X, Y -150..150)
	S(-HX, -HX + T, -HY, -200, 0, H, Stone); S(-HX, -HX + T, 200, HY, 0, H, Stone); S(-HX, -HX + T, -200, 200, 300, H, Stone);
	S(HX - T, HX, -HY, -150, 0, H, Stone); S(HX - T, HX, 150, 900, 0, H, Stone); S(HX - T, HX, 1200, HY, 0, H, Stone);
	S(HX - T, HX, -150, 150, 110, H, Stone); S(HX - T, HX, 900, 1200, 300, H, Stone);
	S(-HX, HX, -HY, -HY + T, 0, H, Stone); S(-HX, HX, HY - T, HY, 0, H, Stone);
	// ---- outer walls, upper floor: windows you can jump out of
	for (int32 side = 0; side < 2; ++side)
	{
		const float Y0 = side ? HY - T : -HY, Y1 = side ? HY : -HY + T;
		float X = -HX;
		for (int32 w = 0; w < 4; ++w)
		{
			const float W0 = -HX + 500.f + w * 1000.f;
			S(X, W0, Y0, Y1, H, 2 * H, Stone);
			S(W0, W0 + 300.f, Y0, Y1, H, H + 110.f, Stone); S(W0, W0 + 300.f, Y0, Y1, H + 330.f, 2 * H, Stone);
			X = W0 + 300.f;
		}
		S(X, HX, Y0, Y1, H, 2 * H, Stone);
	}
	S(-HX, -HX + T, -HY, HY, H, 2 * H, Stone); S(HX - T, HX, -HY, HY, H, 2 * H, Stone);
	// ---- the upper floor slab, with the stair hole (X -1600..-300, Y 900..HY) and the hatch over the core (X 1000..1300, Y -150..150)
	const float Z0 = H - 30.f, Z1 = H;
	S(-HX, 1000, -HY, 900, Z0, Z1, Stone); S(1300, HX, -HY, 900, Z0, Z1, Stone);
	S(1000, 1300, -HY, -150, Z0, Z1, Stone); S(1000, 1300, 150, 900, Z0, Z1, Stone);
	S(-HX, -1600, 900, HY, Z0, Z1, Stone); S(-300, HX, 900, HY, Z0, Z1, Stone);
	// the stair
	XeniaKit::Ramp(Stone, FVector(-1600, 1180, 0), FVector(-300, 1180, H), 440.f);
	S(-1600, -300, 940, 960, 0, H, Metal);   // stair rail wall
	// ---- the vault core (X 600..1600, Y -500..500): heavy walls, one door from the hall
	S(600, 600 + 60, -500, -120, 0, Z0, Metal); S(600, 660, 120, 500, 0, Z0, Metal); S(600, 660, -120, 120, 300, Z0, Metal);
	S(600, 1600, -500, -440, 0, Z0, Metal); S(600, 1600, 440, 500, 0, Z0, Metal);
	S(1540, 1600, -500, -150, 0, Z0, Metal); S(1540, 1600, 150, 500, 0, Z0, Metal); S(1540, 1600, -150, 150, 110, Z0, Metal);
	// the secret duct: a 1.1 m crawlway from the back wall to the core, solid rock round it
	S(1600, HX - T, -500, -150, 0, Z0, Stone); S(1600, HX - T, 150, 500, 0, Z0, Stone); S(1600, HX - T, -150, 150, 110, Z0, Stone);
	// glowing trims: the core door and the duct mouth (danger and loot glow; nothing else does)
	S(596, 664, -130, -120, 0, 300, Trim); S(596, 664, 120, 130, 0, 300, Trim); S(596, 664, -130, 130, 300, 310, Trim);
	S(HX, HX + 6, -150, 150, 108, 114, Trim);
	// ---- the hall: cover blocks and side rooms
	S(-1200, -1100, -900, -300, 0, 160, Metal); S(-700, -600, 300, 800, 0, 160, Metal); S(-200, 0, -1100, -1000, 0, 220, Stone);
	S(-HX + T, -900, -700, -660, 0, Z0, Stone); S(-1000, -960, -HY + T, -1000, 0, Z0, Stone);   // a side room by the front door
	S(100, 140, 500, HY - T, 0, 300, Stone);                                                    // half wall to the back door
	// ---- the upper floor: partitions, a gallery over the hall and a crate stack that hides the hatch
	S(-HX + T, -200, -300, -260, H, H + 300.f, Stone); S(200, HX - T, 300, 340, H, H + 300.f, Stone);
	S(800, 960, 160, 320, H, H + 120.f, Metal); S(1340, 1500, -320, -160, H, H + 120.f, Metal); S(1320, 1420, 160, 300, H + 120.f, H + 200.f, Metal);
	// ---- outside: broken steps to the front door and rubble along the duct side
	S(-HX - 400, -HX, -300, 300, -40.f, 0.f, Stone);
	XeniaKit::Box(Stone, FVector(HX + 350, -700, 60), FVector(220, 160, 120), FRotator(0, 25, 8));
	XeniaKit::Box(Stone, FVector(HX + 260, 520, 40), FVector(160, 140, 80), FRotator(0, -15, 0));
	// lights: dim, warm, no shadows. The core burns red.
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto L = [&](const FVector& At, const FLinearColor& C, float I, float R)
		{
			UPointLightComponent* P = NewObject<UPointLightComponent>(this);
			P->SetupAttachment(RootComponent); P->SetRelativeLocation(At);
			P->SetIntensity(I); P->SetAttenuationRadius(R); P->SetLightColor(C); P->SetCastShadows(false);
			P->RegisterComponent(); Lights.Add(P);
		};
		L(FVector(1100, 0, 360), FLinearColor(1.f, 0.25f, 0.12f), 9000.f, 900.f);
		L(FVector(-900, 0, 380), FLinearColor(1.f, 0.75f, 0.5f), 2500.f, 1400.f);
		L(FVector(0, 0, H + 360), FLinearColor(0.7f, 0.8f, 1.f), 1500.f, 1400.f);
	}
}

void AXeniaVault::SpawnLoot()
{
	if (!HasAuthority()) return;
	FRandomStream R(7100 + LootSpawns * 13);
	const FTransform AT = GetActorTransform();
	auto Drop = [&](const FVector& Local, const FXeniaItem& It, const FXeniaGun* G)
	{
		const FTransform TT(AT.TransformPosition(Local));
		AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), TT);
		if (!D) return;
		if (G) D->Gun = *G;
		else { D->Full = It; D->ItemKind = It.Kind; D->ItemCount = It.Count; }
		D->FinishSpawning(TT);
		D->SetLifeSpan(0.f);   // v0.18: the vault's loot used to time out after 150 s like a dropped item; it now stays until taken (and restocks)
		Loot.Add(D);
	};
	// the core: the best loot on the map
	int32 MinR = 3, Luck = 1; AXeniaLootDrop::FarRoll(AXeniaSite::FarOut(GetWorld(), GetActorLocation()), MinR, Luck);   // DESIGN item 1: rarer farther from town
	const FXeniaGun G = Xenia::RollGun(R, MinR, Luck);
	Drop(FVector(1100, -250, 40), FXeniaItem(), &G);
	Drop(FVector(1250, 250, 40), Xenia::MakePart(R.RandRange(0, Xenia::NumPartCodes - 1)), nullptr);
	Drop(FVector(950, 250, 40), Xenia::MakePart(R.RandRange(0, Xenia::NumPartCodes - 1)), nullptr);
	Drop(FVector(1400, -250, 40), Xenia::MakeItem(Xenia::IT_Turret, 1), nullptr);
	// the upper floor and the hall
	Drop(FVector(1450, 230, FloorH + 40), Xenia::MakePart(R.RandRange(0, Xenia::NumPartCodes - 1)), nullptr);
	Drop(FVector(-1500, -1200, 40), Xenia::MakeItem(Xenia::IT_Smoke, 2), nullptr);
	Drop(FVector(-500, -1200, FloorH + 40), Xenia::MakeItem(Xenia::IT_Mine, 1), nullptr);
	++LootSpawns;
	UE_LOG(LogXeniaPOI, Log, TEXT("XeniaPOI vault loot spawn=%d drops=%d"), LootSpawns, Loot.Num());
}

void AXeniaVault::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!HasAuthority()) return;
	Loot.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	// once the vault is picked clean it restocks after 8 minutes
	if (Loot.Num() == 0) { LootT += Dt; if (LootT >= 480.f) { LootT = 0.f; SpawnLoot(); } }
	else LootT = 0.f;
}

// ------------------------------------------------------------------ the ruin kit
AXeniaRuinKit::AXeniaRuinKit()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AXeniaRuinKit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AXeniaRuinKit, Kind, COND_InitialOnly);
}

const TCHAR* AXeniaRuinKit::KindName(int32 K)
{
	static const TCHAR* N[NumKinds] = { TEXT("Broken Gatehouse"), TEXT("Collapsed Hall"), TEXT("Watch Post"), TEXT("Sunken Court") };
	return N[FMath::Clamp(K, 0, NumKinds - 1)];
}

void AXeniaRuinKit::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (HasAuthority())
	{
		FRandomStream R(500 + Kind * 31);
		const int32 Roll = R.RandRange(0, 3);
		const FXeniaItem It = Roll == 0 ? Xenia::MakePart(R.RandRange(0, Xenia::NumPartCodes - 1)) : (Roll == 1 ? Xenia::MakeItem(Xenia::IT_Smoke, 1) : (Roll == 2 ? Xenia::MakeItem(Xenia::IT_Mine, 1) : Xenia::MakeItem(Xenia::IT_Grenade, 1)));
		const FVector Off = Kind == 2 ? FVector(0, 0, 340) : FVector(0, 0, 40);
		const FTransform TT(GetActorTransform().TransformPosition(Off));
		if (AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), TT))
		{
			D->Full = It; D->ItemKind = It.Kind; D->ItemCount = It.Count;
			D->FinishSpawning(TT);
			D->SetLifeSpan(0.f);   // v0.18: a ruin's loot used to vanish after 150 s; it now waits for whoever finds it
		}
	}
	UE_LOG(LogXeniaPOI, Log, TEXT("XeniaPOI ruin kind=%s at=%s"), KindName(Kind), *GetActorLocation().ToCompactString());
}

void AXeniaRuinKit::Build()
{
	Stone = XeniaKit::MakeIsm(this, TEXT("RuinStone"), FLinearColor(0.15f, 0.14f, 0.13f), false, true);
	Trim = XeniaKit::MakeIsm(this, TEXT("RuinTrim"), FLinearColor(0.2f, 0.7f, 1.f), true, false);
	auto B = [&](float X, float Y, float Z, float SX, float SY, float SZ, float Yaw = 0.f, float Pitch = 0.f) { XeniaKit::Box(Stone, FVector(X, Y, Z), FVector(SX, SY, SZ), FRotator(Pitch, Yaw, 0)); };
	B(0, 0, -300, 1300, 1300, 600);   // footing
	switch (Kind)
	{
	case 0:   // gatehouse: two wall chunks round a doorway, a fallen lintel, rubble
		B(0, -420, 220, 140, 560, 440); B(0, 420, 180, 140, 560, 360); B(160, 40, 60, 600, 90, 90, 12.f, 8.f);
		B(-300, -300, 40, 160, 160, 80, 30.f); B(320, 380, 30, 120, 120, 60, -20.f);
		break;
	case 1:   // collapsed hall: an L of walls and half a roof sliding off it
		B(-450, 0, 150, 60, 900, 300); B(0, 450, 150, 900, 60, 300); B(-80, 120, 250, 760, 600, 30, 0.f, -14.f);
		B(350, -350, 100, 90, 90, 200); B(150, -400, 30, 200, 120, 60, 40.f);
		break;
	case 2:   // watch post: a platform at 3 m on four legs, reached by a ramp
		for (int32 k = 0; k < 4; ++k) B(k & 1 ? 220 : -220, k & 2 ? 220 : -220, 150, 50, 50, 300);
		B(0, 0, 300, 520, 520, 30);
		XeniaKit::Ramp(Stone, FVector(-260, -900, 0), FVector(-260, -260, 300), 180.f);
		B(0, 250, 360, 520, 20, 100); B(250, 0, 360, 20, 520, 100);
		break;
	default:  // sunken court: a broken ring of low walls round a plinth
		for (int32 k = 0; k < 8; ++k) if (k != 2 && k != 5) { const float A = k * PI / 4.f; B(520 * FMath::Cos(A), 520 * FMath::Sin(A), 70, 360, 60, 140, FMath::RadiansToDegrees(A) + 90.f); }
		B(0, 0, 20, 220, 220, 40);
		break;
	}
	// one faint blue trim marks where the loot sits (loot glows; the stone does not)
	XeniaKit::Box(Trim, Kind == 2 ? FVector(0, 0, 316) : FVector(0, 0, Kind == 3 ? 42 : 2), FVector(120, 120, 2));
}
