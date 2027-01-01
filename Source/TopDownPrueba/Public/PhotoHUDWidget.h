#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ViewmodelLighting.h"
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

	/** Nivel de luz que está recibiendo (0 = oscuro, 1 = muy iluminado). */
	UFUNCTION(BlueprintPure, Category = "Lighting")
	float GetLightLevel() const { return Lighting.GetLevel(); }

	UFUNCTION(BlueprintPure, Category = "Lighting")
	FLinearColor GetLightColor() const { return Lighting.GetColor(); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Reacción de la imagen a la luz de la escena. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ShowOnlyInnerProperties))
	FViewmodelLighting Lighting;

	// Imagen que se muestra al disparar.
	UPROPERTY(EditAnywhere, Category = "Photo")
	TObjectPtr<UTexture2D> ShotTexture;

	UPROPERTY(EditAnywhere, Category = "Photo", meta = (ClampMin = "0.01"))
	float ShotImageTime = 0.25f;

	// Nombre exacto, con Is Variable.
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Frame;

private:
	void RestoreImage();
	void ShowBrush(FSlateBrush Brush);

	FSlateBrush OriginalBrush;
	FTimerHandle RestoreTimer;
};