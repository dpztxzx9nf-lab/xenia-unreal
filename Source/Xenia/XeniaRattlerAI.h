#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BTDecorator.h"
#include "EnvironmentQuery/EnvQueryGenerator.h"
#include "EnvironmentQuery/EnvQueryTest.h"
#include "EnvironmentQuery/EnvQueryTypes.h"
#include "XeniaRattlerAI.generated.h"

// Rattler brains: a real Unreal Behavior Tree + Blackboard + EQS, built in C++ at startup
// (no editor-authored assets, so the whole thing builds headless and diffs cleanly).
//
//  Selector
//   |- [Fleeing]     Sequence: EQS Flee point -> MoveTo                      (Halo rule: Alpha dies, pack breaks)
//   |- [Has target]  Selector
//   |     |- [Alpha]    Attack (ground slam up close, acid volley at range)
//   |     |- [Spitter]  Sequence: EQS Cover point -> MoveTo -> Attack (peek and spit)
//   |     |- [Flanker]  Sequence: EQS Flank point -> MoveTo -> Attack (pounce from the side)
//   |     '- Attack (pounce)
//   '- Wander near home

UENUM() enum class EXTactic : uint8 { Cover, Flank, Flee };

namespace XeniaBB
{
	extern const FName Target, Fleeing, MovePoint, Kind, Flanker, Home;
}

UCLASS()
class XENIA_API UXeniaEQGen : public UEnvQueryGenerator
{
	GENERATED_BODY()
public:
	UXeniaEQGen();
	UPROPERTY() EXTactic Tactic = EXTactic::Cover;
	virtual void GenerateItems(FEnvQueryInstance& QueryInstance) const override;
};

UCLASS()
class XENIA_API UXeniaEQTest : public UEnvQueryTest
{
	GENERATED_BODY()
public:
	UXeniaEQTest();
	UPROPERTY() EXTactic Tactic = EXTactic::Cover;
	virtual void RunTest(FEnvQueryInstance& QueryInstance) const override;
};

UENUM() enum class EXCheck : uint8 { HasTarget, Fleeing, Spitter, Flanker, Alpha };

UCLASS()
class XENIA_API UXBTDeco_Check : public UBTDecorator
{
	GENERATED_BODY()
public:
	UPROPERTY() EXCheck Check = EXCheck::HasTarget;
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};

UCLASS()
class XENIA_API UXBTTask_Query : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UXBTTask_Query();
	UPROPERTY() TObjectPtr<class UEnvQuery> Query;
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
private:
	void OnDone(TSharedPtr<struct FEnvQueryResult> Result);
	TWeakObjectPtr<UBehaviorTreeComponent> Comp;
	int32 QueryId = INDEX_NONE;
};

UCLASS()
class XENIA_API UXBTTask_Move : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UXBTTask_Move();
	UPROPERTY() bool bFlee = false;
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt) override;
private:
	float T = 0.f;
};

UCLASS()
class XENIA_API UXBTTask_Attack : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UXBTTask_Attack();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt) override;
private:
	float T = 0.f, NoLos = 0.f;
};

UCLASS()
class XENIA_API UXBTTask_Wander : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UXBTTask_Wander();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt) override;
private:
	float T = 0.f, Dur = 3.f;
};

// Keeps the runtime-built tree, blackboard and queries alive.
UCLASS()
class XENIA_API UXeniaAIAssets : public UObject
{
	GENERATED_BODY()
public:
	static UXeniaAIAssets* Get();
	UPROPERTY() TObjectPtr<class UBehaviorTree> Tree;
	UPROPERTY() TObjectPtr<class UBlackboardData> Board;
	UPROPERTY() TArray<TObjectPtr<UObject>> Keep;
private:
	void Build();
	class UEnvQuery* MakeQuery(EXTactic T, const TCHAR* Name);
};

UCLASS()
class XENIA_API AXeniaRattlerAI : public AAIController
{
	GENERATED_BODY()
public:
	AXeniaRattlerAI();
	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float Dt) override;

	void OnHurt(class AXeniaCharacter* By);
	void Flee(float Seconds);
	void SetFlanker(bool b);
	void Alert(AActor* Toward);
	void Investigate(const FVector& At);   // v0.24: walk to a heard noise, even with no one in sight
	AActor* GetTargetActor() const;
	FVector Home = FVector::ZeroVector;
private:
	TWeakObjectPtr<AActor> Forced;
	float ForcedT = 0.f, FleeT = 0.f, ScanT = 0.f, SearchT = 0.f;
	FVector SearchAt = FVector::ZeroVector;
	bool bFleeSet = false, bSearching = false;
};
