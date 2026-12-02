#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Styling/SlateBrush.h"

class AXeniaPlayerController; class SBox;

// Main menu and in-game pause menu, built in C++ Slate (no Blueprint assets to maintain).
class SXeniaMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXeniaMenu) : _bPause(false) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AXeniaPlayerController>, Owner)
		SLATE_ARGUMENT(bool, bPause)
	SLATE_END_ARGS()

	enum class EScreen : uint8 { Main, Invite, Duel, Loadout, Character, Map, Pause, Base, Settings, Account, Controls };

	void Construct(const FArguments& Args);
	void Show(EScreen S);
	void Back();
	void Refresh() { Show(Screen); }
	EScreen Current() const { return Screen; }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& G, const FKeyEvent& E) override;

private:
	TSharedRef<SWidget> BuildMain();
	TSharedRef<SWidget> BuildInvite();
	TSharedRef<SWidget> BuildDuel();
	TSharedRef<SWidget> BuildLoadout();
	TSharedRef<SWidget> BuildCharacter();
	TSharedRef<SWidget> BuildMap();
	TSharedRef<SWidget> BuildPause();
	TSharedRef<SWidget> BuildBase();
	TSharedRef<SWidget> BuildSettings();
	TSharedRef<SWidget> BuildAccount();
	TSharedRef<SWidget> BuildControls();
	virtual void Tick(const FGeometry& G, const double Now, const float Dt) override;
	TSharedRef<SWidget> Panel(const FString& Title, TSharedRef<SWidget> Body, float Width = 980.f);

	TWeakObjectPtr<AXeniaPlayerController> Owner;
	TSharedPtr<SBox> Root;
	EScreen Screen = EScreen::Main;
	bool bPause = false;
	FSlateBrush MapBrush;
	FString JoinText;
	FString Copied;
	FString JoinStatus, FwStatus;
	int32 RebindAction = -1;   // Settings: waiting for a key press for this action (-1 = none)
	FString SettingsNote;
	// Account page (the strings survive re-layouts; codes are cleared once used)
	FString AcctEmail, AcctCode, AcctName, NewName, NewEmail, NewEmailCode;
	bool bCodeSent = false, bEmailCodeSent = false;
	uint32 SeenAcctVersion = 0;
	static bool bShowPublicIP;   // hidden by default so it never ends up on a stream
};
