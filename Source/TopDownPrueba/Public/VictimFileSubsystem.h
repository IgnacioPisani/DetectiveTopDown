#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "VictimFileSubsystem.generated.h"

class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnVictimDataChanged);

UCLASS()
class UVictimFileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// El widget se suscribe acá para refrescarse.
	UPROPERTY(BlueprintAssignable, Category = "Victim")
	FOnVictimDataChanged OnVictimDataChanged;
	
	// Se dispara solo cuando un dato cambió de verdad (descubrimiento nuevo).
    UPROPERTY(BlueprintAssignable, Category = "Victim")
    FOnVictimDataChanged OnVictimDataDiscovered;

	// --- Para llamar desde el gameplay ---
	UFUNCTION(BlueprintCallable, Category = "Victim")
	void SetVictimName(const FText& NewName);

	UFUNCTION(BlueprintCallable, Category = "Victim")
	void SetVictimAge(int32 NewAge);

	UFUNCTION(BlueprintCallable, Category = "Victim")
	void SetVictimPhoto(UTexture2D* NewPhoto);

	// Vuelve todo a "desconocido".
	UFUNCTION(BlueprintCallable, Category = "Victim")
	void ClearVictimData();

	// --- Lectura ---
	UFUNCTION(BlueprintPure, Category = "Victim")
	bool HasName() const { return !VictimName.IsEmpty(); }

	UFUNCTION(BlueprintPure, Category = "Victim")
	bool HasAge() const { return VictimAge >= 0; }

	UFUNCTION(BlueprintPure, Category = "Victim")
	bool HasPhoto() const { return VictimPhoto != nullptr; }

	UFUNCTION(BlueprintPure, Category = "Victim")
	FText GetVictimName() const { return VictimName; }

	UFUNCTION(BlueprintPure, Category = "Victim")
	int32 GetVictimAge() const { return VictimAge; }

	UFUNCTION(BlueprintPure, Category = "Victim")
	UTexture2D* GetVictimPhoto() const { return VictimPhoto; }

private:
	UPROPERTY()
	FText VictimName;

	// -1 = desconocida
	UPROPERTY()
	int32 VictimAge = -1;

	UPROPERTY()
	TObjectPtr<UTexture2D> VictimPhoto;
};