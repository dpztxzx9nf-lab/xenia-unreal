#include "XeniaOreNode.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
#include "XeniaTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AXeniaOreNode::AXeniaOreNode()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetUpdateFrequency(10.f);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Rock = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rock"));
	Rock->SetupAttachment(Root);
	Tags.Add(TEXT("Xenia"));
}

void AXeniaOreNode::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) { MaxHealth = Xenia::OreNodeHealth(Tier); Health = MaxHealth; }
	else MaxHealth = Xenia::OreNodeHealth(Tier);
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	FRandomStream R(Seed);
	UMaterialInterface* Base = Hub->RockMat ? Hub->RockMat.Get() : Hub->ColorMat.Get();
	UMaterialInstanceDynamic* RockMID = UMaterialInstanceDynamic::Create(Base, this);
	RockMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.3f, 0.11f, 0.06f));   // v0.14 warm rock
	RockMID->SetVectorParameterValue(TEXT("Color2"), FLinearColor(0.7f, 0.33f, 0.16f));
	const bool bProc = Hub->Rocks.Num() > 0;
	Rock->SetStaticMesh(bProc ? Hub->Rocks[R.RandRange(0, Hub->Rocks.Num() - 1)].Get() : Hub->Sphere.Get());
	Rock->SetMaterial(0, RockMID);
	const float RS = Tier > 0 ? 0.72f : 1.f;   // cave nodes are smaller (tunnels are tight)
	Rock->SetRelativeScale3D((bProc ? FVector(1.5f, 1.5f, 1.4f) : FVector(3.2f, 2.8f, 1.7f)) * RS);
	Rock->SetRelativeLocation(FVector(0, 0, bProc ? 25 : 40));
	Rock->SetRelativeRotation(FRotator(0, R.FRandRange(0, 360), 0));
	CrystalMat = AXeniaFX::Glow(this, Tint, 1.4f);
	UStaticMesh* CM = Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get();
	for (int32 i = 0; i < 8; ++i)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Crystal%d"), i));
		C->SetCanEverAffectNavigation(false); // crystals shrink/regrow; keep them from dirtying the navmesh
		C->SetupAttachment(Root);
		C->SetStaticMesh(CM);
		C->SetMaterial(0, CrystalMat);
		const float A = i * 45.f + R.FRandRange(-15, 15);
		const float Rad = i == 0 ? 0.f : R.FRandRange(25.f, 70.f);
		C->SetRelativeLocation(FRotator(0, A, 0).Vector() * Rad + FVector(0, 0, 45));
		const float Tilt = i == 0 ? R.FRandRange(-8, 8) : R.FRandRange(20, 50);
		// lean outward from the cluster center
		C->SetRelativeRotation(FRotationMatrix::MakeFromZ(FVector(0, 0, 1) + FRotator(0, A, 0).Vector() * FMath::Tan(FMath::DegreesToRadians(Tilt))).Rotator());
		const float S = i == 0 ? 1.9f : R.FRandRange(0.9f, 1.5f);
		const FVector Sc(S, S, S * (i == 0 ? 1.35f : R.FRandRange(0.7f, 1.1f)));
		C->SetRelativeScale3D(Sc);
		C->SetCastShadow(false);
		C->RegisterComponent();
		Crystals.Add(C);
		BaseScale.Add(Sc);
	}
	Glow = NewObject<UPointLightComponent>(this, TEXT("OreLight"));
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(0, 0, 150));
	Glow->SetLightColor(Tint);
	Glow->SetIntensity(9000.f);
	Glow->SetAttenuationRadius(700.f);
	Glow->SetCastShadows(false);
	Glow->RegisterComponent();
	OnRep_Depleted(); // late joiners
}

void AXeniaOreNode::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaOreNode, Tint);
	DOREPLIFETIME(AXeniaOreNode, Seed);
	DOREPLIFETIME(AXeniaOreNode, Tier);
	DOREPLIFETIME(AXeniaOreNode, Health);
	DOREPLIFETIME(AXeniaOreNode, bDepleted);
}

float AXeniaOreNode::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || bDepleted) return 0.f;
	Health -= Amount;
	Bank += Amount;
	AXeniaCharacter* P = Cast<AXeniaCharacter>(Causer);
	int32 Gain = 0;
	while (Bank >= 25.f) { Bank -= 25.f; ++Gain; }
	if (HitSndT <= 0.f) { MulticastHit(); HitSndT = 0.11f; }
	if (Health <= 0.f)
	{
		Gain += 3; // bonus for cracking the node
		bDepleted = true;
		RegrowT = 25.f;
		MulticastCrack();
		OnRep_Depleted();
	}
	if (Gain > 0 && P) P->AddOre(Gain, Tier);
	return Amount;
}

void AXeniaOreNode::MulticastHit_Implementation()
{
	Flash = 0.06f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
		AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->OreHitSounds), GetActorLocation() + FVector(0, 0, 100), 0.55f, 0.12f);
}

void AXeniaOreNode::MulticastCrack_Implementation()
{
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->OreCrack, GetActorLocation() + FVector(0, 0, 100), 1.f);
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 90), Tint, 170.f, 0.4f, 12);
}

void AXeniaOreNode::OnRep_Depleted()
{
	for (UStaticMeshComponent* C : Crystals) C->SetVisibility(!bDepleted);
	if (Glow) Glow->SetVisibility(!bDepleted);
}

void AXeniaOreNode::Tick(float Dt)
{
	Super::Tick(Dt);
	Flash -= Dt; HitSndT -= Dt;
	if (bDepleted)
	{
		if (HasAuthority())
		{
			RegrowT -= Dt;
			if (RegrowT <= 0.f) { bDepleted = false; Health = MaxHealth; Bank = 0.f; OnRep_Depleted(); }
		}
		return;
	}
	const float Frac = FMath::Clamp(Health / MaxHealth, 0.f, 1.f);
	const float Pulse = 1.f + 0.06f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.5f + GetUniqueID());
	for (int32 i = 0; i < Crystals.Num(); ++i)
		Crystals[i]->SetRelativeScale3D(BaseScale[i] * (0.45f + 0.55f * Frac) * Pulse);
	if (CrystalMat) CrystalMat->SetVectorParameterValue(TEXT("Color"), Tint * (Flash > 0.f ? 6.f : 1.4f * Pulse));
	if (Glow) Glow->SetIntensity((Flash > 0.f ? 20000.f : 9000.f) * (0.5f + 0.5f * Frac));
}
