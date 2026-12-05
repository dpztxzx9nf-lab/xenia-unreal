// v0.21 THE REAL WORLD. Every placed piece of the world (rocks, mesas and spires, plants and trees, site, ruin and
// vault walls, tin, trim and crystals) is a real object: it has health, it yields what it is made of when you mine
// or harvest it, it breaks into Chaos chunks you can pick up or push, and the change persists on the server for
// everyone until it regrows or restocks.
//
// Built for scale: objects stay instances in (H)ISM components. Nothing is spawned per object. The world is
// generated identically on the server and every client, so an object is just (set, instance index). The server
// keeps per-instance state only for objects that changed; GameState replicates those deltas as a fast array, and
// the server save keeps them across restarts. See docs/world-objects.md.
#pragma once
#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "Subsystems/WorldSubsystem.h"
#include "XeniaObjects.generated.h"

class UInstancedStaticMeshComponent;
class AXeniaCharacter;

namespace XeniaObj
{
	enum EKind : uint8 { K_Rock, K_Bluff, K_Plant, K_Tree, K_Crystal, K_Stone, K_Metal, K_Trim, NumKinds };
	struct FKindInfo
	{
		const TCHAR* Name;
		float HpPerM3, MinHp, MaxHp;
		int32 Tier;          // ore tier it yields (Xenia::OreName)
		float YieldEvery;    // damage per unit mined with the beam
		float GunMul;        // guns and blasts break things; the beam is the mining tool
		float RegrowSec;     // how long a change lasts before it regrows / restocks
		uint8 ChunkMat;      // AXeniaVoxelField material for the Chaos chunks (0 = no chunks, it shreds)
		int32 Chunks;        // up to this many pickup chunks when it breaks
	};
	XENIA_API const FKindInfo& Info(int32 K);
	XENIA_API uint8 KindForIsmName(const FString& Name);
	// the name of the set, the same on every machine (owner location + component name)
	XENIA_API void Register(UInstancedStaticMeshComponent* C, uint8 Kind, const FString& StableName);
	// server: the trace hit a world object -> damage it. True when it was one (so callers skip actor damage).
	XENIA_API bool Damage(const FHitResult& Hit, float Amount, AXeniaCharacter* By, bool bTool);
	XENIA_API int32 Radial(UWorld* W, const FVector& At, float Radius, float Amount, AXeniaCharacter* By);
	// any machine: what the player is looking at ("Rock 64%"), empty when it is not a world object
	XENIA_API FString Describe(const FHitResult& Hit);
}

USTRUCT()
struct FXeniaObjDelta : public FFastArraySerializerItem
{
	GENERATED_BODY()
	UPROPERTY() int32 Set = 0;
	UPROPERTY() int32 Index = 0;
	UPROPERTY() uint8 HpPct = 100;
	UPROPERTY() bool bGone = false;
	void PreReplicatedRemove(const struct FXeniaObjDeltas& A);
	void PostReplicatedAdd(const struct FXeniaObjDeltas& A);
	void PostReplicatedChange(const struct FXeniaObjDeltas& A);
};

USTRUCT()
struct FXeniaObjDeltas : public FFastArraySerializer
{
	GENERATED_BODY()
	UPROPERTY() TArray<FXeniaObjDelta> Items;
	mutable int32 ClientSerial = 0;   // bumped by the replication callbacks on clients
	bool NetDeltaSerialize(FNetDeltaSerializeInfo& P) { return FFastArraySerializer::FastArrayDeltaSerialize<FXeniaObjDelta, FXeniaObjDeltas>(Items, P, *this); }
};
template<> struct TStructOpsTypeTraits<FXeniaObjDeltas> : public TStructOpsTypeTraitsBase2<FXeniaObjDeltas> { enum { WithNetDeltaSerializer = true }; };

// saved on the server (UXeniaSave::WorldObjects)
USTRUCT()
struct FXeniaObjSave
{
	GENERATED_BODY()
	UPROPERTY() int32 Set = 0;
	UPROPERTY() int32 Index = 0;
	UPROPERTY() float Hp = 0.f;
	UPROPERTY() bool bGone = false;
	UPROPERTY() int64 RegrowUtc = 0;
};

UCLASS()
class XENIA_API UXeniaObjects : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	static UXeniaObjects* Get(const UObject* Ctx);
	virtual void OnWorldBeginPlay(UWorld& W) override;
	virtual void Tick(float Dt) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UXeniaObjects, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return !IsTemplate(); }

	void Register(UInstancedStaticMeshComponent* C, uint8 Kind, const FString& StableName);
	// epic biomes: streamed plant tiles come and go. Unregister keeps what was gathered (it is re-applied when the tile
	// comes back); Link makes another component's instance i go and come back with this set's instance i.
	void Unregister(UInstancedStaticMeshComponent* C);
	void Link(UInstancedStaticMeshComponent* Main, UInstancedStaticMeshComponent* Extra);
	bool Damage(UInstancedStaticMeshComponent* C, int32 Index, float Amount, AXeniaCharacter* By, bool bTool, const FVector& At, const FVector& Normal);
	int32 Radial(const FVector& At, float Radius, float Amount, AXeniaCharacter* By);
	FString Describe(UInstancedStaticMeshComponent* C, int32 Index) const;
	int32 KindOf(const UInstancedStaticMeshComponent* C) const;   // XeniaObj::EKind, or -1 when it is not a world object
	void OnDelta(const FXeniaObjDelta& D, bool bRemoved);   // replication callback (clients)

	// test and debug
	int32 NumSets() const { return Sets.Num(); }
	int32 NumInstances() const;
	int32 NumChanged() const { return State.Num(); }
	int32 NumGone() const;
	bool IsGone(UInstancedStaticMeshComponent* C, int32 Index) const;
	float HpOf(UInstancedStaticMeshComponent* C, int32 Index) const;   // server: current hp (max when untouched)
	void ForceRegrowAll();   // test: as if every regrow timer ran out
	void SaveNow();
	UInstancedStaticMeshComponent* FindSet(uint8 Kind, int32 MinInstances) const;   // test helper
	void CheckSupportAround(const FVector& At, float Radius);
	int32 IgniteAt(const FVector& At, float Radius);
	int32 DouseAt(const FVector& At, float Radius);
	int32 NumBurning() const;
	void BurningPoints(TArray<FVector>& Out) const;
	void TickFire(float Dt);
	static void GiveMatter(class AXeniaCharacter* Who, uint8 Kind, int32 N);

private:
	struct FSet { TWeakObjectPtr<UInstancedStaticMeshComponent> C; uint8 Kind = 0; TMap<int32, FTransform> Orig; FString Name;
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Extra; TMap<int32, TArray<FTransform>> ExtraOrig; };   // Extra: parts that go with each instance (a tree's canopy)
	struct FState { float Hp = 0.f, MaxHp = 0.f, Bank = 0.f; bool bGone = false; int64 RegrowUtc = 0; };
	static uint64 Key(int32 Set, int32 I) { return (uint64(uint32(Set)) << 32) | uint32(I); }
	int32 SetOf(const UInstancedStaticMeshComponent* C) const;
	float MaxHpFor(const FSet& S, int32 Index) const;
	FXeniaObjDeltas* Deltas() const;
	void Publish(int32 Set, int32 Index, const FState& St);
	void Unpublish(int32 Set, int32 Index);
	bool ApplyVisual(int32 Set, int32 Index, bool bGone, bool bFx);
	void Restore(int32 Set, int32 Index);
	void Break(FSet& S, int32 Set, int32 Index, AXeniaCharacter* By, const FVector& Normal);
	bool Authority() const;
	TMap<int32, FSet> Sets;
	TMap<const UInstancedStaticMeshComponent*, int32> CompToSet;
	TMap<uint64, FState> State;                 // server
	TMap<uint64, bool> Pending;                 // visuals still to apply (component or instance not there yet): key -> gone
	TMap<uint64, uint8> Pct;                     // clients: last known hp %
	TMap<uint64, int32> ItemOf;                  // server: key -> index in the replicated array
	int32 LastSerial = -1;
	float JoinT = 0.f;
	bool bForceRegrow = false;
	float RegrowT = 0.f, SaveT = 0.f;
	TMap<uint64, float> BurningObj;
	bool bSaveDirty = false, bLoaded = false;
};
