#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaWeather.generated.h"

// v0.24: weather that uses the chemistry. Rain puts fire out, wind spreads it, cold and heat matter.
UENUM()
enum class EXeniaSky : uint8 { Clear, Rain, Storm };

namespace XeniaWeather
{
	XENIA_API EXeniaSky Kind(const UWorld* W);
	XENIA_API float Rain(const UWorld* W);       // 0..1 how hard it is raining
	XENIA_API FVector Wind(const UWorld* W);     // XY, cm/s
	XENIA_API float TempC(const UWorld* W);
	XENIA_API const TCHAR* Name(EXeniaSky K);
	XENIA_API void Force(UWorld* W, EXeniaSky K, float RainAmt = -1.f);
	XENIA_API void ClearForce(UWorld* W);
	XENIA_API class AXeniaWeather* Get(const UWorld* W);
	XENIA_API class AXeniaWeather* Spawn(UWorld* W);
}

UCLASS()
class XENIA_API AXeniaWeather : public AActor
{
	GENERATED_BODY()
public:
	AXeniaWeather();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) uint8 Kind = 0;
	UPROPERTY(Replicated) uint8 RainPct = 0;
	UPROPERTY(Replicated) uint8 WindYaw = 0;
	UPROPERTY(Replicated) uint8 WindKph = 4;
	UPROPERTY(Replicated) int8 TempC = 22;

	void Force(EXeniaSky K, float RainAmt = -1.f);
	void ClearForce();
	bool bForced = false;
	EXeniaSky Sky() const { return (EXeniaSky)Kind; }
	float RainAmt() const { return RainPct / 255.f; }
	FVector WindVec() const;
private:
	void Think(float Dt);
	void SyncState();
	void DrawRain(float Dt);
	float FrontT = 0.f, ThinkT = 0.f, DouseT = 0.f;
	int32 FrontI = -1;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Drops;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> DropMats;
	// epic biomes: what falls through the air where you stand (0 rain, 1 snow, 2 ash and embers, 3 spores)
	uint8 AirFx = 0, AirFxShown = 255;
	bool bAirUnder = false;
	float AirFxScanT = 0.f;
};
