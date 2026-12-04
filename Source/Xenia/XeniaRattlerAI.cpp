#include "XeniaRattlerAI.h"
#include "XeniaCave.h"
#include "XeniaRattler.h"
#include "XeniaCharacter.h"
#include "XeniaCamp.h"
#include "XeniaTypes.h"
#include "XeniaSites.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Int.h"
#include "EnvironmentQuery/EnvQuery.h"
#include "EnvironmentQuery/EnvQueryOption.h"
#include "EnvironmentQuery/EnvQueryManager.h"
#include "EnvironmentQuery/Items/EnvQueryItemType_Point.h"
#include "EnvironmentQuery/Items/EnvQueryItemType_VectorBase.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaAI, Log, All);

namespace XeniaBB
{
	const FName Target(TEXT("Target")), Fleeing(TEXT("Fleeing")), MovePoint(TEXT("MovePoint")), Kind(TEXT("Kind")), Flanker(TEXT("Flanker")), Home(TEXT("Home"));
}

static const TCHAR* TacticName(EXTactic T) { return T == EXTactic::Cover ? TEXT("cover") : (T == EXTactic::Flank ? TEXT("flank") : TEXT("flee")); }

static AXeniaRattler* RattlerOf(UBehaviorTreeComponent& C) { AAIController* AI = C.GetAIOwner(); return AI ? Cast<AXeniaRattler>(AI->GetPawn()) : nullptr; }

// ---------------------------------------------------------------- EQS generator: rings of nav points
UXeniaEQGen::UXeniaEQGen() { ItemType = UEnvQueryItemType_Point::StaticClass(); }

void UXeniaEQGen::GenerateItems(FEnvQueryInstance& QueryInstance) const
{
	APawn* Pawn = Cast<APawn>(QueryInstance.Owner.Get());
	AXeniaRattlerAI* AI = Pawn ? Cast<AXeniaRattlerAI>(Pawn->GetController()) : nullptr;
	UWorld* W = Pawn ? Pawn->GetWorld() : nullptr;
	if (!AI || !W) return;
	AActor* Target = AI->GetTargetActor();
	const FVector Center = (Tactic == EXTactic::Flee || !Target) ? Pawn->GetActorLocation() : Target->GetActorLocation();
	TArray<float> Radii; int32 Angles = 16;
	switch (Tactic)
	{
	case EXTactic::Cover: Radii = { 700.f, 950.f, 1200.f, 1450.f }; break;
	case EXTactic::Flank: Radii = { 450.f, 650.f, 850.f }; break;
	default: Radii = { 900.f, 1400.f, 1900.f }; Angles = 12; break;
	}
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
	const float Phase = FMath::FRand() * 30.f;
	const float Up = XeniaCaves::CaveFactor(W, Center + FVector(0, 0, 60)) > 0.5f ? 220.f : 1500.f;   // under a cave roof: start below it
	for (float R : Radii)
		for (int32 a = 0; a < Angles; ++a)
		{
			const float Ang = FMath::DegreesToRadians(Phase + a * 360.f / Angles);
			FVector P = Center + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, 0);
			FHitResult H;
			FCollisionQueryParams Q(TEXT("XeniaEQ"), false);
			for (TActorIterator<AXeniaCamp> It(W); It; ++It) Q.AddIgnoredActor(*It);   // ground, not the tops of camp rocks
			if (W->LineTraceSingleByChannel(H, P + FVector(0, 0, Up), P - FVector(0, 0, 2500), ECC_WorldStatic, Q)) P = H.ImpactPoint;
			if (FMath::Abs(P.Z - Center.Z) > 450.f) continue;   // no ledges or pits
			FNavLocation NL;
			if (Nav && Nav->ProjectPointToNavigation(P, NL, FVector(120, 120, 200)) && FMath::Abs(NL.Location.Z - P.Z) < 150.f)
				QueryInstance.AddItemData<UEnvQueryItemType_Point>(NL);
		}
}

// ---------------------------------------------------------------- EQS test: tactical score
UXeniaEQTest::UXeniaEQTest()
{
	Cost = EEnvTestCost::High;
	ValidItemType = UEnvQueryItemType_VectorBase::StaticClass();
	SetWorkOnFloatValues(true);
	TestPurpose = EEnvTestPurpose::Score;
}

void UXeniaEQTest::RunTest(FEnvQueryInstance& QueryInstance) const
{
	APawn* Pawn = Cast<APawn>(QueryInstance.Owner.Get());
	AXeniaRattlerAI* AI = Pawn ? Cast<AXeniaRattlerAI>(Pawn->GetController()) : nullptr;
	UWorld* W = Pawn ? Pawn->GetWorld() : nullptr;
	if (!AI || !W) return;
	AActor* Target = AI->GetTargetActor();
	const FVector Me = Pawn->GetActorLocation();
	const FVector T = Target ? Target->GetActorLocation() : Me;
	const FVector Eye = T + FVector(0, 0, 60);
	const FVector Facing = Target ? Target->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
	const FCollisionObjectQueryParams Static(ECC_WorldStatic);
	for (FEnvQueryInstance::ItemIterator It(this, QueryInstance); It; ++It)
	{
		const FVector P = GetItemLocation(QueryInstance, It.GetIndex());
		const bool bHidden = Target && W->LineTraceTestByObjectType(Eye, P + FVector(0, 0, 50), Static);
		const float DT = FVector::Dist2D(P, T), DMe = FVector::Dist2D(P, Me);
		float S = 0.f;
		switch (Tactic)
		{
		case EXTactic::Cover:   // out of sight, at spitting range, not a marathon away
			S = (bHidden ? 1.f : 0.f) + 0.6f * (1.f - FMath::Clamp(FMath::Abs(DT - 1100.f) / 600.f, 0.f, 1.f)) - 0.35f * FMath::Clamp(DMe / 2500.f, 0.f, 1.f);
			break;
		case EXTactic::Flank:   // to the side or behind where the player is looking
		{
			const float Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Facing, (P - T).GetSafeNormal2D()), -1.f, 1.f)));
			S = FMath::Clamp(Ang / 150.f, 0.f, 1.f) + (bHidden ? 0.35f : 0.f) + 0.4f * (1.f - FMath::Clamp(FMath::Abs(DT - 650.f) / 450.f, 0.f, 1.f)) - 0.3f * FMath::Clamp(DMe / 2500.f, 0.f, 1.f);
			break;
		}
		default:                // far from the threat, ideally out of sight
			S = FMath::Clamp(DT / 3000.f, 0.f, 1.f) + (bHidden ? 0.6f : 0.f) + 0.3f * FMath::Clamp(FVector::Dist2D(P, AI->Home) / 2500.f, 0.f, 1.f);
			break;
		}
		It.SetScore(TestPurpose, FilterType, S + 1.f, 0.f, 10.f);
	}
}

// ---------------------------------------------------------------- decorator
bool UXBTDeco_Check::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const
{
	const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	if (!BB) return false;
	switch (Check)
	{
	case EXCheck::HasTarget: return BB->GetValueAsObject(XeniaBB::Target) != nullptr;
	case EXCheck::Fleeing: return BB->GetValueAsBool(XeniaBB::Fleeing);
	case EXCheck::Spitter: return BB->GetValueAsInt(XeniaBB::Kind) == (int32)ERattlerKind::Spitter;
	case EXCheck::Alpha: return BB->GetValueAsInt(XeniaBB::Kind) == (int32)ERattlerKind::Alpha;
	default: return BB->GetValueAsBool(XeniaBB::Flanker);
	}
}

// ---------------------------------------------------------------- task: run EQS, write MovePoint
UXBTTask_Query::UXBTTask_Query() { bCreateNodeInstance = true; NodeName = TEXT("EQS"); }

EBTNodeResult::Type UXBTTask_Query::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AI = OwnerComp.GetAIOwner();
	if (!AI || !AI->GetPawn() || !Query) return EBTNodeResult::Failed;
	Comp = &OwnerComp;
	FEnvQueryRequest Req(Query, AI->GetPawn());
	QueryId = Req.Execute(EEnvQueryRunMode::SingleResult, FQueryFinishedSignature::CreateUObject(this, &UXBTTask_Query::OnDone));
	return QueryId == INDEX_NONE ? EBTNodeResult::Failed : EBTNodeResult::InProgress;
}

EBTNodeResult::Type UXBTTask_Query::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (QueryId != INDEX_NONE)
		if (UEnvQueryManager* M = UEnvQueryManager::GetCurrent(OwnerComp.GetWorld())) M->AbortQuery(QueryId);
	QueryId = INDEX_NONE;
	return EBTNodeResult::Aborted;
}

void UXBTTask_Query::OnDone(TSharedPtr<FEnvQueryResult> Result)
{
	QueryId = INDEX_NONE;
	UBehaviorTreeComponent* C = Comp.Get();
	if (!C) return;
	const bool bOk = Result.IsValid() && Result->IsSuccessful() && Result->Items.Num() > 0;
	if (bOk)
	{
		const FVector P = Result->GetItemAsLocation(0);
		C->GetBlackboardComponent()->SetValueAsVector(XeniaBB::MovePoint, P);
		static int32 LogN = 0;
		if ((LogN++ % 8) == 0 && C->GetAIOwner())
			UE_LOG(LogXeniaAI, Log, TEXT("XeniaAI eqs=%s pawn=%s point=%s"), *NodeName, *GetNameSafe(C->GetAIOwner()->GetPawn()), *P.ToCompactString());
	}
	FinishLatentTask(*C, bOk ? EBTNodeResult::Succeeded : EBTNodeResult::Failed);
}

// ---------------------------------------------------------------- task: move to MovePoint
UXBTTask_Move::UXBTTask_Move() { bCreateNodeInstance = true; bNotifyTick = true; NodeName = TEXT("MoveTo"); }

EBTNodeResult::Type UXBTTask_Move::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AI = OwnerComp.GetAIOwner();
	if (!AI) return EBTNodeResult::Failed;
	T = 0.f;
	const FVector P = OwnerComp.GetBlackboardComponent()->GetValueAsVector(XeniaBB::MovePoint);
	const EPathFollowingRequestResult::Type R = AI->MoveToLocation(P, 90.f, true, true, false, true);
	if (R == EPathFollowingRequestResult::Failed) return EBTNodeResult::Failed;
	return R == EPathFollowingRequestResult::AlreadyAtGoal ? EBTNodeResult::Succeeded : EBTNodeResult::InProgress;
}

EBTNodeResult::Type UXBTTask_Move::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (AAIController* AI = OwnerComp.GetAIOwner()) AI->StopMovement();
	return EBTNodeResult::Aborted;
}

void UXBTTask_Move::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt)
{
	T += Dt;
	AAIController* AI = OwnerComp.GetAIOwner();
	const bool bFleeNow = OwnerComp.GetBlackboardComponent()->GetValueAsBool(XeniaBB::Fleeing);
	if (!AI || (!bFlee && bFleeNow)) { if (AI) AI->StopMovement(); FinishLatentTask(OwnerComp, EBTNodeResult::Failed); return; }
	if (AI->GetMoveStatus() == EPathFollowingStatus::Idle || T > (bFlee ? 6.f : 4.5f)) { AI->StopMovement(); FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded); }
}

// ---------------------------------------------------------------- task: attack (per kind)
UXBTTask_Attack::UXBTTask_Attack() { bCreateNodeInstance = true; bNotifyTick = true; NodeName = TEXT("Attack"); }

EBTNodeResult::Type UXBTTask_Attack::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	T = 0.f; NoLos = 0.f;
	return RattlerOf(OwnerComp) ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}

EBTNodeResult::Type UXBTTask_Attack::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (AAIController* AI = OwnerComp.GetAIOwner()) { AI->StopMovement(); AI->ClearFocus(EAIFocusPriority::Gameplay); }
	return EBTNodeResult::Aborted;
}

void UXBTTask_Attack::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt)
{
	T += Dt;
	AXeniaRattler* R = RattlerOf(OwnerComp);
	AAIController* AI = OwnerComp.GetAIOwner();
	UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AXeniaCharacter* P = Cast<AXeniaCharacter>(BB->GetValueAsObject(XeniaBB::Target));
	auto Done = [&](EBTNodeResult::Type Res) { if (AI) { AI->ClearFocus(EAIFocusPriority::Gameplay); } FinishLatentTask(OwnerComp, Res); };
	if (!R || !AI) { Done(EBTNodeResult::Failed); return; }
	if (BB->GetValueAsBool(XeniaBB::Fleeing)) { AI->StopMovement(); Done(EBTNodeResult::Failed); return; }
	if (!P || P->bDead) { Done(EBTNodeResult::Succeeded); return; }
	const float Dist = FVector::Dist2D(P->GetActorLocation(), R->GetActorLocation());
	switch (R->Kind)
	{
	case ERattlerKind::Spitter:
	{
		// from cover: peek out until there is a line, spit, then the tree finds fresh cover
		if (Dist < 450.f) { R->Pounce(P, Dt); break; }
		AI->SetFocus(P);
		if (R->HasLOS(P))
		{
			NoLos = 0.f;
			AI->StopMovement();
			if (R->SpitCd <= 0.f) R->SpitAt(P, 1);
		}
		else if ((NoLos += Dt) > 0.4f && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
			AI->MoveToActor(P, 700.f, true, true, false, nullptr, true);
		if (T > 4.f) { Done(EBTNodeResult::Succeeded); return; }
		break;
	}
	case ERattlerKind::Alpha:
	{
		if (R->IsSlamming()) break;
		if (Dist < 500.f && R->CanSlam()) { R->StartSlam(); break; }
		if (Dist > 750.f && R->SpitCd <= 0.f && R->CanSpit(P)) { AI->SetFocus(P); R->SpitAt(P, 3); break; }
		R->Pounce(P, Dt);
		if (T > 3.f) { Done(EBTNodeResult::Succeeded); return; }
		break;
	}
	default:
		R->Pounce(P, Dt);
		if (T > 3.5f) { Done(EBTNodeResult::Succeeded); return; }
		break;
	}
}

// ---------------------------------------------------------------- task: wander near home
UXBTTask_Wander::UXBTTask_Wander() { bCreateNodeInstance = true; bNotifyTick = true; NodeName = TEXT("Wander"); }

EBTNodeResult::Type UXBTTask_Wander::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AI = OwnerComp.GetAIOwner();
	if (!AI || !AI->GetPawn()) return EBTNodeResult::Failed;
	T = 0.f; Dur = FMath::FRandRange(2.5f, 5.f);
	const FVector Home = OwnerComp.GetBlackboardComponent()->GetValueAsVector(XeniaBB::Home);
	FNavLocation NL;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(AI->GetWorld());
	if (Nav && Nav->GetRandomReachablePointInRadius(Home, 900.f, NL))
	{
		FVector Go = NL.Location;
		if (Xenia::InSafeZone(Go)) Go = Home;   // v0.19: posted (and any) Rattlers never wander into the spawn safe zone
		AI->MoveToLocation(Go, 80.f);
	}
	return EBTNodeResult::InProgress;
}

EBTNodeResult::Type UXBTTask_Wander::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	if (AAIController* AI = OwnerComp.GetAIOwner()) AI->StopMovement();
	return EBTNodeResult::Aborted;
}

void UXBTTask_Wander::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float Dt)
{
	T += Dt;
	UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	if (BB->GetValueAsObject(XeniaBB::Target) || BB->GetValueAsBool(XeniaBB::Fleeing) || T > Dur)
	{
		if (AAIController* AI = OwnerComp.GetAIOwner()) AI->StopMovement();
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

// ---------------------------------------------------------------- building the tree
UXeniaAIAssets* UXeniaAIAssets::Get()
{
	static UXeniaAIAssets* A = nullptr;
	if (!A)
	{
		A = NewObject<UXeniaAIAssets>(GetTransientPackage(), TEXT("XeniaAIAssets"));
		A->AddToRoot();
		A->Build();
	}
	return A;
}

UEnvQuery* UXeniaAIAssets::MakeQuery(EXTactic T, const TCHAR* Name)
{
	UEnvQuery* Q = NewObject<UEnvQuery>(this, Name);
	UEnvQueryOption* O = NewObject<UEnvQueryOption>(Q);
	UXeniaEQGen* G = NewObject<UXeniaEQGen>(O); G->Tactic = T;
	UXeniaEQTest* Te = NewObject<UXeniaEQTest>(O); Te->Tactic = T;
	O->Generator = G;
	O->Tests.Add(Te);
	Q->GetOptionsMutable().Add(O);
	Keep.Append({ Q, O, G, Te });
	return Q;
}

void UXeniaAIAssets::Build()
{
	Board = NewObject<UBlackboardData>(this, TEXT("XeniaRattlerBB"));
	auto Key = [this](FName N, UBlackboardKeyType* Type) { FBlackboardEntry E; E.EntryName = N; E.KeyType = Type; Board->Keys.Add(E); Keep.Add(Type); };
	UBlackboardKeyType_Object* TargetType = NewObject<UBlackboardKeyType_Object>(Board);
	TargetType->BaseClass = AActor::StaticClass();
	Key(XeniaBB::Target, TargetType);
	Key(XeniaBB::Fleeing, NewObject<UBlackboardKeyType_Bool>(Board));
	Key(XeniaBB::MovePoint, NewObject<UBlackboardKeyType_Vector>(Board));
	Key(XeniaBB::Kind, NewObject<UBlackboardKeyType_Int>(Board));
	Key(XeniaBB::Flanker, NewObject<UBlackboardKeyType_Bool>(Board));
	Key(XeniaBB::Home, NewObject<UBlackboardKeyType_Vector>(Board));
	Board->UpdateKeyIDs();

	UEnvQuery* QCover = MakeQuery(EXTactic::Cover, TEXT("EQS_RattlerCover"));
	UEnvQuery* QFlank = MakeQuery(EXTactic::Flank, TEXT("EQS_RattlerFlank"));
	UEnvQuery* QFlee = MakeQuery(EXTactic::Flee, TEXT("EQS_RattlerFlee"));

	Tree = NewObject<UBehaviorTree>(this, TEXT("BT_Rattler"));
	Tree->BlackboardAsset = Board;
	auto Deco = [this](EXCheck C, const TCHAR* Name) { UXBTDeco_Check* D = NewObject<UXBTDeco_Check>(Tree); D->Check = C; D->NodeName = Name; Keep.Add(D); return D; };
	auto Add = [](UBTCompositeNode* Parent, UBTNode* Child, UBTDecorator* D = nullptr)
	{
		FBTCompositeChild C;
		if (UBTCompositeNode* Comp = Cast<UBTCompositeNode>(Child)) C.ChildComposite = Comp; else C.ChildTask = Cast<UBTTaskNode>(Child);
		if (D) C.Decorators.Add(D);
		Parent->Children.Add(C);
	};
	auto Query = [this](UEnvQuery* Q, const TCHAR* Name) { UXBTTask_Query* T = NewObject<UXBTTask_Query>(Tree); T->Query = Q; T->NodeName = Name; Keep.Add(T); return T; };
	auto Move = [this](bool bFlee) { UXBTTask_Move* T = NewObject<UXBTTask_Move>(Tree); T->bFlee = bFlee; Keep.Add(T); return T; };
	auto Attack = [this]() { UXBTTask_Attack* T = NewObject<UXBTTask_Attack>(Tree); Keep.Add(T); return T; };
	auto Sel = [this](const TCHAR* Name) { UBTComposite_Selector* S = NewObject<UBTComposite_Selector>(Tree); S->NodeName = Name; Keep.Add(S); return S; };
	auto Seq = [this](const TCHAR* Name) { UBTComposite_Sequence* S = NewObject<UBTComposite_Sequence>(Tree); S->NodeName = Name; Keep.Add(S); return S; };

	UBTComposite_Selector* Root = Sel(TEXT("Root"));
	Tree->RootNode = Root;

	UBTComposite_Sequence* FleeSeq = Seq(TEXT("Flee"));
	Add(FleeSeq, Query(QFlee, TEXT("flee")));
	Add(FleeSeq, Move(true));
	Add(Root, FleeSeq, Deco(EXCheck::Fleeing, TEXT("Fleeing?")));

	UBTComposite_Selector* Combat = Sel(TEXT("Combat"));
	Add(Combat, Attack(), Deco(EXCheck::Alpha, TEXT("Alpha?")));
	UBTComposite_Sequence* CoverSeq = Seq(TEXT("Cover and spit"));
	Add(CoverSeq, Query(QCover, TEXT("cover")));
	Add(CoverSeq, Move(false));
	Add(CoverSeq, Attack());
	Add(Combat, CoverSeq, Deco(EXCheck::Spitter, TEXT("Spitter?")));
	UBTComposite_Sequence* FlankSeq = Seq(TEXT("Flank and pounce"));
	Add(FlankSeq, Query(QFlank, TEXT("flank")));
	Add(FlankSeq, Move(false));
	Add(FlankSeq, Attack());
	Add(Combat, FlankSeq, Deco(EXCheck::Flanker, TEXT("Flanker?")));
	Add(Combat, Attack());
	Add(Root, Combat, Deco(EXCheck::HasTarget, TEXT("Target?")));

	UXBTTask_Wander* Wander = NewObject<UXBTTask_Wander>(Tree); Keep.Add(Wander);
	Add(Root, Wander);
	UE_LOG(LogXeniaAI, Log, TEXT("XeniaAI tree built: keys=%d queries=3"), Board->Keys.Num());
}

// ---------------------------------------------------------------- controller
AXeniaRattlerAI::AXeniaRattlerAI()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;
}

void AXeniaRattlerAI::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Home = InPawn->GetActorLocation();
	UXeniaAIAssets* A = UXeniaAIAssets::Get();
	RunBehaviorTree(A->Tree);
	if (Blackboard)
	{
		Blackboard->SetValueAsVector(XeniaBB::Home, Home);
		if (AXeniaRattler* R = Cast<AXeniaRattler>(InPawn)) Blackboard->SetValueAsInt(XeniaBB::Kind, (int32)R->Kind);
	}
}

AActor* AXeniaRattlerAI::GetTargetActor() const { return Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(XeniaBB::Target)) : nullptr; }

void AXeniaRattlerAI::OnHurt(AXeniaCharacter* By)
{
	if (By) { Forced = By; ForcedT = 8.f; }
}

void AXeniaRattlerAI::Alert(AActor* Toward)
{
	if (Toward) { Forced = Toward; ForcedT = 10.f; }
	if (AXeniaRattler* R = Cast<AXeniaRattler>(GetPawn())) R->bAggro = true;
}

void AXeniaRattlerAI::Investigate(const FVector& At)
{
	SearchAt = At; SearchT = 14.f;
	if (AXeniaRattler* R = Cast<AXeniaRattler>(GetPawn())) R->bAggro = true;
	UE_LOG(LogXeniaAI, Log, TEXT("XeniaAI investigate pawn=%s at=%s"), *GetNameSafe(GetPawn()), *At.ToCompactString());
}

void AXeniaRattlerAI::Flee(float Seconds)
{
	FleeT = Seconds;
	UE_LOG(LogXeniaAI, Log, TEXT("XeniaAI flee pawn=%s secs=%.1f"), *GetNameSafe(GetPawn()), Seconds);
}

void AXeniaRattlerAI::SetFlanker(bool b) { if (Blackboard) Blackboard->SetValueAsBool(XeniaBB::Flanker, b); }

void AXeniaRattlerAI::Tick(float Dt)
{
	Super::Tick(Dt);
	AXeniaRattler* R = Cast<AXeniaRattler>(GetPawn());
	if (!R || !Blackboard) return;
	// morale: fleeing is a timed state set by the camp director when the Alpha dies
	if (FleeT > 0.f) FleeT -= Dt;
	const bool bFlee = FleeT > 0.f;
	if (bFlee != bFleeSet)
	{
		bFleeSet = bFlee;
		Blackboard->SetValueAsBool(XeniaBB::Fleeing, bFlee);
		R->SetFleeing(bFlee);
		if (!bFlee) { R->bAggro = true; }   // the panic wears off and they come back angry
	}
	Blackboard->SetValueAsInt(XeniaBB::Kind, (int32)R->Kind);

	ScanT -= Dt; ForcedT -= Dt; SearchT -= Dt;
	if (SearchT > 0.f && !GetTargetActor() && !bFlee)
	{
		if (BrainComponent && !bSearching) { BrainComponent->PauseLogic(TEXT("search")); bSearching = true; }
		MoveToLocation(SearchAt, 180.f);
	}
	else if (bSearching)
	{
		bSearching = false;
		if (BrainComponent) BrainComponent->ResumeLogic(TEXT("search"));
	}
	if (ScanT > 0.f) return;
	ScanT = 0.25f;
	AXeniaCharacter* Best = nullptr;
	float Dist = 0.f;
	if (ForcedT > 0.f && Forced.IsValid())
	{
		AXeniaCharacter* F = Cast<AXeniaCharacter>(Forced.Get());
		if (F && !F->bDead) { Best = F; Dist = FVector::Dist2D(F->GetActorLocation(), R->GetActorLocation()); }
	}
	if (!Best)
	{
		const bool bCamp = R->CampIndex >= 0;
		const bool bPosted = R->IsPosted();
		const float Hold = (bPosted && R->Site.IsValid()) ? R->Site->Radius() : (bCamp ? 2300.f : 3200.f);
		const float Range = R->bRaid ? (AXeniaRattler::bRaidIgnorePlayers ? 1.f : 1500.f) : (R->bAggro ? 6000.f : Hold);
		Best = R->PickTarget(Dist, Range);
	}
	if (R->bRaid)
	{
		const bool bSiege = Best == nullptr;
		if (bSiege != R->bSieging)
		{
			R->bSieging = bSiege;
			if (BrainComponent) { if (bSiege) { BrainComponent->PauseLogic(TEXT("siege")); StopMovement(); } else BrainComponent->ResumeLogic(TEXT("siege")); }
		}
	}
	// camp members are leashed to home unless something hurt them
	const FVector LeashAt = (R->IsPosted() && R->Site.IsValid()) ? R->Site->GetActorLocation() : Home;
	if (Best && (R->CampIndex >= 0 || R->IsPosted()) && FVector::Dist2D(Best->GetActorLocation(), LeashAt) > 6500.f) Best = nullptr;
	if (Best && R->IsPosted() && Xenia::InSafeZone(Best->GetActorLocation())) Best = nullptr;

	Blackboard->SetValueAsObject(XeniaBB::Target, Best);
	R->bChasing = Best != nullptr;
	if (!Best) R->bAggro = false;
}
