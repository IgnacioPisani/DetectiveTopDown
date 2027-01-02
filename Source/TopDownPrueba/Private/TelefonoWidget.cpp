#include "TelefonoWidget.h"
#include "VictimFileSubsystem.h"
#include "Engine/GameInstance.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PointLightComponent.h"
#include "Components/ScaleBox.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Font.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

void UTelefonoWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Button_1->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn1);
	Button_2->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn2);
	Button_3->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn3);
	Button_4->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn4);
	Button_5->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn5);
	Button_6->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn6);
	Button_7->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn7);
	Button_8->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn8);
	Button_9->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn9);
	Button_10->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtnStar);
	Button_11->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtn0);
	Button_12->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBtnHash);

	Btn_borrar->OnClicked.AddDynamic(this, &UTelefonoWidget::OnBorrar);
	Btn_llamar->OnClicked.AddDynamic(this, &UTelefonoWidget::OnLlamar);

	RefreshDisplay();
}

void UTelefonoWidget::AttachToPhone(AActor* InPhone)
{
	UCanvasPanel* Canvas = WidgetTree ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (!InPhone || !Canvas || Placed.Num() > 0)
	{
		return;
	}
	Phone = InPhone;
	FadeAlpha = 0.f;
	SetRenderOpacity(0.f);

	auto Place = [this, Canvas](UWidget* Widget, const FTelefonoAnchor& Anchor, UTextBlock* Label, float LabelScale)
	{
		// Los botones salen de sus cajas: desde ahora cada uno se ubica por separado.
		UCanvasPanelSlot* CanvasSlot = Widget->GetParent() == Canvas
			? Cast<UCanvasPanelSlot>(Widget->Slot)
			: Canvas->AddChildToCanvas(Widget);
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CanvasSlot->SetAutoSize(false);
		Widget->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

		FPlacedWidget& Entry = Placed.AddDefaulted_GetRef();
		Entry.Widget = Widget;
		Entry.Label = Label;
		Entry.Anchor = Anchor;
		Entry.LabelScale = LabelScale;
	};

	UButton* const Keys[] = { Button_1, Button_2, Button_3, Button_4, Button_5, Button_6,
		Button_7, Button_8, Button_9, Button_10, Button_11, Button_12 };
	const TCHAR* const Labels[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"),
		TEXT("7"), TEXT("8"), TEXT("9"), TEXT("*"), TEXT("0"), TEXT("#") };

	const FVector ColStep = (Key3Center - Key1Center) / 2.f;
	const FVector RowStep = (KeyStarCenter - Key1Center) / 3.f;

	// La tecla es la del modelo: el botón es transparente y solo dibuja lo que tiene impreso.
	auto UseRealKey = [this](UButton* Key, UWidget* Print, EHorizontalAlignment HAlign, EVerticalAlignment VAlign)
	{
		FButtonStyle Style = Key->GetStyle();
		Style.SetNormal(FSlateNoResource());
		Style.SetHovered(FSlateRoundedBoxBrush(KeyHoverColor, 3.f));
		Style.SetPressed(FSlateRoundedBoxBrush(KeyPressedColor, 3.f));
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		Key->SetStyle(Style);
		Key->SetBackgroundColor(FLinearColor::White);

		Print->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UButtonSlot* PrintSlot = Cast<UButtonSlot>(Key->SetContent(Print)))
		{
			PrintSlot->SetPadding(FMargin(0.f));
			PrintSlot->SetHorizontalAlignment(HAlign);
			PrintSlot->SetVerticalAlignment(VAlign);
		}
	};

	auto UseIcon = [this, &UseRealKey](UButton* Key, UTexture2D* Icon)
	{
		if (!bUseRealKeys || !Icon)
		{
			return;
		}
		UImage* Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Icon, true);
		Image->SetColorAndOpacity(KeyLabelColor); // el ícono es blanco: toma el color de los números
		UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
		Fit->SetStretch(EStretch::ScaleToFit);
		Fit->AddChild(Image);
		UseRealKey(Key, Fit, HAlign_Fill, VAlign_Fill);
	};

	for (int32 i = 0; i < UE_ARRAY_COUNT(Keys); ++i)
	{
		UButton* Key = Keys[i];
		UTextBlock* Label = nullptr;

		if (bUseRealKeys)
		{
			Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetFont(TextBlock_Display->GetFont());
			Label->SetText(FText::FromString(Labels[i]));
			Label->SetColorAndOpacity(FSlateColor(KeyLabelColor));
			UseRealKey(Key, Label, HAlign_Center, VAlign_Center);
		}

		Place(Key, FTelefonoAnchor(Key1Center + ColStep * (i % 3) + RowStep * (i / 3), KeySize), Label, 0.5f);
	}

	// La pantalla conserva la fuente y el color digitales del diseñador.
	ScreenText = WidgetTree->ConstructWidget<UTextBlock>();
	ScreenText->SetFont(TextBlock_Display->GetFont());
	ScreenText->SetColorAndOpacity(TextBlock_Display->GetColorAndOpacity());
	ScreenText->SetJustification(ETextJustify::Center);
	ScreenText->SetVisibility(ESlateVisibility::HitTestInvisible);

	// El número se anota a mano en el post-it.
	TextBlock_Display->SetJustification(ETextJustify::Center);
	TextBlock_Display->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (NoteFont)
	{
		TextBlock_Display->SetFont(FSlateFontInfo(NoteFont, 24.f));
		TextBlock_Display->SetColorAndOpacity(FSlateColor(NoteColor));
	}
	Place(TextBlock_Display, NoteAnchor, TextBlock_Display, 0.51f);

	// El texto se dibuja desde arriba: la zona se ajusta al alto de la letra para que quede centrado.
	Place(ScreenText, FTelefonoAnchor(DisplayAnchor.Center, DisplayAnchor.Size * FVector2D(1.f, 0.75f)), ScreenText, 0.73f);

	Image_Light->SetVisibility(ESlateVisibility::Collapsed); // la reemplaza la luz real
	SpawnLed();

	UseIcon(Btn_borrar, DeleteIcon);
	UseIcon(Btn_llamar, CallIcon);
	Place(Btn_borrar, BorrarAnchor, nullptr, 0.f);
	Place(Btn_llamar, LlamarAnchor, nullptr, 0.f);

	if (Image_Arm)
	{
		FSlateBrush Brush = Image_Arm->GetBrush();
		Lighting.ApplyToBrush(Brush, this);
		Image_Arm->SetBrush(Brush);
		Image_Arm->SetVisibility(ESlateVisibility::HitTestInvisible); // no tapa los clicks
		Image_Arm->SetRenderOpacity(0.f);
		Lighting.Reset();
	}

	UpdatePlacement();
}

void UTelefonoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdatePlacement();
	UpdateArm(MyGeometry, InDeltaTime);

	const float FadeTarget = bDismissing ? 0.f : 1.f;
	const bool bArmLeaving = bDismissing && Image_Arm && ArmProgress > 0.f;
	if (bArmLeaving)
	{
		// Las teclas se desvanecen ya; la mano sigue visible mientras se retira.
		FadeAlpha = FMath::FInterpConstantTo(FadeAlpha, 0.f, InDeltaTime, 1.f / FMath::Max(FadeTime, 0.01f));
		for (const FPlacedWidget& Entry : Placed)
		{
			if (UWidget* Widget = Entry.Widget.Get()) Widget->SetRenderOpacity(FadeAlpha);
		}
	}
	else if (FadeAlpha != FadeTarget)
	{
		FadeAlpha = FMath::FInterpConstantTo(FadeAlpha, FadeTarget, InDeltaTime, 1.f / FMath::Max(FadeTime, 0.01f));
		SetRenderOpacity(FadeAlpha);
	}
	else if (bDismissing)
	{
		RemoveFromParent();
	}
	UpdateLed();
}

void UTelefonoWidget::NativeDestruct()
{
	if (LedActor)
	{
		LedActor->Destroy();
		LedActor = nullptr;
		LedLight = nullptr;
	}
	Super::NativeDestruct();
}

void UTelefonoWidget::SpawnLed()
{
	UWorld* World = GetWorld();
	if (!World || !Phone.IsValid())
	{
		return;
	}

	const FTransform& ToWorld = Phone->GetActorTransform();
	const FVector Right = ToWorld.TransformVectorNoScale(Key3Center - Key1Center);
	const FVector Down = ToWorld.TransformVectorNoScale(KeyStarCenter - Key1Center);
	const FVector Up = (Down ^ Right).GetSafeNormal().Z > 0.f ? (Down ^ Right).GetSafeNormal() : (Right ^ Down).GetSafeNormal();
	const FVector Center = ToWorld.TransformPosition(LedCenter);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	APointLight* Light = World->SpawnActor<APointLight>(Center + Up * LedHeight, FRotationMatrix::MakeFromZX(Up, Right).Rotator(), Params);
	if (!Light)
	{
		return;
	}
	LedActor = Light;
	LedLight = Light->PointLightComponent;
	LedLight->SetMobility(EComponentMobility::Movable);
	LedLight->SetIntensityUnits(ELightUnits::Candelas);
	LedLight->SetAttenuationRadius(LedRadius);
	LedLight->SetCastShadows(false);

	if (LedMesh && LedMaterial)
	{
		UStaticMeshComponent* Bulb = NewObject<UStaticMeshComponent>(Light);
		Bulb->SetMobility(EComponentMobility::Movable);
		Bulb->SetStaticMesh(LedMesh);
		Bulb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bulb->SetCastShadow(false);
		Bulb->SetupAttachment(Light->GetRootComponent());
		Bulb->RegisterComponent();
		Bulb->SetWorldLocation(Center);
		Bulb->SetWorldScale3D(LedSize / FVector(LedMesh->GetBounds().BoxExtent * 2.f).ComponentMax(FVector(0.01f)));
		LedMID = Bulb->CreateDynamicMaterialInstance(0, LedMaterial);
	}
	UpdateLed();
}

void UTelefonoWidget::UpdateLed()
{
	if (!LedLight)
	{
		return;
	}
	const FLinearColor Color = bUnlocked ? LedSuccessColor : LedIdleColor;
	LedLight->SetLightColor(Color);
	LedLight->SetIntensity(LedIntensity * FadeAlpha);
	if (LedMID)
	{
		LedMID->SetVectorParameterValue(TEXT("Color"), Color * FMath::Lerp(0.05f, LedGlow, FadeAlpha));
	}
}

void UTelefonoWidget::UpdateArm(const FGeometry& MyGeometry, float InDeltaTime)
{
	if (!Image_Arm || !Phone.IsValid())
	{
		return;
	}

	ArmProgress = FMath::Clamp(ArmProgress + (bDismissing ? -InDeltaTime / SlideOutTime : InDeltaTime / SlideInTime), 0.f, 1.f);
	Lighting.Update(GetOwningPlayer(), InDeltaTime);

	// Si la pantalla es angosta, la mano se corre lo justo para no tapar borrar y llamar.
	if (!bDismissing)
	{
		const UCanvasPanelSlot* ArmSlot = Cast<UCanvasPanelSlot>(Image_Arm->Slot);
		const UCanvasPanelSlot* ButtonSlot = Cast<UCanvasPanelSlot>(Btn_borrar->Slot);
		if (ArmSlot && ButtonSlot)
		{
			const float Width = ArmSlot->GetSize().X;
			const float ArmLeft = MyGeometry.GetLocalSize().X + ArmSlot->GetPosition().X - Width * (1.f - ArmEmptyFraction);
			const float ButtonsRight = ButtonSlot->GetPosition().X + ButtonSlot->GetSize().X * 0.5f;
			ArmShift = FMath::Max(0.f, ButtonsRight + ArmClearance - ArmLeft);
		}
	}

	const float Ease = FMath::InterpEaseOut(0.f, 1.f, ArmProgress, 2.f);
	Image_Arm->SetRenderTranslation(FVector2D(ArmShift + SlideDistance * (1.f - Ease), 0.f));
	Image_Arm->SetRenderOpacity(FMath::Clamp(ArmProgress * 1.5f, 0.f, 1.f));
}

void UTelefonoWidget::Dismiss()
{
	if (!Phone.IsValid())
	{
		RemoveFromParent(); // diseño plano: se cierra como siempre
		return;
	}
	bDismissing = true;
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTelefonoWidget::UpdatePlacement()
{
	const AActor* PhoneActor = Phone.Get();
	const APlayerController* PC = GetOwningPlayer();
	if (!PhoneActor || !PC)
	{
		return;
	}

	const FTransform& ToWorld = PhoneActor->GetActorTransform();
	const FVector AxisX = (Key3Center - Key1Center).GetSafeNormal();
	const FVector AxisY = (KeyStarCenter - Key1Center).GetSafeNormal();

	auto Project = [&](const FVector& Local, FVector2D& Out)
	{
		return UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, ToWorld.TransformPosition(Local), Out, false);
	};

	for (const FPlacedWidget& Entry : Placed)
	{
		UWidget* Widget = Entry.Widget.Get();
		UCanvasPanelSlot* CanvasSlot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
		if (!CanvasSlot)
		{
			continue;
		}

		const FVector HalfX = AxisX * Entry.Anchor.Size.X * 0.5f;
		const FVector HalfY = AxisY * Entry.Anchor.Size.Y * 0.5f;
		FVector2D Center, Left, Right, Top, Bottom;
		const bool bOnScreen = Project(Entry.Anchor.Center, Center)
			&& Project(Entry.Anchor.Center - HalfX, Left) && Project(Entry.Anchor.Center + HalfX, Right)
			&& Project(Entry.Anchor.Center - HalfY, Top) && Project(Entry.Anchor.Center + HalfY, Bottom);

		Widget->SetRenderOpacity(bOnScreen ? 1.f : 0.f);
		if (!bOnScreen)
		{
			continue;
		}

		const FVector2D Across = Right - Left;
		const float Height = (Bottom - Top).Size();
		CanvasSlot->SetPosition(Center);
		CanvasSlot->SetSize(FVector2D(Across.Size(), Height));
		Widget->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Across.Y, Across.X)) + Entry.Anchor.Angle);

		if (UTextBlock* Label = Entry.Label.Get())
		{
			FSlateFontInfo Font = Label->GetFont();
			const float NewSize = FMath::Max(1.f, FMath::RoundToFloat(Height * Entry.LabelScale));
			if (!FMath::IsNearlyEqual(Font.Size, NewSize))
			{
				Font.Size = NewSize;
				Label->SetFont(Font);
			}
		}
	}
}

void UTelefonoWidget::AppendChar(TCHAR C)
{
	if (bUnlocked || CurrentCode.Len() >= MaxChars)
	{
		return;
	}

	CurrentCode.AppendChar(C);
	RefreshDisplay();

	if (CurrentCode.Len() == MaxChars)
	{
		OnCodeComplete.Broadcast(CurrentCode);
	}
}

void UTelefonoWidget::ClearDisplay()
{
	CurrentCode.Empty();
	RefreshDisplay();
}

void UTelefonoWidget::RefreshDisplay()
{
	if (TextBlock_Display)
	{
		TextBlock_Display->SetText(FText::FromString(CurrentCode));
	}
}

void UTelefonoWidget::OnBorrar()
{
	if (bUnlocked || CurrentCode.IsEmpty())
	{
		return;
	}

	CurrentCode.LeftChopInline(1); // saca el último carácter
	RefreshDisplay();
}

void UTelefonoWidget::OnLlamar()
{
	if (bUnlocked)
	{
		return;
	}

	if (CurrentCode == CorrectCode)
	{
		bUnlocked = true;

		if (Image_Light && SuccessImage)
		{
			Image_Light->SetBrushFromTexture(SuccessImage);
		}

		if (UTextBlock* Screen = ScreenText ? ScreenText.Get() : TextBlock_Display.Get())
		{
			Screen->SetText(FText::FromString(TEXT("CALLING...")));
		}

		if (bGivesVictimName && !VictimNameToGive.IsEmpty())
		{
			if (const UGameInstance* GI = GetGameInstance())
			{
				if (UVictimFileSubsystem* V = GI->GetSubsystem<UVictimFileSubsystem>())
				{
					V->SetVictimName(VictimNameToGive); // primero el nombre: es el título de la polaroid
					V->SetVictimPhoto(BrokenPickTexture);
				}
			}
		}

		OnCallSuccess.Broadcast();
	}
	else
	{
		ClearDisplay();
		OnCallFailed.Broadcast();
	}
}

void UTelefonoWidget::OnBtn1()    { AppendChar(TEXT('1')); }
void UTelefonoWidget::OnBtn2()    { AppendChar(TEXT('2')); }
void UTelefonoWidget::OnBtn3()    { AppendChar(TEXT('3')); }
void UTelefonoWidget::OnBtn4()    { AppendChar(TEXT('4')); }
void UTelefonoWidget::OnBtn5()    { AppendChar(TEXT('5')); }
void UTelefonoWidget::OnBtn6()    { AppendChar(TEXT('6')); }
void UTelefonoWidget::OnBtn7()    { AppendChar(TEXT('7')); }
void UTelefonoWidget::OnBtn8()    { AppendChar(TEXT('8')); }
void UTelefonoWidget::OnBtn9()    { AppendChar(TEXT('9')); }
void UTelefonoWidget::OnBtnStar() { AppendChar(TEXT('*')); }
void UTelefonoWidget::OnBtn0()    { AppendChar(TEXT('0')); }
void UTelefonoWidget::OnBtnHash() { AppendChar(TEXT('#')); }