#include "XeniaLoot.h"
#include "XeniaVoxels.h"
#include "XeniaSites.h"
#include "XeniaBase.h"
#include "XeniaAssetHub.h"
#include "XeniaCharacter.h"
#include "XeniaFX.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "XeniaPhysics.h"
#include "XeniaPlanet.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaLoot, Log, All);

AXeniaLootDrop::AXeniaLootDrop()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	// v0.21: a drop is a real body: it falls, slides, settles on slopes and floats on the sea (server simulates)
	SetReplicateMovement(true);
	SetNetUpdateFrequency(10.f);
	UBoxComponent* B = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	B->SetBoxExtent(FVector(30.f, 30.f, 12.f));
	B->SetCollisionObjectType(ECC_WorldDynamic);   // the level's own meshes block WorldDynamic bodies (as they do the vehicles)
	B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	B->SetCollisionResponseToAllChannels(ECR_Block);
	B->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);     // walk over it, never shoved; overlap fires pickup
	B->SetGenerateOverlapEvents(true);
	B->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	B->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	B->SetCanEverAffectNavigation(false);
	B->BodyInstance.bLockXRotation = true; B->BodyInstance.bLockYRotation = true; B->BodyInstance.bLockZRotation = true;
	B->BodyInstance.DOFMode = EDOFMode::SixDOF;   // the light pillar stays upright
	B->SetIsReplicated(true);
	Body = B;
	RootComponent = B;
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(RootComponent);
	GunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GunMesh"));
	GunMesh->SetupAttachment(Pivot);
	GunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunMesh->SetCanEverAffectNavigation(false);
	Pillar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pillar"));
	Pillar->SetupAttachment(RootComponent);
	Pillar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pillar->SetCanEverAffectNavigation(false);
	Pillar->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(0, 0, 80));
	Light->SetAttenuationRadius(500.f);
	Light->SetCastShadows(false);
	InitialLifeSpan = 150.f;
	NetCullDistanceSquared = 15000.f * 15000.f;
}

void AXeniaLootDrop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaLootDrop, Gun);
	DOREPLIFETIME(AXeniaLootDrop, For);
	DOREPLIFETIME(AXeniaLootDrop, ItemKind);
	DOREPLIFETIME(AXeniaLootDrop, ItemCount);
}

void AXeniaLootDrop::BeginPlay()
{
	Super::BeginPlay();
	Build();
	if (Body) Body->OnComponentBeginOverlap.AddDynamic(this, &AXeniaLootDrop::OnBodyOverlap);
	if (HasAuthority() && Body)
	{
		XeniaPhysics::ApplyMaterial(Body, XeniaPhysics::PM_Wood, 60.f * 60.f * 24.f * 0.25f);   // a light case: ~5 kg, floats
		Body->SetSimulatePhysics(true);
		Body->SetEnableGravity(false);
		Body->SetPhysicsLinearVelocity(FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 220.f));   // a little pop out of the corpse
	}
}
void AXeniaLootDrop::OnRep_Gun() { bBuilt = false; Build(); }

void AXeniaLootDrop::Build()
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub || bBuilt) return;
	bBuilt = true;
	const FLinearColor C = ItemKind ? Xenia::ItemColor(Xenia::MakeItem(ItemKind, 1)) : Xenia::RarityColor(Gun.Rarity);
	if (ItemKind)
	{
		// heals and gadgets: a small glowing canister
		GunMesh->SetStaticMesh(ItemKind == Xenia::IT_Grenade ? Hub->Sphere.Get() : Hub->Cylinder.Get());
		GunMesh->SetRelativeScale3D(ItemKind == Xenia::IT_Grenade ? FVector(0.35f) : FVector(0.28f, 0.28f, 0.45f));
		GunMesh->SetRelativeLocation(FVector(0, 0, 55));
		GunMesh->SetMaterial(0, AXeniaFX::Glow(this, C, 2.5f));
	}
	else
	{
	if (Hub->GunMesh) GunMesh->SetStaticMesh(Hub->GunMesh);
	const FVector Scales[] = { FVector(1.6f), FVector(2.1f, 1.25f, 2.f), FVector(1.45f, 2.1f, 1.5f) };
	GunMesh->SetRelativeScale3D(Scales[FMath::Clamp<int32>(Gun.Type, 0, 2)]);
	GunMesh->SetRelativeLocation(FVector(0, 0, 70));
	}
	if (Hub->Cylinder)
	{
		Pillar->SetStaticMesh(Hub->Cylinder);
		const float Tall = 3.f + Gun.Rarity * 2.f;   // rarer = taller beam, visible from farther
		Pillar->SetRelativeScale3D(FVector(0.12f + 0.03f * Gun.Rarity, 0.12f + 0.03f * Gun.Rarity, Tall));
		Pillar->SetRelativeLocation(FVector(0, 0, Tall * 50.f));
		Pillar->SetMaterial(0, AXeniaFX::Glow(this, C, 1.1f + Gun.Rarity * 0.35f));
	}
	Light->SetLightColor(C);
	Light->SetIntensity(4000.f + 3000.f * Gun.Rarity);
}

void AXeniaLootDrop::TryPickup(AXeniaCharacter* P)
{
	if (!HasAuthority() || PickT > 0.f || !P) return;
	if (P->bDead || P->bIsBot || !P->IsPlayerControlled()) return;
	if (For && For != P) return;
	if (FVector::DistSquared2D(P->GetActorLocation(), GetActorLocation()) > 170.f * 170.f || FMath::Abs(P->GetActorLocation().Z - GetActorLocation().Z) > 260.f) return;
	if (P->bItems)
	{
		// v0.8: a real item goes in your hotbar / backpack (and drops if you go down); a full backpack leaves it here
		const FXeniaItem Got = !Full.IsEmpty() ? Full : (ItemKind ? Xenia::MakeItem(ItemKind, ItemCount) : Xenia::MakeGunItem(Gun));
		if (!P->AddItem(Got, TEXT("pickup"))) { if (P->FullMsgT <= 0.f) { P->FullMsgT = 4.f; P->ClientBaseMsg(TEXT("Backpack full: store items in your Storage Crate or drop one (Tab)"), false); } return; }
		if (Got.Kind == Xenia::IT_Gun) P->NoteKnownGun(Got.Gun);
		UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot pickup %s by %s"), *Xenia::ItemLabel(Got), *P->DisplayName());
		Destroy();
		return;
	}
	if (ItemKind) return;   // heals and gadgets only exist for players on real items
	const bool bCarry = AXeniaBase::Get(GetWorld()) != nullptr;
	if (bCarry) P->CarryGuns.Add(Gun);
	P->NoteKnownGun(Gun);
	P->ClientGetLoot(Gun, bCarry);
	UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot pickup %s %s %s %s by %s"), Xenia::RarityName(Gun.Rarity), *Xenia::GunName(Gun), Xenia::GunPerkName(Gun.Perk), *GetName(), *P->DisplayName());
	Destroy();
}

void AXeniaLootDrop::ScanOverlaps()
{
	if (!HasAuthority() || PickT > 0.f || !Body) return;
	TArray<AActor*> Hit;
	Body->GetOverlappingActors(Hit, AXeniaCharacter::StaticClass());
	for (AActor* A : Hit)
	{
		TryPickup(Cast<AXeniaCharacter>(A));
		if (!IsValid(this)) return;
	}
}

void AXeniaLootDrop::OnBodyOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	(void)Overlapped; (void)OtherComp; (void)BodyIndex; (void)bFromSweep; (void)Sweep;
	TryPickup(Cast<AXeniaCharacter>(Other));
}

void AXeniaLootDrop::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; PickT -= Dt;
	if (Pivot)
	{
		Pivot->SetRelativeRotation(FRotator(0, T * 70.f, 0));
		Pivot->SetRelativeLocation(FVector(0, 0, FMath::Sin(T * 2.2f) * 10.f));
	}
	// a listen-server host still has the second player's instanced drop in its world: hide it locally
	const bool bMine = !For || For->IsLocallyControlled();
	if (bMine != !IsHidden()) SetActorHiddenInGame(!bMine);
	bool bAwake = false;
	// lean server: ground is only built near players; hold a drop frozen until its ground exists
	if (HasAuthority() && Body)
		if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld()))
		{
			const bool bHeld = V->HoldsGroundAt(Body->GetComponentLocation());
			if (!bHeld && !bAwaitGround && Body->IsSimulatingPhysics()) { bAwaitGround = true; Body->SetSimulatePhysics(false); }
			else if (bHeld && bAwaitGround) { bAwaitGround = false; Body->SetSimulatePhysics(true); Body->WakeRigidBody(); StillT = 0.f; }
			if (bAwaitGround) return;
		}
	if (HasAuthority() && Body && Body->IsSimulatingPhysics() && Body->RigidBodyIsAwake())
	{
		bAwake = true;
		XeniaPhysics::ApplyBodyForces(Body, Body->GetComponentLocation(), 15.f, Dt, 0.55f);
		const FVector BL = Body->GetComponentLocation();
		const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
		const bool bWet = Pl && Pl->WaterDepthAt(BL) > 0.f;
		// at rest on dry ground for half a second: sleep (in the water it keeps bobbing)
		if (!bWet && T > 1.f && Body->GetPhysicsLinearVelocity().SizeSquared() < 15.f * 15.f) { StillT += Dt; if (StillT > 0.5f) { Body->PutRigidBodyToSleep(); bAwake = false; } } else StillT = 0.f;
		if (BL.Z < AXeniaVoxelField::OZ - 2000.f)   // under the bedrock (deep caves run hundreds of metres under the land)
		 { UE_LOG(LogXeniaLoot, Warning, TEXT("XeniaLoot fell out of the world at=%s"), *BL.ToCompactString()); Destroy(); return; }
	}
	if (HasAuthority() && PickT <= 0.f) ScanOverlaps();
	// v0.22: once it has settled on dry ground, stop Ticking; pickup is overlap-driven, not a world scan
	if (HasAuthority() && !bAwake && PickT <= 0.f && Body && (!Body->IsSimulatingPhysics() || !Body->RigidBodyIsAwake()))
	{
		Body->UpdateOverlaps();
		ScanOverlaps();
		if (!IsValid(this)) return;
		SetActorTickEnabled(false);
	}
}

int32 AXeniaLootDrop::LiveCount(UWorld* W)
{
	int32 N = 0;
	for (TActorIterator<AXeniaLootDrop> It(W); It; ++It) ++N;
	return N;
}

void AXeniaLootDrop::DropFor(UWorld* W, const FVector& Loc, int32 MinRarity, int32 Luck, float Chance, const TCHAR* Why)
{
	if (!W) return;
	// DESIGN item 1: rarer the farther from town (never better next to it): a floor of Uncommon from ~1.5 km, Rare
	// near 3.2 km, and up to three more luck rolls
	const float FarK = AXeniaSite::FarOut(W, Loc);
	FarRoll(FarK, MinRarity, Luck);
	static FRandomStream R(FPlatformTime::Cycles());
	TArray<AXeniaCharacter*> Humans;
	for (TActorIterator<AXeniaCharacter> It(W); It; ++It) if (!It->bIsBot && It->IsPlayerControlled()) Humans.Add(*It);
	const bool bCoop = Humans.Num() > 1;
	int32 i = 0;
	for (AXeniaCharacter* H : Humans)
	{
		if (R.FRand() > Chance) continue;
		const FXeniaGun G = Xenia::RollGun(R, MinRarity, Luck + (bCoop ? 1 : 0));
		const FVector Off = bCoop ? FVector(0, (i++ == 0 ? -90.f : 90.f), 0) : FVector::ZeroVector;
		// settle on the ground (the corpse may have died mid-lunge or on a slope)
		FVector At = Loc + Off;
		{
			FHitResult GH; FCollisionQueryParams GQ(TEXT("LootGround"), false);
			for (AXeniaCharacter* HH : Humans) GQ.AddIgnoredActor(HH);
			if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 300), At - FVector(0, 0, 3000), ECC_WorldStatic, GQ)) At = GH.ImpactPoint + FVector(0, 0, 30);
		}
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AXeniaLootDrop* D = W->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(At));
		if (!D) continue;
		D->Gun = G;
		if (bCoop)
		{
			// instanced: each player sees and gets only their own roll
			D->For = H;
			D->SetOwner(H->GetController());
			D->bOnlyRelevantToOwner = true;
		}
		D->FinishSpawning(FTransform(At));
		UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot drop why=%s far=%.2f rarity=%s gun=%s perk=%s for=%s"), Why, FarK, Xenia::RarityName(G.Rarity), *Xenia::GunName(G), Xenia::GunPerkName(G.Perk), *H->DisplayName());
	}
	// v0.8: a heal or gadget alongside (camps, Alphas, caches, raids)
	DropItemFor(W, Loc + FVector(70, 0, 0), FMath::Min(1.f, 0.25f + Chance * 0.6f), Why);
}

void AXeniaLootDrop::DropItemFor(UWorld* W, const FVector& Loc, float Chance, const TCHAR* Why)
{
	if (!W) return;
	static FRandomStream R(FPlatformTime::Cycles() ^ 0x5eed);
	TArray<AXeniaCharacter*> Humans;
	for (TActorIterator<AXeniaCharacter> It(W); It; ++It) if (!It->bIsBot && It->IsPlayerControlled() && It->bItems) Humans.Add(*It);
	const bool bCoop = Humans.Num() > 1;
	for (AXeniaCharacter* H : Humans)
	{
		if (R.FRand() > Chance) continue;
		// weighted: shield cells and stims are common, med kits and grenades less, cover rare
		const float Roll = R.FRand();
		const uint8 K = Roll < 0.28f ? Xenia::IT_Shield : (Roll < 0.52f ? Xenia::IT_Stim : (Roll < 0.74f ? Xenia::IT_MedKit : (Roll < 0.92f ? Xenia::IT_Grenade : Xenia::IT_Cover)));
		FVector At = Loc;
		{
			FHitResult GH; FCollisionQueryParams GQ(TEXT("LootGround"), false);
			for (AXeniaCharacter* HH : Humans) GQ.AddIgnoredActor(HH);
			if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 300), At - FVector(0, 0, 3000), ECC_WorldStatic, GQ)) At = GH.ImpactPoint + FVector(0, 0, 30);
		}
		AXeniaLootDrop* D = W->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(At));
		if (!D) continue;
		D->ItemKind = K; D->ItemCount = 1;
		if (bCoop) { D->For = H; D->SetOwner(H->GetController()); D->bOnlyRelevantToOwner = true; }
		D->FinishSpawning(FTransform(At));
		UE_LOG(LogXeniaLoot, Log, TEXT("XeniaLoot item drop why=%s item=%s for=%s"), Why, Xenia::ItemName(K), *H->DisplayName());
	}
}

bool AXeniaLootDrop::IsSettled() const { return Body && (!Body->IsSimulatingPhysics() || !Body->IsAnyRigidBodyAwake() || Body->GetPhysicsLinearVelocity().Size() < 20.f); }
