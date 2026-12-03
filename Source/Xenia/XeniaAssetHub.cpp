#include "XeniaAssetHub.h"
#include "XeniaSettings.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

AXeniaAssetHub* AXeniaAssetHub::Get(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	static TWeakObjectPtr<AXeniaAssetHub> Cached;
	if (Cached.IsValid() && Cached->GetWorld() == W) return Cached.Get();
	if (TActorIterator<AXeniaAssetHub> It(W); It) { Cached = *It; return *It; }
	return nullptr;
}

USoundBase* AXeniaAssetHub::Pick(const TArray<TObjectPtr<USoundBase>>& A)
{
	return A.Num() ? A[FMath::RandRange(0, A.Num() - 1)].Get() : nullptr;
}

void AXeniaAssetHub::Play(const UObject* Ctx, USoundBase* S, const FVector& Loc, float Vol, float Jitter)
{
	AXeniaAssetHub* H = Get(Ctx);
	if (!S || !H) return;
	if (!H->Atten)
	{
		H->Atten = NewObject<USoundAttenuation>(H);
		FSoundAttenuationSettings& A = H->Atten->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(500.f, 0, 0);
		A.FalloffDistance = 5000.f;
	}
	UGameplayStatics::PlaySoundAtLocation(H, S, Loc, Vol * XeniaSettings::VolSfx(), FMath::FRandRange(1.f - Jitter, 1.f + Jitter), 0.f, H->Atten);
}
