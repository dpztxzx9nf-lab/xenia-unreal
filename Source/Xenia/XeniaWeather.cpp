#include "XeniaWeather.h"
#include "XeniaGameState.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaCave.h"
#include "XeniaAssetHub.h"
#include "XeniaFeel.h"
#include "XeniaFX.h"
#include "XeniaWorld.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaWeather, Log, All);

AXeniaWeather* XeniaWeather::Get(const UWorld* W)
{
	if (!W) return nullptr;
	if (TActorIterator<AXeniaWeather> It(const_cast<UWorld*>(W)); It) return *It;
	return nullptr;
}

AXeniaWeather* XeniaWeather::Spawn(UWorld* W)
{
	if (!W || Get(W)) return Get(W);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaWeather* A = W->SpawnActor<AXeniaWeather>(AXeniaWeather::StaticClass(), FTransform::Identity, SP);
	UE_LOG(LogXeniaWeather, Log, TEXT("XeniaWeather spawned"));
	return A;
}

EXeniaSky XeniaWeather::Kind(const UWorld* W) { const AXeniaWeather* A = Get(W); return A ? A->Sky() : EXeniaSky::Clear; }
float XeniaWeather::Rain(const UWorld* W) { const AXeniaWeather* A = Get(W); return A ? A->RainAmt() : 0.f; }
FVector XeniaWeather::Wind(const UWorld* W) { const AXeniaWeather* A = Get(W); return A ? A->WindVec() : FVector(120.f, 40.f, 0.f); }
float XeniaWeather::TempC(const UWorld* W) { const AXeniaWeather* A = Get(W); return A ? (float)A->TempC : 22.f; }
const TCHAR* XeniaWeather::Name(EXeniaSky K) { return K == EXeniaSky::Storm ? TEXT("Storm") : (K == EXeniaSky::Rain ? TEXT("Rain") : TEXT("Clear")); }
void XeniaWeather::Force(UWorld* W, EXeniaSky K, float RainAmt) { if (AXeniaWeather* A = Spawn(W)) A->Force(K, RainAmt); }
void XeniaWeather::ClearForce(UWorld* W) { if (AXeniaWeather* A = Get(W)) A->ClearForce(); }

AXeniaWeather::AXeniaWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetActorEnableCollision(false);
}

void AXeniaWeather::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) Think(0.f);
}

void AXeniaWeather::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaWeather, Kind);
	DOREPLIFETIME(AXeniaWeather, RainPct);
	DOREPLIFETIME(AXeniaWeather, WindYaw);
	DOREPLIFETIME(AXeniaWeather, WindKph);
	DOREPLIFETIME(AXeniaWeather, TempC);
}

FVector AXeniaWeather::WindVec() const
{
	const float Sp = WindKph * (100000.f / 3600.f);   // kph -> cm/s
	const float Yaw = WindYaw * (360.f / 256.f);
	return FRotator(0.f, Yaw, 0.f).Vector() * Sp;
}

void AXeniaWeather::Force(EXeniaSky K, float RainAmt)
{
	bForced = true;
	Kind = (uint8)K;
	const float R = RainAmt >= 0.f ? RainAmt : (K == EXeniaSky::Storm ? 1.f : (K == EXeniaSky::Rain ? 0.7f : 0.f));
	RainPct = (uint8)FMath::Clamp(FMath::RoundToInt(R * 255.f), 0, 255);
	if (K == EXeniaSky::Storm) { WindKph = 48; }
	else if (K == EXeniaSky::Rain) { WindKph = 22; }
	else WindKph = 6;
	SyncState();
	UE_LOG(LogXeniaWeather, Log, TEXT("XeniaWeather force %s rain=%.2f wind=%d kph temp=%d"), XeniaWeather::Name(K), R, (int32)WindKph, (int32)TempC);
}

void AXeniaWeather::ClearForce() { bForced = false; FrontI = -1; Think(0.f); }

void AXeniaWeather::SyncState()
{
	if (!HasAuthority()) return;
	const float Dark = GetWorld() ? XeniaCaves::DarkOf(GetWorld()) : 0.f;
	float T = FMath::Lerp(30.f, 8.f, Dark);
	if (Sky() == EXeniaSky::Storm) T -= 8.f;
	else if (Sky() == EXeniaSky::Rain) T -= 4.f;
	TempC = (int8)FMath::Clamp(FMath::RoundToInt(T), -10, 45);
	if (AXeniaGameState* GS = GetWorld() ? GetWorld()->GetGameState<AXeniaGameState>() : nullptr)
	{
		GS->WeatherKind = Kind;
		GS->RainPct = RainPct;
		GS->WindYaw = WindYaw;
		GS->WindKph = WindKph;
		GS->TempC = TempC;
	}
}

void AXeniaWeather::Think(float Dt)
{
	if (!HasAuthority() || bForced) { SyncState(); return; }
	UWorld* W = GetWorld();
	if (!W) return;
	const float Now = W->GetTimeSeconds();
	// a front lasts five minutes; the kind is a stable hash of the front index so every machine of a listen host agrees
	const int32 I = FMath::Max(0, (int32)(Now / 300.f));
	if (I != FrontI)
	{
		FrontI = I;
		const uint32 H = GetTypeHash(0x51E1A ^ (uint32)I * 2654435761u);
		const uint32 R = H % 100;
		EXeniaSky K = EXeniaSky::Clear;
		if (I > 0)
		{
			if (R < 8) K = EXeniaSky::Storm;
			else if (R < 28) K = EXeniaSky::Rain;
		}
		Kind = (uint8)K;
		RainPct = K == EXeniaSky::Storm ? 255 : (K == EXeniaSky::Rain ? (uint8)(160 + (H % 80)) : 0);
		WindYaw = (uint8)((H >> 8) & 255);
		WindKph = (uint8)(K == EXeniaSky::Storm ? 36 + (H % 20) : (K == EXeniaSky::Rain ? 14 + (H % 14) : 3 + (H % 8)));
		UE_LOG(LogXeniaWeather, Log, TEXT("XeniaWeather front=%d %s rain=%.2f wind=%d kph"), I, XeniaWeather::Name(K), RainAmt(), (int32)WindKph);
	}
	SyncState();
}

void AXeniaWeather::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasAuthority())
	{
		ThinkT -= Dt;
		if (ThinkT <= 0.f) { ThinkT = 1.f; Think(Dt); }
		// rain quietly puts fire out across the world, faster in a storm
		const float R = RainAmt();
		if (R > 0.05f)
		{
			DouseT -= Dt;
			if (DouseT <= 0.f)
			{
				DouseT = FMath::Lerp(2.2f, 0.7f, R);
				if (AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
				{
					const int32 N = V->BurningCount();
					if (N > 0)
					{
						// douse a growing share of the fires each pulse (storm almost puts a blaze out)
						const int32 Want = FMath::Max(1, FMath::RoundToInt(N * (0.12f + 0.5f * R)));
						TArray<FVector> Pts;
						for (const FVector_NetQuantize& P : V->FirePts) Pts.Add(P);
						for (int32 i = 0; i < Want && Pts.Num(); ++i)
						{
							const int32 K = FMath::RandRange(0, Pts.Num() - 1);
							V->DouseAt(Pts[K], 180.f + 80.f * R);
							Pts.RemoveAtSwap(K);
						}
					}
				}
			}
		}
	}
	if (GetNetMode() != NM_DedicatedServer) DrawRain(Dt);
}

void AXeniaWeather::DrawRain(float Dt)
{
	const float R = RainAmt();
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager : nullptr;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Cam || !Hub || !Hub->Sphere) return;
	static constexpr int32 MaxD = 70;
	if (Drops.Num() == 0)
	{
		UMaterialInterface* Base = XeniaFeel::LookMat(TEXT("M_XSmoke"));
		if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Xenia/Materials/M_XSmoke.M_XSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		for (int32 i = 0; i < MaxD; ++i)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Rain%d"), i));
			C->SetStaticMesh(Hub->Sphere);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(RootComponent);
			C->SetAbsolute(true, true, true);
			C->SetVisibility(false);
			C->RegisterComponent();
			if (Base)
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
				M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.65f, 0.8f));
				M->SetScalarParameterValue(TEXT("Opacity"), 0.35f);
				C->SetMaterial(0, M);
				DropMats.Add(M);
			}
			Drops.Add(C);
		}
	}
	const FVector Eye = Cam->GetCameraLocation();
	// the biome decides what the air carries: snow on the peaks, ash and embers over the Cinder Wastes, spores in the grove
	if ((AirFxScanT -= Dt) <= 0.f)
	{
		AirFxScanT = 0.5f;
		const EXeniaBiome B = XeniaWorld::BiomeAt(Eye.X, Eye.Y);
		AirFx = B == EXeniaBiome::FrozenPeaks ? 1 : B == EXeniaBiome::Volcanic ? 2 : B == EXeniaBiome::MushroomGrove ? 3 : 0;
		bAirUnder = XeniaCaves::Underground(GetWorld(), Eye);
		if (bAirUnder) AirFx = 0;   // nothing falls in a cave (and rain is off there too)
	}
	if (AirFx != AirFxShown && DropMats.Num() == Drops.Num())
	{
		AirFxShown = AirFx;
		for (int32 i = 0; i < DropMats.Num(); ++i) if (UMaterialInstanceDynamic* M = DropMats[i])
		{
			FLinearColor Col(0.55f, 0.65f, 0.8f); float Op = 0.35f;
			if (AirFx == 1) { Col = FLinearColor(0.95f, 0.97f, 1.f); Op = 0.85f; }
			else if (AirFx == 2) { const bool bEmber = i % 4 == 0; Col = bEmber ? FLinearColor(2.5f, 0.7f, 0.1f) : FLinearColor(0.16f, 0.14f, 0.13f); Op = bEmber ? 0.9f : 0.7f; }
			else if (AirFx == 3) { Col = FLinearColor(0.95f, 0.55f, 1.f); Op = 0.6f; }
			M->SetVectorParameterValue(TEXT("Color"), Col);
			M->SetScalarParameterValue(TEXT("Opacity"), Op);
		}
	}
	const bool bUnder = bAirUnder;
	const float Amt = bUnder ? 0.f : AirFx == 1 ? FMath::Max(0.35f, R) : AirFx == 2 ? 0.6f : AirFx == 3 ? 0.45f : R;
	if (Amt < 0.05f)
	{
		for (UStaticMeshComponent* C : Drops) if (C && C->IsVisible()) C->SetVisibility(false);
		return;
	}
	if (AirFx != 0)
	{
		// slow flakes and motes in a column round the view, swaying on the wind (embers and spores rise)
		const FVector Wd = WindVec();
		const int32 N = FMath::Clamp(FMath::RoundToInt(MaxD * Amt), 16, MaxD);
		const float Now = GetWorld()->GetTimeSeconds();
		for (int32 i = 0; i < MaxD; ++i)
		{
			UStaticMeshComponent* C = Drops[i];
			if (!C) continue;
			if (i >= N) { if (C->IsVisible()) C->SetVisibility(false); continue; }
			const float Seed = (float)((i * 1103515245u + 12345u) & 0xffff) / 65535.f;
			const bool bUp = AirFx == 3 || (AirFx == 2 && i % 4 == 0);
			const float Life = (bUp ? 6.f : 4.5f) + Seed * 3.f;
			const float U = FMath::Frac(Now / Life + Seed * 7.13f);
			const float Rad = 250.f + 1700.f * FMath::Frac(Seed * 5.7f);
			const float Ang = Seed * 2.f * PI;
			const float Sway = 120.f * FMath::Sin(Now * (0.8f + Seed) + Seed * 20.f);
			const FVector Drift = Wd * (U * Life * 0.15f) + FVector(Sway, Sway * 0.6f, 0.f);
			const float Z = bUp ? (-250.f + U * 1500.f) : (900.f - U * 1700.f);
			const FVector P = Eye + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, Z) + Drift;
			const float S = AirFx == 1 ? 0.07f : 0.05f;
			C->SetWorldTransform(FTransform(FRotator::ZeroRotator, P, FVector(S)));
			if (!C->IsVisible()) C->SetVisibility(true);
		}
		return;
	}
	const FVector Wd = WindVec();
	const int32 N = FMath::Clamp(FMath::RoundToInt(MaxD * (0.4f + 0.6f * R)), 16, MaxD);
	const float Fall = (Sky() == EXeniaSky::Storm ? 2800.f : 1800.f);
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < MaxD; ++i)
	{
		UStaticMeshComponent* C = Drops[i];
		if (!C) continue;
		if (i >= N) { if (C->IsVisible()) C->SetVisibility(false); continue; }
		// each drop lives in a looping column around the camera, advected by the wind
		const float Seed = (float)((i * 1103515245u + 12345u) & 0xffff) / 65535.f;
		const float Life = 0.7f + Seed * 0.5f;
		const float U = FMath::Frac(Now / Life + Seed * 7.13f);
		const float Rad = 400.f + 2200.f * FMath::Frac(Seed * 5.7f);
		const float Ang = Seed * 2.f * PI;
		const FVector Drift = Wd * (U * Life * 0.25f);
		const FVector P = Eye + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 900.f - U * 2200.f) + Drift;
		const float H = Sky() == EXeniaSky::Storm ? 1.1f : 0.7f;
		C->SetWorldTransform(FTransform(FRotator::ZeroRotator, P, FVector(0.04f, 0.04f, H)));
		if (!C->IsVisible()) C->SetVisibility(true);
	}
	// a few splash ticks on the ground in a storm
	if (Sky() == EXeniaSky::Storm && FMath::FRand() < 0.15f)
	{
		const FVector At = Eye + FVector(FMath::FRandRange(-800.f, 800.f), FMath::FRandRange(-800.f, 800.f), 0.f);
		AXeniaFX::Burst(GetWorld(), At - FVector(0, 0, 80), FLinearColor(0.4f, 0.55f, 0.75f), 18.f, 0.25f, 3);
	}
}
