#include "ViewmodelLighting.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectIterator.h"

namespace
{
	// Luz que atraviesa (rebotada) cuando hay una pared u objeto en el medio.
	constexpr float OccludedFraction = 0.03f;
	// Las luces suelen estar dentro de la lámpara: el trazo frena antes para no chocar con ella.
	constexpr float FixtureClearance = 40.f;

	bool IsBlocked(const UWorld& World, const FVector& From, const FVector& To, const AActor* Ignored)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ViewmodelLight), false);
		Query.AddIgnoredActor(Ignored);

		// Los actores ocultos (ej: paredes escondidas) no tapan la luz: se saltean.
		for (int32 i = 0; i < 4; ++i)
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query))
			{
				return false;
			}
			const AActor* HitActor = Hit.GetActor();
			if (!HitActor || !HitActor->IsHidden())
			{
				return true;
			}
			Query.AddIgnoredActor(HitActor);
		}
		return false;
	}

	/** Suma la luz que llega a Location. OutDir apunta hacia la luz dominante (longitud 0..1). */
	FLinearColor SampleLight(const UWorld& World, const FVector& Location, const AActor* Ignored,
		const AActor* OwnLight, float BounceFraction, FVector& OutDir)
	{
		FLinearColor Total = FLinearColor::Black;
		FVector DirSum = FVector::ZeroVector;
		float Weight = 0.f;

		for (TObjectIterator<ULightComponent> It; It; ++It)
		{
			const ULightComponent* L = *It;
			if (!IsValid(L) || L->GetWorld() != &World || !L->IsRegistered()) continue;
			if (!L->bAffectsWorld || !L->IsVisible() || L->bHiddenInGame || L->Intensity <= 0.f) continue;
			const AActor* LightOwner = L->GetOwner();
			if (LightOwner && (LightOwner == OwnLight || LightOwner->IsHidden())) continue;

			FVector ToLight;
			float Atten = 1.f;

			if (L->IsA<UDirectionalLightComponent>())
			{
				ToLight = -L->GetForwardVector();
				if (IsBlocked(World, Location, Location + ToLight * 20000.f, Ignored)) continue;
			}
			else if (const ULocalLightComponent* Local = Cast<ULocalLightComponent>(L))
			{
				const FVector Delta = L->GetComponentLocation() - Location;
				const float Dist = Delta.Size();
				if (Dist >= Local->AttenuationRadius) continue;
				ToLight = Delta.GetSafeNormal();

				const float Ratio = Dist / Local->AttenuationRadius;
				const UPointLightComponent* Point = Cast<UPointLightComponent>(L);
				if (Point && !Point->bUseInverseSquaredFalloff)
				{
					Atten = FMath::Pow(1.f - Ratio * Ratio, Point->LightFalloffExponent);
				}
				else
				{
					// Mismo decaimiento que usa Unreal. Mínimo 1 m para no explotar al lado del foco.
					Atten = FMath::Square(1.f - FMath::Pow(Ratio, 4.f)) / FMath::Square(FMath::Max(Dist, 100.f));
				}

				float Reach = 1.f;
				if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(L))
				{
					const float CosOuter = FMath::Cos(Spot->GetHalfConeAngle());
					const float CosInner = FMath::Max(CosOuter + 0.001f,
						FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Spot->InnerConeAngle, 0.f, 89.f))));
					const float CosAngle = FVector::DotProduct(-ToLight, L->GetForwardVector());
					const float Cone = FMath::Square(FMath::Clamp((CosAngle - CosOuter) / (CosInner - CosOuter), 0.f, 1.f));
					Reach = FMath::Lerp(BounceFraction, 1.f, Cone);
				}

				if (Dist > FixtureClearance
					&& IsBlocked(World, Location, Location + ToLight * (Dist - FixtureClearance), Ignored))
				{
					Reach = FMath::Min(Reach, OccludedFraction);
				}
				Atten *= Reach;
			}
			else
			{
				continue;
			}

			const FLinearColor Light = L->GetColoredLightBrightness() * Atten;
			const float Lum = Light.GetLuminance();
			Total += Light;
			DirSum += ToLight * Lum;
			Weight += Lum;
		}

		OutDir = Weight > KINDA_SMALL_NUMBER ? DirSum / Weight : FVector::ZeroVector;
		return Total;
	}
}

void FViewmodelLighting::ApplyToBrush(FSlateBrush& Brush, UObject* Outer)
{
	UTexture* Texture = Cast<UTexture>(Brush.GetResourceObject());
	if (!Material || !Texture)
	{
		return;
	}
	if (!MID)
	{
		MID = UMaterialInstanceDynamic::Create(Material, Outer);
	}
	MID->SetTextureParameterValue(TEXT("Texture"), Texture);
	Brush.SetResourceObject(MID);
}

void FViewmodelLighting::Update(const APlayerController* PC, float DeltaTime,
	const FLinearColor& FlashColor, float FlashAmount, const AActor* OwnLight)
{
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!MID || !World)
	{
		return;
	}

	TimeToSample -= DeltaTime;
	if (TimeToSample <= 0.f)
	{
		TimeToSample = SampleInterval;

		FVector ViewLoc;
		FRotator ViewRot;
		PC->GetPlayerViewPoint(ViewLoc, ViewRot);

		FVector Dir;
		const FLinearColor Light = SampleLight(*World, ViewLoc, PC->GetPawn(), OwnLight, BounceFraction, Dir);

		// Nivel con curva de exposición: nunca se quema, y los cambios en la oscuridad se notan más.
		const float Level = 1.f - FMath::Exp(-Light.GetLuminance() / FMath::Max(ReferenceLux, 0.01f));
		const float MaxChannel = FMath::Max3(Light.R, Light.G, Light.B); // GetMax() incluiría el alfa
		if (MaxChannel > KINDA_SMALL_NUMBER)
		{
			Target = Light / MaxChannel;
		}
		// Sin luz no hay color que medir: se conserva el último y solo baja el nivel.
		Target.A = Level;

		const FRotationMatrix Axes(ViewRot);
		TargetDir = FVector2D(
			FVector::DotProduct(Dir, Axes.GetUnitAxis(EAxis::Y)),
			-FVector::DotProduct(Dir, Axes.GetUnitAxis(EAxis::Z))); // en pantalla, Y crece hacia abajo

		if (!bHasSample)
		{
			bHasSample = true;
			Current = Target;
			CurrentDir = TargetDir;
		}
	}

	const float Alpha = 1.f - FMath::Exp(-AdaptSpeed * DeltaTime);
	Current = FMath::Lerp(Current, Target, Alpha);
	CurrentDir = FMath::Lerp(CurrentDir, TargetDir, static_cast<double>(Alpha));

	MID->SetVectorParameterValue(TEXT("LightColor"), Current);
	MID->SetVectorParameterValue(TEXT("LightDir"), FLinearColor(CurrentDir.X, CurrentDir.Y, 0.f, 0.f));
	MID->SetVectorParameterValue(TEXT("FlashColor"),
		FLinearColor(FlashColor.R, FlashColor.G, FlashColor.B, FMath::Clamp(FlashAmount, 0.f, 1.f)));
}
