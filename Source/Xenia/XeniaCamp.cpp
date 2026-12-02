#include "XeniaCamp.h"
#include "XeniaCave.h"
#include "XeniaRattler.h"
#include "XeniaRattlerAI.h"
#include "XeniaCharacter.h"
#include "XeniaLoot.h"
#include "XeniaGameState.h"
#include "XeniaGameMode.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaCamp, Log, All);

AXeniaCamp::AXeniaCamp()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	NestLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("NestLight"));
	NestLight->SetupAttachment(RootComponent);
	NestLight->SetRelativeLocation(FVector(0, 0, 120));
	NestLight->SetIntensity(9000.f);
	NestLight->SetAttenuationRadius(1400.f);
	NestLight->SetLightColor(FLinearColor(1.f, 0.35f, 0.08f));
	NestLight->SetCastShadows(false);
}

void AXeniaCamp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaCamp, CampIndex);
	DOREPLIFETIME(AXeniaCamp, bCleared);
	DOREPLIFETIME(AXeniaCamp, bAlert);
	DOREPLIFETIME(AXeniaCamp, bLeaderDead);
	DOREPLIFETIME(AXeniaCamp, Alive);
}

void AXeniaCamp::BeginPlay()
{
	Super::BeginPlay();
	BuildProps();
}

// Same layout on server and clients (seeded by camp index), so props need no replication.
void AXeniaCamp::BuildProps()
{
	if (bPropsBuilt) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	bPropsBuilt = true;
	FRandomStream S(4100 + CampIndex * 77);
	const bool bCave = Xenia::CampInCave(CampIndex);
	auto Add = [&](UStaticMesh* M, const FVector& Loc, const FVector& Sc, const FRotator& Rot, UMaterialInterface* Mat, bool bCollide)
	{
		if (!M) return (UStaticMeshComponent*)nullptr;
		// deterministic names on server and clients so players can stand on props in co-op
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("CampProp%d"), Props.Num()));
		C->SetNetAddressable();
		C->SetStaticMesh(M);
		C->SetupAttachment(RootComponent);
		C->SetRelativeLocation(Loc); C->SetRelativeRotation(Rot); C->SetRelativeScale3D(Sc);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(bCollide);
		C->RegisterComponent();
		// sit on the terrain
		FHitResult H;
		const FVector W = GetActorTransform().TransformPosition(Loc);
		FCollisionQueryParams Q; Q.AddIgnoredActor(this);
		const float Up = bCave ? 150.f : 1200.f;   // in a cave, start under the ceiling
		if (GetWorld()->LineTraceSingleByChannel(H, W + FVector(0, 0, Up), W - FVector(0, 0, 1500), ECC_WorldStatic, Q))
			C->SetWorldLocation(FVector(W.X, W.Y, H.ImpactPoint.Z + Loc.Z));
		Props.Add(C);
		return C;
	};
	// six cover rocks on a ring with wide gaps between them (cover for spitters and for the player,
	// never a wall: every rock is ~60 degrees from the next so there is always a way in)
	const int32 NumRocks = bCave ? 0 : 6;   // cave nests use the cave walls as cover
	for (int32 i = 0; i < NumRocks; ++i)
	{
		const float Ang = (i + S.FRandRange(-0.12f, 0.12f)) * 2.f * PI / NumRocks;
		const float R = S.FRandRange(1000.f, 1250.f);
		UStaticMesh* M = Hub->Rocks.Num() ? Hub->Rocks[S.RandRange(0, Hub->Rocks.Num() - 1)].Get() : Hub->Cube.Get();
		const float Sc = S.FRandRange(0.9f, 1.4f);
		Add(M, FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, -20.f), FVector(Sc, Sc, Sc * S.FRandRange(0.8f, 1.1f)), FRotator(0, S.FRandRange(0, 360), 0), Hub->RockMat, true);
	}
	// crystal spires (landmarks you can spot from afar)
	UMaterialInstanceDynamic* Glow = AXeniaFX::Glow(this, FLinearColor(1.f, 0.16f, 0.04f), 1.6f);
	for (int32 i = 0; i < (bCave ? 3 : 4); ++i)
	{
		const float Ang = S.FRandRange(0, 2 * PI);
		const float R = bCave ? S.FRandRange(250.f, 450.f) : S.FRandRange(300.f, 700.f);
		Add(Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get(), FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, 0), FVector(1.2f, 1.2f, bCave ? S.FRandRange(1.8f, 2.8f) : S.FRandRange(3.5f, 6.f)), FRotator(S.FRandRange(-12, 12), 0, S.FRandRange(-12, 12)), Glow, true);
	}
	// the nest: a glowing egg pile
	for (int32 i = 0; i < 6; ++i)
		Add(Hub->Sphere, FVector(S.FRandRange(-120, 120), S.FRandRange(-120, 120), 25.f), FVector(S.FRandRange(0.6f, 1.f)), FRotator::ZeroRotator, Glow, false);
}

AXeniaRattler* AXeniaCamp::SpawnMember(int32 Kind, const FVector2D& Offset)
{
	const bool bCave = Xenia::CampInCave(CampIndex);
	FVector P = GetActorLocation() + FVector(bCave ? Offset * 0.6f : Offset, 0.f);
	FHitResult H;
	if (GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, bCave ? 150 : 1500), P - FVector(0, 0, 2500), ECC_WorldStatic)) P = H.ImpactPoint;
	P.Z += Kind == (int32)ERattlerKind::Alpha ? 110.f : 80.f;
	const FTransform T(FRotator(0, FMath::FRand() * 360.f, 0), P);
	AXeniaRattler* R = GetWorld()->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!R) return nullptr;
	AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	const float Scale = GM ? 1.f + 0.35f * (GM->HumanCount() - 1) : 1.f;
	R->Setup((ERattlerKind)Kind, Scale, this, CampIndex);
	R->FinishSpawning(T);
	Members.Add(R);
	return R;
}

void AXeniaCamp::Populate()
{
	Members.Reset();
	bCleared = false; bAlert = false; bLeaderDead = false;
	AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	const int32 Humans = GM ? FMath::Max(1, GM->HumanCount()) : 1;
	const int32 Pack = Humans > 1 ? 5 : 3;   // co-op: bigger pack (and tougher, via Scale)
	// cave nests: the two shallower ones are leaderless broods, the deepest has an Alpha
	if (!Xenia::CampInCave(CampIndex) || CampIndex == Xenia::NumCamps - 1) SpawnMember((int32)ERattlerKind::Alpha, FVector2D(0, 0));
	else SpawnMember((int32)ERattlerKind::Biter, FVector2D(0, 0));
	for (int32 i = 0; i < Pack; ++i)
	{
		const float Ang = i * 2.f * PI / Pack;
		const int32 Kind = (i % 2 == 1) ? (int32)ERattlerKind::Spitter : (int32)ERattlerKind::Biter;
		SpawnMember(Kind, FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * 480.f);
	}
	Alive = (uint8)Members.Num();
	PopHumans = Humans;
	UE_LOG(LogXeniaCamp, Log, TEXT("XeniaCamp populate camp=%s members=%d humans=%d"), Xenia::CampName(CampIndex), Members.Num(), Humans);
}

void AXeniaCamp::Alert(AActor* Toward, const TCHAR* Why)
{
	if (bCleared) return;
	const bool bFirst = !bAlert;
	bAlert = true;
	int32 Biters = 0;
	for (TWeakObjectPtr<AXeniaRattler>& W : Members)
	{
		AXeniaRattler* R = W.Get();
		if (!R || R->Health <= 0.f) continue;
		if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(R->GetController()))
		{
			AI->Alert(Toward);
			if (R->Kind == ERattlerKind::Biter) AI->SetFlanker((Biters++ % 2) == 0);   // half the biters circle around
		}
	}
	if (bFirst)
	{
		UE_LOG(LogXeniaCamp, Log, TEXT("XeniaCamp alert camp=%s why=%s"), Xenia::CampName(CampIndex), Why);
		if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("%s is awake"), Xenia::CampName(CampIndex)));
	}
}

void AXeniaCamp::HearNoise(const FVector& Loc, float Radius, AActor* Source)
{
	if (bCleared || bAlert) return;
	if (XeniaCaves::Underground(GetWorld(), Loc) != Xenia::CampInCave(CampIndex)) return;   // rock between the layers swallows the sound
	const float D = Xenia::CampInCave(CampIndex) ? FVector::Dist(Loc, GetActorLocation()) * 1.6f : FVector::Dist2D(Loc, GetActorLocation());   // rock muffles
	if (D < Radius) Alert(Source, TEXT("gunfire"));
}

void AXeniaCamp::OnMemberHurt(AXeniaRattler* R, AXeniaCharacter* By)
{
	if (!bAlert) Alert(By, TEXT("hurt"));
}

void AXeniaCamp::OnMemberDied(AXeniaRattler* R, AXeniaCharacter* By)
{
	Members.RemoveAll([R](const TWeakObjectPtr<AXeniaRattler>& W) { return !W.IsValid() || W.Get() == R; });
	int32 N = 0;
	for (TWeakObjectPtr<AXeniaRattler>& W : Members) if (W.IsValid() && W->Health > 0.f) ++N;
	Alive = (uint8)N;
	AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const FVector At = R->GetActorLocation();
	if (R->Kind == ERattlerKind::Alpha)
	{
		bLeaderDead = true;
		// Halo rule: kill the leader and the pack panics
		for (TWeakObjectPtr<AXeniaRattler>& W : Members)
			if (AXeniaRattler* M = W.Get())
				if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(M->GetController())) AI->Flee(FMath::FRandRange(6.f, 8.f));
		if (GS) GS->ShowBanner(TEXT("ALPHA DOWN - THE PACK BREAKS"), 3.f);
		if (GS && By) GS->AddFeed(FString::Printf(TEXT("%s killed the %s Alpha"), *By->DisplayName(), Xenia::CampName(CampIndex)));
		UE_LOG(LogXeniaCamp, Log, TEXT("XeniaCamp alpha_down camp=%s fleeing=%d"), Xenia::CampName(CampIndex), N);
		AXeniaLootDrop::DropFor(GetWorld(), At, 2, 0, 1.f, TEXT("alpha"));
	}
	else
		AXeniaLootDrop::DropFor(GetWorld(), At, 0, 0, 0.18f, TEXT("pack"));

	if (N == 0 && !bCleared)
	{
		bCleared = true; bAlert = false;
		RespawnT = 150.f;
		if (GS) GS->ShowBanner(FString::Printf(TEXT("%s CLEARED"), *FString(Xenia::CampName(CampIndex)).ToUpper()), 3.5f);
		UE_LOG(LogXeniaCamp, Log, TEXT("XeniaCamp cleared camp=%s"), Xenia::CampName(CampIndex));
		AXeniaLootDrop::DropFor(GetWorld(), GetActorLocation() + FVector(0, 0, 40), 1, 0, 1.f, TEXT("camp_chest"));
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (!It->bIsBot && It->IsPlayerControlled()) { It->ClientCampCleared(CampIndex); It->TutEvent(1); if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 6000.f) It->LootRounds(45, TEXT("camp cache")); }
	}
}

void AXeniaCamp::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bPropsBuilt) BuildProps();
	// nest light: calm amber, angry red when awake, dark when cleared
	const float Pulse = 0.75f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * (bAlert ? 6.f : 1.5f));
	NestLight->SetIntensity(bCleared ? 0.f : 9000.f * Pulse);
	NestLight->SetLightColor(bAlert ? FLinearColor(1.f, 0.1f, 0.04f) : FLinearColor(1.f, 0.4f, 0.08f));
	if (!HasAuthority()) return;
	if (PopulateT > 0.f) { PopulateT -= Dt; if (PopulateT <= 0.f) Populate(); return; }
	if (bCleared)
	{
		RespawnT -= Dt;
		if (RespawnT <= 0.f)
		{
			// don't pop a pack on top of someone
			bool bNear = false;
			for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (!It->bIsBot && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 3000.f) bNear = true;
			if (bNear) RespawnT = 10.f; else Populate();
		}
		return;
	}
	// the second player joined while this camp was sleeping: grow the pack to co-op size
	if (!bAlert)
		if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>())
			if (GM->HumanCount() > PopHumans)
			{
				PopHumans = GM->HumanCount();
				SpawnMember((int32)ERattlerKind::Biter, FVector2D(-520.f, 260.f));
				SpawnMember((int32)ERattlerKind::Spitter, FVector2D(300.f, -520.f));
				int32 N = 0; for (TWeakObjectPtr<AXeniaRattler>& W : Members) if (W.IsValid() && W->Health > 0.f) ++N;
				Alive = (uint8)N;
				UE_LOG(LogXeniaCamp, Log, TEXT("XeniaCamp grow camp=%s members=%d humans=%d"), Xenia::CampName(CampIndex), N, PopHumans);
			}
	ScanT -= Dt;
	if (ScanT <= 0.f && !bAlert)
	{
		ScanT = 0.4f;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (!It->bIsBot && !It->bDead && (Xenia::CampInCave(CampIndex) ? (FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 1900.f && CaveCanSee(*It)) : (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 2600.f && !XeniaCaves::Underground(GetWorld(), It->GetActorLocation())))) { Alert(*It, TEXT("proximity")); break; }
	}
	// a pack that lost everyone calms down
	if (bAlert && ScanT <= 0.f)
	{
		ScanT = 1.f;
		bool bAny = false;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (!It->bIsBot && !It->bDead && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 7000.f) bAny = true;
		if (!bAny) bAlert = false;
	}
}

// cave nests only notice players they could actually see (rock between the nest and the surface blocks it)
bool AXeniaCamp::CaveCanSee(const AActor* A) const
{
	if (!A) return false;
	FCollisionObjectQueryParams Static(ECC_WorldStatic);
	FCollisionQueryParams Q(TEXT("NestSee"), true, this);
	Q.AddIgnoredActor(A);
	return !GetWorld()->LineTraceTestByObjectType(GetActorLocation() + FVector(0, 0, 150), A->GetActorLocation() + FVector(0, 0, 40), Static, Q);
}
