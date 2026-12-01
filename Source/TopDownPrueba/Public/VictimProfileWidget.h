#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VictimProfileWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;

UCLASS()
class UVictimProfileWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Texto mostrado mientras el dato no se descubrió.
	UPROPERTY(EditAnywhere, Category = "Victim")
	FText UnknownName = FText::FromString(TEXT("???"));

	UPROPERTY(EditAnywhere, Category = "Victim")
	FText UnknownAge = FText::FromString(TEXT("??"));

	// Imagen que se muestra mientras no hay foto. Si queda vacía, se oculta el recuadro.
	UPROPERTY(EditAnywhere, Category = "Victim")
	TObjectPtr<UTexture2D> PlaceholderPhoto;

	// Nombres exactos, con Is Variable.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Photo;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TextBlock_Name;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TextBlock_Age;

private:
	UFUNCTION()
	void RefreshFromData();
};