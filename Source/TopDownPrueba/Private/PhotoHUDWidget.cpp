#include "PhotoHUDWidget.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"

void UPhotoHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (Image_Frame)
	{
		if (Cast<UTexture>(Image_Frame->GetBrush().GetResourceObject()))
		{
			OriginalBrush = Image_Frame->GetBrush();
		}
		ShowBrush(OriginalBrush);
	}
	Lighting.Reset();
}

void UPhotoHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Lighting.Update(GetOwningPlayer(), InDeltaTime);
}

void UPhotoHUDWidget::ShowBrush(FSlateBrush Brush)
{
	Lighting.ApplyToBrush(Brush, this);
	Image_Frame->SetBrush(Brush);
}

void UPhotoHUDWidget::PlayShotImage()
{
	if (!Image_Frame || !ShotTexture || !GetWorld())
	{
		return;
	}

	FSlateBrush Brush = OriginalBrush;
	Brush.SetResourceObject(ShotTexture);
	ShowBrush(Brush);

	GetWorld()->GetTimerManager().SetTimer(RestoreTimer, this,
		&UPhotoHUDWidget::RestoreImage, ShotImageTime, false);
}

void UPhotoHUDWidget::RestoreImage()
{
	if (Image_Frame)
	{
		ShowBrush(OriginalBrush);
	}
}