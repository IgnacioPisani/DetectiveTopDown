#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoomCameraPivot.generated.h"

class USpringArmComponent;
class UCameraComponent;

UCLASS()
class ARoomCameraPivot : public AActor
{
	GENERATED_BODY()

public:
	ARoomCameraPivot();

	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	void SetRoomVisible(bool bVisible);
	// Oculta los actores de esta habitación que NO estén también en Keep (puertas/paredes compartidas).
	void HideExcept(const ARoomCameraPivot* Keep);
	bool ContainsActor(AActor* A) const { return RoomActors.Contains(A); }

	// Usadas por el controller en PlayerTick
	UPROPERTY(EditAnywhere, Category = "Room")
	bool bFollowPawn = true;

	UPROPERTY(EditAnywhere, Category = "Room", meta = (EditCondition = "bFollowPawn"))
	float FollowSpeed = 6.f;

	/** Cuánto sube la cámara cuando el mouse toca el borde de arriba de la pantalla, para ver
	 *  lo que cuelga alto en las paredes. 0 = no se mueve. */
	UPROPERTY(EditAnywhere, Category = "Room|Peek", meta = (ClampMin = "0"))
	float PeekUpDistance = 0.f;

	UPROPERTY(EditAnywhere, Category = "Room|Peek", meta = (ClampMin = "0.1"))
	float PeekSpeed = 4.f;

	/** CursorY: alto del mouse en pantalla, 0 = arriba y 1 = abajo. bAllowed = false la baja. */
	void TickPeek(float CursorY, bool bAllowed, float DeltaTime);

UCameraComponent* GetCamera() const { return Camera; }
protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> PivotRoot;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	// Tag que identifica a los actores de esta habitación (Details → Actor → Tags).
	UPROPERTY(EditAnywhere, Category = "Room")
	FName RoomTag;

	// Actores extra opcionales, por si no querés taggearlos.
	UPROPERTY(EditAnywhere, Category = "Room")
	TArray<TObjectPtr<AActor>> ExtraRoomActors;


	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> RoomActors;

	bool bPeeking = false;
};