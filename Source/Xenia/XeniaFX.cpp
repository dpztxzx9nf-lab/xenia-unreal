#include "XeniaFX.h"
#include "XeniaAssetHub.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

AXeniaFX::AXeniaFX()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCanEverAffectNavigation(false);
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetMobility(EComponentMobility::Movable);
}

UMaterialInstanceDynamic* AXeniaFX::Glow(UObject* Outer, const FLinearColor& C, float Strength)
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(Outer);
	if (!Hub || !Hub->GlowMat) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hub->GlowMat, Outer);
	M->SetVectorParameterValue(TEXT("Color"), C * Strength);
	return M;
}

void AXeniaFX::Tracer(UWorld* W, const FVector& A, const FVector& B, const FLinearColor& C, float Thick, float Life)
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(W);
	if (!W || !Hub) return;
	const FVector D = B - A;
	const float Len = D.Size();
	if (Len < 1.f) return;
	FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaFX* F = W->SpawnActor<AXeniaFX>((A + B) * 0.5f, FRotationMatrix::MakeFromZ(D).Rotator(), P);
	if (!F) return;
	F->Mesh->SetStaticMesh(Hub->Cylinder);
	F->Mesh->SetMaterial(0, Glow(F, C, 3.f));
	F->StartScale = FVector(Thick / 100.f, Thick / 100.f, Len / 100.f);
	F->SetActorScale3D(F->StartScale);
	F->Life = Life; F->bTracer = true;
}

void AXeniaFX::Burst(UWorld* W, const FVector& At, const FLinearColor& C, float Size, float Life, int32 Count)
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(W);
	if (!W || !Hub) return;
	for (int32 i = 0; i < Count; ++i)
	{
		FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaFX* F = W->SpawnActor<AXeniaFX>(At, FRotator(FMath::FRand() * 360, FMath::FRand() * 360, 0), P);
		if (!F) continue;
		F->Mesh->SetStaticMesh(i == 0 ? Hub->Sphere : Hub->Cube);
		F->Mesh->SetMaterial(0, Glow(F, C, 2.f));
		// the core sphere is unlit, so a big one reads as a flat coloured disc: keep it small, let the fragments carry the size
		const float S = (i == 0 ? FMath::Min(Size, 45.f) : Size * FMath::FRandRange(0.15f, 0.35f)) / 100.f;
		F->StartScale = FVector(S);
		F->SetActorScale3D(F->StartScale);
		F->Life = Life * (i == 0 ? 1.f : FMath::FRandRange(1.2f, 2.f));
		if (i > 0) F->Vel = FMath::VRand() * FMath::FRandRange(250.f, 600.f) + FVector(0, 0, 300);
	}
}

void AXeniaFX::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	const float T = FMath::Clamp(Age / Life, 0.f, 1.f);
	if (bTracer)
	{
		SetActorScale3D(FVector(StartScale.X * (1.f - T), StartScale.Y * (1.f - T), StartScale.Z));
	}
	else
	{
		Vel.Z -= 980.f * Dt;
		AddActorWorldOffset(Vel * Dt);
		const float K = Vel.IsNearlyZero() ? (1.f + T * 0.8f) * (1.f - T * T) : (1.f - T);
		SetActorScale3D(StartScale * FMath::Max(K, 0.01f));
	}
	if (Age >= Life) Destroy();
}
