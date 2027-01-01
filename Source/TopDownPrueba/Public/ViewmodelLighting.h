#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "ViewmodelLighting.generated.h"

class AActor;
class APlayerController;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Hace que una imagen 2D "en mano" (cámara, linterna) reaccione a la luz de la escena.
 *
 * Mide la luz que llega a la cámara del jugador, la suaviza y se la pasa al material de UI:
 *   - LightColor    : RGB = color de la luz, A = nivel (0 = oscuro, 1 = muy iluminado)
 *   - LightDir      : XY = de qué lado de la pantalla viene la luz
 *   - FlashColor    : RGB = color de la linterna, A = cuánto está encendida
 *
 * El aspecto (cuánto se oscurece, brillo del metal, etc.) se ajusta en la instancia de material.
 */
USTRUCT(BlueprintType)
struct FViewmodelLighting
{
	GENERATED_BODY()

	/** Material de UI (M_ViewmodelLit o una instancia). Si está vacío, la imagen se ve como siempre. */
	UPROPERTY(EditAnywhere, Category = "Lighting")
	TObjectPtr<UMaterialInterface> Material;

	/** Luz (en lux) con la que el nivel llega a ~63%. Más bajo = se ilumina con menos luz. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0.01"))
	float ReferenceLux = 6.f;

	/** Velocidad con la que se adapta al cambiar la luz. Más bajo = transición más lenta. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0.1"))
	float AdaptSpeed = 6.f;

	/** Fracción de luz que llega rebotada cuando el punto está fuera del cono de un foco. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "1"))
	float BounceFraction = 0.15f;

	/** Segundos entre mediciones (el suavizado corre en todos los frames). */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0"))
	float SampleInterval = 0.05f;

	/** Cambia la textura del pincel por el material reactivo, que pasa a mostrar esa misma textura. */
	void ApplyToBrush(FSlateBrush& Brush, UObject* Outer);

	/** Mide, suaviza y actualiza los parámetros del material.
	 *  OwnLight: luz de la propia linterna; no cuenta como luz ambiental. */
	void Update(const APlayerController* PC, float DeltaTime,
		const FLinearColor& FlashColor = FLinearColor::Black, float FlashAmount = 0.f,
		const AActor* OwnLight = nullptr);

	/** Hace que la próxima medición se aplique de golpe, sin transición. */
	void Reset() { bHasSample = false; TimeToSample = 0.f; }

	float GetLevel() const { return Current.A; }
	FLinearColor GetColor() const { return Current; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FLinearColor Current = FLinearColor(1.f, 1.f, 1.f, 1.f);
	FLinearColor Target = FLinearColor(1.f, 1.f, 1.f, 1.f);
	FVector2D CurrentDir = FVector2D::ZeroVector;
	FVector2D TargetDir = FVector2D::ZeroVector;
	float TimeToSample = 0.f;
	bool bHasSample = false;
};
