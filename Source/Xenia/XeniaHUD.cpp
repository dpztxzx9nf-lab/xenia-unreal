#include "XeniaHUD.h"
#include "XeniaCharacter.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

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
	UFont* Big = GEngine->GetLargeFont();
	UFont* Med = GEngine->GetMediumFont();
	AXeniaCharacter* P = Cast<AXeniaCharacter>(GetOwningPawn());

	// perf readout (top-right)
	const FString Perf = FString::Printf(TEXT("%.0f fps  %.2f ms"), 1000.0 / FMath::Max(SmoothMs, 0.01), SmoothMs);
	float TW, TH; GetTextSize(Perf, TW, TH, Med, S * 1.2f);
	DrawText(Perf, FLinearColor(0.7f, 1, 0.8f), W - TW - 20 * S, 16 * S, Med, S * 1.2f);

	if (!P) return;
	// damage vignette
	if (P->HurtFlash > 0.f) DrawRect(FLinearColor(0.8f, 0.05f, 0.02f, P->HurtFlash * 0.9f), 0, 0, W, H);

	// crosshair
	const float CX = W * 0.5f, CY = H * 0.5f, G = (7 + P->SpreadDeg() * 9.f) * S, L = 9 * S;
	const FLinearColor CC(1, 1, 1, 0.9f);
	if (P->HitMarker > 0.f || P->KillMarker > 0.f)
	{
		const FLinearColor HC = P->KillMarker > 0.f ? FLinearColor(1, 0.15f, 0.1f) : (P->CritMarker > 0.f ? FLinearColor(1, 0.85f, 0.1f) : FLinearColor(1, 1, 1));
		const float A = (P->KillMarker > 0.f ? 16.f : 11.f) * S, B = 5.f * S, T = (P->KillMarker > 0.f ? 3.f : 2.f) * S;
		DrawLine(CX - A, CY - A, CX - B, CY - B, HC, T); DrawLine(CX + A, CY - A, CX + B, CY - B, HC, T);
		DrawLine(CX - A, CY + A, CX - B, CY + B, HC, T); DrawLine(CX + A, CY + A, CX + B, CY + B, HC, T);
	}
	DrawLine(CX - G - L, CY, CX - G, CY, CC, 2 * S); DrawLine(CX + G, CY, CX + G + L, CY, CC, 2 * S);
	DrawLine(CX, CY - G - L, CX, CY - G, CC, 2 * S); DrawLine(CX, CY + G, CX, CY + G + L, CC, 2 * S);
	DrawRect(CC, CX - 1.5f * S, CY - 1.5f * S, 3 * S, 3 * S);

	// health bar (bottom-left)
	const float BX = 40 * S, BY = H - 70 * S, BW = 360 * S, BH = 22 * S;
	DrawRect(FLinearColor(0, 0, 0, 0.6f), BX - 3 * S, BY - 3 * S, BW + 6 * S, BH + 6 * S);
	const float F = P->Health / P->MaxHealth;
	DrawRect(FLinearColor::LerpUsingHSV(FLinearColor(1, 0.1f, 0.05f), FLinearColor(0.2f, 1, 0.6f), F), BX, BY, BW * F, BH);
	DrawText(FString::Printf(TEXT("HP %d"), FMath::CeilToInt(P->Health)), FLinearColor::White, BX + 8 * S, BY - 30 * S, Med, S * 1.3f);

	// ore + kills (bottom-right)
	const FString Ore = FString::Printf(TEXT("ORE  %d"), P->Ore);
	GetTextSize(Ore, TW, TH, Big, S * 1.6f);
	DrawText(Ore, FLinearColor(0.3f, 0.95f, 1.f), W - TW - 40 * S, H - 110 * S, Big, S * 1.6f);
	const FString K = FString::Printf(TEXT("RATTLERS  %d"), P->Kills);
	GetTextSize(K, TW, TH, Big, S * 1.3f);
	DrawText(K, FLinearColor(0.75f, 1.f, 0.2f), W - TW - 40 * S, H - 60 * S, Big, S * 1.3f);
	if (P->OrePop > 0.f)
		DrawText(FString::Printf(TEXT("+%d ore"), P->LastOreGain), FLinearColor(0.3f, 0.95f, 1.f, FMath::Min(1.f, P->OrePop)), CX + 24 * S, CY - 40 * S - (1.2f - P->OrePop) * 30 * S, Big, S * 1.2f);

	if (P->bDead)
	{
		const FString D = TEXT("DOWNED - respawning...");
		GetTextSize(D, TW, TH, Big, S * 2.f);
		DrawText(D, FLinearColor(1, 0.4f, 0.3f), CX - TW * 0.5f, CY - 120 * S, Big, S * 2.f);
	}

	// controls (top-left), fades after 20 s
	if (HelpT < 22.f)
	{
		const float A = FMath::Clamp(22.f - HelpT, 0.f, 1.f);
		const TCHAR* Lines[] = {
			TEXT("XENIA - Unreal slice"),
			TEXT("WASD move   Mouse aim   Space jump   Shift sprint"),
			TEXT("Left click  shoot (also mines ore)"),
			TEXT("Right click / E  mining beam"),
			TEXT("Esc  quit"),
		};
		for (int32 i = 0; i < 5; ++i)
			DrawText(Lines[i], FLinearColor(1, 1, 1, A), 24 * S, (18 + i * 30) * S, Med, S * (i == 0 ? 1.5f : 1.2f));
	}
}
