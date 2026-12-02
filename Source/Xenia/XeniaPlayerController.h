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

	// menu actions
	void PlaySolo();
	void PlayRange();   // the test range (sensitivity and ADS practice)
	void PlayDuelBot();
	void HostCoop();
	void HostDuel();
	void Join(const FString& Address);
	void JoinServer();                // the always-on Xenia world (Xenia::ServerAddress): needs a signed-in account
	// server: who this connection is (from the checked game ticket); empty for LAN / solo games
	FString AccountId, AccountName;
	void OpenAccountScreen();
	void ToMainMenu();
	void QuitXenia();
	void ClosePause();
	void OpenBaseMenu();
	void RefreshPreview();
	void SetPreviewFocus(bool bClose) { bPreviewClose = bClose; }

	FString LocalAddress() const;
	const FString& PublicAddress();   // starts a lookup the first time
	// Windows firewall: is there an inbound rule for this exe? (-1 unknown, 0 no, 1 yes). Fix asks Windows for permission (UAC).
	static int32 FirewallState(bool bRecheck = false);
	static void FixFirewall();
	static FString JoinTarget;        // address of the join in progress (for clearer errors)
	UTexture2D* GetMapTexture();
	EXeniaMode CurrentMode() const;

	bool bMapOpen = false;
	bool bScores = false;
	bool IsMenuOpen() const { return Menu.IsValid(); }

private:
	void OpenMenu(bool bPause);
	void CloseMenu();
	void TogglePause();
	void ToggleMap() { bMapOpen = !bMapOpen; }
	void ScoresDown() { bScores = true; } void ScoresUp() { bScores = false; }
	void SetupShowcase();
	void TickShowcase(float Dt);
	void TickAutopilot(float Dt);
	void TickMenuTour(float Dt);

	TSharedPtr<SXeniaMenu> Menu;
	TSharedPtr<class SWidget> MenuHost;
	UPROPERTY() TObjectPtr<UTexture2D> MapTex;
	UPROPERTY() TObjectPtr<class ACameraActor> ShowCam;
	UPROPERTY() TObjectPtr<class AXeniaCharacter> Preview;
	FVector ShowFocus = FVector::ZeroVector;
	float BaseMenuT = 0.f;
	float ShowT = 0.f, AutoT = 0.f, AutoLogT = 0.f, TourT = 0.f;
	int32 TourStep = 0;
	bool bPreviewClose = false, bAuto = false, bTour = false;
	FString PublicIP;
	bool bIPRequested = false;
};
