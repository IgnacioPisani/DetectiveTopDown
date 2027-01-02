#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EvidenceCaptionWidget.generated.h"

class UTextBlock;
class UFont;

/** Una línea de texto abajo de la pantalla: la pista del hueco, un aviso corto. Se arma sola, sin Blueprint. */
UCLASS()
class UEvidenceCaptionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Texto fijo (la pista bajo el mouse). Vacío = nada. */
	void SetHint(const FText& Text);

	/** Aviso que tapa a la pista durante unos segundos. */
	void ShowMessage(const FText& Text, float Seconds);

	void SetCaptionFont(UFont* Font, int32 Size);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;

	FText Hint;
	FText Message;
	FText Shown;
	float MessageTime = 0.f;
	float Alpha = 0.f;
};
