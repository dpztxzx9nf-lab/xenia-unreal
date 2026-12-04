#include "XeniaVoxels.h"
#include "XeniaFeel.h"
#include "XeniaMatter.h"
#include "XeniaObjects.h"
#include "XeniaBase.h"
#include "XeniaFX.h"
#include "XeniaAssetHub.h"
#include "XeniaWeather.h"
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
	// v0.23: real-looking fire. Per burning point: three soft additive flame blobs that rise, shrink and fade in a
	// loop (licking flames), two smoke puffs that climb, grow and thin out, plus the ember sparks below.
	static constexpr int32 PerPt = 5;
	if (FlameParts.Num() == 0)
	{
		if (!Hub || !Hub->Sphere) return;
		UMaterialInterface* FlameBase = XeniaFeel::LookMat(TEXT("M_XFlame"));
		UMaterialInterface* SmokeBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Xenia/Materials/M_XSmoke.M_XSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		for (int32 i = 0; i < MaxPts * PerPt; ++i)
		{
			const int32 k = i % PerPt;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Flame%d"), i));
			C->SetStaticMesh(Hub->Sphere);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(RootComponent);
			C->SetAbsolute(true, true, true);
			C->SetVisibility(false);
			C->RegisterComponent();
			UMaterialInstanceDynamic* M = nullptr;
			if (k < 3)
			{
				const FLinearColor Cc = k == 0 ? FLinearColor(1.f, 0.22f, 0.03f) : (k == 1 ? FLinearColor(1.f, 0.4f, 0.06f) : FLinearColor(1.f, 0.62f, 0.18f));
				if (FlameBase) { M = UMaterialInstanceDynamic::Create(FlameBase, this); M->SetVectorParameterValue(TEXT("Color"), Cc); M->SetScalarParameterValue(TEXT("Glow"), 0.85f + 0.3f * k); }   // v0.23b: three additive blobs stack; keep them orange, not white
				else M = AXeniaFX::Glow(this, Cc, 1.6f + 0.4f * k);
			}
			else if (SmokeBase)
			{
				M = UMaterialInstanceDynamic::Create(SmokeBase, this);
				M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.09f, 0.085f, 0.08f));
				M->SetScalarParameterValue(TEXT("Opacity"), 0.f);
			}
			if (M) C->SetMaterial(0, M);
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
		for (int32 k = 0; k < PerPt; ++k)
		{
			UStaticMeshComponent* C = FlameParts.IsValidIndex(i * PerPt + k) ? FlameParts[i * PerPt + k] : nullptr;
			if (!C) continue;
			if (!bOn) { if (C->IsVisible()) C->SetVisibility(false); continue; }
			const FVector P = FirePts[i];
			const float Ph = i * 1.7f + k * 0.37f;
			FTransform T;
			if (k < 3)
			{
				// one blob's life: born wide at the base, rises ~1 m, narrows and fades; three out of step
				const float U = FMath::Frac(FlickT * (1.25f + 0.15f * k) + Ph * 0.31f + k / 3.f);
				const float Life = FMath::Sin(U * PI);
				const float W = (0.75f - 0.15f * k) * (1.f - 0.55f * U) * (0.6f + 0.4f * Life);
				const float H = (0.9f - 0.1f * k) * (0.5f + 0.7f * Life);
				const FVector Off(FMath::Sin(FlickT * 3.1f + Ph) * 12.f * U, FMath::Cos(FlickT * 2.7f + Ph) * 12.f * U, 25.f + U * (95.f - 15.f * k));
				T = FTransform(FRotator::ZeroRotator, P + Off, FVector(W, W, H));
			}
			else
			{
				const float U = FMath::Frac(FlickT * 0.32f + Ph * 0.21f + (k - 3) * 0.5f);
				const float Sz = 0.7f + 2.2f * U;
				const FVector Wd = XeniaWeather::Wind(GetWorld()) * (U * 0.35f);
				const FVector Off(FMath::Sin(Ph + U * 2.f) * 40.f * U + Wd.X, FMath::Cos(Ph * 1.3f) * 40.f * U + Wd.Y, 150.f + U * 420.f);
				T = FTransform(FRotator::ZeroRotator, P + Off, FVector(Sz, Sz, Sz * 0.8f));
				if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)))
					M->SetScalarParameterValue(TEXT("Opacity"), 0.45f * FMath::Sin(U * PI) * (1.f - 0.5f * U));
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
	// glowing embers drift up off the fire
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
