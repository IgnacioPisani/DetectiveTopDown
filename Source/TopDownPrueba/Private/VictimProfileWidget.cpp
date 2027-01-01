#include "VictimProfileWidget.h"

#include "EvidenceSubsystem.h"
#include "VictimFileSubsystem.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

class UEvidenceSubsystem;
void UVictimProfileWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bPhotoInitialized = false;
	LastShownName = FText::GetEmpty();
	LastShownAge = -2;
	EvidenceTapes.Reset();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UVictimFileSubsystem* Data = GI->GetSubsystem<UVictimFileSubsystem>())
		{
			Data->OnVictimDataChanged.AddUniqueDynamic(this, &UVictimProfileWidget::RefreshFromData);
		}

		if (UEvidenceSubsystem* Ev = GI->GetSubsystem<UEvidenceSubsystem>())
		{
			Ev->OnEvidenceChanged.AddUniqueDynamic(this, &UVictimProfileWidget::RefreshEvidence);
		}
	}

	EvidenceImages.Reset();
	EvidenceLabels.Reset();
	for (int32 i = 0; i < EvidenceSlotCount; ++i)
	{
		EvidenceTapes.Add(Cast<UImage>(GetWidgetFromName(FName(*FString::Printf(TEXT("Tape_Evidence_%d"), i)))));
		EvidenceImages.Add(Cast<UImage>(GetWidgetFromName(FName(*FString::Printf(TEXT("Image_Evidence_%d"), i)))));
		EvidenceLabels.Add(Cast<UTextBlock>(GetWidgetFromName(FName(*FString::Printf(TEXT("Text_Evidence_%d"), i)))));
	}
	EvidenceAnims.Reset();
	EvidenceAnims.SetNum(EvidenceSlotCount);

	RefreshEvidence();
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

		// Si no, una ficha ya cerrada marca la foto nueva como vista y no se revela al abrirla.
		if (UEvidenceSubsystem* Ev = GI->GetSubsystem<UEvidenceSubsystem>())
		{
			Ev->OnEvidenceChanged.RemoveDynamic(this, &UVictimProfileWidget::RefreshEvidence);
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
	TickEvidence(InDeltaTime);
}


void UVictimProfileWidget::RefreshEvidence()
{
	UGameInstance* GI = GetGameInstance();
	UEvidenceSubsystem* Ev = GI ? GI->GetSubsystem<UEvidenceSubsystem>() : nullptr;
	if (!Ev) return;

	const TArray<FEvidenceSlot>& Slots = Ev->GetSlots();

	for (int32 i = 0; i < EvidenceImages.Num(); ++i)
	{
		UImage* Img = EvidenceImages[i];
		UTextBlock* Label = EvidenceLabels.IsValidIndex(i) ? EvidenceLabels[i].Get() : nullptr;
		UImage* Tape = EvidenceTapes.IsValidIndex(i) ? EvidenceTapes[i].Get() : nullptr;
		FEvidenceAnim& A = EvidenceAnims[i];

		// ---- Casilla sin foto ----
		if (!Slots.IsValidIndex(i) || !Slots[i].bCaptured)
		{
			A.bShown = false;
			if (Img) Img->SetVisibility(ESlateVisibility::Hidden);
			if (Tape) Tape->SetVisibility(ESlateVisibility::Hidden);
			if (Label) Label->SetText(FText::GetEmpty());
			continue;
		}

		if (A.bShown) continue; // ya mostrada, no se toca

		A.bShown = true;
		if (Label) Label->SetText(Slots[i].Title);

		// Valores fijos por casilla: no cambian al reabrir la ficha.
		FRandomStream Rand(i * 7919 + 13);
		const float PhotoAngle = Rand.FRandRange(-PhotoMaxTilt, PhotoMaxTilt);
		UTexture2D* TapeTex = (TapeTextures.Num() > 0)
			? TapeTextures[Rand.RandRange(0, TapeTextures.Num() - 1)].Get()
			: nullptr;
		const float TapeAngle = Rand.FRandRange(-TapeMaxTilt, TapeMaxTilt);
		const float TapeOffsetX = Rand.FRandRange(-TapeMaxOffsetX, TapeMaxOffsetX);

		if (Img)
		{
			Img->SetBrushResourceObject(Slots[i].Image);
			Img->SetVisibility(ESlateVisibility::HitTestInvisible);
			Img->SetRenderTransformAngle(PhotoAngle);

			if (!Slots[i].bSeen)
			{
				// Primera vez: se "revela".
				A.T = 0.f;
				Img->SetRenderOpacity(0.f);
				Img->SetColorAndOpacity(PhotoDevelopStartColor);
				Ev->MarkEvidenceSeen(i);
			}
			else
			{
				A.T = 1.f;
				Img->SetRenderOpacity(1.f);
				Img->SetColorAndOpacity(FLinearColor::White);
			}
		}

		// Cinta: se configura después de definir A.T.
		if (Tape && TapeTex)
		{
			Tape->SetBrushFromTexture(TapeTex);
			Tape->SetRenderTransformAngle(TapeAngle);
			Tape->SetRenderTranslation(FVector2D(TapeOffsetX, 0.f));
			Tape->SetRenderOpacity(1.f); // ya no se usa fundido
			// Primera vez: arranca cerrada (ancho 0). Si ya se vio: completa.
			Tape->SetRenderScale(FVector2D(A.T >= 1.f ? 1.f : 0.f, 1.f));
			Tape->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else if (Tape)
		{
			Tape->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void UVictimProfileWidget::TickEvidence(float DeltaTime)
{
	for (int32 i = 0; i < EvidenceAnims.Num(); ++i)
	{
		FEvidenceAnim& A = EvidenceAnims[i];
		UImage* Img = EvidenceImages.IsValidIndex(i) ? EvidenceImages[i].Get() : nullptr;
		if (!Img || !A.bShown || A.T >= 1.f) continue;

		A.T = FMath::Min(1.f, A.T + DeltaTime / EvidenceDevelopTime);
		const float S = FMath::InterpEaseOut(0.f, 1.f, A.T, 2.f);
		Img->SetRenderOpacity(S);
		Img->SetColorAndOpacity(FMath::Lerp(PhotoDevelopStartColor, FLinearColor::White, S));

		if (UImage* Tape = EvidenceTapes.IsValidIndex(i) ? EvidenceTapes[i].Get() : nullptr)
		{
			// La cinta se abre desde el centro en la segunda mitad del revelado.
			const float TapeT = FMath::Clamp((A.T - 0.5f) * 2.f, 0.f, 1.f);
			const float ScaleX = FMath::InterpEaseOut(0.f, 1.f, TapeT, 3.f);
			Tape->SetRenderScale(FVector2D(ScaleX, 1.f));
		}
	}
}