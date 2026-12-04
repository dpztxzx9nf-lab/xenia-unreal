#include "XeniaBase.h"
#include "XeniaMatter.h"
#include "XeniaLoot.h"
#include "XeniaBag.h"
#include "XeniaRattlerAI.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaGameMode.h"
#include "XeniaRattler.h"
#include "XeniaCamp.h"
#include "XeniaOreNode.h"
#include "XeniaSave.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaCave.h"
#include "XeniaPlanet.h"
#include "XeniaCaveData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaBase, Log, All);

// ------------------------------------------------------------------ rules
namespace XeniaBase
{
	static const FDef Defs[NumPieces] = {
		{ TEXT("Base Core"), TEXT("Claims the plot. Upgrade it to unlock more."), {20, 0, 0, 0}, 0, false, {0, 1, 1, 1, 1, 1} },
		{ TEXT("Floor"), TEXT("Flat deck, 4 x 4 m."), {4, 0, 0, 0}, 1, false, {0, 60, 90, 130, 160, 200} },
		{ TEXT("Wall"), TEXT("Keeps Rattlers out."), {6, 0, 0, 0}, 1, false, {0, 60, 90, 130, 160, 200} },
		{ TEXT("Door"), TEXT("Opens for players."), {12, 0, 0, 0}, 1, false, {0, 4, 6, 8, 10, 12} },
		{ TEXT("Turret"), TEXT("Shoots Rattlers near the base."), {30, 6, 0, 0}, 1, false, {0, 2, 4, 6, 8, 10} },
		{ TEXT("Workbench"), TEXT("Craft heals, gadgets and supplies from recipes. Stand close and press E to use."), {25, 0, 0, 0}, 1, false, {0, 1, 1, 2, 2, 2} },
		{ TEXT("Drill"), TEXT("Pulls Ferrite (later Cobaltine) out of the ground, even while you're away."), {30, 0, 0, 0}, 1, false, {0, 1, 2, 3, 3, 4} },
		{ TEXT("Refinery"), TEXT("Turn ore into higher-tier materials, or let it run on its own."), {60, 20, 0, 0}, 2, false, {0, 0, 1, 1, 2, 2} },
		{ TEXT("Tandem Rig"), TEXT("Pair build: a twin drill that reaches Emberite and Voidstone."), {0, 80, 30, 0}, 3, true, {0, 0, 0, 1, 1, 2} },
		{ TEXT("Storage Crate"), TEXT("Your vault. Press E to open it. Only you can use it unless the base is being raided."), {20, 0, 0, 0}, 1, false, {0, 1, 1, 2, 2, 3} },
		{ TEXT("Weapon Bench"), TEXT("Gunsmithing: attachments, rarity upgrades and loadout blueprints. Press E to use."), {30, 8, 0, 0}, 1, false, {0, 1, 1, 1, 2, 2} },
		{ TEXT("Med Station"), TEXT("Patch up at your base. Press E to use."), {18, 4, 0, 0}, 1, false, {0, 1, 1, 2, 2, 2} },
	};
	const FDef& Def(int32 T) { return Defs[FMath::Clamp(T, 0, NumPieces - 1)]; }
	ELayer Layer(int32 T) { return T == P_Floor ? L_Floor : ((T == P_Wall || T == P_Door) ? L_Edge : L_Object); }
	int32 PlotHalf(int32 CoreTier) { return 4 + (FMath::Clamp(CoreTier, 1, MaxTier) - 1) / 2; }   // 9x9 cells (36 m) .. 13x13
	bool IsProducer(int32 T) { return T == P_Drill || T == P_Refinery || T == P_Tandem; }
	int32 MaxLevel(int32 T) { return IsProducer(T) ? 10 : 1; }
	void Rate(int32 T, int32 L, float Out[4])
	{
		Out[0] = Out[1] = Out[2] = Out[3] = 0.f;
		const float G = FMath::Pow(1.4f, float(L - 1));
		switch (T)
		{
		case P_Drill: Out[0] = 8.f * G; if (L >= 4) Out[1] = 1.2f * FMath::Pow(1.4f, float(L - 4)); break;
		case P_Refinery: Out[1] = 2.5f * G; if (L >= 3) Out[2] = 0.6f * FMath::Pow(1.4f, float(L - 3)); break;
		case P_Tandem: Out[2] = 1.5f * G; Out[3] = 0.4f * G; break;
		default: break;
		}
	}
	float RateValue(int32 T, int32 L) { float R[4]; Rate(T, L, R); float V = 0.f; for (int32 t = 0; t < 4; ++t) V += R[t] * Xenia::OreValue(t); return V; }
	void UpgradeCost(int32 T, int32 L, int32 Out[4])
	{
		float R[4]; Rate(T, L, R);
		const float Minutes = 3.f + 0.5f * (L - 1);   // always a few minutes of the building's own output
		for (int32 t = 0; t < 4; ++t) Out[t] = R[t] > 0.f ? FMath::CeilToInt(R[t] * Minutes) : 0;
	}
	void CoreCost(int32 To, int32 Out[4])
	{
		static const int32 C[MaxTier + 1][4] = { {0,0,0,0}, {20,0,0,0}, {150,30,0,0}, {300,150,40,0}, {0,300,150,30}, {0,500,300,100} };
		const int32 i = FMath::Clamp(To, 0, MaxTier);
		for (int32 t = 0; t < 4; ++t) Out[t] = C[i][t];
	}
	bool CorePair(int32 To) { return To >= 4; }
	int32 CostValue(const int32 C[4]) { int32 V = 0; for (int32 t = 0; t < 4; ++t) V += C[t] * Xenia::OreValue(t); return V; }
	FString CostText(const int32 C[4])
	{
		FString S;
		for (int32 t = 0; t < 4; ++t) if (C[t] > 0) S += FString::Printf(TEXT("%s%d %s"), S.IsEmpty() ? TEXT("") : TEXT("  "), C[t], Xenia::OreShort(t));
		return S.IsEmpty() ? FString(TEXT("free")) : S;
	}
	float MaxHP(int32 T, int32 CoreTier)
	{
		static const float Base[NumPieces] = { 2000.f, 250.f, 600.f, 450.f, 450.f, 400.f, 500.f, 600.f, 700.f, 500.f, 400.f, 350.f };
		return Base[FMath::Clamp(T, 0, NumPieces - 1)] * (1.f + 0.2f * FMath::Max(CoreTier - 1, 0));
	}
	float Cap(int32 T, int32 L, int32 Tier)
	{
		float R[4]; Rate(T, L, R);
		return R[Tier] > 0.f ? FMath::Max(30.f, R[Tier] * CapMinutes) : 0.f;
	}
	void GunCost(int32 Rarity, int32 Out[4])
	{
		static const int32 C[5][4] = { {0,0,0,0}, {40,10,0,0}, {60,40,10,0}, {0,80,40,8}, {0,120,90,40} };
		const int32 i = FMath::Clamp(Rarity, 1, 4);
		for (int32 t = 0; t < 4; ++t) Out[t] = C[i][t];
	}
	int32 GunTier(int32 Rarity) { return FMath::Clamp(Rarity, 1, 4); }
	void AmmoCost(int32 Out[4]) { Out[0] = 10; Out[1] = 4; Out[2] = 0; Out[3] = 0; }
	void RoundsCost(int32 Out[4]) { Out[0] = 8; Out[1] = 0; Out[2] = 0; Out[3] = 0; }
	void BeamRepairCost(float Wear, int32 Out[4]) { const float Miss = FMath::Clamp(100.f - Wear, 0.f, 100.f); Out[0] = 2 + FMath::CeilToInt(Miss / 10.f); Out[1] = Miss > 60.f ? 2 : 0; Out[2] = 0; Out[3] = 0; }
	void GearCost(int32 Kind, int32 N, int32 Out[4])
	{
		const float G = FMath::Pow(1.6f, float(N));
		Out[0] = N < 3 ? FMath::RoundToInt(30.f * G) : 0;
		Out[1] = FMath::RoundToInt(8.f * G);
		Out[2] = N >= 2 ? FMath::RoundToInt(4.f * FMath::Pow(1.6f, float(N - 2))) : 0;
		Out[3] = N >= 4 ? FMath::RoundToInt(3.f * FMath::Pow(1.6f, float(N - 4))) : 0;
	}
	const TCHAR* GearName(int32 K) { static const TCHAR* N[] = { TEXT("Suit Plating"), TEXT("Beam Focus"), TEXT("Gun Tuning") }; return N[FMath::Clamp(K, 0, 2)]; }
	const TCHAR* GearBlurb(int32 K) { static const TCHAR* N[] = { TEXT("+8 max health per level"), TEXT("+12% mining beam per level"), TEXT("+4% gun damage per level") }; return N[FMath::Clamp(K, 0, 2)]; }
}
using XeniaBase::FDef;

// ------------------------------------------------------------------ piece
static UMaterialInstanceDynamic* ColorMID(UObject* Outer, const FLinearColor& C, float Metal = 0.f, float Rough = 0.72f)
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Outer);
	if (!Hub || !Hub->ColorMat) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hub->ColorMat, Outer);
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Metallic"), Metal);   // v0.13 prop material (worn grime, metal and roughness)
	M->SetScalarParameterValue(TEXT("Roughness"), Rough);
	return M;
}

AXeniaPiece::AXeniaPiece()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetUpdateFrequency(4.f);
	SetNetCullDistanceSquared(FMath::Square(30000.f));
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetIntensity(0.f); Light->SetAttenuationRadius(900.f); Light->SetCastShadows(false);
	Tags.Add(TEXT("XeniaPiece"));
}

void AXeniaPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaPiece, Type);
	DOREPLIFETIME(AXeniaPiece, bWorld);
	DOREPLIFETIME(AXeniaPiece, bPlace);
	DOREPLIFETIME(AXeniaPiece, CellX);
	DOREPLIFETIME(AXeniaPiece, CellY);
	DOREPLIFETIME(AXeniaPiece, Rot);
	DOREPLIFETIME(AXeniaPiece, Level);
	DOREPLIFETIME(AXeniaPiece, Stored);
	DOREPLIFETIME(AXeniaPiece, AimYaw);
	DOREPLIFETIME(AXeniaPiece, HP);
	DOREPLIFETIME(AXeniaPiece, bFree);
}

float AXeniaPiece::StoredTotal() const { float S = 0.f; for (float V : Stored) S += V; return S; }

float AXeniaPiece::MaxHP() const
{
	const AXeniaBase* B = AXeniaBase::Get(GetWorld());
	return XeniaBase::MaxHP(Type, B ? B->CoreTier : 1);
}

// Rattlers (raids) hurt pieces; players' guns never do (friendly fire on your own walls would just be annoying).
AXeniaPiece* AXeniaPiece::SpawnWorld(UWorld* W, uint8 Type, const FVector& At, float Yaw)
{
	if (!W) return nullptr;
	const FTransform Tr(FRotator(0, Yaw, 0), At);
	AXeniaPiece* P = W->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), Tr, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P) return nullptr;
	P->Type = Type;
	P->bWorld = true;
	P->Level = 1;
	P->bAlwaysRelevant = true;
	P->SetCanBeDamaged(false);
	UGameplayStatics::FinishSpawningActor(P, Tr);
	return P;
}

AXeniaPiece* AXeniaPiece::SpawnPlace(UWorld* W, uint8 Type, const FVector& At, float Yaw)
{
	if (!W) return nullptr;
	const FTransform Tr(FRotator(0, Yaw, 0), At);
	AXeniaPiece* P = W->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), Tr, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P) return nullptr;
	P->Type = Type;
	P->bWorld = false;
	P->bPlace = true;
	P->bFree = true;
	P->Level = 1;
	P->bAlwaysRelevant = true;
	P->SetCanBeDamaged(true);
	UGameplayStatics::FinishSpawningActor(P, Tr);
	return P;
}

float AXeniaPiece::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || Amount <= 0.f || IsActorBeingDestroyed() || bWorld) return 0.f;
	// town pieces are real matter: players, fire and raids can break them. Plot pieces still ignore player guns.
	if (!bPlace && ((Causer && (Causer->IsA<AXeniaCharacter>() || Causer->IsA<AXeniaPiece>())) || Cast<APlayerController>(Inst))) return 0.f;
	if (HP < 0.f) HP = MaxHP();
	// v0.22: how hard the material is (one matter table): wood chips faster than metal
	Amount *= FMath::Clamp(FMath::Sqrt(160.f / FMath::Max(1.f, (float)XeniaMatter::HP(Mat()))), 0.6f, 1.4f);
	HP -= Amount;
	MulticastHit(Causer ? (GetActorLocation() + Causer->GetActorLocation()) * 0.5f + FVector(0, 0, 120) : GetActorLocation() + FVector(0, 0, 150), false);
	if (HP <= 0.f)
	{
		HP = 0.f;
		if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) { if (Type == XeniaBase::P_Core) B->OnCoreDown(); else B->OnPieceBroken(this); }
	}
	return Amount;
}

void AXeniaPiece::MulticastHit_Implementation(FVector_NetQuantize At, bool bRepair)
{
	AXeniaFX::Burst(GetWorld(), At, bRepair ? FLinearColor(0.3f, 1.f, 0.7f) : FLinearColor(1.f, 0.55f, 0.2f), bRepair ? 16.f : 22.f, 0.16f, 4);
}

void AXeniaPiece::BeginPlay()
{
	Super::BeginPlay();
	Stored.SetNumZeroed(4);
	if (HasAuthority() && HP < 0.f) HP = MaxHP();
	BuildVisual();
}

UStaticMeshComponent* AXeniaPiece::Add(UStaticMesh* M, const FVector& Loc, const FVector& Scale, const FRotator& R, UMaterialInterface* Mat, bool bCollide)
{
	if (!M) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(M);
	C->SetRelativeLocationAndRotation(Loc, R);
	C->SetRelativeScale3D(Scale);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	C->SetCanEverAffectNavigation(bCollide);
	C->RegisterComponent();
	Parts.Add(C);
	return C;
}

void AXeniaPiece::BuildVisual()
{
	for (UStaticMeshComponent* C : Parts) if (C) C->DestroyComponent();
	Parts.Reset(); Spin = nullptr; Panel = nullptr; Pile = nullptr;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	UStaticMesh* Cube = Hub->Cube; UStaticMesh* Cyl = Hub->Cylinder; UStaticMesh* Cone = Hub->Cone; UStaticMesh* Sph = Hub->Sphere;
	// v0.13 art pass: weathered, muted metal and concrete; accent light is warm and dim unless it means something
	const FLinearColor Steel(0.15f, 0.152f, 0.155f), Dark(0.05f, 0.05f, 0.052f), Hull(0.25f, 0.24f, 0.22f), Concrete(0.2f, 0.195f, 0.185f);
	UMaterialInterface* MSteel = ColorMID(this, Steel, 0.6f, 0.5f); UMaterialInterface* MDark = ColorMID(this, Dark, 0.3f, 0.6f); UMaterialInterface* MHull = ColorMID(this, Hull, 0.15f, 0.65f);
	UMaterialInterface* MConc = ColorMID(this, Concrete, 0.f, 0.92f);
	FLinearColor Acc(1.f, 0.72f, 0.42f);
	if (Type == XeniaBase::P_Drill) Acc = Xenia::OreColor(Level >= 4 ? 1 : 0);
	if (Type == XeniaBase::P_Refinery) Acc = Xenia::OreColor(Level >= 3 ? 2 : 1);
	if (Type == XeniaBase::P_Tandem) Acc = Xenia::OreColor(3);
	if (Type == XeniaBase::P_Workbench) Acc = FLinearColor(1.f, 0.55f, 0.15f);
	if (Type == XeniaBase::P_WeaponBench) Acc = FLinearColor(0.35f, 0.7f, 1.f);
	if (Type == XeniaBase::P_MedStation) Acc = FLinearColor(0.4f, 1.f, 0.55f);
	if (Type == XeniaBase::P_Turret) Acc = FLinearColor(1.f, 0.3f, 0.2f);
	if (Type == XeniaBase::P_Crate) Acc = FLinearColor(1.f, 0.78f, 0.4f);
	GlowMID = AXeniaFX::Glow(this, Acc, 2.2f);
	UMaterialInterface* MGlow = GlowMID;
	const FVector One(1, 1, 1);
	Light->SetLightColor(Acc); Light->SetIntensity(0.f);
	const float Lv = float(Level);
	switch (Type)
	{
	case XeniaBase::P_Core:
	{
		Add(Cyl, FVector(0, 0, 20), FVector(2.8f, 2.8f, 0.4f), FRotator::ZeroRotator, MDark);
		Add(Cyl, FVector(0, 0, 200), FVector(0.9f, 0.9f, 3.6f), FRotator::ZeroRotator, MHull);
		for (int32 k = 0; k < 4; ++k) Add(Cube, FVector(0, 0, 160) + FRotator(0, k * 90.f + 45.f, 0).Vector() * 70.f, FVector(0.25f, 0.25f, 2.8f), FRotator(0, k * 90.f + 45.f, 0), MSteel);
		Spin = Add(Cone, FVector(0, 0, 450), FVector(1.1f, 1.1f, 1.3f), FRotator::ZeroRotator, MGlow, false);
		Add(Cone, FVector(0, 0, 350), FVector(1.1f, 1.1f, 0.8f), FRotator(180, 0, 0), MGlow, false);
		for (int32 i = 0; i < FMath::Max<int32>(Level, 1); ++i) Add(Cyl, FVector(0, 0, 90 + 55 * i), FVector(1.5f, 1.5f, 0.06f), FRotator::ZeroRotator, MGlow, false);
		Light->SetRelativeLocation(FVector(0, 0, 420)); Light->SetIntensity(9000.f); Light->SetAttenuationRadius(1600.f);
		break;
	}
	case XeniaBase::P_Floor:
	{
		// v0.22: floors, walls and doors are wood (they burn): plank decks and boarded walls on darker beams
		UMaterialInterface* MBoard = ColorMID(this, FLinearColor(0.40f, 0.24f, 0.11f), 0.f, 0.85f);
		UMaterialInterface* MBeam = ColorMID(this, FLinearColor(0.17f, 0.10f, 0.05f), 0.f, 0.9f);
		UMaterialInterface* MSeam = ColorMID(this, FLinearColor(0.08f, 0.05f, 0.03f), 0.f, 0.95f);
		Add(Cube, FVector(0, 0, -120), FVector(3.98f, 3.98f, 2.2f), FRotator::ZeroRotator, MBeam);
		Add(Cube, FVector(0, 0, 0), FVector(3.96f, 3.96f, 0.2f), FRotator::ZeroRotator, MBoard);
		for (int32 k = -3; k <= 3; ++k)
			Add(Cube, FVector(k * 50.f, 0, 10.5f), FVector(0.035f, 3.96f, 0.02f), FRotator::ZeroRotator, MSeam, false);
		for (int32 k = 0; k < 4; ++k)
		{
			const bool bX = k < 2; const float S = (k & 1) ? 1.f : -1.f;
			Add(Cube, bX ? FVector(S * 194.f, 0, 12) : FVector(0, S * 194.f, 12), bX ? FVector(0.12f, 3.98f, 0.06f) : FVector(3.98f, 0.12f, 0.06f), FRotator::ZeroRotator, MBeam, false);
		}
		break;
	}
	case XeniaBase::P_Wall:
	{
		UMaterialInterface* MBoard = ColorMID(this, FLinearColor(0.42f, 0.25f, 0.12f), 0.f, 0.85f);
		UMaterialInterface* MBeam = ColorMID(this, FLinearColor(0.17f, 0.10f, 0.05f), 0.f, 0.9f);
		UMaterialInterface* MSeam = ColorMID(this, FLinearColor(0.08f, 0.05f, 0.03f), 0.f, 0.95f);
		Add(Cube, FVector(0, 0, 130), FVector(0.3f, 3.8f, 3.4f), FRotator::ZeroRotator, MBoard);
		for (int32 k = 1; k < 6; ++k)
			Add(Cube, FVector(0, 0, -40.f + k * 340.f / 6.f), FVector(0.32f, 3.8f, 0.03f), FRotator::ZeroRotator, MSeam, false);
		Add(Cube, FVector(0, 192, 130), FVector(0.4f, 0.16f, 3.44f), FRotator::ZeroRotator, MBeam);
		Add(Cube, FVector(0, -192, 130), FVector(0.4f, 0.16f, 3.44f), FRotator::ZeroRotator, MBeam);
		Add(Cube, FVector(0, 0, 296), FVector(0.4f, 3.8f, 0.12f), FRotator::ZeroRotator, MBeam, false);
		Add(Cube, FVector(0, 0, 120), FVector(0.36f, 0.14f, 3.2f), FRotator(0, 0, 47), MBeam, false);
		break;
	}
	case XeniaBase::P_Door:
	{
		UMaterialInterface* MBeam = ColorMID(this, FLinearColor(0.17f, 0.10f, 0.05f), 0.f, 0.9f);
		Add(Cube, FVector(0, 180, 130), FVector(0.4f, 0.4f, 3.4f), FRotator::ZeroRotator, MBeam);
		Add(Cube, FVector(0, -180, 130), FVector(0.4f, 0.4f, 3.4f), FRotator::ZeroRotator, MBeam);
		Add(Cube, FVector(0, 0, 275), FVector(0.4f, 4.0f, 0.5f), FRotator::ZeroRotator, MBeam);
		Panel = Add(Cube, FVector(0, 0, 105), FVector(0.18f, 3.2f, 2.5f), FRotator::ZeroRotator, ColorMID(this, FLinearColor(0.42f, 0.25f, 0.12f), 0.f, 0.85f));
		Add(Cube, FVector(0, 0, 250), FVector(0.45f, 3.2f, 0.06f), FRotator::ZeroRotator, MGlow, false);
		break;
	}
	case XeniaBase::P_Turret:
		Add(Cyl, FVector(0, 0, 30), FVector(1.2f, 1.2f, 0.6f), FRotator::ZeroRotator, MDark);
		Add(Cyl, FVector(0, 0, 110), FVector(0.4f, 0.4f, 1.1f), FRotator::ZeroRotator, MSteel);
		Spin = Add(Cube, FVector(0, 0, 180), FVector(1.7f, 0.5f, 0.45f), FRotator::ZeroRotator, MHull, false);
		Add(Sph, FVector(0, 0, 180), FVector(0.55f, 0.55f, 0.55f), FRotator::ZeroRotator, MGlow, false);
		Light->SetRelativeLocation(FVector(0, 0, 220)); Light->SetIntensity(1500.f); Light->SetAttenuationRadius(500.f);
		break;
	case XeniaBase::P_Workbench:
		Add(Cube, FVector(0, 0, 95), FVector(2.6f, 1.3f, 0.16f), FRotator::ZeroRotator, MHull);
		for (int32 k = 0; k < 4; ++k) Add(Cube, FVector((k & 1) ? 115 : -115, (k & 2) ? 52 : -52, 45), FVector(0.15f, 0.15f, 0.9f), FRotator::ZeroRotator, MDark);
		Add(Cube, FVector(40, 0, 120), FVector(0.6f, 0.4f, 0.35f), FRotator::ZeroRotator, MDark, false);
		Spin = Add(Cube, FVector(-70, 0, 175), FVector(0.06f, 1.1f, 0.7f), FRotator::ZeroRotator, MGlow, false);
		Light->SetRelativeLocation(FVector(0, 0, 220)); Light->SetIntensity(3000.f); Light->SetAttenuationRadius(700.f);
		break;
	case XeniaBase::P_Crate:
		// a ribbed steel crate with a glowing lid seam (the base's item stockpile)
		Add(Cube, FVector(0, 0, 55), FVector(2.2f, 1.3f, 1.1f), FRotator::ZeroRotator, MHull);
		for (int32 k = 0; k < 3; ++k) Add(Cube, FVector(-80 + k * 80, 0, 55), FVector(0.12f, 1.34f, 1.14f), FRotator::ZeroRotator, MDark);
		Add(Cube, FVector(0, 0, 112), FVector(2.26f, 1.36f, 0.06f), FRotator::ZeroRotator, MGlow, false);
		Add(Cube, FVector(0, 0, 122), FVector(2.24f, 1.34f, 0.14f), FRotator::ZeroRotator, MSteel);
		Light->SetRelativeLocation(FVector(0, 0, 180)); Light->SetIntensity(1800.f); Light->SetAttenuationRadius(500.f);
		break;
	case XeniaBase::P_WeaponBench:
		Add(Cube, FVector(0, 0, 90), FVector(2.8f, 1.2f, 0.16f), FRotator::ZeroRotator, MSteel);
		for (int32 k = 0; k < 4; ++k) Add(Cube, FVector((k & 1) ? 120 : -120, (k & 2) ? 48 : -48, 42), FVector(0.14f, 0.14f, 0.85f), FRotator::ZeroRotator, MDark);
		Add(Cube, FVector(0, 0, 130), FVector(1.6f, 0.5f, 0.2f), FRotator::ZeroRotator, MGlow, false);
		Spin = Add(Cube, FVector(80, 0, 160), FVector(0.5f, 0.08f, 0.08f), FRotator::ZeroRotator, MGlow, false);
		Light->SetRelativeLocation(FVector(0, 0, 220)); Light->SetIntensity(2800.f); Light->SetAttenuationRadius(700.f);
		break;
	case XeniaBase::P_MedStation:
		Add(Cube, FVector(0, 0, 40), FVector(2.4f, 1.2f, 0.7f), FRotator::ZeroRotator, MHull);
		Add(Cube, FVector(0, 0, 80), FVector(2.2f, 1.0f, 0.12f), FRotator::ZeroRotator, ColorMID(this, FLinearColor(0.85f, 0.95f, 0.9f)));
		Add(Cyl, FVector(-80, 0, 130), FVector(0.25f, 0.25f, 0.8f), FRotator::ZeroRotator, MGlow, false);
		Light->SetRelativeLocation(FVector(0, 0, 180)); Light->SetIntensity(2200.f); Light->SetAttenuationRadius(600.f);
		break;
	case XeniaBase::P_Drill:
	case XeniaBase::P_Tandem:
	{
		const bool bTwin = Type == XeniaBase::P_Tandem;
		Add(Cube, FVector(0, 0, 12), FVector(bTwin ? 3.8f : 3.4f, 3.4f, 0.25f), FRotator::ZeroRotator, MDark);
		const int32 NT = bTwin ? 2 : 1;
		for (int32 tw = 0; tw < NT; ++tw)
		{
			const float OX = bTwin ? (tw ? 110.f : -110.f) : 0.f;
			const float Sc = bTwin ? 0.7f : 1.f;
			// v0.12 tidy: a squat drill rig (short braced legs and a low housing) instead of four tall grey stilts
			for (int32 k = 0; k < 4; ++k) Add(Cube, FVector(OX + ((k & 1) ? 105 : -105) * Sc, ((k & 2) ? 105 : -105) * Sc, 80), FVector(0.3f, 0.3f, 1.5f), FRotator::ZeroRotator, MDark);
			Add(Cube, FVector(OX, 0, 175 + tw * 30), FVector(2.4f * Sc, 2.4f * Sc, 0.9f), FRotator::ZeroRotator, MHull);
			Add(Cyl, FVector(OX, 0, 120), FVector(0.3f, 0.3f, 1.2f), FRotator::ZeroRotator, MGlow, false);
			UStaticMeshComponent* B = Add(Cone, FVector(OX, 0, 40), FVector(0.8f * Sc, 0.8f * Sc, 0.7f), FRotator(180, 0, 0), MSteel, false);
			if (!Spin) Spin = B;
		}
		if (bTwin) Add(Cube, FVector(0, 0, 230), FVector(2.2f, 0.25f, 0.25f), FRotator::ZeroRotator, MGlow, false);
		for (int32 i = 0; i < FMath::Min<int32>(Level, 10); ++i) Add(Cube, FVector(-160, -175 + i * 35, 30), FVector(0.2f, 0.2f, 0.4f), FRotator::ZeroRotator, MGlow, false);   // level pips
		Pile = Add(Sph, FVector(230, 0, 20), FVector(0.4f, 0.4f, 0.2f), FRotator::ZeroRotator, AXeniaFX::Glow(this, Acc, 1.2f), false);
		Light->SetRelativeLocation(FVector(0, 0, 120)); Light->SetIntensity(2500.f); Light->SetAttenuationRadius(800.f);
		break;
	}
	case XeniaBase::P_Refinery:
		Add(Cube, FVector(0, 0, 12), FVector(3.3f, 3.3f, 0.25f), FRotator::ZeroRotator, MDark);
		Add(Cyl, FVector(0, 0, 180), FVector(2.2f, 2.2f, 3.f), FRotator::ZeroRotator, MHull);
		Add(Cyl, FVector(0, 0, 255), FVector(2.3f, 2.3f, 0.12f), FRotator::ZeroRotator, MGlow, false);
		Add(Cyl, FVector(70, 70, 400), FVector(0.5f, 0.5f, 2.2f), FRotator::ZeroRotator, MSteel);
		Spin = Add(Cube, FVector(0, 0, 345), FVector(2.6f, 0.25f, 0.2f), FRotator::ZeroRotator, MGlow, false);
		for (int32 i = 0; i < FMath::Min<int32>(Level, 10); ++i) Add(Cube, FVector(-160, -175 + i * 35, 30), FVector(0.2f, 0.2f, 0.4f), FRotator::ZeroRotator, MGlow, false);
		Pile = Add(Sph, FVector(230, 0, 20), FVector(0.4f, 0.4f, 0.2f), FRotator::ZeroRotator, AXeniaFX::Glow(this, Acc, 1.2f), false);
		Light->SetRelativeLocation(FVector(0, 0, 300)); Light->SetIntensity(3500.f); Light->SetAttenuationRadius(900.f);
		break;
	default: break;
	}
	(void)Lv; (void)One;
}

void AXeniaPiece::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	const bool bProd = XeniaBase::IsProducer(Type);
	if (Spin)
	{
		if (bProd) { const float Sp = 140.f + 30.f * Level; Spin->AddLocalRotation(FRotator(0, Sp * Dt, 0)); }
		else if (Type == XeniaBase::P_Core) Spin->AddLocalRotation(FRotator(0, 25.f * Dt, 0));
		else if (Type == XeniaBase::P_Turret) Spin->SetRelativeRotation(FMath::RInterpTo(Spin->GetRelativeRotation(), FRotator(0, AimYaw - GetActorRotation().Yaw, 0), Dt, 10.f));
	}
	if (bProd)
	{
		// the heap grows as the building fills up; the light breathes while it works
		float Fill = 0.f; int32 Main = 0;
		for (int32 t = 0; t < 4 && t < Stored.Num(); ++t)
		{
			const float C = XeniaBase::Cap(Type, Level, t);
			if (C > 0.f) { Fill = FMath::Max(Fill, Stored[t] / C); if (Stored[t] >= 1.f) Main = t; }
		}
		if (Pile) Pile->SetRelativeScale3D(FVector(0.35f + 1.3f * Fill, 0.35f + 1.3f * Fill, 0.15f + 0.9f * Fill));
		Light->SetIntensity(1800.f + 1200.f * FMath::Sin(T * 3.f) + (Fill >= 0.999f ? 2500.f : 0.f));
		(void)Main;
	}
	if (Type == XeniaBase::P_Door) TickDoor(Dt);
	if (!HasAuthority()) return;
	if (bProd) TickProduction(Dt);
	if (Type == XeniaBase::P_Turret) TickTurret(Dt);
}

void AXeniaPiece::TickDoor(float Dt)
{
	bool bNear = false;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bDead && FVector::Dist(It->GetActorLocation(), GetActorLocation() + FVector(0, 0, 100)) < 330.f) { bNear = true; break; }
	DoorOpen = FMath::FInterpConstantTo(DoorOpen, bNear ? 1.f : 0.f, Dt, 3.f);
	if (Panel)
	{
		Panel->SetRelativeLocation(FVector(0, 0, 105 + 210 * DoorOpen));
		Panel->SetCollisionEnabled(DoorOpen > 0.25f ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
}

void AXeniaPiece::TickProduction(float Dt)
{
	if (Stored.Num() < 4) Stored.SetNumZeroed(4);
	float R[4]; XeniaBase::Rate(Type, Level, R);
	for (int32 t = 0; t < 4; ++t) if (R[t] > 0.f) Stored[t] = FMath::Min(Stored[t] + R[t] / 60.f * Dt, XeniaBase::Cap(Type, Level, t));
	CollectT -= Dt;
	if (CollectT > 0.f) return;
	CollectT = 0.5f;
	AXeniaCharacter* By = nullptr; float BD = XeniaBase::CollectRange;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bDead && !It->bIsBot && It->IsPlayerControlled()) { const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation()); if (D < BD) { BD = D; By = *It; } }
	if (!By) return;
	for (int32 t = 0; t < 4; ++t)
	{
		const int32 N = FMath::FloorToInt(Stored[t]);
		if (N <= 0) continue;
		Stored[t] -= N;
		By->GrantOre(t, N);
		MulticastCollect((uint8)t, N);
		UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase collect piece=%s lv=%d tier=%s n=%d by=%s"), XeniaBase::Def(Type).Name, Level, Xenia::OreName(t), N, *By->DisplayName());
	}
}

void AXeniaPiece::MulticastCollect_Implementation(uint8 Tier, int32 N)
{
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(230, 0, 60).RotateAngleAxis(GetActorRotation().Yaw, FVector::UpVector), Xenia::OreColor(Tier), 70.f, 0.35f, FMath::Clamp(N, 3, 10));
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->OreCrack, GetActorLocation(), 0.5f);
}

void AXeniaPiece::TickTurret(float Dt)
{
	ScanT -= Dt; ShotCd -= Dt;
	const FVector Eye = GetActorLocation() + FVector(0, 0, 185);
	if (ScanT <= 0.f)
	{
		ScanT = 0.25f;
		TurretTarget = nullptr; float BD = 2600.f;
		for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
		{
			if (It->Health <= 0.f || It->IsHidden()) continue;
			// defend, don't provoke: a sleeping camp's Rattlers wandering past are left alone (shooting one wakes the camp)
			if (const AXeniaCamp* Cp = It->Camp.Get()) if (!Cp->bAlert) continue;
			const float D = FVector::Dist(It->GetActorLocation(), Eye);
			if (D >= BD) continue;
			FHitResult H; FCollisionQueryParams Q(TEXT("TurretLOS"), false, this); Q.AddIgnoredActor(*It);
			if (GetWorld()->LineTraceSingleByChannel(H, Eye, It->GetActorLocation() + FVector(0, 0, 40), ECC_Visibility, Q)) continue;
			BD = D; TurretTarget = *It;
		}
	}
	AActor* Tg = TurretTarget.Get();
	if (!Tg) return;
	const FVector To = Tg->GetActorLocation() + FVector(0, 0, 40);
	AimYaw = (To - Eye).Rotation().Yaw;
	if (ShotCd > 0.f) return;
	ShotCd = 0.35f;
	FHitResult H; H.ImpactPoint = To; H.Location = To;
	UGameplayStatics::ApplyPointDamage(Tg, 16.f, (To - Eye).GetSafeNormal(), H, nullptr, this, nullptr);
	MulticastShot(To);
	if (AXeniaRattler* R = Cast<AXeniaRattler>(Tg)) if (R->Health <= 0.f) UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase turret_kill at=%s"), *GetActorLocation().ToCompactString());
}

void AXeniaPiece::MulticastShot_Implementation(FVector_NetQuantize To)
{
	const FVector Eye = GetActorLocation() + FVector(0, 0, 185);
	AXeniaFX::Tracer(GetWorld(), Eye + (To - Eye).GetSafeNormal() * 90.f, To, FLinearColor(1.f, 0.35f, 0.2f), 3.f, 0.08f);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->ShotSounds), Eye, 0.45f);
}

// ------------------------------------------------------------------ ghost
AXeniaGhost::AXeniaGhost()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaGhost::Show(const FVector& C, const FVector& Hf, float Yaw, bool bOk)
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Hub->Cube) return;
	if (Edges.Num() == 0)
	{
		Mat = AXeniaFX::Glow(this, FLinearColor(0.2f, 1.f, 0.4f), 3.f);
		for (int32 i = 0; i < 12; ++i)
		{
			UStaticMeshComponent* E = NewObject<UStaticMeshComponent>(this);
			E->SetupAttachment(RootComponent); E->SetStaticMesh(Hub->Cube); E->SetMaterial(0, Mat);
			E->SetCollisionEnabled(ECollisionEnabled::NoCollision); E->SetCastShadow(false); E->SetCanEverAffectNavigation(false);
			E->RegisterComponent(); Edges.Add(E);
		}
	}
	if (bOk != bLastOk || !Mat) { if (Mat) Mat->SetVectorParameterValue(TEXT("Color"), (bOk ? FLinearColor(0.2f, 1.f, 0.4f) : FLinearColor(1.f, 0.15f, 0.1f)) * 3.f); bLastOk = bOk; }
	SetActorLocationAndRotation(C, FRotator(0, Yaw, 0));
	const float Th = 0.07f;
	int32 i = 0;
	for (int32 a = 0; a < 3; ++a)   // edges along axis a
		for (int32 s = 0; s < 4; ++s)
		{
			FVector P(0, 0, 0), Sc(Th, Th, Th);
			const int32 b = (a + 1) % 3, c = (a + 2) % 3;
			Sc[a] = Hf[a] * 2.f / 100.f + Th;
			P[b] = (s & 1) ? Hf[b] : -Hf[b];
			P[c] = (s & 2) ? Hf[c] : -Hf[c];
			Edges[i]->SetRelativeLocation(P); Edges[i]->SetRelativeScale3D(Sc);
			++i;
		}
	SetActorHiddenInGame(false);
}

// ------------------------------------------------------------------ base
AXeniaBase::AXeniaBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaBase, bClaimed);
	DOREPLIFETIME(AXeniaBase, Center);
	DOREPLIFETIME(AXeniaBase, CoreTier);
	DOREPLIFETIME(AXeniaBase, Sites);
	DOREPLIFETIME(AXeniaBase, OfflineReport);
	DOREPLIFETIME(AXeniaBase, OfflineReportUntil);
	DOREPLIFETIME(AXeniaBase, RaidState);
	DOREPLIFETIME(AXeniaBase, RaidAt);
	DOREPLIFETIME(AXeniaBase, RaidWave);
	DOREPLIFETIME(AXeniaBase, RaidWaves);
	DOREPLIFETIME(AXeniaBase, RaidLeft);
	DOREPLIFETIME(AXeniaBase, RaidNum);
	DOREPLIFETIME(AXeniaBase, NextRaidAt);
	DOREPLIFETIME(AXeniaBase, Night);
	DOREPLIFETIME(AXeniaBase, RaidResult);
	DOREPLIFETIME(AXeniaBase, RaidResultUntil);
}

AXeniaBase* AXeniaBase::Get(const UWorld* W)
{
	if (!W) return nullptr;
	TActorIterator<AXeniaBase> It(const_cast<UWorld*>(W));
	return It ? *It : nullptr;
}

void AXeniaBase::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) return;
	{
		const TCHAR* C = FCommandLine::Get();
		bAutoRaids = !(FParse::Param(C, TEXT("XeniaDemo")) || FParse::Param(C, TEXT("XeniaCampTest")) || FParse::Param(C, TEXT("XeniaCaveTest")) || FParse::Param(C, TEXT("XeniaBaseTest")) || FParse::Param(C, TEXT("XeniaLagTest")) || FParse::Param(C, TEXT("XeniaAuto")) || FParse::Param(C, TEXT("XeniaMenuTour")) || FParse::Param(C, TEXT("XeniaWorldTest")));
	}
	FindSites();
	Load();
}

void AXeniaBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && bHostSave && bClaimed) { SaveNow(); UXeniaSave::Store(); }
	Super::EndPlay(Reason);
}

bool AXeniaBase::OnPlot(const FVector& P, float Margin) const
{
	if (!bClaimed) return false;
	const float H = (XeniaBase::PlotHalf(CoreTier) + 0.5f) * XeniaBase::Cell + Margin;
	return FMath::Abs(P.X - Center.X) <= H && FMath::Abs(P.Y - Center.Y) <= H && FMath::Abs(P.Z - Center.Z) < 1500.f;
}

void AXeniaBase::Canon(uint8 Type, int32& X, int32& Y, uint8& Rot)
{
	Rot &= 3;
	if (XeniaBase::Layer(Type) != XeniaBase::L_Edge) return;
	if (Rot == 2) { X -= 1; Rot = 0; }
	else if (Rot == 3) { Y -= 1; Rot = 1; }
}

static bool GroundZ(const UWorld* W, const FVector& At, float& OutZ, const AActor* Ignore = nullptr, float Down = 2500.f)
{
	FHitResult H; FCollisionQueryParams Q(TEXT("XeniaBaseGround"), true, Ignore);
	if (W->LineTraceSingleByObjectType(H, FVector(At.X, At.Y, At.Z + 900.f), FVector(At.X, At.Y, At.Z - Down), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{ OutZ = H.ImpactPoint.Z; return true; }
	return false;
}

// v0.12: the real ground (or seabed) under a spot, looking through the base's own pieces, bags and loot
static bool TerrainZ(const UWorld* W, const FVector& At, float& OutZ)
{
	TArray<FHitResult> Hs; FCollisionQueryParams Q(TEXT("XeniaBaseTerrain"), true);
	W->LineTraceMultiByObjectType(Hs, FVector(At.X, At.Y, At.Z + 900.f), FVector(At.X, At.Y, At.Z - 4000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
	for (const FHitResult& H : Hs)
	{
		const AActor* A = H.GetActor();
		if (A && (A->IsA<AXeniaPiece>() || A->IsA<AXeniaLootDrop>() || A->IsA<AXeniaBag>())) continue;
		OutZ = H.ImpactPoint.Z; return true;
	}
	return false;
}

// v0.12: floors, walls and furniture sit on the real ground. Where the plot runs down into the water they go down to the
// seabed instead of hanging in the air at the plot's height (that left crates floating over the sea).
static float SnapZ(const UWorld* W, const FVector& At, float PlotZ)
{
	float G;
	if (!TerrainZ(W, At, G)) return PlotZ;
	return G < PlotZ - 60.f ? G : PlotZ;   // only ever down: on a rise the plot height stays (the piece digs in)
}

void AXeniaBase::PieceTransform(uint8 Type, int32 X, int32 Y, uint8 Rot, FVector& Loc, float& Yaw) const
{
	Loc = CellWorld(X, Y);
	Yaw = Rot * 90.f;
	switch (XeniaBase::Layer(Type))
	{
	case XeniaBase::L_Floor: Loc.Z = SnapZ(GetWorld(), Loc, Center.Z) + 10.f; break;
	case XeniaBase::L_Edge:
		Loc += Rot == 0 ? FVector(XeniaBase::Cell * 0.5f, 0, 0) : FVector(0, XeniaBase::Cell * 0.5f, 0);
		Yaw = Rot == 0 ? 0.f : 90.f;
		Loc.Z = SnapZ(GetWorld(), Loc, Center.Z) + 10.f;
		break;
	default:
	{
		// sits on a floor tile if there is one, else on the ground (or seabed)
		if (const AXeniaPiece* Fl = FindAt(XeniaBase::P_Floor, X, Y, 0)) Loc.Z = Fl->GetActorLocation().Z;
		else { float Z; if (TerrainZ(GetWorld(), Loc, Z)) Loc.Z = Z; }
		if (Type == XeniaBase::P_Core) Loc.Z = Center.Z;
		break;
	}
	}
}

FVector AXeniaBase::GhostHalf(uint8 Type)
{
	switch (Type)
	{
	case XeniaBase::P_Core: return FVector(150, 150, 260);
	case XeniaBase::P_Floor: return FVector(200, 200, 12);
	case XeniaBase::P_Wall: case XeniaBase::P_Door: return FVector(18, 200, 165);
	case XeniaBase::P_Turret: return FVector(90, 90, 110);
	case XeniaBase::P_Workbench: return FVector(140, 75, 90);
	case XeniaBase::P_Crate: return FVector(115, 70, 65);
	case XeniaBase::P_WeaponBench: return FVector(145, 75, 90);
	case XeniaBase::P_MedStation: return FVector(125, 70, 80);
	case XeniaBase::P_Refinery: return FVector(165, 165, 260);
	case XeniaBase::P_Tandem: return FVector(190, 170, 270);
	default: return FVector(170, 170, 250);
	}
}

AXeniaPiece* AXeniaBase::FindAt(uint8 Type, int32 X, int32 Y, uint8 Rot) const
{
	Canon(Type, X, Y, Rot);
	const XeniaBase::ELayer L = XeniaBase::Layer(Type);
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		if (It->IsActorBeingDestroyed() || XeniaBase::Layer(It->Type) != L) continue;
		if (It->CellX == X && It->CellY == Y && (L != XeniaBase::L_Edge || It->Rot == Rot)) return *It;
	}
	return nullptr;
}

int32 AXeniaBase::Count(uint8 Type) const
{
	int32 N = 0;
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It) if (!It->IsActorBeingDestroyed() && It->Type == Type) ++N;
	return N;
}

bool AXeniaBase::CanClaim(const FVector& At, FString& Why, FVector* OutCenter) const
{
	// the listed sites may have been found with the relaxed rule: claiming at (or near) one uses the same rule
	int32 Relax = 0;
	for (const FVector_NetQuantize& S : Sites) if (FVector::Dist2D(S, At) < 1600.f) { Relax = 1; break; }
	return CanClaimAt(At, Why, OutCenter, Relax);
}

// Relax 0 = the normal rule. The site search may relax (1) the camp/cave distance and slope a little to find enough spread-out plots.
bool AXeniaBase::CanClaimAt(const FVector& At, FString& Why, FVector* OutCenter, int32 Relax) const
{
	const UWorld* W = GetWorld();
	if (bClaimed) { Why = TEXT("This world already has a base"); return false; }
	FVector C(FMath::GridSnap(At.X, XeniaBase::Cell), FMath::GridSnap(At.Y, XeniaBase::Cell), At.Z);
	float Z; if (!GroundZ(W, C, Z, nullptr, At.Z > 20000.f ? 80000.f : 2500.f)) { Why = TEXT("No ground here"); return false; }   // site search probes from the sky
	C.Z = Z;
	if (OutCenter) *OutCenter = C;
	const float Half = (XeniaBase::PlotHalf(1) + 0.5f) * XeniaBase::Cell;
	if (FMath::Abs(C.X) > Xenia::MapHalf - Half - 1500.f || FMath::Abs(C.Y) > Xenia::MapHalf - Half - 1500.f) { Why = TEXT("Too close to the edge of the map"); return false; }
	if (XeniaCaves::Underground(W, C + FVector(0, 0, 50))) { Why = TEXT("Claims go on the surface"); return false; }
	if (const AXeniaPlanet* Planet = AXeniaPlanet::Get(W); Planet && Planet->WaterDepthAt(C) > 20.f) { Why = TEXT("Claims stay on dry land"); return false; }
	for (int32 i = 0; i < Xenia::NumSurfaceCamps; ++i)
		if (FVector2D::Distance(FVector2D(C), Xenia::CampSpot(i)) < (Relax ? 3600.f : 4500.f)) { Why = FString::Printf(TEXT("Too close to %s"), Xenia::CampName(i)); return false; }
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
		if (FVector::Dist2D(C, XeniaCaveData::Caves[c].Mouth) < (Relax ? 1900.f : 2400.f)) { Why = FString::Printf(TEXT("Too close to %s"), XeniaCaveData::Caves[c].Name); return false; }
	// fairly flat: sample the plot
	float Lo = 1e9f, Hi = -1e9f;
	for (int32 i = -3; i <= 3; ++i)
		for (int32 j = -3; j <= 3; ++j)
		{
			float Zs; const FVector P = C + FVector(i * Half / 3.f, j * Half / 3.f, 0);
			if (!GroundZ(W, FVector(P.X, P.Y, C.Z + 6000.f), Zs, nullptr, 12000.f)) { Why = TEXT("Uneven ground"); return false; }
			Lo = FMath::Min(Lo, Zs); Hi = FMath::Max(Hi, Zs);
		}
	if (Hi - Lo > (Relax ? 700.f : 520.f)) { Why = FString::Printf(TEXT("Too steep (%.0f m drop)"), (Hi - Lo) / 100.f); return false; }
	// no big rocks or mesas on the plot
	TArray<FOverlapResult> Ov;
	FCollisionQueryParams Q(TEXT("XeniaClaimClutter"), false);
	W->OverlapMultiByObjectType(Ov, FVector(C.X, C.Y, Hi + 260.f), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(Half, Half, 200.f)), Q);
	for (const FOverlapResult& O : Ov)
	{
		const AActor* A = O.GetActor();
		if (!A || A->IsA<AXeniaOreNode>() || A->IsA<AXeniaPiece>()) continue;
		const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(O.GetComponent());
		const FString N = SM && SM->GetStaticMesh() ? SM->GetStaticMesh()->GetName() : FString();
		if (N.Contains(TEXT("Terrain")) || N.Contains(TEXT("Cave"))) continue;
		Why = TEXT("Rocks in the way"); return false;
	}
	return true;
}

void AXeniaBase::FindSites()
{
	Sites.Reset();
	const float Lim = Xenia::MapHalf - 3500.f;
	TArray<FVector> Ok[2];
	FString Why; TMap<FString, int32> Reasons;
	for (float X = -Lim; X <= Lim; X += 800.f)
		for (float Y = -Lim; Y <= Lim; Y += 800.f)
		{
			FVector C;
			if (CanClaimAt(FVector(X, Y, 40000.f), Why, &C, 0)) { Ok[0].Add(C); continue; }
			FString K = Why; int32 Cut; if (K.FindChar(TEXT('('), Cut)) K.LeftInline(Cut); Reasons.FindOrAdd(K.TrimEnd())++;
			if (CanClaimAt(FVector(X, Y, 40000.f), Why, &C, 1)) Ok[1].Add(C);
		}
	// spread them out: start with the strict site nearest the middle, then keep adding the one farthest from all picked
	auto Pick = [this](const TArray<FVector>& From, float MinGap)
	{
		while (Sites.Num() < 8)
		{
			int32 Best = -1; float BestD = MinGap;
			for (int32 i = 0; i < From.Num(); ++i)
			{
				float D = Sites.Num() ? 1e9f : 1e6f - FVector2D(From[i]).Size();   // first: nearest the middle
				for (const FVector& S : Sites) D = FMath::Min(D, FVector::Dist2D(S, From[i]));
				if (D > BestD) { BestD = D; Best = i; }
			}
			if (Best < 0) break;
			Sites.Add(From[Best]);
		}
	};
	Pick(Ok[0], 4500.f);
	const int32 Strict = Sites.Num();
	if (Sites.Num() < 6) Pick(Ok[1], 4000.f);
	FString R; for (const auto& KV : Reasons) R += FString::Printf(TEXT("[%s]=%d "), *KV.Key, KV.Value);
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase rejects %s"), *R);
	FString L; for (const FVector_NetQuantize& S : Sites) L += FString::Printf(TEXT("(%.0f,%.0f) "), S.X, S.Y);
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase sites strict=%d relaxed=%d picked=%d (strict %d) at %s"), Ok[0].Num(), Ok[1].Num(), Sites.Num(), Strict, *L);
}

bool AXeniaBase::PairPresent(FString& Why) const
{
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	if (!GS || GS->Humans < 2) { Why = TEXT("Pair build: needs a second player in the game"); return false; }
	int32 Here = 0;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bIsBot && !It->bDead && It->IsPlayerControlled() && OnPlot(It->GetActorLocation(), 800.f)) ++Here;
	if (Here < 2) { Why = TEXT("Pair build: both of you need to be on the plot"); return false; }
	return true;
}

bool AXeniaBase::CheckBuild(const AXeniaCharacter* By, uint8 Type, int32 X, int32 Y, uint8 Rot, FString& Why) const
{
	if (Type >= XeniaBase::NumPieces || Type == XeniaBase::P_Core) { Why = TEXT("Can't build that"); return false; }
	if (!bClaimed) { Why = TEXT("Claim a plot first (place a Base Core)"); return false; }
	const FDef& D = XeniaBase::Def(Type);
	if (CoreTier < D.Tier) { Why = FString::Printf(TEXT("Needs core tier %d"), D.Tier); return false; }
	Canon(Type, X, Y, Rot);
	if (XeniaBase::Layer(Type) == XeniaBase::L_Edge) { if (!InPlot(X, Y) && !(Rot == 0 ? InPlot(X + 1, Y) : InPlot(X, Y + 1))) { Why = TEXT("Outside your plot"); return false; } }
	else if (!InPlot(X, Y)) { Why = TEXT("Outside your plot"); return false; }
	if (XeniaBase::Layer(Type) == XeniaBase::L_Object && X == 0 && Y == 0) { Why = TEXT("The core is there"); return false; }
	if (FindAt(Type, X, Y, Rot)) { Why = TEXT("Something is already there"); return false; }
	const int32 Lim = D.PerTier[FMath::Clamp(CoreTier, 0, XeniaBase::MaxTier)];
	if (Count(Type) >= Lim) { Why = FString::Printf(TEXT("%s limit (%d) - upgrade the core"), D.Name, Lim); return false; }
	if (D.bPair && !PairPresent(Why)) return false;
	return true;
}

AXeniaPiece* AXeniaBase::SpawnPiece(const FXeniaBasePiece& D)
{
	FVector Loc; float Yaw;
	if (D.bFree) { Loc = D.Loc; Yaw = D.Yaw; }   // v0.22 free-form
	else PieceTransform(D.Type, D.X, D.Y, D.Rot, Loc, Yaw);
	const FTransform Tr(FRotator(0, Yaw, 0), Loc);
	AXeniaPiece* P = GetWorld()->SpawnActorDeferred<AXeniaPiece>(AXeniaPiece::StaticClass(), Tr, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P) return nullptr;
	P->Type = D.Type; P->CellX = D.X; P->CellY = D.Y; P->Rot = D.Rot; P->Level = FMath::Clamp<uint8>(D.Level, 1, XeniaBase::MaxLevel(D.Type));
	if (D.Type == XeniaBase::P_Core) P->Level = (uint8)FMath::Max(CoreTier, 1);
	P->Stored = D.Stored; P->Stored.SetNumZeroed(4);
	P->HP = D.HP;
	P->bFree = D.bFree;
	UGameplayStatics::FinishSpawningActor(P, Tr);
	Pieces.Add(P);
	return P;
}

bool AXeniaBase::TryClaim(AXeniaCharacter* By, const FVector& At, FString& Msg)
{
	FVector C;
	if (!CanClaim(At, Msg, &C)) return false;
	int32 Cost[4]; XeniaBase::CoreCost(1, Cost);
	if (By && !By->CanAfford(Cost)) { Msg = FString::Printf(TEXT("Claiming needs %s"), *XeniaBase::CostText(Cost)); return false; }
	if (By) By->Spend(Cost);
	bClaimed = true; Center = C; CoreTier = 1;
	FXeniaBasePiece Core; Core.Type = XeniaBase::P_Core;
	SpawnPiece(Core);
	SaveNow();
	Msg = TEXT("Plot claimed! Build with B, open the base menu with F");
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("%s claimed a plot"), By ? *By->DisplayName() : TEXT("You")));
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase claimed at=%s by=%s"), *C.ToCompactString(), By ? *By->DisplayName() : TEXT("-"));
	return true;
}

bool AXeniaBase::TryBuild(AXeniaCharacter* By, uint8 Type, int32 X, int32 Y, uint8 Rot, FString& Msg)
{
	if (!CheckBuild(By, Type, X, Y, Rot, Msg)) return false;
	const FDef& D = XeniaBase::Def(Type);
	if (By && !By->CanAfford(D.Cost)) { Msg = FString::Printf(TEXT("%s needs %s"), D.Name, *XeniaBase::CostText(D.Cost)); return false; }
	if (By) By->Spend(D.Cost);
	Canon(Type, X, Y, Rot);
	FXeniaBasePiece P; P.Type = Type; P.X = X; P.Y = Y; P.Rot = Rot; P.Level = 1;
	SpawnPiece(P);
	// a new floor lifts whatever already stands on that cell
	if (Type == XeniaBase::P_Floor)
		for (AXeniaPiece* O : Pieces)
			if (O && XeniaBase::Layer(O->Type) == XeniaBase::L_Object && O->CellX == X && O->CellY == Y && O->Type != XeniaBase::P_Core)
			{ FVector L; float Yw; PieceTransform(O->Type, X, Y, O->Rot, L, Yw); O->SetActorLocation(L); }
	SaveNow();
	Msg = FString::Printf(TEXT("Built %s"), D.Name);
	if (D.bPair) if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("Pair build: %s is online"), D.Name));
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase build type=%s cell=%d,%d rot=%d by=%s"), D.Name, X, Y, Rot, By ? *By->DisplayName() : TEXT("-"));
	return true;
}

bool AXeniaBase::TryRemove(AXeniaCharacter* By, AXeniaPiece* P, FString& Msg)
{
	if (!P || P->Type == XeniaBase::P_Core) { Msg = TEXT("The core stays"); return false; }
	const FDef& D = XeniaBase::Def(P->Type);
	int32 Refund[4]; for (int32 t = 0; t < 4; ++t) Refund[t] = D.Cost[t] / 2;
	if (By) for (int32 t = 0; t < 4; ++t) { if (Refund[t] > 0) By->GrantOre(t, Refund[t]); const int32 N = P->Stored.IsValidIndex(t) ? FMath::FloorToInt(P->Stored[t]) : 0; if (N > 0) By->GrantOre(t, N); }
	Pieces.Remove(P);
	P->Destroy();
	bSupportDirty = true;   // whatever leaned on it may come down
	SaveNow();
	Msg = FString::Printf(TEXT("Removed %s (half refunded)"), D.Name);
	return true;
}

bool AXeniaBase::TryUpgrade(AXeniaCharacter* By, AXeniaPiece* P, FString& Msg)
{
	if (!P || !XeniaBase::IsProducer(P->Type)) { Msg = TEXT("Nothing to upgrade"); return false; }
	if (P->Level >= XeniaBase::MaxLevel(P->Type)) { Msg = TEXT("Already at max level"); return false; }
	int32 C[4]; XeniaBase::UpgradeCost(P->Type, P->Level, C);
	if (By && !By->CanAfford(C)) { Msg = FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)); return false; }
	if (By) By->Spend(C);
	P->Level++;
	P->BuildVisual();
	SaveNow();
	Msg = FString::Printf(TEXT("%s upgraded to level %d"), XeniaBase::Def(P->Type).Name, P->Level);
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase upgrade type=%s lv=%d rate=%.1f/min"), XeniaBase::Def(P->Type).Name, P->Level, XeniaBase::RateValue(P->Type, P->Level));
	return true;
}

bool AXeniaBase::TryCoreUp(AXeniaCharacter* By, FString& Msg)
{
	if (!bClaimed) { Msg = TEXT("Claim a plot first"); return false; }
	if (CoreTier >= XeniaBase::MaxTier) { Msg = TEXT("Core is maxed"); return false; }
	const int32 To = CoreTier + 1;
	if (XeniaBase::CorePair(To) && !PairPresent(Msg)) return false;
	int32 C[4]; XeniaBase::CoreCost(To, C);
	if (By && !By->CanAfford(C)) { Msg = FString::Printf(TEXT("Core tier %d needs %s"), To, *XeniaBase::CostText(C)); return false; }
	if (By) By->Spend(C);
	CoreTier = To;
	for (AXeniaPiece* P : Pieces) if (P) { if (P->Type == XeniaBase::P_Core) { P->Level = (uint8)To; P->BuildVisual(); } P->HP = P->MaxHP(); }   // a new tier toughens (and fixes) everything
	SaveNow();
	Msg = FString::Printf(TEXT("Core tier %d - the plot grew and new buildings unlocked"), To);
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("Base core reached tier %d"), To));
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase core tier=%d"), To);
	return true;
}

float AXeniaBase::Income(float PerTier[4]) const
{
	float V = 0.f;
	for (int32 t = 0; t < 4; ++t) PerTier[t] = 0.f;
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		if (!XeniaBase::IsProducer(It->Type)) continue;
		float R[4]; XeniaBase::Rate(It->Type, It->Level, R);
		for (int32 t = 0; t < 4; ++t) { PerTier[t] += R[t]; V += R[t] * Xenia::OreValue(t); }
	}
	return V;
}

FString AXeniaBase::NextGoal(const int32 Bank[4]) const
{
	if (!bClaimed) return FString();
	float Inc[4]; Income(Inc);
	// cheapest thing to reach: each producer's next level, or the next core tier
	FString Best; float BestMin = 1e9f;
	auto Consider = [&](const FString& Name, const int32 C[4])
	{
		float Mins = 0.f;
		for (int32 t = 0; t < 4; ++t)
		{
			const int32 Need = C[t] - Bank[t];
			if (Need <= 0) continue;
			Mins = Inc[t] > 0.f ? FMath::Max(Mins, Need / Inc[t]) : FMath::Max(Mins, 999.f);
		}
		if (Mins < BestMin) { BestMin = Mins; Best = Name; }
	};
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		if (!XeniaBase::IsProducer(It->Type) || It->Level >= XeniaBase::MaxLevel(It->Type)) continue;
		int32 C[4]; XeniaBase::UpgradeCost(It->Type, It->Level, C);
		Consider(FString::Printf(TEXT("%s Lv%d"), XeniaBase::Def(It->Type).Name, It->Level + 1), C);
	}
	if (CoreTier < XeniaBase::MaxTier) { int32 C[4]; XeniaBase::CoreCost(CoreTier + 1, C); Consider(FString::Printf(TEXT("Core tier %d"), CoreTier + 1), C); }
	if (Best.IsEmpty()) return FString();
	if (BestMin <= 0.f) return FString::Printf(TEXT("NEXT: %s - ready now (F at the base)"), *Best);
	if (BestMin >= 999.f) return FString::Printf(TEXT("NEXT: %s - mine the ore it needs"), *Best);
	return FString::Printf(TEXT("NEXT: %s in ~%d min"), *Best, FMath::Max(1, FMath::CeilToInt(BestMin)));
}

void AXeniaBase::SaveNow()
{
	if (!HasAuthority() || !bHostSave) return;
	FXeniaBaseSave& S = UXeniaSave::Get()->Base;
	S.bClaimed = bClaimed; S.Center = Center; S.CoreTier = CoreTier;
	S.Pieces.Reset();
	for (AXeniaPiece* P : Pieces)
	{
		if (!P || P->IsActorBeingDestroyed()) continue;
		FXeniaBasePiece D; D.Type = P->Type; D.X = P->CellX; D.Y = P->CellY; D.Rot = P->Rot; D.Level = P->Level; D.Stored = P->Stored; D.HP = P->HP;
		D.bFree = P->bFree; if (D.bFree) { D.Loc = P->GetActorLocation(); D.Yaw = P->GetActorRotation().Yaw; }
		S.Pieces.Add(D);
	}
	S.LastSeenUnix = FDateTime::UtcNow().ToUnixTimestamp();
	UXeniaSave::MarkDirty();
}

void AXeniaBase::Load()
{
	// the base lives in the host's profile; solo and co-op hosts load theirs
	bHostSave = true;
	const FXeniaBaseSave& S = UXeniaSave::Get()->Base;
	if (!S.bClaimed) { UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase load claimed=0")); return; }
	bClaimed = true; Center = S.Center; CoreTier = FMath::Clamp(S.CoreTier, 1, XeniaBase::MaxTier);
	// floors first so machines land on them
	TArray<FXeniaBasePiece> Sorted = S.Pieces;
	Sorted.StableSort([](const FXeniaBasePiece& A, const FXeniaBasePiece& B) { return (A.Type == XeniaBase::P_Floor) > (B.Type == XeniaBase::P_Floor); });
	for (const FXeniaBasePiece& D : Sorted) SpawnPiece(D);
	// production while away
	int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
	int32 Sim = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaOfflineSim="), Sim)) Now += Sim;   // test hook: pretend time passed
	const double Away = S.LastSeenUnix > 0 ? FMath::Clamp<double>(double(Now - S.LastSeenUnix), 0.0, XeniaBase::OfflineMaxSeconds) : 0.0;
	int32 Got[4] = { 0, 0, 0, 0 };
	if (Away > 60.0)
	{
		for (AXeniaPiece* P : Pieces)
		{
			if (!P || !XeniaBase::IsProducer(P->Type)) continue;
			float R[4]; XeniaBase::Rate(P->Type, P->Level, R);
			for (int32 t = 0; t < 4; ++t)
			{
				if (R[t] <= 0.f) continue;
				const float Before = P->Stored[t];
				P->Stored[t] = FMath::Min(P->Stored[t] + R[t] / 60.f * float(Away) * XeniaBase::OfflineRate, XeniaBase::Cap(P->Type, P->Level, t));
				Got[t] += FMath::FloorToInt(P->Stored[t] - Before);
			}
		}
		FString Parts;
		for (int32 t = 0; t < 4; ++t) if (Got[t] > 0) Parts += FString::Printf(TEXT("%s+%d %s"), Parts.IsEmpty() ? TEXT("") : TEXT(", "), Got[t], Xenia::OreName(t));
		if (!Parts.IsEmpty())
		{
			const int32 Mins = FMath::RoundToInt(Away / 60.0);
			OfflineReport = FString::Printf(TEXT("WHILE YOU WERE AWAY (%s): %s waiting at your base"), Mins >= 60 ? *FString::Printf(TEXT("%d h %d min"), Mins / 60, Mins % 60) : *FString::Printf(TEXT("%d min"), Mins), *Parts);
			OfflineReportUntil = GetWorld()->GetTimeSeconds() + 14.f;
		}
	}
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase load claimed=1 tier=%d pieces=%d away_s=%.0f offline=%d,%d,%d,%d"), CoreTier, Pieces.Num(), Away, Got[0], Got[1], Got[2], Got[3]);
}

void AXeniaBase::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!HasAuthority() || !bClaimed) return;
	TickPieceFire(Dt);
	if (bSupportDirty) { bSupportDirty = false; CheckPieceSupport(); }
	SaveT -= Dt;
	if (SaveT <= 0.f) { SaveT = 10.f; SaveNow(); }
	TickRaid(Dt);
}

// ------------------------------------------------------------------ damage and repair
int32 AXeniaBase::RepairAllCost() const
{
	float Missing = 0.f;
	for (const AXeniaPiece* P : Pieces) if (P && P->HP >= 0.f) Missing += FMath::Max(0.f, P->MaxHP() - P->HP);
	return FMath::CeilToInt(Missing / XeniaBase::RepairPerFe);
}

bool AXeniaBase::TryRepairAll(AXeniaCharacter* By, FString& Msg)
{
	const int32 Fe = RepairAllCost();
	if (Fe <= 0) { Msg = TEXT("Nothing needs repairing"); return false; }
	const int32 C[4] = { Fe, 0, 0, 0 };
	if (By && !By->CanAfford(C)) { Msg = FString::Printf(TEXT("Repairs need %d Ferrite (or hold the mining beam on a piece)"), Fe); return false; }
	if (By) By->Spend(C);
	for (AXeniaPiece* P : Pieces) if (P) { P->HP = P->MaxHP(); }
	SaveNow();
	Msg = FString::Printf(TEXT("Base repaired (%d Ferrite)"), Fe);
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase repair_all fe=%d"), Fe);
	return true;
}

// the mining beam on your own piece welds it back together, for Ferrite
void AXeniaBase::BeamRepair(AXeniaCharacter* By, AXeniaPiece* P, float Dt)
{
	if (!By || !P || P->HP < 0.f) return;
	const float Max = P->MaxHP();
	if (P->HP >= Max) return;
	const float Add = FMath::Min(XeniaBase::RepairRate * Dt, Max - P->HP);
	RepairAccum += Add;
	if (RepairAccum >= XeniaBase::RepairPerFe)
	{
		const int32 C[4] = { 1, 0, 0, 0 };
		if (!By->CanAfford(C)) { By->ClientBaseMsg(TEXT("Out of Ferrite for repairs"), false); return; }
		By->Spend(C);
		RepairAccum -= XeniaBase::RepairPerFe;
	}
	P->HP += Add;
	static float FxT = 0.f; FxT -= Dt;
	if (FxT <= 0.f) { FxT = 0.25f; P->MulticastHit(P->GetActorLocation() + FVector(0, 0, 140), true); }
	if (P->HP >= Max - 0.5f) { P->HP = Max; SaveNow(); UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase repaired type=%s"), XeniaBase::Def(P->Type).Name); }
}

void AXeniaBase::OnPieceBroken(AXeniaPiece* P)
{
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase broken type=%s cell=%d,%d"), XeniaBase::Def(P->Type).Name, P->CellX, P->CellY);
	if (RaidState == 2) ++RaidBroken;
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("Rattlers broke a %s"), XeniaBase::Def(P->Type).Name));
	BreakPiece(P, TEXT("broken"));
}

// the core can't be destroyed: when it drops, the raiders loot the buildings' stored ore and the raid is lost
void AXeniaBase::OnCoreDown()
{
	int32 Lost = 0;
	for (AXeniaPiece* P : Pieces) if (P) { for (float& V : P->Stored) { Lost += FMath::FloorToInt(V); V = 0.f; } if (P->Type == XeniaBase::P_Core) P->HP = P->MaxHP() * 0.3f; }
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaBase core_down lost=%d"), Lost);
	RaidStolen += Lost;
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("The core went down - Rattlers stole %d stored ore"), Lost));
	CoreDownRaid();
	SaveNow();
}


// ------------------------------------------------------------------ raids (Rattler night)
// A claimed base is raided every ~9 minutes of play: a 30 s warning (the sky darkens), then three waves from one or two
// directions. Raiders go for the nearest pieces - walls soak them up, turrets thin them out - and fight players who come
// close. Hold (kill them all, or outlast 3 minutes) for a payout; let the core drop and they loot the buildings' stores.
static float RaidNow(const UWorld* W) { const AGameStateBase* GS = W->GetGameState(); return GS ? GS->GetServerWorldTimeSeconds() : W->GetTimeSeconds(); }

int32 AXeniaBase::RaidHumans() const
{
	int32 N = 0;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (!It->bIsBot && It->IsPlayerControlled()) ++N;
	return N;
}

void AXeniaBase::StartRaidWarning(float Seconds)
{
	if (!HasAuthority() || !bClaimed || RaidState != 0) return;
	RaidState = 1; RaidAt = RaidNow(GetWorld()) + Seconds; RaidWave = 0; bRaidLost = false; Raiders.Reset();
	RaidBroken = 0; RaidStolen = 0;
	const int32 H = FMath::Max(1, RaidHumans());
	RaidWaves = CoreTier >= 3 || H >= 2 ? 3 : 2;
	if (RaidNum == 0 && CoreTier < 3) RaidWaves = 2;   // the very first night is a gentle one
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>())
	{
		GS->Banner = TEXT("RATTLER NIGHT - a horde is coming for your base"); GS->BannerUntil = GS->GetServerWorldTimeSeconds() + 6.f;
		GS->AddFeed(TEXT("A Rattler horde is gathering"));
	}
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaid warning in=%.0f waves=%d humans=%d tier=%d"), Seconds, RaidWaves, H, CoreTier);
}

void AXeniaBase::TickRaid(float Dt)
{
	const float Now = RaidNow(GetWorld());
	const float NightGoal = RaidState == 0 ? 0.f : 1.f;
	Night = FMath::FInterpConstantTo(Night, NightGoal, Dt, RaidState == 1 ? 1.f / 20.f : 1.f / 8.f);
	Raiders.RemoveAll([](const TWeakObjectPtr<AXeniaRattler>& R) { return !R.IsValid() || R->Health <= 0.f; });
	RaidLeft = Raiders.Num();
	if (RaidState == 0)
	{
		if (!bAutoRaids || CoreTier < 1) return;
		if (NextRaidAt <= 0.f) NextRaidAt = Now + 420.f;   // first one ~7 min in
		// always-on server with nobody online: the horde still comes, but only every 30-45 minutes
		if (Xenia::IsServerProcess() && RaidHumans() == 0 && NextRaidAt - Now < 1800.f && !bAwayGap) { NextRaidAt = Now + FMath::FRandRange(1800.f, 2700.f); bAwayGap = true; }
		if (RaidHumans() > 0 && bAwayGap) { bAwayGap = false; NextRaidAt = FMath::Min(NextRaidAt, Now + 420.f); }
		if (Now >= NextRaidAt) StartRaidWarning(30.f);
		return;
	}
	if (RaidState == 1)
	{
		if (Now < RaidAt) return;
		RaidState = 2; RaidAt = Now + 180.f; WaveT = 0.f; ++RaidNum;
		UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaid start num=%d"), RaidNum);
	}
	// attacking
	WaveT -= Dt;
	if (RaidWave < RaidWaves && WaveT <= 0.f && (RaidWave == 0 || Raiders.Num() <= 3 || WaveT < -25.f)) { SpawnWave(); WaveT = 0.f; }
	if (bRaidLost) { EndRaid(false); return; }
	if (RaidWave >= RaidWaves && Raiders.Num() == 0) { EndRaid(true); return; }
	// last few stragglers that stop making progress (no kills for 35 s) give up and slink off
	if (Raiders.Num() != QuietN) { QuietN = Raiders.Num(); QuietT = 0.f; } else QuietT += Dt;
	if (RaidWave >= RaidWaves && Raiders.Num() <= 8 && QuietT > 35.f) { UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaid stragglers fled n=%d"), Raiders.Num()); EndRaid(true); return; }
	if (Now >= RaidAt) EndRaid(true);   // they gave up: held
}

void AXeniaBase::SpawnWave()
{
	AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (!GM) return;
	++RaidWave;
	const int32 H = FMath::Max(1, RaidHumans());
	const bool bPair = H >= 2;
	// scaled for 1 or 2 players: more of them for a pair (and the co-op toughness scale on top)
	int32 N = FMath::RoundToInt((3.f + 1.5f * CoreTier + 0.5f * FMath::Min(RaidNum, 6) + RaidWave) * (bPair ? 1.6f : 1.f));
	if (RaidNum <= 1) N = FMath::RoundToInt(N * 0.7f);   // first night: fewer of them (a fresh base has 4 walls and a turret)
	N = FMath::Clamp(N, 3, 16);
	const float Scale = GM->RattlerScale();
	const float R0 = (XeniaBase::PlotHalf(CoreTier) + 9) * XeniaBase::Cell;
	const int32 Dirs = bPair || RaidWave >= 2 ? 2 : 1;
	const float A0 = FMath::FRand() * 2.f * PI;
	int32 Made = 0;
	for (int32 i = 0; i < N; ++i)
	{
		const float A = A0 + (i % Dirs) * PI * 0.8f + FMath::FRandRange(-0.35f, 0.35f);
		ERattlerKind K = (i % 3 == 2) ? ERattlerKind::Spitter : ERattlerKind::Biter;
		float Sc = Scale;
		if (i == 0 && RaidWave == RaidWaves && (CoreTier >= 3 || bPair)) { K = ERattlerKind::Alpha; Sc = Scale * 0.45f; }   // a raid Alpha (lighter than a camp boss)
		for (int32 Try = 0; Try < 6; ++Try)
		{
			const FVector2D XY = FVector2D(Center) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R0 + FMath::FRandRange(0.f, 900.f)) + FVector2D(FMath::FRandRange(-400.f, 400.f), FMath::FRandRange(-400.f, 400.f));
			FVector G; if (!GM->GroundAt(XY, G)) continue;
			if (XeniaCaves::Underground(GetWorld(), G + FVector(0, 0, 50))) continue;
			const FTransform T(FRotator(0, FMath::RadiansToDegrees(A) + 180.f, 0), G + FVector(0, 0, K == ERattlerKind::Alpha ? 160 : 80));
			AXeniaRattler* Rt = GetWorld()->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
			if (!Rt) continue;
			Rt->Setup(K, Sc, nullptr, -1);
			Rt->bRaid = true;
			Rt->FinishSpawning(T);
			if (Rt->IsPendingKillPending()) continue;
			if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(Rt->GetController())) AI->Home = Center;
			Raiders.Add(Rt); ++Made;
			break;
		}
	}
	RaidLeft = Raiders.Num();
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("Raid wave %d/%d: %d Rattlers"), RaidWave, RaidWaves, Made));
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaid wave=%d/%d spawned=%d want=%d humans=%d scale=%.2f"), RaidWave, RaidWaves, Made, N, H, Scale);
	RaidResupply();
}

void AXeniaBase::RaidResupply()
{
	// v0.13: defenders near the base get their guns topped up to half a starter supply at every raid wave
	if (!HasAuthority()) return;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bIsBot && !It->bDead && It->IsPlayerControlled() && FVector::Dist2D(It->GetActorLocation(), Center) < 8000.f) It->EnsureStarterAmmo(true, TEXT("raid"));
}

void AXeniaBase::CoreDownRaid() { if (RaidState == 2) bRaidLost = true; }

void AXeniaBase::EndRaid(bool bHeld)
{
	const int32 H = FMath::Max(1, RaidHumans());
	const bool bPair = H >= 2;
	FString Res;
	if (bHeld)
	{
		// payout for everyone in the game; a pair earns more each (and better guns)
		const float M = (1.f + 0.25f * FMath::Min(RaidNum - 1, 4)) * (bPair ? 1.5f : 1.f);
		const int32 Pay[4] = { FMath::RoundToInt((40 + 25 * CoreTier) * M), FMath::RoundToInt(10 * CoreTier * M), CoreTier >= 3 ? FMath::RoundToInt(6 * CoreTier * M) : 0, CoreTier >= 4 ? FMath::RoundToInt(3 * CoreTier * M) : 0 };
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (!It->bIsBot && It->IsPlayerControlled()) { for (int32 t = 0; t < 4; ++t) It->GrantOre(t, Pay[t]); It->TutEvent(4); }
		if (RaidHumans() > 0) AXeniaLootDrop::DropFor(GetWorld(), Center + FVector(0, -300, 150), bPair ? 2 : 1, bPair ? 2 : 1, bPair ? 1.f : 0.6f, TEXT("raid"));
		Res = FString::Printf(TEXT("RAID HELD!  +%s each%s"), *XeniaBase::CostText(Pay), bPair ? TEXT("  (pair bonus)") : TEXT(""));
	}
	else Res = TEXT("THE CORE FELL - the horde looted your buildings' stores");
	// survivors slink off
	for (const TWeakObjectPtr<AXeniaRattler>& R : Raiders) if (R.IsValid()) R->Destroy();
	Raiders.Reset(); RaidLeft = 0;
	RaidState = 0; RaidWave = 0;
	RaidResult = Res; RaidResultUntil = RaidNow(GetWorld()) + 8.f;
	NextRaidAt = RaidNow(GetWorld()) + FMath::FRandRange(480.f, 600.f);
	if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(bHeld ? TEXT("Raid held") : TEXT("Raid lost"));
	// v0.12 raid alerts: every raid is remembered for a day, so anyone who was away hears about it when they join
	if (UXeniaSave* Sv = UXeniaSave::Get())
	{
		FXeniaRaidNews N; N.Utc = FDateTime::UtcNow().ToUnixTimestamp(); N.Held = bHeld ? 1 : 0; N.Broken = RaidBroken; N.Stolen = RaidStolen;
		Sv->RaidNews.Add(N);
		const int64 Cut = N.Utc - 86400;
		Sv->RaidNews.RemoveAll([Cut](const FXeniaRaidNews& R) { return R.Utc < Cut; });
		while (Sv->RaidNews.Num() > 12) Sv->RaidNews.RemoveAt(0);
		UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaidNews held=%d broken=%d stolen=%d kept=%d"), N.Held, N.Broken, N.Stolen, Sv->RaidNews.Num());
	}
	if (Xenia::IsServerProcess() && RaidHumans() == 0)
	{
		bAwayGap = false;   // pick the next away gap fresh
	}
	SaveNow();
	UE_LOG(LogXeniaBase, Log, TEXT("XeniaRaid end held=%d num=%d humans=%d result=\"%s\""), bHeld ? 1 : 0, RaidNum, H, *Res);
}
