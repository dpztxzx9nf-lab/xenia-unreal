#include "XeniaCleanLevelCommandlet.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaClean, Log, All);

int32 UXeniaCleanLevelCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	const bool bDry = Params.Contains(TEXT("-dryrun"));
	const FString Map = TEXT("/Game/XeniaSlice");
	UPackage* Pkg = LoadPackage(nullptr, *Map, LOAD_None);
	UWorld* W = Pkg ? UWorld::FindWorldInPackage(Pkg) : nullptr;
	if (!W || !W->PersistentLevel) { UE_LOG(LogXeniaClean, Error, TEXT("XeniaClean could not load %s"), *Map); return 1; }
	TArray<AActor*> Gone;
	int32 Kept = 0;
	for (AActor* A : W->PersistentLevel->Actors)
	{
		AStaticMeshActor* S = Cast<AStaticMeshActor>(A);
		if (!S) continue;
		const UStaticMeshComponent* C = S->GetStaticMeshComponent();
		const FString Mesh = C && C->GetStaticMesh() ? C->GetStaticMesh()->GetName() : TEXT("none");
		const USceneComponent* Rt = S->GetRootComponent();
		const FVector Sc = Rt ? Rt->GetRelativeScale3D() : FVector::OneVector, L = Rt ? Rt->GetRelativeLocation() : FVector::ZeroVector;
		// the same test the game used to hide the old slice's walls at runtime (AXeniaPlanet::OpenSliceWalls, gone with them)
		const bool bWallShape = FMath::Max(Sc.X, Sc.Y) >= 100.f && Sc.Z >= 40.f && FMath::Min(Sc.X, Sc.Y) <= 10.f;
		const bool bAtEdge = FMath::Max(FMath::Abs(L.X), FMath::Abs(L.Y)) > 12000.f;
		const bool bWall = bWallShape && bAtEdge && (S->IsHidden() || (C && !C->IsVisible()) || Mesh.Contains(TEXT("Cube")));
		// the old landing's hand-placed dressing (rocks, mesas, spires, primitive shrubs) sat at the baked terrain's
		// heights: on the procedural ground it floats or sinks, and none of it is matter you can gather
		const bool bDressing = !bAtEdge && (Mesh.StartsWith(TEXT("SM_Rock")) || Mesh.StartsWith(TEXT("SM_Mesa")) || Mesh.StartsWith(TEXT("SM_Spire")) || Mesh == TEXT("Cylinder") || Mesh == TEXT("Sphere"));
		// the painted sky (a giant planet, its ring and a moon far overhead), hidden at runtime since v0.13
		const UMaterialInterface* Mt = C ? C->GetMaterial(0) : nullptr;
		const bool bSky = Mt && (Mt->GetName().StartsWith(TEXT("MI_Planet")) || Mt->GetName().StartsWith(TEXT("MI_Moon")));
		const bool bOld = Mesh == TEXT("SM_Terrain") || Mesh.StartsWith(TEXT("SM_Cave")) || S->ActorHasTag(TEXT("XeniaCave")) || bWall || bDressing || bSky;
		UE_LOG(LogXeniaClean, Display, TEXT("XeniaClean %s %s mesh=%s tags=%s folder=%s at=%s scale=%s"), bOld ? TEXT("REMOVE") : TEXT("keep"), *S->GetName(), *Mesh, *FString::JoinBy(S->Tags, TEXT(","), [](const FName& N) { return N.ToString(); }), *S->GetFolderPath().ToString(), *L.ToCompactString(), *Sc.ToCompactString());
		if (bOld) Gone.Add(S); else ++Kept;
	}
	UE_LOG(LogXeniaClean, Display, TEXT("XeniaClean remove=%d keep=%d dryrun=%d"), Gone.Num(), Kept, bDry ? 1 : 0);
	if (bDry || Gone.Num() == 0) return 0;
	for (AActor* A : Gone)
	{
		W->PersistentLevel->Actors.Remove(A);
		A->MarkAsGarbage();
		A->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	Pkg->MarkPackageDirty();
	const FString File = FPackageName::LongPackageNameToFilename(Map, FPackageName::GetMapPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, W, *File, Args);
	UE_LOG(LogXeniaClean, Display, TEXT("XeniaClean saved=%d file=%s"), bOk ? 1 : 0, *File);
	return bOk ? 0 : 1;
#else
	return 1;
#endif
}
