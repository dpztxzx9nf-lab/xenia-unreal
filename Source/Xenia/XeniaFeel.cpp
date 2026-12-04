#include "XeniaFeel.h"
#include "XeniaFX.h"
#include "XeniaSettings.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Engine/Font.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/SkyAtmosphere.h"
#include "Engine/VolumetricCloud.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "XeniaAssetHub.h"
#include "XeniaPlanet.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Styling/CoreStyle.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaFeel, Log, All);

namespace
{
	FString FontPath(bool bBold) { return FPaths::ProjectContentDir() / (bBold ? TEXT("Slate/Fonts/Rajdhani-Bold.ttf") : TEXT("Slate/Fonts/Rajdhani-SemiBold.ttf")); }
	bool FontOk()
	{
		static int32 Ok = -1;
		if (Ok < 0)
		{
			Ok = IFileManager::Get().FileSize(*FontPath(true)) > 1000 && IFileManager::Get().FileSize(*FontPath(false)) > 1000 ? 1 : 0;
			UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFont rajdhani=%d path=%s"), Ok, *FontPath(true));
		}
		return Ok == 1;
	}
}

namespace XeniaFeel
{
bool HasCustomFont() { return FontOk(); }

FSlateFontInfo MenuFont(int32 Size, bool bBold)
{
	if (!FontOk()) return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	// Rajdhani runs small and narrow next to Roboto: one size up keeps every existing layout readable
	return FSlateFontInfo(FontPath(bBold), FMath::RoundToInt(Size * 1.18f));
}

UFont* HudFont(UFont* Eng, bool bBold)
{
	if (!Eng || !FontOk()) return Eng;
	static TMap<TPair<UFont*, bool>, UFont*> Made;
	if (UFont** F = Made.Find(TPair<UFont*, bool>(Eng, bBold))) return *F;
	UFont* F = NewObject<UFont>(GetTransientPackage(), NAME_None, RF_Transient);
	F->FontCacheType = EFontCacheType::Runtime;
	F->LegacyFontSize = 24;
	F->CompositeFont.DefaultTypeface.AppendFont(TEXT("Regular"), FontPath(bBold), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	F->AddToRoot();
	// size it so the HUD keeps its layout: match the engine font's line height, a touch bigger (Rajdhani is short)
	const float Want = Eng->GetMaxCharHeight(), Have = F->GetMaxCharHeight();
	if (Want > 1.f && Have > 1.f) F->LegacyFontSize = FMath::Clamp(FMath::RoundToInt(24.f * Want / Have * 1.06f), 6, 96);
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFont hud %s want=%.1f have=%.1f size=%d"), *Eng->GetName(), Want, Have, F->LegacyFontSize);
	Made.Add(TPair<UFont*, bool>(Eng, bBold), F);
	return F;
}

UMaterialInterface* LookMat(const TCHAR* Name)
{
	const FString P = FString::Printf(TEXT("/Game/Xenia/Materials/%s.%s"), Name, Name);
	return LoadObject<UMaterialInterface>(nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void ApplyWorldLook(UWorld* W)
{
	static TWeakObjectPtr<UWorld> Done;
	if (!W || Done.Get() == W) return;
	Done = W;
	// v0.24: one engine visual stack. No comic ink, no sphere-puff clouds, no camera-grade layering.
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
		if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			Sun->SetLightColor(FLinearColor(1.f, 0.94f, 0.84f));
			Sun->SetEnableLightShaftBloom(true); Sun->SetBloomScale(0.06f); Sun->SetBloomThreshold(6.f);
			Sun->SetIndirectLightingIntensity(1.2f);
			Sun->SetSpecularScale(0.7f);
			Sun->SetAtmosphereSunLight(true);
			break;
		}
	bool bFog = false;
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		if (UExponentialHeightFogComponent* Fog = It->GetComponent())
		{
			Fog->SetFogDensity(0.0022f);
			Fog->SetFogHeightFalloff(0.18f);
			Fog->SetFogMaxOpacity(0.75f);
			Fog->SetFogInscatteringColor(FLinearColor(0.45f, 0.58f, 0.78f));
			Fog->SetDirectionalInscatteringExponent(12.f);
			Fog->SetDirectionalInscatteringColor(FLinearColor(1.f, 0.82f, 0.55f));
			Fog->SetStartDistance(4000.f);
			Fog->SetVolumetricFog(false);
			bFog = true;
			break;
		}
	if (!bFog)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AExponentialHeightFog* FogActor = W->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator, SP))
			if (UExponentialHeightFogComponent* Fog = FogActor->GetComponent())
			{
				Fog->SetFogDensity(0.0022f);
				Fog->SetFogInscatteringColor(FLinearColor(0.45f, 0.58f, 0.78f));
				Fog->SetVolumetricFog(false);
			}
	}
	for (TActorIterator<ASkyLight> It(W); It; ++It)
		if (USkyLightComponent* Sky = It->GetLightComponent())
		{
			Sky->SetLightColor(FLinearColor(0.92f, 0.95f, 1.f));
			Sky->SetIndirectLightingIntensity(1.15f);
			Sky->RecaptureSky();
			break;
		}
	bool bAtmo = false;
	for (TActorIterator<ASkyAtmosphere> It(W); It; ++It) { bAtmo = true; break; }
	if (!bAtmo)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		W->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
	}
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
		if (It->GetWorld() == W)
		{
			It->SetSkyLuminanceFactor(FLinearColor(1.f, 1.04f, 1.12f));
			It->SetMieScatteringScale(0.0036f);
			It->SetRayleighScatteringScale(0.0331f);
		}
	APostProcessVolume* Vol = nullptr;
	for (TActorIterator<APostProcessVolume> It(W); It; ++It) { Vol = *It; break; }
	if (!Vol)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Vol = W->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
	}
	if (Vol)
	{
		Vol->bUnbound = true;
		Vol->BlendWeight = 1.f;
		FPostProcessSettings& S = Vol->Settings;
		S.WeightedBlendables.Array.Reset();
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.4f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.08f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.04f, 1.04f, 1.04f, 1.f);
		S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.04f, 1.03f, 1.02f, 1.f);
		S.bOverride_ColorGainShadows = true; S.ColorGainShadows = FVector4(1.04f, 1.03f, 1.06f, 1.f);
		S.bOverride_ColorGainHighlights = true; S.ColorGainHighlights = FVector4(1.02f, 1.f, 0.98f, 1.f);
		S.bOverride_WhiteTemp = true; S.WhiteTemp = 6500.f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.f;
		S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = 0.f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	}
	SpawnClouds(W);
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFeel world look applied (v0.24 engine stack)"));
}

void SpawnClouds(UWorld* W)
{
	// v0.24: delete leftover sphere-puff clouds and use the engine volumetric cloud.
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	TArray<AActor*> KillPuffs;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		if (!It->Tags.Contains(TEXT("XeniaClouds"))) continue;
		if (!It->IsA(AVolumetricCloud::StaticClass())) KillPuffs.Add(*It);
	}
	for (AActor* A : KillPuffs) if (A) A->Destroy();
	for (TActorIterator<AVolumetricCloud> It(W); It; ++It) return;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AVolumetricCloud* Cloud = W->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
	if (!Cloud) return;
	Cloud->Tags.Add(TEXT("XeniaClouds"));
	if (UVolumetricCloudComponent* C = Cloud->GetComponent())
	{
		static const TCHAR* Paths[] = {
			TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"),
			TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud.m_SimpleVolumetricCloud"),
			TEXT("/Engine/EngineMaterials/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")
		};
		for (const TCHAR* P : Paths)
		{
			if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, P, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{ C->Material = M; break; }
		}
		C->SetLayerBottomAltitude(4.f);
		C->SetLayerHeight(8.f);
	}
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFeel volumetric cloud spawned"));
}

void ApplyCameraPost(UCameraComponent* Cam)
{
	if (!Cam) return;
	// v0.24: the world post-process volume owns the grade. The camera only applies the player's motion-blur setting.
	FPostProcessSettings& P = Cam->PostProcessSettings;
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = XeniaSettings::MotionAndShake() ? 0.35f : 0.f;
	P.bOverride_SceneFringeIntensity = true; P.SceneFringeIntensity = 0.f;
	P.bOverride_FilmGrainIntensity = true; P.FilmGrainIntensity = 0.f;
	P.bOverride_DepthOfFieldFocalDistance = true; P.DepthOfFieldFocalDistance = 0.f;
	Cam->PostProcessBlendWeight = 1.f;
}

void ImpactSparks(UWorld* W, const FVector& At, const FLinearColor& C, float Scale)
{
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	AXeniaFX::Burst(W, At, C, 34.f * Scale, 0.2f, FMath::RoundToInt(5 * Scale) + 1);
	AXeniaFX::Burst(W, At, FLinearColor(1.f, 0.97f, 0.85f), 16.f * Scale, 0.07f, 1);   // white-hot flash at the point of impact
	for (int32 i = 0, N = FMath::RoundToInt(3 * Scale); i < N; ++i)
	{
		const FVector D = (FMath::VRand() + FVector(0, 0, 0.5f)).GetSafeNormal();
		AXeniaFX::Tracer(W, At, At + D * FMath::FRandRange(40.f, 90.f) * Scale, C, 1.2f, 0.07f);   // spark streaks
	}
}
}
