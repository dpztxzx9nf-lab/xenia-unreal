#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "XeniaTypes.h"
#include "XeniaGameMode.generated.h"

UCLASS()
class XENIA_API AXeniaGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AXeniaGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	// always-on server: only signed-in players (a valid game ticket in the join URL) get in
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;
	bool IsServerWorld() const { return bServerWorld; }

	EXeniaMode Mode = EXeniaMode::Menu;
	void OnCharacterKilled(class AXeniaCharacter* Victim, AActor* Causer);
	void RespawnSpot(class AXeniaCharacter* Who, FVector& OutLoc, float& OutYaw);
	void SendRaidNews(class AXeniaCharacter* Ch, const FString& Acct);   // v0.12 raid alerts on join
	int32 HumanCount() const;
	float RattlerScale() const;
	bool GroundAt(const FVector2D& XY, FVector& Out) const;
	bool FindSafeSpawn(FVector& OutLoc, float& OutYaw) const;   // v0.24: random safe land, not the landing
	// knee-to-waist water you can walk to from At (no deep water or cliff on the way); spawns prefer land with one
	bool WadingWaterNear(const FVector& At, float Range, FVector* OutWater = nullptr) const;
	static constexpr float SpawnWaterRange = 30000.f;
	bool IsAutomatedTest() const;
	bool bQuietTest = false;   // -XeniaGunTest runs without Rattlers
	void ReportNoise(const FVector& Loc, float Radius, AActor* Source);
	float TestArmor() const { return (bCampTest || bCaveTest || bBaseTest) ? 0.3f : 1.f; }   // -XeniaCampTest: the autopilot survives long enough to clear camps
private:
	class AXeniaGameState* XGS() const;
	bool bServerWorld = false;      // always-on headless server (-XeniaServer or a dedicated build)
	float LedgerT = 30.f;
	void WriteAllLedgers();
	// restart with a warning: the deploy script drops <control dir>/restart-request (seconds, default 60)
	void TickRestart(float Dt);
	// v0.8 admin console: one command per line in <control dir>/admin-cmd (players, kick, ban, unban, give, remove,
	// restore, announce); results go to <control dir>/admin-out and the log ("XeniaAdmin ...")
	void TickAdmin(float Dt);
public:
	FString RunAdmin(const FString& Line);
private:
	class AXeniaCharacter* FindPlayer(const FString& Who) const;
	void SealAllCapsules();
	float AdminCheckT = 1.f;
	FString ControlDir() const;
	// v0.7 server health + idle: one XeniaHealth line a minute; the world ticks slower and drops roaming Rattlers while nobody is on
	void TickHealth(float Dt);
	void TickIdle(float Dt);
	int32 RealHumans() const;
	double HealthWorkSum = 0.0, HealthWorkMax = 0.0, HealthFrameSum = 0.0, HealthFrameMax = 0.0; int32 HealthFrames = 0; float HealthT = 60.f;
	float EmptyT = 0.f; int32 IdleFpsCap = 0;
	float RestartCheckT = 1.f, RestartLeft = -1.f;
	int32 RestartWarned = 1 << 30;
	bool IsHeadlessHost(const AController* C) const;
	int32 SpawnIndex = 0;
public:
	void SpawnRattler(bool bFar);   // v0.16: public for the test
	int32 RoamerCap(const FVector& At) const;   // DESIGN item 1: roamers allowed around a player here (3 by town .. 9 far out)
private:
	void WriteLagResults();

	void TickDemo(float Dt);
	void TickCampTest(float Dt);
	void SpawnCamps();
	void SpawnCaves();
	void SpawnVoxelField();
	void SpawnPlanet();
	void SpawnLootRun();   // v0.11: rocket pads, the Ashfall Vault (portal inside) and the small ruins
	void TickDeferredSpawn();
	int32 CampSpawnI = -1;
	int32 RattlerLeft = 0, RattlerPair = 0;
	bool bDeferBase = false;
	void TickBaseTest(float Dt);
	void BaseView(class AXeniaCharacter* P, class APlayerController* PC, class AXeniaBase* B);
	bool bBaseTest = false, bRaidTest = false;
	void TickRaidTest(class AXeniaCharacter* P, class APlayerController* PC, class AXeniaBase* B);
	TWeakObjectPtr<class AXeniaPiece> RepairPiece; int32 BankBefore = 0;
	int32 BaseStep = 0; float BaseStepT = 0.f, BaseT = 0.f;
	FVector BaseVantage = FVector::ZeroVector;
	bool bCaveTest = false;
	bool bCampTest = false;
	int32 TestCamp = 0, TestCleared = 0;
	float TestIdleT = 0.f, TestStuckT = 0.f;
	bool bTestWasDead = false, bTestStarted = false;
	FVector TestLastPos = FVector::ZeroVector;
	bool bDemo = false;
	float DemoT = 0.f, DemoLogT = 0.f;
	float RespawnT = 0.f;
	int32 TargetRattlers = 6;
	// optional input-lag self test (-XeniaLagTest), same method as the earlier engine test
	enum class EPhase : uint8 { Off, Warmup, IdleWait, ArmPending, Armed, Done };
	EPhase Phase = EPhase::Off;
	int32 IdleLeft = 2;
	float Warm = 2.f;
	bool bMoved = false;
	double LagT0 = 0.0;
	FVector RestLocation = FVector::ZeroVector;
	TArray<double> SamplesMs;
};
