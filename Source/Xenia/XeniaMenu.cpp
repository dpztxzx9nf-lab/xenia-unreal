#include "XeniaMenu.h"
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
	if (S != EScreen::Settings) { RebindAction = -1; SettingsNote.Reset(); }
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

FReply SXeniaMenu::OnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	if (Screen == EScreen::Settings && RebindAction >= 0)
	{
		const FKey K = E.GetKey();
		if (K == EKeys::Escape) { RebindAction = -1; SettingsNote = TEXT("Rebind cancelled."); Refresh(); return FReply::Handled(); }
		FString Why;
		if (XeniaSettings::CanBind(K, Why)) { XeniaSettings::SetKey(RebindAction, K); SettingsNote = FString::Printf(TEXT("%s is now %s."), XeniaSettings::ActionName(RebindAction), *K.GetDisplayName().ToString()); RebindAction = -1; }
		else SettingsNote = Why;
		Refresh();
		return FReply::Handled();
	}
	if (E.GetKey() == EKeys::Escape) { Back(); return FReply::Handled(); }
	if (E.GetKey() == EKeys::Tab && Screen == EScreen::Inventory) { if (Owner.IsValid()) Owner->ClosePause(); return FReply::Handled(); }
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
	Left->AddSlot().AutoHeight()[ Choice(TEXT("GRAPHICS QUALITY"), { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC") }, XS::Quality(), [](int32 I) { XS::SetQuality(I); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("WINDOW"), { TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED") }, XS::WindowMode(), [](int32 I) { XS::SetWindowMode(I); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("VSYNC"), { TEXT("ON"), TEXT("OFF") }, XS::VSync() ? 0 : 1, [](int32 I) { XS::SetVSync(I == 0); }) ];
	Left->AddSlot().AutoHeight()[ Choice(TEXT("FRAME RATE LIMIT"), { TEXT("60"), TEXT("120"), TEXT("144"), TEXT("165"), TEXT("240"), TEXT("UNLIMITED") }, XS::FpsCapIndex(), [](int32 I) { XS::SetFpsCapIndex(I); }) ];
	Left->AddSlot().AutoHeight()[ Slider(TEXT("VOLUME"), []() { return XS::Volume(); }, [](float V) { XS::SetVolume(V); }, []() { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(XS::Volume() * 100.f)); }) ];
	Left->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[ Label(TEXT("Quality, window, vsync and the frame rate limit apply at once and are remembered. A limit near your screen's refresh rate keeps aiming smooth and the PC cooler."), 12, Dim, false, true) ];

	TSharedRef<SVerticalBox> Keys = SNew(SVerticalBox);
	Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("KEYS  (click one, then press the new key)"), 13, Dim) ];
	for (int32 i = 0; i < XS::NumActions; ++i)
	{
		const bool bWait = RebindAction == i;
		Keys->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SBox).WidthOverride(230)[ Label(XS::ActionName(i), 15, Txt) ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(bWait ? FString(TEXT("PRESS A KEY...")) : XS::KeyLabel(i).ToUpper(), [this, i]() { RebindAction = i; SettingsNote = TEXT("Press the new key (Esc cancels)."); Refresh(); }, 190, 38, bWait ? 1 : 0, 14) ]
		];
	}
	Keys->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("RESET KEYS"), [this]() { XS::ResetKeys(); RebindAction = -1; SettingsNote = TEXT("Keys reset to defaults."); Refresh(); }, 190, 38, 3, 14) ]
	];
	Keys->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[ SNew(SBox).WidthOverride(430)[ Label(TEXT("Fixed keys: WASD move, Q / wheel pick a piece, M map, Tab scores, Esc menu, left mouse shoots, right mouse aims down sights. Sensitivity, controller sticks and the test range are under CONTROLS."), 12, Dim, false, true) ] ];
	Keys->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[ SNew(SBox).WidthOverride(430)[ Label(SettingsNote, 14, Orange, true, true) ] ];
	Keys->AddSlot().AutoHeight().Padding(0, 18, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("CONTROLS"), [this]() { Show(EScreen::Controls); }, 170, 44, 1, 15) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[ Button(TEXT("ACCOUNT"), [this]() { Show(EScreen::Account); }, 170, 44, 1, 15) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0)[ Label(XeniaAccount::IsSignedIn() ? FString::Printf(TEXT("Signed in as %s"), *XeniaAccount::Name()) : FString(TEXT("Not signed in")), 13, Dim) ]
	];

	return Panel(TEXT("SETTINGS"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Left ]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(50) ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Keys ],
		1060.f);
}

TSharedRef<SWidget> SXeniaMenu::BuildControls()
{
	namespace XS = XeniaSettings;
	TWeakObjectPtr<AXeniaPlayerController> O = Owner;
	// a slider with a box you can type the exact number into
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
	// column 1: sensitivity (mouse and right stick)
	TSharedRef<SVerticalBox> C1 = SNew(SVerticalBox);
	C1->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("SENSITIVITY"), 18, Orange) ];
	for (int32 i = 0; i < XS::NumSens; ++i)
		C1->AddSlot().AutoHeight()[ Num(XS::SensName(i), XS::SensMin, XS::SensMax, [i]() { return XS::Sens(i); }, [i](float V) { XS::SetSens(i, V); }) ];
	C1->AddSlot().AutoHeight()[ Toggle(TEXT("AIM DOWN SIGHTS"), !XS::AdsToggle(), [](bool b) { XS::SetAdsToggle(!b); }, TEXT("HOLD"), TEXT("TOGGLE")) ];
	// column 2: controller
	TSharedRef<SVerticalBox> C2 = SNew(SVerticalBox);
	C2->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("CONTROLLER"), 18, Orange) ];
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < XS::NumCurves; ++c)
			Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(XS::CurveName(c), [this, c]() { XS::SetStickCurve(c); Refresh(); }, 112, 36, XS::StickCurve() == c ? 2 : 0, 12) ];
		C2->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[ Label(TEXT("LOOK RESPONSE CURVE"), 12, Dim) ];
		C2->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[ Row ];
	}
	C2->AddSlot().AutoHeight()[ Num(TEXT("LEFT STICK  INNER DEADZONE"), 0.f, 0.5f, []() { return XS::DeadInner(XS::MoveStick); }, [](float V) { XS::SetDeadInner(XS::MoveStick, V); }) ];
	C2->AddSlot().AutoHeight()[ Num(TEXT("LEFT STICK  OUTER DEADZONE"), 0.5f, 1.f, []() { return XS::DeadOuter(XS::MoveStick); }, [](float V) { XS::SetDeadOuter(XS::MoveStick, V); }) ];
	C2->AddSlot().AutoHeight()[ Num(TEXT("RIGHT STICK  INNER DEADZONE"), 0.f, 0.5f, []() { return XS::DeadInner(XS::LookStick); }, [](float V) { XS::SetDeadInner(XS::LookStick, V); }) ];
	C2->AddSlot().AutoHeight()[ Num(TEXT("RIGHT STICK  OUTER DEADZONE"), 0.5f, 1.f, []() { return XS::DeadOuter(XS::LookStick); }, [](float V) { XS::SetDeadOuter(XS::LookStick, V); }) ];
	C2->AddSlot().AutoHeight()[ Toggle(TEXT("LOOK ACCELERATION (stick held at the edge turns faster)"), XS::LookAccel(), [](bool b) { XS::SetLookAccel(b); }) ];
	C2->AddSlot().AutoHeight()[ Num(TEXT("ACCELERATION RAMP-UP STRENGTH"), 0.f, 1.f, []() { return XS::AccelStrength(); }, [](float V) { XS::SetAccelStrength(V); }) ];
	// column 3: mouse and general
	TSharedRef<SVerticalBox> C3 = SNew(SVerticalBox);
	C3->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Label(TEXT("MOUSE & GENERAL"), 18, Orange) ];
	C3->AddSlot().AutoHeight()[ Toggle(TEXT("INVERT LOOK UP / DOWN"), XS::InvertY(), [](bool b) { XS::SetInvertY(b); }) ];
	C3->AddSlot().AutoHeight()[ Toggle(TEXT("RAW MOUSE INPUT (no smoothing)"), XS::RawMouse(), [](bool b) { XS::SetRawMouse(b); }) ];
	C3->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ SNew(SBox).WidthOverride(300)[ Label(TEXT("Type a number in a box and press Enter for an exact value. Everything saves at once."), 12, Dim, false, true) ] ];
	C3->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[ Button(TEXT("TEST RANGE"), [O]() { if (O.IsValid()) O->PlayRange(); }, 240, 50, 1, 16) ];
	C3->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ SNew(SBox).WidthOverride(300)[ Label(TEXT("Targets at 10, 25, 50 and 80 m, unlimited rounds, no Rattlers. Try your settings, then Esc > MAIN MENU."), 12, Dim, false, true) ] ];
	C3->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[ Button(TEXT("RESET CONTROLS"), [this]() { XS::ResetControls(); Refresh(); }, 240, 40, 3, 14) ];
	return Panel(TEXT("CONTROLS"),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ C1 ]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(36) ]
		+ SHorizontalBox::Slot().AutoWidth()[ C2 ]
		+ SHorizontalBox::Slot().AutoWidth()[ Gap(36) ]
		+ SHorizontalBox::Slot().AutoWidth()[ C3 ],
		1320.f);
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
	for (int32 r = 1; r <= 4; ++r)
	{
		int32 C[4]; XeniaBase::GunCost(r, C);
		const bool bTier = B->CoreTier >= XeniaBase::GunTier(r);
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
TSharedRef<SWidget> SXeniaMenu::BuildInventory()
{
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
			+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Real items (hotbar, backpack, heals, gadgets, loot capsules) are on the Xenia server. Join it from the main menu."), 16, Dim, false, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0)[ Players ];
		return Panel(TEXT("INVENTORY"), B, 900.f);
	}
	int32 Funds[4]; P->Funds(Funds);
	auto Can = [&Funds](const int32 C[4]) { for (int32 t = 0; t < 4; ++t) if (Funds[t] < C[t]) return false; return true; };
	const bool bCrate = P->NearPiece(XeniaBase::P_Crate, XeniaBase::CraftRange);
	const bool bBench = P->NearPiece(XeniaBase::P_Workbench, XeniaBase::CraftRange);
	if (InvPick >= P->Inv.Num()) InvPick = -1;

	auto SlotButton = [this, WP, P](int32 i) -> TSharedRef<SWidget>
	{
		const FXeniaItem It = P->Inv.IsValidIndex(i) ? P->Inv[i] : FXeniaItem();
		const bool bHot = i < Xenia::HotSlots;
		const int32 Kind = InvPick == i ? 2 : ((bHot && i == P->HotSel) ? 1 : 0);
		FString Top = bHot ? FString::Printf(TEXT("%d%s"), i + 1, i == Xenia::InsuredSlot ? TEXT("  INSURED") : TEXT("")) : FString(TEXT("pack"));
		const FString Name = It.IsEmpty() ? FString(TEXT("-")) : Xenia::ItemLabel(It);
		const FLinearColor Col = It.IsEmpty() ? Dim : Xenia::ItemColor(It);
		return SNew(SBox).WidthOverride(200).HeightOverride(70)
		[
			SNew(SButton).ButtonStyle(&Style(Kind)).ContentPadding(FMargin(8, 4))
			.OnClicked_Lambda([this, WP, i]()
			{
				if (!WP.IsValid()) return FReply::Handled();
				if (InvPick < 0) { if (WP->Inv.IsValidIndex(i) && !WP->Inv[i].IsEmpty()) InvPick = i; }
				else { if (InvPick != i) WP->DoMoveItem(InvPick, i); InvPick = -1; }
				Refresh();
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Label(Top, 10, i == Xenia::InsuredSlot ? Cyan : Dim) ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(Name, 13, Col, true, true) ]
			]
		];
	};

	// ---- column 1: hotbar and backpack
	TSharedRef<SVerticalBox> Col1 = SNew(SVerticalBox);
	Col1->AddSlot().AutoHeight()[ Label(TEXT("HOTBAR"), 18, Orange) ];
	Col1->AddSlot().AutoHeight()[ Label(TEXT("1-6 or the mouse wheel switch. Slot 1 is insured: it never drops."), 12, Dim, false, true) ];
	for (int32 r = 0; r < 2; ++r)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 3; ++c) Row->AddSlot().AutoWidth().Padding(0, 6, 6, 0)[ SlotButton(r * 3 + c) ];
		Col1->AddSlot().AutoHeight()[ Row ];
	}
	Col1->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[ Label(FString::Printf(TEXT("BACKPACK  (%d slots)"), P->PackSlots), 18, Orange) ];
	for (int32 i = Xenia::HotSlots; i < P->InvSize(); i += 3)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 3 && i + c < P->InvSize(); ++c) Row->AddSlot().AutoWidth().Padding(0, 6, 6, 0)[ SlotButton(i + c) ];
		Col1->AddSlot().AutoHeight()[ Row ];
	}
	if (InvPick >= 0)
	{
		const int32 Pk = InvPick;
		TSharedRef<SHorizontalBox> Acts = SNew(SHorizontalBox);
		Acts->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("DROP"), [this, WP, Pk]() { if (WP.IsValid()) WP->DoDropItem(Pk); InvPick = -1; Refresh(); }, 100, 34, 3, 13) ];
		if (bCrate) Acts->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("TO CRATE"), [this, WP, Pk]() { if (WP.IsValid()) WP->DoStore(Pk); InvPick = -1; Refresh(); }, 120, 34, 1, 13) ];
		Acts->AddSlot().AutoWidth()[ Button(TEXT("CANCEL"), [this]() { InvPick = -1; Refresh(); }, 100, 34, 0, 13) ];
		Col1->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[ Label(TEXT("Click another slot to move it there."), 12, Cyan) ];
		Col1->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ Acts ];
	}
	else Col1->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[ Label(TEXT("Click an item to move, drop or store it."), 12, Dim) ];

	// ---- column 2: Storage Crate
	TSharedRef<SVerticalBox> Col2 = SNew(SVerticalBox);
	Col2->AddSlot().AutoHeight()[ Label(FString::Printf(TEXT("STORAGE CRATE  (%d/%d)"), P->Stash.Num(), Xenia::MaxStash), 18, Orange) ];
	if (!bCrate) Col2->AddSlot().AutoHeight().Padding(0, 6)[ Label(TEXT("Stand at your Storage Crate (build one with B) to store and take items. Loot capsules that seal come home here."), 13, Dim, false, true) ];
	{
		TSharedRef<SScrollBox> SB = SNew(SScrollBox);
		for (int32 s = 0; s < P->Stash.Num(); ++s)
		{
			const FXeniaItem& It = P->Stash[s];
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ Label(Xenia::ItemLabel(It), 13, Xenia::ItemColor(It), true, true) ];
			if (bCrate) Row->AddSlot().AutoWidth()[ Button(TEXT("TAKE"), [WP, s]() { if (WP.IsValid()) WP->DoTake(s); }, 80, 30, 0, 12) ];
			SB->AddSlot().Padding(0, 3)[ Row ];
		}
		Col2->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[ SNew(SBox).HeightOverride(420)[ SB ] ];
	}
	Col2->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[ Players ];

	// ---- column 3: Gear Bench
	TSharedRef<SVerticalBox> Col3 = SNew(SVerticalBox);
	Col3->AddSlot().AutoHeight()[ Label(TEXT("GEAR BENCH"), 18, Orange) ];
	FString Ore = TEXT("ORE ");
	for (int32 t = 0; t < 4; ++t) Ore += FString::Printf(TEXT("  %s %d"), Xenia::OreShort(t), Funds[t]);
	Col3->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[ Label(Ore, 13, Cyan) ];
	if (!bBench) Col3->AddSlot().AutoHeight()[ Label(TEXT("Stand at your Gear Bench (the Workbench) to craft, upgrade and fit attachments. Guns are crafted from the base menu (F)."), 13, Dim, false, true) ];
	else
	{
		for (int32 k = Xenia::IT_MedKit; k < Xenia::NumItemKinds; ++k)
		{
			int32 C[4]; Xenia::ItemCost(k, C);
			Col3->AddSlot().AutoHeight().Padding(0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(FString::Printf(TEXT("CRAFT %s"), *FString(Xenia::ItemName(k)).ToUpper()), [WP, k]() { if (WP.IsValid()) WP->DoBench(0, (uint8)k, 0); }, 200, 32, 0, 12) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 12, Can(C) ? Cyan : Red) ]
			];
		}
		const int32 Sel = InvPick >= 0 ? InvPick : P->HotSel;
		const FXeniaItem* G = P->Inv.IsValidIndex(Sel) && P->Inv[Sel].Kind == Xenia::IT_Gun ? &P->Inv[Sel] : nullptr;
		Col3->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[ Label(G ? FString::Printf(TEXT("GUN: %s"), *Xenia::ItemLabel(*G)) : FString(TEXT("Select a gun (click it, or hold it) to upgrade it")), 13, G ? Xenia::ItemColor(*G) : Dim, true, true) ];
		if (G)
		{
			const int32 To = G->Gun.Rarity + 1;
			if (To < Xenia::NumRarities)
			{
				int32 C[4]; Xenia::RarityUpCost(To, C);
				Col3->AddSlot().AutoHeight().Padding(0, 3)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ Button(FString::Printf(TEXT("UPGRADE TO %s"), *FString(Xenia::RarityName(To)).ToUpper()), [this, WP, Sel]() { if (WP.IsValid()) WP->DoBench(1, (uint8)Sel, 0); }, 200, 32, 1, 12) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 12, Can(C) ? Cyan : Red) ]
				];
			}
			for (int32 a = 1; a < Xenia::NumAttach; ++a)
			{
				int32 C[4]; Xenia::AttachCost(a, C);
				const bool bOn = G->Attach == a;
				Col3->AddSlot().AutoHeight().Padding(0, 3)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ Button(bOn ? FString::Printf(TEXT("%s (FITTED)"), *FString(Xenia::AttachName(a)).ToUpper()) : FString::Printf(TEXT("FIT %s"), *FString(Xenia::AttachName(a)).ToUpper()), [WP, Sel, a]() { if (WP.IsValid()) WP->DoBench(2, (uint8)Sel, (uint8)a); }, 200, 32, bOn ? 2 : 0, 12) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(bOn ? FString(Xenia::AttachBlurb(a)) : XeniaBase::CostText(C), 12, bOn ? Dim : (Can(C) ? Cyan : Red)) ]
				];
			}
		}
		Col3->AddSlot().AutoHeight().Padding(0, 12, 0, 2)[ Label(TEXT("LOADOUT BLUEPRINT"), 15, Orange) ];
		FString BP;
		for (const FXeniaItem& It : P->Blueprint) if (!It.IsEmpty()) BP += (BP.IsEmpty() ? TEXT("") : TEXT(", ")) + Xenia::ItemLabel(It);
		Col3->AddSlot().AutoHeight()[ Label(BP.IsEmpty() ? FString(TEXT("None saved yet.")) : BP, 12, Dim, false, true) ];
		Col3->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("SAVE HOTBAR"), [WP]() { if (WP.IsValid()) WP->DoBench(3, 0, 0); }, 140, 32, 0, 12) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("RESTOCK"), [WP]() { if (WP.IsValid()) WP->DoBench(4, 0, 0); }, 120, 32, 1, 12) ]
		];
		if (P->PackSlots < Xenia::MaxPack)
		{
			int32 C[4]; Xenia::PackCost(P->PackSlots, C);
			Col3->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("BACKPACK +2"), [WP]() { if (WP.IsValid()) WP->DoBench(5, 0, 0); }, 160, 32, 0, 12) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[ Label(XeniaBase::CostText(C), 12, Can(C) ? Cyan : Red) ]
			];
		}
	}

	FString Head;
	if (P->IsProtected()) Head = FString::Printf(TEXT("NEW-PLAYER PROTECTION  %d:%02d left  (ends if you attack a player)"), int32(P->ProtectLeft) / 60, int32(P->ProtectLeft) % 60);
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(Head, 14, Cyan) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Col1 ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(26) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Col2 ]
			+ SHorizontalBox::Slot().AutoWidth()[ Gap(26) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Col3 ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
		[ SNew(STextBlock).Font(Font(15)).Text_Lambda([WP]() { return FText::FromString(WP.IsValid() && WP->BaseMsgT > 0.f ? WP->BaseMsg : FString()); })
			.ColorAndOpacity_Lambda([WP]() { return FSlateColor(WP.IsValid() && WP->bBaseMsgOk ? Cyan : Red); }) ];
	return Panel(TEXT("INVENTORY  (Tab)"), Body, 1560.f);
}
