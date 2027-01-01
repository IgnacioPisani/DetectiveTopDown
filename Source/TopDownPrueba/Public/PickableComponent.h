#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PickableTypes.h"
#include "PickableComponent.generated.h"

class UUserWidget;
class ACameraActor;
class APawn;
class UMeshComponent;
class UMaterialInterface;
/**
 * Agregá este componente a cualquier Actor que quieras que sea clickeable.
 * El modo (Mode) define qué hace el PlayerController cuando lo clickean;
 * solo llenás las propiedades relevantes a ese modo, el resto se ignora.
 */
UCLASS(ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent))
class UPickableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPickableComponent();
	
	/** Si está activo, el personaje camina hasta un punto de acercamiento antes de interactuar. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach")
    bool bWalkToInteract = false;
    
    /** Puntos desde donde se puede usar el objeto (relativos al actor). Ponelos sobre el NavMesh. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach",
    	meta = (EditCondition = "bWalkToInteract", MakeEditWidget = true))
    TArray<FVector> ApproachOffsets;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach",
    	meta = (EditCondition = "bWalkToInteract", ClampMin = "10"))
    float ApproachAcceptanceRadius = 60.f;
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach",
    	meta = (EditCondition = "bWalkToInteract"))
    bool bFaceObjectOnArrival = true;
    
    void GetApproachPoints(TArray<FVector>& Out) const;

	/** Opcional: cámara fija a la que se va ANTES de mostrar el widget (ej: el teléfono). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|ShowUI",
		meta = (EditCondition = "Mode==EInteractionMode::ShowUI"))
	ACameraActor* WidgetFocusCamera = nullptr;

	/** Segundos entre que la cámara llega y aparece el widget. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|ShowUI",
		meta = (EditCondition = "Mode==EInteractionMode::ShowUI", ClampMin = "0"))
	float WidgetDelayAfterCamera = 0.5f;

	// Al interactuar con este objeto, se habilita esta evidencia para fotografiar.
	UPROPERTY(EditAnywhere, Category = "Evidence")
	FName RequestEvidenceId;

	UPROPERTY(EditAnywhere, Category = "Victim")
	bool bGivesVictimName = false;

	UPROPERTY(EditAnywhere, Category = "Victim", meta = (EditCondition = "bGivesVictimName"))
	FText VictimName;

	UPROPERTY(EditAnywhere, Category = "Victim")
	bool bGivesVictimAge = false;

	UPROPERTY(EditAnywhere, Category = "Victim", meta = (EditCondition = "bGivesVictimAge", ClampMin = "0"))
	int32 VictimAge = 0;

	UPROPERTY(EditAnywhere, Category = "Victim")
	bool bGivesVictimPhoto = false;

	UPROPERTY(EditAnywhere, Category = "Victim", meta = (EditCondition = "bGivesVictimPhoto"))
	TObjectPtr<UTexture2D> VictimPhoto;
	
	/** Si está en false, el actor se comporta como no pickeable (ej: objeto ya usado). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	bool bIsPickable = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	EInteractionMode Mode = EInteractionMode::SimpleEvent;

	// ---------------- ShowUI ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|ShowUI",
		meta = (EditCondition = "Mode==EInteractionMode::ShowUI"))
	TSubclassOf<UUserWidget> WidgetClass;

	// ------------- FirstPersonView -------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|FirstPersonView",
		meta = (EditCondition = "Mode==EInteractionMode::FirstPersonView"))
	ACameraActor* FocusCamera = nullptr;

	// -------------- EnterSubScene --------------
	/** Pawn a spawnear/poseer dentro de la sub-escena (ej: BP_DeskFirstPersonPawn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|SubScene",
		meta = (EditCondition = "Mode==EInteractionMode::EnterSubScene"))
	TSubclassOf<APawn> SubScenePawnClass;

	/** Actor cuya Transform define dónde y hacia dónde mira el pawn al entrar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|SubScene",
		meta = (EditCondition = "Mode==EInteractionMode::EnterSubScene"))
	AActor* SubSceneEntryPoint = nullptr;

	// ---------------- Examine ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Examine",
		meta = (EditCondition = "Mode==EInteractionMode::Examine"))
	float ExamineRotationSpeed = 0.5f;

	/** Distancia (en unidades) a la que el objeto se ubica frente a la cámara al examinarlo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Examine",
		meta = (EditCondition = "Mode==EInteractionMode::Examine"))
	float ExamineDistance = 150.f;

	// --------------- SimpleEvent ---------------
	/** Bindeá esto en el Blueprint del actor para eventos custom (abrir puerta, etc). */
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnInteractSignature OnInteractEvent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Hover")
	bool bEnableHoverHighlight = true;
	
	/** Si está activo, este pickable solo responde estando dentro de una
     *  sub-escena (ej: el teléfono del escritorio). Los de tipo Examine
     *  siempre lo exigen automáticamente, sin necesidad de tildar esto. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
    bool bOnlyInsideSubScene = false;

	/** Material de overlay (Domain: Surface) usado para resaltar el mesh al pasar el mouse. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Hover")
	UMaterialInterface* HoverHighlightMaterial = nullptr;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleBeginCursorOver(AActor* TouchedActor);

	UFUNCTION()
	void HandleEndCursorOver(AActor* TouchedActor);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMeshComponent>> CachedMeshComponents;
};