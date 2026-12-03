#include "XeniaObjects.h"
#include "XeniaMatter.h"
#include "XeniaVoxels.h"
#include "XeniaCharacter.h"
#include "XeniaItems.h"
#include "XeniaPhysics.h"
#include "Engine/World.h"
#include "Components/InstancedStaticMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaObjM, Log, All);

int32 UXeniaObjects::IgniteAt(const FVector& At, float Radius)
{
	if (Radius <= 0.f) return 0;
	int32 N = 0;
	const float R2 = Radius * Radius;
	for (const auto& P : Sets)
	{
		UInstancedStaticMeshComponent* C = P.Value.C.Get();
		if (!C) continue;
		if (!XeniaMatter::IsFlammable(XeniaMatter::FromObjectKind(P.Value.Kind))) continue;
		const int32 Num = C->GetInstanceCount();
		for (int32 I = 0; I < Num; ++I)
		{
			if (IsGone(C, I)) continue;
			FTransform T; C->GetInstanceTransform(I, T, true);
			if (FVector::DistSquared(T.GetLocation(), At) > R2) continue;
			const uint64 Ky = Key(P.Key, I);
			if (!BurningObj.Contains(Ky)) { BurningObj.Add(Ky, 0.f); ++N; }
		}
	}
	return N;
}

int32 UXeniaObjects::DouseAt(const FVector& At, float Radius)
{
	int32 N = 0;
	const float R2 = Radius * Radius;
	TArray<uint64> Keys;
	BurningObj.GetKeys(Keys);
	for (uint64 Ky : Keys)
	{
		const int32 Set = int32(Ky >> 32), I = int32(Ky & 0xffffffffu);
		const FSet* S = Sets.Find(Set);
		UInstancedStaticMeshComponent* C = S ? S->C.Get() : nullptr;
		if (!C) { BurningObj.Remove(Ky); ++N; continue; }
		FTransform T; C->GetInstanceTransform(I, T, true);
		if (FVector::DistSquared(T.GetLocation(), At) <= R2) { BurningObj.Remove(Ky); ++N; }
	}
	return N;
}

int32 UXeniaObjects::NumBurning() const { return BurningObj.Num(); }

void UXeniaObjects::BurningPoints(TArray<FVector>& Out) const
{
	for (const auto& B : BurningObj)
	{
		const int32 Set = int32(B.Key >> 32), I = int32(B.Key & 0xffffffffu);
		const FSet* S = Sets.Find(Set);
		const UInstancedStaticMeshComponent* C = S ? S->C.Get() : nullptr;
		if (!C || I >= C->GetInstanceCount()) continue;
		FTransform T; C->GetInstanceTransform(I, T, true);
		Out.Add(T.GetLocation() + FVector(0, 0, 60.f));
	}
}

void UXeniaObjects::TickFire(float Dt)
{
	if (BurningObj.Num() == 0) return;
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	TArray<uint64> Keys;
	BurningObj.GetKeys(Keys);
	TArray<uint64> Dead;
	TArray<FVector> SpreadAt;
	for (uint64 Ky : Keys)
	{
		const int32 Set = int32(Ky >> 32), I = int32(Ky & 0xffffffffu);
		FSet* S = Sets.Find(Set);
		UInstancedStaticMeshComponent* C = S ? S->C.Get() : nullptr;
		if (!C || IsGone(C, I) || !XeniaMatter::IsFlammable(XeniaMatter::FromObjectKind(S->Kind))) { Dead.Add(Ky); continue; }
		FTransform T; C->GetInstanceTransform(I, T, true);
		const FVector At = T.GetLocation();
		float& Life = BurningObj[Ky];
		Life += Dt;
		SpreadAt.Add(At);
		const uint8 Mat = XeniaMatter::FromObjectKind(S->Kind);
		if (Life >= XeniaMatter::Info(Mat).BurnSec && Authority())
		{
			Damage(C, I, 1e6f, nullptr, true, At, FVector(0, 0, 1));
			Dead.Add(Ky);
		}
	}
	for (uint64 Ky : Dead) BurningObj.Remove(Ky);
	if (V)
	{
		for (const FVector& At : SpreadAt) V->IgniteAt(At, 110.f);
	}
	for (const FVector& At : SpreadAt) IgniteAt(At, 110.f);
}

void UXeniaObjects::CheckSupportAround(const FVector& At, float Radius)
{
	if (!Authority()) return;
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	struct FInst { int32 Set, I; FVector P; float R; bool bSup = false; };
	TArray<FInst> Inst;
	const float R2 = Radius * Radius;
	for (const auto& P : Sets)
	{
		UInstancedStaticMeshComponent* C = P.Value.C.Get();
		if (!C) continue;
		const float MeshR = C->GetStaticMesh() ? C->GetStaticMesh()->GetBounds().SphereRadius : 50.f;
		const int32 Num = C->GetInstanceCount();
		for (int32 I = 0; I < Num; ++I)
		{
			if (IsGone(C, I)) continue;
			FTransform T; C->GetInstanceTransform(I, T, true);
			const FVector Loc = T.GetLocation();
			if (FVector::DistSquared(Loc, At) > R2) continue;
			FInst It; It.Set = P.Key; It.I = I; It.P = Loc; It.R = MeshR * T.GetScale3D().GetAbsMax();
			if (!V || !V->ContainsXY(Loc.X, Loc.Y)) It.bSup = true;
			else
			{
				for (int32 k = 0; k < 5 && !It.bSup; ++k)
				{
					if (XeniaMatter::IsSolid(V->AtWorld(Loc - FVector(0, 0, 20.f + k * 80.f)))) It.bSup = true;
				}
			}
			Inst.Add(It);
		}
	}
	bool bGrew = true;
	while (bGrew)
	{
		bGrew = false;
		for (FInst& A : Inst)
		{
			if (A.bSup) continue;
			for (const FInst& B : Inst)
			{
				if (!B.bSup) continue;
				const float D2 = FVector::DistSquared2D(A.P, B.P);
				const float ZD = A.P.Z - B.P.Z;
				const float Need = FMath::Max(80.f, A.R + B.R);
				if (D2 <= Need * Need && ZD >= -10.f && ZD <= 260.f) { A.bSup = true; bGrew = true; break; }
			}
		}
	}
	for (const FInst& A : Inst)
	{
		if (A.bSup) continue;
		if (FSet* S = Sets.Find(A.Set))
		{
			if (UInstancedStaticMeshComponent* C = S->C.Get())
				Damage(C, A.I, 1e6f, nullptr, true, A.P, FVector(0, 0, -1));
		}
	}
}

void UXeniaObjects::GiveMatter(AXeniaCharacter* Who, uint8 Kind, int32 N)
{
	if (!Who || N <= 0) return;
	const uint8 Mat = XeniaMatter::FromObjectKind(Kind);
	const XeniaMatter::FInfo& I = XeniaMatter::Info(Mat);
	if (I.YieldItem) Who->AddGathered(I.YieldItem, N * FMath::Max(1, I.YieldCount), TEXT("matter"));
}
