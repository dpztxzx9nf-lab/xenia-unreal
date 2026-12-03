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
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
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
	// v0.13 art pass: a dark, muted, real-world desert. Neutral sun, grey-blue haze instead of orange dust,
	// a plain sky, no purple shadows and no ink outlines. Only light, loot and danger glow.
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
		if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			Sun->SetLightColor(FLinearColor(1.f, 0.94f, 0.86f));
			Sun->SetIntensity(FMath::Min(Sun->Intensity, 7.f));
			Sun->SetEnableLightShaftBloom(true); Sun->SetBloomScale(0.08f); Sun->SetBloomThreshold(5.f);
			break;
		}
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		if (UExponentialHeightFogComponent* Fog = It->GetComponent())
		{
			// v0.13 the new world: thin enough to see the far ridges as dark silhouettes, thick enough to grey the horizon
			Fog->SetFogDensity(0.0045f);
			Fog->SetFogHeightFalloff(0.22f);
			Fog->SetFogMaxOpacity(0.92f);
			Fog->SetFogInscatteringColor(FLinearColor(0.2f, 0.215f, 0.235f));
			Fog->SetDirectionalInscatteringExponent(9.f);
			Fog->SetDirectionalInscatteringColor(FLinearColor(0.42f, 0.36f, 0.3f));
			Fog->SetStartDistance(1500.f);
			Fog->SetVolumetricFog(XeniaSettings::Quality() >= 3);   // Epic only: it costs GPU time
			break;
		}
	for (TActorIterator<ASkyLight> It(W); It; ++It)
		if (USkyLightComponent* Sky = It->GetLightComponent()) { Sky->SetLightColor(FLinearColor(0.88f, 0.9f, 0.95f)); Sky->SetIntensity(FMath::Min(Sky->Intensity, 0.75f)); break; }
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
		if (It->GetWorld() == W) { It->SetSkyLuminanceFactor(FLinearColor(0.85f, 0.86f, 0.9f)); It->SetMieScatteringScale(0.012f); }
	for (TActorIterator<APostProcessVolume> It(W); It; ++It)
	{
		FPostProcessSettings& S = It->Settings;
		S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(0.86f, 0.86f, 0.86f, 1.f);
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.05f, 1.05f, 1.05f, 1.f);
		S.bOverride_ColorGainShadows = true; S.ColorGainShadows = FVector4(0.98f, 0.99f, 1.02f, 1.f);
		S.bOverride_ColorSaturationShadows = true; S.ColorSaturationShadows = FVector4(0.9f, 0.9f, 0.9f, 1.f);
		S.bOverride_ColorGainHighlights = true; S.ColorGainHighlights = FVector4(1.02f, 1.f, 0.97f, 1.f);
		S.WeightedBlendables.Array.Reset();   // the stylised ink outline is gone
	}
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFeel world look applied (v0.13 muted)"));
}

void ApplyCameraPost(UCameraComponent* Cam)
{
	if (!Cam) return;
	FPostProcessSettings& P = Cam->PostProcessSettings;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = 0.85f;
	P.bOverride_VignetteIntensity = true; P.VignetteIntensity = 0.38f;
	P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1.07f, 1.07f, 1.07f, 1.f);
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(0.88f, 0.88f, 0.88f, 1.f);   // v0.11: a muted, real world; only light, loot and danger glow
	P.bOverride_ColorGainShadows = true; P.ColorGainShadows = FVector4(0.95f, 0.98f, 1.05f, 1.f);    // cool shadows
	P.bOverride_ColorGainHighlights = true; P.ColorGainHighlights = FVector4(1.04f, 1.f, 0.95f, 1.f); // warm highlights
	P.bOverride_WhiteTemp = true; P.WhiteTemp = 6200.f;
	P.bOverride_SceneFringeIntensity = true; P.SceneFringeIntensity = 0.f;   // v0.11: clarity first: no chromatic aberration
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = XeniaSettings::MotionAndShake() ? 0.4f : 0.f;
	P.bOverride_FilmGrainIntensity = true; P.FilmGrainIntensity = 0.f;       // no film grain
	P.bOverride_DepthOfFieldFocalDistance = true; P.DepthOfFieldFocalDistance = 0.f;   // no depth of field
	P.bOverride_AmbientOcclusionIntensity = true; P.AmbientOcclusionIntensity = 0.65f;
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
