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

	enum class EScreen : uint8 { Main, Loadout, Character, Map, Pause, Base, Settings, Account, Controls, Inventory };

	void Construct(const FArguments& Args);
	void Show(EScreen S);
	void Back();
	void Refresh() { Show(Screen); }
	EScreen Current() const { return Screen; }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& G, const FKeyEvent& E) override;
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnDrop(const FGeometry& G, const FDragDropEvent& E) override;
	bool TryRebind(const FKey& K);

private:
	TSharedRef<SWidget> BuildMain();
	TSharedRef<SWidget> BuildLoadout();
	TSharedRef<SWidget> BuildCharacter();
	TSharedRef<SWidget> BuildMap();
	TSharedRef<SWidget> BuildPause();
	TSharedRef<SWidget> BuildBase();
	TSharedRef<SWidget> BuildSettings();
	TSharedRef<SWidget> BuildAccount();
	TSharedRef<SWidget> BuildControls();
	TSharedRef<SWidget> BuildInventory();
	virtual void Tick(const FGeometry& G, const double Now, const float Dt) override;
	TSharedRef<SWidget> Panel(const FString& Title, TSharedRef<SWidget> Body, float Width = 980.f);

	TWeakObjectPtr<AXeniaPlayerController> Owner;
	TSharedPtr<SBox> Root;
	EScreen Screen = EScreen::Main;
	bool bPause = false;
	FSlateBrush MapBrush;
	int32 RebindAction = -1;   // Controls: waiting for a key or mouse button (-1 = none)
	double RebindMouseOkAt = 0.0;
	FString SettingsNote;
	// Account page (the strings survive re-layouts; codes are cleared once used)
	FString AcctEmail, AcctCode, AcctName, NewName, NewEmail, NewEmailCode;
	bool bCodeSent = false, bEmailCodeSent = false;
	uint32 SeenAcctVersion = 0;
	int32 InvPick = -1;
	int32 InvHover = -1;  // v0.10: inventory slot under the mouse (Q drops it)   // Inventory: slot picked up to move (-1 = none)
	int32 BenchTab = 0;
};
