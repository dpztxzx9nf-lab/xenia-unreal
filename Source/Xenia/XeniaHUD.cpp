#include "XeniaHUD.h"
#include "XeniaWorld.h"
#include "XeniaPOI.h"
#include "XeniaSites.h"
#include "XeniaWorkshop.h"
#include "XeniaBuggy.h"
#include "XeniaExtract.h"
#include "XeniaIcons.h"
#include "Engine/Texture2D.h"
#include "XeniaTelemetry.h"
#include "XeniaSettings.h"
#include "XeniaBag.h"
#include "XeniaCharacter.h"
#include "XeniaGameState.h"
#include "XeniaPlayerController.h"
#include "XeniaOreNode.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaRattler.h"
#include "XeniaCamp.h"
#include "XeniaCave.h"
#include "XeniaCaveData.h"
#include "XeniaBase.h"
#include "XeniaFeel.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void AXeniaHUD::DrawCentered(const FString& Str, float Y, UFont* F, float Scale, const FLinearColor& C)
{
	float TW, TH; GetTextSize(Str, TW, TH, F, Scale);
	DrawText(Str, FLinearColor(0, 0, 0, C.A * 0.6f), Canvas->ClipX * 0.5f - TW * 0.5f + 2, Y + 2, F, Scale);
	DrawText(Str, C, Canvas->ClipX * 0.5f - TW * 0.5f, Y, F, Scale);
}

void AXeniaHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = H / 1080.f;
	const float Dt = GetWorld()->GetDeltaSeconds();
	HelpT += Dt;
	const double Ms = Dt * 1000.0;
	SmoothMs = SmoothMs <= 0.0 ? Ms : FMath::Lerp(SmoothMs, Ms, 0.05);
	UFont* Big = XeniaFeel::HudFont(GEngine->GetLargeFont());
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont());
	AXeniaCharacter* P = Cast<AXeniaCharacter>(GetOwningPawn());
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetOwningPlayerController());
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	XeniaTelemetry::Frame(Dt, GS ? (GetNetMode() == NM_Client ? FString(TEXT("server")) : Xenia::ModeName(GS->Mode)) : FString(TEXT("?")));
	if (GS && GS->Mode == EXeniaMode::Menu) return;
	if (PC && PC->IsMenuOpen() && !P) return;

	// perf readout (top-right)
	const FString Perf = FString::Printf(TEXT("%.0f fps  %.2f ms"), 1000.0 / FMath::Max(SmoothMs, 0.01), SmoothMs);
	float TW, TH; GetTextSize(Perf, TW, TH, Med, S * 1.2f);
	DrawText(Perf, FLinearColor(0.7f, 1, 0.8f), W - TW - 20 * S, 16 * S, Med, S * 1.2f);
	if (GS)
	{
		const TCHAR* Sky = GS->WeatherKind == 2 ? TEXT("STORM") : (GS->WeatherKind == 1 ? TEXT("RAIN") : TEXT("CLEAR"));
		const FString Wx = FString::Printf(TEXT("%s  %d°C  wind %d"), Sky, (int32)GS->TempC, (int32)GS->WindKph);
		float WW, WH; GetTextSize(Wx, WW, WH, Med, S * 0.85f);
		const FLinearColor Wc = GS->WeatherKind == 0 ? FLinearColor(0.75f, 0.8f, 0.85f, 0.7f) : FLinearColor(0.55f, 0.75f, 1.f, 0.9f);
		DrawText(Wx, Wc, W - WW - 20 * S, 16 * S + TH + 4 * S, Med, S * 0.85f);
	}

	if (!P) return;
	// v0.13 THE NEW WORLD: say which region you just walked into
	AreaT += Dt; AreaCheckT -= Dt;
	if (AreaCheckT <= 0.f)
	{
		AreaCheckT = 0.5f;
		const FString A = XeniaWorld::AreaName(P->GetActorLocation());
		if (A != AreaNow) { const bool bFirst = AreaNow.IsEmpty(); AreaNow = A; AreaT = bFirst ? 1.5f : 0.f; }
	}
	if (AreaT < 5.f && !AreaNow.IsEmpty())
	{
		const float Al = FMath::Clamp(FMath::Min(AreaT / 0.6f, (5.f - AreaT) / 1.2f), 0.f, 1.f);
		DrawCentered(AreaNow.ToUpper(), H * 0.16f, Big, S * 1.25f, FLinearColor(0.92f, 0.88f, 0.8f, Al));
		DrawCentered(FString::Printf(TEXT("%.1f km from the landing"), FVector2D(P->GetActorLocation()).Size() / 100000.f), H * 0.16f + 44 * S, Med, S * 0.95f, FLinearColor(0.8f, 0.78f, 0.72f, Al * 0.85f));
	}
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	// open PvP: always show whether other players can hurt you right here
	if (GS && GS->bPvP && !P->bDead)
	{
		const bool bSafe = Xenia::InSafeZone(P->GetActorLocation());
		DrawCentered(bSafe ? TEXT("SAFE ZONE  -  no PvP here") : TEXT("PvP ON  -  other players can hurt you"), 20 * S, Med, S * 0.95f,
			bSafe ? FLinearColor(0.45f, 1.f, 0.6f, 0.9f) : FLinearColor(1.f, 0.35f, 0.25f, 0.9f));
		if (bSafe != bWasSafe) { bWasSafe = bSafe; ZoneFlashT = 2.5f; }
		if ((ZoneFlashT -= GetWorld()->GetDeltaSeconds()) > 0.f)
			DrawCentered(bSafe ? TEXT("ENTERING THE SAFE ZONE") : TEXT("LEAVING THE SAFE ZONE  -  PvP IS ON"), H * 0.22f, Big, S * 1.1f,
				bSafe ? FLinearColor(0.45f, 1.f, 0.6f, FMath::Min(1.f, ZoneFlashT)) : FLinearColor(1.f, 0.35f, 0.25f, FMath::Min(1.f, ZoneFlashT)));
	}

	DrawNameTags(P, S);
	// damage vignette + direction
	if (P->HurtFlash > 0.f) DrawRect(FLinearColor(0.8f, 0.05f, 0.02f, P->HurtFlash * 0.9f), 0, 0, W, H);
	DrawHurtArrow(P, S);

	// crosshair
	const float CX = W * 0.5f, CY = H * 0.5f, G = (FMath::Lerp(7.f, 3.f, P->AdsT) + (P->SpreadDeg() * 9.f + P->Weapon().Spread * 4.f) * P->AdsSpreadMul()) * S, L = FMath::Lerp(9.f, 7.f, P->AdsT) * S;
	const FLinearColor CC(1, 1, 1, 0.9f);
	// scoped (the Longshot and other 2x+ optics): dark frame and fine cross lines
	if (P->IsScopedNow())
	{
		const float R = H * 0.42f, A = FMath::Clamp((P->AdsT - 0.5f) * 2.f, 0.f, 1.f);
		DrawRect(FLinearColor(0, 0, 0, 0.92f * A), 0, 0, CX - R, H); DrawRect(FLinearColor(0, 0, 0, 0.92f * A), CX + R, 0, W - CX - R, H);
		DrawRect(FLinearColor(0, 0, 0, 0.5f * A), CX - R, 0, 2 * R, CY - R); DrawRect(FLinearColor(0, 0, 0, 0.5f * A), CX - R, CY + R, 2 * R, H - CY - R);
		DrawLine(CX - R, CY, CX - 14 * S, CY, FLinearColor(0, 0, 0, 0.85f * A), 1.5f * S); DrawLine(CX + 14 * S, CY, CX + R, CY, FLinearColor(0, 0, 0, 0.85f * A), 1.5f * S);
		DrawLine(CX, CY + 14 * S, CX, CY + R, FLinearColor(0, 0, 0, 0.85f * A), 1.5f * S);
	}
	if (P->HitMarker > 0.f || P->KillMarker > 0.f)
	{
		// v0.11: your colour and size (Settings > Hit markers); a kill is always red, a headshot always yellow
		const float HS = XeniaSettings::HitSize();
		const FLinearColor HC = P->KillMarker > 0.f ? FLinearColor(1, 0.15f, 0.1f) : (P->CritMarker > 0.f ? FLinearColor(1, 0.85f, 0.1f) : XeniaSettings::HitColorValue(XeniaSettings::HitColor()));
		const float A = (P->KillMarker > 0.f ? 16.f : 11.f) * S * HS, B = 5.f * S * HS, T = (P->KillMarker > 0.f ? 3.f : 2.f) * S * FMath::Max(1.f, HS);
		DrawLine(CX - A, CY - A, CX - B, CY - B, HC, T); DrawLine(CX + A, CY - A, CX + B, CY - B, HC, T);
		DrawLine(CX - A, CY + A, CX - B, CY + B, HC, T); DrawLine(CX + A, CY + A, CX + B, CY + B, HC, T);
	}
	if (P->ShieldBreakT > 0.f)
	{
		// shield broke: a quick blue ring cracks open round the crosshair
		const float K = 1.f - P->ShieldBreakT / 0.45f, R = (14.f + 22.f * K) * S * XeniaSettings::HitSize();
		const FLinearColor SC(0.35f, 0.8f, 1.f, 1.f - K);
		for (int32 i = 0; i < 10; ++i)
		{
			if (i % 3 == 1) continue;   // the gaps are the crack
			const float A0 = i * PI / 5.f, A1 = A0 + PI / 5.f;
			DrawLine(CX + R * FMath::Cos(A0), CY + R * FMath::Sin(A0), CX + R * FMath::Cos(A1), CY + R * FMath::Sin(A1), SC, 2.5f * S);
		}
	}
	if (XeniaSettings::HitNumbers())
		for (const AXeniaCharacter::FHitNum& N : P->HitNums)
		{
			const FVector Sp = Project(N.At + FVector(0, 0, 60.f * N.T));
			if (Sp.Z <= 0.f) continue;
			const bool bKill = N.Flags & 8, bHead = N.Flags & 4, bSh = N.Flags & 1;
			const FLinearColor NC = bKill ? FLinearColor(1, 0.2f, 0.15f) : (bHead ? FLinearColor(1, 0.85f, 0.1f) : (bSh ? FLinearColor(0.4f, 0.8f, 1.f) : XeniaSettings::HitColorValue(XeniaSettings::HitColor())));
			const float Sc = S * XeniaSettings::HitSize() * (bHead || bKill ? 1.35f : 1.05f);
			const FString T = FString::Printf(TEXT("%d"), FMath::Max(1, FMath::RoundToInt(N.Dmg)));
			float TW2, TH2; GetTextSize(T, TW2, TH2, Med, Sc);
			const float Al = FMath::Clamp(1.4f - N.T * 1.6f, 0.f, 1.f);
			DrawText(T, FLinearColor(0, 0, 0, 0.6f * Al), Sp.X - TW2 * 0.5f + 1.5f, Sp.Y - TH2 + 1.5f, Med, Sc);
			DrawText(T, FLinearColor(NC.R, NC.G, NC.B, Al), Sp.X - TW2 * 0.5f, Sp.Y - TH2, Med, Sc);
		}
	DrawLine(CX - G - L, CY, CX - G, CY, CC, 2 * S); DrawLine(CX + G, CY, CX + G + L, CY, CC, 2 * S);
	DrawLine(CX, CY - G - L, CX, CY - G, CC, 2 * S); DrawLine(CX, CY + G, CX, CY + G + L, CC, 2 * S);
	DrawRect(CC, CX - 1.5f * S, CY - 1.5f * S, 3 * S, 3 * S);

	// health bar (bottom-left) + loadout
	const float BX = 40 * S, BY = H - 70 * S, BW = 360 * S, BH = 22 * S;
	DrawRect(FLinearColor(0, 0, 0, 0.6f), BX - 3 * S, BY - 3 * S, BW + 6 * S, BH + 6 * S);
	const float F = FMath::Clamp(P->Health / FMath::Max(P->MaxHealth, 1.f), 0.f, 1.f);
	DrawRect(FLinearColor::LerpUsingHSV(FLinearColor(1, 0.1f, 0.05f), FLinearColor(0.2f, 1, 0.6f), F), BX, BY, BW * F, BH);
	DrawText(FString::Printf(TEXT("HP %d"), FMath::CeilToInt(P->Health)), FLinearColor::White, BX + 8 * S, BY - 30 * S, Med, S * 1.3f);
	DrawText(FString::Printf(TEXT("%s  |  %s"), *P->WeaponLabel(), Xenia::PerkName(P->Loadout.Perk)), P->WeaponColor(), BX + 8 * S, BY + 30 * S, Med, S * 1.05f);
	if (P->EmberT > 0.f) DrawText(FString::Printf(TEXT("CHARGED ROUNDS  %d:%02d"), int32(P->EmberT) / 60, int32(P->EmberT) % 60), FLinearColor(1.f, 0.6f, 0.2f), BX + 8 * S, BY - 58 * S, Med, S * 1.05f);

	// v0.8: shield over the health bar, the hotbar (bottom centre), healing channel and new-player protection
	if (P->bItems)
	{
		if (P->Shield > 0.f) DrawRect(FLinearColor(0.3f, 0.75f, 1.f, 0.95f), BX, BY - 9 * S, BW * FMath::Clamp(P->Shield / Xenia::MaxShield, 0.f, 1.f), 6 * S);
		const float SW = 92 * S, SH = 64 * S, Gp = 8 * S;
		const float HX = CX - (Xenia::HotSlots * SW + (Xenia::HotSlots - 1) * Gp) * 0.5f, HY = H - SH - 26 * S;
		for (int32 i = 0; i < Xenia::HotSlots; ++i)
		{
			const float X = HX + i * (SW + Gp);
			const bool bSel = i == P->HotSel;
			const FXeniaItem It = P->Inv.IsValidIndex(i) ? P->Inv[i] : FXeniaItem();
			const FLinearColor Edge = bSel ? FLinearColor(0.3f, 0.95f, 1.f, 1.f) : FLinearColor(1, 1, 1, 0.18f);
			DrawRect(FLinearColor(0, 0, 0, bSel ? 0.7f : 0.5f), X, HY, SW, SH);
			DrawRect(Edge, X, HY, SW, bSel ? 3 * S : 1.5f * S);
			DrawRect(Edge, X, HY + SH - (bSel ? 3 : 1.5f) * S, SW, bSel ? 3 * S : 1.5f * S);
			if (!It.IsEmpty())
			{
				// v0.10: a real icon in a rarity frame (falls back to the name if the icon file is missing)
				const FLinearColor C = XeniaIcons::FrameColor(It);
				DrawRect(FLinearColor(C.R, C.G, C.B, 0.16f), X, HY, SW, SH);
				DrawRect(FLinearColor(C.R, C.G, C.B, 0.95f), X, HY + SH - 5 * S, SW, 5 * S);
				DrawRect(FLinearColor(C.R, C.G, C.B, 0.7f), X, HY, 2 * S, SH);
				DrawRect(FLinearColor(C.R, C.G, C.B, 0.7f), X + SW - 2 * S, HY, 2 * S, SH);
				if (UTexture2D* Ic = XeniaIcons::For(It))
				{
					const float IS = SH - 12 * S;
					DrawTexture(Ic, X + (SW - IS) * 0.5f, HY + 4 * S, IS, IS, 0, 0, 1, 1, FLinearColor::White, BLEND_Translucent);
				}
				else
				{
					FString N = It.Kind == Xenia::IT_Gun ? (Xenia::IsStockGun(It.Gun) ? FString(Xenia::Weapon(It.Gun.Type).Name) : Xenia::GunName(It.Gun)) : FString(Xenia::ItemName(It.Kind));
					if (N.Len() > 11) N = N.Left(10) + TEXT(".");
					DrawText(N, FLinearColor::White, X + 6 * S, HY + 20 * S, Med, S * 0.8f);
				}
				if (It.Count > 1) DrawText(FString::Printf(TEXT("x%d"), It.Count), FLinearColor(1.f, 0.85f, 0.35f), X + SW - 30 * S, HY + 40 * S, Med, S * 0.85f);
			}
			DrawText(FString::Printf(TEXT("%d"), i + 1), FLinearColor(1, 1, 1, 0.6f), X + 5 * S, HY + 2 * S, Med, S * 0.75f);
		}
		DrawCentered(TEXT("Tab  INVENTORY"), HY - 22 * S, Med, S * 0.75f, FLinearColor(1, 1, 1, 0.45f));
		// v0.10 E-to-use: what you're looking at
		const FString Use = P->UsePrompt();
		if (!Use.IsEmpty()) DrawCentered(Use, CY + 64 * S, Med, S * 1.05f, FLinearColor(1.f, 0.85f, 0.35f, 0.98f));
		if (const AXeniaBuggy* Bg = P->Vehicle)
		{
			// v0.14 driving: a big speedometer
			const FString Sp = FString::Printf(TEXT("%.0f"), Bg->SpeedKmh());
			float SpW, SpH; GetTextSize(Sp, SpW, SpH, Big, S * 1.4f);
			DrawText(Sp, FLinearColor(1.f, 0.85f, 0.35f), Canvas->ClipX * 0.5f - SpW * 0.5f, Canvas->ClipY - 250 * S, Big, S * 1.4f);
			DrawCentered(Bg->IsBoat() ? (Bg->IsFloating() ? TEXT("KM/H  -  AT SEA") : TEXT("KM/H  -  AGROUND, REVERSE OFF THE SAND")) : (Bg->IsFloating() ? TEXT("KM/H  -  AFLOAT") : TEXT("KM/H")), Canvas->ClipY - 250 * S + SpH + 2 * S, Med, S * 0.85f, FLinearColor(1, 1, 1, 0.8f));
		}
		if (P->ItemUseT > 0.f && P->ItemUseDur > 0.f)
		{
			const float F2 = 1.f - P->ItemUseT / P->ItemUseDur;
			DrawRect(FLinearColor(0, 0, 0, 0.55f), CX - 90 * S, CY + 70 * S, 180 * S, 9 * S);
			DrawRect(FLinearColor(0.35f, 1.f, 0.6f, 0.95f), CX - 90 * S, CY + 70 * S, 180 * S * FMath::Clamp(F2, 0.f, 1.f), 9 * S);
			DrawCentered(P->UseKind == Xenia::IT_Shield || (P->Held() && P->Held()->Kind == Xenia::IT_Shield) ? TEXT("CHARGING SHIELD") : TEXT("HEALING"), CY + 84 * S, Med, S * 0.9f, FLinearColor(0.35f, 1.f, 0.6f));
		}
		else if (!P->HoldingGun() && P->Held() && !P->bBuild)
			DrawCentered(FString::Printf(TEXT("Click to use: %s"), Xenia::ItemBlurb(P->Held()->Kind)), CY + 46 * S, Med, S * 0.85f, FLinearColor(0.35f, 1.f, 0.6f, 0.9f));
		if (P->IsProtected())
			DrawText(FString::Printf(TEXT("NEW-PLAYER PROTECTION  %d:%02d"), int32(P->ProtectLeft) / 60, int32(P->ProtectLeft) % 60), FLinearColor(0.3f, 0.95f, 1.f), BX + 8 * S, BY - (P->EmberT > 0.f ? 86 : 58) * S, Med, S * 1.0f);
		if (P->StimT > 0.f) DrawText(FString::Printf(TEXT("STIM  %.0f"), P->StimT), FLinearColor(1.f, 0.85f, 0.3f), BX + 220 * S, BY - 30 * S, Med, S * 1.0f);
	}

	// ammo: magazine / reserve, right of the health bar
	if (P->HoldingGun())
	{
		const int32 MagNow = P->ShownMag(), MagMax = P->MagSize();
		const bool bInf = P->InfiniteRounds();
		const bool bLow = MagNow <= FMath::Max(1, MagMax / 4);
		const FLinearColor MC = MagNow == 0 ? FLinearColor(1.f, 0.25f, 0.2f) : (bLow ? FLinearColor(1.f, 0.7f, 0.25f) : FLinearColor::White);
		const float AX = BX + BW + 34 * S, AY = BY - 30 * S;
		const FString MagS = FString::Printf(TEXT("%d"), MagNow);
		float MW, MH; GetTextSize(MagS, MW, MH, Big, S * 1.7f);
		DrawText(MagS, MC, AX, AY - 6 * S, Big, S * 1.7f);
		const bool bHeat = P->Weapon().ReloadStyle == Xenia::RS_Heat;
		const FString Res = bInf ? FString(TEXT("/  INF")) : FString::Printf(TEXT("/  %d %s"), P->Rounds, *FString(Xenia::AmmoName(P->Weapon().Ammo)).ToUpper());
		DrawText(bHeat ? FString::Printf(TEXT("HEAT %d%%   %s"), FMath::RoundToInt(100.f * (1.f - (float)MagNow / FMath::Max(1, MagMax))), bInf ? TEXT("CELLS INF") : *FString::Printf(TEXT("CELLS %d"), P->Rounds)) : Res,
			P->Rounds > 0 || bInf ? FLinearColor(0.8f, 0.85f, 0.9f) : FLinearColor(1.f, 0.3f, 0.25f), AX + MW + 10 * S, AY + 14 * S, Med, S * 1.15f);
		// one pip per round (or a bar for big magazines)
		const float PipY = AY + MH + 2 * S, PipW = 190 * S;
		if (MagMax <= 12) for (int32 i = 0; i < MagMax; ++i) DrawRect(i < MagNow ? MC : FLinearColor(1, 1, 1, 0.15f), AX + i * (PipW / MagMax), PipY, PipW / MagMax - 3 * S, 6 * S);
		else { DrawRect(FLinearColor(1, 1, 1, 0.15f), AX, PipY, PipW, 6 * S); DrawRect(MC, AX, PipY, PipW * MagNow / FMath::Max(1, MagMax), 6 * S); }
		const float Beam = P->BeamWear;
		DrawText(FString::Printf(TEXT("BEAM  %d%%"), FMath::RoundToInt(Beam)), Beam <= 0.f ? FLinearColor(1.f, 0.3f, 0.25f) : (Beam < 25.f ? FLinearColor(1.f, 0.7f, 0.25f) : FLinearColor(1.f, 0.6f, 0.25f, 0.8f)), AX, PipY + 12 * S, Med, S * 0.85f);
		// under the crosshair: the reload bar, or what to press
		if (P->LocalReloadT > 0.f || P->bReloading)
		{
			const float F2 = P->LocalReloadDur > 0.f ? 1.f - P->LocalReloadT / P->LocalReloadDur : 0.5f;
			DrawRect(FLinearColor(0, 0, 0, 0.55f), CX - 70 * S, CY + 46 * S, 140 * S, 8 * S);
			DrawRect(FLinearColor(1.f, 0.85f, 0.35f, 0.95f), CX - 70 * S, CY + 46 * S, 140 * S * FMath::Clamp(F2, 0.f, 1.f), 8 * S);
			const int32 RS = P->Weapon().ReloadStyle;
			DrawCentered(RS == Xenia::RS_Heat ? TEXT("VENTING") : (RS == Xenia::RS_Shell ? TEXT("LOADING SHELLS  -  fire to stop") : (RS == Xenia::RS_Single ? TEXT("LOADING ROCKET") : TEXT("RELOADING"))), CY + 58 * S, Med, S * 0.9f, FLinearColor(1.f, 0.85f, 0.35f, 0.95f));
		}
		else if (MagNow == 0 && !P->bBuild)
			DrawCentered(P->Rounds > 0 || bInf ? FString::Printf(TEXT("%s  RELOAD"), *XeniaSettings::KeyLabel(XeniaSettings::Reload).ToUpper()) : FString::Printf(TEXT("NO %s  -  loot Rattlers or craft some at the Workbench"), *FString(Xenia::AmmoName(P->Weapon().Ammo)).ToUpper()), CY + 46 * S, Med, S * 1.0f, FLinearColor(1.f, 0.35f, 0.25f, 0.95f));
		else if (bLow && !P->bBuild) DrawCentered(TEXT("LOW"), CY + 46 * S, Med, S * 0.85f, FLinearColor(1.f, 0.7f, 0.25f, 0.8f));
	}

	// ore + kills (bottom-right)
	// Alpha boss bar / objectives
	{
		const FString Ore = FString::Printf(TEXT("MINED  %d"), P->Ore);
		GetTextSize(Ore, TW, TH, Big, S * 1.6f);
		DrawText(Ore, FLinearColor(0.3f, 0.95f, 1.f), W - TW - 40 * S, H - 110 * S, Big, S * 1.6f);
		// per-tier counts, rarest last
		float OX = W - 40 * S;
		for (int32 t = Xenia::NumOreTiers - 1; t >= 0; --t)
		{
			// the stockpile (what the forge and the base spend), not just this run's haul
			const FString Tt = FString::Printf(TEXT("%s %d"), Xenia::OreShort(t), P->Bank[t]);
			GetTextSize(Tt, TW, TH, Med, S);
			OX -= TW;
			DrawText(Tt, P->Bank[t] > 0 ? Xenia::OreColor(t) : FLinearColor(0.5f, 0.5f, 0.55f, 0.8f), OX, H - 140 * S, Med, S);
			OX -= 16 * S;
		}
		GetTextSize(TEXT("STOCKPILE"), TW, TH, Med, S * 0.8f);
		DrawText(TEXT("STOCKPILE"), FLinearColor(0.6f, 0.6f, 0.65f, 0.9f), OX - TW, H - 138 * S, Med, S * 0.8f);
		// carried: not safe until you're back on your plot
		if (P->Carry[0] + P->Carry[1] + P->Carry[2] + P->Carry[3] > 0)
		{
			float RX = W - 40 * S;
			for (int32 t = Xenia::NumOreTiers - 1; t >= 0; --t)
			{
				if (P->Carry[t] <= 0) continue;
				const FString Tt = FString::Printf(TEXT("%s %d"), Xenia::OreShort(t), P->Carry[t]);
				GetTextSize(Tt, TW, TH, Med, S); RX -= TW;
				DrawText(Tt, Xenia::OreColor(t), RX, H - 166 * S, Med, S); RX -= 16 * S;
			}
			const AXeniaBase* CB = AXeniaBase::Get(GetWorld());
			const FString Lab = CB && CB->bClaimed ? TEXT("CARRYING (bank it at your base)") : TEXT("CARRYING (claim a plot to bank it)");
			GetTextSize(Lab, TW, TH, Med, S * 0.8f);
			DrawText(Lab, FLinearColor(1.f, 0.7f, 0.3f, 0.95f), RX - TW, H - 164 * S, Med, S * 0.8f);
		}
		const FString K = FString::Printf(TEXT("KILLS  %d"), P->Kills);
		GetTextSize(K, TW, TH, Big, S * 1.3f);
		DrawText(K, FLinearColor(0.75f, 1.f, 0.2f), W - TW - 40 * S, H - 60 * S, Big, S * 1.3f);
	}
	if (P->OrePop > 0.f)
	{
		FLinearColor OC = Xenia::OreColor(P->LastOreTier); OC.A = FMath::Min(1.f, P->OrePop);
		DrawText(FString::Printf(TEXT("+%d %s"), P->LastOreGain, Xenia::OreName(P->LastOreTier)), OC, CX + 24 * S, CY - 40 * S - (1.2f - P->OrePop) * 30 * S, Big, S * 1.2f);
	}

	// underground: where am I, how deep, and what to do here
	if (P->CaveT > 0.5f)
	{
		const int32 Ci = XeniaCaves::NearestCave(P->GetActorLocation(), 6000.f);
		const float Depth = XeniaCaves::DepthBelowSurface(GetWorld(), P->GetActorLocation() - FVector(0, 0, 90)) / 100.f;
		const int32 Tier = Xenia::OreTierForDepth(Depth * 100.f);
		FLinearColor DC = Xenia::OreColor(Tier); DC.A = FMath::Clamp((P->CaveT - 0.5f) * 3.f, 0.f, 1.f);
		const FString Where = FString::Printf(TEXT("%s   -   DEPTH %d m   -   %s"), Ci >= 0 ? *FString(XeniaCaveData::Caves[Ci].Name).ToUpper() : TEXT("UNDERGROUND"), FMath::RoundToInt(Depth), *FString(Xenia::OreName(Tier)).ToUpper());
		DrawCentered(Where, 90 * S, Med, S * 1.15f, DC);
		for (TActorIterator<AXeniaDigPlug> It(GetWorld()); It; ++It)
			if (!It->bBroken && FVector::Dist(It->GetActorLocation(), P->GetActorLocation()) < 900.f)
				DrawCentered(FString::Printf(TEXT("CRACKED FLOOR  -  mine it (mining beam, %s) to dig deeper"), *XeniaSettings::KeyLabel(XeniaSettings::Beam)), H * 0.62f, Med, S * 1.1f, Xenia::OreColor(2));
		if (Ci >= 0 && XeniaCaveData::Caves[Ci].bPlug && FVector::Dist2D(XeniaCaveData::Caves[Ci].Updraft, P->GetActorLocation()) < 600.f && P->GetActorLocation().Z < XeniaCaveData::Caves[Ci].Updraft.Z + 400.f)
			DrawCentered(TEXT("UPDRAFT  -  jump in to ride it back up"), H * 0.62f, Med, S * 1.1f, FLinearColor(0.5f, 0.9f, 1.f));
	}
	if (AXeniaVoxelField* Vox = AXeniaVoxelField::Get(GetWorld()))
		if (Vox->IsNear(P->GetActorLocation(), 1600.f))
		{
			// v0.22: the whole landing area is diggable, so this is a short hello after you land, not a sign that never goes away
			const float Since = P->GetGameTimeSinceCreation();
			if (Since < 18.f)
				DrawCentered(FString::Printf(TEXT("THE GROUND IS REAL  -  hold the mining beam (%s) to dig anywhere around the landing. Deeper ore is rarer."), *XeniaSettings::KeyLabel(XeniaSettings::Beam)), H * 0.16f, Med, S * 1.05f, FLinearColor(0.45f, 0.95f, 1.f, FMath::Clamp(18.f - Since, 0.f, 1.f)));
		}
	if (AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld()))
	{
		if (Planet->IsInShaft(P->GetActorLocation()))
			DrawCentered(TEXT("MESA SHAFT  -  this cave runs under the mesa and joins Glimmer Hollow"), H * 0.16f, Med, S * 1.05f, FLinearColor(0.7f, 0.85f, 1.f));
		if (P->bSwimming)
			DrawCentered(TEXT("SWIMMING  -  hold Space to rise, walk up the beach to get out. You stay upright."), H * 0.72f, Med, S * 1.1f, FLinearColor(0.45f, 0.85f, 1.f));
		else if (P->bWading)
			DrawCentered(TEXT("WADING  -  keep walking out and you'll be swimming"), H * 0.72f, Med, S * 1.05f, FLinearColor(0.55f, 0.9f, 1.f));
		if (FVector::Dist2D(P->GetActorLocation(), FVector(AXeniaPlanet::RuinXY(), 0.f)) < 1800.f && P->GetActorLocation().Y < AXeniaPlanet::CoastY + 600.f)
			DrawCentered(TEXT("SUNKEN RUIN  -  loot rests on the plinth offshore"), H * 0.18f, Med, S * 1.05f, FLinearColor(0.85f, 0.75f, 0.35f));
		else if (FVector::Dist2D(P->GetActorLocation(), FVector(AXeniaPlanet::PassXY(), 0.f)) < 2000.f)
			DrawCentered(TEXT("MOUNTAIN PASS  -  the path runs between the two ridges"), H * 0.18f, Med, S * 1.05f, FLinearColor(0.9f, 0.7f, 0.45f));
		else if (FVector::Dist2D(P->GetActorLocation(), AXeniaPlanet::MesaMouth()) < 1600.f)
			DrawCentered(TEXT("MESA SHAFT  -  a cave under the dig site, linked to Glimmer Hollow"), H * 0.20f, Med, S * 1.05f, FLinearColor(0.7f, 0.85f, 1.f));
		else if (FVector::Dist2D(P->GetActorLocation(), FVector::ZeroVector) < 1800.f && P->GetActorLocation().Y < 0.f)
			DrawCentered(TEXT("THE COAST  -  look south. A sunken ruin sits just offshore."), H * 0.18f, Med, S * 1.0f, FLinearColor(0.5f, 0.85f, 1.f));
	}

	// mode / player count (top-left) so it no longer sits on top of the PvP line
	if (GS)
	{
		FString Top = Xenia::ModeName(GS->Mode);
		if (GS->Mode == EXeniaMode::Coop) Top += FString::Printf(TEXT("   %d ONLINE"), GS->Humans);
		DrawText(Top, FLinearColor(0.9f, 0.97f, 1.f, 0.85f), 20 * S, 16 * S, Med, S * 0.95f);
		if (!GS->Banner.IsEmpty() && Now < GS->BannerUntil)
			DrawCentered(GS->Banner, H * 0.28f, Big, S * 2.4f, FLinearColor(1.f, 0.85f, 0.3f));
		// kill feed (top-right, under fps)
		for (int32 i = 0; i < GS->Feed.Num(); ++i)
		{
			const float Age = Now - (GS->FeedTime.IsValidIndex(i) ? GS->FeedTime[i] : 0.f);
			if (Age > 6.f) continue;
			const float A = FMath::Clamp(6.f - Age, 0.f, 1.f);
			GetTextSize(GS->Feed[i], TW, TH, Med, S * 1.15f);
			DrawText(GS->Feed[i], FLinearColor(1, 1, 1, A), W - TW - 24 * S, (60 + i * 28) * S, Med, S * 1.15f);
		}
	}

	// Alpha boss bar: the nearest living Alpha that is close
	// Alpha boss bar / objectives
	{
		AXeniaRattler* Alpha = nullptr; float BD = 3800.f;
		for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
			if (It->Kind == ERattlerKind::Alpha && It->HealthPct > 0 && !It->IsHidden())
			{ const float D = FVector::Dist(It->GetActorLocation(), P->GetActorLocation()); if (D < BD) { BD = D; Alpha = *It; } }
		if (Alpha)
		{
			const FString Camp = Alpha->CampIndex >= 0 ? FString::Printf(TEXT("RATTLER ALPHA  -  %s"), Xenia::CampName(Alpha->CampIndex)) : TEXT("RATTLER ALPHA");
			const float AW = 620 * S, AH = 16 * S, AX = W * 0.5f - AW * 0.5f, AY = 96 * S;
			DrawCentered(Camp.ToUpper(), AY - 30 * S, Med, S * 1.2f, FLinearColor(1.f, 0.45f, 0.2f));
			DrawRect(FLinearColor(0, 0, 0, 0.65f), AX - 3 * S, AY - 3 * S, AW + 6 * S, AH + 6 * S);
			DrawRect(FLinearColor(0.95f, 0.18f, 0.05f), AX, AY, AW * Alpha->HealthPct / 100.f, AH);
		}
	}
	// loot toast
	if (P->LootToastT > 0.f)
	{
		const float A = FMath::Clamp(P->LootToastT, 0.f, 1.f);
		const float Y = H * 0.68f;
		float LW, LH; GetTextSize(P->LootToast, LW, LH, Big, S * 1.25f);
		DrawRect(FLinearColor(0, 0, 0, 0.55f * A), W * 0.5f - LW * 0.5f - 18 * S, Y - 34 * S, LW + 36 * S, LH + 46 * S);
		DrawRect(FLinearColor(P->LootColor.R, P->LootColor.G, P->LootColor.B, A), W * 0.5f - LW * 0.5f - 18 * S, Y - 34 * S, LW + 36 * S, 4 * S);
		DrawCentered(TEXT("LOOT"), Y - 28 * S, Med, S * 1.0f, FLinearColor(1, 1, 1, 0.8f * A));
		DrawCentered(P->LootToast, Y, Big, S * 1.25f, FLinearColor(P->LootColor.R, P->LootColor.G, P->LootColor.B, A));
	}

	DrawBase(P, S);

	if (P->bDead && P->DeathCamT >= 0.f)
	{
		// v0.11 death screen: the "wasted" beat, then who got you, with what, and what they had left
		const float T = P->DeathCamT;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, FMath::Min(0.35f, T * 0.7f)), 0, 0, W, H);
		if (T < AXeniaCharacter::WastedTime + 0.3f)
		{
			const float Pop = FMath::Clamp(T / 0.25f, 0.f, 1.f), Fade = FMath::Clamp((AXeniaCharacter::WastedTime + 0.3f - T) / 0.3f, 0.f, 1.f);
			DrawCentered(TEXT("WASTED"), CY - 60 * S, Big, S * (4.2f - 1.2f * Pop), FLinearColor(0.85f, 0.08f, 0.06f, Pop * Fade));
		}
		else
		{
			const float A = FMath::Clamp((T - AXeniaCharacter::WastedTime - 0.3f) / 0.3f, 0.f, 1.f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f * A), 0, H - 190 * S, W, 120 * S);
			DrawCentered(FString::Printf(TEXT("KILLED BY %s%s"), *P->KillerName.ToUpper(), P->bKillerHead ? TEXT("  -  HEADSHOT") : TEXT("")), H - 180 * S, Big, S * 1.5f, FLinearColor(1.f, 0.35f, 0.3f, A));
			if (!P->KillerGun.IsEmpty() || P->KillerHP > 0.f)
				DrawCentered(FString::Printf(TEXT("%s%sHP %d   SHIELD %d"), *P->KillerGun, P->KillerGun.IsEmpty() ? TEXT("") : TEXT("   |   "), FMath::CeilToInt(P->KillerHP), FMath::CeilToInt(P->KillerShield)), H - 128 * S, Med, S * 1.3f, FLinearColor(1, 1, 1, 0.9f * A));
		}
		DrawDeathRules(P, S, FMath::Clamp((T - 0.8f) / 0.4f, 0.f, 1.f));
	}
	else if (P->bDead)
	{
		DrawCentered(TEXT("DOWNED - respawning..."), CY - 120 * S, Big, S * 2.f, FLinearColor(1, 0.4f, 0.3f));
		DrawDeathRules(P, S, 1.f);
	}
	// v0.11 rocket pads: a booting rocket is news to the whole planet
	{
		float PY = 64 * S;
		for (TActorIterator<AXeniaRocketPad> It(GetWorld()); It; ++It)
		{
			if (It->Phase != EPadPhase::Booting && It->Phase != EPadPhase::Liftoff && FVector::Dist(It->GetActorLocation(), P->GetActorLocation()) > 2500.f) continue;
			const FLinearColor PCol = It->Phase == EPadPhase::Booting ? FLinearColor(1.f, 0.55f, 0.2f) : FLinearColor(0.7f, 0.85f, 1.f);
			DrawCentered(FString::Printf(TEXT("%s: %s"), AXeniaRocketPad::PadName(It->PadIndex), *It->StatusText()), PY, Med, S * 1.1f, PCol);
			PY += 26 * S;
		}
	}
	if (!P->bDead && !P->bLampOn && (P->DarkT > 0.7f || P->CaveT > 0.6f))
		DrawCentered(FString::Printf(TEXT("Dark. %s for your lamp (others will see it)"), *XeniaSettings::KeyLabel(XeniaSettings::Lamp)), H - 160 * S, Med, S, FLinearColor(1, 1, 1, 0.55f));

	if (PC && PC->bMapOpen) DrawMapOverlay(P, S);

	// first-session objective (top-left)
	const AXeniaBase* OB = AXeniaBase::Get(GetWorld());
	float OY = 18 * S;
	if (OB && P->Tut < 5)
	{
		FString Line, Hint;
		switch (P->Tut)
		{
		case 0: Line = FString::Printf(TEXT("Mine ore  %d / %d"), FMath::Min(P->TutMined, (int32)AXeniaCharacter::TutMineGoal), (int32)AXeniaCharacter::TutMineGoal); Hint = FString::Printf(TEXT("Hold %s (mining beam) on glowing rocks"), *XeniaSettings::KeyLabel(XeniaSettings::Beam)); break;
		case 1: Line = TEXT("Clear a Rattler camp"); Hint = TEXT("Red diamonds on the map (M). Kill the pack and its Alpha"); break;
		case 2: Line = TEXT("Claim a plot"); Hint = FString::Printf(TEXT("Go to a green cross on the map (M), press %s, then click"), *XeniaSettings::KeyLabel(XeniaSettings::Build)); break;
		case 3:
		{
			int32 Walls = 0, Turrets = 0;
			for (const AXeniaPiece* X : OB->Pieces) if (X) { Walls += (X->Type == XeniaBase::P_Wall || X->Type == XeniaBase::P_Door); Turrets += X->Type == XeniaBase::P_Turret; }
			Line = FString::Printf(TEXT("Build defenses  walls %d/4  turret %d/1"), FMath::Min(Walls, 4), FMath::Min(Turrets, 1)); Hint = TEXT("B for build mode, mouse wheel picks a piece, click to place");
			break;
		}
		default:
			Line = TEXT("Survive a Rattler night");
			Hint = OB->RaidState == 0 && OB->NextRaidAt > Now ? FString::Printf(TEXT("They come in %d:%02d - stay near your base, beam walls to repair"), FMath::FloorToInt(OB->NextRaidAt - Now) / 60, FMath::FloorToInt(OB->NextRaidAt - Now) % 60) : TEXT("Defend the core. Beam damaged walls to repair them");
		}
		DrawRect(FLinearColor(0, 0, 0, 0.45f), 14 * S, OY - 6 * S, 560 * S, 92 * S);
		DrawText(FString::Printf(TEXT("OBJECTIVE %d/5"), P->Tut + 1), FLinearColor(1.f, 0.6f, 0.2f), 24 * S, OY, Med, S * 0.95f);
		DrawText(Line, FLinearColor::White, 24 * S, OY + 22 * S, Med, S * 1.35f);
		DrawText(Hint, FLinearColor(0.8f, 0.85f, 0.9f), 24 * S, OY + 56 * S, Med, S * 0.95f);
		OY += 96 * S;
	}
	DrawText(FString::Printf(TEXT("%s  controls"), *XeniaSettings::KeyLabel(XeniaSettings::Help)), FLinearColor(1, 1, 1, 0.55f), 24 * S, OY, Med, S * 0.9f);

	// controls card: H, and on its own for the first 15 s of a brand-new profile
	if (P->bHelpCard || (HelpT < 15.f && P->Tut == 0))
	{
		const TArray<TPair<FString, FString>>& C = Xenia::Controls();
		const float CW = 760 * S, RowH = 34 * S, CH = (90 + C.Num() * 34) * S;
		const float X0 = (W - CW) * 0.5f, Y0 = (H - CH) * 0.42f;
		DrawRect(FLinearColor(0.02f, 0.02f, 0.04f, 0.82f), X0, Y0, CW, CH);
		DrawRect(FLinearColor(1.f, 0.55f, 0.15f, 0.9f), X0, Y0, CW, 4 * S);
		DrawText(TEXT("CONTROLS"), FLinearColor(1.f, 0.6f, 0.2f), X0 + 28 * S, Y0 + 18 * S, Big, S * 1.1f);
		for (int32 i = 0; i < C.Num(); ++i)
		{
			DrawText(C[i].Key, FLinearColor(0.4f, 0.9f, 1.f), X0 + 28 * S, Y0 + (66 * S) + i * RowH, Med, S * 1.15f);
			DrawText(C[i].Value, FLinearColor::White, X0 + 250 * S, Y0 + (66 * S) + i * RowH, Med, S * 1.15f);
		}
		DrawText(P->bHelpCard ? TEXT("H to close") : TEXT("H any time to see this again"), FLinearColor(1, 1, 1, 0.6f), X0 + 28 * S, Y0 + CH - 26 * S, Med, S * 0.9f);
	}
}

bool AXeniaHUD::TagVisible(const UWorld* W, const FVector& CamLoc, const AXeniaCharacter* Viewer, const AXeniaCharacter* Other)
{
	if (!W || !Other || Other == Viewer || Other->bDead) return false;
	const FVector Wp = Other->GetActorLocation() + FVector(0, 0, 125);
	if (FVector::Dist(CamLoc, Wp) > 3000.f) return false;
	FHitResult LH; FCollisionQueryParams LQ(TEXT("XeniaTagLOS"), false, Viewer); LQ.AddIgnoredActor(Other);
	if (W->LineTraceSingleByChannel(LH, CamLoc, Wp - FVector(0, 0, 40), ECC_Visibility, LQ)) return false;
	return !AXeniaSmoke::BlocksSight(W, CamLoc, Wp);
}

void AXeniaHUD::DrawNameTags(AXeniaCharacter* P, float S)
{
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont());
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == P || It->bDead) continue;
		const FVector Wp = It->GetActorLocation() + FVector(0, 0, 125);
		// v0.11: no wallhacks. A tag only for someone you can actually see, within 30 m, not through smoke
		FVector CamLoc; FRotator CamRot;
		if (PlayerOwner) PlayerOwner->GetPlayerViewPoint(CamLoc, CamRot); else CamLoc = P->GetActorLocation();
		if (!TagVisible(GetWorld(), CamLoc, P, *It)) continue;
		const FVector Sp = Project(Wp);
		if (Sp.Z <= 0.f) continue;
		const FString N = It->DisplayName();
		float TW, TH; GetTextSize(N, TW, TH, Med, S * 1.1f);
		const FLinearColor C(0.35f, 1, 0.9f);
		DrawText(N, C, Sp.X - TW * 0.5f, Sp.Y - TH, Med, S * 1.1f);
		const float Bw = 60 * S, F = FMath::Clamp(It->Health / FMath::Max(It->MaxHealth, 1.f), 0.f, 1.f);
		DrawRect(FLinearColor(0, 0, 0, 0.6f), Sp.X - Bw * 0.5f, Sp.Y + 2 * S, Bw, 5 * S);
		DrawRect(C, Sp.X - Bw * 0.5f, Sp.Y + 2 * S, Bw * F, 5 * S);
	}
}

void AXeniaHUD::DrawHurtArrow(AXeniaCharacter* P, float S)
{
	if (P->HurtDirT <= 0.f || !PlayerOwner) return;
	const FVector To = (P->LastHurtFrom - P->GetActorLocation()).GetSafeNormal2D();
	if (To.IsNearlyZero()) return;
	const float Yaw = PlayerOwner->GetControlRotation().Yaw;
	const float Ang = FMath::DegreesToRadians(To.Rotation().Yaw - Yaw);   // 0 = straight ahead
	const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f, R = 130 * S;
	const FVector2D Dir(FMath::Sin(Ang), -FMath::Cos(Ang));
	const FVector2D Perp(-Dir.Y, Dir.X);
	const FVector2D Tip = FVector2D(CX, CY) + Dir * (R + 26 * S);
	const FVector2D B1 = FVector2D(CX, CY) + Dir * R + Perp * 22 * S, B2 = FVector2D(CX, CY) + Dir * R - Perp * 22 * S;
	const FLinearColor C(1, 0.2f, 0.1f, FMath::Min(1.f, P->HurtDirT));
	DrawLine(Tip.X, Tip.Y, B1.X, B1.Y, C, 4 * S); DrawLine(Tip.X, Tip.Y, B2.X, B2.Y, C, 4 * S); DrawLine(B1.X, B1.Y, B2.X, B2.Y, C, 2 * S);
}

void AXeniaHUD::DrawMapOverlay(AXeniaCharacter* P, float S)
{
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetOwningPlayerController());
	if (PC && PC->bWorldMap) { DrawWorldMap(P, S); return; }
	UTexture2D* Tex = PC ? PC->GetMapTexture() : nullptr;
	if (!Tex) return;
	const float Sz = 760 * S, X0 = Canvas->ClipX * 0.5f - Sz * 0.5f, Y0 = Canvas->ClipY * 0.5f - Sz * 0.5f;
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont());
	DrawRect(FLinearColor(0, 0, 0, 0.55f), 0, 0, Canvas->ClipX, Canvas->ClipY);
	DrawTexture(Tex, X0, Y0, Sz, Sz, 0, 0, 1, 1, FLinearColor::White);
	auto ToScreen = [&](const FVector& Wp) { const FVector2D U = Xenia::MapUV(Wp); return FVector2D(X0 + U.X * Sz, Y0 + U.Y * Sz); };
	for (TActorIterator<AXeniaOreNode> It(GetWorld()); It; ++It)
	{ const FVector2D M = ToScreen(It->GetActorLocation()); DrawRect(It->Tint, M.X - 4 * S, M.Y - 4 * S, 8 * S, 8 * S); }
	if (AXeniaVoxelField* Vox = AXeniaVoxelField::Get(GetWorld()))
	{
		const FVector2D M = ToScreen(Vox->FieldCenter());
		const FLinearColor C(0.35f, 0.95f, 1.f);
		DrawRect(C, M.X - 7 * S, M.Y - 7 * S, 14 * S, 14 * S);
		DrawText(TEXT("dig site"), C, M.X + 10 * S, M.Y - 8 * S, Med, S * 0.9f);
	}
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
	{ const FVector2D M = ToScreen(It->GetActorLocation()); DrawRect(It->bRaid ? FLinearColor(1.f, 0.2f, 0.2f) : FLinearColor(0.6f, 1, 0.15f), M.X - 3 * S, M.Y - 3 * S, 6 * S, 6 * S); }
	// dropped bags (yours is labelled)
	for (TActorIterator<AXeniaBag> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		DrawRect(FLinearColor(1.f, 0.6f, 0.15f), M.X - 6 * S, M.Y - 6 * S, 12 * S, 12 * S);
		DrawText(FString::Printf(TEXT("%s's bag"), *It->OwnerName), FLinearColor(1.f, 0.75f, 0.4f), M.X + 9 * S, M.Y - 8 * S, Med, S * 0.85f);
	}
	// v0.20: public workshops (landing and Gilder's Rest)
	for (TActorIterator<AXeniaWorkshop> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		const FLinearColor C(1.f, 0.55f, 0.15f);
		DrawRect(C, M.X - 6 * S, M.Y - 6 * S, 12 * S, 12 * S);
		DrawText(It->Kind == 1 ? TEXT("workshop") : TEXT("landing workshop"), C, M.X + 10 * S, M.Y - 8 * S, Med, S * 0.85f);
	}
	// Rattler camps: red ring while occupied (pulsing when awake), grey when cleared
	for (TActorIterator<AXeniaCamp> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		const float Pulse = It->bAlert ? 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 8.f) : 1.f;
		const FLinearColor C = It->bCleared ? FLinearColor(0.6f, 0.6f, 0.6f, 0.9f) : FLinearColor(1.f, 0.25f * Pulse, 0.1f, 1.f);
		const float R = 13 * S;
		for (int32 k = 0; k < 16; ++k)
		{
			const float A0 = k * 2 * PI / 16, A1 = (k + 1) * 2 * PI / 16;
			DrawLine(M.X + FMath::Cos(A0) * R, M.Y + FMath::Sin(A0) * R, M.X + FMath::Cos(A1) * R, M.Y + FMath::Sin(A1) * R, C, 3 * S);
		}
		DrawLine(M.X - 6 * S, M.Y - 6 * S, M.X + 6 * S, M.Y + 6 * S, C, 3 * S); DrawLine(M.X + 6 * S, M.Y - 6 * S, M.X - 6 * S, M.Y + 6 * S, C, 3 * S);
		const FString N = It->bCleared ? FString::Printf(TEXT("%s (cleared)"), Xenia::CampName(It->CampIndex)) : FString::Printf(TEXT("%s  %d"), Xenia::CampName(It->CampIndex), It->Alive);
		DrawText(N, C, M.X + 17 * S, M.Y - 9 * S, Med, S * 0.95f);
	}
	// cave entrances: a dark arch with the cave's deepest ore colour
	for (int32 c = 0; c < XeniaCaveData::NumCaves; ++c)
	{
		const XeniaCaveData::FCave& Cv = XeniaCaveData::Caves[c];
		const FVector2D M = ToScreen(Cv.Mouth);
		const FLinearColor CC = Xenia::OreColor(Xenia::OreTierForDepth(XeniaCaves::DepthBelowSurface(GetWorld(), Cv.Chamber - FVector(0, 0, 100))));
		DrawRect(FLinearColor(0.02f, 0.02f, 0.03f, 0.9f), M.X - 9 * S, M.Y - 7 * S, 18 * S, 14 * S);
		for (int32 k = 0; k < 8; ++k)
		{
			const float A0 = PI + k * PI / 8, A1 = PI + (k + 1) * PI / 8;
			DrawLine(M.X + FMath::Cos(A0) * 11 * S, M.Y + 4 * S + FMath::Sin(A0) * 11 * S, M.X + FMath::Cos(A1) * 11 * S, M.Y + 4 * S + FMath::Sin(A1) * 11 * S, CC, 3 * S);
		}
		DrawLine(M.X - 11 * S, M.Y + 4 * S, M.X - 11 * S, M.Y + 9 * S, CC, 3 * S); DrawLine(M.X + 11 * S, M.Y + 4 * S, M.X + 11 * S, M.Y + 9 * S, CC, 3 * S);
		DrawText(FString::Printf(TEXT("%s (cave)"), Cv.Name), CC, M.X + 15 * S, M.Y - 2 * S, Med, S * 0.9f);
	}
	if (AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld()))
	{
		auto Mark = [&](const FVector& Wp, const FLinearColor& C, const TCHAR* Lab)
		{
			const FVector2D M = ToScreen(Wp);
			DrawRect(C, M.X - 6 * S, M.Y - 6 * S, 12 * S, 12 * S);
			DrawText(Lab, C, M.X + 10 * S, M.Y - 8 * S, Med, S * 0.9f);
		};
		Mark(Planet->RuinLootAt(), FLinearColor(0.95f, 0.8f, 0.3f), TEXT("deep lagoon"));
		Mark(Planet->PassCenter(), FLinearColor(0.85f, 0.55f, 0.3f), TEXT("mountain pass"));
		Mark(Planet->ShaftMouth(), FLinearColor(0.55f, 0.8f, 1.f), TEXT("mesa shaft"));
	}
	if (const AXeniaBase* Bs = AXeniaBase::Get(GetWorld()))
	{
		if (Bs->bClaimed)
		{
			const float Hh = (XeniaBase::PlotHalf(Bs->CoreTier) + 0.5f) * XeniaBase::Cell;
			const FVector2D A = ToScreen(FVector(Bs->Center) + FVector(Hh, -Hh, 0)), Bq = ToScreen(FVector(Bs->Center) + FVector(-Hh, Hh, 0));
			const FLinearColor BC(0.3f, 1.f, 0.6f);
			DrawRect(FLinearColor(BC.R, BC.G, BC.B, 0.35f), A.X, A.Y, FMath::Max(6.f, Bq.X - A.X), FMath::Max(6.f, Bq.Y - A.Y));
			const FVector2D M = ToScreen(Bs->Center);
			DrawText(FString::Printf(TEXT("YOUR BASE (tier %d)"), Bs->CoreTier), BC, M.X + 12 * S, M.Y - 8 * S, Med, S);
		}
		else
			for (const FVector_NetQuantize& St : Bs->Sites)
			{
				const FVector2D M = ToScreen(St);
				const FLinearColor SC(0.3f, 1.f, 0.6f, 0.9f);
				DrawLine(M.X - 7 * S, M.Y, M.X + 7 * S, M.Y, SC, 2 * S); DrawLine(M.X, M.Y - 7 * S, M.X, M.Y + 7 * S, SC, 2 * S);
				DrawText(TEXT("claim site"), SC, M.X + 10 * S, M.Y - 8 * S, Med, S * 0.85f);
			}
	}
	for (int32 i = 0; i < Xenia::NumRegions; ++i)
	{
		const FXeniaRegion& R = Xenia::Region(i);
		const FVector2D M = ToScreen(FVector(R.Center.X, R.Center.Y, 0));
		float TW, TH; const FString N = R.bLocked ? FString::Printf(TEXT("%s (locked)"), R.Name) : FString(R.Name).ToUpper();
		GetTextSize(N, TW, TH, Med, S);
		DrawText(N, R.bLocked ? FLinearColor(0.75f, 0.75f, 0.8f, 0.85f) : FLinearColor::White, M.X - TW * 0.5f, M.Y - TH * 0.5f, Med, S);
	}
	for (TActorIterator<AXeniaRocketPad> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		const FLinearColor C = It->Phase == EPadPhase::Booting ? FLinearColor(1.f, 0.5f, 0.15f) : FLinearColor(0.75f, 0.85f, 1.f);
		DrawLine(M.X, M.Y - 12 * S, M.X - 7 * S, M.Y + 8 * S, C, 2.5f * S); DrawLine(M.X, M.Y - 12 * S, M.X + 7 * S, M.Y + 8 * S, C, 2.5f * S); DrawLine(M.X - 7 * S, M.Y + 8 * S, M.X + 7 * S, M.Y + 8 * S, C, 2.5f * S);
		DrawText(AXeniaRocketPad::PadName(It->PadIndex), C, M.X + 10 * S, M.Y - 8 * S, Med, S);
	}
	// v0.11: no other players on the map. You find people by sound, smoke and light.
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
	{
		if (!ShowOnMap(P, *It)) continue;
		const FVector2D M = ToScreen(It->GetActorLocation());
		const bool bMe = *It == P;
		const FLinearColor C = bMe ? FLinearColor(1, 0.6f, 0.1f) : FLinearColor(0.35f, 1, 0.9f);
		// facing arrow
		const float Yaw = FMath::DegreesToRadians(It->GetActorRotation().Yaw);
		const FVector2D D(FMath::Sin(Yaw), -FMath::Cos(Yaw));   // +X world is up on the map
		const FVector2D Pp(-D.Y, D.X);
		const FVector2D Tip = M + D * 12 * S, A = M - D * 7 * S + Pp * 7 * S, B = M - D * 7 * S - Pp * 7 * S;
		DrawLine(Tip.X, Tip.Y, A.X, A.Y, C, 3 * S); DrawLine(Tip.X, Tip.Y, B.X, B.Y, C, 3 * S); DrawLine(A.X, A.Y, B.X, B.Y, C, 3 * S);
		if (!bMe) DrawText(It->DisplayName(), C, M.X + 10 * S, M.Y - 8 * S, Med, S);
	}
	DrawText(TEXT("MAP  (M: world map)"), FLinearColor::White, X0, Y0 - 34 * S, Med, S * 1.3f);
	// v0.13: the map shows the landing basin; the wider world is listed by direction and distance
	{
		const FVector Me = P->GetActorLocation();
		float Yl = Y0 + Sz + 10 * S;
		DrawText(FString::Printf(TEXT("YOU ARE IN: %s   (%.1f km from the landing)"), *XeniaWorld::AreaName(Me).ToUpper(), FVector2D(Me).Size() / 100000.f), FLinearColor(1.f, 0.9f, 0.6f), X0, Yl, Med, S); Yl += 22 * S;
		FString Line;
		static const TCHAR* Dir[8] = { TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW") };
		for (int32 i = 1; i < XeniaWorld::NumSites; ++i)
		{
			const FXeniaBiomeSite& St = XeniaWorld::Site(i);
			const FVector2D D = St.Center - FVector2D(Me);
			// +X is up (north) on the map
			const float Ang = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			const int32 Oct = ((FMath::RoundToInt(Ang / 45.f) % 8) + 8) % 8;
			Line += FString::Printf(TEXT("%s %s %.1f km   "), St.Name, Dir[Oct], D.Size() / 100000.f);
			if (i % 4 == 0) { DrawText(Line, FLinearColor(0.85f, 0.85f, 0.9f), X0, Yl, Med, S * 0.85f); Yl += 20 * S; Line.Reset(); }
		}
		if (!Line.IsEmpty()) DrawText(Line, FLinearColor(0.85f, 0.85f, 0.9f), X0, Yl, Med, S * 0.85f);
	}
}

// v0.14: the whole world (10 x 10 km): regions, sea, region ruins, richer ore, your base and you
void AXeniaHUD::DrawWorldMap(AXeniaCharacter* P, float S)
{
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetOwningPlayerController());
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont());
	DrawRect(FLinearColor(0, 0, 0, 0.6f), 0, 0, Canvas->ClipX, Canvas->ClipY);
	UTexture2D* Tex = PC ? PC->GetWorldMapTexture() : nullptr;
	const float Sz = FMath::Min(800 * S, Canvas->ClipY - 150 * S), X0 = Canvas->ClipX * 0.5f - Sz * 0.5f, Y0 = Canvas->ClipY * 0.5f - Sz * 0.5f - 10 * S;
	if (!Tex) { DrawCentered(TEXT("drawing the world map..."), Canvas->ClipY * 0.5f, Med, S * 1.2f, FLinearColor::White); return; }
	DrawTexture(Tex, X0, Y0, Sz, Sz, 0, 0, 1, 1, FLinearColor::White);
	auto ToScreen = [&](const FVector& Wp) { const FVector2D U = Xenia::WorldMapUV(Wp); return FVector2D(X0 + FMath::Clamp(U.X, 0.f, 1.f) * Sz, Y0 + FMath::Clamp(U.Y, 0.f, 1.f) * Sz); };
	// region names
	for (int32 i = 1; i < XeniaWorld::NumSites; ++i)
	{
		const FXeniaBiomeSite& St = XeniaWorld::Site(i);
		const FVector2D M = ToScreen(FVector(St.Center, 0.f));
		float TW, TH; const FString N = FString(St.Name).ToUpper(); GetTextSize(N, TW, TH, Med, S * 1.05f);
		DrawText(N, FLinearColor(0, 0, 0, 0.7f), M.X - TW * 0.5f + 2 * S, M.Y - 26 * S + 2 * S, Med, S * 1.05f);
		DrawText(N, FLinearColor::White, M.X - TW * 0.5f, M.Y - 26 * S, Med, S * 1.05f);
	}
	// the region ruins and the richer ore fields
	for (TActorIterator<AXeniaRuinKit> It(GetWorld()); It; ++It)
	{
		if (!It->Tags.Contains(TEXT("XeniaRegionRuin"))) continue;
		const FVector2D M = ToScreen(It->GetActorLocation());
		const FLinearColor C(0.95f, 0.8f, 0.3f);
		DrawRect(C, M.X - 5 * S, M.Y - 5 * S, 10 * S, 10 * S);
		DrawText(TEXT("ruin"), C, M.X + 8 * S, M.Y - 7 * S, Med, S * 0.8f);
	}
	// v0.18: the hand-designed places
	for (TActorIterator<AXeniaSite> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		const FLinearColor C = It->Kind == 0 ? FLinearColor(1.f, 0.6f, 0.3f) : (It->Kind == 1 ? FLinearColor(1.f, 0.85f, 0.35f) : FLinearColor(0.3f, 0.95f, 1.f));
		DrawRect(FLinearColor(0, 0, 0, 0.8f), M.X - 7 * S, M.Y - 7 * S, 14 * S, 14 * S);
		DrawRect(C, M.X - 5 * S, M.Y - 5 * S, 10 * S, 10 * S);
		FString N = FString(AXeniaSite::KindName(It->Kind)).ToUpper();
		if (It->LiveGuards > 0) N += TEXT("  · guarded");
		DrawText(N, FLinearColor(0, 0, 0, 0.7f), M.X + 10 * S + 1 * S, M.Y - 9 * S + 1 * S, Med, S * 0.85f);
		DrawText(N, C, M.X + 10 * S, M.Y - 9 * S, Med, S * 0.85f);
	}
	// v0.20: public workshops
	for (TActorIterator<AXeniaWorkshop> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		const FLinearColor C(1.f, 0.55f, 0.15f);
		DrawRect(C, M.X - 5 * S, M.Y - 5 * S, 10 * S, 10 * S);
		DrawText(It->Kind == 1 ? TEXT("workshop") : TEXT("landing workshop"), C, M.X + 8 * S, M.Y - 7 * S, Med, S * 0.8f);
	}
	for (TActorIterator<AXeniaOreNode> It(GetWorld()); It; ++It)
		if (It->Tier > 0 && FVector2D(It->GetActorLocation()).Size() > 20000.f) { const FVector2D M = ToScreen(It->GetActorLocation()); DrawRect(It->Tint, M.X - 2.5f * S, M.Y - 2.5f * S, 5 * S, 5 * S); }
	for (TActorIterator<AXeniaBuggy> It(GetWorld()); It; ++It)
	{
		const FVector2D M = ToScreen(It->GetActorLocation());
		if (It->IsDart()) DrawRect(FLinearColor(1.f, 0.2f, 0.2f), M.X - 5 * S, M.Y - 5 * S, 10 * S, 10 * S);   // v0.17: darts are red
		else if (It->IsBoat()) DrawRect(FLinearColor(1.f, 0.75f, 0.25f), M.X - 4 * S, M.Y - 4 * S, 8 * S, 8 * S);   // v0.16: skiffs are orange
		else DrawRect(FLinearColor(0.3f, 0.85f, 1.f), M.X - 4 * S, M.Y - 3 * S, 8 * S, 6 * S);
	}
	// the landing and your base
	{
		const FVector2D M = ToScreen(FVector::ZeroVector);
		DrawText(TEXT("LANDING"), FLinearColor(1.f, 0.9f, 0.6f), M.X + 8 * S, M.Y + 4 * S, Med, S * 0.85f);
	}
	if (const AXeniaBase* Bs = AXeniaBase::Get(GetWorld())) if (Bs->bClaimed)
	{
		const FVector2D M = ToScreen(Bs->Center);
		DrawRect(FLinearColor(0.3f, 1.f, 0.6f), M.X - 4 * S, M.Y - 4 * S, 8 * S, 8 * S);
		DrawText(TEXT("YOUR BASE"), FLinearColor(0.3f, 1.f, 0.6f), M.X + 8 * S, M.Y - 20 * S, Med, S * 0.85f);
	}
	// you
	{
		const FVector2D M = ToScreen(P->GetActorLocation());
		const float Yaw = FMath::DegreesToRadians(P->GetActorRotation().Yaw);
		const FVector2D D(FMath::Sin(Yaw), -FMath::Cos(Yaw));
		const FVector2D Pp(-D.Y, D.X);
		const FVector2D Tip = M + D * 13 * S, A = M - D * 7 * S + Pp * 7 * S, B = M - D * 7 * S - Pp * 7 * S;
		const FLinearColor C(1, 0.55f, 0.1f);
		DrawLine(Tip.X, Tip.Y, A.X, A.Y, C, 3 * S); DrawLine(Tip.X, Tip.Y, B.X, B.Y, C, 3 * S); DrawLine(A.X, A.Y, B.X, B.Y, C, 3 * S);
	}
	// 1 km scale bar
	{
		const float Km = Sz * (100000.f / (2.f * Xenia::WorldMapHalf));
		DrawLine(X0 + 12 * S, Y0 + Sz - 14 * S, X0 + 12 * S + Km, Y0 + Sz - 14 * S, FLinearColor::White, 3 * S);
		DrawText(TEXT("1 km"), FLinearColor::White, X0 + 16 * S + Km, Y0 + Sz - 24 * S, Med, S * 0.8f);
	}
	DrawText(TEXT("WORLD MAP  (M: close)"), FLinearColor::White, X0, Y0 - 34 * S, Med, S * 1.3f);
	DrawText(FString::Printf(TEXT("YOU ARE IN: %s   (%.1f km from the landing)"), *XeniaWorld::AreaName(P->GetActorLocation()).ToUpper(), FVector2D(P->GetActorLocation()).Size() / 100000.f), FLinearColor(1.f, 0.9f, 0.6f), X0, Y0 + Sz + 10 * S, Med, S);
}

// claims, building and the base economy
// v0.12 death rules: what you lost, what you kept, and where you come back (1/2/3 while down)
void AXeniaHUD::DrawDeathRules(AXeniaCharacter* P, float S, float A)
{
	if (A <= 0.f) return;
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont());
	const float H = Canvas->ClipY;
	float Y = H * 0.30f;
	if (!P->DeathLost.IsEmpty()) { DrawCentered(TEXT("LOST: ") + P->DeathLost, Y, Med, S * 1.1f, FLinearColor(1.f, 0.55f, 0.4f, A)); Y += 26 * S; }
	if (!P->DeathKept.IsEmpty()) { DrawCentered(TEXT("KEPT: ") + P->DeathKept, Y, Med, S * 1.1f, FLinearColor(0.55f, 1.f, 0.65f, A)); Y += 34 * S; }
	const AXeniaBase* B = AXeniaBase::Get(GetWorld());
	const bool bBase = B && B->bClaimed;
	FString Opts = FString::Printf(TEXT("COME BACK AT:   [1] %s%s   [2] %sLANDING SITE%s"), P->SpawnPick == 0 ? TEXT("> ") : TEXT(""), bBase ? TEXT("YOUR BASE") : TEXT("LANDING SITE"), P->SpawnPick == 1 ? TEXT("> ") : TEXT(""), TEXT(""));
	if (P->bHasBedroll) Opts += FString::Printf(TEXT("   [3] %sSLEEPING BAG (%.0f m)"), P->SpawnPick == 2 ? TEXT("> ") : TEXT(""), FVector::Dist((FVector)P->BedrollAt, P->GetActorLocation()) / 100.f);
	else Opts += TEXT("   (craft a Sleeping Bag at the Workbench for a third spot)");
	DrawCentered(Opts, Y, Med, S * 1.1f, FLinearColor(1.f, 0.9f, 0.6f, A));
}

void AXeniaHUD::DrawBase(AXeniaCharacter* P, float S)
{
	const AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!B) return;
	UFont* Med = XeniaFeel::HudFont(GEngine->GetMediumFont()); UFont* Big = XeniaFeel::HudFont(GEngine->GetLargeFont());
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>();
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	// labels over producers (what they've made, how fast)
	APlayerController* PC = GetOwningPlayerController();
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		const float PDist = FVector::Dist(It->GetActorLocation(), P->GetActorLocation());
		if (!XeniaBase::IsProducer(It->Type) || PDist > 3200.f) continue;
		FVector2D Sp;
		if (!PC || !PC->ProjectWorldLocationToScreen(It->GetActorLocation() + FVector(0, 0, 300), Sp)) continue;
		float R[4]; XeniaBase::Rate(It->Type, It->Level, R);
		// v0.12 tidy: the full label only for the producer you are close to and looking at; others just say FULL when full
		bool bAnyFull = false;
		for (int32 t = 0; t < 4; ++t) if (R[t] > 0.f && It->Stored.IsValidIndex(t) && It->Stored[t] >= XeniaBase::Cap(It->Type, It->Level, t) - 0.5f) bAnyFull = true;
		const bool bLooked = PDist < 1500.f && FMath::Abs(Sp.X - W * 0.5f) < W * 0.16f && FMath::Abs(Sp.Y - H * 0.5f) < H * 0.22f;
		if (!bLooked)
		{
			if (bAnyFull) { float TW, TH; GetTextSize(TEXT("FULL"), TW, TH, Med, S * 0.85f); DrawText(TEXT("FULL"), FLinearColor(1.f, 0.75f, 0.2f, 0.85f), Sp.X - TW * 0.5f, Sp.Y, Med, S * 0.85f); }
			continue;
		}
		FString L = FString::Printf(TEXT("%s  Lv%d"), XeniaBase::Def(It->Type).Name, It->Level);
		FString L2; bool bFull = false;
		for (int32 t = 0; t < 4; ++t)
			if (R[t] > 0.f)
			{
				const float Cp = XeniaBase::Cap(It->Type, It->Level, t);
				const float St = It->Stored.IsValidIndex(t) ? It->Stored[t] : 0.f;
				bFull |= St >= Cp - 0.5f;
				L2 += FString::Printf(TEXT("%s%d/%d %s"), L2.IsEmpty() ? TEXT("") : TEXT("   "), FMath::FloorToInt(St), FMath::RoundToInt(Cp), Xenia::OreShort(t));
			}
		float TW, TH; GetTextSize(L, TW, TH, Med, S * 1.05f);
		DrawText(L, FLinearColor(1, 1, 1, 0.8f), Sp.X - TW * 0.5f, Sp.Y, Med, S * 0.95f);
		GetTextSize(L2, TW, TH, Med, S);
		DrawText(L2, bFull ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.4f, 1.f, 0.9f), Sp.X - TW * 0.5f, Sp.Y + 22 * S, Med, S);
		if (bFull) { GetTextSize(TEXT("FULL - walk up to collect"), TW, TH, Med, S * 0.9f); DrawText(TEXT("FULL - walk up to collect"), FLinearColor(1.f, 0.75f, 0.2f), Sp.X - TW * 0.5f, Sp.Y + 42 * S, Med, S * 0.9f); }
	}
	// your dropped bag: marker + countdown, clamped to the screen edge when it's behind you
	if (P->BagUntil > Now)
	{
		const int32 Sec = FMath::Max(0, FMath::CeilToInt(P->BagUntil - Now));
		const float D = FVector::Dist(P->BagAt, P->GetActorLocation()) / 100.f;
		FVector2D Sp; bool bOn = PC && PC->ProjectWorldLocationToScreen((FVector)P->BagAt + FVector(0, 0, 160), Sp) && Sp.X > 0 && Sp.X < W && Sp.Y > 0 && Sp.Y < H;
		if (!bOn && PC)
		{
			const FRotator CR = PC->GetControlRotation();
			const float Rel = FMath::FindDeltaAngleDegrees(CR.Yaw, ((FVector)P->BagAt - P->GetActorLocation()).Rotation().Yaw);
			Sp = FVector2D(W * 0.5f + FMath::Clamp(Rel / 90.f, -1.f, 1.f) * (W * 0.5f - 60 * S), H * 0.42f);
		}
		const FLinearColor BC(1.f, 0.6f, 0.15f, Sec < 30 && FMath::Frac(Now * 2.f) > 0.5f ? 0.35f : 1.f);
		DrawRect(BC, Sp.X - 7 * S, Sp.Y - 7 * S, 14 * S, 14 * S);
		const FString L = FString::Printf(TEXT("YOUR BAG  %.0f m  %d:%02d"), D, Sec / 60, Sec % 60);
		float TW0, TH0; GetTextSize(L, TW0, TH0, Med, S);
		DrawText(L, BC, Sp.X - TW0 * 0.5f, Sp.Y + 12 * S, Med, S);
		GetTextSize(P->BagWhat, TW0, TH0, Med, S * 0.85f);
		DrawText(P->BagWhat, FLinearColor(1.f, 0.85f, 0.6f, BC.A), Sp.X - TW0 * 0.5f, Sp.Y + 32 * S, Med, S * 0.85f);
	}
	// damaged pieces: a health bar (raids), green while the beam repairs
	for (TActorIterator<AXeniaPiece> It(GetWorld()); It; ++It)
	{
		const float F = It->HPFrac();
		if (F >= 0.999f || FVector::Dist(It->GetActorLocation(), P->GetActorLocation()) > 4500.f) continue;
		FVector2D Sp;
		if (!PC || !PC->ProjectWorldLocationToScreen(It->GetActorLocation() + FVector(0, 0, It->Type == XeniaBase::P_Floor ? 60 : 380), Sp)) continue;
		const float BW = (It->Type == XeniaBase::P_Core ? 120.f : 70.f) * S, BH = 7 * S;
		DrawRect(FLinearColor(0, 0, 0, 0.6f), Sp.X - BW * 0.5f - 2 * S, Sp.Y - 2 * S, BW + 4 * S, BH + 4 * S);
		DrawRect(FLinearColor::LerpUsingHSV(FLinearColor(1, 0.15f, 0.05f), FLinearColor(1.f, 0.8f, 0.2f), F), Sp.X - BW * 0.5f, Sp.Y, BW * F, BH);
	}
	// the tycoon line: income and the next goal, always a few minutes away
	if (B->bClaimed)
	{
		float Inc[4]; const float V = B->Income(Inc);
		const FString L1 = FString::Printf(TEXT("BASE  T%d   +%.0f ore value / min"), B->CoreTier, V);
		DrawText(L1, FLinearColor(0.4f, 1.f, 0.7f), 24 * S, H * 0.36f, Med, S * 1.1f);
		int32 Fu[4]; P->Funds(Fu);
		DrawText(B->NextGoal(Fu), FLinearColor(1.f, 0.75f, 0.3f), 24 * S, H * 0.36f + 26 * S, Med, S * 1.05f);
	}
	// raids
	if (B->bClaimed)
	{
		const float Dist = FVector::Dist2D(P->GetActorLocation(), B->Center);
		FString Dir;
		if (PC && Dist > 3000.f)
		{
			const float Rel = FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw, ((FVector)B->Center - P->GetActorLocation()).Rotation().Yaw);
			Dir = FMath::Abs(Rel) < 35.f ? TEXT("ahead") : (FMath::Abs(Rel) > 145.f ? TEXT("behind you") : (Rel > 0.f ? TEXT("to your right") : TEXT("to your left")));
		}
		if (B->RaidState == 1)
		{
			const int32 Sec = FMath::Max(0, FMath::CeilToInt(B->RaidAt - Now));
			DrawCentered(FString::Printf(TEXT("RATTLER NIGHT   %d:%02d"), Sec / 60, Sec % 60), H * 0.13f, Big, S * 2.2f, FLinearColor(1.f, 0.3f, 0.35f));
			DrawCentered(Dist > 3000.f ? FString::Printf(TEXT("A horde is coming for your base - get back (%.0f m, %s)"), Dist / 100.f, *Dir) : FString(TEXT("A horde is coming - walls soak them up, turrets thin them out")), H * 0.13f + 52 * S, Med, S * 1.2f, FLinearColor(1.f, 0.8f, 0.8f));
		}
		else if (B->RaidState == 2)
		{
			const int32 Sec = FMath::Max(0, FMath::CeilToInt(B->RaidAt - Now));
			DrawCentered(FString::Printf(TEXT("RAID   wave %d/%d   %d Rattlers left   %d:%02d"), B->RaidWave, B->RaidWaves, B->RaidLeft, Sec / 60, Sec % 60), H * 0.11f, Big, S * 1.5f, FLinearColor(1.f, 0.35f, 0.3f));
			if (Dist > 3000.f) DrawCentered(FString::Printf(TEXT("RAID ALERT: your base is under attack! (%.0f m, %s)"), Dist / 100.f, *Dir), H * 0.11f + 36 * S, Med, S * 1.15f, FLinearColor(1.f, 0.8f, 0.8f));
		}
		else if (B->NextRaidAt > 0.f && B->NextRaidAt - Now < 120.f)
		{
			const int32 Sec = FMath::Max(0, FMath::CeilToInt(B->NextRaidAt - Now));
			DrawText(FString::Printf(TEXT("Rattler night in %d:%02d"), Sec / 60, Sec % 60), FLinearColor(1.f, 0.5f, 0.5f), 24 * S, H * 0.36f + 52 * S, Med, S * 1.05f);
		}
		if (!B->RaidResult.IsEmpty() && Now < B->RaidResultUntil)
			DrawCentered(B->RaidResult, H * 0.2f, Big, S * 1.6f, B->RaidResult.StartsWith(TEXT("RAID HELD")) ? FLinearColor(0.4f, 1.f, 0.6f) : FLinearColor(1.f, 0.4f, 0.3f));
	}
	if (P->RaidAlertT > 0.f && !P->RaidAlertText.IsEmpty())
	{
		FString L1, L2; if (!P->RaidAlertText.Split(TEXT("\n"), &L1, &L2)) L1 = P->RaidAlertText;
		const float A = FMath::Clamp(P->RaidAlertT, 0.f, 1.f);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f * A), 0, H * 0.25f - 8 * S, W, 66 * S);
		DrawCentered(L1, H * 0.25f, Med, S * 1.3f, FLinearColor(1.f, 0.35f, 0.3f, A));
		if (!L2.IsEmpty()) DrawCentered(L2, H * 0.25f + 30 * S, Med, S * 1.05f, FLinearColor(1.f, 0.85f, 0.8f, A));
	}
	if (!B->OfflineReport.IsEmpty() && Now < B->OfflineReportUntil)
		DrawCentered(B->OfflineReport, H * 0.2f, Med, S * 1.35f, FLinearColor(0.4f, 1.f, 0.7f, FMath::Clamp(B->OfflineReportUntil - Now, 0.f, 1.f)));
	// build mode
	if (P->bBuild)
	{
		const float Y0 = H - 210 * S;
		DrawRect(FLinearColor(0, 0, 0, 0.55f), W * 0.5f - 560 * S, Y0 - 12 * S, 1120 * S, 150 * S);
		if (!B->bClaimed) DrawCentered(TEXT("CLAIM A PLOT  -  aim at open, flat ground away from camps and caves (M shows good sites)"), Y0, Med, S * 1.15f, FLinearColor(0.4f, 1.f, 0.7f));
		else
		{
			int32 N; const uint8* Pal = AXeniaCharacter::Palette(N);
			const float CW = 1080 * S / N;
			for (int32 i = 0; i < N; ++i)
			{
				const XeniaBase::FDef& D = XeniaBase::Def(Pal[i]);
				const bool bSel = i == P->BuildSel;
				const bool bLocked = B->CoreTier < D.Tier;
				const float X = W * 0.5f - 540 * S + i * CW;
				if (bSel) DrawRect(FLinearColor(0.25f, 0.95f, 1.f, 0.25f), X + 2 * S, Y0 - 6 * S, CW - 4 * S, 62 * S);
				FLinearColor C = bLocked ? FLinearColor(0.5f, 0.5f, 0.55f) : (bSel ? FLinearColor(0.3f, 1.f, 1.f) : FLinearColor::White);
				DrawText(FString(D.Name).ToUpper(), C, X + 8 * S, Y0, Med, S * 0.95f);
				DrawText(bLocked ? FString::Printf(TEXT("core T%d"), D.Tier) : XeniaBase::CostText(D.Cost), FLinearColor(0.7f, 0.75f, 0.8f), X + 8 * S, Y0 + 24 * S, Med, S * 0.8f);
				if (D.bPair) DrawText(TEXT("PAIR"), FLinearColor(1.f, 0.5f, 1.f), X + 8 * S, Y0 + 42 * S, Med, S * 0.75f);
			}
			DrawCentered(XeniaBase::Def(P->BuildType).Blurb, Y0 + 66 * S, Med, S * 0.95f, FLinearColor(0.75f, 0.8f, 0.85f));
		}
		DrawCentered(P->BuildWhy, Y0 + 92 * S, Med, S * 1.1f, P->bBuildOk ? FLinearColor(0.4f, 1.f, 0.6f) : FLinearColor(1.f, 0.4f, 0.3f));
		DrawCentered((P->bBuildSnap ? TEXT("SNAP ON (lined up with the nearest piece)   B exit   Q / wheel  piece   R turn   X remove   F base menu") : TEXT("B exit build   Q / wheel  piece   R turn   hold Sprint  snap to pieces   X remove   F base menu")), Y0 + 118 * S, Med, S * 0.9f, FLinearColor(1, 1, 1, 0.7f));
	}
	if (P->BaseMsgT > 0.f && !P->BaseMsg.IsEmpty())
		DrawCentered(P->BaseMsg, H * 0.58f, Big, S * 1.0f, (P->bBaseMsgOk ? FLinearColor(0.4f, 1.f, 0.6f) : FLinearColor(1.f, 0.4f, 0.3f)) * FLinearColor(1, 1, 1, FMath::Clamp(P->BaseMsgT, 0.f, 1.f)));
}
