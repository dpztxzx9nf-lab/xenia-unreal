#include "XeniaCharacter.h"
#include "XeniaObjects.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "XeniaWorld.h"
#include "XeniaBuggy.h"
#include "XeniaRattler.h"
#include "XeniaWildlife.h"
#include "Components/BoxComponent.h"
#include "XeniaExtract.h"
#include "XeniaSynth.h"
#include "XeniaTelemetry.h"
#include "XeniaSettings.h"
#include "XeniaBag.h"
#include "Misc/CommandLine.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaOreNode.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaPhysics.h"
#include "XeniaGameMode.h"
#include "EngineUtils.h"
#include "XeniaGameState.h"
#include "XeniaSave.h"
#include "NavigationInvokerComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/SkeletalMesh.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "XeniaCave.h"
#include "XeniaWeather.h"
#include "XeniaBase.h"
#include "XeniaPlayerController.h"
#include "XeniaLoot.h"
#include "Components/InputComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "XeniaFeel.h"
#include "XeniaItems.h"
#include "XeniaWildlife.h"
#include "GameFramework/GameModeBase.h"

static const FLinearColor TracerCol(0.25f, 0.95f, 1.0f);
static const FLinearColor BeamCol(1.0f, 0.55f, 0.1f);
static const FLinearColor FleshCol(1.f, 0.45f, 0.08f);
static const FLinearColor BloodCol(1.f, 0.15f, 0.1f);

AXeniaCharacter::AXeniaCharacter()
{
	bReplicates = true;
	SetReplicateMovement(true);
	NavInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavInvoker"));
	NavInvoker->SetGenerationRadii(4000.f, 6000.f);
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	M->RotationRate = FRotator(0, 720, 0);
	M->MaxWalkSpeed = 600.f;
	M->MaxWalkSpeedCrouched = 280.f;
	Pouch.SetNumZeroed(Xenia::NumAmmo);
	M->GetNavAgentPropertiesRef().bCanCrouch = true;
	M->SetCrouchedHalfHeight(60.f);
	M->JumpZVelocity = 720.f;
	M->AirControl = 0.45f;
	M->GravityScale = 1.6f;
	M->MaxAcceleration = 4096.f;
	M->BrakingDecelerationWalking = 3000.f;
	M->GroundFriction = 10.f;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(RootComponent);
	Boom->TargetArmLength = 380.f;
	Boom->SocketOffset = FVector(0, 70, 60);
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = true;     // a little weight on the camera (position only: rotation lag would fight the aim)
	Boom->CameraLagSpeed = 16.f;
	Boom->CameraLagMaxDistance = 45.f;
	Boom->ProbeSize = 10.f;

	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Cam->bUsePawnControlRotation = false;
	Cam->FieldOfView = 90.f;

	Lamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetRelativeLocation(FVector(25, 0, 72));
	Lamp->SetIntensity(0.f);
	Lamp->SetAttenuationRadius(3600.f);
	Lamp->SetInnerConeAngle(16.f);
	Lamp->SetOuterConeAngle(42.f);   // a soft wide pool on the ground, not a hard disc
	Lamp->SetLightColor(FLinearColor(1.f, 0.93f, 0.82f));
	Lamp->SetCastShadows(false);
	Lamp->SetVisibility(false);
	// v0.11: the lamp itself glows, so a lit player can be spotted from far away
	LampLens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LampLens"));
	LampLens->SetupAttachment(Lamp);
	LampLens->SetRelativeScale3D(FVector(0.09f));
	LampLens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LampLens->SetCastShadow(false);
	LampLens->SetCanEverAffectNavigation(false);
	LampLens->SetVisibility(false);

	GetMesh()->SetRelativeLocation(FVector(0, 0, -96));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
	Gun->SetCanEverAffectNavigation(false);
	Gun->SetupAttachment(GetMesh(), TEXT("HandGrip_R"));
	Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetCanEverAffectNavigation(false);
	Beam->SetupAttachment(RootComponent);
	Beam->SetUsingAbsoluteLocation(true);
	Beam->SetUsingAbsoluteRotation(true);
	Beam->SetUsingAbsoluteScale(true);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	Beam->SetVisibility(false);

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(RootComponent);
	MuzzleLight->SetIntensity(0.f);
	MuzzleLight->SetAttenuationRadius(600.f);
	MuzzleLight->SetLightColor(FLinearColor(0.4f, 0.9f, 1.f));
	MuzzleLight->SetCastShadows(false);

	BeamAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BeamAudio"));
	BeamAudio->SetupAttachment(RootComponent);
	BeamAudio->bAutoActivate = false;
}

void AXeniaCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaCharacter, Health);
	DOREPLIFETIME(AXeniaCharacter, Vehicle);
	DOREPLIFETIME(AXeniaCharacter, MaxHealth);
	DOREPLIFETIME(AXeniaCharacter, bDead);
	DOREPLIFETIME(AXeniaCharacter, Ore);
	DOREPLIFETIME(AXeniaCharacter, OreCount);
	DOREPLIFETIME(AXeniaCharacter, WoodCount);
	DOREPLIFETIME(AXeniaCharacter, StoneCount);
	DOREPLIFETIME(AXeniaCharacter, Kills);
	DOREPLIFETIME(AXeniaCharacter, Deaths);
	DOREPLIFETIME(AXeniaCharacter, Loadout);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, bBeamOn, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BeamEnd, COND_SkipOwner);
	DOREPLIFETIME(AXeniaCharacter, bIsBot);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Bank, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Carry, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Tut, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, TutMined, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BagAt, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BagUntil, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BagWhat, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, EmberT);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Mag, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Rounds, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BeamWear, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, bFuseArc);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, ShotsTaken, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, bReloading);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Pouch, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Inv, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Stash, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, Blueprint, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, HotSel);
	DOREPLIFETIME(AXeniaCharacter, HeldTool);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, bItems, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, bHoldingGun);
	DOREPLIFETIME(AXeniaCharacter, Shield);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, ItemUseT, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, ItemUseDur, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, StimT, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, ProtectLeft);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, PackSlots, COND_OwnerOnly);
	DOREPLIFETIME(AXeniaCharacter, CurAttach);
	DOREPLIFETIME(AXeniaCharacter, CurParts);
	DOREPLIFETIME(AXeniaCharacter, bLampOn);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, SpawnPick, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, bHasBedroll, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AXeniaCharacter, BedrollAt, COND_OwnerOnly);
}

void AXeniaCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		if (Hub->Cylinder) Beam->SetStaticMesh(Hub->Cylinder);
		if (Hub->BeamLoop) { BeamAudio->SetSound(Hub->BeamLoop); BeamAudio->SetVolumeMultiplier(0.35f); }
		Beam->SetMaterial(0, AXeniaFX::Glow(this, BeamCol, 4.f));
		if (Hub->Sphere) { LampLens->SetStaticMesh(Hub->Sphere); LampLens->SetMaterial(0, AXeniaFX::Glow(this, FLinearColor(1.f, 0.93f, 0.8f), 60.f)); }
	}
	ApplyLook();
	if (IsLocallyControlled() && !bIsBot && GetNetMode() != NM_DedicatedServer) { XeniaFeel::ApplyWorldLook(GetWorld()); XeniaFeel::ApplyCameraPost(Cam); }
}

void AXeniaCharacter::ApplyLook()
{
	RefreshWeapon();
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	const int32 Body = Loadout.Body;
	if (AppliedBody != Body)
	{
		USkeletalMesh* SM = (Body == 1 && Hub->CharMeshAlt) ? Hub->CharMeshAlt.Get() : Hub->CharMesh.Get();
		if (SM) GetMesh()->SetSkeletalMesh(SM);
		if (Hub->CharAnim) GetMesh()->SetAnimInstanceClass(Hub->CharAnim);
		AppliedBody = Body;
	}
	// flat stylized suit colors (ink outlines come from the post-process pass)
	for (int32 i = 0; i < GetMesh()->GetNumMaterials() && Hub->ColorMat; ++i)
	{
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(GetMesh()->GetMaterial(i));
		if (!MID || MID->Parent != Hub->ColorMat) { MID = UMaterialInstanceDynamic::Create(Hub->ColorMat, this); GetMesh()->SetMaterial(i, MID); }
		MID->SetVectorParameterValue(TEXT("Color"), (i % 2) ? Xenia::SuitColor(Loadout.Suit) : Xenia::AccentColor(Loadout.Accent));
	}
	static UStaticMesh* Launcher = nullptr;
	if (!Launcher) Launcher = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Weapons/GrenadeLauncher/Meshes/SM_GrenadeLauncher.SM_GrenadeLauncher"));
	const int32 WT = FMath::Clamp<int32>(WeaponType(), 0, Xenia::NumWeapons - 1);
	if (WT == Xenia::W_Thumper && Launcher) Gun->SetStaticMesh(Launcher);
	else if (Hub->GunMesh) Gun->SetStaticMesh(Hub->GunMesh);
	// v0.23 playtest: the body mesh has no HandGrip_R socket, so the gun hung from the feet like a stick.
	// Put it in the right hand bone instead (pointing forward along the hand).
	if (GetMesh()->GetSkeletalMeshAsset() && !GetMesh()->DoesSocketExist(TEXT("HandGrip_R")) && GetMesh()->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
	{
		if (Gun->GetAttachSocketName() != FName(TEXT("hand_r"))) Gun->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
		Gun->SetRelativeLocation(FVector(-8.f, 4.f, 2.f));
		Gun->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	}
	else
	{
		Gun->SetRelativeLocation(FVector::ZeroVector);
		Gun->SetRelativeRotation(FRotator::ZeroRotator);
	}
	// v0.10: one silhouette per job: stubby scattergun, long bolt rifle, compact SMG, chunky caster, fat launcher
	const FVector GunScale[Xenia::NumWeapons] = { FVector(1.f), FVector(1.35f, 0.78f, 1.3f), FVector(0.85f, 1.5f, 0.9f), FVector(0.8f, 0.62f, 0.85f), FVector(1.25f, 0.95f, 1.25f), Launcher ? FVector(1.f) : FVector(1.6f, 0.9f, 1.6f) };
	Gun->SetRelativeScale3D(GunScale[WT]);
}

void AXeniaCharacter::SetLoadoutServer(const FXeniaLoadout& L)
{
	const FString AccountName = Loadout.Name;
	const FXeniaLoadout Before = Loadout;
	Loadout = L;
	if (bItems)
	{
		// v0.8: the gun in your hands is the hotbar item, never whatever the loadout screen says (no free spawns)
		Loadout.Weapon = Before.Weapon; Loadout.bLootGun = Before.bLootGun; Loadout.Gun = Before.Gun;
	}
	// v0.13 fix (Brock's "0 / 0 LIGHT AMMO" in a raid): these clamps used to read the client's L, which undid the
	// line above. Every join or rejoin (the client sends its menu loadout, a VX-9 Rifle) turned the gun in your hands
	// into a rifle on paper: light ammo, the rifle's magazine, an empty light pouch, while you held another gun.
	Loadout.Weapon = FMath::Min<uint8>(Loadout.Weapon, Xenia::NumWeapons - 1);
	Loadout.Perk = FMath::Min<uint8>(L.Perk, Xenia::NumPerks - 1);
	Loadout.Gun.Maker = FMath::Min<uint8>(Loadout.Gun.Maker, Xenia::NumMakers - 1);
	Loadout.Gun.Type = FMath::Min<uint8>(Loadout.Gun.Type, Xenia::NumWeapons - 1);
	Loadout.Gun.Rarity = FMath::Min<uint8>(Loadout.Gun.Rarity, Xenia::NumRarities - 1);
	Loadout.Gun.Perk = FMath::Min<uint8>(Loadout.Gun.Perk, Xenia::NumGunPerks - 1);
	// a joined client may only use loot guns its sealed profile vouched for or the host issued this session
	if (!bItems && Loadout.bLootGun && !bIsBot && IsPlayerControlled() && !IsLocallyControlled() && !KnownGuns.Contains(Loadout.Gun))
	{
		UE_LOG(LogTemp, Warning, TEXT("XeniaTrust %s loot gun not vouched for: using the stock weapon"), *L.Name);
		Loadout.bLootGun = false;
	}
	Loadout.UpPlating = FMath::Min<uint8>(L.UpPlating, XeniaBase::MaxGear);
	Loadout.UpBeam = FMath::Min<uint8>(L.UpBeam, XeniaBase::MaxGear);
	Loadout.UpTuning = FMath::Min<uint8>(L.UpTuning, XeniaBase::MaxGear);
	Loadout.Name = L.Name.TrimStartAndEnd().Left(16);
	if (Loadout.Name.IsEmpty()) Loadout.Name = TEXT("Prospector");
	if (bServerLedger)
	{
		// always-on server: the account decides the name and the gear levels (unique names, crafted on this server)
		Loadout.Name = AccountName;
		Loadout.UpPlating = (uint8)SrvGear[0]; Loadout.UpBeam = (uint8)SrvGear[1]; Loadout.UpTuning = (uint8)SrvGear[2];
	}
	else
	// two players with the same name read badly in the kill feed
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (*It != this && It->Loadout.Name == Loadout.Name) { Loadout.Name = Loadout.Name.Left(14) + TEXT(" 2"); break; }
	ApplyStats();
	ApplyLook();
	if (!bItems) ReseatMag();
	else if (HasAuthority()) SyncPouch();   // the reserve follows the gun actually in your hands
}

void AXeniaCharacter::ServerSetLoadout_Implementation(const FXeniaLoadout& L) { if (RpcGate(TEXT("ServerSetLoadout"))) SetLoadoutServer(L); }

void AXeniaCharacter::SendSavedLoadout()
{
	const FXeniaLoadout& L = UXeniaSave::Get()->Loadout;
	SyncBank();
	if (HasAuthority()) { SetLoadoutServer(L); return; }
	Loadout = L;
	ApplyLook(); ServerSetLoadout(L);
}

void AXeniaCharacter::RefreshWeapon()
{
	CurWeapon = Loadout.bLootGun ? Xenia::GunStats(Loadout.Gun) : Xenia::Weapon(Loadout.Weapon);
	if (CurAttach) Xenia::ApplyAttach(CurWeapon, CurAttach);
	if (CurParts) Xenia::ApplyParts(CurWeapon, CurParts);   // v0.11 weapon parts
}

FString AXeniaCharacter::WeaponLabel() const
{
	if (bItems) { const FXeniaItem* H = Held(); return H ? Xenia::ItemLabel(*H) : FString(TEXT("Empty hands")); }
	if (!Loadout.bLootGun) return Xenia::Weapon(Loadout.Weapon).Name;
	return FString::Printf(TEXT("%s %s  [%s]"), Xenia::RarityName(Loadout.Gun.Rarity), *Xenia::GunName(Loadout.Gun), Xenia::GunPerkName(Loadout.Gun.Perk));
}

void AXeniaCharacter::ClientGetLoot_Implementation(FXeniaGun G, bool bCarry)
{
	UXeniaSave* S = UXeniaSave::Get();
	// v0.22: no Armory list; a found gun is carried (safe once you're back on your plot)
	if (bCarry) S->CarriedGuns.Add(G);
	// auto-equip anything rarer than what we carry, so loot matters right away
	const bool bEquip = !S->Loadout.bLootGun ? G.Rarity >= 1 : G.Rarity > S->Loadout.Gun.Rarity;
	if (bEquip) { S->Loadout.bLootGun = true; S->Loadout.Gun = G; }
	UXeniaSave::Store();
	LootToast = FString::Printf(TEXT("%s  %s  -  %s%s"), Xenia::RarityName(G.Rarity), *Xenia::GunName(G), Xenia::GunPerkName(G.Perk), bEquip ? TEXT("   (equipped)") : TEXT(""));
	LootColor = Xenia::RarityColor(G.Rarity);
	LootToastT = 5.f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->KillConfirm, GetActorLocation(), 0.7f, 0.f);
	if (bEquip) SendSavedLoadout();
}

void AXeniaCharacter::ClientCampCleared_Implementation(int32 Camp)
{
	UXeniaSave* S = UXeniaSave::Get();
	S->CampsCleared++;
	UXeniaSave::Store();
}

void AXeniaCharacter::SetPreviewPose()
{
	// menu preview: no controller, so the aim offset reads RemoteViewPitch. Aim low (relaxed low-ready)
	// instead of shouldering the gun at eye level.
	SetRemoteViewPitch(-32.f);
	// the rifle ABP only has shouldered (ADS) poses, which put the gun in the face on a close-up
	// camera. In the menu play a relaxed idle instead: gun carried low in the right hand.
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
		if (Hub->RelaxedIdle) GetMesh()->PlayAnimation(Hub->RelaxedIdle, true);
}

void AXeniaCharacter::ApplyStats()
{
	MaxHealth = 100.f + (Loadout.Perk == 0 ? 25.f : 0.f) + 8.f * Loadout.UpPlating;
	Health = MaxHealth;
}

void AXeniaCharacter::SetupPlayerInputComponent(UInputComponent* IC)
{
	Super::SetupPlayerInputComponent(IC);
	IC->BindAxis(TEXT("MoveForward"), this, &AXeniaCharacter::MoveW);
	IC->BindAxis(TEXT("MoveRight"), this, &AXeniaCharacter::MoveD);
	IC->BindAxis(TEXT("Turn"), this, &AXeniaCharacter::LookX);
	IC->BindAxis(TEXT("LookUp"), this, &AXeniaCharacter::LookY);
	// controller sticks arrive raw (no engine deadzone): XeniaSettings shapes them in TickPad
	IC->BindAxis(TEXT("PadMoveX"), this, &AXeniaCharacter::PadMoveX);
	IC->BindAxis(TEXT("PadMoveY"), this, &AXeniaCharacter::PadMoveY);
	IC->BindAxis(TEXT("PadLookX"), this, &AXeniaCharacter::PadLookX);
	IC->BindAxis(TEXT("PadLookY"), this, &AXeniaCharacter::PadLookY);
	ActionIC = IC;
	BindActionKeys();
}

void AXeniaCharacter::BindActionKeys()
{
	UInputComponent* IC = ActionIC.Get();
	if (!IC) return;
	namespace XS = XeniaSettings;
	IC->KeyBindings.Reset();
	BoundKeysVer = XS::KeysVersion();
	IC->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AXeniaCharacter::FireDown);
	IC->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AXeniaCharacter::FireUp);
	IC->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AXeniaCharacter::AdsDown);
	IC->BindKey(EKeys::RightMouseButton, IE_Released, this, &AXeniaCharacter::AdsUp);
	IC->BindKey(XS::GetKey(XS::Reload), IE_Pressed, this, &AXeniaCharacter::ReloadDown);
	// controller
	IC->BindKey(EKeys::Gamepad_RightTrigger, IE_Pressed, this, &AXeniaCharacter::FireDown);
	IC->BindKey(EKeys::Gamepad_RightTrigger, IE_Released, this, &AXeniaCharacter::FireUp);
	IC->BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, this, &AXeniaCharacter::AdsDown);
	IC->BindKey(EKeys::Gamepad_LeftTrigger, IE_Released, this, &AXeniaCharacter::AdsUp);
	IC->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &AXeniaCharacter::ReloadDown);
	IC->BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, this, &AXeniaCharacter::BeamDown);
	IC->BindKey(EKeys::Gamepad_RightShoulder, IE_Released, this, &AXeniaCharacter::BeamUp);
	IC->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, this, &AXeniaCharacter::JumpDown);
	IC->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Released, this, &AXeniaCharacter::JumpUp);
	IC->BindKey(EKeys::Gamepad_LeftThumbstick, IE_Pressed, this, &AXeniaCharacter::SprintDown);
	IC->BindKey(EKeys::Gamepad_LeftThumbstick, IE_Released, this, &AXeniaCharacter::SprintUp);
	IC->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, this, &AXeniaCharacter::CrouchDown);
	IC->BindKey(EKeys::Gamepad_FaceButton_Right, IE_Released, this, &AXeniaCharacter::CrouchUp);
	IC->BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &AXeniaCharacter::MeleeDown);
	IC->BindKey(EKeys::Gamepad_FaceButton_Top, IE_Pressed, this, &AXeniaCharacter::PadInteract);
	IC->BindKey(EKeys::Gamepad_DPad_Up, IE_Pressed, this, &AXeniaCharacter::ToggleBuild);
	IC->BindKey(EKeys::Gamepad_DPad_Right, IE_Pressed, this, &AXeniaCharacter::BuildNext);
	IC->BindKey(EKeys::Gamepad_DPad_Left, IE_Pressed, this, &AXeniaCharacter::BuildRotate);
	IC->BindKey(EKeys::Gamepad_DPad_Down, IE_Pressed, this, &AXeniaCharacter::ToggleHelp);
	IC->BindKey(XS::GetKey(XS::Beam), IE_Pressed, this, &AXeniaCharacter::BeamDown);
	IC->BindKey(XS::GetKey(XS::Beam), IE_Released, this, &AXeniaCharacter::BeamUp);
	IC->BindKey(XS::GetKey(XS::Sprint), IE_Pressed, this, &AXeniaCharacter::SprintDown);
	IC->BindKey(XS::GetKey(XS::Sprint), IE_Released, this, &AXeniaCharacter::SprintUp);
	IC->BindKey(XS::GetKey(XS::Jump), IE_Pressed, this, &AXeniaCharacter::JumpDown);
	IC->BindKey(XS::GetKey(XS::Jump), IE_Released, this, &AXeniaCharacter::JumpUp);
	// base building
	IC->BindKey(XS::GetKey(XS::Build), IE_Pressed, this, &AXeniaCharacter::ToggleBuild);
	IC->BindKey(XS::GetKey(XS::Help), IE_Pressed, this, &AXeniaCharacter::ToggleHelp);
	IC->BindKey(EKeys::Q, IE_Pressed, this, &AXeniaCharacter::BuildNext);
	IC->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AXeniaCharacter::BuildPrev);
	IC->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AXeniaCharacter::BuildNext);
	IC->BindKey(XS::GetKey(XS::Rotate), IE_Pressed, this, &AXeniaCharacter::BuildRotate);
	IC->BindKey(XS::GetKey(XS::Remove), IE_Pressed, this, &AXeniaCharacter::RemoveDown);
	IC->BindKey(XS::GetKey(XS::Interact), IE_Pressed, this, &AXeniaCharacter::InteractDown);
	IC->BindKey(XS::GetKey(XS::Crouch), IE_Pressed, this, &AXeniaCharacter::CrouchDown);
	IC->BindKey(XS::GetKey(XS::Crouch), IE_Released, this, &AXeniaCharacter::CrouchUp);
	IC->BindKey(XS::GetKey(XS::Melee), IE_Pressed, this, &AXeniaCharacter::MeleeDown);
	IC->BindKey(XS::GetKey(XS::Lamp), IE_Pressed, this, &AXeniaCharacter::LampDown);
	IC->BindKey(EKeys::G, IE_Pressed, this, &AXeniaCharacter::ToggleArc);                        // v0.25 plasma: cut / fuse
	IC->BindKey(EKeys::Gamepad_RightThumbstick, IE_Pressed, this, &AXeniaCharacter::ToggleArc);
	// v0.8 hotbar: 1-6 pick a slot (the wheel and Q step through them outside build mode)
	const FKey Num[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six };
	for (int32 i = 0; i < Xenia::HotSlots; ++i)
	{
		FInputKeyBinding KB(FInputChord(Num[i]), IE_Pressed);
		KB.KeyDelegate.GetDelegateForManualSet().BindLambda([this, i]() { if (bDead) { if (i < 3) ServerPickSpawn((uint8)i); return; } if (!bBuild) SelectSlot(i); });
		IC->KeyBindings.Add(KB);
	}
}

void AXeniaCharacter::Move(float F, float R)
{
	if (bDead || !Controller || (F == 0.f && R == 0.f)) return;
	const FRotator Yaw(0, Controller->GetControlRotation().Yaw, 0);
	const FRotationMatrix RM(Yaw);
	if (F != 0.f) AddMovementInput(RM.GetUnitAxis(EAxis::X), F);
	if (R != 0.f) AddMovementInput(RM.GetUnitAxis(EAxis::Y), R);
}

void AXeniaCharacter::LookX(float V) { if (V != 0.f) AddControllerYawInput(V * 0.9f * SensH()); }
void AXeniaCharacter::LookY(float V) { if (V != 0.f) AddControllerPitchInput(XeniaSettings::MousePitchInput(V) * 0.9f * SensV()); }

void AXeniaCharacter::MeleeDown()
{
	if (bDead || bBuild || MeleeCd > 0.f) return;
	MeleeCd = 0.6f;
	CamPunch = FMath::Max(CamPunch, 0.5f);
	if (HasAuthority()) DoMelee();
	else ServerMelee();
}

void AXeniaCharacter::ServerMelee_Implementation()
{
	if (bDead || MeleeCd > 0.15f) return;   // client already started the cooldown; allow a little slack
	MeleeCd = 0.6f;
	DoMelee();
}

void AXeniaCharacter::DoMelee()
{
	if (!HasAuthority()) return;
	const FVector Start = GetActorLocation() + FVector(0, 0, 40.f);
	const FVector Dir = GetActorForwardVector();
	const FVector End = Start + Dir * 180.f;
	FHitResult Hit;
	FCollisionQueryParams Q(NAME_None, false, this);
	const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(42.f), Q)
		|| GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(42.f), Q);
	bool bLanded = false;
	FVector At = End;
	if (bHit && Hit.GetActor() && Hit.GetActor() != this)
	{
		At = Hit.ImpactPoint;
		AActor* Vic = Hit.GetActor();
		FPointDamageEvent Ev(16.f, Hit, Dir, UXeniaMeleeDamage::StaticClass());
		Vic->TakeDamage(16.f, Ev, GetController(), this);
		if (ACharacter* Ch = Cast<ACharacter>(Vic))
		{
			Ch->LaunchCharacter((Dir * 420.f) + FVector(0, 0, 180.f), false, false);
		}
		else if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Hit.Component.Get()))
		{
			if (Prim->IsSimulatingPhysics()) Prim->AddImpulse((Dir * 18000.f) + FVector(0, 0, 4000.f), NAME_None, false);
		}
		bLanded = true;
	}
	MulticastMelee(bLanded, At);
}

void AXeniaCharacter::MulticastMelee_Implementation(bool bHit, FVector_NetQuantize At)
{
	MeleeCd = FMath::Max(MeleeCd, 0.45f);
	CamPunch = FMath::Max(CamPunch, 0.5f);
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		AXeniaAssetHub::Play(this, bHit ? (Hub->HitConfirm ? Hub->HitConfirm : Hub->PlayerHurt) : Hub->Land, bHit ? At : GetActorLocation(), bHit ? 0.85f : 0.45f, 0.08f);
	}
	if (bHit) XeniaFeel::ImpactSparks(GetWorld(), At, FLinearColor(1.f, 0.85f, 0.4f), 0.7f);
}

float AXeniaCharacter::SensH() const
{
	namespace XS = XeniaSettings;
	const float Hip = XS::Sens(XS::LookH), Aim = XS::Sens(IsScopedNow() ? XS::ScopeH : XS::AdsH);
	return FMath::Lerp(Hip, Aim, AdsT);
}
float AXeniaCharacter::SensV() const
{
	namespace XS = XeniaSettings;
	const float Hip = XS::Sens(XS::LookV), Aim = XS::Sens(IsScopedNow() ? XS::ScopeV : XS::AdsV);
	return FMath::Lerp(Hip, Aim, AdsT);
}

float AXeniaCharacter::AimFov() const
{
	const float Hip = XeniaSettings::FOV();
	const float Base = bSprint && !bAiming() && GetVelocity().Size2D() > 700.f ? Hip + 8.f : Hip;
	const float Zoomed = Hip / FMath::Max(1.f, Weapon().Zoom);
	return FMath::Lerp(Base, Zoomed, FMath::SmoothStep(0.f, 1.f, AdsT));
}

// Controller: radial deadzones and the response curve from Settings, then turn rate, ADS/scope sensitivity, FOV and
// (optional) look acceleration: holding the stick at the edge ramps the turn speed up.
void AXeniaCharacter::TickPad(float Dt)
{
	namespace XS = XeniaSettings;
	const FVector2D Mv = XS::ShapeStick(PadMove, XS::MoveStick);
	if (!Mv.IsNearlyZero()) Move(Mv.Y, Mv.X);
	const FVector2D Lk = XS::ShapeStick(PadLook, XS::LookStick);
	const float LookMag = Lk.Size();
	if (XS::LookAccel() && LookMag > 0.97f) PadAccelT += Dt; else PadAccelT = 0.f;
	const float Str = XS::AccelStrength();
	const float Ramp = 1.f + 1.4f * Str * FMath::Clamp((PadAccelT - 0.15f) / FMath::Lerp(0.9f, 0.25f, Str), 0.f, 1.f);
	if (PadLook.Size() > 0.05f || PadMove.Size() > 0.05f) PadUsedT = 0.4f;
	else PadUsedT = FMath::Max(0.f, PadUsedT - Dt);
	if (LookMag > 0.f && Controller)
	{
		const float FovK = Cam ? Cam->FieldOfView / FMath::Max(70.f, XS::FOV()) : 1.f;   // zoomed in: slower, like the mouse
		const float PadK = XS::PadSens();
		// the controller's legacy input scale (2.5x) applies on top: full stick is about 230 deg/s across, 160 deg/s up/down
		// PadPitchInput: stick up (Unreal Gamepad_RightY is negative) looks up when InvertPadY is off
		AddControllerYawInput(Lk.X * 92.f * Dt * SensH() * PadK * FovK * Ramp);
		AddControllerPitchInput(XS::PadPitchInput(Lk.Y) * 64.f * Dt * SensV() * PadK * FovK * Ramp);
	}
	// light aim assist on the controller only (no UI): a small pull toward a nearby target already near the reticle
	if (PadUsedT > 0.f && Controller)
	{
		const FVector Start = AimOrigin();
		const FVector Fwd = AimRotation().Vector();
		APawn* Best = nullptr;
		float BestAng = 7.f;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			APawn* Other = *It;
			if (!Other || Other == this) continue;
			const FVector To = (Other->GetActorLocation() + FVector(0, 0, 40.f) - Start);
			const float Dist = To.Size();
			if (Dist < 80.f || Dist > 3500.f) continue;
			const float Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Fwd, To / Dist), -1.f, 1.f)));
			if (Ang < BestAng) { BestAng = Ang; Best = Other; }
		}
		if (Best)
		{
			const FRotator Delta = ((Best->GetActorLocation() + FVector(0, 0, 40.f) - Start).Rotation() - Controller->GetControlRotation()).GetNormalized();
			const float K = 5.5f * Dt;
			AddControllerYawInput(Delta.Yaw * K);
			AddControllerPitchInput(Delta.Pitch * K);
		}
	}
}

bool AXeniaCharacter::IsLocalShooter() const { return IsLocallyControlled(); }

FVector AXeniaCharacter::Muzzle() const
{
	// Gun mesh points along +Y in its local space; muzzle sits near the far end.
	if (Gun && Gun->GetStaticMesh())
		return Gun->GetComponentTransform().TransformPosition(FVector(0, 50, 9));
	return GetActorLocation() + GetActorForwardVector() * 60.f + FVector(0, 0, 40);
}

FVector AXeniaCharacter::AimOrigin() const { return Cam->GetComponentLocation(); }

const Xenia::FTool& AXeniaCharacter::Tool() const
{
	// the owner and the server read the hand itself; everyone else sees the replicated plasma level (0 = bare hands)
	const bool bLocal = HasAuthority() || IsLocallyControlled();
	if (bIsBot || (bLocal && (!bItems || !Xenia::BareHandsStart()))) return Xenia::PlasmaTool();   // bots, the old non-item mode and the older test scenes
	if (bLocal) return Xenia::ToolOfItem(Held());
	return HeldTool ? Xenia::PlasmaMk(HeldTool) : Xenia::HandsTool();
}

FString AXeniaCharacter::ToolName() const
{
	const Xenia::FTool& T = Tool();
	return T.bPlasma ? FString(TEXT("your ")) + Xenia::PlasmaName(T.Mk) : FString(TEXT("bare hands"));
}

float AXeniaCharacter::ToolRange(const FVector& From) const
{
	const Xenia::FTool& T = Tool();
	return T.bPlasma ? T.Reach : FVector::Dist(From, GetPawnViewLocation()) + T.Reach;   // the camera sits behind you: reach is measured from your head
}
FRotator AXeniaCharacter::AimRotation() const { return IsPlayerControlled() ? Cam->GetComponentRotation() : GetControlRotation(); }

bool AXeniaCharacter::AimTraceDir(float Range, FHitResult& Hit, FVector& End, const FVector& Dir) const
{
	bool bHit = false;
	FireTrace(AimOrigin(), Dir, Range, Hit, End, bHit);
	return bHit;
}

void AXeniaCharacter::FireTrace(const FVector& CamLoc, const FVector& Dir, float Range, FHitResult& Hit, FVector& End, bool& bHit) const
{
	// trace from the camera itself (ignoring ourselves) so a Rattler hugging the player can still be hit
	const FVector Start = CamLoc + Dir * 10.f;
	End = CamLoc + Dir * Range;
	FCollisionQueryParams Q(TEXT("XeniaAim"), false, this);
	bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Q);
	if (bHit) End = Hit.ImpactPoint;
}

void AXeniaCharacter::ClientHitConfirmed_Implementation(bool bCrit, bool bKill, FVector_NetQuantize At, AActor* Victim, float Dmg, uint8 Flags)
{
	// v0.11 hit info: a floating number, a ding on the head, a crack when a shield breaks, a thump on the kill
	if (Dmg > 0.f)
	{
		if (HitNums.Num() >= 16) HitNums.RemoveAt(0);
		HitNums.Add({ FVector(At) + FVector(FMath::FRandRange(-12.f, 12.f), FMath::FRandRange(-12.f, 12.f), 30.f), Dmg, 0.f, (uint8)(Flags | (bCrit ? 4 : 0) | (bKill ? 8 : 0)) });
	}
	if (Flags & 2) { ShieldBreakT = 0.45f; XeniaSynth::Play2D(this, XeniaSynth::ESfx::ShieldCrack, 0.6f); }
	if (bCrit) { HeadT = 0.3f; XeniaSynth::Play2D(this, XeniaSynth::ESfx::Ding, 0.55f); }
	if (bKill) XeniaSynth::Play2D(this, XeniaSynth::ESfx::KillThump, 0.8f);
	static const bool bHitLog = FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest"));
	if (bHitLog) UE_LOG(LogTemp, Log, TEXT("XeniaHitInfo dmg=%.0f crit=%d kill=%d shield=%d broke=%d"), Dmg, bCrit ? 1 : 0, bKill ? 1 : 0, (Flags & 1) ? 1 : 0, (Flags & 2) ? 1 : 0);
	HitMarker = 0.15f;
	if (bCrit) CritMarker = 0.2f;
	if (bKill) KillMarker = 0.35f;
	// game feel: a tiny freeze on the target (hit-stop), a kick of camera shake and a spray of sparks where it landed
	const bool bBig = bKill || bCrit || Dmg >= 45.f;
	HitStopT = bKill ? 0.095f : (bBig ? 0.07f : 0.035f);
	if (bBig) FovPunch = bKill ? 1.f : 0.6f;   // v0.12: a short camera punch on big hits (your screen only)
	if (AActor* Prev = HitStopVictim.Get(); Prev && Prev != Victim) Prev->CustomTimeDilation = 1.f;
	if (Victim && (!Victim->HasAuthority() || GetNetMode() == NM_Standalone)) { HitStopVictim = Victim; Victim->CustomTimeDilation = 0.05f; }   // never slow a shared server's copy
	ShakeT = bKill ? 0.22f : 0.1f; ShakeAmp = bKill ? 3.2f : (bCrit ? 2.f : 1.1f);
	XeniaFeel::ImpactSparks(GetWorld(), At, bCrit || bKill ? FLinearColor(1.f, 0.85f, 0.2f) : FleshCol, bKill ? 2.f : (bCrit ? 1.4f : 1.f));
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
	{
		USoundBase* S = bKill ? Hub->KillConfirm.Get() : (bCrit ? Hub->CritConfirm.Get() : Hub->HitConfirm.Get());
		if (S) UGameplayStatics::PlaySound2D(this, S, bKill ? 0.7f : (bCrit ? 0.5f : 0.35f), FMath::FRandRange(0.97f, 1.03f));
	}
}

void AXeniaCharacter::ClientHurt_Implementation(float Amount, FVector_NetQuantize From)
{
	LastHurtT = GetWorld()->GetTimeSeconds();
	HurtFlash = 0.35f;
	HurtShake = FMath::Clamp(Amount / 40.f, 0.15f, 0.4f);
	LastHurtFrom = From;
	HurtDirT = 1.2f;
}

void AXeniaCharacter::MulticastHurt_Implementation()
{
	if (HurtSndT > 0.f) return;
	HurtSndT = 0.2f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->PlayerHurt, GetActorLocation(), 0.8f);
}

// v0.12 gun feel: what a shot hit, so the impact looks and sounds like the surface.
// 0 miss, 1 stone (rock, ruins, the vault), 2 flesh, 3 metal (base pieces, pads, traps), 4 ore, 5 dirt and sand, 6 water
static uint8 SurfaceKind(const UWorld* W, bool bHit, const FHitResult& H)
{
	if (!bHit) return 0;
	const AActor* A = H.GetActor();
	if (A && A->IsA<APawn>()) return 2;
	if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(W)) if (Pl->WaterDepthAt(H.ImpactPoint + FVector(0, 0, 5.f)) > 15.f) return 6;   // only real water (the inner slice sits below sea level but is dry)
	if (!A) return 1;
	if (A->IsA<AXeniaPiece>() || A->IsA<AXeniaRocketPad>() || A->IsA<AXeniaTurret>() || A->IsA<AXeniaMine>() || A->IsA<AXeniaCover>()) return 3;
	if (A->IsA<AXeniaOreNode>()) return 4;
	if (A->IsA<AXeniaPlanet>()) return 5;
	return 1;
}

uint8 AXeniaCharacter::SurfaceOf(const UWorld* W, bool bHit, const FHitResult& H) { return SurfaceKind(W, bHit, H); }

// Valorant-style pattern: first bullet is perfect, then a steady climb, then a side-to-side wander.
static FVector2D RecoilPattern(int32 I)
{
	const float Pitch = FMath::Min(I, 7) * 0.42f + FMath::Max(0, I - 7) * 0.08f;
	const float Yaw = I > 7 ? FMath::Sin((I - 7) * 0.8f) * 1.1f : (I > 3 ? 0.12f * (I - 3) : 0.f);
	return FVector2D(Pitch, Yaw);
}

void AXeniaCharacter::FireShot()
{
	const FXeniaWeapon& W = Weapon();
	if (SinceShot > 0.32f) ShotIndex = 0;
	FVector2D Step, Off(0, 0);
	if (W.Rate >= 5.f)
	{
		const FVector2D Pat = RecoilPattern(ShotIndex);
		const FVector2D Prev = ShotIndex > 0 ? RecoilPattern(ShotIndex - 1) : FVector2D::ZeroVector;
		Step = (Pat - Prev) * 0.65f * W.Kick * FMath::Lerp(1.f, 0.8f, AdsT);   // camera follows 65% of the pattern (a bit less when aimed)
		Off = Pat * 0.35f * W.Kick;             // the rest shows up as bullets leaving the crosshair
		Spread = FMath::Min(1.6f * AdsSpreadMul(), ShotIndex < 1 ? 0.f : Spread + 0.18f * AdsSpreadMul());
	}
	else
	{
		Step = FVector2D(1.1f * W.Kick, FMath::FRandRange(-0.3f, 0.3f) * W.Kick); // one big kick per shot
		Spread = 0.f;
	}
	++ShotIndex; SinceShot = 0.f;
	if (IsPlayerControlled() && Controller)
	{
		FRotator CR = Controller->GetControlRotation();
		CR.Pitch += Step.X; CR.Yaw += Step.Y;
		Controller->SetControlRotation(CR);
		KickPitch += Step.X; KickYaw += Step.Y;
		CamPunch = FMath::Min(1.f, 0.55f + 0.2f * W.Kick);
	}
	const FRotator AimRot = AimRotation();
	TArray<FVector> Dirs;
	for (int32 p = 0; p < W.Pellets; ++p)
	{
		FVector D = (AimRot + FRotator(Off.X + FMath::FRandRange(-Spread, Spread) * 0.5f, Off.Y + FMath::FRandRange(-Spread, Spread) * 0.5f, 0)).Vector();
		if (W.Spread > 0.f) D = FMath::VRandCone(D, FMath::DegreesToRadians(W.Spread * FMath::Lerp(1.f, 0.6f, AdsT)));   // aimed scattergun pellets bunch up a bit
		Dirs.Add(D);
	}
	const FVector CamLoc = AimOrigin();
	if (IsPlayerControlled())
	{
		// predicted effects for the shooter, no waiting on the server
		TArray<FVector> Ends; TArray<uint8> Kinds;
		for (const FVector& D : Dirs)
		{
			FHitResult H; FVector E; bool bHit;
			FireTrace(CamLoc, D, W.Range, H, E, bHit);
			Ends.Add(E); Kinds.Add(SurfaceKind(GetWorld(), bHit, H));
		}
		PlayShotFX(Muzzle(), Ends, Kinds, true);
		MuzzleLight->SetWorldLocation(Muzzle());
		MuzzleLight->SetIntensity(6000.f);
		MuzzleTimer = 0.04f;
	}
	if (HasAuthority()) ServerApplyShots(CamLoc, Dirs);
	else
	{
		TArray<FVector_NetQuantizeNormal> Q; for (const FVector& D : Dirs) Q.Add(D);
		++ShotsSent; SincePendingT = 0.f;
		ServerFire(CamLoc, Q);
	}
}

void AXeniaCharacter::TestRawFire()
{
	// automated test: what a modified client could send. The server has to turn it down when the magazine is empty.
	TArray<FVector_NetQuantizeNormal> Q; Q.Add(AimRotation().Vector());
	if (HasAuthority()) { ++ShotsTaken; TArray<FVector> D; D.Add(AimRotation().Vector()); ServerApplyShots(AimOrigin(), D); }
	else { ++ShotsSent; SincePendingT = 0.f; ServerFire(AimOrigin(), Q); }
}

void AXeniaCharacter::ServerFire_Implementation(FVector_NetQuantize Start, const TArray<FVector_NetQuantizeNormal>& Dirs)
{
	++ShotsTaken;   // counted even when turned down, so the client's prediction lines back up
	const FXeniaWeapon& W = Weapon();
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDead || Now - LastServerShot < 0.75f / W.Rate || Dirs.Num() > W.Pellets) return;   // rate/pellet sanity
	if (FVector::Dist(Start, GetActorLocation()) > 900.f) return;                         // camera must be near the pawn
	TArray<FVector> D; for (const FVector_NetQuantizeNormal& V : Dirs) D.Add(V);
	ServerApplyShots(Start, D);
}

void AXeniaCharacter::ServerApplyShots(const FVector& Start, const TArray<FVector>& Dirs)
{
	// the server's magazine is the only one that counts (anti-cheat): no round, no shot
	if (!bIsBot && !HoldingGun()) return;   // v0.8: a heal or gadget in hand
	if (!bIsBot)
	{
		if (Mag < 0) ReseatMag();
		if (bReloading && Weapon().ReloadStyle == Xenia::RS_Shell && Mag > 0) { bReloading = false; ReloadLeft = 0.f; }   // firing stops a shell-by-shell load
		if (!bReloading && Mag > 0 && Weapon().ReloadStyle == Xenia::RS_Heat && !InfiniteRounds())
		{
			// the Arc Caster burns one energy cell every 24 bolts
			if (HeatShots % 24 == 0)
			{
				SyncPouch();
				if (Rounds <= 0) { ++RejectedShots; if (RejectedShots % 20 == 1) ClientBaseMsg(TEXT("No energy cells: craft some at the Workbench or loot them"), false); return; }
				--Rounds;
			}
			++HeatShots;
		}
		if (bReloading || Mag <= 0)
		{
			++RejectedShots;
			if (RejectedShots <= 5 || RejectedShots % 50 == 0) UE_LOG(LogTemp, Log, TEXT("XeniaAmmo %s fire rejected (%s) mag=%d rejected=%d"), *DisplayName(), bReloading ? TEXT("reloading") : TEXT("empty mag"), Mag, RejectedShots);
			return;
		}
		--Mag;
		if (Mag == 0 || Mag % 5 == 0) SaveAmmoLocal();
		if (Mag == 0 && Weapon().ReloadStyle == Xenia::RS_Heat) StartReloadServer();   // overheated: forced vent
	}
	LastServerShot = GetWorld()->GetTimeSeconds();
	const FXeniaWeapon& W = Weapon();
	++ServerShotCount;
	const float Over = (GunPerk() == Xenia::GP_Overcharge && ServerShotCount % 5 == 0) ? 1.5f + 0.5f * GunPerkF() : 1.f;
	float Dealt = 0.f;
	TArray<FVector_NetQuantize> Ends; TArray<uint8> Kinds;
	for (const FVector& D : Dirs)
	{
		FHitResult H; FVector E; bool bHit;
		FireTrace(Start, D, W.Range, H, E, bHit);
		Ends.Add(E);
		Kinds.Add(SurfaceKind(GetWorld(), bHit, H));
		if (W.Blast > 0.f)
		{
			TArray<AActor*> Ignore;
			XeniaObj::Radial(GetWorld(), E - D * 30.f, W.Blast, W.Damage * Over * DamageMult(), this);   // v0.21
			Dealt += UGameplayStatics::ApplyRadialDamage(this, W.Damage * Over * DamageMult(), E - D * 30.f, W.Blast, UXeniaBlastDamage::StaticClass(), Ignore, this, GetController(), true, ECC_Visibility) ? W.Damage : 0.f;
		}
		else if (bHit && XeniaObj::Damage(H, W.Damage * Over * DamageMult(), this, false)) {}   // v0.21: a world object
		else if (bHit && H.GetActor())
			Dealt += UGameplayStatics::ApplyPointDamage(H.GetActor(), W.Damage * Over * DamageMult(), D, H, GetController(), this, nullptr);
	}
	if (GunPerk() == Xenia::GP_Leech && Dealt > 0.f && !bDead) Health = FMath::Min(MaxHealth, Health + Dealt * 0.06f * GunPerkF());
	if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) GM->ReportNoise(GetActorLocation(), 3200.f, this);
	MulticastShot(Muzzle(), Ends, Kinds);
}

void AXeniaCharacter::MulticastShot_Implementation(FVector_NetQuantize From, const TArray<FVector_NetQuantize>& Ends, const TArray<uint8>& Kinds)
{
	if (IsLocallyControlled() && IsPlayerControlled()) return; // the shooter already played these
	TArray<FVector> E; for (const FVector_NetQuantize& V : Ends) E.Add(V);
	PlayShotFX(Muzzle(), E, Kinds, true);
	MuzzleLight->SetWorldLocation(Muzzle());
	MuzzleLight->SetIntensity(6000.f);
	MuzzleTimer = 0.04f;
}

void AXeniaCharacter::PlayShotFX(const FVector& M, const TArray<FVector>& Ends, const TArray<uint8>& Kinds, bool bSound)
{
	const bool bMulti = Ends.Num() > 1;
	for (int32 i = 0; i < Ends.Num(); ++i)
	{
		AXeniaFX::Tracer(GetWorld(), M, Ends[i], Weapon().Tracer, bMulti ? 2.f : (Weapon().ReloadStyle == Xenia::RS_Heat ? 4.5f : 3.f), Weapon().ReloadStyle == Xenia::RS_Heat ? 0.1f : 0.06f);
		if (Weapon().Blast > 0.f) AXeniaFX::Burst(GetWorld(), Ends[i], FLinearColor(1.f, 0.5f, 0.15f), Weapon().Blast * 0.45f, 0.35f, 10);
		const uint8 K = Kinds.IsValidIndex(i) ? Kinds[i] : 0;
		if (K == 0) continue;
		// v0.12: the impact reacts to the surface (colour, size, how long the puff hangs, and its own sound)
		struct FImp { FLinearColor C; float Size, Life; int32 N; int32 Sfx; float Vol, Pitch; };
		static const FImp Imp[7] = {
			{ FLinearColor::White, 0, 0, 0, 0, 0, 1 },
			{ FLinearColor(0.55f, 0.52f, 0.48f), 26.f, 0.16f, 4, XeniaSynth::HitStone, 0.45f, 1.f },
			{ FLinearColor::White, 34.f, 0.16f, 5, XeniaSynth::HitFlesh, 0.4f, 1.f },
			{ FLinearColor(1.f, 0.78f, 0.42f), 16.f, 0.1f, 6, XeniaSynth::HitMetal, 0.4f, 1.f },
			{ FLinearColor(0.45f, 0.85f, 1.f), 22.f, 0.2f, 5, XeniaSynth::HitStone, 0.45f, 1.35f },
			{ FLinearColor(0.4f, 0.32f, 0.22f), 44.f, 0.32f, 5, XeniaSynth::HitDirt, 0.5f, 1.f },
			{ FLinearColor(0.78f, 0.86f, 0.9f), 52.f, 0.38f, 6, XeniaSynth::HitWater, 0.5f, 1.f } };
		const FImp& I = Imp[FMath::Clamp<int32>(K, 0, 6)];
		AXeniaFX::Burst(GetWorld(), Ends[i], K == 2 ? FleshCol : I.C, I.Size, I.Life, bMulti ? 2 : I.N);
		if (K == 3) XeniaFeel::ImpactSparks(GetWorld(), Ends[i], I.C, 0.55f);
		if (bSound && (i == 0 || !bMulti)) XeniaSynth::PlayAt(this, I.Sfx, Ends[i], I.Vol, I.Pitch * FMath::FRandRange(0.93f, 1.07f));
	}
	if (bSound) PlayShotLayers(M);
	if (bSound)
		if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
		{
			const float Vol = Weapon().Vol;
			const float Pitch = Weapon().Pitch;
			USoundBase* S = AXeniaAssetHub::Pick(Hub->ShotSounds);
			// v0.11: gunshots carry (far attenuation: muffled and quiet at range, blocked by rock)
			if (S) UGameplayStatics::PlaySoundAtLocation(this, S, M, Vol, Pitch * FMath::FRandRange(0.95f, 1.05f), 0.f, XeniaSynth::FarAttenuation(this));
		}
}

// v0.12 layered gunshot: the shooter hears the mechanism and a bass thump; people nearby hear the crack; people far away
// hear a low tail with valley echoes, late by the time the sound takes to get there (343 m/s).
void AXeniaCharacter::PlayShotLayers(const FVector& M)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	const float Vol = Weapon().Vol, Pitch = Weapon().Pitch;
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		XeniaSynth::Play2D(this, XeniaSynth::ShotMech, 0.45f * Vol, Pitch * FMath::FRandRange(0.96f, 1.04f));
		XeniaSynth::Play2D(this, XeniaSynth::ShotCrack, 0.22f * Vol, Pitch);
		return;
	}
	APlayerController* PC = W->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const float D = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), M);
	if (D < 4000.f) XeniaSynth::PlayAt(this, XeniaSynth::ShotCrack, M, 0.6f * Vol, Pitch);
	if (D > 2500.f)
	{
		const float Delay = D / 34300.f;
		FTimerHandle T;
		W->GetTimerManager().SetTimer(T, FTimerDelegate::CreateWeakLambda(this, [this, M, Vol, Pitch]() { XeniaSynth::PlayAt(this, XeniaSynth::ShotTail, M, 0.9f * Vol, Pitch * FMath::FRandRange(0.95f, 1.05f), true); }), FMath::Max(0.01f, Delay), false);
	}
}

void AXeniaCharacter::DrawBeam(const FVector& End)
{
	if (!Tool().bPlasma) { Beam->SetVisibility(false); MuzzleLight->SetIntensity(0.f); return; }   // hands and hand tools: no beam, just the hit
	const FVector M = Muzzle();
	const FVector D = End - M;
	const float Len = FMath::Max(D.Size(), 1.f);
	const float Wob = 1.f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 60.f);
	Beam->SetVisibility(true);
	Beam->SetWorldLocationAndRotation((M + End) * 0.5f, FRotationMatrix::MakeFromZ(D).Rotator());
	// v0.25: the cutting arc is a tight hot thread; the fusing arc is a softer, wider blue-white flame
	const float Wide = bFuseArc ? 2.2f : 1.f;
	Beam->SetWorldScale3D(FVector(0.05f * Wob * Wide, 0.05f * Wob * Wide, Len / 100.f));
	static UMaterialInterface* CutMat = nullptr; static UMaterialInterface* FuseMat = nullptr;
	if (!CutMat) { CutMat = AXeniaFX::Glow(GetTransientPackage(), FLinearColor(1.0f, 0.55f, 0.1f), 4.f); if (CutMat) CutMat->AddToRoot(); }
	if (!FuseMat) { FuseMat = AXeniaFX::Glow(GetTransientPackage(), FLinearColor(0.45f, 0.75f, 1.0f), 3.f); if (FuseMat) FuseMat->AddToRoot(); }
	if (UMaterialInterface* Want = bFuseArc ? FuseMat : CutMat) if (Beam->GetMaterial(0) != Want) Beam->SetMaterial(0, Want);
	MuzzleLight->SetWorldLocation(M);
	MuzzleLight->SetLightColor(bFuseArc ? FLinearColor(0.5f, 0.75f, 1.f) : FLinearColor(1.f, 0.6f, 0.2f));
	MuzzleLight->SetIntensity(2500.f * Wob);
}

void AXeniaCharacter::TickBeamLocal(float Dt)
{
	FHitResult Hit; FVector End;
	const FVector Dir = AimRotation().Vector();
	const bool bHit = AimTraceDir(ToolRange(AimOrigin()), Hit, End, Dir);
	DrawBeam(End);
	SparkT -= Dt;
	if (bHit && SparkT <= 0.f) { AXeniaFX::Burst(GetWorld(), Hit.ImpactPoint, BeamCol, 30.f, 0.15f, 2); SparkT = 0.05f; }
	if (HasAuthority()) ServerBeamDamage(AimOrigin(), Dir, Dt);
	else
	{
		BeamAccum += Dt; BeamSendT -= Dt;
		if (BeamSendT <= 0.f) { ServerBeam(AimOrigin(), Dir, BeamAccum); BeamAccum = 0.f; BeamSendT = 0.05f; }
	}
}

void AXeniaCharacter::ServerBeam_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Dir, float Dt)
{
	if (bDead || FVector::Dist(Start, GetActorLocation()) > 900.f) return;
	ServerBeamDamage(Start, Dir, FMath::Clamp(Dt, 0.f, 0.15f));
}

void AXeniaCharacter::ServerBeamDamage(const FVector& Start, const FVector& Dir, float Dt)
{
	FHitResult Hit; FVector End; bool bHit;
	const Xenia::FTool& T = Tool();
	const float Range = ToolRange(Start);
	if (bFuseArc && !T.bPlasma) bFuseArc = false;   // only the plasma tool has a fusing arc
	auto TooHard = [&](uint8 Mat)
	{
		if (BaseMsgT > 0.f) return;
		ClientBaseMsg(FString::Printf(TEXT("%s is too hard for %s: it takes a %s"), XeniaMatter::Info(Mat).Name, *ToolName(), *Xenia::ToolForTier(XeniaMatter::ToolTier(Mat))), false);
		BaseMsgT = 2.5f;
	};
	FireTrace(Start, Dir, Range, Hit, End, bHit);
	if (bFuseArc)
	{
		// v0.25: the fusing arc melts what you mined and lays it down where the arc touches. A base piece gets welded back.
		if (bHit && Hit.GetActor())
			if (AXeniaPiece* Pc = Cast<AXeniaPiece>(Hit.GetActor()))
			{
				if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) B->BeamRepair(this, Pc, Dt);
				BeamEnd = Hit.ImpactPoint; bBeamOn = true;
				return;
			}
		FuseT -= Dt;
		if (AXeniaVoxelField* Vox = AXeniaVoxelField::Get(GetWorld()))
		{
			FString Why;
			FVector At;
			if (FuseT <= 0.f)
			{
				FuseT = 0.3f / FMath::Max(0.1f, T.Fuse);   // Step 3: a higher Mk lays cells faster
				if (!Vox->ServerFuse(this, Start, Dir, At, Why) && !Why.IsEmpty() && BaseMsgT <= 0.f) { ClientBaseMsg(Why, false); BaseMsgT = 2.f; }
			}
			AXeniaVoxelField::FCell VI; FVector VHit, VN; float VDist = 0.f;
			if (Vox->TraceBeam(Start, Dir, T.FuseReach, VI, VHit, VN, VDist)) { BeamEnd = VHit; bBeamOn = true; return; }
		}
		BeamEnd = End; bBeamOn = true;
		return;
	}
	if (AXeniaVoxelField* Vox = AXeniaVoxelField::Get(GetWorld()))
	{
		AXeniaVoxelField::FCell VI; FVector VHit, VN; float VDist = 0.f;
		// v0.25.1 fix: the ground you see is the smooth voxel surface, which sits up to a cell in front of the cell centre the
		// grid trace measures to. The old 2 cm tolerance threw most slanted cuts away (the beam drew, nothing broke).
		const bool bGroundHit = bHit && Hit.GetActor() == Vox;
		if (Vox->TraceBeam(Start, Dir, Range, VI, VHit, VN, VDist) && (!bHit || bGroundHit || VDist <= Hit.Distance + AXeniaVoxelField::CellCm * 1.5f))
		{
			const float Worn = BeamWear <= 0.f ? 0.35f : 1.f;
			if (T.bPlasma && !bIsBot && !InfiniteRounds())
			{
				const float Was = BeamWear;
				BeamWear = FMath::Max(0.f, BeamWear - Xenia::BeamWearPerSec * Dt);
				if (Was > 0.f && BeamWear <= 0.f) ClientBaseMsg(TEXT("Mining beam worn out: it mines slowly until you repair it at a Gear Bench"), false);
				else if (Was > 20.f && BeamWear <= 20.f) ClientBaseMsg(TEXT("Mining beam at 20%: repair it at a Gear Bench"), false);
			}
			FString Why;
			if (!Vox->ServerBeam(this, Start, Dir, Dt, &Why) && !Why.IsEmpty() && BaseMsgT <= 0.f) { ClientBaseMsg(Why, false); BaseMsgT = 2.5f; }
			BeamEnd = VHit; bBeamOn = true;
			return;
		}
	}
	BeamEnd = End; bBeamOn = true;
	if (bHit && Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("XeniaObj")))
	{
		// v0.21: the beam mines and harvests every world object, and wears like it does on ore
		const float Worn = BeamWear <= 0.f ? 0.35f : 1.f;
		const UXeniaObjects* Ob = UXeniaObjects::Get(this);
		const int32 OK = Ob ? Ob->KindOf(Cast<UInstancedStaticMeshComponent>(Hit.GetComponent())) : -1;
		const uint8 OMat = XeniaMatter::FromObjectKind((uint8)FMath::Max(0, OK));
		if (OK >= 0 && XeniaMatter::ToolTier(OMat) > T.Tier) { TooHard(OMat); return; }
		if (T.bPlasma && !bIsBot && !InfiniteRounds()) BeamWear = FMath::Max(0.f, BeamWear - Xenia::BeamWearPerSec * Dt);
		const float Rate = T.bPlasma ? 160.f * (Loadout.Perk == 2 ? 1.6f : 1.f) * (1.f + 0.12f * Loadout.UpBeam) * Worn * T.Rock
			: 160.f * ((OMat == XeniaMatter::Wood || OMat == XeniaMatter::Brush) ? T.Wood : T.Rock);
		XeniaObj::Damage(Hit, Rate * Dt, this, true);
		return;
	}
	if (bHit && Hit.GetActor())
	{
		if (AXeniaPiece* Pc = Cast<AXeniaPiece>(Hit.GetActor()))
		{
			// the beam welds your own base back together (for Ferrite)
			if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) B->BeamRepair(this, Pc, Dt);
			return;
		}
		const bool bOre = Hit.GetActor()->IsA<AXeniaOreNode>();   // the beam is a mining tool
		// the beam wears while it mines; a worn-out beam still works, at a third of the speed, until it's repaired at a Workbench
		const float Worn = BeamWear <= 0.f ? 0.35f : 1.f;
		if (bOre && !T.bPlasma && T.Tier < 1) { TooHard(XeniaMatter::Ferrite); return; }
		if (bOre && T.bPlasma && !bIsBot && !InfiniteRounds())
		{
			const float Was = BeamWear;
			BeamWear = FMath::Max(0.f, BeamWear - Xenia::BeamWearPerSec * Dt);
			if (Was > 0.f && BeamWear <= 0.f) ClientBaseMsg(TEXT("Mining beam worn out: it mines slowly until you repair it at a Gear Bench"), false);
			else if (Was > 20.f && BeamWear <= 20.f) ClientBaseMsg(TEXT("Mining beam at 20%: repair it at a Gear Bench"), false);
		}
		const float Rate = bOre ? (T.bPlasma ? 160.f * (Loadout.Perk == 2 ? 1.6f : 1.f) * (1.f + 0.12f * Loadout.UpBeam) * Worn * T.Rock : 160.f * T.Rock) : T.Hit;   // people and creatures: a punch, a swing, a plasma burn
		UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Rate * Dt, Dir, Hit, GetController(), this, nullptr);
	}
}

void AXeniaCharacter::ServerSetBeam_Implementation(bool bOn) { bBeamOn = bOn; }

// ---- v0.25: the one plasma tool (cut / fuse) and its power cell
void AXeniaCharacter::ToggleArc()
{
	if (bDead || Vehicle) return;
	if (!Tool().bPlasma) { BaseMsg = TEXT("The fusing arc needs a Plasma Tool in your hand"); bBaseMsgOk = false; BaseMsgT = 2.5f; return; }
	bFuseArc = !bFuseArc;
	if (!HasAuthority()) ServerSetArc(bFuseArc);
	BaseMsg = bFuseArc ? TEXT("PLASMA: FUSING ARC  -  hold E to melt mined stone or ore into place (G to cut)") : TEXT("PLASMA: CUTTING ARC  -  hold E to cut real ground (G to fuse)");
	bBaseMsgOk = true; BaseMsgT = 3.f;
}
void AXeniaCharacter::ServerSetArc_Implementation(bool bFuse) { bFuseArc = bFuse; FuseT = 0.f; }

int32 AXeniaCharacter::HasMaterial(int32 Kind) const
{
	if (bItems)
	{
		int32 N = 0;
		for (const FXeniaItem& It : Inv) if (!It.IsEmpty() && It.Kind == Kind) N += It.Count;
		return N;
	}
	if (Kind == Xenia::IT_Stone) return StoneCount;
	if (Kind == Xenia::IT_Wood) return WoodCount;
	if (Xenia::IsOreItem(Kind)) return Carry[Xenia::OreTierOfItem(Kind)];
	return 0;
}

bool AXeniaCharacter::TakeMaterial(int32 Kind, int32 N)
{
	if (N <= 0) return true;
	if (HasMaterial(Kind) < N) return false;
	if (bItems)
	{
		int32 Left = N;
		for (int32 i = Inv.Num() - 1; i >= 0 && Left > 0; --i)
		{
			FXeniaItem& It = Inv[i];
			if (It.IsEmpty() || It.Kind != Kind) continue;
			const int32 Use = FMath::Min(Left, It.Count);
			It.Count -= Use; Left -= Use;
			if (It.Count <= 0) It = FXeniaItem();
		}
	}
	else if (Xenia::IsOreItem(Kind)) Carry[Xenia::OreTierOfItem(Kind)] -= N;
	if (Kind == Xenia::IT_Stone) StoneCount = FMath::Max(0, StoneCount - N);
	else if (Kind == Xenia::IT_Wood) WoodCount = FMath::Max(0, WoodCount - N);
	else if (Xenia::IsOreItem(Kind)) { const int32 T = Xenia::OreTierOfItem(Kind); OreCount[T] = FMath::Max(0, OreCount[T] - N); }
	return true;
}

void AXeniaCharacter::ServerMoveState_Implementation(bool bInSprint, bool bInAim, bool bInAds) { bRemoteSprint = bInSprint; bRemoteAim = bInAim; bRemoteAds = bInAds; }

void AXeniaCharacter::AddGathered(int32 Kind, int32 N, const TCHAR* Why)
{
	if (N <= 0) return;
	if (Xenia::IsOreItem(Kind)) { AddOre(N, Xenia::OreTierOfItem(Kind)); return; }
	if (Kind == Xenia::IT_Wood) WoodCount += N;
	else if (Kind == Xenia::IT_Stone) StoneCount += N;
	if (bIsBot || !IsPlayerControlled() || !bItems) return;
	int32 Left = N;
	const int32 Stack = Xenia::ItemStack(Kind);
	while (Left > 0)
	{
		const int32 Put = FMath::Min(Left, Stack);
		FXeniaItem It = Xenia::MakeItem(Kind, Put);
		It.Uid = XeniaItems::NewUid();
		if (!AddItem(It, Why)) break;
		Left -= Put;
	}
}
void AXeniaCharacter::AddOre(int32 N, int32 Tier)
{
	Tier = FMath::Clamp(Tier, 0, Xenia::NumOreTiers - 1);
	if (Loadout.Perk == 2 && N >= 3) N += 1;
	OreCount[Tier] += N;
	Ore += N * Xenia::OreValue(Tier);
	LastOreGain = N; LastOreTier = Tier; OrePop = 1.2f;
	if (bIsBot || !IsPlayerControlled()) return;
	TutMined += N;
	if (bItems)
	{
		int32 Left = N;
		const int32 Kind = Xenia::ItemOfOreTier(Tier);
		const int32 Stack = Xenia::ItemStack(Kind);
		while (Left > 0)
		{
			const int32 Put = FMath::Min(Left, Stack);
			if (!AddItem(Xenia::MakeItem(Kind, Put), TEXT("mine"))) break;
			Left -= Put;
		}
		if (Left > 0)
		{
			if (AXeniaBase::Get(GetWorld())) { Carry[Tier] += Left; ClientCarryOre((uint8)Tier, Left); }
			else { Bank[Tier] += Left; ClientBankOre((uint8)Tier, Left); }
			if (FullMsgT <= 0.f) { ClientBaseMsg(TEXT("Backpack full — extra ore is in your carry pouch until you visit your plot"), false); FullMsgT = 4.f; }
		}
		return;
	}
	// in worlds with bases, ore is carried until you're back on your plot (and drops in your bag if you go down)
	if (AXeniaBase::Get(GetWorld())) { Carry[Tier] += N; ClientCarryOre((uint8)Tier, N); }
	else { Bank[Tier] += N; ClientBankOre((uint8)Tier, N); }
}

void AXeniaCharacter::OnRep_Ore(int32 OldOre) {}

// owning client: the popup, and the ore goes straight into the persistent stockpile (base / crafting currency)
void AXeniaCharacter::ClientBankOre_Implementation(uint8 Tier, int32 N)
{
	const int32 T = FMath::Clamp<int32>(Tier, 0, Xenia::NumOreTiers - 1);
	LastOreGain = N; LastOreTier = T; OrePop = 1.2f;
	UXeniaSave* S = UXeniaSave::Get();
	S->Stockpile.SetNumZeroed(Xenia::NumOreTiers);
	S->Stockpile[T] += N;
	S->OreValueBanked += N * Xenia::OreValue(T);
	if (T > S->DeepestTier) S->DeepestTier = T;
	UXeniaSave::MarkDirty();
	UE_LOG(LogTemp, Log, TEXT("XeniaOre bank tier=%s n=%d stockpile=%d,%d,%d,%d value=%d"), Xenia::OreName(T), N, S->Stockpile[0], S->Stockpile[1], S->Stockpile[2], S->Stockpile[3], S->OreValueBanked);
}

void AXeniaCharacter::TickCave(float Dt, bool bLocal)
{
	CaveScanT -= Dt;
	if (CaveScanT <= 0.f)
	{
		CaveScanT = 0.25f;
		CaveTarget = bDead ? 0.f : XeniaCaves::CaveFactor(GetWorld(), GetActorLocation() + FVector(0, 0, 60));
	}
	CaveT = FMath::FInterpConstantTo(CaveT, CaveTarget, Dt, 0.9f);
	// v0.11: the lamp is yours to switch (L). In the dark it is the only light, and everyone can see it.
	DarkT = FMath::FInterpConstantTo(DarkT, FMath::Min(1.f, XeniaCaves::DarkOf(GetWorld()) + 0.22f * XeniaWeather::Rain(GetWorld())), Dt, 0.5f);
	if (bLocal && IsPlayerControlled() && !bIsBot && !bLampAutoDone && !bLampUserOff && !bDead && (CaveT > 0.5f || DarkT > 0.6f))
	{
		bLampAutoDone = true;
		ServerSetLamp(true);
		ClientBaseMsg(FString::Printf(TEXT("Lamp on (%s to switch). In the dark, others can see your light"), *XeniaSettings::KeyLabel(XeniaSettings::Lamp)), false);
	}
	const bool bOn = bLampOn && !bDead;
	if (Lamp->IsVisible() != bOn) { Lamp->SetVisibility(bOn); LampLens->SetVisibility(bOn && !(bLocal && IsPlayerControlled())); }
	if (bOn)
	{
		Lamp->SetWorldRotation(bLocal ? AimRotation() : GetBaseAimRotation());
		// v0.23 playtest: in daylight the lamp was a blown-out disc on the sand; it only needs to be strong in the dark
		Lamp->SetIntensity(FMath::Lerp(12000.f, 90000.f, FMath::Max(XeniaCaves::DarkOf(GetWorld()), bLocal ? CaveT : 0.f)));
		const bool bShadow = bLocal && IsPlayerControlled();
		if (Lamp->CastShadows != bShadow) Lamp->SetCastShadows(bShadow);
	}
	if (bLocal && IsPlayerControlled())
	{
		Cam->PostProcessSettings.bOverride_MotionBlurAmount = true;
		Cam->PostProcessSettings.MotionBlurAmount = XeniaSettings::MotionAndShake() ? 0.4f : 0.f;
		Cam->PostProcessSettings.bOverride_AutoExposureBias = true;
		const AXeniaBase* NB = AXeniaBase::Get(GetWorld());
		NightT = FMath::FInterpConstantTo(NightT, NB ? NB->Night : 0.f, Dt, 0.25f);
		// v0.11: a much smaller boost underground and none at night: dark is dark, your lamp is the light
		Cam->PostProcessSettings.AutoExposureBias = -0.2f + 0.35f * CaveT - 0.3f * NightT + 0.35f * DarkT;   // v0.23 playtest: night was near black
		// v0.24: underwater view — a teal tint and a darker grade when the camera is under real water
		{
			float Want = 0.f;
			if (const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld()))
			{
				const FVector Eye = Cam->GetComponentLocation();
				const float Ud = Pl->WaterDepthAt(Eye);
				if (Ud > 2.f) Want = FMath::Clamp(0.15f + Ud / 500.f, 0.2f, 1.f);
			}
			UnderT = FMath::FInterpConstantTo(UnderT, Want, Dt, 3.5f);
			Cam->PostProcessSettings.bOverride_SceneColorTint = true;
			Cam->PostProcessSettings.SceneColorTint = FMath::Lerp(FLinearColor::White, FLinearColor(0.12f, 0.42f, 0.72f), UnderT);
			if (UnderT > 0.01f) Cam->PostProcessSettings.AutoExposureBias -= 0.85f * UnderT;
			if (DeathCamT < 0.f)
			{
				const float Sat = FMath::Lerp(1.f, 0.62f, UnderT);
				Cam->PostProcessSettings.bOverride_ColorSaturation = true;
				Cam->PostProcessSettings.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
			}
		}
		Cam->PostProcessBlendWeight = 1.f;
		if ((AirScanT -= Dt) <= 0.f)
		{
			AirScanT = 0.5f;
			FVector At = GetActorLocation(); float D = 1.f;
			if (const APlayerController* PCv = Cast<APlayerController>(GetController())) if (PCv->PlayerCameraManager) At = PCv->PlayerCameraManager->GetCameraLocation();   // the view, wherever it is
			const FLinearColor A = XeniaWorld::BiomeAir(At.X, At.Y, D);
			XeniaCaves::SetBiomeAir(A, D);
		}
		XeniaCaves::ApplyAmbience(GetWorld(), CaveT, NightT, DarkT);
	}
}

float AXeniaCharacter::TakeDamage(float Amount, FDamageEvent const& Ev, AController* Inst, AActor* Causer)
{
	if (!HasAuthority() || bDead || Amount <= 0.f) return 0.f;
	// v0.16: the spawn safe zone is safe from Rattlers, their spit and the wildlife too (a Rattler seen underground there bit a player in v0.15)
	if (Causer && Xenia::InSafeZone(GetActorLocation()) && (Causer->IsA<AXeniaRattler>() || Causer->IsA<AXeniaSpit>() || Causer->IsA<AXeniaCreature>())) return 0.f;
	AXeniaCharacter* Shooter = Cast<AXeniaCharacter>(Causer);
	bool bCrit = false;
	const bool bBlast = Ev.DamageTypeClass && Ev.DamageTypeClass->IsChildOf(UXeniaBlastDamage::StaticClass());
	if (Shooter && Shooter != this && PvPAllowed(Shooter))
	{
		// new-player protection (v0.8): attacking another player ends your own; a protected player can't be hurt by players
		if (Shooter->IsProtected()) Shooter->EndProtection(TEXT("you attacked a player"));
		if (IsProtected())
		{
			if (Shooter->IsPlayerControlled()) Shooter->ClientBaseMsg(FString::Printf(TEXT("%s is a new player (protected for their first hour)"), *DisplayName()), false);
			return 0.f;
		}
	}
	if (Shooter && bBlast)
	{
		// a grenade keeps its own numbers; against players the PvP rules still apply
		if (Shooter != this && !PvPAllowed(Shooter)) return 0.f;
		if (Shooter == this) Amount *= 0.5f;   // your own grenade stings
		else { LastPvPAttacker = Shooter; LastPvPHitAt = GetWorld()->GetTimeSeconds(); }
	}
	else if (Shooter)
	{
		// open PvP (v0.7): only in the always-on world, and never inside the safe zone round the landing site
		// (neither the shooter nor the target may be in it, so nobody can snipe out of spawn)
		if (Shooter == this || !PvPAllowed(Shooter)) return 0.f;
		const bool bMelee = Ev.DamageTypeClass && Ev.DamageTypeClass->IsChildOf(UXeniaMeleeDamage::StaticClass());
		if (bMelee)
		{
			// gun-butt: low damage plus knockback, not the stock gun's numbers
			LastPvPAttacker = Shooter; LastPvPHitAt = GetWorld()->GetTimeSeconds();
		}
		else
		{
		// fair fights: everyone hits with the STOCK numbers of their gun type, whatever loot, Charged Rounds or tuning they have
		const FXeniaWeapon& Stock = Xenia::Weapon(Shooter->WeaponType());
		Amount = Stock.Damage;
		if (Ev.IsOfType(FPointDamageEvent::ClassID))
		{
			const FPointDamageEvent& PD = static_cast<const FPointDamageEvent&>(Ev);
			bCrit = PD.HitInfo.ImpactPoint.Z > GetActorLocation().Z + 52.f;   // head and neck
			if (bCrit) Amount *= Stock.CritMult;
		}
		// and armour plating doesn't count against other players either
		const float BaseMax = 100.f + (Loadout.Perk == 0 ? 25.f : 0.f);
		if (MaxHealth > BaseMax) Amount *= MaxHealth / BaseMax;
		LastPvPAttacker = Shooter; LastPvPHitAt = GetWorld()->GetTimeSeconds();
		}
	}
	else if (const AXeniaGameMode* GM2 = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) Amount *= GM2->TestArmor();
	uint8 HitFlags = 0; float Soaked = 0.f;
	if (Shield > 0.f)
	{
		const float Soak = FMath::Min(Shield, Amount); Shield -= Soak; Amount -= Soak; Soaked = Soak;
		HitFlags = 1 | (Shield <= 0.f ? 2 : 0);
		if (Amount <= 0.f) { ClientHurt(Soak, Causer ? Causer->GetActorLocation() : GetActorLocation()); if (Shooter && Shooter != this && Shooter->IsPlayerControlled()) Shooter->ClientHitConfirmed(bCrit, false, GetActorLocation() + FVector(0, 0, bCrit ? 70.f : 20.f), this, Soak, HitFlags); return Soak; }
	}
	if (ItemUseT > 0.f && UseKind == Xenia::IT_MedKit) { ItemUseT = 0.f; ItemUseDur = 0.f; ClientBaseMsg(TEXT("Healing interrupted"), false); }
	Health = FMath::Max(0.f, Health - Amount);
	static const bool bDmgLog = FParse::Param(FCommandLine::Get(), TEXT("XeniaCaveTest"));
	// v0.14: every hit on a real player is logged on the server (what hurt them, where, and was it in the safe zone),
	// so a "why did I go down?" can be answered from the log. Kneczi's v0.13 death left no trace of its cause.
	if (IsPlayerControlled() && !bIsBot && !bDmgLog)
		UE_LOG(LogTemp, Log, TEXT("XeniaDamage %s amount=%.0f soaked=%.0f hp=%.0f causer=%s type=%s at=%s causer_at=%s safe=%d"), *DisplayName(), Amount, Soaked, Health,
			Causer ? *Causer->GetClass()->GetName() : TEXT("none"), Ev.DamageTypeClass ? *Ev.DamageTypeClass->GetName() : TEXT("-"),
			*GetActorLocation().ToCompactString(), Causer ? *Causer->GetActorLocation().ToCompactString() : TEXT("-"), Xenia::InSafeZone(GetActorLocation()) ? 1 : 0);
	if (bDmgLog) UE_LOG(LogTemp, Log, TEXT("XeniaHurt amount=%.0f causer=%s at=%s"), Amount, *GetNameSafe(Causer), Causer ? *Causer->GetActorLocation().ToCompactString() : TEXT("-"));
	Regen = Loadout.Perk == 3 ? 2.f : 4.f;
	ClientHurt(Amount, Causer ? Causer->GetActorLocation() : GetActorLocation());
	MulticastHurt();
	if (Shooter && Shooter->IsPlayerControlled()) Shooter->ClientHitConfirmed(bCrit, Health <= 0.f, GetActorLocation() + FVector(0, 0, bCrit ? 70.f : 20.f), this, Amount + Soaked, HitFlags);
	if (Health <= 0.f) LastHitWasHead = bCrit;
	static const bool bPvPLog = FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPLog"));
	if (Shooter && (bPvPLog || Health <= 0.f)) UE_LOG(LogTemp, Log, TEXT("XeniaPvP %s %s -> %s amount=%.0f crit=%d hp=%.0f"), Health <= 0.f ? TEXT("kill") : TEXT("hit"), *Shooter->DisplayName(), *DisplayName(), Amount, bCrit ? 1 : 0, Health);
	if (Health <= 0.f) Die(Inst, Causer);
	return Amount;
}

bool AXeniaCharacter::PvPAllowed(const AXeniaCharacter* Other) const
{
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	if (!GS || !GS->bPvP || !Other || Other == this) return false;
	return !Xenia::InSafeZone(GetActorLocation()) && !Xenia::InSafeZone(Other->GetActorLocation());
}

void AXeniaCharacter::Die(AController* Killer, AActor* Causer)
{
	bDead = true;
	if (Vehicle) Vehicle->Exit(true);
	if (IsPlayerControlled() && !bIsBot)
		UE_LOG(LogTemp, Log, TEXT("XeniaDeath %s causer=%s owner=%s at=%s safe=%d dist_m=%.0f area=%s"), *DisplayName(), Causer ? *Causer->GetClass()->GetName() : TEXT("none"),
			Causer && Causer->GetOwner() ? *GetNameSafe(Causer->GetOwner()) : TEXT("-"), *GetActorLocation().ToCompactString(), Xenia::InSafeZone(GetActorLocation()) ? 1 : 0,
			FVector2D(GetActorLocation()).Size() / 100.f, *XeniaWorld::AreaName(GetActorLocation()));
	++Deaths;
	DeadTimer = (IsPlayerControlled() && !bIsBot) ? 3.f + WastedTime + KillCamTime * 0.7f : 3.f;   // v0.11: room for the kill cam
	{
		AXeniaCharacter* KillerChar = Cast<AXeniaCharacter>(Causer);
		bPvPDeath = KillerChar && KillerChar != this && !KillerChar->bIsBot;
		if (IsPlayerControlled() && !bIsBot)
		{
			// the death screen: who got you, with what, and how much they had left
			AActor* KA = Causer && Causer != this ? Causer : nullptr;
			if (KA && !KillerChar && KA->GetOwner() && Cast<AXeniaCharacter>(KA->GetOwner())) KA = KA->GetOwner();   // turret or mine: show its owner
			FString KN = TEXT("the planet"), KG; float KH = 0.f, KS = 0.f;
			if (AXeniaCharacter* KC = Cast<AXeniaCharacter>(KA))
			{
				KN = KC->DisplayName(); KG = KC->HeldName(); KH = KC->Health; KS = KC->Shield;
				if (Causer && Causer != KC) KG = Causer->IsA(AXeniaTurret::StaticClass()) ? TEXT("Sentry Turret") : (Causer->IsA(AXeniaMine::StaticClass()) ? TEXT("Tripwire Mine") : KG);
			}
			else if (KA) KN = KA->IsA(AXeniaTurret::StaticClass()) ? FString(TEXT("a Sentry Turret")) : (KA->IsA(AXeniaMine::StaticClass()) ? FString(TEXT("a Tripwire Mine")) : (KA->IsA(AXeniaCreature::StaticClass()) ? FString::Printf(TEXT("a %s"), Cast<AXeniaCreature>(KA)->SpeciesName()) : FString(TEXT("a Rattler"))));
			ClientKilledBy(KA, KN, KG, KH, KS, LastHitWasHead);
			LastHitWasHead = false;
		}
	}
	if (bItems) { SyncHeldMag(); InvBeforeDeath = Inv; ItemUseT = 0.f; ItemUseDur = 0.f; Shield = 0.f; StimT = 0.f; }
	const bool bProt = IsProtected();
	const FString OldBagWhat = BagWhat;
	BagWhat.Reset();
	if (bProt) ClientBaseMsg(TEXT("New-player protection: you kept everything you were carrying"), true);
	else DropBag();
	const FString Dropped = BagWhat;
	if (Dropped.IsEmpty()) BagWhat = OldBagWhat;
	if (IsPlayerControlled() && !bIsBot)
	{
		// v0.12 death rules, spelled out: what went into your loot capsule, what you keep
		FString Lost = bProt ? TEXT("nothing (new-player protection)") : (Dropped.IsEmpty() ? TEXT("nothing - you weren't carrying anything") : Dropped + TEXT(" - in your loot capsule where you fell (5:00)"));
		FString Kept = TEXT("your base, banked ore and Storage Crate");
		// v0.22: nothing carried is kept on death; only the base stash is safe.
		ClientDeathSummary(Lost, Kept);
	}
	bFiring = bBeam = false; bBeamOn = false;
	OnRep_Dead();
	if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) GM->OnCharacterKilled(this, Causer);
}

void AXeniaCharacter::OnRep_Dead()
{
	if (bDead)
	{
		// v0.14: the client's own pawn can already sit at the origin here, so a death always read as "safe_zone=1";
		// the server's XeniaDeath line has the real place. Skip the bogus position.
		if (IsLocallyControlled() && IsPlayerControlled() && !GetActorLocation().IsNearlyZero(1.f)) XeniaTelemetry::Event(TEXT("death"), { { TEXT("x"), FString::Printf(TEXT("%.0f"), GetActorLocation().X) }, { TEXT("y"), FString::Printf(TEXT("%.0f"), GetActorLocation().Y) }, { TEXT("safe_zone"), Xenia::InSafeZone(GetActorLocation()) ? TEXT("1") : TEXT("0") } });
		GetMesh()->SetVisibility(false, true);
		Beam->SetVisibility(false);
		BeamAudio->Stop();
		if (!IsLocallyControlled()) AXeniaFX::Burst(GetWorld(), GetActorLocation(), BloodCol, 160.f, 0.5f, 10);   // the victim's own camera sits right on top of it
		GetCharacterMovement()->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	else
	{
		GetMesh()->SetVisibility(true, true);
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
}

void AXeniaCharacter::TeleportForRespawn(const FVector& Loc, float Yaw)
{
	SetActorLocationAndRotation(Loc, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(0, Yaw, 0));
		if (APlayerController* PC = Cast<APlayerController>(C)) PC->ClientSetRotation(FRotator(0, Yaw, 0), true);
	}
}

void AXeniaCharacter::Respawn()
{
	AXeniaVoxelField::FPlayerGround PlayerGround;   // a player is being placed: the lean server builds ground for them
	FVector Loc = GetActorLocation(); float Yaw = GetActorRotation().Yaw;
	XeniaBedrollSync(this);
	if (SpawnPick == 2 && bHasBedroll) { Loc = FVector(BedrollAt) + FVector(0, 0, 110); }
	else if (SpawnPick == 1)
	{
		// Step 3: no landing site - somewhere new on safe dry land (the automated scenes still use the old spot)
		if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>())
			if (GM->IsAutomatedTest() || !GM->FindSafeSpawn(Loc, Yaw)) { FVector G; GM->GroundAt(FVector2D(0, 0), G); Loc = G + FVector(0, 0, 110); Yaw = 0.f; }
	}
	else if (AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) GM->RespawnSpot(this, Loc, Yaw);
	UE_LOG(LogTemp, Log, TEXT("XeniaRespawn %s pick=%d at=%s"), *DisplayName(), SpawnPick, *Loc.ToCompactString());
	Health = MaxHealth;
	bDead = false;
	OnRep_Dead();
	if (AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld())) if (V->IsLean()) V->EnsureLoadedAround(Loc, 2500.f);   // lean server: ground under the new spot first
	TeleportForRespawn(Loc, Yaw);
	if (bItems)
	{
		// back with the first gun still in the hotbar, if any (death dropped the rest)
		int32 Pick = 0;
		for (int32 i = 0; i < Xenia::HotSlots; ++i) if (Inv.IsValidIndex(i) && Inv[i].Kind == Xenia::IT_Gun) { Pick = i; break; }
		EquipSlot(Pick);
		EnsureStarterAmmo(true);
	}
}

void AXeniaCharacter::ServerPickSpawn_Implementation(uint8 Pick)
{
	if (!bDead || Pick > 2) return;
	if (Pick == 2) { XeniaBedrollSync(this); if (!bHasBedroll) return; }
	SpawnPick = Pick;
}

void AXeniaCharacter::ClientRaidAlert_Implementation(const TArray<int64>& Utc, const TArray<uint8>& Held, const TArray<int32>& Broken, const TArray<int32>& Stolen)
{
	// shown in this PC's own clock
	const FTimespan Off = FDateTime::Now() - FDateTime::UtcNow();
	FString L;
	int32 Lost = 0;
	for (int32 i = 0; i < Utc.Num(); ++i)
	{
		const FDateTime T = FDateTime::FromUnixTimestamp(Utc[i]) + Off;
		int32 Hr = T.GetHour() % 12; if (Hr == 0) Hr = 12;
		const bool bH = Held.IsValidIndex(i) && Held[i];
		if (!bH) ++Lost;
		L += FString::Printf(TEXT("%s%d:%02d %s  %s"), L.IsEmpty() ? TEXT("") : TEXT("   |   "), Hr, T.GetMinute(), T.GetHour() < 12 ? TEXT("AM") : TEXT("PM"), bH ? TEXT("held") : TEXT("LOST"));
		const int32 B = Broken.IsValidIndex(i) ? Broken[i] : 0, S = Stolen.IsValidIndex(i) ? Stolen[i] : 0;
		if (B > 0) L += FString::Printf(TEXT(", %d piece%s broken"), B, B == 1 ? TEXT("") : TEXT("s"));
		if (S > 0) L += FString::Printf(TEXT(", %d ore stolen"), S);
	}
	RaidAlertText = FString::Printf(TEXT("RAID ALERT: %d Rattler raid%s hit the base while you were away%s\n%s"), Utc.Num(), Utc.Num() == 1 ? TEXT("") : TEXT("s"), Lost ? TEXT(" - press F on your plot to repair") : TEXT(""), *L);
	RaidAlertT = 14.f;
	XeniaSynth::Play2D(this, XeniaSynth::ESfx::BootBeep, 0.6f);
	UE_LOG(LogTemp, Log, TEXT("XeniaRaidAlertShown raids=%d"), Utc.Num());
}

void AXeniaCharacter::ClientDeathSummary_Implementation(const FString& Lost, const FString& Kept) { DeathLost = Lost; DeathKept = Kept; }

// v0.12: a gun in your hotbar always comes with something to shoot. Tops each hotbar gun's ammo up to a starter floor
// (half the new-player kit) on join and on respawn; above the floor nothing changes, so it can't be farmed.
void AXeniaCharacter::EnsureStarterAmmo(bool bTell, const TCHAR* Why)
{
	if (!HasAuthority() || !bItems || bIsBot) return;
	SyncPouch();
	// v0.23 playtest: never stand in the open with empty hands. With no gun anywhere in the bag, the stock gun from
	// the loadout goes into the first free hotbar slot, loaded, and into the hand.
	{
		bool bAnyGun = false;
		for (const FXeniaItem& It : Inv) if (It.Kind == Xenia::IT_Gun) { bAnyGun = true; break; }
		if (!bAnyGun && !Xenia::BareHandsStart())   // Step 3: real play starts and respawns with bare hands
		{
			int32 Slot = INDEX_NONE;
			for (int32 i = 0; i < Xenia::HotSlots && i < Inv.Num(); ++i) if (Inv[i].IsEmpty()) { Slot = i; break; }
			if (Slot != INDEX_NONE)
			{
				const uint8 Ty = (uint8)FMath::Min<int32>(Loadout.Weapon, Xenia::NumWeapons - 1);
				Inv[Slot] = Xenia::MakeStockGun(Ty);
				Inv[Slot].Uid = XeniaItems::NewUid();
				Inv[Slot].Mag = Xenia::Weapon(Ty).Mag;
				XeniaItems::Log(this, TEXT("starter_gun"), Inv[Slot]);
				EquipSlot(Slot);
				UE_LOG(LogTemp, Log, TEXT("XeniaStarterGun %s why=%s slot=%d type=%d"), *DisplayName(), Why, Slot, (int32)Ty);
			}
		}
	}
	FString Got; int32 Guns = 0;
	for (int32 i = 0; i < Xenia::HotSlots && i < Inv.Num(); ++i)
	{
		if (Inv[i].Kind != Xenia::IT_Gun) continue;
		++Guns;
		const int32 A = Xenia::Weapon(Inv[i].Gun.Type).Ammo;
		if (A < 0 || A >= Xenia::NumAmmo || !Pouch.IsValidIndex(A)) continue;
		const int32 Floor = FMath::Max(1, Xenia::StarterAmmo(A) / 2);
		if (Pouch[A] >= Floor) continue;
		const int32 Add = Floor - Pouch[A];
		AddPouch(A, Add);
		Got += FString::Printf(TEXT("%s+%d %s"), Got.IsEmpty() ? TEXT("") : TEXT(", "), Add, Xenia::AmmoName(A));
		UE_LOG(LogTemp, Log, TEXT("XeniaStarterAmmo %s why=%s ammo=%d add=%d now=%d"), *DisplayName(), Why, A, Add, Pouch[A]);
	}
	// v0.13: one line every time, so a live session shows why nothing was added
	UE_LOG(LogTemp, Log, TEXT("XeniaStarterAmmo check %s why=%s guns=%d held=%d added=\"%s\" pouch=%s"), *DisplayName(), Why, Guns, (int32)HotSel, *Got,
		*FString::JoinBy(Pouch, TEXT(","), [](int32 V) { return FString::FromInt(V); }));
	if (bTell && !Got.IsEmpty()) ClientBaseMsg(FString::Printf(TEXT("%s ammo: %s"), FCString::Strcmp(Why, TEXT("raid")) == 0 ? TEXT("Raid supply") : TEXT("Starter"), *Got), true);
}

bool AXeniaCharacter::EmergencyAmmo()
{
	// v0.13 (Brock's raid screenshot: 0 / 0 LIGHT AMMO): a gun picked up or pulled from the crate after joining had
	// no ammo of its type, and the starter top-up only ran on join and respawn. Now an empty held gun gets a small
	// supply when you try to reload, at most once every 2 minutes, so it can't be farmed.
	if (!HasAuthority() || !bItems || bIsBot || bDead || InfiniteRounds()) return false;
	const FXeniaItem* H = Held();
	if (!H || H->Kind != Xenia::IT_Gun) return false;
	SyncPouch();
	const int32 A = AmmoType();
	if (A < 0 || A >= Xenia::NumAmmo || !Pouch.IsValidIndex(A) || Pouch[A] > 0) return false;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastEmergencyAmmo < EmergencyAmmoCooldown)
	{
		ClientBaseMsg(FString::Printf(TEXT("Out of %s: emergency ammo again in %d s, or craft some at the Workbench"), Xenia::AmmoName(A), FMath::CeilToInt(EmergencyAmmoCooldown - (Now - LastEmergencyAmmo))), false);
		return false;
	}
	LastEmergencyAmmo = Now;
	const int32 Add = FMath::Max(1, Xenia::StarterAmmo(A) / 2);
	AddPouch(A, Add);
	ClientBaseMsg(FString::Printf(TEXT("Emergency ammo: +%d %s (again in 2 min; craft more at a Workbench)"), Add, Xenia::AmmoName(A)), true);
	UE_LOG(LogTemp, Log, TEXT("XeniaStarterAmmo %s why=emergency ammo=%d add=%d now=%d"), *DisplayName(), A, Add, Pouch[A]);
	return true;
}

void AXeniaCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	StepDist = 0.f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->Land, GetActorLocation() - FVector(0, 0, 90), 0.5f);
}

void AXeniaCharacter::Tick(float Dt)
{
	Super::Tick(Dt);
	HurtFlash = FMath::Max(0.f, HurtFlash - Dt); LootToastT -= Dt;
	RaidAlertT = FMath::Max(0.f, RaidAlertT - Dt); FovPunch = FMath::Max(0.f, FovPunch - Dt * 18.f);
	OrePop = FMath::Max(0.f, OrePop - Dt);
	HitMarker = FMath::Max(0.f, HitMarker - Dt);
	CritMarker = FMath::Max(0.f, CritMarker - Dt);
	KillMarker = FMath::Max(0.f, KillMarker - Dt);
	HurtDirT = FMath::Max(0.f, HurtDirT - Dt);
	HurtSndT -= Dt;
	BaseMsgT -= Dt; PlaceCd -= Dt; MeleeCd = FMath::Max(0.f, MeleeCd - Dt);
	if (IsLocallyControlled() && !bIsBot) TickLocal(Dt);
	if (bBuild && IsLocallyControlled()) TickBuild(Dt);
	else if (Ghost) Ghost->SetActorHiddenInGame(true);

	if (HasAuthority())
	{
		if (EmberT > 0.f) EmberT = FMath::Max(0.f, EmberT - Dt);
		TickAmmoServer(Dt);
		if (bItems) TickItemsServer(Dt);
		if (bDead) { DeadTimer -= Dt; if (DeadTimer <= 0.f) Respawn(); }
		else
		{
			TickDeposit(Dt);
			TickUnbury(Dt);
			TickTut(Dt);
			Regen -= Dt;
			if (Regen <= 0.f) Health = FMath::Min(MaxHealth, Health + (Loadout.Perk == 3 ? 24.f : 12.f) * Dt);
		}
	}
	TickCave(Dt, IsLocallyControlled());
	if (bDead) { Beam->SetVisibility(false); return; }

	const bool bLocal = IsLocallyControlled();
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (bLocal)
	{
		const bool bAim = bFiring || bBeam;
		AimHold = bAim ? 0.6f : FMath::Max(0.f, AimHold - Dt);
		if (bAds && (bBuild || bDead)) SetAds(false);
		AdsT = FMath::FInterpConstantTo(AdsT, bAds ? 1.f : 0.f, Dt, 5.5f * FMath::Max(0.3f, Weapon().AdsSpeed));   // about 0.18 s in or out
		if (IsPlayerControlled() && !bIsBot) TickPad(Dt);
		if (!HasAuthority() && (bSprint != bSentSprint || bAiming() != bSentAim || bAds != bSentAds))
		{
			bSentSprint = bSprint; bSentAim = bAiming(); bSentAds = bAds;
			ServerMoveState(bSentSprint, bSentAim, bSentAds);
		}
	}
	const bool bAimNow = bLocal ? bAiming() : bRemoteAim;
	const bool bSprintNow = bLocal ? bSprint : bRemoteSprint;
	const bool bAdsNow = bLocal ? bAds : bRemoteAds;
	// while shooting/mining, face the camera direction (shooter style); otherwise face movement
	M->bOrientRotationToMovement = !bAimNow;
	M->bUseControllerDesiredRotation = bAimNow;
	const float SpeedMul = (Loadout.Perk == 1 ? 1.12f : 1.f) * (GunPerk() == Xenia::GP_Swift ? 1.f + 0.1f * GunPerkF() : 1.f) * (StimT > 0.f ? 1.22f : 1.f) * (ItemUseT > 0.f ? 0.55f : 1.f);
	if (Gun && Gun->IsVisible() != bHoldingGun) Gun->SetVisibility(bHoldingGun);
	M->MaxWalkSpeed = (bAdsNow ? 330.f : (bAimNow ? 480.f : (bSprintNow ? 950.f : 600.f))) * SpeedMul;   // aiming down sights: slow and steady
	if (!Vehicle) TickWater(Dt);
	if (!Vehicle) TickLava(Dt);
	TickDriving(Dt);

	if (bLocal)
	{
		// over the shoulder: ADS pulls the camera in tight over the right shoulder and zooms (smooth blend)
		const float A = FMath::SmoothStep(0.f, 1.f, AdsT);
		Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, Vehicle ? 820.f : FMath::Lerp(bAiming() ? 300.f : 380.f, 165.f, A), Dt, Vehicle ? 4.f : 12.f);
		Boom->SocketOffset = Vehicle ? FVector(0, 0, 170) : FMath::Lerp(FVector(0, 70, 60), FVector(0, 58, 66), A);
		Boom->CameraLagSpeed = FMath::Lerp(16.f, 40.f, A);
		// v0.23 playtest: the camera ended up inside landing rocks (their simple collision is smaller than the rock).
		// Check the real (complex) shape of static scenery between the shoulder and the camera and pull in before it.
		if (!Vehicle)
		{
			const FVector From = Boom->GetComponentLocation() + GetActorRotation().RotateVector(FVector(0, 0, 40));
			const FVector To = Cam->GetComponentLocation();
			FHitResult CH;
			FCollisionQueryParams CQ(SCENE_QUERY_STAT(XeniaCamClip), true, this);
			if (GetWorld()->SweepSingleByObjectType(CH, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(14.f), CQ))
			{
				const float Dh = FVector::Dist(From, CH.Location);
				Boom->TargetArmLength = FMath::Min(Boom->TargetArmLength, FMath::Max(60.f, Dh - 30.f));
				Boom->bEnableCameraLag = false;   // lag would carry the camera back into the rock
			}
			else Boom->bEnableCameraLag = true;
		}
		{
			const float Punch = XeniaSettings::MotionAndShake() ? FovPunch * 2.5f : 0.f;
			const float Base = FMath::FInterpTo(Cam->FieldOfView + FovPunchApplied, AimFov(), Dt, 14.f);
			FovPunchApplied = Punch;
			Cam->SetFieldOfView(Base - Punch);
		}
		FireCooldown -= Dt; DryT -= Dt; LocalReloadT = FMath::Max(0.f, LocalReloadT - Dt);
		if (BoltT > 0.f) { BoltT -= Dt; if (BoltT <= 0.f) { PlayReloadCue(2); CamPunch = FMath::Max(CamPunch, 0.25f); } }
		SincePendingT += Dt;
		if (ShotsSent > ShotsTaken && SincePendingT > 1.2f) ShotsSent = ShotsTaken;   // a fire request got lost on the way: trust the server
		if (ShotsSent < ShotsTaken) ShotsSent = ShotsTaken;
		if (bFiring && !bBeam && FireCooldown <= 0.f)
		{
			if (CanShootNow())
			{
				if (Weapon().ReloadStyle == Xenia::RS_Shell) LocalReloadT = 0.f;   // stop loading shells and shoot
				FireShot();
				FireCooldown = 1.f / Weapon().Rate;
				if (Weapon().ReloadStyle == Xenia::RS_Bolt) BoltT = 0.35f;
			}
			else if (DryT <= 0.f && !bReloading && LocalReloadT <= 0.f)
			{
				// empty: a dry click, and reload on its own if there's anything to load
				DryT = 0.5f;
				if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) if (Hub->HitConfirm) UGameplayStatics::PlaySound2D(this, Hub->HitConfirm, 0.25f, 0.45f);
				if (Rounds > 0 || InfiniteRounds() || Weapon().ReloadStyle == Xenia::RS_Heat) StartReload();
			}
		}
		if (bBeam) TickBeamLocal(Dt); else Beam->SetVisibility(false);
		if (bBeam != bSentBeam)
		{
			bSentBeam = bBeam;
			if (HasAuthority()) bBeamOn = bBeam; else ServerSetBeam(bBeam);
		}
		if (bBeam && !BeamAudio->IsPlaying()) BeamAudio->Play();
		if (!bBeam && BeamAudio->IsPlaying()) BeamAudio->Stop();

		SinceShot += Dt;
		if (!bFiring) Spread = FMath::Max(0.f, Spread - Dt * 4.f);
		// recover the camera kick once the trigger is released
		if (IsPlayerControlled() && SinceShot > 0.08f && (KickPitch != 0.f || KickYaw != 0.f) && Controller)
		{
			const float K = FMath::Min(1.f, Dt * 12.f);   // v0.12: crisper recovery
			FRotator CR = Controller->GetControlRotation();
			CR.Pitch -= KickPitch * K; CR.Yaw -= KickYaw * K;
			Controller->SetControlRotation(CR);
			KickPitch *= (1.f - K); KickYaw *= (1.f - K);
			if (FMath::Abs(KickPitch) < 0.01f) { KickPitch = 0.f; KickYaw = 0.f; }
		}
		CamPunch = FMath::Max(0.f, CamPunch - Dt * 14.f);
		HurtShake = FMath::Max(0.f, HurtShake - Dt);
		TickFeel(Dt);
		const bool bShake = XeniaSettings::MotionAndShake();
		const float Sh = bShake ? (HurtShake * 24.f + (ShakeT > 0.f ? ShakeAmp * FMath::Min(1.f, ShakeT * 10.f) : 0.f)) : 0.f;
		const float Punch = bShake ? CamPunch : 0.f;
		Cam->SetRelativeLocation(FVector(-6.f * Punch, FMath::FRandRange(-Sh, Sh), FMath::FRandRange(-Sh, Sh)));
	}
	else
	{
		// other players' mining beams
		if (bBeamOn) DrawBeam(BeamEnd); else Beam->SetVisibility(false);
		if (bBeamOn && !BeamAudio->IsPlaying()) BeamAudio->Play();
		if (!bBeamOn && BeamAudio->IsPlaying()) BeamAudio->Stop();
	}

	// footsteps
	if (M->IsMovingOnGround())
	{
		StepDist += GetVelocity().Size2D() * Dt;
		if (StepDist > (bSprintNow ? 210.f : 165.f))
		{
			StepDist = 0.f;
			if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this))
				AXeniaAssetHub::Play(this, AXeniaAssetHub::Pick(Hub->Steps), GetActorLocation() - FVector(0, 0, 90), bLocal ? 0.3f : 0.45f, 0.1f);
		}
	}

	// reload placeholder: the gun tips down and rolls while the magazine goes in
	{
		const bool bRel = bReloading || (bLocal && LocalReloadT > 0.f);
		ReloadPose = FMath::FInterpTo(ReloadPose, bRel ? 1.f : 0.f, Dt, 10.f);
		if (ReloadPose > 0.001f || bRel)
		{
			const float Tm = GetWorld()->GetTimeSeconds();
			switch (Weapon().ReloadStyle)
			{
			case Xenia::RS_Shell: Gun->SetRelativeRotation(FRotator(-22.f * ReloadPose, 0.f, 34.f * ReloadPose + 8.f * ReloadPose * FMath::Sin(Tm * 12.f))); break;   // tipped over, thumbing shells in
			case Xenia::RS_Heat: Gun->SetRelativeRotation(FRotator(48.f * ReloadPose, 0.f, 0.f)); break;                                                              // muzzle up, venting
			case Xenia::RS_Single: Gun->SetRelativeRotation(FRotator(-55.f * ReloadPose, 0.f, 10.f * ReloadPose)); break;                                              // breach open
			default: Gun->SetRelativeRotation(FRotator(-38.f * ReloadPose, 0.f, 28.f * ReloadPose * FMath::Sin(Tm * 6.f))); break;
			}
		}
	}
	const bool bBeamVisual = bLocal ? bBeam : bBeamOn;
	if (MuzzleTimer > 0.f)
	{
		MuzzleTimer -= Dt;
		if (MuzzleTimer <= 0.f && !bBeamVisual) MuzzleLight->SetIntensity(0.f);
	}
	else if (!bBeamVisual) MuzzleLight->SetIntensity(0.f);
	if (!bBeamVisual) MuzzleLight->SetLightColor(FLinearColor(0.4f, 0.9f, 1.f));
}

// ------------------------------------------------------------------ economy, building and crafting
float AXeniaCharacter::DamageMult() const
{
	return (1.f + 0.04f * Loadout.UpTuning) * (EmberT > 0.f ? XeniaBase::EmberRoundsMult : 1.f);
}

void AXeniaCharacter::SyncBank()
{
	if (!IsLocallyControlled() || bIsBot) return;
	UXeniaSave* S = UXeniaSave::Get();
	S->Stockpile.SetNumZeroed(Xenia::NumOreTiers);
	S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	if (HasAuthority()) { for (int32 t = 0; t < 4; ++t) { Bank[t] = S->Stockpile[t]; Carry[t] = S->Carried[t]; } CarryGuns = S->CarriedGuns; Tut = S->Tut; RefreshWeapon(); SetAmmoState(S->Rounds, S->MagRounds, S->BeamWear); if (S->Pouch.Num() == Xenia::NumAmmo) SeedPouch(S->Pouch, S->Rounds); }
	else ServerSetTut(S->Tut);   // the server keeps everything else in its own record for this account
}

// The always-on server remembers every player's economy itself (in its world save). Called when they leave, every
// 30 s by the game mode, and when the server shuts down.
void AXeniaCharacter::WriteLedger()
{
	if (!HasAuthority() || bIsBot || AccountId.IsEmpty() || !bServerLedger) return;
	FXeniaLedger E;
	E.Name = DisplayName();
	E.Bank = { Bank[0], Bank[1], Bank[2], Bank[3] };
	E.Carry = { Carry[0], Carry[1], Carry[2], Carry[3] };
	E.Known = KnownGuns; E.CarryGuns = CarryGuns;
	E.Gear = { SrvGear[0], SrvGear[1], SrvGear[2] };
	E.Ammo = SrvAmmo; E.Tut = Tut;
	SyncPouch();
	E.Rounds = FMath::Min(Xenia::MaxRounds, Rounds + StoredMagRounds()); E.MagRounds = FMath::Max(0, Mag); E.BeamWear = BeamWear;
	E.Pouch = Pouch;
	E.LastSeenUnix = FDateTime::UtcNow().ToUnixTimestamp();
	if (bItems)
	{
		SyncHeldMag();
		E.bItemsInit = true; E.Inv = Inv; E.Stash = Stash; E.Blueprint = Blueprint; E.PackSlots = PackSlots; E.bToolsInit = bToolsInit;
		E.InvAtLogin = InvAtLogin; E.InvBeforeDeath = InvBeforeDeath; E.PlaySeconds = PlaySeconds; E.bProtectOff = bProtectOff;
		E.MagRounds = 0; E.Rounds = FMath::Min(Xenia::MaxRounds, Rounds);   // magazines live in the gun items
	}
	UXeniaSave::Get()->Ledger.Add(AccountId, E);
	UXeniaSave::MarkDirty();
}

// The server's record for this account (a new account starts from nothing: local saves are never imported).
void AXeniaCharacter::LoadLedger(const FString& Id, const FString& Name)
{
	AccountId = Id; bServerLedger = true; bProfileSynced = true; bTutSynced = true;
	FXeniaLedger E;
	if (const FXeniaLedger* Found = UXeniaSave::Get()->Ledger.Find(Id)) E = *Found;
	auto At = [](const TArray<int32>& A, int32 i, int32 Max) { return A.IsValidIndex(i) ? FMath::Clamp(A[i], 0, Max) : 0; };
	for (int32 t = 0; t < 4; ++t) { Bank[t] = At(E.Bank, t, 100000000); Carry[t] = At(E.Carry, t, 100000000); VerBagOre[t] = 0; }
	UE_LOG(LogTemp, Log, TEXT("XeniaLedger %s %s bank=%d carry=%d gear=%d/%d/%d"), *Name, E.LastSeenUnix > 0 ? TEXT("returning") : TEXT("new"), Bank[0] + Bank[1] + Bank[2] + Bank[3], Carry[0] + Carry[1] + Carry[2] + Carry[3], At(E.Gear, 0, 9), At(E.Gear, 1, 9), At(E.Gear, 2, 9));
	for (int32 g = 0; g < 3; ++g) SrvGear[g] = At(E.Gear, g, XeniaBase::MaxGear);
	SrvAmmo = FMath::Max(0, E.Ammo); Tut = FMath::Min<uint8>(E.Tut, 5);
	KnownGuns = E.Known; CarryGuns = E.CarryGuns; VerBagGuns.Reset();
	E.Name = Name;
	E.Bank = { Bank[0], Bank[1], Bank[2], Bank[3] }; E.Carry = { Carry[0], Carry[1], Carry[2], Carry[3] };
	E.Gear = { SrvGear[0], SrvGear[1], SrvGear[2] }; E.Ammo = SrvAmmo; E.Tut = Tut;
	// gear and name come from the account, whatever the player's loadout says
	Loadout.Name = Name;
	SetLoadoutServer(Loadout);
	SetAmmoState(E.Rounds, E.MagRounds, E.BeamWear);
	SeedPouch(E.Pouch, E.Rounds);   // v0.10: per-type ammo (a pre-v0.10 record gets starter ammo plus its old reserve as light rounds)
	E.Rounds = Rounds; E.MagRounds = Mag; E.BeamWear = BeamWear; E.Pouch = Pouch;
	InitItems(E);   // v0.8 real items (first time: a starter kit, and old Armory guns move into the Storage Crate)
	E.bItemsInit = true; E.Inv = Inv; E.Stash = Stash; E.PackSlots = PackSlots; E.InvAtLogin = InvAtLogin; E.bToolsInit = bToolsInit;
	UXeniaSave::Get()->Ledger.Add(Id, E);
	UE_LOG(LogTemp, Log, TEXT("XeniaAmmo %s record: mag=%d reserve=%d beam=%.0f"), *Name, Mag, Rounds, BeamWear);
	ClientWallet(E, UXeniaSave::Get()->Ledger.Num() > 0 && E.LastSeenUnix > 0 ? FString::Printf(TEXT("Welcome back, %s."), *Name) : FString::Printf(TEXT("Welcome to the Xenia server, %s. Everything you earn here is kept by the server."), *Name));
	UE_LOG(LogTemp, Log, TEXT("XeniaTrust %s account record: bank=%d,%d,%d,%d gear=%d,%d,%d ammo=%d guns=%d"), *Name, Bank[0], Bank[1], Bank[2], Bank[3], SrvGear[0], SrvGear[1], SrvGear[2], SrvAmmo, KnownGuns.Num());
}

void AXeniaCharacter::ClientWallet_Implementation(const FXeniaLedger& L, const FString& Msg)
{
	// mirror the server's record into this PC's server copy for menus; the server never reads it back
	UXeniaSave* S = UXeniaSave::Get();
	S->Stockpile.SetNumZeroed(Xenia::NumOreTiers); S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	for (int32 t = 0; t < 4; ++t)
	{
		S->Stockpile[t] = L.Bank.IsValidIndex(t) ? L.Bank[t] : 0;
		S->Carried[t] = L.Carry.IsValidIndex(t) ? L.Carry[t] : 0;
		if (!HasAuthority()) { Bank[t] = S->Stockpile[t]; Carry[t] = S->Carried[t]; }
	}
	S->AmmoPacks = L.Ammo;
	if (L.Gear.Num() == 3) { S->Loadout.UpPlating = L.Gear[0]; S->Loadout.UpBeam = L.Gear[1]; S->Loadout.UpTuning = L.Gear[2]; }
	S->Tut = L.Tut;
	bBaseDirty = true;
	if (!Msg.IsEmpty()) { BaseMsg = Msg; bBaseMsgOk = true; BaseMsgT = 5.f; }
	UE_LOG(LogTemp, Log, TEXT("XeniaWallet from server bank=%d,%d,%d,%d"), S->Stockpile[0], S->Stockpile[1], S->Stockpile[2], S->Stockpile[3]);
}

void AXeniaCharacter::Spend(const int32 C[4])
{
	for (int32 t = 0; t < 4; ++t) { const int32 FromBank = FMath::Min(Bank[t], C[t]); Bank[t] -= FromBank; Carry[t] = FMath::Max(0, Carry[t] - (C[t] - FromBank)); }
	ClientSpend(C[0], C[1], C[2], C[3]);
}

void AXeniaCharacter::GrantOre(int32 Tier, int32 N)
{
	if (N <= 0 || bIsBot) return;
	Tier = FMath::Clamp(Tier, 0, Xenia::NumOreTiers - 1);
	Bank[Tier] += N;
	ClientBankOre((uint8)Tier, N);
}

void AXeniaCharacter::ClientSpend_Implementation(int32 A, int32 B, int32 C, int32 D)
{
	UXeniaSave* S = UXeniaSave::Get();
	S->Stockpile.SetNumZeroed(Xenia::NumOreTiers);
	const int32 V[4] = { A, B, C, D };
	S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	for (int32 t = 0; t < 4; ++t) { const int32 FromBank = FMath::Min(S->Stockpile[t], V[t]); S->Stockpile[t] -= FromBank; S->Carried[t] = FMath::Max(0, S->Carried[t] - (V[t] - FromBank)); }
	if (!HasAuthority()) for (int32 t = 0; t < 4; ++t) { Bank[t] = S->Stockpile[t]; Carry[t] = S->Carried[t]; }
	UXeniaSave::MarkDirty();
	bBaseDirty = true;
	UE_LOG(LogTemp, Log, TEXT("XeniaSpend %d,%d,%d,%d stockpile=%d,%d,%d,%d"), A, B, C, D, S->Stockpile[0], S->Stockpile[1], S->Stockpile[2], S->Stockpile[3]);
}

void AXeniaCharacter::ClientBaseMsg_Implementation(const FString& Msg, bool bOk)
{
	BaseMsg = Msg; bBaseMsgOk = bOk; BaseMsgT = 3.5f; bBaseDirty = true;
	UE_LOG(LogTemp, Log, TEXT("XeniaBaseMsg ok=%d %s"), bOk ? 1 : 0, *Msg);
}

void AXeniaCharacter::ClientGear_Implementation(uint8 Kind, uint8 Level)
{
	FXeniaLoadout& L = UXeniaSave::Get()->Loadout;
	if (Kind == 0) L.UpPlating = Level; else if (Kind == 1) L.UpBeam = Level; else L.UpTuning = Level;
	UXeniaSave::Store();
	bBaseDirty = true;
}

void AXeniaCharacter::ClientAmmo_Implementation(int32 Delta)
{
	UXeniaSave* S = UXeniaSave::Get();
	S->AmmoPacks = FMath::Max(0, S->AmmoPacks + Delta);
	UXeniaSave::MarkDirty();
	bBaseDirty = true;
}

const uint8* AXeniaCharacter::Palette(int32& Num)
{
	static const uint8 P[] = { XeniaBase::P_Floor, XeniaBase::P_Wall, XeniaBase::P_Door, XeniaBase::P_Turret, XeniaBase::P_Workbench, XeniaBase::P_WeaponBench, XeniaBase::P_Crate, XeniaBase::P_MedStation, XeniaBase::P_Drill, XeniaBase::P_Refinery, XeniaBase::P_Tandem };
	Num = UE_ARRAY_COUNT(P);
	return P;
}

void AXeniaCharacter::ToggleBuild()
{
	if (bDead || !AXeniaBase::Get(GetWorld())) return;
	bBuild = !bBuild;
	bFiring = false;
	if (!bBuild && Ghost) Ghost->SetActorHiddenInGame(true);
}

void AXeniaCharacter::TickBuild(float Dt)
{
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || bDead) { bBuild = false; return; }
	if (!Ghost)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Ghost = GetWorld()->SpawnActor<AXeniaGhost>(AXeniaGhost::StaticClass(), FTransform::Identity, SP);
	}
	FHitResult H;
	const FVector From = Cam->GetComponentLocation();
	const FVector To = From + AimRotation().Vector() * 2600.f;
	FCollisionQueryParams Q(TEXT("XeniaBuildAim"), true, this);
	if (Ghost) Q.AddIgnoredActor(Ghost);
	AimPiece = nullptr;
	if (!GetWorld()->LineTraceSingleByChannel(H, From, To, ECC_Visibility, Q))
	{
		bBuildOk = false; BuildWhy = TEXT("Aim at the ground");
		if (Ghost) Ghost->SetActorHiddenInGame(true);
		return;
	}
	AimPiece = Cast<AXeniaPiece>(H.GetActor());
	BuildAt = H.ImpactPoint;
	if (!B->bClaimed)
	{
		// claiming: the whole plot is outlined where the core would go
		BuildType = XeniaBase::P_Core;
		FVector C;
		bBuildOk = B->CanClaim(H.ImpactPoint, BuildWhy, &C);
		int32 Cost[4]; XeniaBase::CoreCost(1, Cost);
		if (bBuildOk && !CanAfford(Cost)) { bBuildOk = false; BuildWhy = FString::Printf(TEXT("Claiming needs %s"), *XeniaBase::CostText(Cost)); }
		if (bBuildOk) BuildWhy = FString::Printf(TEXT("Click to claim this plot (%s)"), *XeniaBase::CostText(Cost));
		const float Half = (XeniaBase::PlotHalf(1) + 0.5f) * XeniaBase::Cell;
		if (Ghost) Ghost->Show(C + FVector(0, 0, 150), FVector(Half, Half, 150), 0.f, bBuildOk);
		return;
	}
	int32 N; const uint8* Pal = Palette(N);
	BuildType = Pal[FMath::Clamp(BuildSel, 0, N - 1)];
	// v0.22 free-form: wherever you aim, at your own angle (R turns it 15 degrees). Hold Sprint to line it up with
	// the nearest piece (soft snap is only a helper).
	const FIntPoint Cl = B->CellOf(H.ImpactPoint);
	BuildX = Cl.X; BuildY = Cl.Y; BuildR = 0;
	bBuildSnap = bSprint;
	const float FaceYaw = FMath::GridSnap(GetControlRotation().Yaw, 15.f) + BuildYawOff;
	B->FreeTransform(BuildType, H.ImpactPoint, FaceYaw, bBuildSnap, BuildLoc, BuildYaw);
	bBuildOk = B->CheckBuildFree(this, BuildType, BuildLoc, BuildYaw, BuildWhy);
	const XeniaBase::FDef& D = XeniaBase::Def(BuildType);
	if (bBuildOk && !CanAfford(D.Cost)) { bBuildOk = false; BuildWhy = FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(D.Cost)); }
	if (bBuildOk) BuildWhy = FString::Printf(TEXT("Click to build  (%s)"), *XeniaBase::CostText(D.Cost));
	const FVector Hf = AXeniaBase::GhostHalf(BuildType);
	if (Ghost) Ghost->Show(BuildLoc + FVector(0, 0, BuildType == XeniaBase::P_Floor ? -Hf.Z : Hf.Z), Hf, BuildYaw, bBuildOk);
}

void AXeniaCharacter::PlaceNow()
{
	if (PlaceCd > 0.f) return;
	PlaceCd = 0.2f;
	if (!bBuildOk) { BaseMsg = BuildWhy; bBaseMsgOk = false; BaseMsgT = 2.f; return; }
	if (BuildType == XeniaBase::P_Core) ServerBuild(BuildType, BuildX, BuildY, BuildR, BuildAt);
	else ServerBuildFree(BuildType, BuildLoc, BuildYaw);
}

void AXeniaCharacter::RemoveDown()
{
	if (!bBuild) return;
	if (AXeniaPiece* P = AimPiece.Get()) ServerRemovePiece(P);
}

void AXeniaCharacter::InteractDown()
{
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetController());
	if (!B || !PC || bDead) return;
	if (!B->bClaimed) { BaseMsg = *FString::Printf(TEXT("No base yet: press %s and claim a plot first"), *XeniaSettings::KeyLabel(XeniaSettings::Build)); bBaseMsgOk = false; BaseMsgT = 3.f; return; }
	if (!B->OnPlot(GetActorLocation(), 600.f)) { BaseMsg = TEXT("Go to your base to open the base menu (M shows it)"); bBaseMsgOk = false; BaseMsgT = 3.f; return; }
	PC->OpenBaseMenu();
}

bool AXeniaCharacter::CraftReady(FString& Why) const
{
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
		if (It->Type == XeniaBase::P_Workbench && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < XeniaBase::CraftRange) return true;
	Why = TEXT("Stand at a Workbench to craft");
	return false;
}

// ------------------------------------------------------------------ magazine, reserve rounds and the beam's condition (server-authoritative)
static int32 GunIdentity(const FXeniaLoadout& L) { return L.bLootGun ? (int32)(HashCombine(GetTypeHash(L.Gun.Seed), (uint32)L.Gun.Type * 7 + L.Gun.Maker * 31 + L.Gun.Rarity * 131) & 0x7fffffff) : -1 - (int32)L.Weapon; }

bool AXeniaCharacter::InfiniteRounds() const
{
	return bIsBot;
}

int32 AXeniaCharacter::ShownMag() const
{
	if (Mag < 0) return MagSize();
	if (HasAuthority()) return Mag;
	return FMath::Max(0, Mag - FMath::Max(0, ShotsSent - ShotsTaken));
}

void AXeniaCharacter::SetAmmoState(int32 InRounds, int32 InMag, float InWear)
{
	RefreshWeapon();
	Rounds = InRounds < 0 ? Xenia::StartRounds : FMath::Clamp(InRounds, 0, Xenia::MaxRounds);
	BeamWear = InWear < 0.f ? 100.f : FMath::Clamp(InWear, 0.f, 100.f);
	if (InMag < 0) Mag = MagSize();   // a new player starts with a full magazine
	else { Mag = FMath::Min(InMag, MagSize()); Rounds = FMath::Min(Xenia::MaxRounds, Rounds + FMath::Max(0, InMag - Mag)); }
	SeatedGun = GunIdentity(Loadout);
	GunMags.Reset();
	bReloading = false; ReloadLeft = 0.f;
	// the given reserve is the held gun's ammo type
	if (Pouch.Num() != Xenia::NumAmmo) Pouch.SetNumZeroed(Xenia::NumAmmo);
	PouchType = AmmoType(); Pouch[PouchType] = Rounds; PouchSeen = Rounds;
}

void AXeniaCharacter::SyncPouch()
{
	if (!HasAuthority() || bIsBot) return;
	if (Pouch.Num() != Xenia::NumAmmo) Pouch.SetNumZeroed(Xenia::NumAmmo);
	const int32 T = FMath::Clamp<int32>(AmmoType(), 0, Xenia::NumAmmo - 1);
	if (PouchType >= 0 && Rounds != PouchSeen) Pouch[PouchType] = FMath::Clamp(Pouch[PouchType] + (Rounds - PouchSeen), 0, Xenia::PouchCap(PouchType));
	PouchType = T;
	Rounds = Pouch[T]; PouchSeen = Rounds;
}

void AXeniaCharacter::AddPouch(int32 A, int32 N)
{
	if (!HasAuthority() || A < 0 || A >= Xenia::NumAmmo) return;
	SyncPouch();
	Pouch[A] = FMath::Clamp(Pouch[A] + N, 0, Xenia::PouchCap(A));
	if (A == PouchType) { Rounds = Pouch[A]; PouchSeen = Rounds; }
}

void AXeniaCharacter::SeedPouch(const TArray<int32>& From, int32 LegacyRounds)
{
	if (!HasAuthority()) return;
	Pouch.SetNumZeroed(Xenia::NumAmmo);
	if (From.Num() == Xenia::NumAmmo)
		for (int32 A = 0; A < Xenia::NumAmmo; ++A) Pouch[A] = FMath::Clamp(From[A], 0, Xenia::PouchCap(A));
	else
		for (int32 A = 0; A < Xenia::NumAmmo; ++A) Pouch[A] = Xenia::StarterAmmo(A);
	if (From.Num() != Xenia::NumAmmo && LegacyRounds > 0) Pouch[Xenia::AM_Light] = FMath::Clamp(FMath::Max(Pouch[Xenia::AM_Light], LegacyRounds), 0, Xenia::PouchCap(Xenia::AM_Light));
	PouchType = -1;
	SyncPouch();
}

float AXeniaCharacter::ReloadTimeFor(int32 MagNow) const
{
	const FXeniaWeapon& W = Weapon();
	switch (W.ReloadStyle)
	{
	case Xenia::RS_Shell: return FMath::Max(0.3f, W.Reload + 0.25f);                                   // first shell has a little lead-in
	case Xenia::RS_Heat: return FMath::Max(0.3f, MagNow > 0 && W.TacReload > 0.f ? W.TacReload : W.Reload);   // vent early = quicker
	case Xenia::RS_Mag: return FMath::Max(0.3f, MagNow > 0 && W.TacReload > 0.f ? W.TacReload : W.Reload);    // tactical reload
	default: return FMath::Max(0.3f, W.Reload);
	}
}

void AXeniaCharacter::PlayReloadCue(int32 Kind)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return;
	USoundBase* S = nullptr; float Vol = 0.45f, Pitch = 1.f;
	switch (Kind)
	{
	case 1: S = Hub->HitConfirm; Vol = 0.4f; Pitch = 0.62f; break;                      // a shell thumbed in
	case 2: S = Hub->OreCrack; Vol = 0.35f; Pitch = 1.7f; break;                        // bolt worked
	case 3: S = Hub->Land; Vol = 0.5f; Pitch = 1.9f; break;                             // heat vent hiss
	case 4: S = Hub->OreCrack; Vol = 0.5f; Pitch = 0.6f; break;                         // rocket seated
	default: S = AXeniaAssetHub::Pick(Hub->OreHitSounds); Vol = 0.4f; Pitch = 1.45f; break;   // mag out
	}
	if (S) UGameplayStatics::PlaySound2D(this, S, Vol * XeniaSettings::VolSfx(), Pitch);
}

void AXeniaCharacter::ClientReloadCue_Implementation(uint8 Kind) { PlayReloadCue(Kind); }

void AXeniaCharacter::ReseatMag()
{
	if (!HasAuthority()) return;
	const int32 Id = GunIdentity(Loadout);
	if (Mag < 0) { Mag = MagSize(); SeatedGun = Id; return; }
	if (Id != SeatedGun)
	{
		// a different gun: the old gun keeps what's left in its magazine, and the new one comes up with whatever it had
		// last time (empty if it was never loaded). Filling it is a normal timed reload from the reserve: switching guns
		// is never a free reload (v0.6 refilled the magazine instantly).
		bReloading = false; ReloadLeft = 0.f;
		if (InfiniteRounds()) Mag = MagSize();
		else
		{
			if (SeatedGun != INT32_MIN && Mag > 0) GunMags.Add(SeatedGun, Mag);
			int32 Kept = 0; GunMags.RemoveAndCopyValue(Id, Kept);
			while (GunMags.Num() > 8) { auto It = GunMags.CreateIterator(); Rounds = FMath::Min(Xenia::MaxRounds, Rounds + It.Value()); It.RemoveCurrent(); }
			Mag = FMath::Min(Kept, MagSize());
			Rounds = FMath::Min(Xenia::MaxRounds, Rounds + (Kept - Mag));
		}
		SeatedGun = Id;
		UE_LOG(LogTemp, Log, TEXT("XeniaAmmo %s new gun: mag=%d/%d reserve=%d stored=%d"), *DisplayName(), Mag, MagSize(), Rounds, StoredMagRounds());
		if (!InfiniteRounds() && Mag < MagSize() && Rounds > 0 && !bDead && !bIsBot) StartReloadServer();
	}
	else if (Mag > MagSize()) { Rounds = FMath::Min(Xenia::MaxRounds, Rounds + Mag - MagSize()); Mag = MagSize(); }
}

bool AXeniaCharacter::StartReloadServer()
{
	if (bDead || bReloading || bIsBot) return false;
	if (Mag < 0) ReseatMag();
	if (Mag >= MagSize()) return false;
	SyncPouch();
	if (Weapon().ReloadStyle != Xenia::RS_Heat && Rounds <= 0 && !InfiniteRounds() && !EmergencyAmmo()) return false;
	bReloading = true;
	ReloadDur = ReloadLeft = ReloadTimeFor(Mag);
	ClientReloadCue((uint8)(Weapon().ReloadStyle == Xenia::RS_Heat ? 3 : (Weapon().ReloadStyle == Xenia::RS_Single ? 4 : 0)));
	return true;
}

void AXeniaCharacter::ServerReload_Implementation() { if (RpcGate(TEXT("ServerReload"))) StartReloadServer(); }

void AXeniaCharacter::StartReload()
{
	if (bDead || bReloading || LocalReloadT > 0.f || ShownMag() >= MagSize()) return;
	if (Weapon().ReloadStyle != Xenia::RS_Heat && Rounds <= 0 && !InfiniteRounds())
	{
		// v0.13: ask the server anyway; it hands out emergency ammo (or says when it can)
		if (HasAuthority()) StartReloadServer(); else ServerReload();
		return;
	}
	// the bar starts at once; the server runs the real clock. Shell-by-shell shows the time for the whole tube.
	LocalReloadDur = LocalReloadT = Weapon().ReloadStyle == Xenia::RS_Shell ? ReloadTimeFor(ShownMag()) + Weapon().Reload * FMath::Max(0, FMath::Min(MagSize() - ShownMag(), Rounds) - 1) : ReloadTimeFor(ShownMag());
	if (HasAuthority()) StartReloadServer(); else ServerReload();
}

void AXeniaCharacter::TickAmmoServer(float Dt)
{
	SyncPouch();
	const FXeniaWeapon& RW = Weapon();
	if (!bReloading && RW.ReloadStyle == Xenia::RS_Heat && Mag >= 0 && Mag < MagSize() && GetWorld()->GetTimeSeconds() - LastServerShot > 0.6f)
	{
		HeatAcc += Dt * 9.f;   // cools on its own once you stop firing
		while (HeatAcc >= 1.f && Mag < MagSize()) { ++Mag; HeatAcc -= 1.f; }
	}
	if (!bReloading) return;
	if (bDead) { bReloading = false; return; }
	ReloadLeft -= Dt;
	if (ReloadLeft > 0.f) return;
	if (RW.ReloadStyle == Xenia::RS_Heat) { bReloading = false; Mag = MagSize(); HeatAcc = 0.f; ClientReloadCue(3); return; }
	if (RW.ReloadStyle == Xenia::RS_Shell)
	{
		if (Mag < 0) Mag = 0;
		if (Mag < MagSize() && (Rounds > 0 || InfiniteRounds())) { ++Mag; if (!InfiniteRounds()) --Rounds; ClientReloadCue(1); }
		if (Mag < MagSize() && (Rounds > 0 || InfiniteRounds())) { ReloadLeft = RW.Reload; return; }
		bReloading = false;
		SaveAmmoLocal();
		return;
	}
	bReloading = false;
	if (RW.ReloadStyle == Xenia::RS_Bolt || RW.ReloadStyle == Xenia::RS_Single) ClientReloadCue(RW.ReloadStyle == Xenia::RS_Bolt ? 2 : 4);
	const int32 Want = FMath::Max(0, MagSize() - FMath::Max(0, Mag));
	const int32 Got = InfiniteRounds() ? Want : FMath::Min(Want, Rounds);
	Mag = FMath::Max(0, Mag) + Got;
	if (!InfiniteRounds()) Rounds -= Got;
	SaveAmmoLocal();
	UE_LOG(LogTemp, Log, TEXT("XeniaAmmo %s reloaded mag=%d/%d reserve=%d"), *DisplayName(), Mag, MagSize(), Rounds);
}

void AXeniaCharacter::LootRounds(int32 N, const TCHAR* Why)
{
	if (!HasAuthority() || bIsBot || N <= 0 || !IsPlayerControlled() || InfiniteRounds()) return;
	SyncPouch();
	const int32 T = AmmoType();
	const int32 Give = FMath::Max(1, FMath::RoundToInt(N * (float)Xenia::PouchCap(T) / Xenia::PouchCap(Xenia::AM_Light)));
	const int32 Before = Rounds;
	AddPouch(T, Give);
	if (Rounds == Before) return;
	SaveAmmoLocal();
	ClientRounds(Rounds - Before, *FString::Printf(TEXT("%s, %s"), Xenia::AmmoName(T), Why));
	UE_LOG(LogTemp, Log, TEXT("XeniaAmmo %s looted %d rounds (%s) reserve=%d"), *DisplayName(), Rounds - Before, Why, Rounds);
}

void AXeniaCharacter::ClientRounds_Implementation(int32 N, const FString& Why)
{
	if (LootToastT > 2.6f) return;   // a gun toast is still up
	LootToast = FString::Printf(TEXT("+%d ROUNDS  (%s)"), N, *Why); LootColor = FLinearColor(1.f, 0.85f, 0.35f); LootToastT = 2.5f;
}

void AXeniaCharacter::SaveAmmoLocal()
{
	// offline runs (the test range is infinite; automated tests): the profile keeps the numbers. On the server the
	// account record keeps them (WriteLedger).
	if (!HasAuthority() || !IsLocallyControlled() || bIsBot || bServerLedger || InfiniteRounds()) return;
	UXeniaSave* S = UXeniaSave::Get();
	SyncPouch();
	S->Rounds = FMath::Min(Xenia::MaxRounds, Rounds + StoredMagRounds()); S->MagRounds = FMath::Max(0, Mag); S->BeamWear = BeamWear;
	S->Pouch = Pouch;
	UXeniaSave::MarkDirty();
}

void AXeniaCharacter::TickFeel(float Dt)
{
	if (HitStopT > 0.f)
	{
		HitStopT -= Dt;
		if (HitStopT <= 0.f) { if (AActor* V = HitStopVictim.Get()) V->CustomTimeDilation = 1.f; HitStopVictim = nullptr; }
	}
	ShakeT = FMath::Max(0.f, ShakeT - Dt);
}

void AXeniaCharacter::DoUseAmmo()
{
	UXeniaSave* S = UXeniaSave::Get();
	if (S->AmmoPacks <= 0) return;
	S->AmmoPacks--; UXeniaSave::MarkDirty();
	bBaseDirty = true;
	ServerUseAmmo();
}

void AXeniaCharacter::ServerBuild_Implementation(uint8 Type, int32 X, int32 Y, uint8 Rot, FVector_NetQuantize At)
{
	if (!RpcGate(TEXT("ServerBuild"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || bDead || FVector::Dist(At, GetActorLocation()) > 3500.f) return;
	FString Msg;
	const bool bOk = Type == XeniaBase::P_Core ? B->TryClaim(this, At, Msg) : B->TryBuild(this, Type, X, Y, Rot, Msg);
	ClientBaseMsg(Msg, bOk);
}

void AXeniaCharacter::ServerBuildFree_Implementation(uint8 Type, FVector_NetQuantize Loc, float Yaw)
{
	if (!RpcGate(TEXT("ServerBuildFree"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || bDead || FVector::Dist(Loc, GetActorLocation()) > 3500.f || !FMath::IsFinite(Yaw)) return;
	FString Msg;
	const bool bOk = B->TryBuildFree(this, Type, Loc, Yaw, Msg) != nullptr;
	ClientBaseMsg(Msg, bOk);
}

void AXeniaCharacter::ServerRemovePiece_Implementation(AXeniaPiece* P)
{
	if (!RpcGate(TEXT("ServerRemovePiece"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || !P || FVector::Dist(P->GetActorLocation(), GetActorLocation()) > 3500.f) return;
	FString Msg; const bool bOk = B->TryRemove(this, P, Msg);
	ClientBaseMsg(Msg, bOk);
}

void AXeniaCharacter::ServerUpgradePiece_Implementation(AXeniaPiece* P)
{
	if (!RpcGate(TEXT("ServerUpgradePiece"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B) return;
	FString Msg; const bool bOk = B->TryUpgrade(this, P, Msg);
	ClientBaseMsg(Msg, bOk);
}

void AXeniaCharacter::ServerCoreUp_Implementation()
{
	if (!RpcGate(TEXT("ServerCoreUp"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B) return;
	FString Msg; const bool bOk = B->TryCoreUp(this, Msg);
	ClientBaseMsg(Msg, bOk);
}

void AXeniaCharacter::ServerCraft_Implementation(uint8 Kind, uint8 A, uint8 Bv)
{
	if (!RpcGate(TEXT("ServerCraft"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	FString Msg;
	if (!CraftReady(Msg)) { ClientBaseMsg(Msg, false); return; }
	const int32 HaveTier = (B && B->bClaimed) ? B->CoreTier : XeniaBase::WorldBenchTier;
	int32 C[4];
	if (Kind == 0)   // forge a gun: A = type, B = rarity
	{
		const int32 Rar = FMath::Clamp<int32>(Bv, 1, 4), Type = FMath::Clamp<int32>(A, 0, Xenia::NumWeapons - 1);
		if (HaveTier < XeniaBase::GunTier(Rar)) { ClientBaseMsg(FString::Printf(TEXT("%s guns need core tier %d"), Xenia::RarityName(Rar), XeniaBase::GunTier(Rar)), false); return; }
		XeniaBase::GunCost(Rar, C);
		if (!CanAfford(C)) { ClientBaseMsg(FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)), false); return; }
		FRandomStream R(FMath::Rand());
		FXeniaGun G = Xenia::RollGun(R, Rar, 0);
		G.Type = (uint8)Type; G.Rarity = (uint8)Rar;
		if (bItems && !CanAdd(Xenia::MakeGunItem(G))) { ClientBaseMsg(TEXT("No room: free a hotbar or backpack slot (Tab)"), false); return; }
		Spend(C);
		NoteKnownGun(G);
		if (bItems) AddItem(Xenia::MakeGunItem(G), TEXT("craft"));
		else ClientGetLoot(G, false);
		ClientBaseMsg(FString::Printf(TEXT("Forged: %s %s"), Xenia::RarityName(Rar), *Xenia::GunName(G)), true);
		if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("%s forged a %s %s"), *DisplayName(), Xenia::RarityName(Rar), *Xenia::GunName(G)));
		UE_LOG(LogTemp, Log, TEXT("XeniaCraft gun rarity=%s name=%s"), Xenia::RarityName(Rar), *Xenia::GunName(G));
		return;
	}
	if (Kind == 1)   // a pack of Charged Rounds
	{
		XeniaBase::AmmoCost(C);
		if (!CanAfford(C)) { ClientBaseMsg(FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)), false); return; }
		Spend(C); ClientAmmo(1); if (bServerLedger) ++SrvAmmo;
		ClientBaseMsg(TEXT("Crafted a pack of Charged Rounds"), true);
		UE_LOG(LogTemp, Log, TEXT("XeniaCraft ammo"));
		return;
	}
	if (Kind == 3)   // an ammo box: reserve rounds
	{
		XeniaBase::RoundsCost(C);
		if (Rounds >= Xenia::MaxRounds) { ClientBaseMsg(FString::Printf(TEXT("You can carry %d rounds at most"), Xenia::MaxRounds), false); return; }
		if (!CanAfford(C)) { ClientBaseMsg(FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)), false); return; }
		Spend(C);
		AddPouch(AmmoType(), FMath::Max(1, Xenia::AmmoBoxRounds * Xenia::PouchCap(AmmoType()) / Xenia::PouchCap(Xenia::AM_Light)));
		SaveAmmoLocal();
		ClientBaseMsg(FString::Printf(TEXT("Crafted an ammo box: +%d rounds (%d in reserve)"), Xenia::AmmoBoxRounds, Rounds), true);
		UE_LOG(LogTemp, Log, TEXT("XeniaCraft rounds reserve=%d"), Rounds);
		return;
	}
	if (Kind == 4)   // repair the mining beam
	{
		if (BeamWear >= 99.f) { ClientBaseMsg(TEXT("Your mining beam is already in good shape"), false); return; }
		XeniaBase::BeamRepairCost(BeamWear, C);
		if (!CanAfford(C)) { ClientBaseMsg(FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)), false); return; }
		Spend(C);
		BeamWear = 100.f;
		SaveAmmoLocal();
		ClientBaseMsg(TEXT("Mining beam repaired"), true);
		UE_LOG(LogTemp, Log, TEXT("XeniaCraft beam repaired"));
		return;
	}
	if (Kind == 2)   // gear upgrade: A = kind
	{
		const int32 K = FMath::Clamp<int32>(A, 0, 2);
		uint8& Lv = K == 0 ? Loadout.UpPlating : (K == 1 ? Loadout.UpBeam : Loadout.UpTuning);
		if (Lv >= XeniaBase::MaxGear) { ClientBaseMsg(TEXT("Already maxed"), false); return; }
		XeniaBase::GearCost(K, Lv, C);
		if (!CanAfford(C)) { ClientBaseMsg(FString::Printf(TEXT("Needs %s"), *XeniaBase::CostText(C)), false); return; }
		Spend(C);
		Lv++;
		if (bServerLedger) SrvGear[K] = Lv;
		if (K == 0) { MaxHealth += 8.f; Health += 8.f; }
		ClientGear((uint8)K, Lv);
		ClientBaseMsg(FString::Printf(TEXT("%s level %d"), XeniaBase::GearName(K), Lv), true);
		UE_LOG(LogTemp, Log, TEXT("XeniaCraft gear=%s lv=%d"), XeniaBase::GearName(K), Lv);
		return;
	}
}

void AXeniaCharacter::ServerUseAmmo_Implementation()
{
	if (!RpcGate(TEXT("ServerUseAmmo"))) return;
	if (bServerLedger) { if (SrvAmmo <= 0) return; --SrvAmmo; }
	EmberT = XeniaBase::EmberRoundsSeconds;
	ClientBaseMsg(TEXT("Charged Rounds loaded: +20% damage for 4 minutes"), true);
}

void AXeniaCharacter::ServerRepairAll_Implementation()
{
	if (!RpcGate(TEXT("ServerRepairAll"))) return;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B || !B->bClaimed) return;
	FString Msg; const bool bOk = B->TryRepairAll(this, Msg);
	ClientBaseMsg(Msg, bOk);
}

// ------------------------------------------------------------------ carried ore, deposits and the death bag
void AXeniaCharacter::ClientCarryOre_Implementation(uint8 Tier, int32 N)
{
	const int32 T = FMath::Clamp<int32>(Tier, 0, Xenia::NumOreTiers - 1);
	LastOreGain = N; LastOreTier = T; OrePop = 1.2f;
	UXeniaSave* S = UXeniaSave::Get();
	S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	S->Carried[T] += N;
	S->OreValueBanked += N * Xenia::OreValue(T);
	if (T > S->DeepestTier) S->DeepestTier = T;
	UXeniaSave::MarkDirty();
}

// server: on your own plot, whatever you carry is banked (safe from death)
void AXeniaCharacter::TickDeposit(float Dt)
{
	DepositT -= Dt;
	if (DepositT > 0.f || bIsBot || !IsPlayerControlled()) return;
	DepositT = 0.5f;
	if (!CarriesAnything()) return;
	const AXeniaBase* B = AXeniaBase::Get(GetWorld());
	const bool bOnPlot = B && B->bClaimed && B->OnPlot(GetActorLocation(), 300.f);
	bool bAtWorld = false;
	if (!bOnPlot)
		for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
			if (It->bWorld && (It->Type == XeniaBase::P_Crate || It->Type == XeniaBase::P_Workbench) && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < XeniaBase::CraftRange)
			{ bAtWorld = true; break; }
	if (!bOnPlot && !bAtWorld) return;
	int32 V = 0;
	for (int32 t = 0; t < 4; ++t) { Bank[t] += Carry[t]; V += Carry[t] * Xenia::OreValue(t); }
	if (bItems)
	{
		Inv.SetNum(InvSize());
		for (FXeniaItem& It : Inv)
		{
			const int32 WT = Xenia::WildBankTier(It.Kind);
			const int32 Tier = WT >= 0 ? WT : Xenia::OreTierOfItem(It.Kind);
			if (Tier < 0 || It.IsEmpty()) continue;
			const int32 N = WT >= 0 ? It.Count * Xenia::WildBankMult(It.Kind) : It.Count;   // v0.15: trade goods from the hunt
			Bank[Tier] += N;
			V += N * Xenia::OreValue(Tier);
			XeniaItems::Log(this, TEXT("bank"), It);
			ClientBankOre((uint8)Tier, N);
			It = FXeniaItem();
		}
	}
	UE_LOG(LogTemp, Log, TEXT("XeniaBag deposit by=%s ore=%d,%d,%d,%d guns=%d value=%d"), *DisplayName(), Carry[0], Carry[1], Carry[2], Carry[3], CarryGuns.Num(), V);
	for (int32 t = 0; t < 4; ++t) Carry[t] = 0;
	CarryGuns.Reset();
	ClientDeposit();
}

void AXeniaCharacter::ClientDeposit_Implementation()
{
	UXeniaSave* S = UXeniaSave::Get();
	S->Stockpile.SetNumZeroed(Xenia::NumOreTiers); S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	FString What; int32 N = 0;
	for (int32 t = 0; t < 4; ++t) if (S->Carried[t] > 0) { What += FString::Printf(TEXT("%s%d %s"), What.IsEmpty() ? TEXT("") : TEXT(", "), S->Carried[t], Xenia::OreShort(t)); S->Stockpile[t] += S->Carried[t]; S->Carried[t] = 0; ++N; }
	if (S->CarriedGuns.Num()) What += FString::Printf(TEXT("%s%d gun%s"), What.IsEmpty() ? TEXT("") : TEXT(", "), S->CarriedGuns.Num(), S->CarriedGuns.Num() > 1 ? TEXT("s") : TEXT(""));
	S->CarriedGuns.Reset();
	if (!HasAuthority()) for (int32 t = 0; t < 4; ++t) { Bank[t] = S->Stockpile[t]; Carry[t] = 0; }
	UXeniaSave::Store();
	if (!What.IsEmpty()) { BaseMsg = FString::Printf(TEXT("Banked at your base: %s"), *What); bBaseMsgOk = true; BaseMsgT = 3.5f; }
	bBaseDirty = true;
}

void AXeniaCharacter::DropBag()
{
	if (!HasAuthority() || bIsBot || !IsPlayerControlled() || !CarriesAnything() || !AXeniaBase::Get(GetWorld())) return;
	FVector At = GetActorLocation();
	FHitResult H; FCollisionQueryParams Q(TEXT("XeniaBag"), false, this);
	if (GetWorld()->LineTraceSingleByChannel(H, At, At - FVector(0, 0, 3000), ECC_WorldStatic, Q)) At = H.ImpactPoint;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaBag* Bag = GetWorld()->SpawnActor<AXeniaBag>(AXeniaBag::StaticClass(), FTransform(At), SP);
	if (!Bag) return;
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const int32 Was[4] = { Carry[0], Carry[1], Carry[2], Carry[3] };
	for (int32 t = 0; t < 4; ++t) { Bag->Ore[t] = Carry[t]; Carry[t] = 0; }
	Bag->Guns = CarryGuns; Bag->NumGuns = CarryGuns.Num(); CarryGuns.Reset();
	if (bItems) MoveItemsToCapsule(Bag);
	Bag->Owner = this; Bag->OwnerName = DisplayName(); Bag->ExpireAt = Now + AXeniaBag::BagSeconds;
	Bag->bPvPDrop = bPvPDeath;
	LastBag = Bag; BagAt = At; BagUntil = Bag->ExpireAt; BagWhat = Bag->Contents();
	UE_LOG(LogTemp, Log, TEXT("XeniaBag dropped owner=%s at=%s contents=%s"), *DisplayName(), *At.ToCompactString(), *BagWhat);
	ClientBagDropped(BagWhat, Was[0], Was[1], Was[2], Was[3], Bag->Guns, At);
}

void AXeniaCharacter::ClientBagDropped_Implementation(const FString& What, int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns, FVector At)
{
	UXeniaSave* S = UXeniaSave::Get();
	// remember the bag in your own profile: if you quit before getting it back, it's put back next time
	S->BagOre = { A, B, C, D }; S->BagGuns = Guns; S->BagLoc = At; S->BagLeft = AXeniaBag::BagSeconds;
	bBagRestoreSent = true;
	S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	for (int32& V : S->Carried) V = 0;
	bool bLostEquipped = false;
	for (const FXeniaGun& G : S->CarriedGuns)
	{
		const int32 I = S->Armory.IndexOfByKey(G);
		if (I != INDEX_NONE) S->Armory.RemoveAt(I);
		if (S->Loadout.bLootGun && S->Loadout.Gun == G) { S->Loadout.bLootGun = false; bLostEquipped = true; }
	}
	S->CarriedGuns.Reset();
	if (!HasAuthority()) for (int32 t = 0; t < 4; ++t) Carry[t] = 0;
	UXeniaSave::Store();
	BaseMsg = FString::Printf(TEXT("You dropped your bag (%s) - get it back within 5 minutes"), *What); bBaseMsgOk = false; BaseMsgT = 6.f;
	if (bLostEquipped) SendSavedLoadout();
}

void AXeniaCharacter::RecoverBag(const int32 In[4], const TArray<FXeniaGun>& Guns)
{
	for (int32 t = 0; t < 4; ++t) Carry[t] += In[t];
	CarryGuns.Append(Guns);
	ClientRecoverBag(In[0], In[1], In[2], In[3], Guns);
}

void AXeniaCharacter::ClientRecoverBag_Implementation(int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns)
{
	UXeniaSave* S = UXeniaSave::Get();
	S->Carried.SetNumZeroed(Xenia::NumOreTiers);
	const int32 V[4] = { A, B, C, D };
	for (int32 t = 0; t < 4; ++t) S->Carried[t] += V[t];
	for (const FXeniaGun& G : Guns) S->CarriedGuns.Add(G);
	S->BagOre.Reset(); S->BagGuns.Reset(); S->BagLeft = 0.f;
	if (!HasAuthority()) for (int32 t = 0; t < 4; ++t) Carry[t] = S->Carried[t];
	UXeniaSave::Store();
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->KillConfirm, GetActorLocation(), 0.7f, 0.f);
}

void AXeniaCharacter::ClearBagMarker(AXeniaBag* B)
{
	if (LastBag.Get() == B) { BagUntil = 0.f; BagWhat.Reset(); }
}

void AXeniaCharacter::EndPlay(const EEndPlayReason::Type Why)
{
	if (HasAuthority() && Vehicle) Vehicle->Exit(true);
	// the owner left: their bag is saved on their own PC and comes back with them, so don't leave a copy here
	// (on the always-on server the bag stays in the world instead: the server keeps the player's record)
	if (HasAuthority() && !IsLocallyControlled() && !bServerLedger) if (AXeniaBag* Bag = LastBag.Get()) Bag->Destroy();
	if (IsLocallyControlled() && !bIsBot) UXeniaSave::Store();
	Super::EndPlay(Why);
}

void AXeniaCharacter::ServerRestoreBag_Implementation(int32 A, int32 B, int32 C, int32 D, const TArray<FXeniaGun>& Guns, FVector At, float Left)
{
	// only what the sealed profile vouched for, once; the position stays on the map
	if (!bProfileSynced) return;
	int32 In[4] = { A, B, C, D };
	int32 Sum = 0;
	for (int32 t = 0; t < 4; ++t) { In[t] = FMath::Clamp(In[t], 0, VerBagOre[t]); Sum += In[t]; VerBagOre[t] = 0; }
	TArray<FXeniaGun> Ok;
	for (const FXeniaGun& G : Guns) { const int32 I = VerBagGuns.IndexOfByKey(G); if (I != INDEX_NONE) { Ok.Add(G); VerBagGuns.RemoveAt(I); } }
	if (Sum == 0 && Ok.Num() == 0) return;
	FVector P = At; P.X = FMath::Clamp<double>(P.X, -Xenia::MapHalf, Xenia::MapHalf); P.Y = FMath::Clamp<double>(P.Y, -Xenia::MapHalf, Xenia::MapHalf);
	RestoreBag(In, Ok, P, Left);
}

void AXeniaCharacter::RestoreBag(const int32 In[4], const TArray<FXeniaGun>& Guns, const FVector& At, float Left)
{
	if (!HasAuthority() || LastBag.IsValid() || !AXeniaBase::Get(GetWorld())) return;
	// the saved spot must still be open ground in this world (not inside rock, not over a drop); otherwise the bag
	// comes back beside you
	FVector Spot = At;
	const AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
	auto OpenGround = [&](const FVector& P) -> bool
	{
		if (!VF || !VF->IsReady() || !VF->ContainsXY(P.X, P.Y)) return false;
		if (XeniaMatter::IsSolid(VF->AtWorld(P + FVector(0, 0, 40.f)))) return false;   // buried
		for (float D = 0.f; D < 300.f; D += 40.f) if (XeniaMatter::IsSolid(VF->AtWorld(P - FVector(0, 0, D)))) return true;
		return false;   // nothing under it
	};
	if (!OpenGround(Spot))
	{
		Spot = GetActorLocation();
		FHitResult H; FCollisionQueryParams Q(TEXT("XeniaBagRestore"), false, this);
		if (GetWorld()->LineTraceSingleByChannel(H, Spot, Spot - FVector(0, 0, 3000), ECC_WorldStatic, Q)) Spot = H.ImpactPoint;
		UE_LOG(LogTemp, Log, TEXT("XeniaBag saved spot %s is not open ground here: placed beside the owner at %s"), *At.ToCompactString(), *Spot.ToCompactString());
	}
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaBag* Bag = GetWorld()->SpawnActor<AXeniaBag>(AXeniaBag::StaticClass(), FTransform(Spot), SP);
	if (!Bag) return;
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	for (int32 t = 0; t < 4; ++t) Bag->Ore[t] = FMath::Clamp(In[t], 0, 100000);
	Bag->Guns = Guns; Bag->NumGuns = Guns.Num();
	Bag->Owner = this; Bag->OwnerName = DisplayName(); Bag->ExpireAt = Now + FMath::Clamp(Left, 60.f, AXeniaBag::BagSeconds);
	LastBag = Bag; BagAt = Spot; BagUntil = Bag->ExpireAt; BagWhat = Bag->Contents();
	UE_LOG(LogTemp, Log, TEXT("XeniaBag restored owner=%s at=%s left=%.0f contents=%s"), *DisplayName(), *Spot.ToCompactString(), Bag->ExpireAt - Now, *BagWhat);
	ClientBaseMsg(FString::Printf(TEXT("Your bag from last time is still out there (%s)"), *BagWhat), true);
}

// owner side: keep the saved bag's remaining time current (so a quit pauses it), and drop it once it's gone
void AXeniaCharacter::TickLocal(float Dt)
{
	TickFocus(Dt);
	TickDeathCam(Dt);
	for (int32 i = HitNums.Num() - 1; i >= 0; --i) { HitNums[i].T += Dt; if (HitNums[i].T > 0.9f) HitNums.RemoveAt(i); }
	ShieldBreakT = FMath::Max(0.f, ShieldBreakT - Dt); HeadT = FMath::Max(0.f, HeadT - Dt);
	if (ActionIC.IsValid() && BoundKeysVer != XeniaSettings::KeysVersion()) BindActionKeys();   // the player rebound a key
	BagSaveT -= Dt;
	if (BagSaveT > 0.f) return;
	BagSaveT = 2.f;
	UXeniaSave* S = UXeniaSave::Get();
	// a bag left out there last time: put it back once the world (and its base) is up
	if (!bBagRestoreSent && S->BagLeft > 5.f && S->BagOre.Num() == 4 && AXeniaBase::Get(GetWorld()))
	{
		bBagRestoreSent = true;
		if (S->bBagFromOldWorld)
		{
			// the bag was left in the world before the rebuild: its contents come back here, where you start
			S->BagLoc = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			S->bBagFromOldWorld = false;
			UXeniaSave::MarkDirty();
			UE_LOG(LogTemp, Log, TEXT("XeniaBag from the old world moved to the spawn at=%s"), *S->BagLoc.ToCompactString());
		}
		UE_LOG(LogTemp, Log, TEXT("XeniaBag restore request left=%.0f"), S->BagLeft);
		if (HasAuthority()) RestoreBag(S->BagOre.GetData(), S->BagGuns, S->BagLoc, S->BagLeft);
		else ServerRestoreBag(S->BagOre[0], S->BagOre[1], S->BagOre[2], S->BagOre[3], S->BagGuns, S->BagLoc, S->BagLeft);
		return;
	}
	if (S->BagLeft <= 0.f || BagUntil <= 0.f) return;
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const float Left = BagUntil - (GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds());
	if (Left <= 0.f) { S->BagOre.Reset(); S->BagGuns.Reset(); S->BagLeft = 0.f; UXeniaSave::Store(); return; }
	S->BagLeft = Left; UXeniaSave::MarkDirty();
}

void AXeniaCharacter::ServerSetTut_Implementation(uint8 N) { if (bTutSynced) return; bTutSynced = true; Tut = FMath::Min<uint8>(N, 5); }   // once: the host owns progress after that

void AXeniaCharacter::TutEvent(int32 Step)
{
	if (HasAuthority() && !bIsBot && Tut == Step) TutAdvance();
}

void AXeniaCharacter::TutAdvance()
{
	const int32 Done = Tut;
	Tut = FMath::Min(Tut + 1, 5);
	FString Msg = FString::Printf(TEXT("OBJECTIVE DONE: %s"), *Xenia::ObjectiveName(Done));
	if (Done == 1) { GrantOre(1, 12); Msg += TEXT("  +12 CO (enough for a turret)"); }
	if (Done == 2) { GrantOre(0, 30); Msg += TEXT("  +30 FE to build with"); }
	if (Done == 4) Msg = TEXT("ALL OBJECTIVES DONE - keep upgrading, the nights get harder");
	UE_LOG(LogTemp, Log, TEXT("XeniaTut %s step=%d -> %d"), *DisplayName(), Done, (int32)Tut);
	ClientTut(Tut, Msg);
}

void AXeniaCharacter::ClientTut_Implementation(uint8 N, const FString& Msg)
{
	UXeniaSave* S = UXeniaSave::Get();
	S->Tut = N; UXeniaSave::Store();
	BaseMsg = Msg; bBaseMsgOk = true; BaseMsgT = 6.f;
	if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this)) AXeniaAssetHub::Play(this, Hub->KillConfirm, GetActorLocation(), 0.9f, 0.f);
}

void AXeniaCharacter::TickTut(float Dt)
{
	TutT -= Dt;
	if (TutT > 0.f || bIsBot || !IsPlayerControlled() || Tut >= 5) return;
	TutT = 0.5f;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B) return;
	if (Tut == 0 && TutMined >= TutMineGoal) { TutAdvance(); return; }
	if (Tut == 2 && B->bClaimed) { TutAdvance(); return; }
	if (Tut == 3 && B->bClaimed)
	{
		int32 Walls = 0, Turrets = 0;
		for (const AXeniaPiece* X : B->Pieces) if (X) { Walls += (X->Type == XeniaBase::P_Wall || X->Type == XeniaBase::P_Door); Turrets += X->Type == XeniaBase::P_Turret; }
		if (Walls >= 4 && Turrets >= 1) { TutAdvance(); return; }
	}
	// the first Rattler night comes soon after the defenses are up (instead of the usual 7 minutes)
	if (Tut == 4 && B->bClaimed && B->bAutoRaids && B->RaidState == 0)
	{
		const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
		const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		if (B->NextRaidAt <= 0.f || B->NextRaidAt > Now + 120.f) B->NextRaidAt = Now + 120.f;
	}
}

// ================================================================== v0.8 real items: hotbar, backpack, Storage Crate, Gear Bench
// The server owns every item. Guns, heals and gadgets are things you carry (and lose in your loot capsule when you go
// down), never free spawns: the loadout screen only changes your look, and a saved loadout is a blueprint the Gear
// Bench restocks from your crate or by crafting.

bool AXeniaCharacter::RpcGate(const TCHAR* What)
{
	const UWorld* W = GetWorld();
	if (!W) return true;
	const float Now = W->GetRealTimeSeconds();
	RpcTokens = FMath::Min(20.f, RpcTokens + (Now - RpcLastT) * 8.f);
	RpcLastT = Now;
	if (RpcTokens < 1.f)
	{
		if (RpcDropped++ % 50 == 0) UE_LOG(LogTemp, Warning, TEXT("XeniaRpcLimit %s acct=%s call=%s dropped=%d"), *DisplayName(), *AccountId, What, RpcDropped);
		return false;
	}
	RpcTokens -= 1.f;
	return true;
}

void AXeniaCharacter::InitItems(const FXeniaLedger& E)
{
	bItems = true;
	PackSlots = FMath::Clamp(E.PackSlots, Xenia::BasePack, Xenia::MaxPack);
	if (E.bItemsInit)
	{
		Inv = E.Inv; Stash = E.Stash; Blueprint = E.Blueprint; InvBeforeDeath = E.InvBeforeDeath;
		PlaySeconds = E.PlaySeconds; bProtectOff = E.bProtectOff;
	}
	else
	{
		// first time on real items: a starter kit. Anything from the old Armory waits in the Storage Crate.
		Inv.Reset(); Stash.Reset(); Blueprint.Reset();
		Inv.SetNum(InvSize());
		if (!Xenia::BareHandsStart())   // Step 3: a new player has bare hands; only the older test scenes get the old kit
		{
		Inv[0] = Loadout.bLootGun ? Xenia::MakeGunItem(Loadout.Gun) : Xenia::MakeStockGun(Loadout.Weapon);
		Inv[0].Mag = -1;   // full
		Inv[1] = Xenia::MakeItem(Xenia::IT_MedKit, 2);
		Inv[2] = Xenia::MakeItem(Xenia::IT_Grenade, 1);
		}
		for (const FXeniaGun& G : KnownGuns) { if (Stash.Num() >= Xenia::MaxStash) break; if (Loadout.bLootGun && G == Loadout.Gun) continue; Stash.Add(Xenia::MakeGunItem(G)); }
		for (const FXeniaGun& G : CarryGuns) { if (Stash.Num() >= Xenia::MaxStash) break; Stash.Add(Xenia::MakeGunItem(G)); }
		CarryGuns.Reset();
		// players who were here before v0.8 aren't new: no protection for them
		PlaySeconds = E.LastSeenUnix > 0 ? Xenia::ProtectSeconds : 0.f;
		bProtectOff = false;
	}
	// Step 3 (one time): players from before had a built-in mining beam. It is a real Plasma Tool now, so theirs waits in
	// the Storage Crate (safe at base); carried, it drops on death like everything else.
	bToolsInit = E.bToolsInit;
	if (!bToolsInit && Xenia::BareHandsStart())
	{
		if (E.bItemsInit)
		{
			FXeniaItem Pl = Xenia::MakePlasma(Xenia::MaxPlasmaMk); Pl.Uid = XeniaItems::NewUid();
			if (Stash.Num() < Xenia::MaxStash) Stash.Add(Pl);
			else { Inv.SetNum(InvSize()); for (FXeniaItem& It : Inv) if (It.IsEmpty()) { It = Pl; break; } }
			XeniaItems::Log(this, TEXT("plasma_migrate"), Pl);
		}
		bToolsInit = true;
	}
	Inv.SetNum(InvSize());
	for (FXeniaItem& It : Inv) { if (It.IsEmpty()) It = FXeniaItem(); else if (!It.Uid) It.Uid = XeniaItems::NewUid(); }
	for (FXeniaItem& It : Stash) if (!It.Uid) It.Uid = XeniaItems::NewUid();
	if (!E.bItemsInit)
	{
		for (const FXeniaItem& It : Inv) if (!It.IsEmpty()) XeniaItems::Log(this, TEXT("starter"), It);
		for (const FXeniaItem& It : Stash) XeniaItems::Log(this, TEXT("migrate_armory"), It);
	}
	{ int32 Tot = 0; for (int32 v : Pouch) Tot += v; if (Tot == 0 && E.Pouch.Num() != Xenia::NumAmmo) SeedPouch(E.Pouch, E.Rounds); }
	InvAtLogin = Inv;
	ProtectLeft = (!bProtectOff && PlaySeconds < Xenia::ProtectSeconds) ? Xenia::ProtectSeconds - PlaySeconds : 0.f;
	EquippedUid = 0; HotSel = 0;
	EquipSlot(0);
	EnsureStarterAmmo(false);
	XeniaBedrollSync(this);
	UE_LOG(LogTemp, Log, TEXT("XeniaItems %s init inv=%d stash=%d pack=%d protect=%.0f"), *DisplayName(), Inv.FilterByPredicate([](const FXeniaItem& I) { return !I.IsEmpty(); }).Num(), Stash.Num(), PackSlots, ProtectLeft);
}

void AXeniaCharacter::StartTestItems()
{
	FXeniaLedger E;
	InitItems(E);
}

bool AXeniaCharacter::CanAdd(const FXeniaItem& It) const
{
	if (It.IsEmpty()) return false;
	if (Xenia::IsAmmoItem(It.Kind)) { const int32 A = Xenia::AmmoOfItem(It.Kind); return Pouch.IsValidIndex(A) && Pouch[A] < Xenia::PouchCap(A); }
	const int32 Stack = Xenia::ItemStack(It.Kind);
	int32 Room = 0;
	for (int32 i = 0; i < InvSize() && i < Inv.Num(); ++i)
	{
		if (Inv[i].IsEmpty()) Room += Stack;
		else if (Stack > 1 && Inv[i].Kind == It.Kind) Room += FMath::Max(0, Stack - Inv[i].Count);
		if (Room >= It.Count) return true;
	}
	return Room >= It.Count;
}

bool AXeniaCharacter::AddItem(FXeniaItem It, const TCHAR* Why)
{
	if (!HasAuthority() || !bItems || It.IsEmpty()) return false;
	if (Xenia::IsAmmoItem(It.Kind))
	{
		const int32 A = Xenia::AmmoOfItem(It.Kind);
		SyncPouch();
		const int32 Room = Xenia::PouchCap(A) - Pouch[A];
		AmmoLeftover = FMath::Max(0, It.Count - FMath::Max(0, Room));
		if (Room <= 0) return false;
		if (!It.Uid) It.Uid = XeniaItems::NewUid();
		XeniaItems::Log(this, Why, It, FString::Printf(TEXT("pouch %d+%d"), Pouch[A], FMath::Min(Room, It.Count)));
		AddPouch(A, FMath::Min(Room, It.Count));
		return true;
	}
	Inv.SetNum(InvSize());
	if (!CanAdd(It)) return false;
	if (!It.Uid) It.Uid = XeniaItems::NewUid();
	XeniaItems::Log(this, Why, It);
	const int32 Stack = Xenia::ItemStack(It.Kind);
	const bool bHeldWasEmpty = !Held();
	if (Stack > 1)
		for (int32 i = 0; i < Inv.Num() && It.Count > 0; ++i)
			if (!Inv[i].IsEmpty() && Inv[i].Kind == It.Kind && Inv[i].Count < Stack) { const int32 N = FMath::Min(Stack - Inv[i].Count, It.Count); Inv[i].Count += N; It.Count -= N; }
	for (int32 i = 0; i < Inv.Num() && It.Count > 0; ++i)
		if (Inv[i].IsEmpty())
		{
			FXeniaItem Put = It; Put.Count = FMath::Min(Stack, It.Count); It.Count -= Put.Count;
			if (It.Count > 0) Put.Uid = XeniaItems::NewUid();
			Inv[i] = Put;
		}
	if (bHeldWasEmpty && Held()) EquipSlot(HotSel);
	return true;
}

bool AXeniaCharacter::StashAdd(FXeniaItem It)
{
	if (It.IsEmpty()) return false;
	const int32 Stack = Xenia::ItemStack(It.Kind);
	if (Stack > 1)
		for (FXeniaItem& S : Stash)
			if (S.Kind == It.Kind && S.Count < Stack) { const int32 N = FMath::Min(Stack - S.Count, It.Count); S.Count += N; It.Count -= N; if (It.Count <= 0) return true; }
	if (Stash.Num() >= Xenia::MaxStash) return false;
	Stash.Add(It);
	return true;
}

void AXeniaCharacter::SyncHeldMag()
{
	if (!HasAuthority() || !bItems || !EquippedUid) return;
	for (FXeniaItem& It : Inv) if (It.Uid == EquippedUid && It.Kind == Xenia::IT_Gun) { if (Mag >= 0) It.Mag = Mag; return; }
}

void AXeniaCharacter::EquipSlot(int32 Slot)
{
	if (!HasAuthority() || !bItems) return;
	Inv.SetNum(InvSize());
	SyncHeldMag();
	HotSel = (uint8)FMath::Clamp(Slot, 0, Xenia::HotSlots - 1);
	ItemUseT = ItemUseDur = 0.f;
	const FXeniaItem* H = Held();
	if (H && H->Kind == Xenia::IT_Gun)
	{
		const bool bSame = H->Uid == EquippedUid;
		if (Xenia::IsStockGun(H->Gun)) { Loadout.bLootGun = false; Loadout.Weapon = H->Gun.Type; }
		else { Loadout.bLootGun = true; Loadout.Gun = H->Gun; }
		CurAttach = H->Attach;
		CurParts = H->Parts;
		RefreshWeapon();
		ApplyStats();
		SyncPouch();   // v0.10: the reserve follows the new gun's ammo type
		if (!bSame)
		{
			bReloading = false; ReloadLeft = 0.f;
			Mag = H->Mag < 0 || InfiniteRounds() ? MagSize() : FMath::Min(H->Mag, MagSize());
			SeatedGun = GunIdentity(Loadout);
			EquippedUid = H->Uid;
			// switching never refills the magazine for free: a part-empty gun needs a normal timed reload
			if (!InfiniteRounds() && Mag < MagSize() && Rounds > 0 && !bDead) StartReloadServer();
		}
		else if (Mag > MagSize()) { Rounds = FMath::Min(Xenia::MaxRounds, Rounds + Mag - MagSize()); Mag = MagSize(); }
	}
	else
	{
		EquippedUid = 0; CurAttach = 0; CurParts = 0; bReloading = false; ReloadLeft = 0.f;
	}
	bHoldingGun = HoldingGun();
}

void AXeniaCharacter::SelectSlot(int32 Slot)
{
	if (!bItems || bDead || Slot < 0 || Slot >= Xenia::HotSlots) return;
	if (Slot == HotSel && HasAuthority()) return;
	HotSel = (uint8)Slot;   // shows at once; the server confirms
	bFiring = false;
	if (HasAuthority()) EquipSlot(Slot); else ServerSelectSlot((uint8)Slot);
}

void AXeniaCharacter::NextSlot(int32 Dir)
{
	if (!bItems) return;
	SelectSlot((HotSel + Xenia::HotSlots + (Dir >= 0 ? 1 : -1)) % Xenia::HotSlots);
}

void AXeniaCharacter::UseHeld()
{
	if (!bItems || bDead) return;
	const float Now = GetWorld()->GetRealTimeSeconds();
	if (Now < ItemLocalNext) return;
	ItemLocalNext = Now + 0.25f;
	if (HasAuthority()) UseItemServer(); else ServerUseItem();
}

void AXeniaCharacter::ServerSelectSlot_Implementation(uint8 Slot) { if (RpcGate(TEXT("ServerSelectSlot")) && Slot < Xenia::HotSlots) EquipSlot(Slot); }
void AXeniaCharacter::ServerUseItem_Implementation() { if (RpcGate(TEXT("ServerUseItem"))) UseItemServer(); }

static void ConsumeOne(AXeniaCharacter* C, int32 Slot, const TCHAR* Why)
{
	FXeniaItem& It = C->Inv[Slot];
	FXeniaItem One = It; One.Count = 1;
	XeniaItems::Log(C, Why, One);
	if (--It.Count <= 0) It = FXeniaItem();
	C->bHoldingGun = C->HoldingGun();
}

void AXeniaCharacter::UseItemServer()
{
	if (!HasAuthority() || !bItems || bDead) return;
	const FXeniaItem* H = Held();
	if (!H || H->Kind == Xenia::IT_Gun) return;
	const UWorld* W = GetWorld();
	const float Now = W->GetTimeSeconds();
	if (Now < ItemCd) return;
	ItemCd = Now + 0.5f;
	switch (H->Kind)
	{
	case Xenia::IT_MedKit:
		if (Health >= MaxHealth) { ClientBaseMsg(TEXT("Already at full health"), false); return; }
		if (ItemUseT > 0.f) return;
		UseKind = Xenia::IT_MedKit; ItemUseT = ItemUseDur = 3.f; return;
	case Xenia::IT_Shield:
		if (Shield >= Xenia::MaxShield) { ClientBaseMsg(TEXT("Shield is full"), false); return; }
		if (ItemUseT > 0.f) return;
		UseKind = Xenia::IT_Shield; ItemUseT = ItemUseDur = 1.5f; return;
	case Xenia::IT_Meat:
		if (Health >= MaxHealth) { ClientBaseMsg(TEXT("Not hungry: already at full health"), false); return; }
		ConsumeOne(this, HotSel, TEXT("use"));
		Health = FMath::Min(MaxHealth, Health + 20.f);
		ClientBaseMsg(TEXT("Ate raw meat: +20 health"), true);
		return;
	case Xenia::IT_Hide: case Xenia::IT_Shard: case Xenia::IT_Horn:
		ClientBaseMsg(TEXT("Trade goods: they bank at your plot as ore, or load them on a rocket"), false);
		return;
	case Xenia::IT_Stim:
		ConsumeOne(this, HotSel, TEXT("use"));
		Health = FMath::Min(MaxHealth, Health + 25.f); StimT = 6.f;
		return;
	case Xenia::IT_Grenade:
	case Xenia::IT_Smoke:
	case Xenia::IT_Water:
	{
		const FRotator Aim = GetBaseAimRotation();
		const FVector From = Muzzle() + Aim.Vector() * 40.f;
		FActorSpawnParameters SP; SP.Owner = this; SP.Instigator = this; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AXeniaGrenade* G = GetWorld()->SpawnActor<AXeniaGrenade>(AXeniaGrenade::StaticClass(), From, FRotator::ZeroRotator, SP))
		{
			G->Vel = Aim.Vector() * 1500.f + FVector(0, 0, 350.f) + GetVelocity() * 0.5f;
			G->Thrower = this;
			G->bSmoke = H->Kind == Xenia::IT_Smoke;
			G->bWater = H->Kind == Xenia::IT_Water;
			UE_LOG(LogTemp, Log, TEXT("XeniaItems %s threw a %s"), *DisplayName(), G->bWater ? TEXT("water flask") : (G->bSmoke ? TEXT("smoke grenade") : TEXT("grenade")));
			ConsumeOne(this, HotSel, TEXT("use"));
		}
		return;
	}
	case Xenia::IT_Cover:
	{
		const float Yaw = GetControlRotation().Yaw;
		FVector At = GetActorLocation() + FRotator(0, Yaw, 0).Vector() * 220.f;
		FHitResult GH; FCollisionQueryParams Q(TEXT("CoverGround"), false, this);
		if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 150), At - FVector(0, 0, 600), ECC_WorldStatic, Q)) At = GH.ImpactPoint;
		else { ClientBaseMsg(TEXT("No ground there for cover"), false); return; }
		FActorSpawnParameters SP; SP.Owner = this; SP.Instigator = this; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		if (GetWorld()->SpawnActor<AXeniaCover>(AXeniaCover::StaticClass(), At + FVector(0, 0, 92.f), FRotator(0, Yaw + 90.f, 0), SP))
		{
			ConsumeOne(this, HotSel, TEXT("use"));
			UE_LOG(LogTemp, Log, TEXT("XeniaItems %s placed cover"), *DisplayName());
		}
		else ClientBaseMsg(TEXT("No room for cover there"), false);
		return;
	}
	case Xenia::IT_Mine:
	case Xenia::IT_Turret:
	{
		// v0.11 traps: set them at a pad you are leaving (a fake launch makes great bait)
		const bool bMine = H->Kind == Xenia::IT_Mine;
		const float Yaw = GetControlRotation().Yaw;
		FVector At = GetActorLocation() + FRotator(0, Yaw, 0).Vector() * (bMine ? 140.f : 180.f);
		FHitResult GH; FCollisionQueryParams Q(TEXT("TrapGround"), false, this);
		if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 150), At - FVector(0, 0, 600), ECC_WorldStatic, Q)) At = GH.ImpactPoint;
		else { ClientBaseMsg(TEXT("No ground there"), false); return; }
		if (Xenia::InSafeZone(At)) { ClientBaseMsg(TEXT("No traps inside the safe zone"), false); return; }
		FActorSpawnParameters SP; SP.Owner = this; SP.Instigator = this; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* A = nullptr;
		if (bMine) { if (AXeniaMine* M = GetWorld()->SpawnActor<AXeniaMine>(AXeniaMine::StaticClass(), At, FRotator(0, Yaw, 0), SP)) { M->SetPlacer(this); A = M; } }
		else if (AXeniaTurret* T = GetWorld()->SpawnActor<AXeniaTurret>(AXeniaTurret::StaticClass(), At, FRotator(0, Yaw, 0), SP)) { T->SetPlacer(this); A = T; }
		if (!A) { ClientBaseMsg(TEXT("No room there"), false); return; }
		UE_LOG(LogTemp, Log, TEXT("XeniaTrap %s placed a %s at %s"), *DisplayName(), bMine ? TEXT("mine") : TEXT("turret"), *At.ToCompactString());
		ConsumeOne(this, HotSel, TEXT("use"));
		ClientBaseMsg(bMine ? TEXT("Tripwire Mine set: it arms in 3 s") : TEXT("Sentry Turret up: it guards this spot for 75 s"), false);
		return;
	}
	case Xenia::IT_Part:
		ClientBaseMsg(TEXT("Fit weapon parts at the Weapon Bench"), false);
		return;
	case Xenia::IT_Bedroll:
	{
		// v0.12: your own respawn point
		const float Yaw = GetControlRotation().Yaw;
		FVector At = GetActorLocation() + FRotator(0, Yaw, 0).Vector() * 160.f;
		FHitResult GH; FCollisionQueryParams Q(TEXT("BedGround"), false, this);
		if (W->LineTraceSingleByChannel(GH, At + FVector(0, 0, 150), At - FVector(0, 0, 600), ECC_WorldStatic, Q)) At = GH.ImpactPoint;
		else { ClientBaseMsg(TEXT("No ground there"), false); return; }
		FString Why;
		if (!AXeniaBedroll::Place(this, At, Yaw, Why)) { ClientBaseMsg(Why, false); return; }
		ConsumeOne(this, HotSel, TEXT("use"));
		ClientBaseMsg(TEXT("Sleeping Bag down: when you go down, you can come back here (pick it on the death screen)"), true);
		return;
	}
	default:
		if (Xenia::IsOreItem(H->Kind)) ClientBaseMsg(TEXT("Ore banks automatically when you walk onto your plot. You can also store it in a crate."), false);
		return;
	}
}

void AXeniaCharacter::FinishUse()
{
	const FXeniaItem* H = Held();
	if (!H || H->Kind != UseKind) return;
	ConsumeOne(this, HotSel, TEXT("use"));
	if (UseKind == Xenia::IT_MedKit) Health = FMath::Min(MaxHealth, Health + 60.f);
	else if (UseKind == Xenia::IT_Shield) Shield = FMath::Min(Xenia::MaxShield, Shield + 25.f);
	UE_LOG(LogTemp, Log, TEXT("XeniaItems %s used %s hp=%.0f shield=%.0f"), *DisplayName(), Xenia::ItemName(UseKind), Health, Shield);
	UseKind = 0;
}

void AXeniaCharacter::TickItemsServer(float Dt)
{
	if (Inv.Num() != InvSize()) Inv.SetNum(InvSize());
	{ const uint8 Mk = (uint8)Tool().Mk; if (HeldTool != Mk) HeldTool = Mk; }   // Step 3: everyone sees which plasma level (or bare hands) you hold
	// v0.23: walk over loot and you get it, even when the drop is asleep on a floor and no overlap event fires
	// (Places loot sat at your feet: the drop's body blocks the capsule instead of overlapping it)
	LootScanT -= Dt;
	if (LootScanT <= 0.f && !bDead && !bIsBot && IsPlayerControlled())
	{
		LootScanT = 0.2f;
		const FVector Me = GetActorLocation();
		for (TActorIterator<AXeniaLootDrop> It(GetWorld()); It; ++It)
			if (FVector::DistSquared2D(It->GetActorLocation(), Me) < 210.f * 210.f) { It->TryPickup(this); }   // a short reach: stand by it and it's yours
	}
	if (FullMsgT > 0.f) FullMsgT -= Dt;
	if (StimT > 0.f) StimT = FMath::Max(0.f, StimT - Dt);
	if (!bDead && IsPlayerControlled()) PlaySeconds += Dt;
	const float P = (!bProtectOff && PlaySeconds < Xenia::ProtectSeconds) ? Xenia::ProtectSeconds - PlaySeconds : 0.f;
	if (ProtectLeft > 0.f && P <= 0.f && !bProtectOff) ClientBaseMsg(TEXT("Your new-player protection has ended. Players can hurt you now."), false);
	if (FMath::Abs(P - ProtectLeft) > 1.f || P == 0.f) ProtectLeft = P;
	if (ItemUseT > 0.f)
	{
		const FXeniaItem* H = Held();
		if (bDead || !H || H->Kind != UseKind) { ItemUseT = ItemUseDur = 0.f; }
		else if ((ItemUseT -= Dt) <= 0.f) { ItemUseT = ItemUseDur = 0.f; FinishUse(); }
	}
	const bool bG = HoldingGun();
	if (bHoldingGun != bG) bHoldingGun = bG;
}

void AXeniaCharacter::EndProtection(const TCHAR* Why)
{
	if (!IsProtected()) return;
	bProtectOff = true; ProtectLeft = 0.f;
	ClientBaseMsg(FString::Printf(TEXT("New-player protection ended: %s"), Why), false);
	UE_LOG(LogTemp, Log, TEXT("XeniaProtect %s ended (%s)"), *DisplayName(), Why);
}

void AXeniaCharacter::ServerMoveItem_Implementation(uint8 From, uint8 To)
{
	if (!RpcGate(TEXT("ServerMoveItem")) || !bItems || bDead) return;
	Inv.SetNum(InvSize());
	if (From >= Inv.Num() || To >= Inv.Num() || From == To) return;
	SyncHeldMag();
	FXeniaItem& A = Inv[From]; FXeniaItem& B = Inv[To];
	const int32 Stack = Xenia::ItemStack(A.Kind);
	if (!A.IsEmpty() && !B.IsEmpty() && A.Kind == B.Kind && Stack > 1 && B.Count < Stack)
	{
		const int32 N = FMath::Min(Stack - B.Count, A.Count); B.Count += N; A.Count -= N;
		if (A.Count <= 0) A = FXeniaItem();
	}
	else Swap(A, B);
	XeniaItems::LogText(FString::Printf(TEXT("move acct=%s name=%s from=%d to=%d"), *AccountId, *DisplayName(), From, To));
	EquipSlot(HotSel);
}

void AXeniaCharacter::ServerDropItem_Implementation(uint8 Slot)
{
	if (!RpcGate(TEXT("ServerDropItem")) || !bItems || bDead || Slot >= Inv.Num() || Inv[Slot].IsEmpty()) return;
	SyncHeldMag();
	FXeniaItem It = Inv[Slot];
	Inv[Slot] = FXeniaItem();
	const FVector At = GetActorLocation() + GetActorForwardVector() * 120.f - FVector(0, 0, 60.f);
	AXeniaLootDrop* D = GetWorld()->SpawnActorDeferred<AXeniaLootDrop>(AXeniaLootDrop::StaticClass(), FTransform(At));
	if (D)
	{
		D->Full = It;
		if (It.Kind == Xenia::IT_Gun) D->Gun = It.Gun; else { D->ItemKind = It.Kind; D->ItemCount = It.Count; }
		D->FinishSpawning(FTransform(At));
	}
	XeniaItems::Log(this, TEXT("drop"), It);
	EquipSlot(HotSel);
}

bool AXeniaCharacter::NearPiece(uint8 Type, float Range) const
{
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
		if (It->Type == Type && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < Range) return true;
	return false;
}

void AXeniaCharacter::ServerStoreItem_Implementation(uint8 Slot)
{
	if (!RpcGate(TEXT("ServerStoreItem")) || !bItems || bDead || Slot >= Inv.Num() || Inv[Slot].IsEmpty()) return;
	if (!NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange)) { ClientBaseMsg(TEXT("Stand at a Storage Crate to store items"), false); return; }
	SyncHeldMag();
	if (!StashAdd(Inv[Slot])) { ClientBaseMsg(TEXT("Storage Crate is full"), false); return; }
	XeniaItems::Log(this, TEXT("store"), Inv[Slot]);
	Inv[Slot] = FXeniaItem();
	EquipSlot(HotSel);
}

void AXeniaCharacter::ServerTakeStash_Implementation(uint8 Index)
{
	if (!RpcGate(TEXT("ServerTakeStash")) || !bItems || bDead || !Stash.IsValidIndex(Index)) return;
	if (!NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange)) { ClientBaseMsg(TEXT("Stand at a Storage Crate to take items"), false); return; }
	const FXeniaItem It = Stash[Index];
	if (!CanAdd(It)) { ClientBaseMsg(TEXT("No room: free a hotbar or backpack slot"), false); return; }
	Stash.RemoveAt(Index);
	AddItem(It, TEXT("take"));
	if (Xenia::IsAmmoItem(It.Kind) && AmmoLeftover > 0) { FXeniaItem Rest = It; Rest.Count = AmmoLeftover; Stash.Insert(Rest, FMath::Min((int32)Index, Stash.Num())); }
}

void AXeniaCharacter::ServerBench_Implementation(uint8 Op, uint8 A, uint8 B)
{
	if (!RpcGate(TEXT("ServerBench")) || !bItems || bDead) return;
	bool bOk = false;
	const FString Msg = BenchOp(Op, A, B, bOk);
	if (!Msg.IsEmpty()) ClientBaseMsg(Msg, bOk);
}

// Step 3: a tool is paid from what you carry (wood, stone and ore in the bag) first, then from ore banked at your plot,
// so a player with no plot yet can still forge their way up
bool AXeniaCharacter::CanPayTool(int32 Kind) const
{
	int32 Wd, Sn, C[4]; Xenia::ToolCost(Kind, Wd, Sn, C);
	if (HasMaterial(Xenia::IT_Wood) < Wd || HasMaterial(Xenia::IT_Stone) < Sn) return false;
	for (int32 t = 0; t < 4; ++t) if ((bItems ? HasMaterial(Xenia::ItemOfOreTier(t)) : 0) + Bank[t] + Carry[t] < C[t]) return false;
	return true;
}

void AXeniaCharacter::PayTool(int32 Kind)
{
	int32 Wd, Sn, C[4]; Xenia::ToolCost(Kind, Wd, Sn, C);
	TakeMaterial(Xenia::IT_Wood, Wd); TakeMaterial(Xenia::IT_Stone, Sn);
	for (int32 t = 0; t < 4; ++t)
	{
		const int32 FromBag = bItems ? FMath::Min(C[t], HasMaterial(Xenia::ItemOfOreTier(t))) : 0;
		TakeMaterial(Xenia::ItemOfOreTier(t), FromBag);
		C[t] -= FromBag;
	}
	Spend(C);
}

FString AXeniaCharacter::BenchOp(uint8 Op, uint8 A, uint8 B, bool& bOk)
{
	bOk = false;
	// v0.10 stations: each op needs the right station in reach (the old Gear Bench still does everything a Weapon bench does)
	auto Near = [this](uint8 T) { return NearPiece(T, XeniaBase::CraftRange); };
	const bool bMedItem = Op == 0 && (A == Xenia::IT_MedKit || A == Xenia::IT_Stim || A == Xenia::IT_Shield);
	bool bAt = false;
	switch (Op)
	{
	case 0: bAt = Near(XeniaBase::P_Workbench) || (bMedItem && Near(XeniaBase::P_MedStation)); break;
	case 1: case 2: case 3: case 4: case 20: case 21: case 22: bAt = Near(XeniaBase::P_WeaponBench) || Near(XeniaBase::P_Workbench); break;
	case 10: bAt = Near(XeniaBase::P_Refinery); break;
	case 11: bAt = Near(XeniaBase::P_MedStation); break;
	case 30: bAt = !Xenia::ToolNeedsBench(A) || Near(XeniaBase::P_Workbench) || Near(XeniaBase::P_WeaponBench); break;   // Mk I and II: by hand, anywhere
	default: bAt = Near(XeniaBase::P_Workbench); break;
	}
	if (!bAt && Op == 30) return FString::Printf(TEXT("%s is fitted at a Workbench (town and outpost workshops have one)"), *Xenia::PlasmaName(A));
	if (!bAt) return TEXT("Walk up to the right station and press E");
	Inv.SetNum(InvSize());
	int32 C[4] = { 0, 0, 0, 0 };
	switch (Op)
	{
	case 30:   // Step 3: make a Plasma Tool Mk I (A = 1), or upgrade one a level (A = the new Mk)
	{
		if (A < 1 || A > Xenia::MaxPlasmaMk) return FString();
		auto MkOf = [](const FXeniaItem& It) { return FMath::Max<int32>(1, It.Mk); };
		int32 Slot = INDEX_NONE;
		if (A > 1)
		{
			// the one in your hand first, else the first one of the level below in the hotbar or backpack
			if (Inv.IsValidIndex(HotSel) && Inv[HotSel].Kind == Xenia::IT_Plasma && MkOf(Inv[HotSel]) == A - 1) Slot = HotSel;
			for (int32 i = 0; Slot == INDEX_NONE && i < Inv.Num(); ++i) if (Inv[i].Kind == Xenia::IT_Plasma && !Inv[i].IsEmpty() && MkOf(Inv[i]) == A - 1) Slot = i;
			if (Slot == INDEX_NONE) return FString::Printf(TEXT("Upgrading to %s starts from a %s: carry one"), *Xenia::PlasmaName(A), *Xenia::PlasmaName(A - 1));
		}
		if (!CanPayTool(A)) return FString::Printf(TEXT("%s %s needs %s"), A == 1 ? TEXT("A") : TEXT("Upgrading to"), *Xenia::PlasmaName(A), *Xenia::ToolCostText(A));
		if (A > 1)
		{
			PayTool(A);
			Inv[Slot].Mk = (uint8)A;
			XeniaItems::Log(this, TEXT("upgrade_tool"), Inv[Slot]);
			const Xenia::FTool& T = Xenia::PlasmaMk(A);
			UE_LOG(LogTemp, Log, TEXT("XeniaTools %s upgraded to Mk %d"), *DisplayName(), A);
			bOk = true; return FString::Printf(TEXT("%s: cuts %s now, %.0f m cutting reach, faster arcs"), *Xenia::PlasmaName(A), T.Tier >= 3 ? TEXT("the deep Emberite, Voidstone and crystal") : TEXT("Cobaltine and metal"), T.Reach / 100.f);
		}
		FXeniaItem It = Xenia::MakePlasma(1); It.Uid = XeniaItems::NewUid();
		if (!CanAdd(It)) return TEXT("No room: free a hotbar or backpack slot");
		PayTool(1);
		AddItem(It, TEXT("craft_tool"));
		// straight into your hand unless a gun is there (from the backpack it trades places with what the hand held)
		const bool bTake = !HoldingGun();
		for (int32 i = 0; bTake && i < Inv.Num(); ++i)
			if (Inv[i].Uid == It.Uid)
			{
				if (i >= Xenia::HotSlots && Inv.IsValidIndex(HotSel)) { Inv.Swap(i, HotSel); i = HotSel; }
				if (i < Xenia::HotSlots) { EquippedUid = 0; EquipSlot(i); }
				break;
			}
		UE_LOG(LogTemp, Log, TEXT("XeniaTools %s crafted Mk 1"), *DisplayName());
		bOk = true; return FString::Printf(TEXT("Made a %s: hold E to cut stone and Ferrite, G for the fusing arc"), *Xenia::PlasmaName(1));
	}
	case 0:   // craft a heal or gadget
	{
		if (!Xenia::IsCraftableItem(A)) return FString();
		Xenia::ItemCost(A, C);
		if (!CanAfford(C)) return FString::Printf(TEXT("%s needs %s"), Xenia::ItemName(A), *XeniaBase::CostText(C));
		const FXeniaItem It = Xenia::MakeItem(A, Xenia::IsAmmoItem(A) ? Xenia::AmmoCraftCount(Xenia::AmmoOfItem(A)) : 1);
		if (!CanAdd(It)) return TEXT("No room: free a hotbar or backpack slot");
		Spend(C); AddItem(It, TEXT("craft"));
		bOk = true; return FString::Printf(TEXT("Crafted a %s"), Xenia::ItemName(A));
	}
	case 1:   // rarity up the gun in slot A
	{
		if (!Inv.IsValidIndex(A) || Inv[A].Kind != Xenia::IT_Gun) return TEXT("Pick a gun to upgrade");
		FXeniaItem& It = Inv[A];
		const int32 To = It.Gun.Rarity + 1;
		if (To >= Xenia::NumRarities) return TEXT("Already the best rarity");
		const AXeniaBase* Bs = AXeniaBase::Get(GetWorld());
		const int32 Need = FMath::Max(1, To);
		if (!Bs || Bs->CoreTier < Need) return FString::Printf(TEXT("%s guns need a tier %d core"), Xenia::RarityName(To), Need);
		Xenia::RarityUpCost(To, C);
		if (!CanAfford(C)) return FString::Printf(TEXT("Upgrade to %s needs %s"), Xenia::RarityName(To), *XeniaBase::CostText(C));
		Spend(C);
		SyncHeldMag();
		FXeniaGun G = It.Gun;
		if (Xenia::IsStockGun(G)) { FRandomStream R(FMath::Rand()); const uint8 Ty = G.Type; G = Xenia::RollGun(R, To, 0); G.Type = Ty; }
		G.Rarity = (uint8)To;
		It.Gun = G;
		XeniaItems::Log(this, TEXT("rarity_up"), It);
		NoteKnownGun(G);
		EquippedUid = (A == HotSel) ? 0 : EquippedUid;   // re-seat with the new stats (keeps its magazine)
		EquipSlot(HotSel);
		bOk = true; return FString::Printf(TEXT("Upgraded to %s"), Xenia::RarityName(To));
	}
	case 2:   // fit attachment B to the gun in slot A
	{
		if (!Inv.IsValidIndex(A) || Inv[A].Kind != Xenia::IT_Gun) return TEXT("Pick a gun for the attachment");
		if (B == 0 || B >= Xenia::NumAttach) return FString();
		if (Inv[A].Attach == B) return TEXT("Already fitted");
		Xenia::AttachCost(B, C);
		if (!CanAfford(C)) return FString::Printf(TEXT("%s needs %s"), Xenia::AttachName(B), *XeniaBase::CostText(C));
		Spend(C);
		SyncHeldMag();
		Inv[A].Attach = B;
		XeniaItems::Log(this, TEXT("attach"), Inv[A]);
		if (A == HotSel) EquippedUid = 0;
		EquipSlot(HotSel);
		bOk = true; return FString::Printf(TEXT("Fitted %s"), Xenia::AttachName(B));
	}
	case 3:   // save the hotbar as the loadout blueprint
	{
		Blueprint.Reset();
		for (int32 i = 0; i < Xenia::HotSlots; ++i) { FXeniaItem T = Inv[i]; T.Mag = 0; T.Uid = 0; Blueprint.Add(T); }
		bOk = true; return TEXT("Loadout blueprint saved: Restock refills your hotbar from the crate, or crafts what's missing");
	}
	case 4: return Restock(bOk);
	case 20:   // v0.11 fit the weapon part in slot B onto the gun in slot A (swaps out whatever was there)
	case 21:   // take the part off slot B of the gun in slot A
	{
		if (!Inv.IsValidIndex(A) || Inv[A].Kind != Xenia::IT_Gun) return TEXT("Pick a gun first");
		FXeniaItem& GunIt = Inv[A];
		int32 Slot, Variant;
		if (Op == 20)
		{
			if (!Inv.IsValidIndex(B) || Inv[B].Kind != Xenia::IT_Part) return TEXT("Pick a weapon part");
			const int32 Code = Xenia::PartCodeOf(Inv[B]);
			Slot = Code / 2; Variant = Code % 2 + 1;
			if (Xenia::PartOf(GunIt.Parts, Slot) == Variant) return TEXT("That part is already fitted");
		}
		else
		{
			Slot = B; Variant = 0;
			if (Slot >= Xenia::NumPartSlots || Xenia::PartOf(GunIt.Parts, Slot) == 0) return TEXT("Nothing fitted there");
		}
		const int32 Old = Xenia::PartOf(GunIt.Parts, Slot);
		SyncHeldMag();
		if (Op == 20) { FXeniaItem& P = Inv[B]; if (--P.Count <= 0) P = FXeniaItem(); }
		GunIt.Parts = Xenia::WithPart(GunIt.Parts, Slot, Variant);
		if (Old) { const FXeniaItem Back = Xenia::MakePart(Slot * 2 + Old - 1); if (!AddItem(Back, TEXT("part_off"))) ClientBaseMsg(FString::Printf(TEXT("No room: the %s was scrapped"), Xenia::PartName(Slot * 2 + Old - 1)), false); }
		XeniaItems::Log(this, Op == 20 ? TEXT("part_fit") : TEXT("part_off"), GunIt);
		UE_LOG(LogTemp, Log, TEXT("XeniaParts %s gun=%d parts=%d"), Op == 20 ? TEXT("fit") : TEXT("off"), (int32)A, (int32)GunIt.Parts);
		if (A == HotSel) EquippedUid = 0;
		EquipSlot(HotSel);
		bOk = true;
		return Op == 20 ? FString::Printf(TEXT("Fitted %s"), Xenia::PartName(Slot * 2 + Variant - 1)) : FString::Printf(TEXT("Took off the %s"), Xenia::PartName(Slot * 2 + Old - 1));
	}
	case 22:   // make weapon part A
	{
		if (A >= Xenia::NumPartCodes) return FString();
		Xenia::PartCost(A, C);
		if (!CanAfford(C)) return FString::Printf(TEXT("%s needs %s"), Xenia::PartName(A), *XeniaBase::CostText(C));
		const FXeniaItem It = Xenia::MakePart(A);
		if (!CanAdd(It)) return TEXT("No room: free a hotbar or backpack slot");
		Spend(C); AddItem(It, TEXT("craft"));
		bOk = true; return FString::Printf(TEXT("Made a %s"), Xenia::PartName(A));
	}
	case 5:   // backpack +2
	{
		if (PackSlots >= Xenia::MaxPack) return TEXT("Backpack is as big as it gets");
		Xenia::PackCost(PackSlots, C);
		if (!CanAfford(C)) return FString::Printf(TEXT("Bigger backpack needs %s"), *XeniaBase::CostText(C));
		Spend(C); PackSlots += 2; Inv.SetNum(InvSize());
		bOk = true; return FString::Printf(TEXT("Backpack now holds %d"), PackSlots);
	}
	case 10:   // Refinery: refine banked ore one tier up (A = from tier 0..2, B = batches 1..10)
	{
		if (A > 2) return FString();
		const int32 Per = Xenia::RefineIn(A), N = FMath::Clamp((int32)B, 1, 10);
		C[A] = Per * N;
		if (!CanAfford(C)) return FString::Printf(TEXT("Refining needs %d %s"), Per * N, Xenia::OreName(A));
		Spend(C); GrantOre(A + 1, N);
		XeniaItems::LogText(FString::Printf(TEXT("refine acct=%s name=%s from=%d n=%d"), *AccountId, *DisplayName(), A, N));
		bOk = true; return FString::Printf(TEXT("Refined %d %s into %d %s"), Per * N, Xenia::OreName(A), N, Xenia::OreName(A + 1));
	}
	case 11:   // Med station: patch up to full (free, once every 45 s)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		if (Now < MedCd) return FString::Printf(TEXT("Med station recharging: %d s"), FMath::CeilToInt(MedCd - Now));
		if (Health >= MaxHealth) return TEXT("You're already at full health");
		Health = MaxHealth; MedCd = Now + 45.f;
		XeniaItems::LogText(FString::Printf(TEXT("med_station acct=%s name=%s"), *AccountId, *DisplayName()));
		bOk = true; return TEXT("Patched up to full health");
	}
	default: return FString();
	}
}

FString AXeniaCharacter::Restock(bool& bOk)
{
	bOk = false;
	if (Blueprint.Num() == 0) return TEXT("No blueprint yet: set up your hotbar and press Save blueprint");
	const bool bCrate = NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange * 3.f);
	int32 FromCrate = 0, Crafted = 0, Missing = 0;
	for (int32 i = 0; i < Xenia::HotSlots && i < Blueprint.Num(); ++i)
	{
		const FXeniaItem& Want = Blueprint[i];
		if (Want.IsEmpty()) continue;
		FXeniaItem& Have = Inv[i];
		if (!Have.IsEmpty() && Have.Kind != Want.Kind) { ++Missing; continue; }   // the slot holds something else; leave it
		if (Want.Kind == Xenia::IT_Gun)
		{
			if (!Have.IsEmpty()) continue;
			int32 Pick = INDEX_NONE;
			if (bCrate) for (int32 s = 0; s < Stash.Num(); ++s) if (Stash[s].Kind == Xenia::IT_Gun && Stash[s].Gun == Want.Gun) { Pick = s; break; }
			if (bCrate && Pick == INDEX_NONE) for (int32 s = 0; s < Stash.Num(); ++s) if (Stash[s].Kind == Xenia::IT_Gun && Stash[s].Gun.Type == Want.Gun.Type) { Pick = s; break; }
			if (Pick != INDEX_NONE) { Have = Stash[Pick]; Stash.RemoveAt(Pick); XeniaItems::Log(this, TEXT("restock_crate"), Have); ++FromCrate; continue; }
			int32 C[4]; Xenia::ItemCost(Xenia::IT_Gun, C);
			if (CanAfford(C)) { Spend(C); Have = Xenia::MakeStockGun(Want.Gun.Type); Have.Uid = XeniaItems::NewUid(); Have.Mag = 0; XeniaItems::Log(this, TEXT("restock_craft"), Have); ++Crafted; }
			else ++Missing;
			continue;
		}
		const int32 Target = FMath::Min(Want.Count, Xenia::ItemStack(Want.Kind));
		int32 Need = Target - (Have.IsEmpty() ? 0 : Have.Count);
		if (Need <= 0) continue;
		if (Have.IsEmpty()) { Have = Xenia::MakeItem(Want.Kind, 0); Have.Uid = XeniaItems::NewUid(); }
		if (bCrate)
			for (int32 s = Stash.Num() - 1; s >= 0 && Need > 0; --s)
				if (Stash[s].Kind == Want.Kind)
				{
					const int32 N = FMath::Min(Need, Stash[s].Count);
					Have.Count += N; Stash[s].Count -= N; Need -= N; FromCrate += N;
					if (Stash[s].Count <= 0) Stash.RemoveAt(s);
				}
		int32 C[4]; Xenia::ItemCost(Want.Kind, C);
		while (Need > 0 && CanAfford(C)) { Spend(C); ++Have.Count; --Need; ++Crafted; }
		if (Need > 0) Missing += Need;
		if (Have.Count <= 0) Have = FXeniaItem(); else XeniaItems::Log(this, TEXT("restock"), Have);
	}
	EquipSlot(HotSel);
	bOk = Missing == 0;
	return FString::Printf(TEXT("Restocked: %d from the crate, %d crafted%s"), FromCrate, Crafted, Missing ? *FString::Printf(TEXT(", %d missing (not enough ore)"), Missing) : TEXT(""));
}

int32 AXeniaCharacter::RestoreInv(bool bDeath)
{
	if (!HasAuthority() || !bItems) return -1;
	const TArray<FXeniaItem>& Src = bDeath ? InvBeforeDeath : InvAtLogin;
	if (Src.Num() == 0) return 0;
	Inv = Src; Inv.SetNum(InvSize());
	int32 N = 0;
	for (const FXeniaItem& It : Inv) if (!It.IsEmpty()) { ++N; XeniaItems::Log(this, bDeath ? TEXT("admin_restore_death") : TEXT("admin_restore_login"), It); }
	EquippedUid = 0;
	EquipSlot(0);
	return N;
}

void AXeniaCharacter::MoveItemsToCapsule(AXeniaBag* Bag)
{
	// v0.22: everything you carry goes in the loot capsule. Nothing is insured.
	if (!Bag) return;
	SyncHeldMag();
	for (int32 i = 0; i < Inv.Num(); ++i)
	{
		if (Inv[i].IsEmpty()) continue;
		Bag->Items.Add(Inv[i]);
		XeniaItems::Log(this, TEXT("death_drop"), Inv[i], FString::Printf(TEXT("pvp=%d"), bPvPDeath ? 1 : 0));
		Inv[i] = FXeniaItem();
	}
	SyncPouch();
	for (int32 A = 0; A < Xenia::NumAmmo && A < Pouch.Num(); ++A)
	{
		int32 N = Pouch[A];
		while (N > 0)
		{
			FXeniaItem Am = Xenia::MakeItem(Xenia::ItemOfAmmo(A), FMath::Min(N, Xenia::ItemStack(Xenia::ItemOfAmmo(A))));
			N -= Am.Count; Am.Uid = XeniaItems::NewUid();
			Bag->Items.Add(Am);
			XeniaItems::Log(this, TEXT("death_drop"), Am, FString::Printf(TEXT("pvp=%d"), bPvPDeath ? 1 : 0));
		}
		Pouch[A] = 0;
	}
	Rounds = 0; PouchSeen = 0;
	Bag->NumItems = Bag->Items.Num(); Bag->OwnerAccount = AccountId;
	EquippedUid = 0;
}


void AXeniaCharacter::TickWater(float Dt)
{
	XeniaPhysics::ApplyPawnGravity(this);
	bWading = false;
	bSwimming = false;
	AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld());
	if (!Planet || bDead) return;
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (!M) return;
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() - FVector(0, 0, Half);
	const float Depth = Planet->WaterDepthAt(Feet);
	auto LeaveSwim = [&]()
	{
		if (M->MovementMode == MOVE_Swimming || M->MovementMode == MOVE_Flying)
			M->SetMovementMode(M->CurrentFloor.IsWalkableFloor() ? MOVE_Walking : MOVE_Falling);
	};
	if (Depth <= 1.f) { LeaveSwim(); return; }
	if (Depth < AXeniaPlanet::SwimDepth)
	{
		bWading = true;
		LeaveSwim();
		if (M->MovementMode != MOVE_Walking && M->MovementMode != MOVE_Falling && M->MovementMode != MOVE_NavWalking)
			M->SetMovementMode(MOVE_Walking);
		M->MaxWalkSpeed *= 0.45f;
		FVector V = M->Velocity;
		V.X *= FMath::Max(0.f, 1.f - 1.6f * Dt);
		V.Y *= FMath::Max(0.f, 1.f - 1.6f * Dt);
		M->Velocity = V;
		return;
	}
	// Deep water. This sea is a height field, not a WaterVolume, so we must not use
	// MOVE_Swimming (PhysSwimming keys off immersion in a volume and fights this tick).
	// MOVE_Flying gives free 3D motion that still collides with ruins, wrecks and the seabed.
	bSwimming = true;
	if (M->MovementMode != MOVE_Flying)
		M->SetMovementMode(MOVE_Flying);
	M->MaxFlySpeed = 280.f;
	M->BrakingDecelerationFlying = 200.f;
	M->BrakingDecelerationSwimming = 200.f;
	const FRotator R = GetActorRotation();
	if (!FMath::IsNearlyZero(R.Pitch, 0.5f) || !FMath::IsNearlyZero(R.Roll, 0.5f))
		SetActorRotation(FRotator(0.f, R.Yaw, 0.f));
	M->bOrientRotationToMovement = true;
	M->bUseControllerDesiredRotation = false;
	// Buoyancy: a swimmer is slightly lighter than water, so you rise until your
	// head is at the surface. Drive that rise through movement input — flying mode
	// will brake a raw Velocity.Z if there is no input. Under a lintel or wreck
	// deck, slide out sideways so buoyancy cannot jam you into the ceiling.
	// A hit at or above the sea surface is water, not a ceiling.
	const float Sea = Planet->SeaZ(Feet.X, Feet.Y);
	const float HeadDepth = Sea - (GetActorLocation().Z + Half);
	FHitResult Head;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaSwimHead), false, this);
	const FVector Start = GetActorLocation();
	const FVector End = Start + FVector(0, 0, FMath::Max(40.f, HeadDepth + 30.f));
	bool bBlocked = GetWorld()->SweepSingleByChannel(Head, Start, End, FQuat::Identity, ECC_Visibility, GetCapsuleComponent()->GetCollisionShape(), Q) && Head.bBlockingHit;
	if (bBlocked && Head.ImpactPoint.Z >= Sea - 10.f) bBlocked = false;
	if (bBlocked)
	{
		FVector Out(GetActorLocation() - Head.ImpactPoint);
		Out.Z = 0.f;
		if (Out.SizeSquared() < 1.f) Out = FVector(Head.Normal.X, Head.Normal.Y, 0.f);
		if (Out.Normalize()) AddMovementInput(Out, 0.7f);
	}
	else if (bPressedJump)
		AddMovementInput(FVector::UpVector, 1.f);
	else if (HeadDepth > 8.f)
		AddMovementInput(FVector::UpVector, FMath::Clamp(HeadDepth / 200.f, 0.45f, 1.f));
	else if (HeadDepth < -15.f)
	{
		FVector V = M->Velocity;
		if (V.Z > 0.f) { V.Z *= FMath::Max(0.f, 1.f - 6.f * Dt); M->Velocity = V; }
	}
	if (M->Velocity.SizeSquared() > 1.f)
	{
		FVector V = M->Velocity;
		V.X *= FMath::Max(0.f, 1.f - 2.4f * Dt);
		V.Y *= FMath::Max(0.f, 1.f - 2.4f * Dt);
		M->Velocity = V;
	}
}


// ---------------------------------------------------------------- v0.10: Fortnite-easy inventory and E-to-use stations
namespace
{
	// auto-sort order: guns, heals, gadgets, then the rest; best rarity first inside a kind
	int32 SortRank(const FXeniaItem& It)
	{
		if (It.IsEmpty()) return 1 << 20;
		const int32 Kind = It.Kind == Xenia::IT_Gun ? 0 : (int32)It.Kind;
		const int32 Rar = It.Kind == Xenia::IT_Gun ? It.Gun.Rarity : 0;
		return Kind * 1000 + (99 - Rar) * 10 + (It.Kind == Xenia::IT_Gun ? It.Gun.Type : 0);
	}
	void SortItems(TArray<FXeniaItem>& A, int32 From, int32 To)
	{
		if (To - From < 2) return;
		TArray<FXeniaItem> Part;
		for (int32 i = From; i < To; ++i) Part.Add(A[i]);
		Part.StableSort([](const FXeniaItem& X, const FXeniaItem& Y) { return SortRank(X) < SortRank(Y); });
		for (int32 i = From; i < To; ++i) A[i] = Part[i - From];
	}
}

void AXeniaCharacter::ServerInvOp_Implementation(uint8 Op, uint8 A)
{
	if (!RpcGate(TEXT("ServerInvOp")) || !bItems || bDead) return;
	bool bOk = false;
	const FString Msg = InvOp(Op, A, bOk);
	if (!Msg.IsEmpty()) ClientBaseMsg(Msg, bOk);
}

FString AXeniaCharacter::InvOp(uint8 Op, uint8 A, bool& bOk)
{
	bOk = false;
	if (!HasAuthority() || !bItems) return FString();
	Inv.SetNum(InvSize());
	SyncHeldMag();
	const int32 Hot = Xenia::HotSlots, N = Inv.Num();
	switch (Op)
	{
	case 0:   // split a stack in half into the first empty slot
	{
		if (A >= N || Inv[A].IsEmpty() || Inv[A].Count < 2) return TEXT("Nothing to split");
		int32 Free = INDEX_NONE;
		for (int32 i = 0; i < N; ++i) if (Inv[i].IsEmpty()) { Free = i; break; }
		if (Free == INDEX_NONE) return TEXT("No empty slot to split into");
		FXeniaItem Half = Inv[A]; Half.Count = Inv[A].Count / 2; Half.Uid = XeniaItems::NewUid();
		Inv[A].Count -= Half.Count; Inv[Free] = Half;
		XeniaItems::LogText(FString::Printf(TEXT("split acct=%s name=%s slot=%d to=%d n=%d"), *AccountId, *DisplayName(), A, Free, Half.Count));
		EquipSlot(HotSel);
		bOk = true; return FString();
	}
	case 1:   // quick-move between the hotbar and the backpack
	{
		if (A >= N || Inv[A].IsEmpty()) return FString();
		const bool bFromHot = A < Hot;
		int32 To = INDEX_NONE;
		for (int32 i = bFromHot ? Hot : 0; i < (bFromHot ? N : Hot); ++i) if (Inv[i].IsEmpty()) { To = i; break; }
		if (To == INDEX_NONE) return bFromHot ? TEXT("Backpack is full") : TEXT("Hotbar is full");
		Inv[To] = Inv[A]; Inv[A] = FXeniaItem();
		XeniaItems::LogText(FString::Printf(TEXT("quickmove acct=%s name=%s from=%d to=%d"), *AccountId, *DisplayName(), A, To));
		EquipSlot(HotSel);
		bOk = true; return FString();
	}
	case 2:   // auto-sort the backpack (the hotbar is yours to arrange); merges partial stacks first
	{
		for (int32 i = Hot; i < N; ++i)
			for (int32 j = i + 1; j < N; ++j)
				if (!Inv[i].IsEmpty() && !Inv[j].IsEmpty() && Inv[i].Kind == Inv[j].Kind && Inv[i].Kind != Xenia::IT_Gun)
				{
					const int32 Stack = Xenia::ItemStack(Inv[i].Kind), M = FMath::Min(Stack - Inv[i].Count, Inv[j].Count);
					if (M > 0) { Inv[i].Count += M; Inv[j].Count -= M; if (Inv[j].Count <= 0) Inv[j] = FXeniaItem(); }
				}
		SortItems(Inv, Hot, N);
		XeniaItems::LogText(FString::Printf(TEXT("sort_pack acct=%s name=%s"), *AccountId, *DisplayName()));
		bOk = true; return TEXT("Backpack sorted");
	}
	case 3:   // auto-sort the crate
	{
		if (!NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange)) return TEXT("Stand at your Storage Crate");
		SortItems(Stash, 0, Stash.Num());
		XeniaItems::LogText(FString::Printf(TEXT("sort_crate acct=%s name=%s"), *AccountId, *DisplayName()));
		bOk = true; return TEXT("Crate sorted");
	}
	case 4:   // take everything from the crate that fits
	{
		if (!NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange)) return TEXT("Stand at your Storage Crate");
		int32 Took = 0;
		for (int32 i = 0; i < Stash.Num();)
		{
			const FXeniaItem It = Stash[i];
			if (!CanAdd(It)) { ++i; continue; }
			Stash.RemoveAt(i);
			AddItem(It, TEXT("take_all"));
			++Took;
			if (Xenia::IsAmmoItem(It.Kind) && AmmoLeftover > 0) { FXeniaItem Rest = It; Rest.Count = AmmoLeftover; Stash.Insert(Rest, i); ++i; }
		}
		bOk = Took > 0;
		return Took ? FString::Printf(TEXT("Took %d item%s"), Took, Took > 1 ? TEXT("s") : TEXT("")) : TEXT("Nothing fits: free a slot");
	}
	default: return FString();
	}
}

void AXeniaCharacter::ServerHarvest_Implementation(AXeniaCreature* C)
{
	if (!RpcGate(TEXT("ServerHarvest")) || bDead || !C) return;
	C->Harvest(this);
}

void AXeniaCharacter::ServerBagOp_Implementation(AXeniaBag* Bag, uint8 Op, uint8 Index)
{
	if (!RpcGate(TEXT("ServerBagOp")) || bDead || !Bag) return;
	if (FVector::Dist(Bag->GetActorLocation(), GetActorLocation()) > 420.f) { ClientBaseMsg(TEXT("Walk up to the capsule"), false); return; }
	if (Op == 0) Bag->TakeOne(this, Index); else Bag->TakeAll(this);
}

void AXeniaCharacter::TickFocus(float Dt)
{
	if (!IsLocallyControlled()) return;
	FocusScanT -= Dt;
	if (FocusScanT > 0.f) return;
	FocusScanT = 0.1f;
	FocusUse = nullptr; FocusType = -1;
	if (bDead || bBuild) return;
	FVector Eye; FRotator Rot;
	GetActorEyesViewPoint(Eye, Rot);
	if (const APlayerController* PC = Cast<APlayerController>(GetController())) PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Fwd = Rot.Vector(), Me = GetActorLocation();
	float Best = -1.f;
	auto Consider = [&](AActor* A, int32 Type, float Reach)
	{
		const FVector To = A->GetActorLocation() - Me;
		const float D = To.Size();
		if (D > Reach) return;
		const float Dot = FVector::DotProduct(Fwd, (A->GetActorLocation() - Eye).GetSafeNormal());
		const float Score = Dot - D / 2000.f;
		if ((Dot > 0.55f || D < 140.f) && Score > Best) { Best = Score; FocusUse = A; FocusType = Type; }
	};
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
		if (XeniaBase::IsStation(It->Type)) Consider(*It, It->Type, 330.f);
	for (TActorIterator<AXeniaBag> It(GetWorld()); It; ++It) Consider(*It, 100, 300.f);
	// v0.11 the loot run: rocket pads (101) and the hidden portal (102)
	for (TActorIterator<AXeniaRocketPad> It(GetWorld()); It; ++It) Consider(*It, 101, AXeniaRocketPad::UseRange);
	for (TActorIterator<AXeniaPortal> It(GetWorld()); It; ++It) Consider(*It, 102, AXeniaPortal::UseRange);
	if (!Vehicle) for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It) if (!It->Driver) Consider(*It, 103, AXeniaBuggy::UseRange);
	// v0.15: a carcass to harvest (104)
	// (v0.17: from a boat you can harvest what floats: fish, rays and sharks)
	for (TActorIterator<AXeniaCreature> It(GetWorld()); It; ++It)
		if (It->bDead && !It->bHarvested && (!Vehicle || (It->IsSea() && Vehicle->IsBoat()))) Consider(*It, 104, AXeniaCreature::HarvestRange + It->Radius() + (Vehicle ? 300.f : 0.f));
}

FString AXeniaCharacter::UsePrompt() const
{
	if (Vehicle && FocusType == 104 && FocusUse.IsValid()) { const AXeniaCreature* Cv = Cast<AXeniaCreature>(FocusUse.Get()); return FString::Printf(TEXT("[%s] HARVEST THE %s"), *XeniaSettings::KeyLabel(XeniaSettings::Beam), Cv ? *FString(Cv->SpeciesName()).ToUpper() : TEXT("CATCH")); }
	if (Vehicle) return FString::Printf(TEXT("[%s] GET OUT     [%s] %s"), *XeniaSettings::KeyLabel(XeniaSettings::Beam), *XeniaSettings::KeyLabel(XeniaSettings::Jump), Vehicle->IsBoat() ? TEXT("BRAKE") : TEXT("HANDBRAKE"));
	if (!FocusUse.IsValid() || FocusType < 0)
	{
		// v0.21: every rock, plant, tree and wall is a real object: say what it is, how whole it is, and how to work it
		if (const AController* Cn = GetController(); Cn && IsLocallyControlled())
		{
			FVector Eye; FRotator Rot; Cn->GetPlayerViewPoint(Eye, Rot);
			FHitResult H; FCollisionQueryParams Q(TEXT("XeniaObjLook"), false, this);
			if (GetWorld()->LineTraceSingleByChannel(H, Eye, Eye + Rot.Vector() * 2600.f, ECC_Visibility, Q) && H.GetComponent() && H.GetComponent()->ComponentHasTag(TEXT("XeniaObj")))
				if (const UXeniaObjects* O = UXeniaObjects::Get(GetWorld()))
					if (UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(H.GetComponent()))
					{
						const FString D = O->Describe(Ism, H.Item);
						if (!D.IsEmpty()) return FString::Printf(TEXT("%s     [%s] HOLD TO MINE  -  SHOOT TO BREAK"), *D.ToUpper(), *XeniaSettings::KeyLabel(XeniaSettings::Beam));
					}
		}
		return FString();
	}
	const FString Key = XeniaSettings::KeyLabel(XeniaSettings::Beam);
	if (FocusType == 100)
	{
		const AXeniaBag* B = Cast<AXeniaBag>(FocusUse.Get());
		return FString::Printf(TEXT("[%s] OPEN %s'S CAPSULE"), *Key, B ? *B->OwnerName.ToUpper() : TEXT("LOOT"));
	}
	if (FocusType == 101)
	{
		const AXeniaRocketPad* Pd = Cast<AXeniaRocketPad>(FocusUse.Get());
		return FString::Printf(TEXT("[%s] ROCKET PAD: %s"), *Key, Pd ? *Pd->StatusText().ToUpper() : TEXT(""));
	}
	if (FocusType == 103) { const AXeniaBuggy* Bg = Cast<AXeniaBuggy>(FocusUse.Get()); return FString::Printf(TEXT("[%s] %s THE %s"), *Key, Bg && Bg->IsBoat() ? TEXT("TAKE") : TEXT("DRIVE"), Bg ? *FString(Bg->CraftName()).ToUpper() : TEXT("VEHICLE")); }
	if (FocusType == 104) { const AXeniaCreature* C = Cast<AXeniaCreature>(FocusUse.Get()); return FString::Printf(TEXT("[%s] HARVEST THE %s"), *Key, C ? *FString(C->SpeciesName()).ToUpper() : TEXT("CARCASS")); }
	if (FocusType == 102) return FString::Printf(TEXT("[%s] STEP INTO THE PORTAL (hold still %.0f s to get home with your haul)"), *Key, AXeniaPortal::OpenTime);
	return FString::Printf(TEXT("[%s] %s %s"), *Key, XeniaBase::StationVerb(FocusType) == FString(TEXT("open")) ? TEXT("OPEN") : TEXT("USE"), *FString(XeniaBase::Def(FocusType).Name).ToUpper());
}

bool AXeniaCharacter::TryUse()
{
	if (IsLocallyControlled() && !bDead && Vehicle)
	{
		if (FocusType == 104 && FocusUse.IsValid()) { ServerHarvest(Cast<AXeniaCreature>(FocusUse.Get())); return true; }   // v0.17: a catch alongside the boat
		ServerBuggyUse(nullptr); return true;
	}   // v0.14: E gets you out
	if (!IsLocallyControlled() || bDead || bBuild || !FocusUse.IsValid() || FocusType < 0) return false;
	if (FocusType == 103) { ServerBuggyUse(Cast<AXeniaBuggy>(FocusUse.Get())); return true; }
	if (FocusType == 104) { ServerHarvest(Cast<AXeniaCreature>(FocusUse.Get())); return true; }
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetController());
	if (!PC) return false;
	if (FocusType == 102) { ServerPortal(Cast<AXeniaPortal>(FocusUse.Get())); return true; }
	PC->OpenStation(FocusType, FocusUse.Get());
	return true;
}

// ---------------------------------------------------------------- v0.11 lamp and death screen
void AXeniaCharacter::LampDown()
{
	if (bDead) return;
	const bool bWant = !bLampOn;
	bLampUserOff = !bWant;
	bLampAutoDone = true;
	ServerSetLamp(bWant);
}

void AXeniaCharacter::ServerSetLamp_Implementation(bool bOn)
{
	bLampOn = bOn;
	UE_LOG(LogTemp, Log, TEXT("XeniaLamp %s on=%d"), *DisplayName(), bOn ? 1 : 0);
}

void AXeniaCharacter::ClientKilledBy_Implementation(AActor* Killer, const FString& Name, const FString& GunName, float KHP, float KShield, bool bHead)
{
	KillerActor = Killer; KillerName = Name; KillerGun = GunName; KillerHP = KHP; KillerShield = KShield; bKillerHead = bHead;
	DeathCamT = 0.f;
	UE_LOG(LogTemp, Log, TEXT("XeniaDeathCam killer=%s gun=%s hp=%.0f shield=%.0f head=%d"), *Name, *GunName, KHP, KShield, bHead ? 1 : 0);
}

void AXeniaCharacter::TickDeathCam(float Dt)
{
	if (DeathCamT < 0.f) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	const float Prev = DeathCamT;
	DeathCamT += Dt;
	// the "wasted" beat: the world drains of colour and the camera drifts out in slow motion (local only:
	// the server never slows), then a short look from the killer's side, their gun and what they have left
	const float Sat = DeathCamT < WastedTime ? 1.f - 0.85f * FMath::Min(1.f, DeathCamT / 0.5f) : 0.25f;
	Cam->PostProcessSettings.bOverride_ColorSaturation = true;
	Cam->PostProcessSettings.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
	if (DeathCamT < WastedTime) Boom->TargetArmLength = FMath::Lerp(Boom->TargetArmLength, 520.f, FMath::Min(1.f, Dt * 1.2f));
	AActor* K = KillerActor.Get();
	if (PC && Prev < WastedTime && DeathCamT >= WastedTime && K && K != this) PC->SetViewTargetWithBlend(K, 0.35f, VTBlend_EaseInOut, 2.f);
	if (!bDead || DeathCamT >= WastedTime + KillCamTime)
	{
		DeathCamT = -1.f;
		XeniaFeel::ApplyCameraPost(Cam);   // back to the normal grade
		if (PC && PC->GetViewTarget() != this) PC->SetViewTargetWithBlend(this, 0.25f);
	}
}

// ---------------------------------------------------------------- v0.14 vehicles: riding a Dune Buggy
void AXeniaCharacter::ServerBuggyUse_Implementation(AXeniaBuggy* B)
{
	if (bDead) return;
	if (Vehicle) { Vehicle->Exit(false); return; }
	if (B && B->Enter(this))
	{
		if (B->IsDart()) ClientBaseMsg(TEXT("Sea Dart: W/S throttle, A/D steer, Space brake, E get out. Fast, and it turns wide at speed. Sharks can't catch it."), true);
		else if (B->IsBoat()) ClientBaseMsg(TEXT("Sea Skiff: W/S throttle, A/D steer, Space brake, E get out. It stays on the water; the shore stops it. E also harvests a catch alongside."), true);
		else ClientBaseMsg(TEXT("Dune Buggy: W/S drive, A/D steer, Space handbrake, E get out. It floats on the sea (slowly)."), true);
	}
}

void AXeniaCharacter::SetVehicle(AXeniaBuggy* B)
{
	Vehicle = B;
	ApplyVehicleState();
}

void AXeniaCharacter::OnRep_Vehicle() { ApplyVehicleState(); }

void AXeniaCharacter::ApplyVehicleState()
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (Vehicle)
	{
		bFiring = false; bBeam = false;
		if (bIsCrouched) UnCrouch();
		M->StopMovementImmediately();
		M->DisableMovement();
		M->SetComponentTickEnabled(false);
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
		GetCapsuleComponent()->IgnoreActorWhenMoving(Vehicle, true);
		AttachToComponent(Vehicle->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		SetActorRelativeLocation(Vehicle->IsBoat() ? FVector(-45.f, 0.f, 105.f) : FVector(-30.f, 0.f, 95.f));
		SetActorRelativeRotation(FRotator::ZeroRotator);
	}
	else
	{
		if (GetAttachParentActor() && GetAttachParentActor()->IsA(AXeniaBuggy::StaticClass())) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetActorRotation(FRotator(0, GetActorRotation().Yaw, 0));
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		GetCapsuleComponent()->ClearMoveIgnoreActors();
		M->SetComponentTickEnabled(true);
		M->SetMovementMode(MOVE_Falling);
	}
}

void AXeniaCharacter::TickDriving(float Dt)
{
	if (!Vehicle || !IsLocallyControlled() || bIsBot) return;
	float F = PadMove.Y, R = PadMove.X;
	if (InputComponent) { F += InputComponent->GetAxisValue(TEXT("MoveForward")); R += InputComponent->GetAxisValue(TEXT("MoveRight")); }
	if (AXeniaBuggy::TestThrottle != 0.f) F = AXeniaBuggy::TestThrottle;
	bool bBrake = false;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
		bBrake = PC->IsInputKeyDown(XeniaSettings::GetKey(XeniaSettings::Jump)) || PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	Vehicle->SetInput(FMath::Clamp(F, -1.f, 1.f), FMath::Clamp(R, -1.f, 1.f), bBrake);
}

void AXeniaCharacter::ServerTestTeleport_Implementation(FVector To)
{
	static const bool bAllowed = FParse::Param(FCommandLine::Get(), TEXT("XeniaNetTestHost"));
	if (!bAllowed || Vehicle) return;
	TeleportTo(To, GetActorRotation(), false, true);
}

void AXeniaCharacter::TickUnbury(float Dt)
{
	const AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
	if (!VF || !VF->IsReady() || Vehicle) { BuriedT = 0.f; return; }
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Cell = (float)AXeniaVoxelField::CellCm;
	const FVector C = GetActorLocation(), Feet = C - FVector(0, 0, Half);
	if (!VF->ContainsXY(C.X, C.Y) || !XeniaMatter::IsSolid(VF->AtWorld(C)) || !XeniaMatter::IsSolid(VF->AtWorld(Feet + FVector(0, 0, 0.5f * Cell))))
	{
		BuriedT = 0.f;
		return;
	}
	BuriedT += Dt;
	if (BuriedT < 0.25f) return;   // not a moment's overlap at a wall
	BuriedT = 0.f;
	// the nearest place above to stand: a floor with three cells of air over it
	FVector To = FVector(C.X, C.Y, VF->SurfaceZ(C.X, C.Y) + Half + 20.f);
	for (float Z = FMath::FloorToFloat(Feet.Z / Cell) * Cell + 0.5f * Cell; Z < Feet.Z + 200.f * Cell; Z += Cell)
	{
		const FVector P(C.X, C.Y, Z);
		if (XeniaMatter::IsSolid(VF->AtWorld(P - FVector(0, 0, Cell))) && !XeniaMatter::IsSolid(VF->AtWorld(P))
			&& !XeniaMatter::IsSolid(VF->AtWorld(P + FVector(0, 0, Cell))) && !XeniaMatter::IsSolid(VF->AtWorld(P + FVector(0, 0, 2.f * Cell))))
		{
			To = FVector(C.X, C.Y, Z - 0.5f * Cell + Half + 20.f);
			break;
		}
	}
	if (AXeniaVoxelField* VFm = AXeniaVoxelField::Get(GetWorld())) VFm->EnsureLoadedAround(To, 2500.f);
	UE_LOG(LogTemp, Warning, TEXT("XeniaUnbury %s was inside rock at=%s, lifted to %s"), *GetName(), *C.ToCompactString(), *To.ToCompactString());
	SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
}

void AXeniaCharacter::TickLava(float Dt)
{
	if (!HasAuthority() || bDead) { LavaT = 0.f; return; }
	const AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld());
	if (!Planet) return;
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	// on the molten surface itself, not in a cave under it or a bridge over it
	const bool bIn = XeniaWorld::LavaAt(Feet.X, Feet.Y) && FMath::Abs(Feet.Z - Planet->LandZ(Feet.X, Feet.Y)) < 160.f;
	if (!bIn) { LavaT = 0.f; return; }
	LavaT += Dt;
	if (LavaT < 0.25f) return;
	LavaT -= 0.25f;
	UGameplayStatics::ApplyDamage(this, 8.f, nullptr, nullptr, nullptr);   // 32 a second: run
}
