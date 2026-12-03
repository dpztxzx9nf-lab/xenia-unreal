#include "XeniaVoxels.h"
#include "XeniaMatter.h"
#include "XeniaObjects.h"
#include "XeniaBase.h"
#include "XeniaFX.h"
#include "XeniaAssetHub.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

// v0.22: fire you can see. The server collects every burning cell, world object and base piece into a short list of
// fire points; every machine draws flickering flames, a warm light and smoke there.

void AXeniaVoxelField::GatherFire(float Dt)
{
	GatherT -= Dt;
	if (GatherT > 0.f) return;
	GatherT = 0.3f;
	TArray<FVector> Raw;
	for (const auto& B : Burning) Raw.Add(CellCenter(B.Key) + FVector(0, 0, CellCm * 0.3f));
	if (UXeniaObjects* O = UXeniaObjects::Get(this)) O->BurningPoints(Raw);
	if (AXeniaBase* Bs = AXeniaBase::Get(GetWorld())) Bs->BurningPoints(Raw);
	TSet<FIntVector> Seen;
	TArray<FVector_NetQuantize> Pts;
	for (const FVector& P : Raw)
	{
		const FIntVector K(FMath::FloorToInt(P.X / 110.f), FMath::FloorToInt(P.Y / 110.f), FMath::FloorToInt(P.Z / 110.f));
		if (Seen.Contains(K)) continue;
		Seen.Add(K);
		Pts.Add(P);
		if (Pts.Num() >= 96) break;
	}
	bool bSame = Pts.Num() == FirePts.Num();
	for (int32 i = 0; bSame && i < Pts.Num(); ++i) bSame = FVector::DistSquared(Pts[i], FirePts[i]) < 1.f;
	if (!bSame) FirePts = Pts;
}

void AXeniaVoxelField::TickFireVisual(float Dt)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	static constexpr int32 MaxPts = 40;
	if (FirePts.Num() == 0 && FlameParts.Num() == 0) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (FlameParts.Num() == 0)
	{
		if (!Hub || !Hub->Cone) return;
		// modest glow strengths: brighter ones tone-map to pale yellow and the fire stops reading as fire
		UMaterialInstanceDynamic* Outer = AXeniaFX::Glow(this, FLinearColor(1.f, 0.2f, 0.02f), 1.6f);
		UMaterialInstanceDynamic* Mid = AXeniaFX::Glow(this, FLinearColor(1.f, 0.42f, 0.04f), 1.9f);
		UMaterialInstanceDynamic* Core = AXeniaFX::Glow(this, FLinearColor(1.f, 0.75f, 0.25f), 2.4f);
		for (int32 i = 0; i < MaxPts * 3; ++i)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Flame%d"), i));
			C->SetStaticMesh(Hub->Cone);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(RootComponent);
			C->SetAbsolute(true, true, true);
			C->SetVisibility(false);
			C->RegisterComponent();
			if (UMaterialInstanceDynamic* M = (i % 3 == 2) ? Core : (i % 3 == 1 ? Mid : Outer)) C->SetMaterial(0, M);
			FlameParts.Add(C);
		}
		for (int32 i = 0; i < 6; ++i)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("FireLight%d"), i));
			L->SetupAttachment(RootComponent);
			L->SetAbsolute(true, true, true);
			L->SetCastShadows(false);
			L->SetLightColor(FLinearColor(1.f, 0.5f, 0.18f));
			L->SetAttenuationRadius(900.f);
			L->SetIntensity(0.f);
			L->RegisterComponent();
			FireLights.Add(L);
		}
	}
	FlickT += Dt;
	const int32 N = FMath::Min(FirePts.Num(), MaxPts);
	for (int32 i = 0; i < MaxPts; ++i)
	{
		const bool bOn = i < N;
		for (int32 k = 0; k < 3; ++k)
		{
			UStaticMeshComponent* C = FlameParts.IsValidIndex(i * 3 + k) ? FlameParts[i * 3 + k] : nullptr;
			if (!C) continue;
			if (!bOn) { if (C->IsVisible()) C->SetVisibility(false); continue; }
			const FVector P = FirePts[i];
			const float Ph = i * 1.7f;
			FTransform T;
			if (k < 2)
			{
				const float F = 0.75f + 0.25f * FMath::Sin(FlickT * (9.f + 3.f * k) + Ph + k);
				const FVector Off(FMath::Sin(Ph + k * 2.1f) * 22.f, FMath::Cos(Ph * 1.3f + k) * 22.f, 0.f);
				const FVector S(0.85f - 0.2f * k, 0.85f - 0.2f * k, (1.9f - 0.45f * k) * F);
				T = FTransform(FRotator(FMath::Sin(FlickT * 5.f + Ph) * 6.f, FlickT * 40.f + Ph * 30.f, 0), P + Off + FVector(0, 0, 50.f * S.Z), S);
			}
			else
			{
				const float Fi = 0.7f + 0.3f * FMath::Sin(FlickT * 13.f + Ph * 2.f);
				T = FTransform(FRotator::ZeroRotator, P + FVector(0, 0, 30.f * Fi), FVector(0.42f, 0.42f, 0.9f * Fi));
			}
			C->SetWorldTransform(T);
			if (!C->IsVisible()) C->SetVisibility(true);
		}
	}
	for (int32 i = 0; i < FireLights.Num(); ++i)
	{
		UPointLightComponent* L = FireLights[i];
		if (!L) continue;
		if (i < N)
		{
			const int32 Pick = (N <= FireLights.Num()) ? i : (i * N) / FireLights.Num();
			L->SetWorldLocation(FVector(FirePts[Pick]) + FVector(0, 0, 90));
			L->SetIntensity(5200.f + 1800.f * FMath::Sin(FlickT * 11.f + i * 2.3f));
		}
		else L->SetIntensity(0.f);
	}
	// a few dark embers drift up off the fire
	SmokeT -= Dt;
	if (N > 0 && SmokeT <= 0.f)
	{
		SmokeT = FMath::Max(0.15f, 0.6f / FMath::Sqrt((float)N));
		const FVector P = FirePts[FMath::RandRange(0, N - 1)];
		AXeniaFX::Burst(GetWorld(), P + FVector(0, 0, 120), FLinearColor(1.f, 0.45f, 0.1f), 22.f, 0.7f, 3);
	}
}

void AXeniaVoxelField::MulticastSplash_Implementation(FVector_NetQuantize At)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	AXeniaFX::Burst(GetWorld(), At + FVector(0, 0, 40), FLinearColor(0.35f, 0.7f, 1.f), 45.f, 0.6f, 14);
	AXeniaFX::Burst(GetWorld(), At + FVector(0, 0, 20), FLinearColor(0.55f, 0.85f, 1.f), 35.f, 0.4f, 8);
}
