#include "XeniaCave.h"
#include "XeniaVoxels.h"
#include "GameFramework/GameStateBase.h"
#include "XeniaPlanet.h"
#include "XeniaCaveData.h"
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
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaCaveUp"), true);
	if (const AXeniaPlanet* Planet = AXeniaPlanet::Get(W); Planet && Planet->IsInShaft(P)) return 1.f;
	if (W->LineTraceSingleByObjectType(H, P, P + FVector(0, 0, 3000), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && H.GetActor())
	{
		if (H.GetActor()->ActorHasTag(TEXT("XeniaCave"))) return 1.f;
		// v0.22: the caves (and any tunnel you dig) are real air in the matter field: rock overhead means underground
		if (H.GetActor()->IsA<AXeniaVoxelField>() && DepthBelowSurface(W, P) > 250.f) return 1.f;
		if (H.GetComponent() && H.GetComponent()->ComponentHasTag(TEXT("XeniaCave"))) return 1.f;
	}
	return 0.f;
}

float XeniaCaves::DepthBelowSurface(const UWorld* W, const FVector& P)
{
	if (!W) return 0.f;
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

int32 XeniaCaves::NearestCave(const FVector& P, float MaxDist)
{
	int32 Best = -1; float BestD = MaxDist;
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
	{
		const XeniaCaveData::FCave& C = XeniaCaveData::Caves[c];
		auto Try = [&](const FVector& Q) { const float D = FVector::Dist(P, Q); if (D < BestD) { BestD = D; Best = c; } };
		Try(C.Mouth); Try(C.Nest); Try(C.Chamber);
		for (int32 i = 0; i < C.NumLights; ++i) Try(C.Lights[i]);
	}
	return Best;
}

void XeniaCaves::SpawnDecor(UWorld* W)
{
	if (!W) return;
	if (TActorIterator<AXeniaCaveDecor>(W)) return;   // already dressed
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; SP.bDeferConstruction = true;
		if (AXeniaCaveDecor* D = W->SpawnActor<AXeniaCaveDecor>(AXeniaCaveDecor::StaticClass(), FTransform(XeniaCaveData::Caves[c].Mouth), SP))
		{
			D->CaveIndex = c;
			D->FinishSpawning(FTransform(XeniaCaveData::Caves[c].Mouth));
		}
	}
	UE_LOG(LogXeniaCave, Log, TEXT("XeniaCave decor spawned caves=%d"), XeniaCaveData::NumCaves);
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
	static float AppliedD = -1.f;
	if (FMath::Abs(B - Applied) < 0.01f && FMath::Abs(Night - AppliedN) < 0.01f && FMath::Abs(Dark - AppliedD) < 0.01f) return;
	Applied = B; AppliedN = Night; AppliedD = Dark;
	// caves have no sky: without Lumen the sky light would light them evenly, so fade it out.
	// Rattler night (raids): the sun sinks low and red, the fog turns violet.
	// v0.11: caves are truly dark (your lamp is the light) and real night is a thin cold moonlight.
	if (Sky.IsValid()) Sky->SetIntensity(SkyBase * (1.f - 0.97f * B) * (1.f - 0.55f * Night) * (1.f - 0.55f * Dark));
	if (Sun.IsValid())
	{
		Sun->SetIntensity(SunBase * (1.f - 0.7f * Night) * (1.f - 0.85f * Dark));   // v0.23 playtest: a readable moonlit night, not black
		const FLinearColor C = FLinearColor::LerpUsingHSV(SunCol, FLinearColor(1.f, 0.45f, 0.35f), Night);
		Sun->SetLightColor(FLinearColor::LerpUsingHSV(C, FLinearColor(0.55f, 0.65f, 1.f), Dark));
	}
	if (Fog.IsValid())
	{
		Fog->SetFogDensity(FogBase * (1.f - 0.8f * B) * (1.f + 1.5f * Night) * (1.f + 0.6f * Dark));
		Fog->SetFogInscatteringColor(FMath::Lerp(FogCol, FLinearColor(0.2f, 0.1f, 0.17f), 0.7f * Night) * (1.f - 0.9f * B) * (1.f - 0.6f * Dark));
	}
}

// ---------------------------------------------------------------- decor (local)
AXeniaCaveDecor::AXeniaCaveDecor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaCaveDecor::BeginPlay()
{
	Super::BeginPlay();
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	const XeniaCaveData::FCave& C = XeniaCaveData::Caves[FMath::Clamp(CaveIndex, 0, XeniaCaveData::NumCaves - 1)];
	FRandomStream R(900 + CaveIndex * 131);
	UStaticMesh* CM = Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get();
	TMap<int32, UMaterialInstanceDynamic*> Mats;
	auto MatFor = [&](int32 Tier) { if (!Mats.Contains(Tier)) Mats.Add(Tier, AXeniaFX::Glow(this, Xenia::OreColor(Tier), 2.2f)); return Mats[Tier]; };
	auto AddLight = [&](const FVector& At, const FLinearColor& Col, float Intensity, float Radius)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetWorldLocation(At);
		L->SetLightColor(Col);
		L->SetIntensity(Intensity);
		L->SetAttenuationRadius(Radius);
		L->SetCastShadows(false);
		L->RegisterComponent();
		Lights.Add(L); LightBase.Add(Intensity);
	};
	for (int32 i = 0; i < C.NumLights; ++i)
	{
		FVector F; XeniaCaves::CaveFloor(GetWorld(), C.Lights[i], F);
		const int32 Tier = Xenia::OreTierForDepth(XeniaCaves::DepthBelowSurface(GetWorld(), F));
		const FLinearColor Col = Xenia::OreColor(Tier);
		const int32 N = R.RandRange(3, 6);
		for (int32 k = 0; k < N; ++k)
		{
			UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
			M->SetupAttachment(RootComponent);
			M->SetStaticMesh(CM);
			M->SetMaterial(0, MatFor(Tier));
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCanEverAffectNavigation(false);
			M->SetCastShadow(false);
			const float A = R.FRandRange(0, 2 * PI), Rad = k == 0 ? 0.f : R.FRandRange(20.f, 60.f);
			M->SetWorldLocation(F + FVector(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad, -8.f));
			M->SetWorldRotation(FRotator(R.FRandRange(-35, 35), R.FRandRange(0, 360), R.FRandRange(-35, 35)));
			const float S = k == 0 ? R.FRandRange(1.6f, 2.4f) : R.FRandRange(0.7f, 1.4f);
			M->SetWorldScale3D(FVector(S, S, S * R.FRandRange(0.9f, 1.4f)));
			M->RegisterComponent();
			Parts.Add(M);
		}
		AddLight(F + FVector(0, 0, 140), Col, 7000.f, 1100.f);
	}
	// soft fill in each chamber so the big rooms read
	AddLight(C.Nest + FVector(0, 0, 250), FLinearColor(0.55f, 0.4f, 0.7f), 3500.f, 1800.f);
	if (C.Chamber != C.Nest) AddLight(C.Chamber + FVector(0, 0, 250), Xenia::OreColor(3) * 0.6f, 4000.f, 1700.f);
	if (C.bPlug)
	{
		bVent = true; Vent = C.Updraft; VentH = C.UpdraftH;
		VentMat = AXeniaFX::Glow(this, FLinearColor(0.5f, 0.9f, 1.f), 2.f);
		for (int32 k = 0; k < 3; ++k)
		{
			UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
			M->SetupAttachment(RootComponent);
			M->SetStaticMesh(Hub->Cylinder);
			M->SetMaterial(0, VentMat);
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCanEverAffectNavigation(false);
			M->SetCastShadow(false);
			M->SetWorldLocation(Vent + FVector(0, 0, 4 + k * 60));
			M->SetWorldScale3D(FVector(3.2f - k * 0.6f, 3.2f - k * 0.6f, 0.03f));
			M->RegisterComponent();
			Parts.Add(M);
		}
		AddLight(Vent + FVector(0, 0, 200), FLinearColor(0.5f, 0.9f, 1.f), 9000.f, 1200.f);
	}
	UE_LOG(LogXeniaCave, Log, TEXT("XeniaCave decor cave=%s crystals=%d lights=%d vent=%d"), C.Name, Parts.Num(), Lights.Num(), bVent ? 1 : 0);
}

void AXeniaCaveDecor::Tick(float Dt)
{
	Super::Tick(Dt);
	const float T = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Lights.Num(); ++i)
		Lights[i]->SetIntensity(LightBase[i] * (0.85f + 0.15f * FMath::Sin(T * 1.3f + i * 1.7f)));
	if (!bVent) return;
	if (VentMat) VentMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.5f, 0.9f, 1.f) * (1.6f + 0.8f * FMath::Sin(T * 5.f)));
	const XeniaCaveData::FCave& C = XeniaCaveData::Caves[FMath::Clamp(CaveIndex, 0, XeniaCaveData::NumCaves - 1)];
	const FVector Out = (FVector(C.Nest.X, C.Nest.Y, 0) - FVector(C.Plug.X, C.Plug.Y, 0)).GetSafeNormal();
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		AXeniaCharacter* Ch = *It;
		if (Ch->bDead || !(Ch->HasAuthority() || Ch->IsLocallyControlled())) continue;
		const FVector P = Ch->GetActorLocation();
		if (FVector::Dist2D(P, Vent) > 240.f) continue;
		const float Up = P.Z - Vent.Z;
		float& Last = Lifted.FindOrAdd(Ch);
		if (Up < 300.f && Ch->GetVelocity().Z > 200.f && T - Last > 1.5f)
		{
			// jump into the column of hot air: straight up the shaft
			Ch->LaunchCharacter(FVector(0, 0, 2350.f), true, true);
			Last = T;
			if (Ch->IsLocallyControlled()) UE_LOG(LogXeniaCave, Log, TEXT("XeniaCave updraft lift %s"), *Ch->DisplayName());
		}
		else if (Up > VentH + 120.f && T - Last < 3.f && Last > 0.f)
		{
			// clear of the shaft lip: drift them out onto the chamber floor (keep their upward speed)
			Ch->LaunchCharacter(Out * 700.f, true, false);
			Last = -T;   // negative = nudged, wait for the next lift
		}
	}
}

// ---------------------------------------------------------------- dig plug (replicated)
AXeniaDigPlug::AXeniaDigPlug()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(5.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Slab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Slab"));
	Slab->SetupAttachment(RootComponent);
	Slab->SetCollisionProfileName(TEXT("BlockAll"));
	Tags.Add(TEXT("Xenia"));
}

void AXeniaDigPlug::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaDigPlug, Radius);
	DOREPLIFETIME(AXeniaDigPlug, Health);
	DOREPLIFETIME(AXeniaDigPlug, bBroken);
}

void AXeniaDigPlug::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AXeniaDigPlug::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (bBuilt || !Hub) return;
	bBuilt = true;
	FRandomStream R(777);
	UMaterialInterface* Base = Hub->RockMat ? Hub->RockMat.Get() : Hub->ColorMat.Get();
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
	M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.07f, 0.05f));
	M->SetVectorParameterValue(TEXT("Color2"), FLinearColor(0.42f, 0.2f, 0.12f));
	Slab->SetStaticMesh(Hub->Rocks.Num() ? Hub->Rocks[2].Get() : Hub->Cylinder.Get());
	Slab->SetMaterial(0, M);
	const float S = Radius * 1.45f / 100.f;
	Slab->SetRelativeScale3D(FVector(S, S, 0.55f));
	Slab->SetRelativeLocation(FVector(0, 0, 8));
	// glowing ember cracks poking through: says "dig here"
	UMaterialInstanceDynamic* G = AXeniaFX::Glow(this, Xenia::OreColor(2), 2.4f);
	for (int32 i = 0; i < 7; ++i)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get());
		C->SetMaterial(0, G);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		const float A = i * 2 * PI / 7 + R.FRandRange(-0.3f, 0.3f), Rad = R.FRandRange(40.f, Radius * 0.9f);
		C->SetRelativeLocation(FVector(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad, 20));
		C->SetRelativeRotation(FRotator(R.FRandRange(-70, -40), FMath::RadiansToDegrees(A), 0));
		C->SetRelativeScale3D(FVector(0.6f, 0.6f, R.FRandRange(0.4f, 0.8f)));
		C->RegisterComponent();
		Glints.Add(C);
	}
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(RootComponent);
	Glow->SetRelativeLocation(FVector(0, 0, 120));
	Glow->SetLightColor(Xenia::OreColor(2));
	Glow->SetIntensity(8000.f);
	Glow->SetAttenuationRadius(900.f);
	Glow->SetCastShadows(false);
	Glow->RegisterComponent();
	OnRep_Broken();
}

float AXeniaDigPlug::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || bBroken) return 0.f;
	Health -= Amount;
	if (HitSndT <= 0.f) { MulticastHit(); HitSndT = 0.12f; }
	if (Health <= 0.f)
	{
		bBroken = true; ResealT = 240.f;
		OnRep_Broken();
		MulticastBreak();
		AXeniaCharacter* By = Cast<AXeniaCharacter>(Causer);
		if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>())
			GS->AddFeed(FString::Printf(TEXT("%s dug through to a deeper pocket"), By ? *By->DisplayName() : TEXT("Someone")));
		UE_LOG(LogXeniaCave, Log, TEXT("XeniaCave plug_broken by=%s"), By ? *By->DisplayName() : TEXT("?"));
	}
	return Amount;
}

void AXeniaDigPlug::MulticastHit_Implementation()
{
	Flash = 0.06f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
		AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->OreHitSounds), GetActorLocation() + FVector(0, 0, 60), 0.6f, 0.2f);
}

void AXeniaDigPlug::MulticastBreak_Implementation()
{
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->OreCrack, GetActorLocation(), 1.f, 0.f);
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 40), FLinearColor(0.5f, 0.3f, 0.2f), 260.f, 0.6f, 16);
	AXeniaFX::Burst(GetWorld(), GetActorLocation() + FVector(0, 0, 40), Xenia::OreColor(2), 120.f, 0.4f, 10);
}

void AXeniaDigPlug::OnRep_Broken()
{
	if (!Slab) return;
	Slab->SetVisibility(!bBroken);
	Slab->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	for (UStaticMeshComponent* C : Glints) if (C) C->SetVisibility(!bBroken);
	if (Glow) Glow->SetVisibility(!bBroken);
}

void AXeniaDigPlug::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bBuilt) Build();
	HitSndT -= Dt; Flash -= Dt;
	if (Glow && !bBroken)
	{
		const float Frac = FMath::Clamp(Health / MaxHealth, 0.f, 1.f);
		Glow->SetIntensity((Flash > 0.f ? 20000.f : 8000.f) * (0.6f + 0.4f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.f)) * (1.6f - 0.6f * Frac));
	}
	if (!HasAuthority() || !bBroken) return;
	ResealT -= Dt;
	if (ResealT > 0.f) return;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bIsBot && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 3500.f) { ResealT = 15.f; return; }
	bBroken = false; Health = MaxHealth;
	OnRep_Broken();
	UE_LOG(LogXeniaCave, Log, TEXT("XeniaCave plug_resealed"));
}
