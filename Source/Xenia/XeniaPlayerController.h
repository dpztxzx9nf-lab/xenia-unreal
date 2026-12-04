#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "XeniaTypes.h"
#include "XeniaPlayerController.generated.h"

class SXeniaMenu; class UTexture2D;

UCLASS()
class XENIA_API AXeniaPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AXeniaPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float Dt) override;
	virtual void SetupInputComponent() override;
	virtual void AcknowledgePossession(APawn* P) override;
	void InjectW(bool bDown);

	// v0.23 playtest helpers (Development builds only; the console is off in Shipping).
	// XWarp landing | marigold | gilder | spire | vault | burrows | shelf | canyon | hive | buggy | skiff | <x_m> <y_m>
	UFUNCTION(Exec) void XWarp(const FString& Where);
	UFUNCTION(Exec) void XDark(float V);        // 0 day .. 1 night, -1 back to the clock
	UFUNCTION(Exec) void XGod(int32 On);
	UFUNCTION(Exec) void XKill();
	UFUNCTION(Exec) void XWeather(const FString& What);   // v0.24: clear | rain | storm | auto
	bool bXGod = false;

	// menu actions
	void JoinServer();                // the always-on Xenia world (Xenia::ServerAddress): needs a signed-in account
	// server: who this connection is (from the checked game ticket); empty on the menu or the test range
	FString AccountId, AccountName;
	void OpenAccountScreen();
	void ToMainMenu(bool bKeepRejoin = false);   // bKeepRejoin: the game itself is leaving a restarting server and will join again
	void QuitXenia();
	void ClosePause();
	void OpenBaseMenu();
	void OpenInventory();
	void OpenStation(int32 Type, AActor* What);   // v0.10: E on a station or capsule opens the inventory beside it
	int32 StationType = -1; TWeakObjectPtr<AActor> StationActor; float StationOpenedT = 0.f;
	void RefreshPreview();
	void SetPreviewFocus(bool bClose) { bPreviewClose = bClose; }

	UTexture2D* GetMapTexture();
	void TickMapBuild();
	// v0.13+: the whole-world map (10 x 10 km, regions and sea), built from the planet maths a few rows a frame
	UTexture2D* GetWorldMapTexture();
	void TickWorldMapBuild();
	bool bWorldMap = false;   // the open map shows the whole world (M cycles: local -> world -> closed)
	EXeniaMode CurrentMode() const;

	bool bMapOpen = false;
	bool bScores = false;
	bool IsMenuOpen() const { return Menu.IsValid(); }

private:
	void OpenMenu(bool bPause);
	void CloseMenu();
	void TogglePause();
	void ToggleMap();
	void ScoresDown() { bScores = true; } void ScoresUp() { bScores = false; }
	void ToggleInventory();
	uint32 InvSeen = 0; float InvMenuT = 0.f;
	void SetupShowcase();
	void TickShowcase(float Dt);
	void TickAutopilot(float Dt);
	void TickMenuTour(float Dt);

	TSharedPtr<SXeniaMenu> Menu;
	TSharedPtr<class SWidget> MenuHost;
	UPROPERTY() TObjectPtr<UTexture2D> MapTex;
	TArray<float> MapHgt;
	int32 MapBuildRow = -1;
	UPROPERTY() TObjectPtr<UTexture2D> WorldMapTex;
	TArray<FColor> WorldPx;
	int32 WorldBuildRow = -1;
	static constexpr int32 WorldMapRes = 256;   // -1 idle, 0..N building, N done and waiting to upload
	static constexpr int32 MapRes = 96;   // v0.10: 96^2 traces, built a few rows per tick (was a 192^2 hitch)
	UPROPERTY() TObjectPtr<class ACameraActor> ShowCam;
	UPROPERTY() TObjectPtr<class AXeniaCharacter> Preview;
	FVector ShowFocus = FVector::ZeroVector;
	float BaseMenuT = 0.f;
	float ShowT = 0.f, AutoT = 0.f, AutoLogT = 0.f, TourT = 0.f;
	int32 TourStep = 0;
	bool bPreviewClose = false, bAuto = false, bTour = false;
};
