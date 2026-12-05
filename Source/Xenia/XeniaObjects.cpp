#include "XeniaObjects.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaSave.h"
#include "XeniaPhysics.h"
#include "XeniaVoxels.h"
#include "XeniaFX.h"
#include "XeniaAssetHub.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/DateTime.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaObj, Log, All);

namespace
{
	// name, hp per m3, min, max, ore tier, damage per unit mined, gun multiplier, regrow seconds, chunk material, chunks
	const XeniaObj::FKindInfo GKinds[XeniaObj::NumKinds] = {
		{ TEXT("Rock"),     40.f,  150.f,   6000.f, 0, 50.f, 0.5f, 2700.f, AXeniaVoxelField::Stone, 4 },
		{ TEXT("Bluff"),    25.f, 8000.f, 250000.f, 0, 60.f, 0.3f, 7200.f, AXeniaVoxelField::Stone, 4 },
		{ TEXT("Emberbrush"), 90.f,  40.f,    260.f, 2, 35.f, 1.0f,  600.f, 0, 0 },
		{ TEXT("Spindle tree"), 70.f, 120.f,  900.f, 2, 45.f, 0.6f,  900.f, 0, 0 },
		{ TEXT("Glass reed"), 140.f,  60.f,   420.f, 3, 60.f, 0.8f,  900.f, AXeniaVoxelField::Voidstone, 2 },
		{ TEXT("Stone wall"), 110.f, 120.f,  5000.f, 0, 60.f, 0.5f, 1800.f, AXeniaVoxelField::Stone, 3 },
		{ TEXT("Tin"),      260.f,  80.f,   2500.f, 1, 60.f, 0.6f, 1800.f, AXeniaVoxelField::Cobaltine, 2 },
		{ TEXT("Crystal trim"), 300.f, 40.f,  800.f, 3, 80.f, 0.8f, 1800.f, AXeniaVoxelField::Voidstone, 1 },
	};
	int64 NowUtc() { return FDateTime::UtcNow().ToUnixTimestamp(); }
	FLinearColor KindColor(uint8 K)
	{
		switch (K)
		{
		case XeniaObj::K_Plant: case XeniaObj::K_Tree: return FLinearColor(0.95f, 0.45f, 0.12f);
		case XeniaObj::K_Crystal: case XeniaObj::K_Trim: return FLinearColor(0.3f, 0.9f, 1.f);
		case XeniaObj::K_Metal: return FLinearColor(0.6f, 0.62f, 0.66f);
		default: return FLinearColor(0.55f, 0.45f, 0.36f);
		}
	}
}

const XeniaObj::FKindInfo& XeniaObj::Info(int32 K) { return GKinds[FMath::Clamp(K, 0, (int32)NumKinds - 1)]; }

uint8 XeniaObj::KindForIsmName(const FString& N)
{
	if (N.Contains(TEXT("Glow")) || N.Contains(TEXT("Trim"))) return K_Trim;
	if (N.Contains(TEXT("Tin")) || N.Contains(TEXT("Metal"))) return K_Metal;
	return K_Stone;
}

void XeniaObj::Register(UInstancedStaticMeshComponent* C, uint8 Kind, const FString& StableName)
{
	if (UXeniaObjects* O = C ? UXeniaObjects::Get(C) : nullptr) O->Register(C, Kind, StableName);
}

bool XeniaObj::Damage(const FHitResult& Hit, float Amount, AXeniaCharacter* By, bool bTool)
{
	UInstancedStaticMeshComponent* C = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	if (!C || Hit.Item == INDEX_NONE) return false;
	UXeniaObjects* O = UXeniaObjects::Get(C);
	return O && O->Damage(C, Hit.Item, Amount, By, bTool, Hit.ImpactPoint, Hit.ImpactNormal);
}

int32 XeniaObj::Radial(UWorld* W, const FVector& At, float Radius, float Amount, AXeniaCharacter* By)
{
	UXeniaObjects* O = W ? W->GetSubsystem<UXeniaObjects>() : nullptr;
	return O ? O->Radial(At, Radius, Amount, By) : 0;
}

FString XeniaObj::Describe(const FHitResult& Hit)
{
	UInstancedStaticMeshComponent* C = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	UXeniaObjects* O = C ? UXeniaObjects::Get(C) : nullptr;
	return (O && Hit.Item != INDEX_NONE) ? O->Describe(C, Hit.Item) : FString();
}

// ---------------------------------------------------------------- replication callbacks: just note that something changed
void FXeniaObjDelta::PreReplicatedRemove(const FXeniaObjDeltas& A) { ++A.ClientSerial; }
void FXeniaObjDelta::PostReplicatedAdd(const FXeniaObjDeltas& A) { ++A.ClientSerial; }
void FXeniaObjDelta::PostReplicatedChange(const FXeniaObjDeltas& A) { ++A.ClientSerial; }

UXeniaObjects* UXeniaObjects::Get(const UObject* Ctx)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UXeniaObjects>() : nullptr;
}

bool UXeniaObjects::Authority() const { return GetWorld() && GetWorld()->GetNetMode() != NM_Client; }

FXeniaObjDeltas* UXeniaObjects::Deltas() const
{
	AXeniaGameState* GS = GetWorld() ? GetWorld()->GetGameState<AXeniaGameState>() : nullptr;
	return GS ? &GS->ObjDeltas : nullptr;
}

void UXeniaObjects::OnWorldBeginPlay(UWorld& W)
{
	Super::OnWorldBeginPlay(W);
	JoinT = W.GetTimeSeconds();
	if (!Authority() || bLoaded) return;
	bLoaded = true;
	if (!W.GetGameState<AXeniaGameState>()) return;
	const UXeniaSave* Sv = UXeniaSave::Get();
	if (!Sv) return;
	const int64 Now = NowUtc();
	int32 N = 0;
	for (const FXeniaObjSave& R : Sv->WorldObjects)
	{
		if (R.RegrowUtc <= Now) continue;   // it grew back while the server was down
		FState St; St.Hp = R.Hp; St.bGone = R.bGone; St.RegrowUtc = R.RegrowUtc;
		State.Add(Key(R.Set, R.Index), St);
		Publish(R.Set, R.Index, St);
		if (St.bGone) Pending.Add(Key(R.Set, R.Index), true);
		++N;
	}
	UE_LOG(LogXeniaObj, Log, TEXT("XeniaObjects loaded=%d (of %d saved)"), N, Sv->WorldObjects.Num());
}

void UXeniaObjects::Register(UInstancedStaticMeshComponent* C, uint8 Kind, const FString& StableName)
{
	if (!C) return;
	const int32 Id = (int32)GetTypeHash(StableName);
	if (FSet* Old = Sets.Find(Id))
	{
		if (Old->C.Get() == C) return;
		UE_LOG(LogXeniaObj, Warning, TEXT("XeniaObjects set name clash %s"), *StableName);
	}
	FSet S; S.C = C; S.Kind = Kind; S.Name = StableName;
	Sets.Add(Id, S);
	CompToSet.Add(C, Id);
	C->ComponentTags.AddUnique(TEXT("XeniaObj"));
	// a streamed set (a plant tile) can come back: hide again what is already gone in it
	if (Authority()) { for (const auto& P : State) if ((int32)(P.Key >> 32) == Id && P.Value.bGone) Pending.Add(P.Key, true); }
	else if (const FXeniaObjDeltas* D = Deltas()) { for (const FXeniaObjDelta& It : D->Items) if (It.Set == Id && It.bGone) Pending.Add(Key(Id, It.Index), true); }
}

void UXeniaObjects::Unregister(UInstancedStaticMeshComponent* C)
{
	const int32 Id = SetOf(C);
	if (Id == INDEX_NONE) return;
	Sets.Remove(Id);
	CompToSet.Remove(C);
}

void UXeniaObjects::Link(UInstancedStaticMeshComponent* Main, UInstancedStaticMeshComponent* Extra)
{
	if (FSet* S = Sets.Find(SetOf(Main))) if (Extra) S->Extra.AddUnique(Extra);
}

int32 UXeniaObjects::SetOf(const UInstancedStaticMeshComponent* C) const
{
	const int32* F = CompToSet.Find(C);
	return F ? *F : INDEX_NONE;
}

int32 UXeniaObjects::KindOf(const UInstancedStaticMeshComponent* C) const
{
	const FSet* S = Sets.Find(SetOf(C));
	return S ? (int32)S->Kind : -1;
}

int32 UXeniaObjects::NumInstances() const
{
	int32 N = 0;
	for (const auto& P : Sets) if (const UInstancedStaticMeshComponent* C = P.Value.C.Get()) N += C->GetInstanceCount();
	return N;
}

int32 UXeniaObjects::NumGone() const
{
	int32 N = 0;
	for (const auto& P : State) N += P.Value.bGone ? 1 : 0;
	return N;
}

bool UXeniaObjects::IsGone(UInstancedStaticMeshComponent* C, int32 Index) const
{
	const int32 Set = SetOf(C);
	const FSet* S = Sets.Find(Set);
	return S && S->Orig.Contains(Index);
}

float UXeniaObjects::HpOf(UInstancedStaticMeshComponent* C, int32 Index) const
{
	const int32 Set = SetOf(C);
	const FSet* S = Sets.Find(Set);
	if (!S) return -1.f;
	if (const FState* St = State.Find(Key(Set, Index))) return St->Hp;
	return MaxHpFor(*S, Index);
}

UInstancedStaticMeshComponent* UXeniaObjects::FindSet(uint8 Kind, int32 MinInstances) const
{
	UInstancedStaticMeshComponent* Best = nullptr; int32 BestN = 0;
	for (const auto& P : Sets)
		if (UInstancedStaticMeshComponent* C = P.Value.C.Get())
			if (P.Value.Kind == Kind && C->GetInstanceCount() >= MinInstances && C->GetInstanceCount() > BestN) { Best = C; BestN = C->GetInstanceCount(); }
	return Best;
}

float UXeniaObjects::MaxHpFor(const FSet& S, int32 Index) const
{
	const XeniaObj::FKindInfo& K = XeniaObj::Info(S.Kind);
	const UInstancedStaticMeshComponent* C = S.C.Get();
	if (!C) return K.MinHp;
	FTransform T;
	if (const FTransform* O = S.Orig.Find(Index)) T = *O; else C->GetInstanceTransform(Index, T, true);
	const FVector Ext = C->GetStaticMesh() ? FVector(C->GetStaticMesh()->GetBounds().BoxExtent) * 2.f : FVector(100.f);
	const FVector Size = Ext * T.GetScale3D().GetAbs();
	const float M3 = Size.X * Size.Y * Size.Z / 1e6f;
	return FMath::Clamp(K.HpPerM3 * M3, K.MinHp, K.MaxHp);
}

void UXeniaObjects::Publish(int32 Set, int32 Index, const FState& St)
{
	FXeniaObjDeltas* D = Deltas();
	if (!D) return;
	const uint64 K = Key(Set, Index);
	const uint8 P = St.bGone ? 0 : (uint8)FMath::Clamp(FMath::RoundToInt(100.f * St.Hp / FMath::Max(1.f, St.MaxHp > 0.f ? St.MaxHp : St.Hp)), 1, 100);
	if (const int32* I = ItemOf.Find(K))
	{
		FXeniaObjDelta& It = D->Items[*I];
		if (It.HpPct == P && It.bGone == St.bGone) return;
		It.HpPct = P; It.bGone = St.bGone;
		D->MarkItemDirty(It);
		return;
	}
	FXeniaObjDelta It; It.Set = Set; It.Index = Index; It.HpPct = P; It.bGone = St.bGone;
	const int32 I = D->Items.Add(It);
	ItemOf.Add(K, I);
	D->MarkItemDirty(D->Items[I]);
}

void UXeniaObjects::Unpublish(int32 Set, int32 Index)
{
	FXeniaObjDeltas* D = Deltas();
	const uint64 K = Key(Set, Index);
	const int32* I = ItemOf.Find(K);
	if (!D || !I) return;
	const int32 At = *I;
	ItemOf.Remove(K);
	const int32 Last = D->Items.Num() - 1;
	if (At != Last) { const FXeniaObjDelta& M = D->Items[Last]; ItemOf.Add(Key(M.Set, M.Index), At); }
	D->Items.RemoveAtSwap(At);
	D->MarkArrayDirty();
}

bool UXeniaObjects::ApplyVisual(int32 Set, int32 Index, bool bGone, bool bFx)
{
	FSet* S = Sets.Find(Set);
	UInstancedStaticMeshComponent* C = S ? S->C.Get() : nullptr;
	if (!C || Index < 0 || Index >= C->GetInstanceCount()) return false;
	if (bGone)
	{
		if (S->Orig.Contains(Index)) return true;
		FTransform T; C->GetInstanceTransform(Index, T, false);
		S->Orig.Add(Index, T);
		if (bFx && GetWorld()->GetNetMode() != NM_DedicatedServer)
		{
			FTransform Wt; C->GetInstanceTransform(Index, Wt, true);
			const float R = FMath::Clamp(Wt.GetScale3D().GetAbsMax() * 40.f, 60.f, 400.f);
			AXeniaFX::Burst(GetWorld(), Wt.GetLocation() + FVector(0, 0, R * 0.4f), KindColor(S->Kind), R, 0.6f, 10);
			if (AXeniaAssetHub* Hub = AXeniaAssetHub::Get(C)) AXeniaAssetHub::Play(C, Hub->OreCrack, Wt.GetLocation(), 0.8f);
		}
		const FTransform Hidden(FQuat::Identity, T.GetLocation() - FVector(0, 0, 200000.f), FVector(0.001f));
		C->UpdateInstanceTransform(Index, Hidden, false, true, true);
		TArray<FTransform>& XO = S->ExtraOrig.FindOrAdd(Index); XO.Reset();
		for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& E : S->Extra)
		{
			FTransform XT = FTransform::Identity;
			if (UInstancedStaticMeshComponent* X = E.Get()) if (Index < X->GetInstanceCount())
			{ X->GetInstanceTransform(Index, XT, false); X->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, XT.GetLocation() - FVector(0, 0, 200000.f), FVector(0.001f)), false, true, true); }
			XO.Add(XT);
		}
	}
	else
	{
		const FTransform* T = S->Orig.Find(Index);
		if (!T) return true;
		C->UpdateInstanceTransform(Index, *T, false, true, true);
		S->Orig.Remove(Index);
		if (const TArray<FTransform>* XO = S->ExtraOrig.Find(Index))
			for (int32 e = 0; e < S->Extra.Num() && e < XO->Num(); ++e)
				if (UInstancedStaticMeshComponent* X = S->Extra[e].Get()) if (Index < X->GetInstanceCount()) X->UpdateInstanceTransform(Index, (*XO)[e], false, true, true);
		S->ExtraOrig.Remove(Index);
	}
	return true;
}

void UXeniaObjects::Break(FSet& S, int32 Set, int32 Index, AXeniaCharacter* By, const FVector& Normal)
{
	const XeniaObj::FKindInfo& K = XeniaObj::Info(S.Kind);
	UInstancedStaticMeshComponent* C = S.C.Get();
	const FTransform* T = S.Orig.Find(Index);
	if (!C || !T) return;
	const FTransform Wt = *T * C->GetComponentTransform();
	const FVector At = Wt.GetLocation();
	if (K.ChunkMat && K.Chunks > 0)
	{
		const float MaxHp = MaxHpFor(S, Index);
		const int32 N = FMath::Clamp(FMath::RoundToInt(MaxHp / 250.f), 1, K.Chunks);
		const float R = FMath::Clamp(Wt.GetScale3D().GetAbsMax() * 30.f, 30.f, 300.f);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Off = FMath::VRand() * R * 0.5f + FVector(0, 0, R * 0.6f);
			const FVector Imp = Normal * 250.f + FMath::VRand() * 220.f + FVector(0, 0, 260.f);
			if (AXeniaDebris* D = AXeniaDebris::SpawnChunk(GetWorld(), At + Off, K.ChunkMat, Imp)) D->MakePickupMat(XeniaMatter::FromObjectKind(S.Kind));
		}
	}
	else if (By) GiveMatter(By, S.Kind, 2);   // plants and trees: the last armful comes with the harvest
	UE_LOG(LogXeniaObj, Log, TEXT("XeniaObjects broke %s set=%s idx=%d by=%s at=%s"), K.Name, *S.Name, Index, By ? *By->DisplayName() : TEXT("-"), *At.ToCompactString());
}

bool UXeniaObjects::Damage(UInstancedStaticMeshComponent* C, int32 Index, float Amount, AXeniaCharacter* By, bool bTool, const FVector& At, const FVector& Normal)
{
	const int32 Set = SetOf(C);
	FSet* S = Sets.Find(Set);
	if (!S) return false;
	if (!Authority() || Index < 0 || Index >= C->GetInstanceCount() || Amount <= 0.f) return true;
	const XeniaObj::FKindInfo& K = XeniaObj::Info(S->Kind);
	const uint64 Ky = Key(Set, Index);
	FState* St = State.Find(Ky);
	if (!St)
	{
		FState N; N.MaxHp = MaxHpFor(*S, Index); N.Hp = N.MaxHp; N.RegrowUtc = NowUtc() + (int64)K.RegrowSec;
		St = &State.Add(Ky, N);
	}
	if (St->MaxHp <= 0.f) { St->MaxHp = MaxHpFor(*S, Index); St->Hp = FMath::Min(St->Hp, St->MaxHp); }
	if (St->bGone) return true;
	// Step 3: a tool only breaks what it is hard enough for (bare hands pull plants and branches; rock needs a Plasma Tool, harder rock a higher Mk)
	if (bTool && By && XeniaMatter::ToolTier(XeniaMatter::FromObjectKind(S->Kind)) > By->Tool().Tier) return true;
	const float A = FMath::Min(Amount * (bTool ? 1.f : K.GunMul), St->Hp);   // overkill yields nothing extra
	St->Hp -= A;
	if (bTool && By)
	{
		St->Bank += A;
		const int32 Gain = FMath::FloorToInt(St->Bank / K.YieldEvery);
		if (Gain > 0) { St->Bank -= Gain * K.YieldEvery; GiveMatter(By, S->Kind, Gain); }
	}
	if (St->Hp <= 0.f)
	{
		St->Hp = 0.f; St->bGone = true; St->RegrowUtc = NowUtc() + (int64)K.RegrowSec;
		ApplyVisual(Set, Index, true, true);
		Break(*S, Set, Index, By, Normal);
		St = State.Find(Ky);
	}
	if (St) Publish(Set, Index, *St);
	bSaveDirty = true;
	return true;
}

int32 UXeniaObjects::Radial(const FVector& At, float Radius, float Amount, AXeniaCharacter* By)
{
	if (!Authority() || Radius <= 0.f) return 0;
	int32 N = 0;
	TArray<TPair<UInstancedStaticMeshComponent*, int32>> Hits;
	for (const auto& P : Sets)
	{
		UInstancedStaticMeshComponent* C = P.Value.C.Get();
		if (!C || C->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		// no component-bounds prefilter: kit bounds can be stale right after building; a few thousand distance checks per blast is cheap
		// own per-instance sphere test: the engine helper misses large or freshly-moved kit instances
		const float MeshR = C->GetStaticMesh() ? C->GetStaticMesh()->GetBounds().SphereRadius : 50.f;
		const int32 Num = C->GetInstanceCount();
		for (int32 I = 0; I < Num; ++I)
		{
			FTransform T; C->GetInstanceTransform(I, T, true);
			const float R = MeshR * T.GetScale3D().GetAbsMax() + Radius;
			if (FVector::DistSquared(T.GetLocation(), At) <= R * R) Hits.Add({ C, I });
		}
	}
	for (const auto& H : Hits)
	{
		FTransform T; H.Key->GetInstanceTransform(H.Value, T, true);
		const float D = FVector::Dist(T.GetLocation(), At);
		const float Fall = FMath::Clamp(1.f - 0.6f * D / Radius, 0.4f, 1.f);
		if (Damage(H.Key, H.Value, Amount * Fall, By, false, T.GetLocation(), (T.GetLocation() - At).GetSafeNormal())) ++N;
	}
	return N;
}

FString UXeniaObjects::Describe(UInstancedStaticMeshComponent* C, int32 Index) const
{
	const int32 Set = SetOf(C);
	const FSet* S = Sets.Find(Set);
	if (!S) return FString();
	int32 P = 100;
	if (const FState* St = State.Find(Key(Set, Index))) P = St->bGone ? 0 : FMath::Clamp(FMath::RoundToInt(100.f * St->Hp / FMath::Max(1.f, St->MaxHp)), 1, 100);
	else if (const uint8* Q = Pct.Find(Key(Set, Index))) P = *Q;
	return FString::Printf(TEXT("%s  %d%%"), XeniaObj::Info(S->Kind).Name, P);
}

void UXeniaObjects::Restore(int32 Set, int32 Index)
{
	State.Remove(Key(Set, Index));
	Pending.Remove(Key(Set, Index));
	ApplyVisual(Set, Index, false, false);
	Unpublish(Set, Index);
	bSaveDirty = true;
}

void UXeniaObjects::ForceRegrowAll()
{
	for (auto& P : State) P.Value.RegrowUtc = 0;
	RegrowT = 0.f; bForceRegrow = true;
}

void UXeniaObjects::SaveNow()
{
	bSaveDirty = false;
	UXeniaSave* Sv = UXeniaSave::Get();
	if (!Sv) return;
	Sv->WorldObjects.Reset(State.Num());
	for (const auto& P : State)
	{
		FXeniaObjSave R; R.Set = (int32)(P.Key >> 32); R.Index = (int32)(P.Key & 0xffffffffu);
		R.Hp = P.Value.Hp; R.bGone = P.Value.bGone; R.RegrowUtc = P.Value.RegrowUtc;
		Sv->WorldObjects.Add(R);
	}
	UXeniaSave::MarkDirty();
}

void UXeniaObjects::Tick(float Dt)
{
	TickFire(Dt);
	UWorld* W = GetWorld();
	if (!W || !W->HasBegunPlay()) return;
	// visuals that could not be applied yet (the component or its instances were built later)
	if (Pending.Num())
	{
		for (auto It = Pending.CreateIterator(); It; ++It)
			if (ApplyVisual((int32)(It.Key() >> 32), (int32)(It.Key() & 0xffffffffu), It.Value(), false)) It.RemoveCurrent();
	}
	if (!Authority())
	{
		// clients: bring the instances in line with the server's deltas when they change
		const FXeniaObjDeltas* D = Deltas();
		if (!D || D->ClientSerial == LastSerial) return;
		LastSerial = D->ClientSerial;
		const bool bFx = W->GetTimeSeconds() > JoinT + 8.f;
		TSet<uint64> GoneNow;
		Pct.Reset();
		for (const FXeniaObjDelta& It : D->Items)
		{
			const uint64 K = Key(It.Set, It.Index);
			Pct.Add(K, It.HpPct);
			if (!It.bGone) continue;
			GoneNow.Add(K);
			if (!ApplyVisual(It.Set, It.Index, true, bFx)) Pending.Add(K, true);
		}
		for (auto& P : Sets)
		{
			TArray<int32> Back;
			for (const auto& O : P.Value.Orig) if (!GoneNow.Contains(Key(P.Key, O.Key))) Back.Add(O.Key);
			for (int32 I : Back) ApplyVisual(P.Key, I, false, false);
		}
		for (auto It = Pending.CreateIterator(); It; ++It) if (It.Value() && !GoneNow.Contains(It.Key())) It.RemoveCurrent();
		return;
	}
	// server: regrowth and restock, never on top of someone
	RegrowT -= Dt;
	if (RegrowT <= 0.f && State.Num())
	{
		RegrowT = 2.f;
		const int64 Now = NowUtc();
		TArray<FVector> People;
		if (!bForceRegrow) for (TActorIterator<AXeniaCharacter> It(W); It; ++It) if (!It->bDead) People.Add(It->GetActorLocation());
		bForceRegrow = false;
		TArray<uint64> Due;
		for (const auto& P : State) if (P.Value.RegrowUtc <= Now) Due.Add(P.Key);
		for (uint64 K : Due)
		{
			const int32 Set = (int32)(K >> 32), Index = (int32)(K & 0xffffffffu);
			FSet* S = Sets.Find(Set);
			UInstancedStaticMeshComponent* C = S ? S->C.Get() : nullptr;
			bool bBlocked = false;
			if (C && S->Orig.Contains(Index))
			{
				const FTransform Wt = S->Orig[Index] * C->GetComponentTransform();
				const float R = FMath::Clamp(Wt.GetScale3D().GetAbsMax() * 60.f, 200.f, 1500.f) + 300.f;
				for (const FVector& L : People) if (FVector::DistSquared(L, Wt.GetLocation()) < R * R) { bBlocked = true; break; }
			}
			if (!bBlocked) Restore(Set, Index);
		}
	}
	SaveT -= Dt;
	if (bSaveDirty && SaveT <= 0.f) { SaveT = 5.f; SaveNow(); }
}
