#include "PhotoHUDWidget.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"

void UPhotoHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (Image_Frame)
	{
		OriginalBrush = Image_Frame->GetBrush();
	}
}

void UPhotoHUDWidget::PlayShotImage()
{
	if (!Image_Frame || !ShotTexture || !GetWorld())
	{
		return;
	}

	FSlateBrush Brush = OriginalBrush;
	Brush.SetResourceObject(ShotTexture);
	Image_Frame->SetBrush(Brush);

	GetWorld()->GetTimerManager().SetTimer(RestoreTimer, this,
		&UPhotoHUDWidget::RestoreImage, ShotImageTime, false);
}

void UPhotoHUDWidget::RestoreImage()
{
	if (Image_Frame)
	{
		Image_Frame->SetBrush(OriginalBrush);
	}
}