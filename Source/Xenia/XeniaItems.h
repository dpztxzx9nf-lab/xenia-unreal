#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "XeniaTypes.h"
#include "XeniaItems.generated.h"

// v0.8 gadgets and the server's item log.

// Grenade blast: keeps its own numbers against players (gun damage in PvP is the stock gun's).
UCLASS()
class XENIA_API UXeniaBlastDamage : public UDamageType
{
	GENERATED_BODY()
};

// Gun-butt melee: keeps its own (low) damage against players instead of the stock gun's.
UCLASS()
class XENIA_API UXeniaMeleeDamage : public UDamageType
{
	GENERATED_BODY()
};

// A thrown grenade: simple ballistic flight with a bounce, explodes 2 s after the throw. Server-driven, replicated.
UCLASS()
class XENIA_API AXeniaGrenade : public AActor
{
	GENERATED_BODY()
public:
	AXeniaGrenade();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	FVector Vel = FVector::ZeroVector;
	TWeakObjectPtr<class AXeniaCharacter> Thrower;
	bool bSmoke = false;   // v0.11 smoke grenade: pops a smoke cloud instead of a blast
	bool bWater = false;   // v0.22 water flask: splashes and puts fires out
	static int32 Splash(UWorld* W, const FVector& At);   // douse fire around At (server); returns how many fires went out
	static constexpr float SplashRadius = 420.f;
	static constexpr float Fuse = 2.f;
	static constexpr float Radius = 520.f;
	static constexpr float Damage = 110.f;
private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Ball;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Light;
	float T = 0.f;
	void Explode();
	UFUNCTION(NetMulticast, Unreliable) void MulticastBoom(FVector_NetQuantize At);
};

// Deployable cover: a 3 m steel wall for 90 s. Blocks shots and movement; can be shot down.
UCLASS()
class XENIA_API AXeniaCover : public AActor
{
	GENERATED_BODY()
public:
	AXeniaCover();
	virtual void BeginPlay() override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	float HP = 450.f;
	static constexpr float Life = 90.f;
private:
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Wall;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Trim;
};

namespace XeniaItems
{
	// one line per item event in Saved/ItemLog/items.log (server only): creation, pickups, moves, drops, crafting,
	// admin gives/removes. With the uid and account it's enough to find and roll back a dupe.
	XENIA_API void Log(const class AXeniaCharacter* Who, const TCHAR* What, const FXeniaItem& It, const FString& Extra = FString());
	XENIA_API void LogText(const FString& Line);
	XENIA_API int32 NewUid();
	XENIA_API FString LogPath();
}
