#include "ClickMarker.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AClickMarker::AClickMarker()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		Mesh->SetStaticMesh(PlaneMesh.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MarkerMaterial(TEXT("/Game/Cursor/M_ClickMarker.M_ClickMarker"));
	if (MarkerMaterial.Succeeded())
	{
		Material = MarkerMaterial.Object;
	}

	SetActorHiddenInGame(true);
}

void AClickMarker::Show(const FVector& FloorPoint, const FLinearColor& Color, float Diameter, float InDuration)
{
	if (!MID && Material)
	{
		MID = Mesh->CreateDynamicMaterialInstance(0, Material);
	}
	if (!MID)
	{
		return;
	}

	Elapsed = 0.f;
	Duration = FMath::Max(InDuration, 0.05f);
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	MID->SetScalarParameterValue(TEXT("Progress"), 0.f);

	// Apenas por encima del piso, para que no parpadee contra él. El plano mide 100 unidades.
	SetActorLocation(FloorPoint + FVector(0.f, 0.f, 1.5f));
	SetActorScale3D(FVector(Diameter / 100.f, Diameter / 100.f, 1.f));
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void AClickMarker::Hide()
{
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

void AClickMarker::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Elapsed += DeltaTime;
	if (Elapsed >= Duration || !MID)
	{
		Hide();
		return;
	}
	MID->SetScalarParameterValue(TEXT("Progress"), Elapsed / Duration);
}
