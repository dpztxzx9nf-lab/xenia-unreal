#include "XeniaItems.h"
#include "XeniaVoxels.h"
#include "XeniaObjects.h"
#include "XeniaExtract.h"
#include "XeniaCharacter.h"
#include "XeniaRattler.h"
#include "XeniaGameMode.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "Xenia.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaItems, Log, All);

// ------------------------------------------------------------------ grenade
AXeniaGrenade::AXeniaGrenade()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	RootComponent = Ball;
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetCanEverAffectNavigation(false);
	Ball->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Ball);
	Light->SetIntensity(2500.f); Light->SetAttenuationRadius(350.f); Light->SetCastShadows(false);
	Light->SetLightColor(FLinearColor(1.f, 0.45f, 0.2f));
	InitialLifeSpan = 8.f;
}

void AXeniaGrenade::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		Ball->SetStaticMesh(Hub->Sphere);
		Ball->SetWorldScale3D(FVector(0.2f));
		Ball->SetMaterial(0, AXeniaFX::Glow(this, FLinearColor(1.f, 0.45f, 0.2f), 3.f));
	}
}

void AXeniaGrenade::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (Light) Light->SetIntensity(FMath::Frac(T * (T > Fuse - 0.6f ? 8.f : 3.f)) < 0.5f ? 3500.f : 600.f);
	if (!HasAuthority()) return;
	if (T >= Fuse) { Explode(); return; }
	Vel.Z -= 980.f * 1.6f * Dt;
	const FVector From = GetActorLocation(), To = From + Vel * Dt;
	FHitResult H; FCollisionQueryParams Q(TEXT("XeniaGrenade"), false, this);
	if (AActor* Th = Thrower.Get()) Q.AddIgnoredActor(Th);
	if (GetWorld()->SweepSingleByChannel(H, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.f), Q))
	{
		if (bWater) { SetActorLocation(H.Location); Explode(); return; }   // a flask breaks where it lands
		// bounce, losing most of the speed
		Vel = FMath::GetReflectionVector(Vel, H.ImpactNormal) * 0.35f;
		SetActorLocation(H.Location + H.ImpactNormal * 2.f);
		if (Vel.SizeSquared() < 60.f * 60.f) Vel = FVector::ZeroVector;
	}
	else SetActorLocation(To);
}

void AXeniaGrenade::Explode()
{
	const FVector At = GetActorLocation();
	AXeniaCharacter* By = Thrower.Get();
	if (bSmoke)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AXeniaSmoke>(AXeniaSmoke::StaticClass(), At, FRotator::ZeroRotator, SP);
		UE_LOG(LogXeniaItems, Log, TEXT("XeniaItem smoke pop by=%s at=%s"), By ? *By->DisplayName() : TEXT("-"), *At.ToCompactString());
		Destroy();
		return;
	}
	if (bWater)
	{
		const int32 Out = Splash(GetWorld(), At);
		UE_LOG(LogXeniaItems, Log, TEXT("XeniaItem water splash by=%s at=%s doused=%d"), By ? *By->DisplayName() : TEXT("-"), *At.ToCompactString(), Out);
		Destroy();
		return;
	}
	AController* Inst = By ? By->GetController() : nullptr;
	int32 Hits = 0;
	auto Blast = [&](AActor* A, const FVector& P)
	{
		const float D = FVector::Dist(P, At);
		if (D > Radius) return;
		FHitResult LH; FCollisionQueryParams LQ(TEXT("XeniaBlastLOS"), false, this); LQ.AddIgnoredActor(A);
		if (By) LQ.AddIgnoredActor(By);
		if (GetWorld()->LineTraceSingleByChannel(LH, At + FVector(0, 0, 30), P, ECC_WorldStatic, LQ)) return;   // behind rock or a wall
		const float Amount = Damage * (1.f - 0.6f * D / Radius);
		FDamageEvent Ev(UXeniaBlastDamage::StaticClass());
		A->TakeDamage(Amount, Ev, Inst, By ? (AActor*)By : (AActor*)this);
		++Hits;
	};
	XeniaObj::Radial(GetWorld(), At, Radius, Damage, By);   // v0.21: blasts break the world too
	if (AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld())) V->IgniteAt(At, 260.f);   // v0.22: a blast sets brush and wood alight
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) Blast(*It, It->GetActorLocation());
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (!It->bDead) Blast(*It, It->GetActorLocation());
	if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) GM->ReportNoise(At, 3200.f, By);
	UE_LOG(LogXeniaItems, Log, TEXT("XeniaItem grenade boom by=%s at=%s hits=%d"), By ? *By->DisplayName() : TEXT("-"), *At.ToCompactString(), Hits);
	MulticastBoom(At);
	Destroy();
}

int32 AXeniaGrenade::Splash(UWorld* W, const FVector& At)
{
	if (!W) return 0;
	int32 N = 0;
	if (AXeniaVoxelField* V = AXeniaVoxelField::Get(W)) N = V->DouseAt(At, SplashRadius);   // cells, world objects and base pieces
	if (AXeniaVoxelField* V = AXeniaVoxelField::Get(W)) V->MulticastSplash(At);
	return N;
}

void AXeniaGrenade::MulticastBoom_Implementation(FVector_NetQuantize At)
{
	AXeniaFX::Burst(GetWorld(), At, FLinearColor(1.f, 0.55f, 0.15f), 260.f, 0.35f, 1);
	AXeniaFX::Burst(GetWorld(), At, FLinearColor(1.f, 0.85f, 0.4f), 120.f, 0.5f, 12);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->KillConfirm, At, 1.f, 0.f);
}

// ------------------------------------------------------------------ deployable cover
AXeniaCover::AXeniaCover()
{
	bReplicates = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall"));
	Wall->SetupAttachment(RootComponent);
	Wall->SetCollisionProfileName(TEXT("BlockAll"));
	Wall->SetCanEverAffectNavigation(false);
	Trim = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trim"));
	Trim->SetupAttachment(RootComponent);
	Trim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Trim->SetCastShadow(false);
	InitialLifeSpan = Life;
}

void AXeniaCover::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		// engine cube is 100 cm: 3 m wide, 30 cm thick, 1.8 m tall
		Wall->SetStaticMesh(Hub->Cube); Wall->SetRelativeLocation(FVector(0, 0, 90)); Wall->SetRelativeScale3D(FVector(0.3f, 3.f, 1.8f));
		if (Hub->ColorMat) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hub->ColorMat, this); M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.22f, 0.24f, 0.29f)); Wall->SetMaterial(0, M); }
		Trim->SetStaticMesh(Hub->Cube); Trim->SetRelativeLocation(FVector(0, 0, 182)); Trim->SetRelativeScale3D(FVector(0.34f, 3.02f, 0.06f));
		Trim->SetMaterial(0, AXeniaFX::Glow(this, FLinearColor(0.3f, 0.9f, 1.f), 3.f));
	}
}

float AXeniaCover::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || Amount <= 0.f) return 0.f;
	HP -= Amount;
	if (HP <= 0.f)
	{
		UE_LOG(LogXeniaItems, Log, TEXT("XeniaItem cover destroyed at=%s"), *GetActorLocation().ToCompactString());
		Destroy();
	}
	return Amount;
}

// ------------------------------------------------------------------ item log
namespace XeniaItems
{
FString LogPath() { return FPaths::ProjectSavedDir() / TEXT("ItemLog") / TEXT("items.log"); }

void LogText(const FString& Line)
{
	if (!Xenia::IsServerProcess() && !FParse::Param(FCommandLine::Get(), TEXT("XeniaItemsTest"))) return;
	const FString P = LogPath();
	static bool bChecked = false;
	if (!bChecked)
	{
		bChecked = true;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(P), true);
		if (IFileManager::Get().FileSize(*P) > 20 * 1024 * 1024) IFileManager::Get().Move(*(P + TEXT(".1")), *P, true, true);   // keep one old file
	}
	const FString Out = FDateTime::UtcNow().ToIso8601() + TEXT(" ") + Line + LINE_TERMINATOR;
	FFileHelper::SaveStringToFile(Out, *P, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void Log(const AXeniaCharacter* Who, const TCHAR* What, const FXeniaItem& It, const FString& Extra)
{
	const FString Acct = Who && !Who->AccountId.IsEmpty() ? Who->AccountId : FString(TEXT("-"));
	const FString Line = FString::Printf(TEXT("%s acct=%s name=%s item=%s%s%s"), What, *Acct, Who ? *Who->DisplayName().Replace(TEXT(" "), TEXT("_")) : TEXT("-"), *Xenia::ItemLog(It), Extra.IsEmpty() ? TEXT("") : TEXT(" "), *Extra);
	UE_LOG(LogXeniaItems, Log, TEXT("XeniaItem %s"), *Line);
	LogText(Line);
}

int32 NewUid()
{
	static int32 Next = (int32)((FDateTime::UtcNow().ToUnixTimestamp() * 37) & 0x3fffffff) | 1;
	if (++Next <= 0) Next = 1;
	return Next;
}
}
