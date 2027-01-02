#include "EvidenceCaptionWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"

void UEvidenceCaptionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetJustification(ETextJustify::Center);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.9f, 0.78f)));
	Label->SetShadowOffset(FVector2D(2.f, 2.f));
	Label->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	Label->SetRenderOpacity(0.f);

	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Label))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 1.f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 1.f));
		CanvasSlot->SetPosition(FVector2D(0.f, -36.f));
		CanvasSlot->SetAutoSize(true);
	}

	// Es solo texto: no tiene que frenar los clicks que van al tablero.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UEvidenceCaptionWidget::SetCaptionFont(UFont* Font, int32 Size)
{
	if (Label && Font)
	{
		Label->SetFont(FSlateFontInfo(Font, Size));
	}
}

void UEvidenceCaptionWidget::SetHint(const FText& Text)
{
	Hint = Text;
}

void UEvidenceCaptionWidget::ShowMessage(const FText& Text, float Seconds)
{
	Message = Text;
	MessageTime = Seconds;
}

void UEvidenceCaptionWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	MessageTime = FMath::Max(0.f, MessageTime - InDeltaTime);
	const FText& Wanted = MessageTime > 0.f ? Message : Hint;

	// Primero se va el texto viejo, después entra el nuevo.
	const bool bSame = Shown.EqualTo(Wanted);
	Alpha = FMath::FInterpConstantTo(Alpha, (bSame && !Wanted.IsEmpty()) ? 1.f : 0.f, InDeltaTime, 6.f);
	if (!bSame && Alpha <= 0.f)
	{
		Shown = Wanted;
		Label->SetText(Shown);
	}
	Label->SetRenderOpacity(Alpha);
}
