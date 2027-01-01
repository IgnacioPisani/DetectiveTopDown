#include "FlashlightWidget.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

void UFlashlightWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Image_Arm && Cast<UTexture>(Image_Arm->GetBrush().GetResourceObject()))
	{
		OriginalBrush = Image_Arm->GetBrush();
	}
	SetIdleBrush();

	State = EState::Hidden;
	Progress = 0.f;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Apply();
}

void UFlashlightWidget::SetIdleBrush()
{
	if (!Image_Arm) return;
	FSlateBrush B = OriginalBrush;
	if (IdleTexture) B.SetResourceObject(IdleTexture);
	ShowBrush(B);
}

void UFlashlightWidget::ShowBrush(FSlateBrush Brush)
{
	Lighting.ApplyToBrush(Brush, this);
	Image_Arm->SetBrush(Brush);
}

void UFlashlightWidget::SetPressedBrush()
{
	if (!Image_Arm || !PressedTexture) return;
	FSlateBrush B = OriginalBrush;
	B.SetResourceObject(PressedTexture);
	ShowBrush(B);
}

void UFlashlightWidget::Show()
{
	SetIdleBrush();
	if (State == EState::Hidden) Lighting.Reset(); // entra ya adaptada a la luz del lugar
	State = EState::In; // continúa desde el Progress actual, sin saltos
}

void UFlashlightWidget::Hide()
{
	if (State == EState::Hidden || State == EState::Out || State == EState::Pressing)
	{
		return;
	}
	SetPressedBrush();
	PressElapsed = 0.f;
	State = EState::Pressing;
}

void UFlashlightWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	switch (State)
	{
	case EState::In:
		Progress = FMath::Min(1.f, Progress + InDeltaTime / SlideInTime);
		if (Progress >= 1.f) State = EState::Visible;
		break;

	case EState::Pressing:
		PressElapsed += InDeltaTime;
		if (PressElapsed >= PressTime) State = EState::Out;
		break;

	case EState::Out:
		Progress = FMath::Max(0.f, Progress - InDeltaTime / SlideOutTime);
		if (Progress <= 0.f)
		{
			State = EState::Hidden;
			SetIdleBrush(); // listo para la próxima vez
		}
		break;

	default:
		break;
	}

	if (State != EState::Hidden)
	{
		Lighting.Update(GetOwningPlayer(), InDeltaTime, FlashColor, FlashAmount, FlashActor.Get());
	}

	Apply();
}

void UFlashlightWidget::Apply()
{
	if (!Image_Arm) return;

	if (Progress <= KINDA_SMALL_NUMBER && State == EState::Hidden)
	{
		Image_Arm->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	const float E = FMath::InterpEaseOut(0.f, 1.f, Progress, 2.f);
	const float Dir = bFromRight ? 1.f : -1.f;

	Image_Arm->SetVisibility(ESlateVisibility::HitTestInvisible);
	Image_Arm->SetRenderTranslation(FVector2D(Dir * SlideDistance * (1.f - E), 0.f));
	Image_Arm->SetRenderOpacity(FMath::Clamp(Progress * 1.5f, 0.f, 1.f));
}