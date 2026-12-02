#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EvidenceComponent.generated.h"

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UEvidenceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Identificador único de esta evidencia (el mismo que se usa en RequestEvidence).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	FName EvidenceId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	FText Title;

	// Casilla de la ficha (0-8, en orden de lectura). -1 = la primera libre.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence", meta = (ClampMin = "-1", ClampMax = "8"))
	int32 SlotIndex = -1;

	// Distancia máxima a la que se puede fotografiar.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	float MaxDistance = 1500.f;

	// Qué tan lejos del centro del encuadre puede estar (grados).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence")
	float MaxAngle = 15.f;
};