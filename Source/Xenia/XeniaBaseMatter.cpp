#include "XeniaBase.h"
#include "XeniaMatter.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaPhysics.h"
#include "XeniaFX.h"
#include "XeniaGameState.h"
#include "XeniaCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaBuild, Log, All);

// v0.22: building pieces follow the same matter rules as the rest of the world. They go anywhere on your plot at
// any angle, but they need something to stand on: the ground, a rock, or another piece that is held up. Take that
// away and they come down. Wooden pieces burn; water puts them out.

uint8 XeniaBase::PieceMat(int32 T)
{
	switch (T)
	{
	case P_Floor: case P_Wall: case P_Door: case P_Workbench: case P_WeaponBench: case P_Crate: case P_MedStation:
		return XeniaMatter::Wood;
	default:
		return XeniaMatter::Metal;
	}
}

namespace
{
	struct FObb { FVector C; FVector E; float Yaw; };

	FObb ObbOf(uint8 Type, const FVector& Loc, float Yaw)
	{
		const FVector Hf = AXeniaBase::GhostHalf(Type);
		return { Loc + FVector(0, 0, Type == XeniaBase::P_Floor ? -Hf.Z : Hf.Z), Hf, Yaw };
	}

	// separating-axis test on two yawed boxes: the smallest overlap depth (<= 0: apart)
	float ObbDepth(const FObb& A, const FObb& B, float Grow)
	{
		const FVector D = B.C - A.C;
		float Best = (A.E.Z + B.E.Z + 2.f * Grow) - FMath::Abs(D.Z);
		const FObb* Bx[2] = { &A, &B };
		for (int32 b = 0; b < 2; ++b)
			for (int32 ax = 0; ax < 2; ++ax)
			{
				const float Y = FMath::DegreesToRadians(Bx[b]->Yaw);
				const FVector2D Ax = ax == 0 ? FVector2D(FMath::Cos(Y), FMath::Sin(Y)) : FVector2D(-FMath::Sin(Y), FMath::Cos(Y));
				auto Rad = [&](const FObb& O)
				{
					const float Oy = FMath::DegreesToRadians(O.Yaw);
					const FVector2D U(FMath::Cos(Oy), FMath::Sin(Oy)), V(-FMath::Sin(Oy), FMath::Cos(Oy));
					return FMath::Abs(FVector2D::DotProduct(U, Ax)) * O.E.X + FMath::Abs(FVector2D::DotProduct(V, Ax)) * O.E.Y;
				};
				const float Dep = Rad(A) + Rad(B) + 2.f * Grow - FMath::Abs(FVector2D::DotProduct(FVector2D(D.X, D.Y), Ax));
				Best = FMath::Min(Best, Dep);
			}
		return Best;
	}

	FObb ObbOfPiece(const AXeniaPiece* P) { return ObbOf(P->Type, P->GetActorLocation(), P->GetActorRotation().Yaw); }
	bool Live(const AXeniaPiece* P) { return P && !P->IsActorBeingDestroyed() && !P->bWorld; }
}

FBox AXeniaBase::PieceBox(uint8 Type, const FVector& Loc, float Yaw, float Grow)
{
	const FObb O = ObbOf(Type, Loc, Yaw);
	const float Y = FMath::DegreesToRadians(Yaw);
	const float C = FMath::Abs(FMath::Cos(Y)), S = FMath::Abs(FMath::Sin(Y));
	const FVector E(C * O.E.X + S * O.E.Y + Grow, S * O.E.X + C * O.E.Y + Grow, O.E.Z + Grow);
	return FBox(O.C - E, O.C + E);
}

FBox AXeniaBase::PieceBoxOf(const AXeniaPiece* P, float Grow)
{
	return P ? PieceBox(P->Type, P->GetActorLocation(), P->GetActorRotation().Yaw, Grow) : FBox(ForceInit);
}

bool AXeniaBase::RestsOnGround(uint8 Type, const FVector& Loc, float Yaw) const
{
	const UWorld* W = GetWorld();
	if (!W) return false;
	const FObb O = ObbOf(Type, Loc, Yaw);
	const float Bottom = O.C.Z - O.E.Z;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(XeniaPieceGround), true);
	for (TActorIterator<AXeniaPiece> It(W); It; ++It) Q.AddIgnoredActor(*It);
	const FRotator R(0, Yaw, 0);
	const FVector2D Pts[5] = { {0, 0}, {0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}, {-0.7f, -0.7f} };
	int32 Hits = 0;
	for (const FVector2D& P : Pts)
	{
		const FVector At = FVector(O.C.X, O.C.Y, 0) + R.RotateVector(FVector(P.X * O.E.X, P.Y * O.E.Y, 0));
		FHitResult H;
		if (W->LineTraceSingleByObjectType(H, FVector(At.X, At.Y, Bottom + 60.f), FVector(At.X, At.Y, Bottom - 45.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			if (!H.GetActor() || !H.GetActor()->IsA<AXeniaPiece>()) ++Hits;
	}
	return Hits >= 1;
}

void AXeniaBase::FreeTransform(uint8 Type, const FVector& Hit, float Yaw, bool bSnap, FVector& OutLoc, float& OutYaw) const
{
	using namespace XeniaBase;
	OutYaw = FRotator::NormalizeAxis(Yaw);
	OutLoc = Hit;
	if (Type == P_Floor) OutLoc.Z = Hit.Z + 10.f;
	else if (Layer(Type) == L_Edge) OutLoc.Z = Hit.Z - 4.f;
	if (!bSnap) return;
	// soft snap: only a helper. Line up with the closest piece if there is one near the aim.
	const AXeniaPiece* Near = nullptr; float BestD = FMath::Square(SnapRange);
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		if (!Live(*It) || It->Type == P_Core) continue;
		const float D = PieceBoxOf(*It).ComputeSquaredDistanceToPoint(Hit);
		if (D < BestD) { BestD = D; Near = *It; }
	}
	if (!Near) return;
	const FVector PL = Near->GetActorLocation();
	const float PY = Near->GetActorRotation().Yaw;
	const FRotator R(0, PY, 0);
	TArray<TPair<FVector, float>> Cand;
	const bool bNearFloor = Near->Type == P_Floor, bNearEdge = Layer(Near->Type) == L_Edge;
	if (Type == P_Floor && bNearFloor)
	{
		for (const FVector& D : { FVector(400, 0, 0), FVector(-400, 0, 0), FVector(0, 400, 0), FVector(0, -400, 0) }) Cand.Add({ PL + R.RotateVector(D), PY });
	}
	else if (Type == P_Floor && bNearEdge)
	{
		// a floor on top of a wall: the upper storey
		for (float S : { 200.f, -200.f }) Cand.Add({ PL + R.RotateVector(FVector(S, 0, 0)) + FVector(0, 0, 330.f + 24.f), PY });
	}
	else if (Layer(Type) == L_Edge && bNearFloor)
	{
		for (float S : { 200.f, -200.f })
		{
			Cand.Add({ PL + R.RotateVector(FVector(S, 0, 0)) - FVector(0, 0, 4.f), PY });
			Cand.Add({ PL + R.RotateVector(FVector(0, S, 0)) - FVector(0, 0, 4.f), PY + 90.f });
		}
	}
	else if (Layer(Type) == L_Edge && bNearEdge)
	{
		for (float S : { 400.f, -400.f }) Cand.Add({ PL + R.RotateVector(FVector(0, S, 0)), PY });
		Cand.Add({ PL + FVector(0, 0, 330.f), PY });
	}
	else
	{
		// machines and benches: just square up with the nearby piece
		OutYaw = FRotator::NormalizeAxis(PY + FMath::GridSnap(FRotator::NormalizeAxis(Yaw - PY), 90.f));
		return;
	}
	float Best = 1e18f;
	for (const auto& C : Cand)
	{
		const float D = FVector::DistSquared2D(C.Key, Hit) + FMath::Square(0.5f * (C.Key.Z - Hit.Z));
		if (D < Best) { Best = D; OutLoc = C.Key; OutYaw = FRotator::NormalizeAxis(C.Value); }
	}
}

bool AXeniaBase::CheckBuildFree(const AXeniaCharacter* By, uint8 Type, const FVector& Loc, float Yaw, FString& Why) const
{
	using namespace XeniaBase;
	if (Type >= NumPieces || Type == P_Core) { Why = TEXT("Can't build that"); return false; }
	if (!bClaimed) { Why = TEXT("Claim a plot first (place a Base Core)"); return false; }
	const FDef& D = Def(Type);
	if (CoreTier < D.Tier) { Why = FString::Printf(TEXT("Needs core tier %d"), D.Tier); return false; }
	if (!OnPlot(Loc, 0.f)) { Why = TEXT("Outside your plot"); return false; }
	const int32 Lim = D.PerTier[FMath::Clamp(CoreTier, 0, MaxTier)];
	if (Count(Type) >= Lim) { Why = FString::Printf(TEXT("%s limit (%d) - upgrade the core"), D.Name, Lim); return false; }
	if (D.bPair && !PairPresent(Why)) return false;
	const FObb Me = ObbOf(Type, Loc, Yaw);
	bool bTouch = false;
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		if (!Live(*It)) continue;
		const FObb O = ObbOfPiece(*It);
		if (ObbDepth(Me, O, 0.f) > 25.f) { Why = FString::Printf(TEXT("The %s is in the way"), Def(It->Type).Name); return false; }
		if (!bTouch && ObbDepth(Me, O, 15.f) > 0.f) bTouch = true;
	}
	if (!bTouch && !RestsOnGround(Type, Loc, Yaw)) { Why = TEXT("Needs support: rest it on the ground or join it to a piece"); return false; }
	return true;
}

AXeniaPiece* AXeniaBase::TryBuildFree(AXeniaCharacter* By, uint8 Type, const FVector& Loc, float Yaw, FString& Msg)
{
	if (!HasAuthority() || !CheckBuildFree(By, Type, Loc, Yaw, Msg)) return nullptr;
	const XeniaBase::FDef& D = XeniaBase::Def(Type);
	if (By && !By->CanAfford(D.Cost)) { Msg = FString::Printf(TEXT("%s needs %s"), D.Name, *XeniaBase::CostText(D.Cost)); return nullptr; }
	if (By) By->Spend(D.Cost);
	FXeniaBasePiece P;
	const FIntPoint C = CellOf(Loc);
	P.Type = Type; P.X = C.X; P.Y = C.Y; P.Rot = 0; P.Level = 1;
	P.bFree = true; P.Loc = Loc; P.Yaw = FRotator::NormalizeAxis(Yaw);
	AXeniaPiece* Out = SpawnPiece(P);
	SaveNow();
	Msg = FString::Printf(TEXT("Built %s"), D.Name);
	if (D.bPair) if (AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("Pair build: %s is online"), D.Name));
	UE_LOG(LogXeniaBuild, Log, TEXT("XeniaBase build_free type=%s at=%s yaw=%.0f by=%s"), D.Name, *Loc.ToCompactString(), Yaw, By ? *By->DisplayName() : TEXT("-"));
	return Out;
}

int32 AXeniaBase::CheckPieceSupport()
{
	if (!HasAuthority()) return 0;
	TArray<AXeniaPiece*> L;
	for (AXeniaPiece* P : Pieces) if (Live(P)) L.Add(P);
	const int32 N = L.Num();
	TArray<FObb> O; O.Reserve(N);
	for (AXeniaPiece* P : L) O.Add(ObbOfPiece(P));
	TArray<bool> Sup; Sup.Init(false, N);
	TArray<int32> Q;
	for (int32 i = 0; i < N; ++i)
		if (L[i]->Type == XeniaBase::P_Core || RestsOnGround(L[i]->Type, L[i]->GetActorLocation(), L[i]->GetActorRotation().Yaw)) { Sup[i] = true; Q.Add(i); }
	for (int32 q = 0; q < Q.Num(); ++q)
		for (int32 j = 0; j < N; ++j)
			if (!Sup[j] && ObbDepth(O[Q[q]], O[j], 15.f) > 0.f) { Sup[j] = true; Q.Add(j); }
	int32 Fell = 0;
	for (int32 i = 0; i < N; ++i) if (!Sup[i]) { BreakPiece(L[i], TEXT("collapsed")); ++Fell; }
	if (Fell) UE_LOG(LogXeniaBuild, Log, TEXT("XeniaBase support check pieces=%d fell=%d"), N, Fell);
	return Fell;
}

void AXeniaBase::BreakPiece(AXeniaPiece* P, const TCHAR* Why)
{
	if (!HasAuthority() || !Live(P)) return;
	if (P->Type == XeniaBase::P_Core) { OnCoreDown(); return; }
	UWorld* W = GetWorld();
	const FObb O = ObbOfPiece(P);
	const uint8 M = P->Mat();
	UE_LOG(LogXeniaBuild, Log, TEXT("XeniaBase piece %s type=%s at=%s"), Why, XeniaBase::Def(P->Type).Name, *P->GetActorLocation().ToCompactString());
	if (W)
	{
		AXeniaFX::Burst(W, O.C, XeniaMatter::Color(M), 140.f, 0.5f, 10);
		// it comes down as real chunks of what it was made of (wood you can pick back up)
		const FRotator R(0, O.Yaw, 0);
		for (int32 k = 0; k < 4; ++k)
		{
			const FVector At = O.C + R.RotateVector(FVector(FMath::FRandRange(-O.E.X, O.E.X), FMath::FRandRange(-O.E.Y, O.E.Y) * 0.8f, FMath::FRandRange(-O.E.Z, O.E.Z) * 0.6f));
			if (AXeniaDebris* D = AXeniaDebris::SpawnChunk(W, At, M, FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 60.f)))
				D->MakePickupMat(M);
		}
		if (FCString::Strcmp(Why, TEXT("burned down")) == 0)
			if (AXeniaGameState* GS = W->GetGameState<AXeniaGameState>()) GS->AddFeed(FString::Printf(TEXT("A %s burned down"), XeniaBase::Def(P->Type).Name));
	}
	Pieces.Remove(P);
	P->Destroy();
	bSupportDirty = true;
	SaveNow();
}

int32 AXeniaBase::IgniteAt(const FVector& At, float Radius)
{
	if (!HasAuthority()) return 0;
	int32 N = 0;
	for (AXeniaPiece* P : Pieces)
	{
		if (!Live(P) || P->IsBurning() || !XeniaMatter::IsFlammable(P->Mat())) continue;
		if (!PieceBoxOf(P, Radius).IsInsideOrOn(At)) continue;
		P->BurnT = 0.f; ++N;
	}
	return N;
}

int32 AXeniaBase::DouseAt(const FVector& At, float Radius)
{
	int32 N = 0;
	for (AXeniaPiece* P : Pieces)
		if (Live(P) && P->IsBurning() && PieceBoxOf(P, Radius).IsInsideOrOn(At)) { P->BurnT = -1.f; ++N; }
	return N;
}

int32 AXeniaBase::NumBurning() const
{
	int32 N = 0;
	for (const AXeniaPiece* P : Pieces) if (Live(P) && P->IsBurning()) ++N;
	return N;
}

void AXeniaBase::BurningPoints(TArray<FVector>& Out) const
{
	for (const AXeniaPiece* P : Pieces)
	{
		if (!Live(P) || !P->IsBurning()) continue;
		const FObb O = ObbOfPiece(P);
		const FRotator R(0, O.Yaw, 0);
		const FVector Base = O.C - FVector(0, 0, O.E.Z * 0.5f);
		Out.Add(Base);
		if (O.E.Y > 120.f) { Out.Add(Base + R.RotateVector(FVector(0, O.E.Y * 0.6f, 0))); Out.Add(Base + R.RotateVector(FVector(0, -O.E.Y * 0.6f, 0))); }
		if (O.E.Z > 100.f) Out.Add(O.C + FVector(0, 0, O.E.Z * 0.4f));
	}
}

void AXeniaBase::TickPieceFire(float Dt)
{
	bool bAny = false;
	for (const AXeniaPiece* P : Pieces) if (Live(P) && P->IsBurning()) { bAny = true; break; }
	if (!bAny) return;
	PieceFireT += Dt;
	const bool bStep = PieceFireT >= 0.5f;
	if (bStep) PieceFireT = 0.f;
	AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld());
	TArray<AXeniaPiece*> Burnt, Spread;
	const TArray<TObjectPtr<AXeniaPiece>> Snapshot = Pieces;
	for (AXeniaPiece* P : Snapshot)
	{
		if (!Live(P) || !P->IsBurning()) continue;
		if (Pl && Pl->WaterDepthAt(P->GetActorLocation() + FVector(0, 0, 20.f)) > 30.f) { P->BurnT = -1.f; continue; }   // under water
		P->BurnT += Dt;
		const float Max = P->MaxHP();
		if (P->HP < 0.f) P->HP = Max;
		const float Life = FMath::Max(1.f, XeniaMatter::Info(P->Mat()).BurnSec * XeniaBase::PieceBurnScale);
		P->HP -= Max * Dt / Life;
		if (P->HP <= 0.f) { P->HP = 0.f; Burnt.Add(P); continue; }
		if (bStep) Spread.Add(P);
	}
	for (AXeniaPiece* P : Spread)
	{
		const FObb A = ObbOfPiece(P);
		for (AXeniaPiece* Q : Pieces)
			if (Live(Q) && !Q->IsBurning() && XeniaMatter::IsFlammable(Q->Mat()) && ObbDepth(A, ObbOfPiece(Q), 30.f) > 0.f) Q->BurnT = 0.f;
		if (V)
		{
			// the ground and plants right under and beside it catch too
			V->IgniteAt(A.C - FVector(0, 0, A.E.Z), 140.f);
		}
	}
	for (AXeniaPiece* P : Burnt) BreakPiece(P, TEXT("burned down"));
}

void AXeniaBase::AdvanceFire(float Sec)
{
	for (float T = 0.f; T < Sec; T += 0.2f) TickPieceFire(0.2f);
}
