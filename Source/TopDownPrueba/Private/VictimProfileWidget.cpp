#include "VictimProfileWidget.h"
#include "VictimFileSubsystem.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void UVictimProfileWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bPhotoInitialized = false;
	LastShownName = FText::GetEmpty();
	LastShownAge = -2;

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

// ------------------------------------------------------------------
// Refresco
// ------------------------------------------------------------------

void UVictimProfileWidget::RefreshFromData()
{
	const UGameInstance* GI = GetGameInstance();
	const UVictimFileSubsystem* Data = GI ? GI->GetSubsystem<UVictimFileSubsystem>() : nullptr;

	const bool bHasName = Data && Data->HasName();
	const bool bHasAge = Data && Data->HasAge();
	const bool bHasPhoto = Data && Data->HasPhoto();

	// ---- Nombre ----
	if (TextBlock_Name)
	{
		if (bHasName)
		{
			const FText Name = Data->GetVictimName();
			if (!Name.EqualTo(LastShownName))
			{
				LastShownName = Name;
				StartTyping(NameTyper, TextBlock_Name, Name);
			}
		}
		else
		{
			LastShownName = FText::GetEmpty();
			NameTyper.bActive = false;
			TextBlock_Name->SetText(UnknownName);
		}
	}

	// ---- Edad ----
	if (TextBlock_Age)
	{
		if (bHasAge)
		{
			const int32 Age = Data->GetVictimAge();
			if (Age != LastShownAge)
			{
				LastShownAge = Age;
				StartTyping(AgeTyper, TextBlock_Age, FText::AsNumber(Age, &FNumberFormattingOptions::DefaultNoGrouping()));
			}
		}
		else
		{
			LastShownAge = -2;
			AgeTyper.bActive = false;
			TextBlock_Age->SetText(UnknownAge);
		}
	}

	// ---- Foto ----
	if (Image_Photo)
	{
		// Primera vez: arranca mostrando el placeholder, sin animar.
		if (!bPhotoInitialized)
		{
			bPhotoInitialized = true;
			CurrentPhoto = PlaceholderPhoto;
			SetPhotoBrush(CurrentPhoto);
		}

		UTexture2D* Desired = bHasPhoto ? Data->GetVictimPhoto() : PlaceholderPhoto.Get();
		const UTexture2D* Target = (PhotoPhase != EPhotoPhase::None) ? PendingPhoto.Get() : CurrentPhoto.Get();

		if (Desired != Target)
		{
			if (bHasPhoto)
			{
				StartPhotoTransition(Desired);
			}
			else
			{
				// Volver al placeholder: sin efecto.
				PhotoPhase = EPhotoPhase::None;
				CurrentPhoto = Desired;
				SetPhotoBrush(Desired);
			}
		}
	}
}

// ------------------------------------------------------------------
// Máquina de escribir
// ------------------------------------------------------------------

void UVictimProfileWidget::StartTyping(FTypewriter& T, UTextBlock* Block, const FText& NewText)
{
	T.Full = NewText.ToString();
	T.Progress = 0.f;
	T.Shown = 0;
	T.bActive = true;
	Block->SetText(FText::GetEmpty());
}

void UVictimProfileWidget::TickTyping(FTypewriter& T, UTextBlock* Block, float DeltaTime)
{
	if (!T.bActive || !Block)
	{
		return;
	}

	T.Progress += DeltaTime * TypeSpeed;
	const int32 Target = FMath::Min(FMath::FloorToInt(T.Progress), T.Full.Len());

	if (Target != T.Shown)
	{
		if (TypeSound && Target > T.Shown && !FChar::IsWhitespace(T.Full[Target - 1]))
		{
			UGameplayStatics::PlaySound2D(this, TypeSound);
		}

		T.Shown = Target;
		Block->SetText(FText::FromString(T.Full.Left(T.Shown)));
	}

	if (T.Shown >= T.Full.Len())
	{
		T.bActive = false;
	}
}

// ------------------------------------------------------------------
// Foto
// ------------------------------------------------------------------

void UVictimProfileWidget::SetPhotoBrush(UTexture2D* Tex)
{
	if (!Image_Photo)
	{
		return;
	}

	if (Tex)
	{
		Image_Photo->SetBrushFromTexture(Tex);
		Image_Photo->SetColorAndOpacity(FLinearColor::White);
		Image_Photo->SetRenderOpacity(1.f);
		Image_Photo->SetRenderScale(FVector2D(1.f, 1.f));
		Image_Photo->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Image_Photo->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UVictimProfileWidget::StartPhotoTransition(UTexture2D* NewPhoto)
{
	PendingPhoto = NewPhoto;
	PhotoElapsed = 0.f;

	// Si no hay imagen previa, saltamos directo al revelado.
	if (CurrentPhoto)
	{
		PhotoPhase = EPhotoPhase::FadeOut;
	}
	else
	{
		CurrentPhoto = PendingPhoto;
		Image_Photo->SetBrushFromTexture(CurrentPhoto);
		Image_Photo->SetVisibility(ESlateVisibility::HitTestInvisible);
		PhotoPhase = EPhotoPhase::Develop;

		if (PhotoRevealSound)
		{
			UGameplayStatics::PlaySound2D(this, PhotoRevealSound);
		}
	}
}

void UVictimProfileWidget::TickPhoto(float DeltaTime)
{
	if (PhotoPhase == EPhotoPhase::None || !Image_Photo)
	{
		return;
	}

	PhotoElapsed += DeltaTime;

	if (PhotoPhase == EPhotoPhase::FadeOut)
	{
		const float Alpha = FMath::Clamp(PhotoElapsed / PhotoFadeOutTime, 0.f, 1.f);
		Image_Photo->SetRenderOpacity(1.f - Alpha);

		if (Alpha >= 1.f)
		{
			// Cambio de textura en el punto invisible.
			CurrentPhoto = PendingPhoto;
			Image_Photo->SetBrushFromTexture(CurrentPhoto);
			Image_Photo->SetColorAndOpacity(PhotoDevelopStartColor);
			Image_Photo->SetRenderScale(FVector2D(PhotoStartScale, PhotoStartScale));
			Image_Photo->SetVisibility(ESlateVisibility::HitTestInvisible);

			PhotoPhase = EPhotoPhase::Develop;
			PhotoElapsed = 0.f;

			if (PhotoRevealSound)
			{
				UGameplayStatics::PlaySound2D(this, PhotoRevealSound);
			}
		}
	}
	else // Develop
	{
		const float Alpha = FMath::Clamp(PhotoElapsed / PhotoDevelopTime, 0.f, 1.f);
		const float Smooth = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f);

		Image_Photo->SetRenderOpacity(Smooth);
		Image_Photo->SetColorAndOpacity(FMath::Lerp(PhotoDevelopStartColor, FLinearColor::White, Smooth));

		const float Scale = FMath::Lerp(PhotoStartScale, 1.f, Smooth);
		Image_Photo->SetRenderScale(FVector2D(Scale, Scale));

		if (Alpha >= 1.f)
		{
			PhotoPhase = EPhotoPhase::None;
			Image_Photo->SetColorAndOpacity(FLinearColor::White);
			Image_Photo->SetRenderOpacity(1.f);
			Image_Photo->SetRenderScale(FVector2D(1.f, 1.f));
		}
	}
}

// ------------------------------------------------------------------
// Tick
// ------------------------------------------------------------------

void UVictimProfileWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	TickTyping(NameTyper, TextBlock_Name, InDeltaTime);
	TickTyping(AgeTyper, TextBlock_Age, InDeltaTime);
	TickPhoto(InDeltaTime);
}