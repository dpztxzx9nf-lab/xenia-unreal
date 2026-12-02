#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaFX.generated.h"

class UStaticMeshComponent;

// Tiny self-destroying visual: tracer beam or burst puff. No particle assets needed.
UCLASS()
class XENIA_API AXeniaFX : public AActor
{
	GENERATED_BODY()
public:
	AXeniaFX();
	virtual void Tick(float Dt) override;
	static void Tracer(UWorld* W, const FVector& A, const FVector& B, const FLinearColor& C, float Thick = 2.5f, float Life = 0.07f);
	static void Burst(UWorld* W, const FVector& At, const FLinearColor& C, float Size = 40.f, float Life = 0.25f, int32 Count = 1);
	static UMaterialInstanceDynamic* Glow(UObject* Outer, const FLinearColor& C, float Strength = 6.f);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	float Life = 0.1f, Age = 0.f;
	FVector StartScale = FVector::OneVector, Vel = FVector::ZeroVector;
	bool bTracer = false;
};
