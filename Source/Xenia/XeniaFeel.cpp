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
	// v0.14 look (Brock's pick): the simple, flat-shaded, bold-coloured world from before v0.13, plus thick black ink
	// outlines, a saturated warm desert, a bright teal sea and a bright blue comic sky with big puffy clouds.
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
		if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			Sun->SetLightColor(FLinearColor(1.f, 0.92f, 0.78f));
			Sun->SetEnableLightShaftBloom(true); Sun->SetBloomScale(0.08f); Sun->SetBloomThreshold(5.f);
			Sun->SetIndirectLightingIntensity(1.15f);
			Sun->SetSpecularScale(0.55f);
			break;
		}
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		if (UExponentialHeightFogComponent* Fog = It->GetComponent())
		{
			// thin blue air: far ridges go a little blue, the sky stays clear
			Fog->SetFogDensity(0.0028f);
			Fog->SetFogHeightFalloff(0.2f);
			Fog->SetFogMaxOpacity(0.8f);
			Fog->SetFogInscatteringColor(FLinearColor(0.32f, 0.5f, 0.78f));
			Fog->SetDirectionalInscatteringExponent(8.f);
			Fog->SetDirectionalInscatteringColor(FLinearColor(0.85f, 0.62f, 0.38f));
			Fog->SetStartDistance(3000.f);
			Fog->SetVolumetricFog(false);
			break;
		}
	for (TActorIterator<ASkyLight> It(W); It; ++It)
		if (USkyLightComponent* Sky = It->GetLightComponent()) { Sky->SetLightColor(FLinearColor(0.9f, 0.93f, 1.f)); Sky->SetIndirectLightingIntensity(1.2f); break; }
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
		if (It->GetWorld() == W) { It->SetSkyLuminanceFactor(FLinearColor(1.05f, 1.15f, 1.35f)); It->SetMieScatteringScale(0.003f); It->SetRayleighScatteringScale(0.045f); }
	// v0.23 playtest: the comic ink outlines and sphere clouds read as fake. Natural grading, no ink, no blob clouds.
	UMaterialInterface* Ink = nullptr;
	for (TActorIterator<APostProcessVolume> It(W); It; ++It)
	{
		FPostProcessSettings& S = It->Settings;
		S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.04f, 1.03f, 1.04f, 1.f);
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.04f, 1.04f, 1.04f, 1.f);
		S.bOverride_ColorGainShadows = true; S.ColorGainShadows = FVector4(1.02f, 0.99f, 1.06f, 1.f);   // v0.24: lift shadows so suits and sand aren't black
		S.bOverride_ColorSaturationShadows = true; S.ColorSaturationShadows = FVector4(1.f, 1.f, 1.f, 1.f);
		S.bOverride_ColorGainHighlights = true; S.ColorGainHighlights = FVector4(1.04f, 1.f, 0.95f, 1.f);
		S.WeightedBlendables.Array.Reset();
		if (Ink) S.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Ink));
	}
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFeel world look applied (v0.23 natural) ink=%s"), *GetNameSafe(Ink));
}

void SpawnClouds(UWorld* W)
{
	// big, puffy, flat-lit comic clouds: clusters of squashed spheres a few km up, out to 35 km. The ink pass outlines them.
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	for (TActorIterator<AActor> It(W); It; ++It) if (It->Tags.Contains(TEXT("XeniaClouds"))) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(W);
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!Hub || !Hub->Sphere || !Hub->ColorMat) return;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* A = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	if (!A) return;
	A->Tags.Add(TEXT("XeniaClouds"));
	USceneComponent* Root = NewObject<USceneComponent>(A); A->SetRootComponent(Root); Root->RegisterComponent();
	UMaterialInstanceDynamic* White = UMaterialInstanceDynamic::Create(Hub->ColorMat, A);
	White->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.97f, 0.97f, 1.f));
	White->SetScalarParameterValue(TEXT("Glow"), 0.35f);
	UMaterialInstanceDynamic* Belly = UMaterialInstanceDynamic::Create(Hub->ColorMat, A);
	Belly->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.86f, 0.89f, 0.98f));
	Belly->SetScalarParameterValue(TEXT("Glow"), 0.45f);
	FRandomStream R(1407);
	int32 Puffs = 0;
	for (int32 c = 0; c < 56; ++c)
	{
		const float Ang = R.FRandRange(0.f, 2.f * PI), Dist = FMath::Sqrt(R.FRandRange(0.06f, 1.f)) * 1600000.f;
		const FVector2D XY(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist);
		const float Up = R.FRandRange(160000.f, 260000.f);
		const FVector C(XY.X, XY.Y, (Pl ? Pl->SeaZ(XY.X, XY.Y) : 0.f) + Up);
		const float Size = R.FRandRange(1.3f, 2.6f);
		const float Yaw = R.FRandRange(0.f, 360.f);
		const FQuat Q = FRotator(0, Yaw, 0).Quaternion();
		// a wide flat belly, then a row of rounded heads on top
		auto Puff = [&](const FVector& Off, const FVector& Scale, UMaterialInterface* M)
		{
			UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(A);
			P->SetupAttachment(Root); P->SetStaticMesh(Hub->Sphere); P->SetMaterial(0, M);
			P->SetWorldLocation(C + Q.RotateVector(Off * Size)); P->SetWorldScale3D(Scale * Size);
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetCastShadow(false); P->SetCanEverAffectNavigation(false);
			P->RegisterComponent(); ++Puffs;
		};
		Puff(FVector(0, 0, 0), FVector(900.f, 420.f, 150.f), Belly);
		const int32 Heads = R.RandRange(3, 6);
		for (int32 h = 0; h < Heads; ++h)
		{
			const float X = (h - (Heads - 1) * 0.5f) * 26000.f + R.FRandRange(-6000.f, 6000.f);
			const float S = R.FRandRange(260.f, 480.f) * (1.f - 0.35f * FMath::Abs(h - (Heads - 1) * 0.5f) / Heads);
			Puff(FVector(X, R.FRandRange(-8000.f, 8000.f), S * 30.f), FVector(S, S * 0.9f, S * 0.75f), White);
		}
	}
	UE_LOG(LogXeniaFeel, Log, TEXT("XeniaFeel clouds clusters=56 puffs=%d"), Puffs);
}

void ApplyCameraPost(UCameraComponent* Cam)
{
	if (!Cam) return;
	FPostProcessSettings& P = Cam->PostProcessSettings;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = 0.85f;
	P.bOverride_VignetteIntensity = true; P.VignetteIntensity = 0.18f;   // v0.24: less heavy frame, a cleaner view
	P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(1.06f, 1.05f, 1.04f, 1.f);   // warm desert, still clear
	P.bOverride_ColorGainShadows = true; P.ColorGainShadows = FVector4(1.02f, 1.0f, 1.06f, 1.f);    // lifted shadows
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
