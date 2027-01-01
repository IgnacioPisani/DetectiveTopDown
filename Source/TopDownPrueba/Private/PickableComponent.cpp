#include "PickableComponent.h"
#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "ClickMovePlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UPickableComponent::UPickableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> OutlineMaterial(
		TEXT("/Game/Materials/Material_Instances/M_HoverOutline.M_HoverOutline"));
	if (OutlineMaterial.Succeeded())
	{
		HoverHighlightMaterial = OutlineMaterial.Object;
	}
}

void UPickableComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!Owner) return;

	Owner->GetComponents<UMeshComponent>(CachedMeshComponents);

	Owner->OnBeginCursorOver.AddDynamic(this, &UPickableComponent::HandleBeginCursorOver);
	Owner->OnEndCursorOver.AddDynamic(this, &UPickableComponent::HandleEndCursorOver);
}

void UPickableComponent::GetApproachPoints(TArray<FVector>& Out) const
{
    if (const AActor* A = GetOwner())
    {
       const FTransform T = A->GetActorTransform();
       for (const FVector& Local : ApproachOffsets)
       {
          Out.Add(T.TransformPosition(Local));
       }
    }
}

void UPickableComponent::HandleBeginCursorOver(AActor* TouchedActor)
{
	if (!bEnableHoverHighlight || !HoverHighlightMaterial) return;

	const AClickMovePlayerController* PC = Cast<AClickMovePlayerController>(
		UGameplayStatics::GetPlayerController(this, 0));

	if (!PC || PC->IsTransitioning() || !PC->CanInteractWithPickable(this)) return;

	for (UMeshComponent* Mesh : CachedMeshComponents)
	{
		if (Mesh)
		{
			// El contorno busca el borde de la silueta en Custom Depth.
			Mesh->SetRenderCustomDepth(true);
			Mesh->SetOverlayMaterial(HoverHighlightMaterial);
		}
	}
}

void UPickableComponent::HandleEndCursorOver(AActor* TouchedActor)
{
	for (UMeshComponent* Mesh : CachedMeshComponents)
	{
		if (Mesh)
		{
			Mesh->SetOverlayMaterial(nullptr);
			Mesh->SetRenderCustomDepth(false);
		}
	}
}