#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ClickMarker.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

/** Onda suave en el piso que marca adónde va a caminar el personaje. Se reutiliza en cada click. */
UCLASS(NotBlueprintable)
class TOPDOWNPRUEBA_API AClickMarker : public AActor
{
	GENERATED_BODY()

public:
	AClickMarker();

	virtual void Tick(float DeltaTime) override;

	/** Arranca la onda en ese punto del piso; si había una en curso, la reemplaza. */
	void Show(const FVector& FloorPoint, const FLinearColor& Color, float Diameter, float InDuration);
	void Hide();

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID;

	float Elapsed = 0.f;
	float Duration = 0.f;
};
