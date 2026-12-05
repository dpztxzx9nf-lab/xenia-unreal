#include "XeniaPhysics.h"
#include "XeniaCharacter.h"
#include "XeniaPlanet.h"
#include "XeniaVoxels.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaTypes.h"
#include "XeniaItems.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPhys, Log, All);

namespace
{
	int32 GDebrisSpawnedThisSec = 0;
	double GDebrisSpawnEpoch = -1.0;
}

FVector XeniaPhysics::PlanetCenter(const UWorld* W)
{
	if (const AXeniaPlanet* P = AXeniaPlanet::Get(W)) return P->PlanetCenter();
	return FVector(0.f, 0.f, -AXeniaPlanet::RadiusCm);
}

FVector XeniaPhysics::GravityDir(const UWorld* W, const FVector& Loc)
{
	const FVector D = PlanetCenter(W) - Loc;
	return D.GetSafeNormal();
}

void XeniaPhysics::ApplyPawnGravity(ACharacter* Who)
{
	if (!Who) return;
	UCharacterMovementComponent* M = Who->GetCharacterMovement();
	if (!M) return;
	M->SetGravityDirection(GravityDir(Who->GetWorld(), Who->GetActorLocation()));
}

void XeniaPhysics::ApplyBodyForces(UPrimitiveComponent* Body, const FVector& Loc, float Radius, float Dt, float Density)
{
	// a sleeping body costs nothing (forces would wake it every frame)
	if (!Body || !Body->IsSimulatingPhysics() || !Body->RigidBodyIsAwake()) return;
	const UWorld* W = Body->GetWorld();
	const FVector G = GravityDir(W, Loc);
	// Chaos: engine world gravity is Z-down; we drive planet-center gravity ourselves
	if (Body->IsGravityEnabled()) Body->SetEnableGravity(false);
	// gravity and lift are accelerations held over the whole frame (physics substeps keep them in real time, see
	// DefaultEngine.ini); water drag is a velocity change for this frame's time, capped so it can never reverse the motion
	Dt = FMath::Clamp(Dt, 0.f, 0.25f);
	Body->AddForce(G * GravityCm, NAME_None, true);

	const AXeniaPlanet* Planet = AXeniaPlanet::Get(W);
	if (!Planet) return;
	const float Depth = Planet->WaterDepthAt(Loc);
	if (Depth <= 0.f) return;
	const float Imm = FMath::Clamp(Depth / FMath::Max(20.f, Radius * 2.f), 0.f, 1.f);
	// Archimedes: buoyant acceleration = g * (water density / body density) * how much is under water.
	// Stone (2.6) and ore sink at real speed, wood (0.55) bobs up. Water drag scales with the body (accel, not force).
	const float Lift = 1.f / FMath::Max(0.1f, Density);
	Body->AddForce((-G) * (GravityCm * Lift * Imm), NAME_None, true);
	const FVector V = Body->GetPhysicsLinearVelocity();
	const FVector Wang = Body->GetPhysicsAngularVelocityInDegrees();
	Body->AddImpulse(-V * FMath::Min(1.f, 2.2f * Imm / FMath::Sqrt(FMath::Max(0.1f, Density)) * Dt), NAME_None, true);
	Body->AddAngularImpulseInDegrees(-Wang * FMath::Min(1.f, 3.f * Imm * Dt), NAME_None, true);
}

namespace XeniaPhysics
{
	// real-world values: density g/cm^3, dynamic and static friction, restitution
	static const FMatProps GProps[NumPhysMats] = {
		{ TEXT("Dirt"),    1.5f,  0.80f, 0.90f, 0.05f },
		{ TEXT("Stone"),   2.6f,  0.70f, 0.80f, 0.20f },
		{ TEXT("Ore"),     5.0f,  0.65f, 0.75f, 0.15f },
		{ TEXT("Metal"),   7.85f, 0.45f, 0.60f, 0.30f },
		{ TEXT("Wood"),    0.55f, 0.50f, 0.60f, 0.35f },
		{ TEXT("Glass"),   2.5f,  0.40f, 0.60f, 0.45f },
		{ TEXT("Crystal"), 2.65f, 0.45f, 0.55f, 0.40f },
	};
	const FMatProps& Props(int32 M) { return GProps[FMath::Clamp(M, 0, NumPhysMats - 1)]; }

	UPhysicalMaterial* PhysMat(int32 M)
	{
		static UPhysicalMaterial* Cache[NumPhysMats] = {};
		M = FMath::Clamp(M, 0, NumPhysMats - 1);
		if (!Cache[M])
		{
			const FMatProps& P = Props(M);
			UPhysicalMaterial* PM = NewObject<UPhysicalMaterial>(GetTransientPackage(), *FString::Printf(TEXT("XeniaPM_%s"), P.Name));
			PM->Friction = P.Friction;
			PM->StaticFriction = P.StaticFriction;
			PM->Restitution = P.Restitution;
			PM->Density = P.Density;
			PM->bOverrideFrictionCombineMode = true;
			PM->FrictionCombineMode = EFrictionCombineMode::Average;
			PM->bOverrideRestitutionCombineMode = true;
			PM->RestitutionCombineMode = EFrictionCombineMode::Average;
			PM->AddToRoot();
			Cache[M] = PM;
		}
		return Cache[M];
	}

	int32 PhysMatOfVoxel(uint8 V)
	{
		switch (V)
		{
		case AXeniaVoxelField::Dirt: return PM_Dirt;
		case AXeniaVoxelField::Stone: return PM_Stone;
		case AXeniaVoxelField::Ferrite: return PM_Ore;      // iron ore, ~5 g/cm^3
		case AXeniaVoxelField::Cobaltine: return PM_Metal;  // dense metallic ore
		case AXeniaVoxelField::Emberite: return PM_Ore;
		case AXeniaVoxelField::Voidstone: return PM_Crystal;
		default: return PM_Stone;
		}
	}

	float ApplyMaterial(UPrimitiveComponent* Body, int32 M, float VolumeCm3)
	{
		if (!Body) return 0.f;
		const FMatProps& P = Props(M);
		Body->SetPhysMaterialOverride(PhysMat(M));
		const float Kg = FMath::Max(0.5f, P.Density * VolumeCm3 / 1000.f);
		Body->SetMassOverrideInKg(NAME_None, Kg, true);
		Body->SetLinearDamping(0.01f);    // air only: no artificial float
		Body->SetAngularDamping(0.05f);
		if (UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(Body)) SM->SetUseCCD(true);
		return Kg;
	}
}

AXeniaDebris::AXeniaDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = false;
	NetUpdateFrequency = 10.f;
	MinNetUpdateFrequency = 2.f;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionObjectType(ECC_PhysicsBody);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap); // don't shove the player around
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetNotifyRigidBodyCollision(false);
	Mesh->SetIsReplicated(true);
}

void AXeniaDebris::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaDebris, Mat);
}

int32 AXeniaDebris::LiveCount(const UWorld* W)
{
	int32 N = 0;
	if (!W) return 0;
	for (TActorIterator<AXeniaDebris> It(W); It; ++It) ++N;
	return N;
}

void AXeniaDebris::OnRep_Mat() { ApplyLook(); }

void AXeniaDebris::ApplyLook()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || !Mesh) return;
	if (Hub->Cube) Mesh->SetStaticMesh(Hub->Cube.Get());
	const FLinearColor C = AXeniaVoxelField::VoxelColor(Mat);
	UMaterialInterface* Base = Hub->ColorMat ? Hub->ColorMat.Get() : Hub->RockMat.Get();
	if (Mat >= AXeniaVoxelField::Ferrite && Hub->GlowMat) Base = Hub->GlowMat.Get();
	if (Base)
	{
		UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Base, this);
		MI->SetVectorParameterValue(TEXT("Color"), C);
		MI->SetVectorParameterValue(TEXT("Color2"), C * 0.7f);
		Mesh->SetMaterial(0, MI);
	}
	const float S = (Mat >= AXeniaVoxelField::Stone) ? 0.55f : 0.45f;
	Mesh->SetWorldScale3D(FVector(S));
}

void AXeniaDebris::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	if (Mesh && HasAuthority()) ApplyPhysics();
}

void AXeniaDebris::ApplyPhysics()
{
	if (!Mesh) return;
	Mesh->SetSimulatePhysics(true);
	Mesh->SetEnableGravity(false);
	const int32 PM = XeniaPhysics::PhysMatOfVoxel(Mat);
	Density = XeniaPhysics::Props(PM).Density;
	const float Side = 100.f * Mesh->GetComponentScale().X;   // engine cube is 100 cm
	MassKg = XeniaPhysics::ApplyMaterial(Mesh, PM, Side * Side * Side);
}

void AXeniaDebris::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!HasAuthority()) return;
	Life -= Dt;
	if (Life <= 0.f || (Mesh && Mesh->GetComponentLocation().Z < -8000.f))
	{
		Destroy();
		return;
	}
	if (IsPickup() && Mesh && Life < 89.f)   // a second of grace so the burst can scatter first
	{
		const FVector Loc = Mesh->GetComponentLocation();
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		{
			AXeniaCharacter* P = *It;
			if (P->bDead || P->bIsBot || !P->IsPlayerControlled() || P->Vehicle) continue;
			if (FVector::DistSquared(P->GetActorLocation(), Loc) > 160.f * 160.f) continue;
			if (YieldItem) P->AddGathered(YieldItem, 1, TEXT("chunk"));
			else P->AddOre(1, YieldTier);
			UE_LOG(LogXeniaPhys, Log, TEXT("XeniaDebris pickup item=%d tier=%d by=%s"), YieldItem, YieldTier, *P->DisplayName());
			Destroy();
			return;
		}
	}
	if (Mesh && Mesh->IsSimulatingPhysics() && Mesh->RigidBodyIsAwake())
	{
		const FVector Loc = Mesh->GetComponentLocation();
		XeniaPhysics::ApplyBodyForces(Mesh, Loc, 30.f, Dt, Density);
		const FVector V = Mesh->GetPhysicsLinearVelocity();
		if (V.SizeSquared() < 40.f * 40.f && Life < XeniaPhysics::DebrisLife - 2.f)
			Mesh->PutRigidBodyToSleep();
	}
}

void AXeniaDebris::MakePickup(int32 Tier) { YieldTier = Tier; Life = 90.f; }

void AXeniaDebris::MakePickupMat(uint8 InMat)
{
	const XeniaMatter::FInfo& I = XeniaMatter::Info(InMat);
	YieldItem = I.YieldItem;
	YieldTier = I.OreTier;
	Life = 90.f;
}

AXeniaDebris* AXeniaDebris::SpawnChunk(UWorld* W, const FVector& At, uint8 Mat, const FVector& Impulse)
{
	if (!W || !W->GetAuthGameMode()) return nullptr;
	const double Now = W->GetTimeSeconds();
	if (GDebrisSpawnEpoch < 0.0 || Now - GDebrisSpawnEpoch >= 1.0) { GDebrisSpawnEpoch = Now; GDebrisSpawnedThisSec = 0; }
	if (GDebrisSpawnedThisSec >= XeniaPhysics::MaxSpawnPerSec) return nullptr;
	// evict the oldest if we're at the cap
	if (LiveCount(W) >= XeniaPhysics::MaxDebris)
	{
		AXeniaDebris* Oldest = nullptr; float Worst = 1e9f;
		for (TActorIterator<AXeniaDebris> It(W); It; ++It)
			if (It->Life < Worst) { Worst = It->Life; Oldest = *It; }
		if (Oldest) Oldest->Destroy();
		else return nullptr;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaDebris* D = W->SpawnActor<AXeniaDebris>(AXeniaDebris::StaticClass(), At + FVector(0, 0, 20.f), FRotator::ZeroRotator, SP);
	if (!D) return nullptr;
	D->Mat = Mat;
	D->ApplyLook();
	if (D->Mesh)
	{
		D->ApplyPhysics();   // BeginPlay ran before Mat was set: re-apply the right material and mass
		D->Mesh->AddImpulse(Impulse, NAME_None, true);
	}
	++GDebrisSpawnedThisSec;
	return D;
}
