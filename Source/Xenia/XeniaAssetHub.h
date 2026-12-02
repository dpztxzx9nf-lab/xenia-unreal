#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "XeniaAssetHub.generated.h"

class USkeletalMesh; class UStaticMesh; class UMaterialInterface; class UAnimInstance; class USoundBase; class USoundAttenuation;

// Placed in the level by the build script so every asset gets hard-referenced and cooked.
UCLASS()
class XENIA_API AXeniaAssetHub : public AInfo
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<USkeletalMesh> CharMesh;
	UPROPERTY(EditAnywhere) TObjectPtr<USkeletalMesh> CharMeshAlt;
	UPROPERTY(EditAnywhere) TSubclassOf<UAnimInstance> CharAnim;
	UPROPERTY(EditAnywhere) TObjectPtr<class UAnimSequenceBase> RelaxedIdle;   // menu preview: rifle carried low at the side
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> GunMesh;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Sphere;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Cone;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> ColorMat;
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> GlowMat;
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> RockMat;

	// procedural meshes (generated, CC0)
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UStaticMesh>> Rocks;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Crystal;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Carapace;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> RattlerHead;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> LegSeg;

	// sounds (Kenney CC0)
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<USoundBase>> ShotSounds;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> BeamLoop;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<USoundBase>> OreHitSounds;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> OreCrack;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Bite;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> RattlerHurt;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> RattlerDeath;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<USoundBase>> Steps;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> PlayerHurt;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Land;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> HitConfirm;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> CritConfirm;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> KillConfirm;

	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Atten;

	static AXeniaAssetHub* Get(const UObject* WorldContext);
	static void Play(const UObject* Ctx, USoundBase* S, const FVector& Loc, float Vol = 1.f, float Jitter = 0.06f);
	static USoundBase* Pick(const TArray<TObjectPtr<USoundBase>>& A);
};
