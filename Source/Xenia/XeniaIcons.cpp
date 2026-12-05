#include "XeniaIcons.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Brushes/SlateImageBrush.h"
#include "Styling/SlateBrush.h"

namespace XeniaIcons
{
	static TMap<FString, UTexture2D*> GTex;
	static TMap<FString, TSharedPtr<FSlateBrush>> GBrush;

	FString NameForAmmo(int32 A)
	{
		static const TCHAR* N[] = { TEXT("ammo_light"), TEXT("ammo_heavy"), TEXT("ammo_shells"), TEXT("ammo_cells"), TEXT("ammo_rockets") };
		return (A >= 0 && A < Xenia::NumAmmo) ? N[A] : TEXT("");
	}

	FString NameFor(const FXeniaItem& It)
	{
		if (It.IsEmpty()) return FString();
		if (It.Kind == Xenia::IT_Gun)
		{
			static const TCHAR* G[] = { TEXT("gun_rifle"), TEXT("gun_scatter"), TEXT("gun_longshot"), TEXT("gun_wasp"), TEXT("gun_arc"), TEXT("gun_thumper") };
			return It.Gun.Type < Xenia::NumWeapons ? G[It.Gun.Type] : TEXT("gun_rifle");
		}
		if (Xenia::IsAmmoItem(It.Kind)) return NameForAmmo(Xenia::AmmoOfItem(It.Kind));
		switch (It.Kind)
		{
		case Xenia::IT_MedKit: return TEXT("item_medkit");
		case Xenia::IT_Stim: return TEXT("item_stim");
		case Xenia::IT_Shield: return TEXT("item_shield");
		case Xenia::IT_Grenade: return TEXT("item_grenade");
		case Xenia::IT_Cover: return TEXT("item_cover");
		case Xenia::IT_Smoke: return TEXT("item_smoke");
		case Xenia::IT_Mine: return TEXT("item_mine");
		case Xenia::IT_Turret: return TEXT("item_turret");
		case Xenia::IT_Part: return TEXT("item_part");
		case Xenia::IT_Bedroll: return TEXT("item_bedroll");
		case Xenia::IT_Meat: return TEXT("item_meat");
		case Xenia::IT_Hide: return TEXT("item_hide");
		case Xenia::IT_Shard: return TEXT("item_shard");
		case Xenia::IT_Horn: return TEXT("item_horn");
		case Xenia::IT_Wood: return TEXT("item_wood");
		case Xenia::IT_Stone: return TEXT("item_stone");
		case Xenia::IT_Water: return TEXT("item_water");
		case Xenia::IT_Plasma: return TEXT("item_plasma");
		default: break;
		}
		static const TCHAR* O[] = { TEXT("ore_ferrite"), TEXT("ore_cobaltine"), TEXT("ore_emberite"), TEXT("ore_voidstone") };
		const int32 Ore = Xenia::IsOreItem(It.Kind) ? It.Kind - Xenia::IT_Ferrite : -1;
		return (Ore >= 0 && Ore < 4) ? O[Ore] : FString();
	}

	UTexture2D* Get(const FString& Name)
	{
		if (Name.IsEmpty() || IsRunningDedicatedServer()) return nullptr;
		if (UTexture2D** F = GTex.Find(Name)) return *F;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Xenia/UI/Icons") / (Name + TEXT(".png"));
		UTexture2D* T = FPaths::FileExists(Path) ? FImageUtils::ImportFileAsTexture2D(Path) : nullptr;
		if (T) { T->AddToRoot(); T->Filter = TF_Trilinear; }
		else UE_LOG(LogTemp, Warning, TEXT("XeniaIcons missing %s"), *Path);
		GTex.Add(Name, T);
		return T;
	}

	UTexture2D* For(const FXeniaItem& It) { return Get(NameFor(It)); }

	const FSlateBrush* Brush(const FString& Name)
	{
		if (TSharedPtr<FSlateBrush>* F = GBrush.Find(Name)) return F->Get();
		UTexture2D* T = Get(Name);
		TSharedPtr<FSlateBrush> B;
		if (T)
		{
			B = MakeShared<FSlateBrush>();
			B->SetResourceObject(T);
			B->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
			B->DrawAs = ESlateBrushDrawType::Image;
		}
		GBrush.Add(Name, B);
		return B.Get();
	}

	FLinearColor FrameColor(const FXeniaItem& It)
	{
		if (It.Kind == Xenia::IT_Gun) return Xenia::RarityColor(It.Gun.Rarity);
		return Xenia::ItemColor(It);
	}

	int32 NumLoaded() { int32 N = 0; for (const auto& P : GTex) if (P.Value) ++N; return N; }
}
