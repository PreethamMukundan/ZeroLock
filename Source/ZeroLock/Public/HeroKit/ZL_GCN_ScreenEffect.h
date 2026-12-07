// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "HeroKit/ZL_KitCue.h"
#include "ZL_GCN_ScreenEffect.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UUserWidget;

/**
 * A looping hero kit cue that also covers the screen of the hero it plays on, when that hero is this machine's player:
 * PostProcessMaterial is added as a blendable on their camera (a dynamic instance whose "Intensity" scalar ramps 0 → 1
 * over FadeInTime; removal is instant) and ScreenWidget is added to their viewport. Everyone else just sees Visual (the Niagara part) like any AZL_GCN_KitLoop.
 * Used by Patch (Missing Texture blind, Corruption crash, Blue Screen).
 */
UCLASS(Blueprintable)
class ZEROLOCK_API AZL_GCN_ScreenEffect : public AZL_GCN_KitLoop
{
	GENERATED_BODY()

public:
	AZL_GCN_ScreenEffect();

	virtual bool OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;
	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Post-process material (Post Process domain) for the victim's camera. Scalar parameter "Intensity" 0..1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Screen")
	TObjectPtr<UMaterialInterface> PostProcessMaterial;

	/** Widget added to the victim's viewport (e.g. a fake crash screen). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Screen")
	TSubclassOf<UUserWidget> ScreenWidget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Screen")
	int32 WidgetZOrder = 50;

	/** Seconds for "Intensity" to ramp from 0 to 1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Screen")
	float FadeInTime = 0.1f;

private:
	void ClearScreen();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ActiveMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ActiveWidget;

	TWeakObjectPtr<class UCameraComponent> ActiveCamera;
	float Elapsed = 0.f;
};
