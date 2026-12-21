#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "FlashlightWidget.generated.h"

class UImage;
class UTexture2D;

UCLASS()
class UFlashlightWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Entra el brazo.
	void Show();
	// Cambia a la imagen "presionando" y se retira.
	void Hide();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// Imagen de reposo. Si queda vacía se usa la que tenga Image_Arm en el diseñador.
	UPROPERTY(EditAnywhere, Category = "Flashlight")
	TObjectPtr<UTexture2D> IdleTexture;

	// Imagen con el dedo presionando el botón.
	UPROPERTY(EditAnywhere, Category = "Flashlight")
	TObjectPtr<UTexture2D> PressedTexture;

	UPROPERTY(EditAnywhere, Category = "Flashlight")
	bool bFromRight = true;

	// Píxeles que viaja desde fuera de pantalla.
	UPROPERTY(EditAnywhere, Category = "Flashlight")
	float SlideDistance = 500.f;

	UPROPERTY(EditAnywhere, Category = "Flashlight", meta = (ClampMin = "0.05"))
	float SlideInTime = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Flashlight", meta = (ClampMin = "0.05"))
	float SlideOutTime = 0.45f;

	// Cuánto se ve la imagen "presionando" antes de retirarse.
	UPROPERTY(EditAnywhere, Category = "Flashlight", meta = (ClampMin = "0"))
	float PressTime = 0.2f;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UImage> Image_Arm;

private:
	enum class EState : uint8 { Hidden, In, Visible, Pressing, Out };

	void Apply();
	void SetIdleBrush();
	void SetPressedBrush();

	EState State = EState::Hidden;
	float Progress = 0.f;      // 0 = fuera, 1 = dentro
	float PressElapsed = 0.f;
	FSlateBrush OriginalBrush;
};