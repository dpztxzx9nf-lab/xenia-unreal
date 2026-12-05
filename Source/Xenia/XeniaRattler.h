#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "XeniaRattler.generated.h"

class UStaticMeshComponent; class UMaterialInstanceDynamic; class UPointLightComponent;

UENUM()
enum class ERattlerKind : uint8 { Biter, Spitter, Alpha };

// Six-legged critter with an armored carapace, crystal spines and a glowing rattle tail.
// Brain: AXeniaRattlerAI (Behavior Tree + EQS). This class is the body: movement, attacks, damage, looks.
UCLASS()
class XENIA_API AXeniaRattler : public ACharacter
{
	GENERATED_BODY()
public:
	AXeniaRattler();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	float Health = 90.f;
	float MaxHealth = 90.f;
	UPROPERTY(Replicated) bool bChasing = false;
	UPROPERTY(ReplicatedUsing = OnRep_Kind) ERattlerKind Kind = ERattlerKind::Biter;
	UPROPERTY(Replicated) bool bFleeing = false;
	UPROPERTY(Replicated) uint8 HealthPct = 100;   // for the Alpha's boss bar
	UPROPERTY(Replicated) int32 CampIndex = -1;
	UPROPERTY(ReplicatedUsing = OnRep_SiteKind) int32 SiteKind = -1;   // v0.19: posted at a hand-designed place (0-2), or -1

	TWeakObjectPtr<class AXeniaCamp> Camp;   // server only
	TWeakObjectPtr<class AXeniaSite> Site;   // server only
	bool IsPosted() const { return SiteKind >= 0; }
	bool bAggro = false;
	// raids: a raider goes for the base (nearest pieces first) unless a player comes close
	UPROPERTY(Replicated) bool bRaid = false;
	bool bSieging = false;
	static bool bRaidIgnorePlayers;   // -XeniaRaidTest: watch a pure siege
	TWeakObjectPtr<class AXeniaPiece> SiegeTarget;
	void TickSiege(float Dt);
	float SiegeScanT = 0.f, SiegeHitT = 0.f, StuckT = 0.f;
	FVector LastPos = FVector::ZeroVector;
	float Scale = 1.f;                       // co-op toughness

	// server: set before FinishSpawning
	void Setup(ERattlerKind InKind, float InScale, class AXeniaCamp* InCamp, int32 InCampIndex, int32 InSiteKind = -1, class AXeniaSite* InSite = nullptr);

	// --- actions used by the behavior tree tasks (server)
	class AXeniaCharacter* PickTarget(float& OutDist, float MaxDist) const;
	bool FixUnderground();   // v0.16: climb back out if it fell through the ground
	float FixT = 0.f; int32 Fixed = 0;
	bool bAwaitGround = false;   // Step 2: held still (no gravity) until the fine ground under it has streamed in; far ground never holds a pawn
	void Pounce(class AXeniaCharacter* P, float Dt);           // chase + lunge + bite
	bool CanSpit(const AActor* T) const { return SpitCd <= 0.f && HasLOS(T); }
	bool HasLOS(const AActor* T) const;
	void SpitAt(const AActor* T, int32 Count);
	bool CanSlam() const { return Kind == ERattlerKind::Alpha && SlamCd <= 0.f && SlamT <= 0.f; }
	void StartSlam();
	bool IsSlamming() const { return SlamT > 0.f; }
	void SetFleeing(bool b);
	float AttackCd = 0.f, SpitCd = 0.f;
private:
	UFUNCTION(NetMulticast, Unreliable) void MulticastHurt();
	UFUNCTION(NetMulticast, Reliable) void MulticastDie();
	UFUNCTION(NetMulticast, Unreliable) void MulticastBite();
	UFUNCTION(NetMulticast, Reliable) void MulticastSlam(bool bHit);
	UFUNCTION() void OnRep_Kind();
	UFUNCTION() void OnRep_SiteKind();
	void ApplyKind();
	void ApplyGuardLook();
	UStaticMeshComponent* Part(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Loc, const FVector& Sc, const FRotator& Rot, UMaterialInterface* Mat);

	UPROPERTY() TObjectPtr<USceneComponent> Visual;
	UPROPERTY() TObjectPtr<class UNavigationInvokerComponent> NavInvoker;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Hips;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Tail;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BodyMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> SlamRing;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SlamMat;
	TArray<float> HipYaw;
	FLinearColor BodyCol, GlowCol;

	float Phase = 0.f, Flash = 0.f, Lunge = 0.f, RepathT = 0.f, HurtSndT = 0.f, SlamT = 0.f, SlamCd = 3.f, SlamFx = 0.f;
	bool bBuilt = false, bDirect = false, bKindApplied = false, bGuardMark = false;
};

// Acid glob. Both sides simulate the same arc from the replicated launch; the server decides hits.
UCLASS()
class XENIA_API AXeniaSpit : public AActor
{
	GENERATED_BODY()
public:
	AXeniaSpit();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) FVector_NetQuantize100 Vel;
	UPROPERTY(Replicated) FVector_NetQuantize Origin;
	float Damage = 11.f;
	TWeakObjectPtr<AActor> Shooter;
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ball;
	float Age = 0.f;
};
