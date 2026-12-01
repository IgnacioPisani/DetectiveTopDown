#include "VictimProfileWidget.h"
#include "VictimFileSubsystem.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"

void UVictimProfileWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVictimFileSubsystem* Data = GI->GetSubsystem<UVictimFileSubsystem>())
		{
			Data->OnVictimDataChanged.AddUniqueDynamic(this, &UVictimProfileWidget::RefreshFromData);
		}
	}

	RefreshFromData();
}

void UVictimProfileWidget::NativeDestruct()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVictimFileSubsystem* Data = GI->GetSubsystem<UVictimFileSubsystem>())
		{
			Data->OnVictimDataChanged.RemoveDynamic(this, &UVictimProfileWidget::RefreshFromData);
		}
	}

	Super::NativeDestruct();
}

void UVictimProfileWidget::RefreshFromData()
{
	const UGameInstance* GI = GetGameInstance();
	const UVictimFileSubsystem* Data = GI ? GI->GetSubsystem<UVictimFileSubsystem>() : nullptr;

	const bool bHasName = Data && Data->HasName();
	const bool bHasAge = Data && Data->HasAge();
	const bool bHasPhoto = Data && Data->HasPhoto();

	if (TextBlock_Name)
	{
		TextBlock_Name->SetText(bHasName ? Data->GetVictimName() : UnknownName);
	}

	if (TextBlock_Age)
	{
		TextBlock_Age->SetText(bHasAge
			? FText::FromString(FString::FromInt(Data->GetVictimAge()))
			: UnknownAge);
	}

	if (Image_Photo)
	{
		UTexture2D* Tex = bHasPhoto ? Data->GetVictimPhoto() : PlaceholderPhoto.Get();
		if (Tex)
		{
			Image_Photo->SetBrushFromTexture(Tex);
			Image_Photo->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Image_Photo->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}