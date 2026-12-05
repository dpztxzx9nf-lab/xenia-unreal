#include "XeniaFlora.h"
#include "XeniaAssetHub.h"
#include "XeniaFX.h"
#include "XeniaObjects.h"
#include "XeniaPlanet.h"
#include "XeniaTypes.h"
#include "XeniaVoxels.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaFlora, Log, All);

namespace
{
	using K = AXeniaFlora;
	constexpr uint8 None = 255;
	// name, object kind, blocks people, part meshes, part colors, part glow, cull distance
	const AXeniaFlora::FKind Kinds[] = {
		{ TEXT("GiantTree"),    XeniaObj::K_Tree,    true,  K::M_Cylinder, K::M_Sphere, FLinearColor(0.22f, 0.13f, 0.08f), FLinearColor(0.06f, 0.42f, 0.30f), 0.f, 0.f,  80000.f },
		{ TEXT("GlowBulb"),     XeniaObj::K_Plant,   false, K::M_Sphere,   None,        FLinearColor(0.10f, 0.95f, 0.80f), FLinearColor(),                    2.5f, 0.f, 15000.f },
		{ TEXT("Fern"),         XeniaObj::K_Plant,   false, K::M_Cone,     None,        FLinearColor(0.10f, 0.48f, 0.22f), FLinearColor(),                    0.f, 0.f,  15000.f },
		{ TEXT("Mushroom"),     XeniaObj::K_Plant,   true,  K::M_Cylinder, K::M_Sphere, FLinearColor(0.86f, 0.80f, 0.74f), FLinearColor(0.62f, 0.18f, 0.80f), 0.f, 1.2f, 60000.f },
		{ TEXT("SporePuff"),    XeniaObj::K_Plant,   false, K::M_Sphere,   None,        FLinearColor(0.95f, 0.30f, 0.80f), FLinearColor(),                    1.8f, 0.f, 15000.f },
		{ TEXT("Pine"),         XeniaObj::K_Tree,    true,  K::M_Cylinder, K::M_Cone,   FLinearColor(0.20f, 0.14f, 0.10f), FLinearColor(0.12f, 0.30f, 0.26f), 0.f, 0.f,  50000.f },
		{ TEXT("IceSpike"),     XeniaObj::K_Rock,    true,  K::M_Cone,     None,        FLinearColor(0.62f, 0.86f, 1.00f), FLinearColor(),                    0.35f, 0.f, 40000.f },
		{ TEXT("CrystalSpire"), XeniaObj::K_Crystal, true,  K::M_Crystal,  None,        FLinearColor(0.20f, 0.90f, 1.00f), FLinearColor(),                    2.0f, 0.f, 50000.f },
		{ TEXT("DrownedTree"),  XeniaObj::K_Tree,    true,  K::M_Cylinder, K::M_Sphere, FLinearColor(0.14f, 0.12f, 0.08f), FLinearColor(0.16f, 0.24f, 0.10f), 0.f, 0.f,  50000.f },
		{ TEXT("Reed"),         XeniaObj::K_Plant,   false, K::M_Cone,     None,        FLinearColor(0.34f, 0.40f, 0.16f), FLinearColor(),                    0.f, 0.f,  12000.f },
		{ TEXT("Cactus"),       XeniaObj::K_Plant,   true,  K::M_Cylinder, None,        FLinearColor(0.24f, 0.46f, 0.20f), FLinearColor(),                    0.f, 0.f,  30000.f },
		{ TEXT("Emberbrush"),   XeniaObj::K_Plant,   false, K::M_Sphere,   None,        FLinearColor(0.86f, 0.32f, 0.10f), FLinearColor(),                    0.f, 0.f,  20000.f },
		{ TEXT("GrassTuft"),    XeniaObj::K_Plant,   false, K::M_Cone,     None,        FLinearColor(0.78f, 0.56f, 0.18f), FLinearColor(),                    0.f, 0.f,  10000.f },
		{ TEXT("LoneTree"),     XeniaObj::K_Tree,    true,  K::M_Cylinder, K::M_Sphere, FLinearColor(0.24f, 0.15f, 0.09f), FLinearColor(0.26f, 0.42f, 0.16f), 0.f, 0.f,  60000.f },
		{ TEXT("Palm"),         XeniaObj::K_Tree,    true,  K::M_Cylinder, K::M_Sphere, FLinearColor(0.56f, 0.44f, 0.28f), FLinearColor(0.16f, 0.52f, 0.24f), 0.f, 0.f,  50000.f },
		{ TEXT("CharredTree"),  XeniaObj::K_Tree,    true,  K::M_Cylinder, None,        FLinearColor(0.06f, 0.05f, 0.05f), FLinearColor(),                    0.f, 0.f,  40000.f },
		{ TEXT("EmberRock"),    XeniaObj::K_Rock,    true,  K::M_Rock,     None,        FLinearColor(1.00f, 0.32f, 0.05f), FLinearColor(),                    0.9f, 0.f, 30000.f },
		{ TEXT("SaltCrystal"),  XeniaObj::K_Rock,    false, K::M_Cube,     None,        FLinearColor(0.95f, 0.94f, 0.92f), FLinearColor(),                    0.f, 0.f,  12000.f },
		{ TEXT("Boulder"),      XeniaObj::K_Rock,    true,  K::M_Rock,     None,        FLinearColor(0.42f, 0.38f, 0.34f), FLinearColor(),                    0.f, 0.f,  30000.f },
	};
	enum EK { GiantTree, GlowBulb, Fern, Mushroom, SporePuff, Pine, IceSpike, CrystalSpire, DrownedTree, Reed, Cactus, Emberbrush, GrassTuft, LoneTree, Palm, CharredTree, EmberRock, SaltCrystal, Boulder, NumK };
	static_assert(UE_ARRAY_COUNT(Kinds) == NumK, "one row per plant kind");

	constexpr int32 Candidates = 520;   // tries per 128 m tile: about one per 31 m2, each biome keeps a share

	// where each part of a plant goes, from its base on the ground (X, Y, Z) and three random numbers
	void PartTransforms(int32 Kd, const FVector& At, float Yaw, float S1, float S2, FTransform& P0, FTransform& P1)
	{
		const FRotator R(0, Yaw, 0);
		auto T = [&](const FVector& Off, const FVector& Sc, const FRotator& Rr = FRotator::ZeroRotator) { return FTransform(R + Rr, At + Off, Sc); };
		switch (Kd)
		{
		case GiantTree:   { const float H = FMath::Lerp(18.f, 34.f, S1), W = FMath::Lerp(1.6f, 2.6f, S2), C = FMath::Lerp(14.f, 24.f, S2);
		                    P0 = T(FVector(0, 0, H * 50.f - 60.f), FVector(W, W, H)); P1 = T(FVector(0, 0, H * 100.f - 100.f), FVector(C, C, C * 0.45f)); break; }
		case GlowBulb:    { const float S = FMath::Lerp(0.25f, 0.7f, S1); P0 = T(FVector(0, 0, 25.f * S), FVector(S, S, S * 1.3f)); break; }
		case Fern:        { const float S = FMath::Lerp(1.0f, 2.4f, S1); P0 = T(FVector(0, 0, 30.f * S), FVector(S * 1.4f, S * 1.4f, S * 0.6f)); break; }
		case Mushroom:    { const float H = FMath::Lerp(4.f, 16.f, S1), W = FMath::Lerp(0.9f, 2.2f, S2), C = FMath::Lerp(5.f, 14.f, S2);
		                    P0 = T(FVector(0, 0, H * 50.f - 30.f), FVector(W, W, H)); P1 = T(FVector(0, 0, H * 100.f - 60.f), FVector(C, C, C * 0.32f)); break; }
		case SporePuff:   { const float S = FMath::Lerp(0.3f, 0.9f, S1); P0 = T(FVector(0, 0, 30.f * S), FVector(S)); break; }
		case Pine:        { const float H = FMath::Lerp(8.f, 16.f, S1), W = FMath::Lerp(3.f, 5.f, S2);
		                    P0 = T(FVector(0, 0, 120.f), FVector(0.6f, 0.6f, 3.f)); P1 = T(FVector(0, 0, 200.f + H * 50.f), FVector(W, W, H)); break; }
		case IceSpike:    { const float H = FMath::Lerp(3.f, 14.f, S1 * S1), W = FMath::Lerp(1.f, 3.f, S2);
		                    P0 = T(FVector(0, 0, H * 50.f - 40.f), FVector(W, W, H), FRotator(S2 * 16.f - 8.f, 0, S1 * 12.f - 6.f)); break; }
		case CrystalSpire:{ const float S = FMath::Lerp(1.5f, 6.f, S1 * S1); P0 = T(FVector(0, 0, -20.f * S), FVector(S, S, S * FMath::Lerp(1.2f, 2.4f, S2)), FRotator(S2 * 24.f - 12.f, 0, S1 * 20.f - 10.f)); break; }
		case DrownedTree: { const float H = FMath::Lerp(6.f, 13.f, S1);
		                    P0 = T(FVector(0, 0, H * 50.f - 80.f), FVector(0.9f, 0.9f, H), FRotator(S2 * 14.f - 7.f, 0, 0)); P1 = T(FVector(0, 0, H * 95.f), FVector(4.f, 4.f, 1.6f)); break; }
		case Reed:        { const float H = FMath::Lerp(1.2f, 3.0f, S1); P0 = T(FVector(0, 0, 50.f * H - 10.f), FVector(0.18f, 0.18f, H), FRotator(S2 * 14.f - 7.f, 0, 0)); break; }
		case Cactus:      { const float H = FMath::Lerp(2.f, 5.f, S1); P0 = T(FVector(0, 0, 50.f * H - 20.f), FVector(0.55f, 0.55f, H)); break; }
		case Emberbrush:  { const float S = FMath::Lerp(1.1f, 2.4f, S1); P0 = T(FVector(0, 0, 20.f * S), FVector(S, S * FMath::Lerp(0.8f, 1.2f, S2), S * 0.6f)); break; }
		case GrassTuft:   { const float S = FMath::Lerp(0.5f, 1.1f, S1); P0 = T(FVector(0, 0, 35.f * S), FVector(S * 0.7f, S * 0.7f, S * 0.8f)); break; }
		case LoneTree:    { const float H = FMath::Lerp(5.f, 9.f, S1), C = FMath::Lerp(5.f, 8.f, S2);
		                    P0 = T(FVector(0, 0, H * 50.f - 40.f), FVector(0.9f, 0.9f, H)); P1 = T(FVector(0, 0, H * 100.f + C * 20.f), FVector(C, C, C * 0.7f)); break; }
		case Palm:        { const float H = FMath::Lerp(7.f, 12.f, S1);
		                    P0 = T(FVector(0, 0, H * 50.f - 40.f), FVector(0.45f, 0.45f, H), FRotator(S2 * 10.f - 5.f, 0, 0)); P1 = T(FVector(0, 0, H * 100.f), FVector(5.f, 5.f, 0.9f)); break; }
		case CharredTree: { const float H = FMath::Lerp(4.f, 9.f, S1); P0 = T(FVector(0, 0, H * 50.f - 40.f), FVector(0.7f, 0.7f, H), FRotator(S2 * 12.f - 6.f, 0, 0)); break; }
		case EmberRock:   { const float S = FMath::Lerp(0.8f, 2.6f, S1 * S1); P0 = T(FVector(0, 0, -20.f * S), FVector(S), FRotator(S2 * 25.f, 0, 0)); break; }
		case SaltCrystal: { const float S = FMath::Lerp(0.3f, 0.9f, S1); P0 = T(FVector(0, 0, 20.f * S), FVector(S, S * 0.7f, S * 1.4f), FRotator(S2 * 30.f, 0, S1 * 20.f)); break; }
		case Boulder:
		default:          { const float S = FMath::Lerp(0.7f, 2.6f, S1 * S1); P0 = T(FVector(0, 0, -20.f * S), FVector(S), FRotator(S2 * 25.f, 0, 0)); break; }
		}
	}
}

const AXeniaFlora::FKind& AXeniaFlora::KindInfo(int32 Kd) { return Kinds[FMath::Clamp(Kd, 0, NumK - 1)]; }
int32 AXeniaFlora::NumKinds() { return NumK; }

// each biome's plants: the chance that one try in a tile becomes this plant
void AXeniaFlora::SpawnsFor(EXeniaBiome B, TArray<FSpawn>& Out)
{
	Out.Reset();
	switch (B)
	{
	case EXeniaBiome::GlowJungle:    Out = { {GiantTree, 0.050f}, {GlowBulb, 0.22f}, {Fern, 0.25f} }; break;
	case EXeniaBiome::MushroomGrove: Out = { {Mushroom, 0.060f}, {SporePuff, 0.20f}, {Fern, 0.04f} }; break;
	case EXeniaBiome::FrozenPeaks:   Out = { {Pine, 0.030f}, {IceSpike, 0.05f}, {Boulder, 0.01f} }; break;
	case EXeniaBiome::CrystalForest: Out = { {CrystalSpire, 0.10f}, {Boulder, 0.02f} }; break;
	case EXeniaBiome::Swamp:         Out = { {DrownedTree, 0.050f}, {Reed, 0.30f}, {GlowBulb, 0.03f} }; break;
	case EXeniaBiome::AshDunes:      Out = { {Cactus, 0.006f}, {Emberbrush, 0.02f} }; break;
	case EXeniaBiome::RustBadlands:  Out = { {Emberbrush, 0.03f}, {Boulder, 0.02f}, {Cactus, 0.004f} }; break;
	case EXeniaBiome::SaltFlats:     Out = { {SaltCrystal, 0.03f} }; break;
	case EXeniaBiome::EmberSteppe:   Out = { {GrassTuft, 0.25f}, {LoneTree, 0.006f}, {Emberbrush, 0.04f} }; break;
	case EXeniaBiome::Coast:         Out = { {Palm, 0.020f}, {Boulder, 0.01f}, {GrassTuft, 0.04f} }; break;
	case EXeniaBiome::Volcanic:      Out = { {CharredTree, 0.05f}, {EmberRock, 0.06f}, {Boulder, 0.04f} }; break;
	default: break;
	}
}

AXeniaFlora::AXeniaFlora()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	bReplicates = false;   // every machine builds its own from the same rules
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AXeniaFlora* AXeniaFlora::Get(const UWorld* W)
{
	if (!W) return nullptr;
	for (TActorIterator<AXeniaFlora> It(const_cast<UWorld*>(W)); It; ++It) return *It;
	return nullptr;
}

UStaticMesh* AXeniaFlora::MeshOf(uint8 M) const
{
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	if (!Hub) return nullptr;
	switch (M)
	{
	case M_Sphere:   return Hub->Sphere;
	case M_Cylinder: return Hub->Cylinder ? Hub->Cylinder.Get() : Hub->Cone.Get();
	case M_Cone:     return Hub->Cone;
	case M_Cube:     return Hub->Cube ? Hub->Cube.Get() : Hub->Sphere.Get();
	case M_Crystal:  return Hub->Crystal ? Hub->Crystal.Get() : Hub->Cone.Get();
	case M_Rock:     return Hub->Rocks.Num() ? Hub->Rocks[0].Get() : Hub->Sphere.Get();
	default:         return nullptr;
	}
}

bool AXeniaFlora::MakeMats()
{
	if (MatOf.Num()) return true;
	const bool bServer = GetNetMode() == NM_DedicatedServer;
	AXeniaAssetHub* Hub = AXeniaAssetHub::Get(this);
	// the hub may not be spawned yet on the first tick: wait for it, or every plant stays an untinted grey for good
	if (!bServer && (!Hub || !Hub->ColorMat || !Hub->GlowMat) && GetWorld()->GetTimeSeconds() < 10.f) return false;
	MatOf.SetNumZeroed(NumK * 2);
	if (bServer) return true;   // nothing to see on the server
	for (int32 k = 0; k < NumK; ++k)
		for (int32 p = 0; p < 2; ++p)
		{
			const FKind& Kd = Kinds[k];
			if (p == 1 && Kd.Mesh1 == None) continue;
			const FLinearColor C = p ? Kd.Col1 : Kd.Col0;
			const float G = p ? Kd.Glow1 : Kd.Glow0;
			UMaterialInstanceDynamic* MI = nullptr;
			if (G > 0.f) MI = AXeniaFX::Glow(this, C, G);
			else if (Hub && Hub->ColorMat)
			{
				MI = UMaterialInstanceDynamic::Create(Hub->ColorMat, this);
				MI->SetVectorParameterValue(TEXT("Color"), C);
				MI->SetVectorParameterValue(TEXT("Color2"), C * 0.7f);
			}
			if (MI) { Mats.Add(MI); MatOf[k * 2 + p] = MI; }
		}
	return true;
}

void AXeniaFlora::BuildCell(const FIntPoint& Cc)
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl || Cells.Contains(Cc)) return;
	if (!MakeMats()) return;
	const bool bServerOnly = GetNetMode() == NM_DedicatedServer;
	FRandomStream R(HashCombine(GetTypeHash(XeniaWorld::GetSeed() ^ 0xF10A), HashCombine(GetTypeHash(Cc.X), GetTypeHash(Cc.Y))));
	TArray<FTransform> P0[NumK], P1[NumK];
	TArray<FSpawn> Sp;
	EXeniaBiome LastB = EXeniaBiome::NumBiomes;
	for (int32 i = 0; i < Candidates; ++i)
	{
		// the same draws in the same order on every machine, used or not, so the instance indices agree
		const float X = (Cc.X + R.FRand()) * CellCm, Y = (Cc.Y + R.FRand()) * CellCm;
		const float Roll = R.FRand(), Yaw = R.FRandRange(0.f, 360.f), S1 = R.FRand(), S2 = R.FRand();
		if (FVector2D(X, Y).Size() > XeniaWorld::WorldHalf * 0.98f) continue;
		const EXeniaBiome B = XeniaWorld::BiomeAt(X, Y);
		if (B != LastB) { SpawnsFor(B, Sp); LastB = B; }
		int32 Pick = -1; float Acc = 0.f;
		for (const FSpawn& S : Sp) { Acc += S.Chance; if (Roll < Acc) { Pick = S.Kind; break; } }
		if (Pick < 0) continue;
		if (XeniaWorld::LavaAt(X, Y)) continue;   // nothing grows in molten rock
		const float Z = Pl->LandZ(X, Y);
		const float Sea = Pl->SeaZ(X, Y);
		if (Z < Sea + (Pick == Reed || Pick == DrownedTree ? -60.f : 40.f)) continue;   // swamp plants stand in the shallows
		if (Kinds[Pick].bBlock && FMath::Abs(Pl->LandZ(X + 250.f, Y) - Z) > 220.f) continue;   // not on a cliff face
		FTransform A, Bt;
		PartTransforms(Pick, FVector(X, Y, Z), Yaw, S1, S2, A, Bt);
		P0[Pick].Add(A);
		if (Kinds[Pick].Mesh1 != None) P1[Pick].Add(Bt);
	}
	FCell& Cell = Cells.Add(Cc);
	UXeniaObjects* Objs = UXeniaObjects::Get(this);
	for (int32 k = 0; k < NumK; ++k)
	{
		if (P0[k].Num() == 0) continue;
		const FKind& Kd = Kinds[k];
		UHierarchicalInstancedStaticMeshComponent* Main = nullptr;
		for (int32 p = 0; p < 2; ++p)
		{
			if (p == 1 && (Kd.Mesh1 == None || bServerOnly)) continue;   // the server keeps only the part you can hit
			UHierarchicalInstancedStaticMeshComponent* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
			H->SetStaticMesh(MeshOf(p ? Kd.Mesh1 : Kd.Mesh0));
			if (p == 1) H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			else
			{
				H->SetCollisionObjectType(Kd.bBlock ? ECC_WorldStatic : ECC_WorldDynamic);
				H->SetCollisionEnabled(Kd.bBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::QueryOnly);
				H->SetCollisionResponseToAllChannels(Kd.bBlock ? ECR_Block : ECR_Ignore);
				if (!Kd.bBlock) H->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			}
			H->SetCanEverAffectNavigation(false);
			H->SetCullDistances(0, Kd.Cull);
			H->SetCastShadow(Kd.Cull > 40000.f && !bServerOnly);
			if (bServerOnly) H->SetVisibility(false);
			H->SetupAttachment(RootComponent);
			H->RegisterComponent();
			if (UMaterialInstanceDynamic* MI = MatOf.IsValidIndex(k * 2 + p) ? MatOf[k * 2 + p] : nullptr) H->SetMaterial(0, MI);
			H->AddInstances(p ? P1[k] : P0[k], false, true);
			Cell.Parts.Add(H);
			if (p == 0)
			{
				Main = H;
				XeniaObj::Register(H, Kd.ObjKind, FString::Printf(TEXT("flora:%d:%d:%s"), Cc.X, Cc.Y, Kd.Name));
				H->ComponentTags.Add(TEXT("XeniaFlora"));
			}
			else if (Objs && Main) Objs->Link(Main, H);
		}
	}
}

void AXeniaFlora::FreeCell(const FIntPoint& Cc)
{
	FCell* Cell = Cells.Find(Cc);
	if (!Cell) return;
	UXeniaObjects* Objs = UXeniaObjects::Get(this);
	for (UHierarchicalInstancedStaticMeshComponent* H : Cell->Parts)
	{
		if (!IsValid(H)) continue;
		if (Objs) Objs->Unregister(H);
		H->DestroyComponent();
	}
	Cells.Remove(Cc);
}

void AXeniaFlora::Want(const FVector& At, float Rr, TSet<FIntPoint>& Out) const
{
	const int32 N = FMath::CeilToInt(Rr / CellCm);
	const int32 cx = FMath::FloorToInt(At.X / CellCm), cy = FMath::FloorToInt(At.Y / CellCm);
	for (int32 dy = -N; dy <= N; ++dy)
		for (int32 dx = -N; dx <= N; ++dx)
		{
			const FVector2D Ctr((cx + dx + 0.5f) * CellCm, (cy + dy + 0.5f) * CellCm);
			if (FVector2D::Distance(Ctr, FVector2D(At)) < Rr + CellCm * 0.71f) Out.Add(FIntPoint(cx + dx, cy + dy));
		}
}

void AXeniaFlora::BuildAround(const FVector& At, float Rr)
{
	TSet<FIntPoint> W;
	Want(At, Rr, W);
	for (const FIntPoint& C : W) BuildCell(C);
}

void AXeniaFlora::Tick(float Dt)
{
	Super::Tick(Dt);
	UWorld* W = GetWorld();
	if (!W) return;
	if ((ScanT -= Dt) > 0.f) return;
	ScanT = 0.25f;
	// what to keep: around the local view (what you see), and around every player on the server (what they touch)
	TSet<FIntPoint> Keep;
	TArray<FVector> Views;
	const bool bAuth = HasAuthority() || GetNetMode() == NM_Standalone;
	const bool bDedicated = GetNetMode() == NM_DedicatedServer || (Xenia::IsServerProcess() && bAuth);
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC) continue;
		if (PC->IsLocalController() && !bDedicated && PC->PlayerCameraManager)
		{
			const FVector V = PC->PlayerCameraManager->GetCameraLocation();
			Views.Add(V);
			Want(V, 64000.f, Keep);   // 640 m of plants in view
		}
		if (bAuth) if (const APawn* P = PC->GetPawn()) Want(P->GetActorLocation(), bDedicated ? AXeniaVoxelField::LeanRange + CellCm : 26000.f, Keep);
	}
	TArray<FIntPoint> Drop;
	for (const auto& P : Cells) if (!Keep.Contains(P.Key)) Drop.Add(P.Key);
	for (const FIntPoint& C : Drop) FreeCell(C);
	// build the nearest missing tiles first, a few a tick
	TArray<FIntPoint> Need;
	for (const FIntPoint& C : Keep) if (!Cells.Contains(C)) Need.Add(C);
	if (Need.Num() == 0) return;
	const FVector2D Ref = Views.Num() ? FVector2D(Views[0]) : FVector2D::ZeroVector;
	Need.Sort([&](const FIntPoint& A, const FIntPoint& B)
	{
		return FVector2D::DistSquared(FVector2D((A.X + 0.5f) * CellCm, (A.Y + 0.5f) * CellCm), Ref) < FVector2D::DistSquared(FVector2D((B.X + 0.5f) * CellCm, (B.Y + 0.5f) * CellCm), Ref);
	});
	const double T0 = FPlatformTime::Seconds();
	for (const FIntPoint& C : Need)
	{
		BuildCell(C);
		if (FPlatformTime::Seconds() - T0 > 0.004) { ScanT = 0.f; break; }   // the rest next tick
	}
}

void AXeniaFlora::EndPlay(const EEndPlayReason::Type Why)
{
	TArray<FIntPoint> All; Cells.GetKeys(All);
	for (const FIntPoint& C : All) FreeCell(C);
	Super::EndPlay(Why);
}

int32 AXeniaFlora::NumInstances() const
{
	int32 N = 0;
	for (const auto& P : Cells) for (const UHierarchicalInstancedStaticMeshComponent* H : P.Value.Parts) if (IsValid(H) && H->ComponentTags.Contains(TEXT("XeniaFlora"))) N += H->GetInstanceCount();
	return N;
}

int32 AXeniaFlora::CountNear(const FVector& At, float Rr, uint8 ObjKind) const
{
	int32 N = 0;
	for (const auto& P : Cells)
		for (const UHierarchicalInstancedStaticMeshComponent* H : P.Value.Parts)
		{
			if (!IsValid(H) || !H->ComponentTags.Contains(TEXT("XeniaFlora"))) continue;
			if (ObjKind != 255)
			{
				const UXeniaObjects* O = UXeniaObjects::Get(this);
				if (!O || O->KindOf(H) != ObjKind) continue;
			}
			for (int32 i = 0; i < H->GetInstanceCount(); ++i)
			{
				FTransform T; H->GetInstanceTransform(i, T, true);
				if (FVector::DistSquared2D(T.GetLocation(), At) < Rr * Rr && T.GetLocation().Z > At.Z - 100000.f) ++N;
			}
		}
	return N;
}
