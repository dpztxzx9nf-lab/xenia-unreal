#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaTypes.h"
#include "XeniaBase.generated.h"

class AXeniaCharacter; class UStaticMeshComponent; class UPointLightComponent; class UMaterialInstanceDynamic;

// Claims, base building, production and crafting rules. Pure data + helpers (shared by server, HUD and menu).
namespace XeniaBase
{
	enum EPiece : uint8 { P_Core, P_Floor, P_Wall, P_Door, P_Turret, P_Workbench, P_Drill, P_Refinery, P_Tandem, P_Crate, P_WeaponBench, P_MedStation, NumPieces };
	enum ELayer : uint8 { L_Object, L_Floor, L_Edge };
	constexpr float Cell = 400.f;
	constexpr int32 MaxTier = 5;
	constexpr int32 MaxGear = 6;
	constexpr float CapMinutes = 60.f;            // storage: an hour of output
	constexpr float OfflineMaxSeconds = 4.f * 3600.f;
	constexpr float OfflineRate = 0.5f;           // away, buildings run at half speed
	constexpr float CollectRange = 520.f;
	constexpr float CraftRange = 900.f;           // stand this close to a workbench to forge
	constexpr int32 WorldBenchTier = 2;           // v0.20: public workshops forge up to Rare without a claimed core

	struct FDef
	{
		const TCHAR* Name; const TCHAR* Blurb;
		int32 Cost[4];
		int32 Tier;          // core tier needed
		bool bPair;          // only a pair can build it (both players on the plot)
		int32 PerTier[MaxTier + 1];   // how many you may have at each core tier (index = tier)
	};
	XENIA_API const FDef& Def(int32 T);
	XENIA_API ELayer Layer(int32 T);
	XENIA_API int32 PlotHalf(int32 CoreTier);           // cells from the core to the plot edge
	XENIA_API bool IsProducer(int32 T);
	inline bool IsStation(int32 T)
	{
		return T == P_Workbench || T == P_WeaponBench || T == P_Refinery || T == P_Crate || T == P_MedStation;
	}
	inline const TCHAR* StationVerb(int32 T) { return (T == P_Crate) ? TEXT("open") : TEXT("use"); }

	XENIA_API int32 MaxLevel(int32 T);
	XENIA_API void Rate(int32 T, int32 Level, float Out[4]);   // units per minute, per ore tier
	XENIA_API float RateValue(int32 T, int32 Level);           // stockpile value per minute
	XENIA_API void UpgradeCost(int32 T, int32 Level, int32 Out[4]);   // Level -> Level+1: a few minutes of its own output
	XENIA_API void CoreCost(int32 ToTier, int32 Out[4]);
	XENIA_API bool CorePair(int32 ToTier);
	XENIA_API int32 CostValue(const int32 C[4]);
	XENIA_API FString CostText(const int32 C[4]);
	XENIA_API float Cap(int32 T, int32 Level, int32 Tier);   // storage cap per ore tier
	// crafting
	XENIA_API void GunCost(int32 Rarity, int32 Out[4]);
	XENIA_API int32 GunTier(int32 Rarity);              // core tier needed to forge this rarity
	XENIA_API void AmmoCost(int32 Out[4]);
	XENIA_API void RoundsCost(int32 Out[4]);                        // one ammo box (Xenia::AmmoBoxRounds)
	XENIA_API void BeamRepairCost(float Wear, int32 Out[4]);         // more worn, more ore
	XENIA_API void GearCost(int32 Kind, int32 Level, int32 Out[4]);
	XENIA_API const TCHAR* GearName(int32 Kind);
	XENIA_API const TCHAR* GearBlurb(int32 Kind);
	// health: raids damage pieces; the mining beam (or REPAIR ALL) fixes them for Ferrite
	XENIA_API float MaxHP(int32 T, int32 CoreTier);
	// v0.22: every piece is made of a material from the one matter table (wood burns, metal does not)
	XENIA_API uint8 PieceMat(int32 T);
	constexpr float PieceBurnScale = 5.f;     // a piece burns this many times longer than one cell of its material
	constexpr float SnapRange = 320.f;       // soft snap looks this far for a piece to line up with
	constexpr float RepairPerFe = 20.f;    // HP per Ferrite
	constexpr float RepairRate = 90.f;     // HP per second under the beam
	constexpr float EmberRoundsSeconds = 240.f;
	constexpr float EmberRoundsMult = 1.2f;
}

// One building on the plot. Replicated; the server owns production, doors and turrets.
UCLASS()
class XENIA_API AXeniaPiece : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPiece();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) uint8 Type = 0;
	UPROPERTY(Replicated) bool bWorld = false;   // v0.20: a public workshop piece, not on a plot
	UPROPERTY(Replicated) bool bPlace = false;   // v0.24: a town/landmark piece; real matter, can be broken
	UPROPERTY(Replicated) int32 CellX = 0;
	UPROPERTY(Replicated) int32 CellY = 0;
	UPROPERTY(Replicated) uint8 Rot = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Level) uint8 Level = 1;
	UPROPERTY(Replicated) TArray<float> Stored;   // waiting to be collected (producers)
	UPROPERTY(Replicated) float AimYaw = 0.f;     // turret head
	UPROPERTY(Replicated) float HP = -1.f;        // -1 until set (full)
	UPROPERTY(Replicated) bool bFree = false;     // v0.22: placed free-form
	float BurnT = -1.f;                           // server: seconds alight (-1 = not burning)
	bool IsBurning() const { return BurnT >= 0.f; }
	uint8 Mat() const { return XeniaBase::PieceMat(Type); }
	float MaxHP() const;
	float HPFrac() const { const float M = MaxHP(); return HP < 0.f ? 1.f : FMath::Clamp(HP / FMath::Max(M, 1.f), 0.f, 1.f); }
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	UFUNCTION(NetMulticast, Unreliable) void MulticastHit(FVector_NetQuantize At, bool bRepair);

	float StoredTotal() const;
	void BuildVisual();
	static AXeniaPiece* SpawnWorld(UWorld* W, uint8 Type, const FVector& At, float Yaw);
	static AXeniaPiece* SpawnPlace(UWorld* W, uint8 Type, const FVector& At, float Yaw);  // v0.24 town pieces
	UFUNCTION() void OnRep_Level() { BuildVisual(); }
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantize To);
	UFUNCTION(NetMulticast, Unreliable) void MulticastCollect(uint8 Tier, int32 N);

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Spin;     // drill bit / refinery ring / turret head
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Panel;    // door panel
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Pile;     // produced ore heap
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMID;
	UStaticMeshComponent* Add(class UStaticMesh* M, const FVector& Loc, const FVector& Scale, const FRotator& R, UMaterialInterface* Mat, bool bCollide = true);
	float T = 0.f, ShotCd = 0.f, ScanT = 0.f, DoorOpen = 0.f, CollectT = 0.f, PulseT = 0.f;
	TWeakObjectPtr<AActor> TurretTarget;
	void TickProduction(float Dt);
	void TickTurret(float Dt);
	void TickDoor(float Dt);
};

// Local-only outline shown while placing (12 glowing edges of the piece's box).
UCLASS()
class XENIA_API AXeniaGhost : public AActor
{
	GENERATED_BODY()
public:
	AXeniaGhost();
	void Show(const FVector& Center, const FVector& HalfSize, float Yaw, bool bOk);
private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Edges;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Mat;
	bool bLastOk = true;
};

// The claim: one per world (the host's plot). Replicated so the second player sees the same base.
UCLASS()
class XENIA_API AXeniaBase : public AActor
{
	GENERATED_BODY()
public:
	AXeniaBase();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	static AXeniaBase* Get(const UWorld* W);

	UPROPERTY(Replicated) bool bClaimed = false;
	UPROPERTY(Replicated) FVector_NetQuantize Center;
	UPROPERTY(Replicated) int32 CoreTier = 0;
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> Sites;   // good places to claim (map markers)
	UPROPERTY(Replicated) FString OfflineReport;
	UPROPERTY(Replicated) float OfflineReportUntil = 0.f;
	// raids: Rattler night. 0 idle, 1 warning (the horde is coming), 2 attacking
	UPROPERTY(Replicated) uint8 RaidState = 0;
	UPROPERTY(Replicated) float RaidAt = 0.f;        // server time: warning -> attack, or attack time-out
	UPROPERTY(Replicated) int32 RaidWave = 0;
	UPROPERTY(Replicated) int32 RaidWaves = 3;
	UPROPERTY(Replicated) int32 RaidLeft = 0;        // raiders alive
	UPROPERTY(Replicated) int32 RaidNum = 0;         // raids so far this session
	UPROPERTY(Replicated) float NextRaidAt = 0.f;    // server time of the next warning (HUD countdown)
	UPROPERTY(Replicated) float Night = 0.f;
	UPROPERTY(Replicated) FString RaidResult;
	UPROPERTY(Replicated) float RaidResultUntil = 0.f;
	void StartRaidWarning(float Seconds = 30.f);     // server (also the test hook)
	// always-on server: raids keep coming while nobody is online (less often); the results wait for the next player
	bool bAutoRaids = true;
	int32 RaidBroken = 0, RaidStolen = 0;            // v0.12 raid alerts: this raid so far (server)

	// geometry
	FVector CellWorld(int32 X, int32 Y) const { return FVector(Center.X + X * XeniaBase::Cell, Center.Y + Y * XeniaBase::Cell, Center.Z); }
	FIntPoint CellOf(const FVector& P) const { return FIntPoint(FMath::RoundToInt((P.X - Center.X) / XeniaBase::Cell), FMath::RoundToInt((P.Y - Center.Y) / XeniaBase::Cell)); }
	bool InPlot(int32 X, int32 Y) const { const int32 H = XeniaBase::PlotHalf(FMath::Max(CoreTier, 1)); return FMath::Abs(X) <= H && FMath::Abs(Y) <= H; }
	bool OnPlot(const FVector& P, float Margin = 0.f) const;
	static void Canon(uint8 Type, int32& X, int32& Y, uint8& Rot);   // edge pieces: (cell, side) -> one key per edge
	void PieceTransform(uint8 Type, int32 X, int32 Y, uint8 Rot, FVector& Loc, float& Yaw) const;
	static FVector GhostHalf(uint8 Type);
	AXeniaPiece* FindAt(uint8 Type, int32 X, int32 Y, uint8 Rot) const;
	// v0.22 free-form building: any spot on the plot, any angle, as long as it rests on something solid
	static FBox PieceBox(uint8 Type, const FVector& Loc, float Yaw, float Grow = 0.f);
	static FBox PieceBoxOf(const AXeniaPiece* P, float Grow = 0.f);
	void FreeTransform(uint8 Type, const FVector& Hit, float Yaw, bool bSnap, FVector& OutLoc, float& OutYaw) const;
	bool CheckBuildFree(const AXeniaCharacter* By, uint8 Type, const FVector& Loc, float Yaw, FString& Why) const;   // no cost check
	bool RestsOnGround(uint8 Type, const FVector& Loc, float Yaw) const;
	// fire and support (server)
	int32 IgniteAt(const FVector& At, float Radius);
	int32 DouseAt(const FVector& At, float Radius);
	int32 NumBurning() const;
	void BurningPoints(TArray<FVector>& Out) const;
	void AdvanceFire(float Sec);
	int32 CheckPieceSupport();
	void BreakPiece(AXeniaPiece* P, const TCHAR* Why);
	int32 Count(uint8 Type) const;
	bool CanClaim(const FVector& At, FString& Why, FVector* OutCenter = nullptr) const;
	bool CanClaimAt(const FVector& At, FString& Why, FVector* OutCenter, int32 Relax) const;
	bool CheckBuild(const AXeniaCharacter* By, uint8 Type, int32 X, int32 Y, uint8 Rot, FString& Why) const;   // no cost check
	bool PairPresent(FString& Why) const;
	float Income(float PerTier[4]) const;   // value per minute (and units per tier)
	// the tycoon line: the nearest affordable-soon upgrade
	FString NextGoal(const int32 Bank[4]) const;

	// server
	bool TryClaim(AXeniaCharacter* By, const FVector& At, FString& Msg);
	bool TryBuild(AXeniaCharacter* By, uint8 Type, int32 X, int32 Y, uint8 Rot, FString& Msg);
	AXeniaPiece* TryBuildFree(AXeniaCharacter* By, uint8 Type, const FVector& Loc, float Yaw, FString& Msg);
	bool TryRemove(AXeniaCharacter* By, AXeniaPiece* P, FString& Msg);
	bool TryUpgrade(AXeniaCharacter* By, AXeniaPiece* P, FString& Msg);
	bool TryCoreUp(AXeniaCharacter* By, FString& Msg);
	void SaveNow();
	// damage and repair (server)
	int32 RepairAllCost() const;   // Ferrite to fix everything
	bool TryRepairAll(AXeniaCharacter* By, FString& Msg);
	void BeamRepair(AXeniaCharacter* By, AXeniaPiece* P, float Dt);
	void OnPieceBroken(AXeniaPiece* P);
	void OnCoreDown();
	void CoreDownRaid();
	void RaidResupply();   // v0.13: ammo for the defenders at every wave   // raids: the core fell
	float RepairAccum = 0.f;

	UPROPERTY() TArray<TObjectPtr<AXeniaPiece>> Pieces;   // server list (clients iterate actors)
private:
	AXeniaPiece* SpawnPiece(const FXeniaBasePiece& D);
	void TickPieceFire(float Dt);
	float PieceFireT = 0.f;
	bool bSupportDirty = false;
	void Load();
	void FindSites();
	float SaveT = 10.f;
	bool bHostSave = false;
	// raid director (server)
	void TickRaid(float Dt);
	void SpawnWave();
	void EndRaid(bool bHeld);
	TArray<TWeakObjectPtr<class AXeniaRattler>> Raiders;
	float WaveT = 0.f, QuietT = 0.f; int32 QuietN = -1;
	int32 RaidHumans() const;
	bool bRaidLost = false;
	bool bAwayGap = false;
};
