#include "XeniaWorkshop.h"
#include "XeniaPOI.h"
#include "XeniaBase.h"
#include "XeniaSites.h"
#include "XeniaPlanet.h"
#include "XeniaCharacter.h"
#include "XeniaExtract.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaWorkshop, Log, All);

AXeniaWorkshop::AXeniaWorkshop()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AXeniaWorkshop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaWorkshop, Kind);
}

const TCHAR* AXeniaWorkshop::KindName(int32 K)
{
	return K == 1 ? TEXT("the Gilder's Rest workshop") : TEXT("the Echo Spire outpost workshop");
}

const TCHAR* AXeniaWorkshop::KindBlurb(int32 K)
{
	return K == 1
		? TEXT("A payoff at the end of a loot run: craft a better gun, ammo or a part, and stash the extras.")
		: TEXT("Craft a better gun, ammo or a part, and stash extras in the crate. You can come back for them.");
}

AXeniaWorkshop* AXeniaWorkshop::Find(const UWorld* W, int32 K)
{
	if (!W) return nullptr;
	for (TActorIterator<AXeniaWorkshop> It(W); It; ++It) if (It->Kind == (uint8)K) return *It;
	return nullptr;
}

int32 AXeniaWorkshop::StationCount() const
{
	int32 N = 0;
	if (UWorld* W = GetWorld())
		for (TActorIterator<AXeniaPiece> It(W); It; ++It)
			if (It->bWorld && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 700.f) ++N;
	return N;
}

AXeniaPiece* AXeniaWorkshop::StationOf(uint8 Type) const
{
	AXeniaPiece* Best = nullptr; float BestD = 700.f;
	if (UWorld* W = GetWorld())
		for (TActorIterator<AXeniaPiece> It(W); It; ++It)
			if (It->bWorld && It->Type == Type)
			{
				const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (D < BestD) { BestD = D; Best = *It; }
			}
	return Best;
}

void AXeniaWorkshop::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (HasAuthority()) SpawnStations();
}

void AXeniaWorkshop::Build()
{
	const FLinearColor Cw(0.18f, 0.16f, 0.14f);
	const FLinearColor Ct(0.58f, 0.52f, 0.42f);
	const FLinearColor Cg(1.f, 0.55f, 0.15f);
	Wall = XeniaKit::MakeIsm(this, TEXT("ShopWall"), Cw, false, true);
	Tin = XeniaKit::MakeIsm(this, TEXT("ShopTin"), Ct, false, true);
	Glow = XeniaKit::MakeIsm(this, TEXT("ShopGlow"), Cg, true, false);
	// a low plinth, four posts, tin back and sides, open toward +X, a flat roof and a glowing sign
	XeniaKit::Box(Wall, FVector(0, 0, 8), FVector(1000, 720, 16));
	const float Hx = 470.f, Hy = 330.f;
	for (int32 k = 0; k < 4; ++k) XeniaKit::Box(Wall, FVector((k & 1) ? Hx : -Hx, (k & 2) ? Hy : -Hy, 190), FVector(18, 18, 360));
	XeniaKit::Box(Tin, FVector(-490, 0, 200), FVector(20, 720, 400));
	XeniaKit::Box(Tin, FVector(-20, 352, 200), FVector(920, 16, 400));
	XeniaKit::Box(Tin, FVector(-20, -352, 200), FVector(920, 16, 400));
	XeniaKit::Box(Tin, FVector(-10, 0, 410), FVector(1020, 760, 18));
	XeniaKit::Box(Glow, FVector(500, 0, 378), FVector(10, 700, 8));
	XeniaKit::Box(Wall, FVector(530, 380, 190), FVector(14, 14, 380));
	XeniaKit::Box(Glow, FVector(530, 380, 380), FVector(10, 90, 56));
	XeniaKit::Box(Tin, FVector(510, 0, 400), FVector(24, 760, 14));
	NumBoxes = 0;
	if (Wall) NumBoxes += Wall->GetInstanceCount();
	if (Tin) NumBoxes += Tin->GetInstanceCount();
	if (Glow) NumBoxes += Glow->GetInstanceCount();

	auto AddL = [this](const FVector& At, const FLinearColor& C, float I, float R)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetRelativeLocation(At);
		L->SetLightColor(C);
		L->SetIntensity(I);
		L->SetAttenuationRadius(R);
		L->SetCastShadows(false);
		L->RegisterComponent();
		Lights.Add(L); LightBase.Add(I);
	};
	AddL(FVector(0, 0, 340), FLinearColor(1.f, 0.6f, 0.25f), 3500.f, 900.f);
	AddL(FVector(530, 380, 400), FLinearColor(1.f, 0.55f, 0.15f), 1800.f, 500.f);
}

void AXeniaWorkshop::SpawnStations()
{
	const FTransform T = GetActorTransform();
	const float Yaw = GetActorRotation().Yaw;
	auto Put = [&](uint8 Type, const FVector& Local)
	{
		AXeniaPiece::SpawnWorld(GetWorld(), Type, T.TransformPosition(Local), Yaw);
	};
	Put(XeniaBase::P_Workbench, FVector(-260, 90, 24));
	Put(XeniaBase::P_WeaponBench, FVector(40, -200, 24));
	Put(XeniaBase::P_Crate, FVector(280, 110, 24));
}

int32 AXeniaWorkshop::SpawnAll(UWorld* W)
{
	if (!W || Find(W, 0) || Find(W, 1)) return 0;
	int32 N = 0;
	auto SpawnAt = [&](uint8 K, const FVector& At, float Yaw)
	{
		const FTransform T(FRotator(0, Yaw, 0), At);
		if (AXeniaWorkshop* S = W->SpawnActorDeferred<AXeniaWorkshop>(AXeniaWorkshop::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			S->Kind = K;
			UGameplayStatics::FinishSpawningActor(S, T);
			++N;
			UE_LOG(LogXeniaWorkshop, Log, TEXT("XeniaWorkshop spawn kind=%s at=%s"), K ? TEXT("town") : TEXT("outpost"), *At.ToCompactString());
		}
	};
	// Step 2: workshops stand where people settled (no landing any more): the outpost at the foot of Echo Spire, and the town
	if (AXeniaSite* Spire = AXeniaSite::Find(W, 2))
	{
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
		FVector At = Spire->GetActorTransform().TransformPosition(FVector(0.f, -2600.f, 0.f));   // out past the ramp's foot
		if (Pl) At.Z = Pl->GroundZ(At.X, At.Y);
		SpawnAt(0, At, (Spire->GetActorLocation() - At).Rotation().Yaw);
	}
	if (AXeniaSite* Town = AXeniaSite::Find(W, 1))
	{
		const FVector At = Town->GetActorTransform().TransformPosition(FVector(1400.f, 800.f, 20.f));
		const FVector Face = Town->GetActorLocation() - At;
		SpawnAt(1, At, Face.Rotation().Yaw);
	}
	UE_LOG(LogXeniaWorkshop, Log, TEXT("XeniaWorkshop ready n=%d"), N);
	return N;
}

void AXeniaWorkshop::Tick(float Dt)
{
	Super::Tick(Dt);
	Anim += Dt;
	if (HasAuthority())
	{
		ScanT += Dt;
		if (ScanT >= 0.5f)
		{
			ScanT = 0.f;
			Found.RemoveAll([](const TWeakObjectPtr<AXeniaCharacter>& C) { return !C.IsValid(); });
			for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			{
				AXeniaCharacter* C = *It;
				if (!XeniaHaul::IsHumanAlive(C) || FVector::Dist(C->GetActorLocation(), GetActorLocation()) > 900.f) continue;
				if (Found.Contains(C)) continue;
				Found.Add(C);
				C->ClientBaseMsg(FString::Printf(TEXT("DISCOVERED: %s. %s"), KindName(Kind), KindBlurb(Kind)), true);
				UE_LOG(LogXeniaWorkshop, Log, TEXT("XeniaWorkshop discovered %s by %s"), KindName(Kind), *C->DisplayName());
			}
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		for (int32 i = 0; i < Lights.Num(); ++i)
			if (Lights[i])
			{
				const float K = 0.82f + 0.18f * FMath::Sin(Anim * 3.1f + i * 1.4f) * FMath::Sin(Anim * 3.1f + i * 1.4f);
				Lights[i]->SetIntensity(LightBase[i] * K);
			}
	}
}
