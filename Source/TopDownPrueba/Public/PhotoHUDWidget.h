#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PhotoHUDWidget.generated.h"

class UImage;
class UTexture2D;

UCLASS()
class UPhotoHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Cambia la imagen del encuadre durante ShotImageTime segundos.
	UFUNCTION(BlueprintCallable, Category = "Photo")
	void PlayShotImage();

protected:
	virtual void NativeConstruct() override;

	// Imagen que se muestra al disparar.
	UPROPERTY(EditAnywhere, Category = "Photo")
	TObjectPtr<UTexture2D> ShotTexture;

	UPROPERTY(EditAnywhere, Category = "Photo", meta = (ClampMin = "0.01"))
	float ShotImageTime = 0.25f;

	// Nombre exacto, con Is Variable.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Frame;

private:
	void RestoreImage();

	FSlateBrush OriginalBrush;
	FTimerHandle RestoreTimer;
};