#include "XeniaCave.h"
#include "XeniaVoxels.h"
#include "GameFramework/GameStateBase.h"
#include "XeniaPlanet.h"
#include "XeniaTypes.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaFX.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Engine/SkyLight.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaCave, Log, All);

// ---------------------------------------------------------------- helpers
float XeniaCaves::CaveFactor(const UWorld* W, const FVector& P)
{
	if (!W) return 0.f;
	// rock overhead, read from the ground itself (meshes only exist near people, so a trace can miss a real roof)
	if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(W))
		if (V->IsReady() && V->ContainsXY(P.X, P.Y))
		{
			for (float Z = P.Z + AXeniaVoxelField::CellCm; Z <= P.Z + 3000.f; Z += AXeniaVoxelField::CellCm)
				if (XeniaMatter::IsSolid(V->AtWorld(FVector(P.X, P.Y, Z)))) return DepthBelowSurface(W, P) > 250.f ? 1.f : 0.f;
			return 0.f;
		}
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaCaveUp"), true);
	if (W->LineTraceSingleByObjectType(H, P, P + FVector(0, 0, 3000), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && H.GetActor())
		if (H.GetActor()->IsA<AXeniaVoxelField>() && DepthBelowSurface(W, P) > 250.f) return 1.f;
	return 0.f;
}

float XeniaCaves::DepthBelowSurface(const UWorld* W, const FVector& P)
{
	if (!W) return 0.f;
	// the ground rules know where the surface is; meshes only exist near people (the coarse far surface is cut out
	// wherever the fine ground is loaded), so a trace from the sky can find nothing above a cave you are standing in
	if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(W))
		if (V->IsReady() && V->ContainsXY(P.X, P.Y)) return FMath::Max(0.f, V->SurfaceZ(P.X, P.Y) - P.Z);
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaSurf"), true);
	if (W->LineTraceSingleByObjectType(H, FVector(P.X, P.Y, 30000), FVector(P.X, P.Y, P.Z - 10), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
		return FMath::Max(0.f, H.ImpactPoint.Z - P.Z);
	return 0.f;
}

bool XeniaCaves::CaveFloor(const UWorld* W, const FVector& P, FVector& Out)
{
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaCaveFloor"), true);
	if (W && W->LineTraceSingleByObjectType(H, P + FVector(0, 0, 120), P - FVector(0, 0, 700), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{
		Out = H.ImpactPoint; return true;
	}
	Out = P - FVector(0, 0, 100);
	return false;
}

float XeniaCaves::ForceDark = -1.f;

float XeniaCaves::DarkOf(const UWorld* W)
{
	if (ForceDark >= 0.f) return FMath::Clamp(ForceDark, 0.f, 1.f);
	if (!W) return 0.f;
	const AGameStateBase* GS = W->GetGameState();
	const double Tm = GS ? GS->GetServerWorldTimeSeconds() : W->GetTimeSeconds();
	// a 48-minute day: a fresh server starts in the morning; 14 minutes of real night, 90-second dusk and dawn
	const float Ph = (float)FMath::Fmod(Tm + 300.0, (double)DayLength);
	const float N0 = DayLength - NightLength - 300.f, N1 = DayLength - 300.f;
	if (Ph < N0 - 90.f || Ph > N1 + 90.f) return 0.f;
	if (Ph < N0) return FMath::SmoothStep(N0 - 90.f, N0, Ph);
	if (Ph > N1) return 1.f - FMath::SmoothStep(N1, N1 + 90.f, Ph);
	return 1.f;
}

static FLinearColor GAirTint(-1.f, -1.f, -1.f, 1.f); static float GAirDens = 1.f;
void XeniaCaves::SetBiomeAir(const FLinearColor& Tint, float Density) { GAirTint = Tint; GAirDens = FMath::Clamp(Density, 0.3f, 4.f); }

void XeniaCaves::ApplyAmbience(UWorld* W, float B, float Night, float Dark)
{
	static TWeakObjectPtr<UWorld> ForWorld;
	static TWeakObjectPtr<USkyLightComponent> Sky; static TWeakObjectPtr<UExponentialHeightFogComponent> Fog; static TWeakObjectPtr<UDirectionalLightComponent> Sun;
	static float SkyBase = 1.f, FogBase = 0.01f, Applied = -1.f, AppliedN = -1.f, SunBase = 10.f; static FLinearColor FogCol = FLinearColor::Black, SunCol = FLinearColor::White;
	if (!W) return;
	if (ForWorld.Get() != W)
	{
		ForWorld = W; Sky = nullptr; Fog = nullptr; Sun = nullptr; Applied = -1.f; AppliedN = -1.f;
		if (TActorIterator<ADirectionalLight> It(W); It) { Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()); }
		if (Sun.IsValid()) { SunBase = Sun->Intensity; SunCol = Sun->GetLightColor(); }
		if (TActorIterator<ASkyLight> It(W); It) { Sky = It->GetLightComponent(); }
		if (TActorIterator<AExponentialHeightFog> It(W); It) { Fog = It->GetComponent(); }
		if (Sky.IsValid()) SkyBase = Sky->Intensity;
		if (Fog.IsValid()) { FogBase = Fog->FogDensity; FogCol = Fog->FogInscatteringLuminance; }
	}
	B = FMath::Clamp(B, 0.f, 1.f);
	Night = FMath::Clamp(Night, 0.f, 1.f);
	Dark = FMath::Clamp(Dark, 0.f, 1.f);
	static float AppliedD = -1.f, AppliedS = -1.f;
	static TWeakObjectPtr<UDirectionalLightComponent> PosedSun; static FRotator SunRot0 = FRotator(-50.f, 0.f, 0.f);
	static int32 AppliedMoon = -1;
	if (Sun.IsValid() && PosedSun.Get() != Sun.Get())
	{
		PosedSun = Sun; SunRot0 = Sun->GetComponentRotation(); AppliedS = -1.f; AppliedMoon = -1;
		if (AActor* O = Sun->GetOwner()) if (O->GetRootComponent()) O->GetRootComponent()->SetMobility(EComponentMobility::Movable);   // it crosses the sky
	}
	// where the light sits in the sky follows the clock alone (rain dims, it does not set the sun)
	const float S = XeniaCaves::DarkOf(W);
	// the biome air eases toward where you stand (about 4 s across an edge)
	static FLinearColor AirNow(-1.f, -1.f, -1.f, 1.f); static float AirDNow = 1.f, AirAppliedD = -1.f; static double AirLast = 0.0; static FLinearColor AirApplied(-1.f, -1.f, -1.f, 1.f);
	const double NowS = FPlatformTime::Seconds(); const float ADt = FMath::Clamp((float)(NowS - AirLast), 0.f, 0.5f); AirLast = NowS;
	const FLinearColor AirWant = GAirTint.R < 0.f ? FogCol : GAirTint;
	if (AirNow.R < 0.f) { AirNow = AirWant; AirDNow = GAirDens; }
	AirNow = FMath::Lerp(AirNow, AirWant, FMath::Min(1.f, ADt * 0.6f)); AirDNow = FMath::Lerp(AirDNow, GAirDens, FMath::Min(1.f, ADt * 0.6f));
	const bool bAirMoved = FMath::Abs(AirDNow - AirAppliedD) > 0.01f || FMath::Abs(AirNow.R - AirApplied.R) + FMath::Abs(AirNow.G - AirApplied.G) + FMath::Abs(AirNow.B - AirApplied.B) > 0.01f;
	if (!bAirMoved && FMath::Abs(B - Applied) < 0.01f && FMath::Abs(Night - AppliedN) < 0.01f && FMath::Abs(Dark - AppliedD) < 0.01f && FMath::Abs(S - AppliedS) < 0.003f) return;
	Applied = B; AppliedN = Night; AppliedD = Dark; AppliedS = S; AirApplied = AirNow; AirAppliedD = AirDNow;
	// one shadowed light is the sun by day and the moon by night (a second unshadowed light would shine through rock into caves):
	// at dusk it sinks to the horizon and the atmosphere does the sunset; then it rises on the far side as a pale, cool moon.
	float Horizon = 1.f;
	if (Sun.IsValid())
	{
		const float E0 = FMath::Max(8.f, -SunRot0.Pitch);
		const float MoonElev = 38.f;
		float Elev, Yaw;
		if (S < 0.5f) { const float t = FMath::SmoothStep(0.f, 1.f, S / 0.5f); Elev = FMath::Lerp(E0, -4.f, t); Yaw = SunRot0.Yaw + 25.f * t; }
		else { const float t = FMath::SmoothStep(0.f, 1.f, (S - 0.5f) / 0.5f); Elev = FMath::Lerp(-4.f, MoonElev, t); Yaw = SunRot0.Yaw + 140.f; }
		if (S <= 0.f) { Elev = E0; Yaw = SunRot0.Yaw; }
		if (AActor* O = Sun->GetOwner()) O->SetActorRotation(FRotator(-Elev, Yaw, 0.f));
		Horizon = FMath::Lerp(0.05f, 1.f, FMath::SmoothStep(-4.f, 6.f, Elev));   // no direct light while it is under the edge of the world
		const int32 Moon = S > 0.5f ? 1 : 0;
		if (Moon != AppliedMoon)
		{
			AppliedMoon = Moon;
			Sun->SetAtmosphereSunDiskColorScale(Moon ? FLinearColor(0.55f, 0.6f, 0.7f) : FLinearColor::White);
			Sun->LightSourceAngle = Moon ? 1.4f : 0.5357f;   // a moon you can see, softer shadows
			Sun->MarkRenderStateDirty();
		}
	}
	// caves have no sky: without Lumen the sky light would light them evenly, so fade it out.
	// Rattler night (raids): the sun sinks low and red, the fog turns violet.
	// v0.11: caves are truly dark (your lamp is the light) and real night is a thin cold moonlight.
	if (Sky.IsValid()) Sky->SetIntensity(SkyBase * (1.f - 0.97f * B) * (1.f - 0.55f * Night) * (1.f - 0.55f * Dark));
	if (Sun.IsValid())
	{
		Sun->SetIntensity(SunBase * Horizon * (1.f - 0.7f * Night) * (1.f - 0.85f * Dark));   // v0.23 playtest: a readable moonlit night, not black
		const FLinearColor C = FLinearColor::LerpUsingHSV(SunCol, FLinearColor(1.f, 0.45f, 0.35f), Night);
		Sun->SetLightColor(FLinearColor::LerpUsingHSV(C, FLinearColor(0.55f, 0.65f, 1.f), Dark));
	}
	if (Fog.IsValid())
	{
		Fog->SetFogDensity(FogBase * AirDNow * (1.f - 0.8f * B) * (1.f + 1.5f * Night) * (1.f + 0.6f * Dark));
		Fog->SetFogInscatteringColor(FMath::Lerp(AirNow, FLinearColor(0.2f, 0.1f, 0.17f), 0.7f * Night) * (1.f - 0.9f * B) * (1.f - 0.6f * Dark));
	}
}
