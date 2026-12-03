#include "XeniaMenu.h"
#include "XeniaExtract.h"
#include "Framework/Application/SlateApplication.h"
#include "XeniaUpdate.h"
#include "XeniaPlayerController.h"
#include "XeniaSave.h"
#include "XeniaTypes.h"
#include "XeniaGameState.h"
#include "XeniaOreNode.h"
#include "XeniaCaveData.h"
#include "XeniaCamp.h"
#include "XeniaBase.h"
#include "XeniaSettings.h"
#include "XeniaCharacter.h"
#include "XeniaAccount.h"
#include "XeniaFeel.h"
#include "XeniaIcons.h"
#include "XeniaBag.h"
#include "Input/DragAndDrop.h"
#include "GameFramework/PlayerState.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCanvas.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "HAL/PlatformApplicationMisc.h"

namespace XUI
{
	static const FLinearColor Ink(0.015f, 0.018f, 0.03f, 0.86f);
	static const FLinearColor Card(0.05f, 0.06f, 0.09f, 0.9f);
	static const FLinearColor CardHover(0.09f, 0.14f, 0.19f, 0.96f);
	static const FLinearColor Cyan(0.25f, 0.95f, 1.f);
	static const FLinearColor Orange(1.f, 0.58f, 0.12f);
	static const FLinearColor Txt(0.93f, 0.95f, 0.98f);
	static const FLinearColor Dim(0.62f, 0.67f, 0.74f);
	static const FLinearColor Red(1.f, 0.35f, 0.25f);

	static FSlateFontInfo Font(int32 Size, bool bBold = true) { return XeniaFeel::MenuFont(Size, bBold); }

	// 0 normal, 1 primary, 2 selected, 3 danger
	static const FButtonStyle& Style(int32 Kind)
	{
		static FButtonStyle S[4];
		static bool bInit = false;
		if (!bInit)
		{
			bInit = true;
			auto Make = [](const FLinearColor& N, const FLinearColor& H, const FLinearColor& O, float W)
			{
				return FButtonStyle()
					.SetNormal(FSlateRoundedBoxBrush(N, 8.f, O, W))
					.SetHovered(FSlateRoundedBoxBrush(H, 8.f, FLinearColor(O.R, O.G, O.B, FMath::Min(1.f, O.A + 0.45f)), W + 1.f))
					.SetPressed(FSlateRoundedBoxBrush(H * 0.8f, 8.f, O, W))
					.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
			};
			S[0] = Make(Card, CardHover, FLinearColor(1, 1, 1, 0.12f), 1.f);
			S[1] = Make(FLinearColor(0.04f, 0.10f, 0.13f, 0.92f), FLinearColor(0.07f, 0.2f, 0.25f, 0.97f), FLinearColor(0.25f, 0.95f, 1.f, 0.55f), 1.5f);
			S[2] = Make(FLinearColor(0.07f, 0.2f, 0.24f, 0.95f), FLinearColor(0.09f, 0.26f, 0.3f, 0.98f), FLinearColor(0.25f, 0.95f, 1.f, 0.95f), 2.5f);
			S[3] = Make(Card, FLinearColor(0.25f, 0.07f, 0.05f, 0.95f), FLinearColor(1.f, 0.35f, 0.25f, 0.35f), 1.f);
		}
		return S[Kind];
	}

	static const FSlateBrush* PanelBrush() { static FSlateRoundedBoxBrush B(Ink, 14.f, FLinearColor(1, 1, 1, 0.08f), 1.f); return &B; }
	static const FSlateBrush* TagBrush() { static FSlateRoundedBoxBrush B(FLinearColor(0, 0, 0, 0.7f), 6.f); return &B; }
	static const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	static TSharedRef<STextBlock> Label(const FString& S, int32 Size, const FLinearColor& C = Txt, bool bBold = true, bool bWrap = false)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).ColorAndOpacity(FSlateColor(C)).AutoWrapText(bWrap)
			.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f));
	}

	static TSharedRef<SWidget> Button(const FString& Text, TFunction<void()> Click, float W, float H, int32 Kind = 0, int32 Size = 18)
	{
		return SNew(SBox).WidthOverride(W).HeightOverride(H)
		[
			SNew(SButton).ButtonStyle(&Style(Kind)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[ Label(Text, Size, Kind == 3 ? Red : Txt) ]
		];
	}

	static TSharedRef<SWidget> BigCard(const FString& Badge, const FString& Title, const FString& Sub, TFunction<void()> Click, float W = 430.f, float H = 196.f, int32 Kind = 1)
	{
		return SNew(SBox).WidthOverride(W).HeightOverride(H)
		[
			SNew(SButton).ButtonStyle(&Style(Kind)).ContentPadding(FMargin(26, 20)).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Label(Badge, 13, Orange) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 8)[ Label(Title, 36, Txt) ]
				+ SVerticalBox::Slot().FillHeight(1.f)[ Label(Sub, 15, Dim, false, true) ]
			]
		];
	}

	static TSharedRef<SWidget> Bar(const FString& Name, float V)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(92)[ Label(Name, 11, Dim) ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(150).HeightOverride(7)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(1, 1, 1, 0.12f)) ]
					+ SOverlay::Slot().HAlign(HAlign_Left)[ SNew(SBox).WidthOverride(150 * FMath::Clamp(V, 0.f, 1.f))[ SNew(SImage).Image(White()).ColorAndOpacity(Cyan) ] ]
				]
			];
	}

	static TSharedRef<SWidget> Rule() { return SNew(SBox).HeightOverride(2)[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.25f, 0.95f, 1.f, 0.45f)) ]; }
	static TSharedRef<SWidget> Gap(float W, float H = 0.f) { return SNew(SSpacer).Size(FVector2D(W, H)); }
}
using namespace XUI;

void SXeniaMenu::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	bPause = Args._bPause;
	ChildSlot[ SAssignNew(Root, SBox) ];
	Show(bPause ? EScreen::Pause : EScreen::Main);
}

void SXeniaMenu::Show(EScreen S)
{
	Screen = S;
	if (S != EScreen::Settings && S != EScreen::Controls) { RebindAction = -1; SettingsNote.Reset(); }
	if (Owner.IsValid()) Owner->SetPreviewFocus(S == EScreen::Character);
	switch (S)
	{
	case EScreen::Loadout: Root->SetContent(BuildLoadout()); break;
	case EScreen::Character: Root->SetContent(BuildCharacter()); break;
	case EScreen::Map: Root->SetContent(BuildMap()); break;
	case EScreen::Pause: Root->SetContent(BuildPause()); break;
	case EScreen::Base: Root->SetContent(BuildBase()); break;
	case EScreen::Settings: Root->SetContent(BuildSettings()); break;
	case EScreen::Controls: Root->SetContent(BuildControls()); break;
	case EScreen::Inventory: Root->SetContent(BuildInventory()); break;
	case EScreen::Account: Root->SetContent(BuildAccount()); if (XeniaAccount::IsSignedIn() && !XeniaAccount::IsBusy() && XeniaAccount::Devices().Num() == 0) XeniaAccount::FetchDevices(); break;
	default: Root->SetContent(BuildMain()); break;
	}
}

void SXeniaMenu::Back()
{
	if (Screen == EScreen::Account || Screen == EScreen::Controls) { Show(EScreen::Settings); return; }
	if (bPause) { if (Screen == EScreen::Pause || Screen == EScreen::Base || Screen == EScreen::Inventory) { if (Owner.IsValid()) Owner->ClosePause(); } else Show(EScreen::Pause); return; }
	if (Screen != EScreen::Main) Show(EScreen::Main);
}

bool SXeniaMenu::TryRebind(const FKey& K)
{
	if (RebindAction < 0) return false;
	if (K == EKeys::Escape) { RebindAction = -1; SettingsNote = TEXT("Rebind cancelled."); Refresh(); return true; }
	FString Why;
	if (XeniaSettings::CanBind(K, Why))
	{
		XeniaSettings::SetKey(RebindAction, K);
		SettingsNote = FString::Printf(TEXT("%s is now %s. If that key was already used, the two actions swapped."), XeniaSettings::ActionName(RebindAction), *K.GetDisplayName().ToString());
		RebindAction = -1;
	}
	else SettingsNote = Why;
	Refresh();
	return true;
}

FReply SXeniaMenu::OnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	if ((Screen == EScreen::Settings || Screen == EScreen::Controls) && RebindAction >= 0)
	{
		TryRebind(E.GetKey());
		return FReply::Handled();
	}
	if (E.GetKey() == EKeys::Escape) { Back(); return FReply::Handled(); }
	if (E.GetKey() == EKeys::Tab && Screen == EScreen::Inventory) { if (Owner.IsValid()) Owner->ClosePause(); return FReply::Handled(); }
	if (Screen == EScreen::Inventory && Owner.IsValid())
	{
		// v0.10: Q drops what the mouse is over; E (your use key) closes a station again
		if (E.GetKey() == EKeys::Q && InvHover >= 0) { if (AXeniaCharacter* P = Cast<AXeniaCharacter>(Owner->GetPawn())) P->DoDropItem(InvHover); InvHover = -1; return FReply::Handled(); }
		if (E.GetKey() == XeniaSettings::GetKey(XeniaSettings::Beam) && Owner->StationType >= 0) { Owner->ClosePause(); return FReply::Handled(); }
	}
	return FReply::Unhandled();
}

FReply SXeniaMenu::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	if ((Screen == EScreen::Settings || Screen == EScreen::Controls) && RebindAction >= 0)
	{
		if (RebindMouseOkAt > 0.0 && FSlateApplication::Get().GetCurrentTime() < RebindMouseOkAt) return FReply::Handled();
		TryRebind(E.GetEffectingButton());
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

TSharedRef<SWidget> SXeniaMenu::Panel(const FString& Title, TSharedRef<SWidget> Body, float Width)
{
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(64, 40))
		[
			SNew(SBox).WidthOverride(Width)
			[
				SNew(SBorder).BorderImage(PanelBrush()).Padding(FMargin(36, 30))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Label(Title, 36) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 22)[ Rule() ]
					+ SVerticalBox::Slot().AutoHeight()[ Body ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 0).HAlign(HAlign_Left)
					[ Button(bPause && (Screen == EScreen::Pause || Screen == EScreen::Base || Screen == EScreen::Inventory) ? TEXT("CLOSE  (Esc)") : TEXT("BACK  (Esc)"), [this]() { Back(); }, 190, 50) ]
				]
			]
		];
}

TSharedRef<SWidget> SXeniaMenu::BuildMain()
{
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	const FXeniaLoadout& L = UXeniaSave::Get()->Loadout;
	const FString Profile = FString::Printf(TEXT("%s   |   %s   |   %s"), *L.Name, L.bLootGun ? *Xenia::GunName(L.Gun) : Xenia::Weapon(L.Weapon).Name, Xenia::PerkName(L.Perk));
	FString& Notice = UXeniaSave::PendingNotice();
	const FString NoticeNow = Notice; Notice.Reset();
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left)[ SNew(SBox).WidthOverride(1000)[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0, 0, 0, 0.38f)) ] ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(70, 56))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("XENIA"), 104, FLinearColor(0.85f, 0.98f, 1.f)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 0, 0)[ Label(TEXT("FRONTIER PLANET   -   MINE ORE, HUNT RATTLERS, ONE SHARED WORLD"), 15, Dim) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 4, 0, 0)[ Label(FString::Printf(TEXT("VERSION %s"), Xenia::Version), 13, Dim) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 4, 0, 0)[ SNew(STextBlock).Font(Font(14)).ColorAndOpacity(FSlateColor(Cyan)).Text_Lambda([]() { return FText::FromString(XeniaUpdate::StatusText()); }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 18, 0, 0)[ Label(Profile, 15, Orange) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 12, 0, 0)[ Label(NoticeNow, 15, Red, true, true) ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(70, 0, 0, 64))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ BigCard(TEXT("ONLINE  -  ALWAYS ON  -  EVERYBODY IN ONE WORLD"), TEXT("JOIN XENIA"), XeniaAccount::IsSignedIn() ? FString::Printf(TEXT("Play as %s. Everyone plays in the same always-on world: mine, hunt Rattlers and build with whoever is on. Your base keeps producing - and keeps getting raided - while you're away."), XeniaAccount::Name().IsEmpty() ? TEXT("you") : *XeniaAccount::Name()) : FString(TEXT("Everyone plays in the same always-on world. First time: sign in with your email (no password), then you're in.")), [O]() { if (O.IsValid()) { UXeniaSave::PendingNotice() = FString(); O->JoinServer(); } }, 860.f, 230.f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("LOADOUT"), [this]() { Show(EScreen::Loadout); }, 140, 56) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("CHARACTER"), [this]() { Show(EScreen::Character); }, 150, 56) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("MAP"), [this]() { Show(EScreen::Map); }, 100, 56) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("SETTINGS"), [this]() { Show(EScreen::Settings); }, 140, 56) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("RANGE"), [O]() { if (O.IsValid()) O->PlayRange(); }, 110, 56) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("QUIT"), [O]() { if (O.IsValid()) O->QuitXenia(); }, 98, 56, 3) ]
			]
		];
}

TSharedRef<SWidget> SXeniaMenu::BuildLoadout()
{
	UXeniaSave* S = UXeniaSave::Get();
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	TSharedRef<SHorizontalBox> Weapons = SNew(SHorizontalBox);
	for (int32 i = 0; i < Xenia::NumWeapons; ++i)
	{
		const FXeniaWeapon& W = Xenia::Weapon(i);
		Weapons->AddSlot().AutoWidth().Padding(0, 0, 14, 0)
		[
			SNew(SBox).WidthOverride(300).HeightOverride(206)
			[
				SNew(SButton).ButtonStyle(&Style(!S->Loadout.bLootGun && S->Loadout.Weapon == i ? 2 : 0)).ContentPadding(FMargin(18, 14))
				.OnClicked_Lambda([this, i, O]() { UXeniaSave::Get()->Loadout.Weapon = i; UXeniaSave::Get()->Loadout.bLootGun = false; UXeniaSave::Store(); if (O.IsValid()) O->RefreshPreview(); Show(EScreen::Loadout); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Label(W.Name, 21) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 6)[ SNew(SBox).HeightOverride(40)[ Label(W.Blurb, 12, Dim, false, true) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ Bar(TEXT("DAMAGE"), W.BarDamage) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ Bar(TEXT("FIRE RATE"), W.BarRate) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ Bar(TEXT("RANGE"), W.BarRange) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ Bar(TEXT("CONTROL"), W.BarControl) ]
				]
			]
		];
	}
	TSharedRef<SHorizontalBox> Perks = SNew(SHorizontalBox);
	for (int32 i = 0; i < Xenia::NumPerks; ++i)
	{
		Perks->AddSlot().AutoWidth().Padding(0, 0, 12, 0)
		[
			SNew(SBox).WidthOverride(219).HeightOverride(96)
			[
				SNew(SButton).ButtonStyle(&Style(S->Loadout.Perk == i ? 2 : 0)).ContentPadding(FMargin(16, 12))
				.OnClicked_Lambda([this, i]() { UXeniaSave::Get()->Loadout.Perk = i; UXeniaSave::Store(); Show(EScreen::Loadout); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Label(Xenia::PerkName(i), 19) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)[ Label(Xenia::PerkBlurb(i), 13, Dim, false, true) ]
				]
			]
		];
	}
	// Armory: guns found on Xenia, best first. Clicking one carries it instead of the stock weapon.
	TArray<FXeniaGun> Guns = S->Armory;
	Guns.Sort([](const FXeniaGun& A, const FXeniaGun& B) { return Xenia::GunScore(A) > Xenia::GunScore(B); });
	TSharedRef<SScrollBox> Armory = SNew(SScrollBox).Orientation(Orient_Horizontal);
	for (const FXeniaGun& G : Guns)
	{
		const FLinearColor RC = Xenia::RarityColor(G.Rarity);
		const FXeniaWeapon St = Xenia::GunStats(G);
		const bool bOn = S->Loadout.bLootGun && S->Loadout.Gun == G;
		Armory->AddSlot().Padding(0, 0, 10, 0)
		[
			SNew(SBox).WidthOverride(236).HeightOverride(150)
			[
				SNew(SButton).ButtonStyle(&Style(bOn ? 2 : 0)).ContentPadding(FMargin(14, 10))
				.OnClicked_Lambda([this, G, O]() { UXeniaSave::Get()->Loadout.bLootGun = true; UXeniaSave::Get()->Loadout.Gun = G; UXeniaSave::Store(); if (O.IsValid()) O->RefreshPreview(); Show(EScreen::Loadout); return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(4)[ SNew(SImage).Image(White()).ColorAndOpacity(RC) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Label(Xenia::GunName(G), 16, RC) ]
					+ SVerticalBox::Slot().AutoHeight()[ Label(FString::Printf(TEXT("%s  -  %s"), Xenia::RarityName(G.Rarity), Xenia::MakerName(G.Maker)), 12, Dim, false) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Label(Xenia::GunPerkName(G.Perk), 13, Orange) ]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(34)[ Label(Xenia::GunPerkBlurb(G), 11, Dim, false, true) ] ]
					+ SVerticalBox::Slot().AutoHeight()[ Label(FString::Printf(TEXT("DMG %.0f%s   RATE %.1f/s"), St.Damage, St.Pellets > 1 ? *FString::Printf(TEXT("x%d"), St.Pellets) : TEXT(""), St.Rate), 12, Txt, false) ]
				]
			]
		];
	}
	TSharedRef<SWidget> ArmoryBody = Guns.Num() > 0
		? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(940).HeightOverride(150)[ Armory ])
		: StaticCastSharedRef<SWidget>(Label(TEXT("Empty. Rattler camps drop guns: three makers, five rarities, one perk each. Kill an Alpha for a Rare or better."), 13, Dim, false, true));
	return Panel(TEXT("LOADOUT"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ Label(TEXT("STOCK WEAPON"), 14, Orange) ]
		+ SVerticalBox::Slot().AutoHeight()[ Weapons ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[ Label(FString::Printf(TEXT("ARMORY  -  %d FOUND"), Guns.Num()), 14, Orange) ]
		+ SVerticalBox::Slot().AutoHeight()[ ArmoryBody ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 10)[ Label(TEXT("PERK"), 14, Orange) ]
		+ SVerticalBox::Slot().AutoHeight()[ Perks ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[ Label(TEXT("Saved automatically. Used the next time you join Xenia."), 13, Dim, false) ],
		1010.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildCharacter()
{
	UXeniaSave* S = UXeniaSave::Get();
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	auto Swatches = [this, O](bool bSuit)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		const int32 Cur = bSuit ? UXeniaSave::Get()->Loadout.Suit : UXeniaSave::Get()->Loadout.Accent;
		for (int32 i = 0; i < Xenia::NumColors; ++i)
		{
			const FLinearColor C = bSuit ? Xenia::SuitColor(i) : Xenia::AccentColor(i);
			Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)
			[
				SNew(SBox).WidthOverride(48).HeightOverride(48)
				[
					SNew(SButton).ButtonStyle(&Style(Cur == i ? 2 : 0)).ContentPadding(FMargin(Cur == i ? 5 : 7))
					.OnClicked_Lambda([this, O, bSuit, i]()
					{
						FXeniaLoadout& L = UXeniaSave::Get()->Loadout;
						(bSuit ? L.Suit : L.Accent) = i;
						UXeniaSave::Store();
						if (O.IsValid()) O->RefreshPreview();
						Show(EScreen::Character);
						return FReply::Handled();
					})
					[ SNew(SImage).Image(White()).ColorAndOpacity(C * 1.6f) ]
				]
			];
		}
		return Row;
	};
	auto BodyBtn = [this, O](int32 B, const TCHAR* Name)
	{
		return SNew(SBox).WidthOverride(150).HeightOverride(50)
		[
			SNew(SButton).ButtonStyle(&Style(UXeniaSave::Get()->Loadout.Body == B ? 2 : 0)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([this, O, B]() { UXeniaSave::Get()->Loadout.Body = B; UXeniaSave::Store(); if (O.IsValid()) O->RefreshPreview(); Show(EScreen::Character); return FReply::Handled(); })
			[ Label(Name, 17) ]
		];
	};
	return Panel(TEXT("CHARACTER & LOOK"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("NAME"), 13, Orange) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)
		[
			SNew(SBox).WidthOverride(420).HeightOverride(52).HAlign(HAlign_Left)
			[
				SNew(SBox).WidthOverride(420)
				[
					SNew(SEditableTextBox).Font(Font(20, false)).Text(FText::FromString(S->Loadout.Name))
					.OnTextChanged_Lambda([](const FText& T) { UXeniaSave::Get()->Loadout.Name = T.ToString().Left(16); })
					.OnTextCommitted_Lambda([](const FText& T, ETextCommit::Type) { UXeniaSave::Get()->Loadout.Name = T.ToString().Left(16); UXeniaSave::Store(); })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("BODY"), 13, Orange) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 18)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ BodyBtn(0, TEXT("QUINN")) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(10) ]
			+ SHorizontalBox::Slot().AutoWidth()[ BodyBtn(1, TEXT("MANNY")) ]
		]
		+ SVerticalBox::Slot().AutoHeight()[ Label(FString::Printf(TEXT("SUIT  -  %s"), Xenia::SuitName(S->Loadout.Suit)), 13, Orange) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 18)[ Swatches(true) ]
		+ SVerticalBox::Slot().AutoHeight()[ Label(FString::Printf(TEXT("ACCENT  -  %s"), Xenia::AccentName(S->Loadout.Accent)), 13, Orange) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Swatches(false) ],
		540.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildMap()
{
	const float Sz = 700.f;
	UTexture2D* Tex = Owner.IsValid() ? Owner->GetMapTexture() : nullptr;
	MapBrush = FSlateBrush();
	if (Tex) { MapBrush.SetResourceObject(Tex); MapBrush.ImageSize = FVector2D(Sz, Sz); }
	TSharedRef<SCanvas> Marks = SNew(SCanvas);
	// ore nodes
	if (Owner.IsValid())
		for (TActorIterator<AXeniaOreNode> It(Owner->GetWorld()); It; ++It)
		{
			const FVector2D P = Xenia::MapUV(It->GetActorLocation()) * Sz;
			Marks->AddSlot().Position(P).Size(FVector2D(9, 9)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[ SNew(SImage).Image(White()).ColorAndOpacity(It->Tint * 1.4f).RenderTransform(FSlateRenderTransform(FQuat2D(PI / 4))).RenderTransformPivot(FVector2D(0.5f, 0.5f)) ];
		}
	// regions
	for (int32 i = 0; i < Xenia::NumRegions; ++i)
	{
		const FXeniaRegion& R = Xenia::Region(i);
		const FVector2D P = Xenia::MapUV(FVector(R.Center.X, R.Center.Y, 0)) * Sz;
		Marks->AddSlot().Position(P).Size(FVector2D(220, 30)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder).BorderImage(TagBrush()).Padding(FMargin(8, 3)).HAlign(HAlign_Center)
			[ Label(R.bLocked ? FString::Printf(TEXT("%s  (locked)"), R.Name) : FString(R.Name).ToUpper(), R.bLocked ? 12 : 13, R.bLocked ? Dim : Txt) ]
		];
	}
	// Rattler camps (live state in a match, fixed spots from the main menu)
	for (int32 i = 0; i < Xenia::NumCamps; ++i)
	{
		bool bCleared = false;
		if (Owner.IsValid()) for (TActorIterator<AXeniaCamp> It(Owner->GetWorld()); It; ++It) if (It->CampIndex == i) bCleared = It->bCleared;
		const FVector2D P = Xenia::MapUV(FVector(Xenia::CampSpot(i), 0.f)) * Sz;
		const FLinearColor C = bCleared ? Dim : Red;
		Marks->AddSlot().Position(P).Size(FVector2D(18, 18)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[ SNew(SImage).Image(White()).ColorAndOpacity(C).RenderTransform(FSlateRenderTransform(FQuat2D(PI / 4))).RenderTransformPivot(FVector2D(0.5f, 0.5f)) ];
		Marks->AddSlot().Position(P - FVector2D(0, 24)).Size(FVector2D(200, 24)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[ SNew(SBorder).BorderImage(TagBrush()).Padding(FMargin(6, 2)).HAlign(HAlign_Center)[ Label(bCleared ? FString::Printf(TEXT("%s (cleared)"), Xenia::CampName(i)) : FString(Xenia::CampName(i)).ToUpper(), 11, C) ] ];
	}
	// cave entrances
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
	{
		const XeniaCaveData::FCave& Cv = XeniaCaveData::Caves[c];
		const FVector2D P = Xenia::MapUV(Cv.Mouth) * Sz;
		const FLinearColor CC = Xenia::OreColor(c == 0 ? 1 : 3);
		Marks->AddSlot().Position(P).Size(FVector2D(20, 14)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[ SNew(SBorder).BorderImage(White()).BorderBackgroundColor(CC).Padding(FMargin(3, 3, 3, 0))[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.02f, 0.02f, 0.03f)) ] ];
		Marks->AddSlot().Position(P + FVector2D(0, 20)).Size(FVector2D(220, 24)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[ SNew(SBorder).BorderImage(TagBrush()).Padding(FMargin(6, 2)).HAlign(HAlign_Center)[ Label(FString::Printf(TEXT("%s (CAVE)"), *FString(Cv.Name).ToUpper()), 11, CC) ] ];
	}
	const FVector2D Home = Xenia::MapUV(FVector::ZeroVector) * Sz;
	Marks->AddSlot().Position(Home + FVector2D(0, 30)).Size(FVector2D(160, 24)).HAlign(HAlign_Center).VAlign(VAlign_Center)[ Label(TEXT("YOU LAND HERE"), 12, Orange) ];
	Marks->AddSlot().Position(Home).Size(FVector2D(14, 14)).HAlign(HAlign_Center).VAlign(VAlign_Center)[ SNew(SImage).Image(White()).ColorAndOpacity(Orange) ];

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 i = 0; i < Xenia::NumRegions; ++i)
	{
		const FXeniaRegion& R = Xenia::Region(i);
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Label(FString(R.Name).ToUpper(), 17, R.bLocked ? Dim : Txt) ]
			+ SVerticalBox::Slot().AutoHeight()[ Label(R.Desc, 13, R.bLocked ? FLinearColor(0.5f, 0.5f, 0.55f) : Dim, false, true) ]
		];
	}
	List->AddSlot().AutoHeight().Padding(0, 0, 0, 14)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("RATTLER CAMPS"), 17, Red) ]
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Burrow, Shelf and Dune camps. Each has an Alpha: kill it and the pack breaks and runs. Alphas drop Rare or better guns; a cleared camp leaves a loot cache and refills in a few minutes."), 13, Dim, false, true) ]
	];
	{
		const UXeniaSave* Sv = UXeniaSave::Get();
		FString Tiers;
		for (int32 t = 0; t < Xenia::NumOreTiers; ++t)
			Tiers += FString::Printf(TEXT("%s%s (%s, worth %d) - %d banked"), t ? TEXT("\n") : TEXT(""), Xenia::OreName(t), Xenia::OreDepthLabel(t), Xenia::OreValue(t), Sv->Stockpile.IsValidIndex(t) ? Sv->Stockpile[t] : 0);
		List->AddSlot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("CAVES & ORE BY DEPTH"), 17, Xenia::OreColor(3)) ]
			+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Glimmer Hollow, Ember Warren and The Throat. The deeper you go the rarer the ore. Rattler broods nest inside; in Ember Warren, mine through the cracked floor to a deep pocket and jump into the updraft to get back up."), 13, Dim, false, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Label(Tiers, 13, Txt, false, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Label(FString::Printf(TEXT("Stockpile value %d - this pays for the base and crafting (coming next)."), Sv->StockpileValue()), 13, Orange, false, true) ]
		];
	}
	List->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ Label(TEXT("Small diamonds are ore nodes, red diamonds are camps and nests, dark arches are cave entrances. In a match press M for the live map."), 13, Cyan, false, true) ];
	return Panel(TEXT("MAP OF XENIA"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(Sz).HeightOverride(Sz)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SNew(SImage).Image(&MapBrush) ]
				+ SOverlay::Slot()[ Marks ]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(30) ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ List ],
		1180.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildSettings()
{
	namespace XS = XeniaSettings;
	// a row of choice buttons: the current one is highlighted
	auto Choice = [this](const TCHAR* Head, const TArray<FString>& Names, int32 Cur, TFunction<void(int32)> Set) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 i = 0; i < Names.Num(); ++i)
			Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[ Button(Names[i], [this, Set, i]() { Set(i); Refresh(); }, 124, 44, i == Cur ? 2 : 0, 14) ];
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Label(Head, 13, Dim) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[ Row ];
	};
	auto Slider = [](const TCHAR* Head, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FString()> Text) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(260)[ Label(Head, 13, Dim) ] ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Font(Font(14)).ColorAndOpacity(FSlateColor(Cyan)).Text_Lambda([Text]() { return FText::FromString(Text()); }) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
			[
				SNew(SBox).WidthOverride(400).HeightOverride(26)
				[ SNew(SSlider).Value_Lambda([Get]() { return Get(); }).StepSize(0.01f).OnValueChanged_Lambda([Set](float V) { Set(V); }) ]
			];
	};
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("GRAPHICS"), 18, Orange) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("QUALITY"), { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC") }, XS::Quality(), [](int32 I) { XS::SetQuality(I); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("WINDOW"), { TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED") }, XS::WindowMode(), [](int32 I) { XS::SetWindowMode(I); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("FRAME RATE LIMIT"), { TEXT("60"), TEXT("120"), TEXT("144"), TEXT("165"), TEXT("240"), TEXT("UNLIMITED") }, XS::FpsCapIndex(), [](int32 I) { XS::SetFpsCapIndex(I); }) ];

	Left->AddSlot().AutoHeight().Padding(0, 8, 0, 8)[ Label(TEXT("CAMERA"), 18, Orange) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("FIELD OF VIEW"), []() { return (XS::FOV() - 70.f) / 40.f; }, [](float V) { XS::SetFOV(70.f + V * 40.f); }, []() { return FString::Printf(TEXT("%.0f"), XS::FOV()); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("MOTION BLUR AND CAMERA SHAKE"), { TEXT("OFF"), TEXT("ON") }, XS::MotionAndShake() ? 1 : 0, [](int32 I) { XS::SetMotionAndShake(I != 0); }) ];

	Left->AddSlot().AutoHeight().Padding(0, 8, 0, 8)[ Label(TEXT("AUDIO"), 18, Orange) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("MASTER"), []() { return XS::VolMaster(); }, [](float V) { XS::SetVolMaster(V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::VolMaster() * 100.f)); }) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("MUSIC"), []() { return XS::VolMusic(); }, [](float V) { XS::SetVolMusic(V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::VolMusic() * 100.f)); }) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("SFX"), []() { return XS::VolSfx(); }, [](float V) { XS::SetVolSfx(V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::VolSfx() * 100.f)); }) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("VOICE"), []() { return XS::VolVoice(); }, [](float V) { XS::SetVolVoice(V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::VolVoice() * 100.f)); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("SUBTITLES"), { TEXT("OFF"), TEXT("ON") }, XS::Subtitles() ? 1 : 0, [](int32 I) { XS::SetSubtitles(I != 0); }) ];
	Left->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Label(TEXT("Quality, window and the frame rate limit apply at once and are remembered. A limit near your screen's refresh rate keeps aiming smooth and the PC cooler."), 12, Dim, false, true) ];

	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	Right->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[ Label(TEXT("Keys, look, sprint and crouch live under Controls. Click an action, then press a key or a mouse button. Esc cancels."), 13, Dim, false, true) ];
	Right->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("CONTROLS"), [this]() { Show(EScreen::Controls); }, 170, 44, 1, 15) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[ Button(TEXT("ACCOUNT"), [this]() { Show(EScreen::Account); }, 170, 44, 1, 15) ]
	];
	Right->AddSlot().AutoHeight().Padding(0, 18, 0, 8)[ Label(TEXT("HIT MARKERS"), 18, Orange) ];
	Right->AddSlot().AutoHeight()[ Choice(TEXT("COLOUR"), { TEXT("WHITE"), TEXT("YELLOW"), TEXT("CYAN"), TEXT("MAGENTA"), TEXT("GREEN") }, XS::HitColor(), [](int32 I) { XS::SetHitColor(I); }) ];
	Right->AddSlot().AutoHeight()[ Slider(TEXT("SIZE"), []() { return (XS::HitSize() - 0.6f) / 1.f; }, [](float V) { XS::SetHitSize(0.6f + V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::HitSize() * 100.f)); }) ];
	Right->AddSlot().AutoHeight()[ Choice(TEXT("DAMAGE NUMBERS"), { TEXT("OFF"), TEXT("ON") }, XS::HitNumbers() ? 1 : 0, [](int32 I) { XS::SetHitNumbers(I != 0); }) ];
	Right->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Label(TEXT("Headshots ding and show yellow, a broken shield cracks and shows blue, a kill thumps and shows red."), 12, Dim, false, true) ];
	Right->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[ Label(XeniaAccount::IsSignedIn() ? FString::Printf(TEXT("Signed in as %s"), *XeniaAccount::Name()) : FString(TEXT("Not signed in")), 13, Dim) ];

	return Panel(TEXT("SETTINGS"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Left ]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(50) ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Right ],
		1060.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildControls()
{
	namespace XS = XeniaSettings;
	auto Num = [](const FString& Head, float Min, float Max, TFunction<float()> Get, TFunction<void(float)> Set) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[ Label(Head, 12, Dim) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(SBox).WidthOverride(250).HeightOverride(24)[ SNew(SSlider).Value_Lambda([Get, Min, Max]() { return (Get() - Min) / (Max - Min); }).StepSize(0.005f).OnValueChanged_Lambda([Set, Min, Max](float V) { Set(Min + V * (Max - Min)); }) ] ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)
				[
					SNew(SBox).WidthOverride(80)
					[
						SNew(SEditableTextBox).Font(Font(13)).Text_Lambda([Get]() { return FText::FromString(FString::Printf(TEXT("%.2f"), Get())); })
						.OnTextCommitted_Lambda([Set, Min, Max](const FText& T, ETextCommit::Type) { const FString V = T.ToString().TrimStartAndEnd(); if (V.IsNumeric()) Set(FMath::Clamp(FCString::Atof(*V), Min, Max)); })
					]
				]
			];
	};
	auto Toggle = [this](const FString& Head, bool bOn, TFunction<void(bool)> Set, const TCHAR* OnText = TEXT("ON"), const TCHAR* OffText = TEXT("OFF")) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[ Label(Head, 12, Dim) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ Button(OnText, [this, Set]() { Set(true); Refresh(); }, 118, 36, bOn ? 2 : 0, 13) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(OffText, [this, Set]() { Set(false); Refresh(); }, 118, 36, bOn ? 0 : 2, 13) ]
			];
	};

	TSharedRef<SVerticalBox> Keys = SNew(SVerticalBox);
	Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("KEYS"), 18, Orange) ];
	Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("Click an action, then press a key or a mouse button. Esc cancels."), 12, Dim, false, true) ];
	for (int32 i = 0; i < XS::NumActions; ++i)
	{
		const bool bWait = RebindAction == i;
		Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(230)[ Label(XS::ActionName(i), 15, Txt) ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(bWait ? FString(TEXT("PRESS A KEY...")) : XS::KeyLabel(i).ToUpper(), [this, i]() { RebindAction = i; RebindMouseOkAt = FSlateApplication::Get().GetCurrentTime() + 0.2; SettingsNote = TEXT("Press the new key or mouse button (Esc cancels)."); Refresh(); }, 190, 38, bWait ? 1 : 0, 14) ]
		];
	}
	Keys->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("RESET KEYS"), [this]() { XS::ResetKeys(); RebindAction = -1; SettingsNote = TEXT("Keys reset to defaults."); Refresh(); }, 190, 38, 3, 14) ]
	];
	Keys->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[ SNew(SBox).WidthOverride(430)[ Label(TEXT("Fixed: WASD move, Q / wheel pick a piece, M map, Tab inventory, Esc menu, left mouse shoots, right mouse aims down sights. Controller buttons stay on their usual spots."), 12, Dim, false, true) ] ];
	Keys->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[ SNew(SBox).WidthOverride(430)[ Label(SettingsNote, 14, Orange, true, true) ] ];

	TSharedRef<SVerticalBox> Look = SNew(SVerticalBox);
	Look->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("LOOK"), 18, Orange) ];
	Look->AddSlot().AutoHeight()[ Toggle(TEXT("INVERT Y  (MOUSE)"), XS::InvertMouseY(), [](bool b) { XS::SetInvertMouseY(b); }) ];
	Look->AddSlot().AutoHeight()[ Toggle(TEXT("INVERT Y  (CONTROLLER)"), XS::InvertPadY(), [](bool b) { XS::SetInvertPadY(b); }) ];
	Look->AddSlot().AutoHeight()[ Num(TEXT("MOUSE LOOK SENSITIVITY"), XS::SensMin, XS::SensMax, []() { return XS::MouseSens(); }, [](float V) { XS::SetMouseSens(V); }) ];
	Look->AddSlot().AutoHeight()[ Num(TEXT("CONTROLLER LOOK SENSITIVITY"), XS::SensMin, XS::SensMax, []() { return XS::PadSens(); }, [](float V) { XS::SetPadSens(V); }) ];
	Look->AddSlot().AutoHeight().Padding(0, 8, 0, 8)[ Label(TEXT("MOVEMENT"), 18, Orange) ];
	Look->AddSlot().AutoHeight()[ Toggle(TEXT("SPRINT"), !XS::SprintToggle(), [](bool b) { XS::SetSprintToggle(!b); }, TEXT("HOLD"), TEXT("TOGGLE")) ];
	Look->AddSlot().AutoHeight()[ Toggle(TEXT("CROUCH"), !XS::CrouchToggle(), [](bool b) { XS::SetCrouchToggle(!b); }, TEXT("HOLD"), TEXT("TOGGLE")) ];
	Look->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[ SNew(SBox).WidthOverride(340)[ Label(TEXT("Stick up looks up, mouse up looks up. Deadzones and a light bit of aim assist stay as built-in defaults."), 12, Dim, false, true) ] ];
	Look->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[ Button(TEXT("RESET CONTROLS"), [this]() { XS::ResetControls(); Refresh(); }, 240, 40, 3, 14) ];

	return Panel(TEXT("CONTROLS"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Keys ]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(40) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Look ],
		980.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildPause()
{
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	FString Info;
	if (O.IsValid())
	{
		Info = FString::Printf(TEXT("Mode: %s"), *Xenia::ModeName(O->CurrentMode()));
	}
	// a bag still out there: say it's safe to quit (it's saved, timer paused)
	if (const AXeniaCharacter* BP = O.IsValid() ? Cast<AXeniaCharacter>(O->GetPawn()) : nullptr)
		if (BP->BagUntil > 0.f && !BP->BagWhat.IsEmpty())
			Info += FString::Printf(TEXT("\n\nYour bag (%s) is still out there. Quitting is OK: it's saved and its timer pauses until you play again."), *BP->BagWhat);
	TSharedRef<SVerticalBox> Keys = SNew(SVerticalBox);
	Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[ Label(TEXT("CONTROLS"), 20, Orange) ];
	for (const TPair<FString, FString>& C : Xenia::Controls())
		Keys->AddSlot().AutoHeight().Padding(0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(170)[ Label(C.Key, 15, Cyan) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Label(C.Value, 15, Txt, false, true) ]
		];
	return Panel(TEXT("MENU"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Button(TEXT("RESUME"), [O]() { if (O.IsValid()) O->ClosePause(); }, 420, 60, 1, 20) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Button(TEXT("LOADOUT & ARMORY"), [this]() { Show(EScreen::Loadout); }, 420, 56) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Button(TEXT("SETTINGS"), [this]() { Show(EScreen::Settings); }, 420, 56) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)[ Button(TEXT("MAIN MENU"), [O]() { if (O.IsValid()) O->ToMainMenu(); }, 420, 56) ]
		+ SVerticalBox::Slot().AutoHeight()[ Button(TEXT("QUIT XENIA"), [O]() { if (O.IsValid()) O->QuitXenia(); }, 420, 56, 3) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0)[ SNew(SBox).WidthOverride(420)[ Label(Info, 14, Orange, false, true) ] ]
		]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(40) ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Keys ],
		1020.f);
}

// In-match base menu (F on your plot): upgrade the core and producers, forge guns, craft rounds and gear.
TSharedRef<SWidget> SXeniaMenu::BuildBase()
{
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	AXeniaCharacter* P = O.IsValid() ? Cast<AXeniaCharacter>(O->GetPawn()) : nullptr;
	AXeniaBase* B = O.IsValid() ? AXeniaBase::Get(O->GetWorld()) : nullptr;
	if (!P || !B) return Panel(TEXT("BASE"), Label(TEXT("No base in this match."), 18, Dim));
	TWeakObjectPtr<AXeniaCharacter> WP = P;
	int32 Funds[4]; P->Funds(Funds);   // banked + carried (spending takes the banked ore first)
	const int32* Bank = Funds;
	auto CostColor = [Bank](const int32 C[4]) { for (int32 t = 0; t < 4; ++t) if (Bank[t] < C[t]) return Red; return Cyan; };
	float Inc[4]; const float IncV = B->Income(Inc);
	FString Stock = TEXT("STOCKPILE  ");
	for (int32 t = 0; t < 4; ++t) Stock += FString::Printf(TEXT("  %s %d"), Xenia::OreShort(t), P->Bank[t]);
	if (P->Carry[0] + P->Carry[1] + P->Carry[2] + P->Carry[3] > 0) { Stock += TEXT("    carrying"); for (int32 t = 0; t < 4; ++t) if (P->Carry[t] > 0) Stock += FString::Printf(TEXT(" %s %d"), Xenia::OreShort(t), P->Carry[t]); }
	const FString Top = FString::Printf(TEXT("%s      INCOME %.0f value/min"), *Stock, IncV);

	// ---- base column
	TSharedRef<SVerticalBox> Col1 = SNew(SVerticalBox);
	Col1->AddSlot().AutoHeight()[ Label(TEXT("BASE"), 20, Orange) ];
	if (B->CoreTier < XeniaBase::MaxTier)
	{
		int32 C[4]; XeniaBase::CoreCost(B->CoreTier + 1, C);
		const bool bPairT = XeniaBase::CorePair(B->CoreTier + 1);
		Col1->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[ Label(FString::Printf(TEXT("Core tier %d  ->  %d%s"), B->CoreTier, B->CoreTier + 1, bPairT ? TEXT("   (PAIR: both of you on the plot)") : TEXT("")), 15) ];
		Col1->AddSlot().AutoHeight()[ Label(XeniaBase::CostText(C), 14, CostColor(C)) ];
		Col1->AddSlot().AutoHeight().Padding(0, 6, 0, 8)[ Button(TEXT("UPGRADE CORE"), [WP]() { if (WP.IsValid()) WP->DoCoreUp(); }, 260, 44, 1, 15) ];
	}
	else Col1->AddSlot().AutoHeight().Padding(0, 8)[ Label(TEXT("Core tier 5 (max)"), 15) ];
	{
		const int32 Fe = B->RepairAllCost();
		const int32 RC[4] = { Fe, 0, 0, 0 };
		Col1->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("REPAIR ALL"), [WP]() { if (WP.IsValid()) WP->DoRepairAll(); }, 160, 36, Fe > 0 ? 1 : 0, 13) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[ Label(Fe > 0 ? FString::Printf(TEXT("%d Fe  (or hold the beam on a piece)"), Fe) : FString(TEXT("all pieces at full health")), 13, Fe > 0 ? CostColor(RC) : Dim) ]
		];
	}
	int32 NProd = 0;
	for (TActorIterator<AXeniaPiece> It(O->GetWorld()); It; ++It)
	{
		AXeniaPiece* Pc = *It;
		if (!XeniaBase::IsProducer(Pc->Type)) continue;
		++NProd;
		float R[4]; XeniaBase::Rate(Pc->Type, Pc->Level, R);
		FString Out;
		for (int32 t = 0; t < 4; ++t) if (R[t] > 0.f) Out += FString::Printf(TEXT("  +%.1f %s"), R[t], Xenia::OreShort(t));
		Col1->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[ Label(FString::Printf(TEXT("%s  Lv%d  %s/min   (stored %d)"), XeniaBase::Def(Pc->Type).Name, Pc->Level, *Out, FMath::FloorToInt(Pc->StoredTotal())), 14) ];
		if (Pc->Level < XeniaBase::MaxLevel(Pc->Type))
		{
			int32 C[4]; XeniaBase::UpgradeCost(Pc->Type, Pc->Level, C);
			TWeakObjectPtr<AXeniaPiece> WPc = Pc;
			Col1->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("UPGRADE"), [WP, WPc]() { if (WP.IsValid() && WPc.IsValid()) WP->DoUpgradePiece(WPc.Get()); }, 130, 36, 0, 13) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[ Label(XeniaBase::CostText(C), 13, CostColor(C)) ]
			];
		}
	}
	if (NProd == 0) Col1->AddSlot().AutoHeight().Padding(0, 10)[ Label(FString::Printf(TEXT("No Drill yet. Press %s, pick Drill (Q / mouse wheel) and place it on your plot. It mines for you, even while you're away."), *XeniaSettings::KeyLabel(XeniaSettings::Build)), 13, Dim, false, true) ];

	// ---- forge column
	FString Why; const bool bBench = P->CraftReady(Why);
	TSharedRef<SVerticalBox> Col2 = SNew(SVerticalBox);
	Col2->AddSlot().AutoHeight()[ Label(TEXT("FORGE A GUN"), 20, Orange) ];
	if (!bBench) Col2->AddSlot().AutoHeight().Padding(0, 6)[ Label(Why + TEXT(" (build one with B)."), 13, Red, false, true) ];
	const int32 HaveTier = (B && B->bClaimed) ? B->CoreTier : XeniaBase::WorldBenchTier;
	for (int32 r = 1; r <= 4; ++r)
	{
		int32 C[4]; XeniaBase::GunCost(r, C);
		const bool bTier = HaveTier >= XeniaBase::GunTier(r);
		Col2->AddSlot().AutoHeight().Padding(0, 10, 0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Label(FString(Xenia::RarityName(r)).ToUpper(), 15, Xenia::RarityColor(r)) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 2, 0, 0)[ Label(bTier ? XeniaBase::CostText(C) : FString::Printf(TEXT("needs core tier %d"), XeniaBase::GunTier(r)), 13, bTier ? CostColor(C) : Dim) ]
		];
		if (!bTier || !bBench) continue;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 w = 0; w < Xenia::NumWeapons; ++w)
		{
			FString N = Xenia::Weapon(w).Name; int32 Sp; if (N.FindChar(TEXT(' '), Sp)) N = N.Mid(Sp + 1);
			Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[ Button(N.ToUpper(), [WP, w, r]() { if (WP.IsValid()) WP->DoCraft(0, (uint8)w, (uint8)r); }, 140, 36, 0, 13) ];
		}
		Col2->AddSlot().AutoHeight()[ Row ];
	}

	// ---- gear column
	UXeniaSave* S = UXeniaSave::Get();
	TSharedRef<SVerticalBox> Col3 = SNew(SVerticalBox);
	Col3->AddSlot().AutoHeight()[ Label(TEXT("ROUNDS & GEAR"), 20, Orange) ];
	{
		int32 C[4]; XeniaBase::RoundsCost(C);
		Col3->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[ Label(FString::Printf(TEXT("Ammo box  (%d rounds in reserve)"), P->Rounds), 15) ];
		Col3->AddSlot().AutoHeight()[ Label(FString::Printf(TEXT("+%d rounds for any gun (carry up to %d)"), Xenia::AmmoBoxRounds, Xenia::MaxRounds), 12, Dim) ];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bBench) Row->AddSlot().AutoWidth()[ Button(TEXT("CRAFT"), [WP]() { if (WP.IsValid()) WP->DoCraft(3, 0, 0); }, 110, 36, 0, 13) ];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 13, CostColor(C)) ];
		Col3->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Row ];
	}
	{
		int32 C[4]; XeniaBase::BeamRepairCost(P->BeamWear, C);
		Col3->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[ Label(FString::Printf(TEXT("Mining beam  %d%%"), FMath::RoundToInt(P->BeamWear)), 15, P->BeamWear < 25.f ? Red : Txt) ];
		Col3->AddSlot().AutoHeight()[ Label(TEXT("Wears while mining; worn out it mines at a third of the speed"), 12, Dim) ];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bBench && P->BeamWear < 99.f) Row->AddSlot().AutoWidth()[ Button(TEXT("REPAIR"), [WP]() { if (WP.IsValid()) WP->DoCraft(4, 0, 0); }, 110, 36, 0, 13) ];
		if (P->BeamWear < 99.f) Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 13, CostColor(C)) ];
		Col3->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Row ];
	}
	{
		int32 C[4]; XeniaBase::AmmoCost(C);
		Col3->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[ Label(FString::Printf(TEXT("Charged Rounds  (%d packs)%s"), S->AmmoPacks, P->EmberT > 0.f ? *FString::Printf(TEXT("   ACTIVE %d:%02d"), int32(P->EmberT) / 60, int32(P->EmberT) % 60) : TEXT("")), 15) ];
		Col3->AddSlot().AutoHeight()[ Label(TEXT("+20% gun damage for 4 minutes"), 12, Dim) ];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bBench) Row->AddSlot().AutoWidth()[ Button(TEXT("CRAFT"), [WP]() { if (WP.IsValid()) WP->DoCraft(1, 0, 0); }, 110, 36, 0, 13) ];
		Row->AddSlot().AutoWidth().Padding(8, 0)[ Button(TEXT("LOAD"), [WP]() { if (WP.IsValid()) WP->DoUseAmmo(); }, 100, 36, S->AmmoPacks > 0 ? 1 : 0, 13) ];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[ Label(XeniaBase::CostText(C), 13, CostColor(C)) ];
		Col3->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Row ];
	}
	for (int32 k = 0; k < 3; ++k)
	{
		const int32 Lv = k == 0 ? P->Loadout.UpPlating : (k == 1 ? P->Loadout.UpBeam : P->Loadout.UpTuning);
		Col3->AddSlot().AutoHeight().Padding(0, 14, 0, 2)[ Label(FString::Printf(TEXT("%s  %d/%d"), XeniaBase::GearName(k), Lv, XeniaBase::MaxGear), 15) ];
		Col3->AddSlot().AutoHeight()[ Label(XeniaBase::GearBlurb(k), 12, Dim) ];
		if (Lv < XeniaBase::MaxGear && bBench)
		{
			int32 C[4]; XeniaBase::GearCost(k, Lv, C);
			Col3->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("UPGRADE"), [WP, k]() { if (WP.IsValid()) WP->DoCraft(2, (uint8)k, 0); }, 130, 36, 0, 13) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[ Label(XeniaBase::CostText(C), 13, CostColor(C)) ]
			];
		}
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(Top, 15, Cyan) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 14)[ Label(B->NextGoal(Bank), 15, Orange) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Col1 ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(30) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Col2 ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(30) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Col3 ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)
		[ SNew(STextBlock).Font(Font(15)).Text_Lambda([WP]() { return FText::FromString(WP.IsValid() && WP->BaseMsgT > 0.f ? WP->BaseMsg : FString()); })
			.ColorAndOpacity_Lambda([WP]() { return FSlateColor(WP.IsValid() && WP->bBaseMsgOk ? Cyan : Red); }) ];
	return Panel(FString::Printf(TEXT("BASE  -  CORE TIER %d"), B->CoreTier), Body, 1500.f);
}

void SXeniaMenu::Tick(const FGeometry& G, const double Now, const float Dt)
{
	SCompoundWidget::Tick(G, Now, Dt);
	XeniaUpdate::Tick(Dt);
	// account calls finish in the background: re-layout the screens that show account state
	if (SeenAcctVersion != XeniaAccount::Version())
	{
		SeenAcctVersion = XeniaAccount::Version();
		if (Screen == EScreen::Account || Screen == EScreen::Main) Refresh();
	}
}

TSharedRef<SWidget> SXeniaMenu::BuildAccount()
{
	namespace XA = XeniaAccount;
	auto Field = [](FString* Store, const TCHAR* Hint, float W, TFunction<void()> OnEnter) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(W).HeightOverride(48)
		[
			SNew(SEditableTextBox).Font(Font(18, false)).Text(FText::FromString(*Store)).HintText(FText::FromString(Hint))
			.OnTextChanged_Lambda([Store](const FText& T) { *Store = T.ToString(); })
			.OnTextCommitted_Lambda([Store, OnEnter](const FText& T, ETextCommit::Type C) { *Store = T.ToString(); if (C == ETextCommit::OnEnter && OnEnter) OnEnter(); })
		];
	};
	auto Row = [](TSharedRef<SWidget> A, TSharedRef<SWidget> B) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ A ] + SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[ B ];
	};
	const bool bBusy = XA::IsBusy();
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	auto Add = [&Body](TSharedRef<SWidget> W, float Top = 0.f) { Body->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[ W ]; };

	if (!XA::IsSignedIn())
	{
		auto Send = [this]() { if (!XeniaAccount::IsBusy()) XeniaAccount::RequestCode(AcctEmail, [this](bool bOk) { bCodeSent = bCodeSent || bOk; }); };
		auto Verify = [this]() { if (!XeniaAccount::IsBusy()) XeniaAccount::Verify(AcctEmail, AcctCode, AcctName, [this](bool bOk) { if (bOk) { AcctCode.Reset(); AcctName.Reset(); bCodeSent = false; } }); };
		Add(Label(TEXT("Sign in to play on the Xenia server. No password: we email you a 6-digit code. This PC then stays signed in."), 15, Dim, false, true));
		Add(Label(TEXT("1. YOUR EMAIL"), 14, Orange), 18);
		Add(Row(Field(&AcctEmail, TEXT("you@example.com"), 420, Send), Button(bCodeSent ? TEXT("SEND AGAIN") : TEXT("SEND CODE"), Send, 180, 48, 1, 15)), 6);
		if (bCodeSent || XA::NeedName())
		{
			Add(Label(TEXT("2. THE CODE FROM THE EMAIL"), 14, Orange), 18);
			Add(Field(&AcctCode, TEXT("123456"), 220, Verify), 6);
			if (XA::NeedName())
			{
				Add(Label(TEXT("3. PICK YOUR PLAYER NAME"), 14, Orange), 18);
				Add(Field(&AcctName, TEXT("3-16 letters or numbers"), 320, Verify), 6);
			}
			Add(Button(XA::NeedName() ? TEXT("CREATE ACCOUNT") : TEXT("SIGN IN"), Verify, 220, 54, 1, 17), 14);
		}
	}
	else
	{
		auto SaveName = [this]() { if (!XeniaAccount::IsBusy()) XeniaAccount::SetName(NewName, [this](bool bOk) { if (bOk) NewName.Reset(); }); };
		auto SendEmail = [this]() { if (!XeniaAccount::IsBusy()) XeniaAccount::RequestEmailChange(NewEmail, [this](bool bOk) { bEmailCodeSent = bEmailCodeSent || bOk; }); };
		auto ConfirmEmail = [this]() { if (!XeniaAccount::IsBusy()) XeniaAccount::ConfirmEmailChange(NewEmail, NewEmailCode, [this](bool bOk) { if (bOk) { NewEmail.Reset(); NewEmailCode.Reset(); bEmailCodeSent = false; } }); };
		Add(Label(FString::Printf(TEXT("%s"), XA::Name().IsEmpty() ? TEXT("Signed in") : *XA::Name()), 26, Txt));
		Add(Label(XA::EmailHint(), 14, Dim), 2);
		Add(Label(TEXT("PLAYER NAME"), 14, Orange), 18);
		Add(Row(Field(&NewName, TEXT("new name"), 320, SaveName), Button(TEXT("CHANGE NAME"), SaveName, 180, 48, 0, 14)), 6);
		Add(Label(TEXT("EMAIL"), 14, Orange), 18);
		Add(Row(Field(&NewEmail, TEXT("new email address"), 320, SendEmail), Button(bEmailCodeSent ? TEXT("SEND AGAIN") : TEXT("SEND CODE"), SendEmail, 180, 48, 0, 14)), 6);
		if (bEmailCodeSent) Add(Row(Field(&NewEmailCode, TEXT("code sent to the new address"), 320, ConfirmEmail), Button(TEXT("CONFIRM"), ConfirmEmail, 180, 48, 1, 14)), 8);
		Add(Label(TEXT("SIGNED-IN DEVICES"), 14, Orange), 18);
		const FDateTime NowUtc = FDateTime::UtcNow();
		for (const XA::FDevice& D : XA::Devices())
		{
			const FTimespan Ago = NowUtc - FDateTime::FromUnixTimestamp(D.LastSeenMs / 1000);
			const FString When = Ago.GetTotalMinutes() < 2 ? FString(TEXT("active now")) : Ago.GetTotalHours() < 48 ? FString::Printf(TEXT("%d h ago"), FMath::Max(1, (int32)Ago.GetTotalHours())) : FString::Printf(TEXT("%d days ago"), (int32)Ago.GetTotalDays());
			const FString Id = D.Id;
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(330)[ Label(D.Label + (D.bCurrent ? TEXT("  (this PC)") : TEXT("")), 15, D.bCurrent ? Cyan : Txt) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(140)[ Label(When, 13, Dim) ] ];
			if (!D.bCurrent) R->AddSlot().AutoWidth()[ Button(TEXT("SIGN OUT"), [Id]() { if (!XeniaAccount::IsBusy()) XeniaAccount::RevokeDevice(Id); }, 130, 34, 3, 12) ];
			Add(R, 4);
		}
		Add(Row(Button(TEXT("SIGN OUT"), []() { if (!XeniaAccount::IsBusy()) XeniaAccount::SignOut(); }, 180, 46, 0, 14),
			Button(TEXT("SIGN OUT EVERYWHERE"), []() { if (!XeniaAccount::IsBusy()) XeniaAccount::SignOutEverywhere(); }, 260, 46, 3, 14)), 18);
	}
	Add(SNew(SBox).WidthOverride(640)[ Label(bBusy ? FString(TEXT("Working...")) : XA::Status(), 14, Cyan, true, true) ], 16);
	return Panel(TEXT("ACCOUNT"), Body, 860.f);
}

// Tab in a match (v0.8): hotbar + backpack, the Storage Crate (at base) and the Gear Bench (at base), plus who's on.
// ---------------------------------------------------------------- v0.10 Fortnite-easy inventory widgets
namespace XeniaInvUI
{
	enum ESrc : uint8 { SrcInv = 0, SrcStash = 1, SrcBag = 2 };
	using FDropFn = TFunction<void(uint8, int32)>;
	using FClickFn = TFunction<void(bool)>;
	using FVoidFn = TFunction<void()>;

	// what you're dragging: the source list and index; the server re-checks everything
	class FItemDrag : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FItemDrag, FDragDropOperation)
		uint8 Src = 0; int32 Index = -1; FXeniaItem Item;
		static TSharedRef<FItemDrag> New(uint8 InSrc, int32 InIndex, const FXeniaItem& InItem)
		{
			TSharedRef<FItemDrag> Op = MakeShared<FItemDrag>();
			Op->Src = InSrc; Op->Index = InIndex; Op->Item = InItem;
			Op->Construct();
			return Op;
		}
		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override
		{
			const FSlateBrush* B = XeniaIcons::Brush(XeniaIcons::NameFor(Item));
			return SNew(SBox).WidthOverride(76).HeightOverride(76)
				[ SNew(SImage).Image(B ? B : White()).ColorAndOpacity(B ? FLinearColor(1, 1, 1, 0.9f) : XeniaIcons::FrameColor(Item)) ];
		}
	};

	// one item slot: icon in a rarity frame, drag it anywhere, click / shift-click to quick-move, right-click to split
	class SItemSlot : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SItemSlot) : _Src(0), _Index(0), _Size(84.f), _bSelected(false), _bHeld(false) {}
			SLATE_ARGUMENT(uint8, Src)
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(FXeniaItem, Item)
			SLATE_ARGUMENT(float, Size)
			SLATE_ARGUMENT(bool, bSelected)
			SLATE_ARGUMENT(bool, bHeld)
			SLATE_ARGUMENT(FString, Corner)
		SLATE_END_ARGS()
		FDropFn OnDropped; FClickFn OnClick; FVoidFn OnRight; FClickFn OnHover;

		void Construct(const FArguments& A)
		{
			Src = A._Src; Index = A._Index; Item = A._Item;
			const FLinearColor C = Item.IsEmpty() ? FLinearColor(1, 1, 1, 0.12f) : XeniaIcons::FrameColor(Item);
			const FLinearColor Fill = Item.IsEmpty() ? FLinearColor(0.03f, 0.05f, 0.07f, 0.85f) : FLinearColor(C.R * 0.18f, C.G * 0.18f, C.B * 0.18f, 0.92f);
			Frame = FSlateRoundedBoxBrush(Fill, 8.f, A._bSelected ? Cyan : (A._bHeld ? FLinearColor(0.25f, 0.95f, 1.f, 0.6f) : FLinearColor(C.R, C.G, C.B, Item.IsEmpty() ? 0.15f : 0.9f)), A._bSelected ? 3.f : 2.f);
			const FSlateBrush* Ic = Item.IsEmpty() ? nullptr : XeniaIcons::Brush(XeniaIcons::NameFor(Item));
			TSharedRef<SOverlay> Ov = SNew(SOverlay)
				+ SOverlay::Slot()[ SNew(SImage).Image(&Frame) ];
			if (Ic) Ov->AddSlot().Padding(A._Size * 0.12f)[ SNew(SImage).Image(Ic) ];
			else if (!Item.IsEmpty()) Ov->AddSlot().Padding(6).VAlign(VAlign_Center)[ Label(Xenia::ItemLabel(Item), 11, C, true, true) ];
			if (!A._Corner.IsEmpty()) Ov->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6, 3)[ Label(A._Corner, 10, Dim) ];
			if (!Item.IsEmpty() && Item.Count > 1) Ov->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(6, 3)[ Label(FString::Printf(TEXT("x%d"), Item.Count), 12, FLinearColor(1.f, 0.85f, 0.35f)) ];
			if (!Item.IsEmpty() && Item.Kind == Xenia::IT_Gun && Item.Attach) Ov->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(6, 3)[ Label(TEXT("+"), 12, Cyan) ];
			ChildSlot[ SNew(SBox).WidthOverride(A._Size).HeightOverride(A._Size)[ Ov ] ];
			if (!Item.IsEmpty()) SetToolTipText(FText::FromString(Xenia::ItemTooltip(Item) + TEXT("\n\nDrag to move  |  Click: quick-move  |  Right-click: split  |  Q: drop")));
		}
		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton) { bPressed = true; return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton) return FReply::Handled();
			return FReply::Unhandled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton && bPressed) { bPressed = false; if (OnClick) OnClick(E.IsShiftDown()); return FReply::Handled(); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton) { if (OnRight) OnRight(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnDragDetected(const FGeometry& G, const FPointerEvent& E) override
		{
			bPressed = false;
			if (Item.IsEmpty()) return FReply::Unhandled();
			return FReply::Handled().BeginDragDrop(FItemDrag::New(Src, Index, Item));
		}
		virtual FReply OnDrop(const FGeometry& G, const FDragDropEvent& E) override
		{
			TSharedPtr<FItemDrag> Op = E.GetOperationAs<FItemDrag>();
			if (!Op.IsValid() || !OnDropped) return FReply::Unhandled();
			OnDropped(Op->Src, Op->Index);
			return FReply::Handled();
		}
		virtual void OnMouseEnter(const FGeometry& G, const FPointerEvent& E) override { SCompoundWidget::OnMouseEnter(G, E); if (OnHover) OnHover(true); }
		virtual void OnMouseLeave(const FPointerEvent& E) override { SCompoundWidget::OnMouseLeave(E); if (OnHover) OnHover(false); }
	private:
		uint8 Src = 0; int32 Index = 0; FXeniaItem Item; bool bPressed = false;
		FSlateRoundedBoxBrush Frame = FSlateRoundedBoxBrush(FLinearColor::Black, 8.f);
	};

	// a pane you can drop items onto (the crate side: drop anywhere on it to store)
	class SDropZone : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDropZone) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		FDropFn OnDropped;
		void Construct(const FArguments& A) { ChildSlot[ A._Content.Widget ]; }
		virtual FReply OnDrop(const FGeometry& G, const FDragDropEvent& E) override
		{
			TSharedPtr<FItemDrag> Op = E.GetOperationAs<FItemDrag>();
			if (!Op.IsValid() || !OnDropped) return FReply::Unhandled();
			OnDropped(Op->Src, Op->Index);
			return FReply::Handled();
		}
	};

	static TSharedRef<SWidget> SmallIcon(const FString& Name, float Sz, const FLinearColor& Fallback)
	{
		const FSlateBrush* B = XeniaIcons::Brush(Name);
		return SNew(SBox).WidthOverride(Sz).HeightOverride(Sz)[ SNew(SImage).Image(B ? B : White()).ColorAndOpacity(B ? FLinearColor::White : Fallback) ];
	}
}

FReply SXeniaMenu::OnDrop(const FGeometry& G, const FDragDropEvent& E)
{
	// dropped outside every slot and pane: drop it on the ground
	TSharedPtr<XeniaInvUI::FItemDrag> Op = E.GetOperationAs<XeniaInvUI::FItemDrag>();
	if (Op.IsValid() && Screen == EScreen::Inventory && Op->Src == XeniaInvUI::SrcInv && Owner.IsValid())
		if (AXeniaCharacter* P = Cast<AXeniaCharacter>(Owner->GetPawn())) { P->DoDropItem(Op->Index); InvHover = -1; return FReply::Handled(); }
	return SCompoundWidget::OnDrop(G, E);
}

TSharedRef<SWidget> SXeniaMenu::BuildInventory()
{
	using namespace XeniaInvUI;
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	AXeniaCharacter* P = O.IsValid() ? Cast<AXeniaCharacter>(O->GetPawn()) : nullptr;
	if (!P) return Panel(TEXT("INVENTORY"), Label(TEXT("Not in a match."), 18, Dim));
	TWeakObjectPtr<AXeniaCharacter> WP = P;
	// players (the old Tab scoreboard)
	TSharedRef<SVerticalBox> Players = SNew(SVerticalBox);
	Players->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[ Label(TEXT("PLAYERS"), 16, Orange) ];
	if (const AGameStateBase* GS = O->GetWorld()->GetGameState())
		for (const APlayerState* PS : GS->PlayerArray)
			if (PS && !PS->IsABot()) Players->AddSlot().AutoHeight().Padding(0, 2)[ Label(FString::Printf(TEXT("%s   %d ms"), *PS->GetPlayerName(), FMath::RoundToInt(PS->GetPingInMilliseconds())), 13, Txt, false) ];
	if (!P->bItems)
	{
		TSharedRef<SVerticalBox> B = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Real items (hotbar, backpack, ammo, heals, gadgets, loot capsules) are on the Xenia server. Join it from the main menu."), 16, Dim, false, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[ Players ];
		return Panel(TEXT("INVENTORY"), B, 900.f);
	}
	int32 Funds[4]; P->Funds(Funds);
	auto Can = [&Funds](const int32 C[4]) { for (int32 t = 0; t < 4; ++t) if (Funds[t] < C[t]) return false; return true; };
	const int32 St = O->StationType;
	AXeniaBag* Bag = St == 100 ? Cast<AXeniaBag>(O->StationActor.Get()) : nullptr;
	TWeakObjectPtr<AXeniaBag> WBag = Bag;
	const bool bCrate = St == XeniaBase::P_Crate;
	if (InvPick >= P->Inv.Num()) InvPick = -1;

	// ---- the player's side: hotbar, backpack, ammo pouch
	auto InvSlot = [this, WP, P, bCrate](int32 i, float Size) -> TSharedRef<SWidget>
	{
		const FXeniaItem It = P->Inv.IsValidIndex(i) ? P->Inv[i] : FXeniaItem();
		const bool bHot = i < Xenia::HotSlots;
		TSharedPtr<SItemSlot> W;
		SAssignNew(W, SItemSlot).Src(SrcInv).Index(i).Item(It).Size(Size).bSelected(InvPick == i).bHeld(bHot && i == P->HotSel)
			.Corner(bHot ? FString::Printf(TEXT("%d%s"), i + 1, i == Xenia::InsuredSlot ? TEXT(" INS") : TEXT("")) : FString());
		W->OnDropped = [this, WP, i](uint8 Src, int32 From)
		{
			if (!WP.IsValid()) return;
			if (Src == SrcInv) { if (From != i) WP->DoMoveItem(From, i); }
			else if (Src == SrcStash) WP->DoTake(From);
			else if (Src == SrcBag) if (AXeniaPlayerController* PC = Owner.Get()) WP->ServerBagOp(Cast<AXeniaBag>(PC->StationActor.Get()), 0, (uint8)From);
			InvPick = -1;
		};
		W->OnClick = [this, WP, i, bCrate](bool bShift)
		{
			if (!WP.IsValid() || !WP->Inv.IsValidIndex(i)) return;
			if (bCrate && !WP->Inv[i].IsEmpty()) { WP->DoStore(i); InvPick = -1; return; }   // at the crate a click stores it
			if (bShift) { WP->DoInvOp(1, i); InvPick = -1; return; }                          // shift-click: hotbar <-> backpack
			if (InvPick >= 0 && InvPick != i) { WP->DoMoveItem(InvPick, i); InvPick = -1; }    // the v0.8 click-click move still works
			else InvPick = (InvPick == i || WP->Inv[i].IsEmpty()) ? -1 : i;
			Refresh();
		};
		W->OnRight = [WP, i]() { if (WP.IsValid()) WP->DoInvOp(0, i); };
		W->OnHover = [this, i](bool b) { if (b) InvHover = i; else if (InvHover == i) InvHover = -1; };
		return W.ToSharedRef();
	};
	TSharedRef<SVerticalBox> Mine = SNew(SVerticalBox);
	Mine->AddSlot().AutoHeight()[ Label(TEXT("HOTBAR"), 18, Orange) ];
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 i = 0; i < Xenia::HotSlots; ++i) Row->AddSlot().AutoWidth().Padding(0, 6, 6, 0)[ InvSlot(i, 84.f) ];
		Mine->AddSlot().AutoHeight()[ Row ];
	}
	Mine->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Label(FString::Printf(TEXT("BACKPACK  (%d slots)"), P->PackSlots), 18, Orange) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("SORT"), [WP]() { if (WP.IsValid()) WP->DoInvOp(2); }, 90, 30, 0, 12) ]
	];
	for (int32 i = Xenia::HotSlots; i < P->InvSize(); i += 6)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 6 && i + c < P->InvSize(); ++c) Row->AddSlot().AutoWidth().Padding(0, 6, 6, 0)[ InvSlot(i + c, 84.f) ];
		Mine->AddSlot().AutoHeight()[ Row ];
	}
	// ammo pouch: physical ammo, one pool per type (it doesn't take slots); drops in your capsule if you go down
	Mine->AddSlot().AutoHeight().Padding(0, 14, 0, 4)[ Label(TEXT("AMMO POUCH"), 16, Orange) ];
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 a = 0; a < Xenia::NumAmmo; ++a)
		{
			const int32 Have = P->Pouch.IsValidIndex(a) ? P->Pouch[a] : 0;
			const bool bUsing = P->HoldingGun() && P->AmmoType() == a;
			TSharedRef<SWidget> Tile = SNew(SBox).WidthOverride(88)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SmallIcon(XeniaIcons::NameForAmmo(a), 44.f, Xenia::ItemColor(Xenia::MakeItem(Xenia::ItemOfAmmo(a), 1))) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(Xenia::AmmoName(a), 10, bUsing ? Cyan : Dim) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(FString::Printf(TEXT("%d/%d"), Have, Xenia::PouchCap(a)), 12, Have > 0 ? Txt : Red) ]
			];
			Tile->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s: %d of %d carried.\nCraft it at the Workbench, loot it from boxes, ruins and capsules."), Xenia::AmmoName(a), Have, Xenia::PouchCap(a))));
			Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[ Tile ];
		}
		Mine->AddSlot().AutoHeight()[ Row ];
	}
	// what's selected (click an item): its card and the simple actions
	if (InvPick >= 0 && P->Inv.IsValidIndex(InvPick) && !P->Inv[InvPick].IsEmpty())
	{
		const int32 Pk = InvPick;
		const FXeniaItem& It = P->Inv[Pk];
		TSharedRef<SHorizontalBox> Acts = SNew(SHorizontalBox);
		Acts->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("DROP"), [this, WP, Pk]() { if (WP.IsValid()) WP->DoDropItem(Pk); InvPick = -1; Refresh(); }, 90, 32, 3, 12) ];
		if (It.Count > 1) Acts->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("SPLIT"), [WP, Pk]() { if (WP.IsValid()) WP->DoInvOp(0, Pk); }, 90, 32, 0, 12) ];
		Acts->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(Pk < Xenia::HotSlots ? TEXT("TO BACKPACK") : TEXT("TO HOTBAR"), [this, WP, Pk]() { if (WP.IsValid()) WP->DoInvOp(1, Pk); InvPick = -1; }, 140, 32, 0, 12) ];
		Mine->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[ Label(Xenia::ItemTooltip(It), 12, Xenia::ItemColor(It), false, true) ];
		Mine->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ Acts ];
	}
	else Mine->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[ Label(TEXT("Drag items to move or stack them. Drag outside the window (or hover + Q) to drop. Shift-click: hotbar <-> backpack. Right-click: split a stack."), 12, Dim, false, true) ];

	// ---- the other side: whatever you pressed E on
	TSharedRef<SVerticalBox> Side = SNew(SVerticalBox);
	FString OreS = TEXT("BANKED ORE ");
	for (int32 t = 0; t < 4; ++t) OreS += FString::Printf(TEXT("  %s %d"), Xenia::OreShort(t), Funds[t]);
	auto CraftRow = [&](int32 k) -> TSharedRef<SWidget>
	{
		int32 C[4]; Xenia::ItemCost(k, C);
		const FXeniaItem Show = Xenia::MakeItem(k, 1);
		const int32 N = Xenia::IsAmmoItem(k) ? Xenia::AmmoCraftCount(Xenia::AmmoOfItem(k)) : 1;
		TSharedRef<SWidget> R = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[ SmallIcon(XeniaIcons::NameFor(Show), 40.f, Xenia::ItemColor(Show)) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Label(N > 1 ? FString::Printf(TEXT("%s  x%d"), Xenia::ItemName(k), N) : FString(Xenia::ItemName(k)), 13, Xenia::ItemColor(Show)) ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(XeniaBase::CostText(C), 11, Can(C) ? Cyan : Red, false) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Button(TEXT("CRAFT"), [WP, k]() { if (WP.IsValid()) WP->DoBench(0, (uint8)k, 0); }, 96, 32, Can(C) ? 1 : 0, 12) ];
		R->SetToolTipText(FText::FromString(Xenia::ItemTooltip(Show)));
		return R;
	};
	auto ForgeGuns = [&]()
	{
		const AXeniaBase* Bs = AXeniaBase::Get(P->GetWorld());
		const int32 HaveTier = (Bs && Bs->bClaimed) ? Bs->CoreTier : XeniaBase::WorldBenchTier;
		Side->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[ Label(TEXT("FORGE A GUN"), 15, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[ Label(TEXT("World workshops forge up to Rare. Better guns need a core on your plot."), 12, Dim, false, true) ];
		for (int32 r = 1; r <= 4; ++r)
		{
			int32 C[4]; XeniaBase::GunCost(r, C);
			const bool bTier = HaveTier >= XeniaBase::GunTier(r);
			Side->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Label(FString(Xenia::RarityName(r)).ToUpper(), 13, Xenia::RarityColor(r)) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 2, 0, 0)[ Label(bTier ? XeniaBase::CostText(C) : FString::Printf(TEXT("needs core tier %d"), XeniaBase::GunTier(r)), 12, bTier ? (Can(C) ? Cyan : Red) : Dim) ]
			];
			if (!bTier) continue;
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 w = 0; w < Xenia::NumWeapons; ++w)
			{
				FString N = Xenia::Weapon(w).Name; int32 Sp; if (N.FindChar(TEXT(' '), Sp)) N = N.Mid(Sp + 1);
				Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(N.ToUpper(), [WP, w, r]() { if (WP.IsValid()) WP->DoCraft(0, (uint8)w, (uint8)r); }, 120, 30, 0, 11) ];
			}
			Side->AddSlot().AutoHeight()[ Row ];
		}
	};
	auto GunSmith = [&]()
	{
		const int32 Sel = InvPick >= 0 ? InvPick : P->HotSel;
		const FXeniaItem* G = P->Inv.IsValidIndex(Sel) && P->Inv[Sel].Kind == Xenia::IT_Gun ? &P->Inv[Sel] : nullptr;
		Side->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[ Label(G ? FString::Printf(TEXT("GUN: %s"), *Xenia::ItemLabel(*G)) : FString(TEXT("Click a gun on the left (or hold it) to work on it")), 13, G ? Xenia::ItemColor(*G) : Dim, true, true) ];
		if (!G) return;
		const int32 To = G->Gun.Rarity + 1;
		if (To < Xenia::NumRarities)
		{
			int32 C[4]; Xenia::RarityUpCost(To, C);
			Side->AddSlot().AutoHeight().Padding(0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(FString::Printf(TEXT("UPGRADE TO %s"), *FString(Xenia::RarityName(To)).ToUpper()), [WP, Sel]() { if (WP.IsValid()) WP->DoBench(1, (uint8)Sel, 0); }, 220, 32, 1, 12) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 12, Can(C) ? Cyan : Red) ]
			];
		}
		for (int32 a = 1; a < Xenia::NumAttach; ++a)
		{
			int32 C[4]; Xenia::AttachCost(a, C);
			const bool bOn = G->Attach == a;
			Side->AddSlot().AutoHeight().Padding(0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(bOn ? FString::Printf(TEXT("%s (FITTED)"), *FString(Xenia::AttachName(a)).ToUpper()) : FString::Printf(TEXT("FIT %s"), *FString(Xenia::AttachName(a)).ToUpper()), [WP, Sel, a]() { if (WP.IsValid()) WP->DoBench(2, (uint8)Sel, (uint8)a); }, 220, 32, bOn ? 2 : 0, 12) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(bOn ? FString(Xenia::AttachBlurb(a)) : XeniaBase::CostText(C), 12, bOn ? Dim : (Can(C) ? Cyan : Red)) ]
			];
		}
		// v0.11 weapon parts: every part is a trade (green is what you gain, red is what it costs you)
		Side->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[ Label(TEXT("WEAPON PARTS"), 15, Orange) ];
		auto Trade = [](int32 Code) -> TSharedRef<SWidget>
		{
			FString Up, Down; Xenia::PartTradeoff(Code).Split(TEXT(" / "), &Up, &Down);
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Label(Up, 11, FLinearColor(0.35f, 1.f, 0.45f), false) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)[ Label(Down, 11, FLinearColor(1.f, 0.38f, 0.32f), false) ];
		};
		for (int32 sl = 0; sl < Xenia::NumPartSlots; ++sl)
		{
			const int32 V = Xenia::PartOf(G->Parts, sl);
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			Box->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(80)[ Label(FString(Xenia::PartSlotName(sl)).ToUpper(), 12, Dim) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Label(V ? FString(Xenia::PartName(sl * 2 + V - 1)) : FString(TEXT("stock")), 12, V ? Cyan : Dim) ]
				+ SHorizontalBox::Slot().AutoWidth()[ V ? Button(TEXT("TAKE OFF"), [WP, Sel, sl]() { if (WP.IsValid()) WP->DoBench(21, (uint8)Sel, (uint8)sl); }, 100, 26, 0, 11) : SNullWidget::NullWidget ]
			];
			if (V) Box->AddSlot().AutoHeight().Padding(80, 0, 0, 2)[ Trade(sl * 2 + V - 1) ];
			for (int32 vv = 0; vv < 2; ++vv)
			{
				const int32 Code = sl * 2 + vv;
				if (V == vv + 1) continue;
				int32 Have = -1;
				for (int32 i = 0; i < P->Inv.Num(); ++i) if (Xenia::PartCodeOf(P->Inv[i]) == Code) { Have = i; break; }
				int32 C[4]; Xenia::PartCost(Code, C);
				Box->AddSlot().AutoHeight().Padding(80, 2, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ Have >= 0
						? Button(FString::Printf(TEXT("FIT %s"), *FString(Xenia::PartName(Code)).ToUpper()), [WP, Sel, Have]() { if (WP.IsValid()) WP->DoBench(20, (uint8)Sel, (uint8)Have); }, 190, 26, 1, 11)
						: Button(FString::Printf(TEXT("MAKE %s"), *FString(Xenia::PartName(Code)).ToUpper()), [WP, Code]() { if (WP.IsValid()) WP->DoBench(22, (uint8)Code, 0); }, 190, 26, 0, 11) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ Trade(Code) ]
						+ SVerticalBox::Slot().AutoHeight()[ Label(Have >= 0 ? FString(TEXT("in your pack")) : XeniaBase::CostText(C), 10, Have >= 0 ? Cyan : (Can(C) ? Dim : Red), false) ]
					]
				];
			}
			Side->AddSlot().AutoHeight().Padding(0, 4)[ Box ];
		}
		FString BP;
		for (const FXeniaItem& It : P->Blueprint) if (!It.IsEmpty()) BP += (BP.IsEmpty() ? TEXT("") : TEXT(", ")) + Xenia::ItemLabel(It);
		Side->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[ Label(TEXT("LOADOUT BLUEPRINT"), 15, Orange) ];
		Side->AddSlot().AutoHeight()[ Label(BP.IsEmpty() ? FString(TEXT("None saved yet.")) : BP, 12, Dim, false, true) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("SAVE HOTBAR"), [WP]() { if (WP.IsValid()) WP->DoBench(3, 0, 0); }, 140, 32, 0, 12) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("RESTOCK"), [WP]() { if (WP.IsValid()) WP->DoBench(4, 0, 0); }, 120, 32, 1, 12) ]
		];
	};
	auto StashGrid = [&](const TArray<FXeniaItem>& Items, uint8 Src) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
		const int32 Cells = Src == SrcStash ? FMath::Max(Items.Num() + 1, 12) : FMath::Max(Items.Num(), 6);
		for (int32 i = 0; i < Cells; i += 7)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 7 && i + c < Cells; ++c)
			{
				const int32 k = i + c;
				TSharedPtr<SItemSlot> W;
				SAssignNew(W, SItemSlot).Src(Src).Index(k).Item(Items.IsValidIndex(k) ? Items[k] : FXeniaItem()).Size(70.f);
				if (Src == SrcStash)
				{
					W->OnClick = [WP, k](bool) { if (WP.IsValid() && WP->Stash.IsValidIndex(k)) WP->DoTake(k); };
					W->OnDropped = [WP](uint8 S, int32 From) { if (WP.IsValid() && S == SrcInv) WP->DoStore(From); };
				}
				else W->OnClick = [WP, WBag, k](bool) { if (WP.IsValid() && WBag.IsValid()) WP->ServerBagOp(WBag.Get(), 0, (uint8)k); };
				Row->AddSlot().AutoWidth().Padding(0, 6, 6, 0)[ W.ToSharedRef() ];
			}
			Grid->AddSlot().AutoHeight()[ Row ];
		}
		return SNew(SBox).MaxDesiredHeight(470)[ SNew(SScrollBox) + SScrollBox::Slot()[ Grid ] ];
	};

	FString Title = TEXT("INVENTORY  (Tab)");
	if (bCrate)
	{
		Title = TEXT("STORAGE CRATE");
		Side->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Label(FString::Printf(TEXT("STORAGE CRATE  (%d/%d)"), P->Stash.Num(), Xenia::MaxStash), 18, Orange) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("TAKE ALL"), [WP]() { if (WP.IsValid()) WP->DoInvOp(4); }, 110, 30, 1, 12) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("SORT"), [WP]() { if (WP.IsValid()) WP->DoInvOp(3); }, 80, 30, 0, 12) ]
		];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ Label(TEXT("Click or drag an item across to move it. Your crate is yours alone; loot capsules that seal come home here."), 12, Dim, false, true) ];
		TSharedPtr<SDropZone> Z;
		SAssignNew(Z, SDropZone)[ StashGrid(P->Stash, SrcStash) ];
		Z->OnDropped = [WP](uint8 S, int32 From) { if (WP.IsValid() && S == SrcInv) WP->DoStore(From); };
		Side->AddSlot().AutoHeight()[ Z.ToSharedRef() ];
	}
	else if (St == 100)
	{
		Title = TEXT("LOOT CAPSULE");
		if (!Bag) Side->AddSlot().AutoHeight()[ Label(TEXT("The capsule is gone."), 14, Dim) ];
		else
		{
			FString Why;
			const bool bMine = Bag->CanTakeOne(P, Why);
			Side->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Label(FString::Printf(TEXT("%s'S CAPSULE%s"), *Bag->OwnerName.ToUpper(), Bag->bPvPDrop ? TEXT("  (PvP: open to all)") : TEXT("")), 18, Orange) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("TAKE ALL"), [WP, WBag]() { if (WP.IsValid() && WBag.IsValid()) WP->ServerBagOp(WBag.Get(), 1, 0); }, 120, 32, 1, 12) ]
			];
			FString Ore;
			for (int32 t = 0; t < 4; ++t) if (Bag->Ore[t] > 0) Ore += FString::Printf(TEXT("%s%d %s"), Ore.IsEmpty() ? TEXT("") : TEXT(", "), Bag->Ore[t], Xenia::OreName(t));
			if (Bag->NumGuns > 0) Ore += FString::Printf(TEXT("%s%d armory gun%s"), Ore.IsEmpty() ? TEXT("") : TEXT(", "), Bag->NumGuns, Bag->NumGuns > 1 ? TEXT("s") : TEXT(""));
			if (!Ore.IsEmpty()) Side->AddSlot().AutoHeight().Padding(0, 4)[ Label(TEXT("Also inside (TAKE ALL): ") + Ore, 12, Cyan, false, true) ];
			if (!bMine) Side->AddSlot().AutoHeight().Padding(0, 4)[ Label(Why, 12, Dim, false, true) ];
			Side->AddSlot().AutoHeight()[ StashGrid(Bag->Items, SrcBag) ];
		}
	}
	else if (St == 101)
	{
		// v0.11 rocket pad: load your haul, hold the pad through the boot-up, and it flies home. Or fake it.
		Title = TEXT("ROCKET PAD");
		TWeakObjectPtr<AXeniaRocketPad> WPad = Cast<AXeniaRocketPad>(O->StationActor.Get());
		const FXeniaHaul H = XeniaHaul::Peek(P);
		Side->AddSlot().AutoHeight()[ Label(WPad.IsValid() ? FString(AXeniaRocketPad::PadName(WPad->PadIndex)).ToUpper() : FString(TEXT("ROCKET PAD")), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ SNew(STextBlock).Font(Font(16)).AutoWrapText(true).Text_Lambda([WPad]() { return FText::FromString(WPad.IsValid() ? WPad->StatusText() : FString(TEXT("The pad is gone."))); }).ColorAndOpacity(FSlateColor(Cyan)) ];
		Side->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[ Label(TEXT("YOUR HAUL  (backpack and carried ore; your hotbar stays with you)"), 14, Orange) ];
		Side->AddSlot().AutoHeight()[ Label(H.IsEmpty() ? FString(TEXT("Nothing to send: fill your backpack first.")) : H.Text(), 13, H.IsEmpty() ? Dim : Txt, false, true) ];
		auto PadBtn = [&](const TCHAR* Text, uint8 Which, int32 Style)
		{
			return Button(Text, [WP, WPad, Which]() { if (WP.IsValid() && WPad.IsValid()) WP->ServerPadOp(WPad.Get(), Which); }, 300, 38, Style, 13);
		};
		Side->AddSlot().AutoHeight().Padding(0, 12, 0, 4)[ PadBtn(TEXT("LOAD HAUL & LAUNCH"), 0, H.IsEmpty() ? 0 : 1) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ PadBtn(TEXT("FAKE LAUNCH  (bait)"), 1, 0) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ PadBtn(TEXT("CLAIM THE ROCKET"), 2, 0) ];
		Side->AddSlot().AutoHeight().Padding(0, 10)[ Label(TEXT("The engines take 60 to 120 seconds to warm up, and everyone on the planet can hear and see the smoke. Stay on the pad until liftoff: if raiders hold it instead, the rocket and the loot are theirs. A fake launch looks and sounds exactly the same, with an empty hold: set a mine or a turret and leave."), 12, Dim, false, true) ];
	}
	else if (St == XeniaBase::P_Workbench)
	{
		Title = TEXT("WORKBENCH");
		Side->AddSlot().AutoHeight()[ Label(TEXT("WORKBENCH: RECIPES"), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[ Label(OreS, 13, Cyan) ];
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (int32 k = Xenia::IT_MedKit; k < Xenia::NumItemKinds; ++k)
			if (Xenia::IsCraftableItem(k)) List->AddSlot().AutoHeight().Padding(0, 3)[ CraftRow(k) ];
		if (P->PackSlots < Xenia::MaxPack)
		{
			int32 C[4]; Xenia::PackCost(P->PackSlots, C);
			List->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("BACKPACK +2"), [WP]() { if (WP.IsValid()) WP->DoBench(5, 0, 0); }, 160, 32, 0, 12) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 12, Can(C) ? Cyan : Red) ]
			];
		}
		Side->AddSlot().AutoHeight()[ SNew(SBox).MaxDesiredHeight(360)[ SNew(SScrollBox) + SScrollBox::Slot()[ List ] ] ];
		ForgeGuns();
		Side->AddSlot().AutoHeight().Padding(0, 6)[ Label(TEXT("Gunsmithing (rarity, attachments, parts) is at the Weapon bench."), 12, Dim, false, true) ];
	}
	else if (St == XeniaBase::P_WeaponBench)
	{
		Title = TEXT("WEAPON BENCH");
		Side->AddSlot().AutoHeight()[ Label(TEXT("WEAPON BENCH: GUNSMITHING"), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[ Label(OreS, 13, Cyan) ];
		ForgeGuns();
		GunSmith();
	}
	else if (St == XeniaBase::P_Refinery)
	{
		Title = TEXT("REFINERY");
		Side->AddSlot().AutoHeight()[ Label(TEXT("REFINERY: ORE INTO BETTER ORE"), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[ Label(OreS, 13, Cyan) ];
		Side->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("The refinery also produces on its own over time. Here you can push banked ore up a tier right now."), 12, Dim, false, true) ];
		for (int32 t = 0; t < 3; ++t)
		{
			const int32 Per = Xenia::RefineIn(t);
			Side->AddSlot().AutoHeight().Padding(0, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SmallIcon(XeniaIcons::NameFor(Xenia::MakeItem(Xenia::IT_Ferrite + t, 1)), 36.f, Xenia::OreColor(t)) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[ Label(FString::Printf(TEXT("%d %s  ->  1 %s"), Per, Xenia::OreName(t), Xenia::OreName(t + 1)), 13, Xenia::OreColor(t + 1)) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[ SmallIcon(XeniaIcons::NameFor(Xenia::MakeItem(Xenia::IT_Ferrite + t + 1, 1)), 36.f, Xenia::OreColor(t + 1)) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 6, 0)[ Button(TEXT("x1"), [WP, t]() { if (WP.IsValid()) WP->DoBench(10, (uint8)t, 1); }, 60, 32, Funds[t] >= Per ? 1 : 0, 12) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("x5"), [WP, t]() { if (WP.IsValid()) WP->DoBench(10, (uint8)t, 5); }, 60, 32, Funds[t] >= Per * 5 ? 1 : 0, 12) ]
			];
		}
	}
	else if (St == XeniaBase::P_MedStation)
	{
		Title = TEXT("MED STATION");
		Side->AddSlot().AutoHeight()[ Label(TEXT("MED STATION"), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ Label(FString::Printf(TEXT("HP %d / %d"), FMath::CeilToInt(P->Health), FMath::CeilToInt(P->MaxHealth)), 15, P->Health < P->MaxHealth ? Red : Cyan) ];
		Side->AddSlot().AutoHeight().Padding(0, 4)[ Button(TEXT("PATCH UP TO FULL  (free, every 45 s)"), [WP]() { if (WP.IsValid()) WP->DoBench(11, 0, 0); }, 360, 38, 1, 13) ];
		Side->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[ Label(TEXT("Make heals for the road"), 14, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[ Label(OreS, 13, Cyan) ];
		for (int32 k : { (int32)Xenia::IT_MedKit, (int32)Xenia::IT_Stim, (int32)Xenia::IT_Shield }) Side->AddSlot().AutoHeight().Padding(0, 3)[ CraftRow(k) ];
	}
	else
	{
		Side->AddSlot().AutoHeight()[ Label(TEXT("STATIONS"), 18, Orange) ];
		Side->AddSlot().AutoHeight().Padding(0, 4, 0, 10)[ Label(FString::Printf(TEXT("Walk up to a Workbench, Weapon bench, Refinery, Storage Crate, Med station or loot capsule and press %s to use it. Build stations with %s on your plot."), *XeniaSettings::KeyLabel(XeniaSettings::Beam), *XeniaSettings::KeyLabel(XeniaSettings::Build)), 13, Dim, false, true) ];
		Side->AddSlot().AutoHeight().Padding(0, 2, 0, 10)[ Label(OreS, 13, Cyan) ];
		Side->AddSlot().AutoHeight()[ Players ];
	}

	FString Head;
	if (P->IsProtected()) Head = FString::Printf(TEXT("NEW-PLAYER PROTECTION  %d:%02d left  (ends if you attack a player)"), int32(P->ProtectLeft) / 60, int32(P->ProtectLeft) % 60);
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(Head, 14, Cyan) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(560)[ Mine ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(30) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Side ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
		[ SNew(STextBlock).Font(Font(15)).Text_Lambda([WP]() { return FText::FromString(WP.IsValid() && WP->BaseMsgT > 0.f ? WP->BaseMsg : FString()); })
			.ColorAndOpacity_Lambda([WP]() { return FSlateColor(WP.IsValid() && WP->bBaseMsgOk ? Cyan : Red); }) ];
	if (St >= 0) Body->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ Label(FString::Printf(TEXT("Walk away, take damage, or press %s / Esc to close."), *XeniaSettings::KeyLabel(XeniaSettings::Beam)), 12, Dim) ];
	return Panel(Title, Body, 1400.f);
}
