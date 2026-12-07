// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GAS/BaseGameplayAbility.h"
#include "HeroKit/ZL_KitCue.h"
#include "ZL_Patch_BlueScreen.generated.h"

class UAnimMontage;

class AZeroLockCharacter;

/**
 * Patch's ultimate, Blue Screen. CastCue on Patch at the press; after CrashDelay (server) every enemy within Radius (no
 * line of sight) is stunned for FreezeDuration with a status timer, CrashCue on them and ScreenCue (a loop whose notify is
 * an AZL_GCN_ScreenEffect: the fake crash screen on their own screen). When the freeze ends they take
 * BaseDamage + DamagePerStack × the Glitched stacks they had at the crash (read then, cleared then), on the hero's timers.
 * The client never replicates its end (Absolute Zero pattern).
 */
UCLASS()
class ZEROLOCK_API UZL_Patch_BlueScreen : public UBaseGameplayAbility
{
	GENERATED_BODY()

public:
	UZL_Patch_BlueScreen();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	/** Cast animation. Empty: the hero's DeadlockAnimSet->AbilityMontages[CastMontageKey]. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> CastMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	FName CastMontageKey = TEXT("BlueScreen");

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Blue Screen")
	float CrashDelay = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "Blue Screen")
	FScalableFloat Radius = 800.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Blue Screen")
	FScalableFloat FreezeDuration = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Blue Screen")
	FScalableFloat BaseDamage = 80.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Blue Screen")
	FScalableFloat DamagePerStack = 35.0f;

	/** On Patch at the press (owner predicted + server). Radius = Radius. */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue CastCue;

	/** On each crashed enemy (server; loop, its Duration is replaced by FreezeDuration). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue CrashCue;

	/** The crash screen on each crashed enemy (loop; Duration replaced by FreezeDuration). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue ScreenCue;

	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDrawDebug = false;

private:
	UFUNCTION()
	void OnCrashDelayFinished();

	UFUNCTION()
	void OnFinished();

	void Crash(AZeroLockCharacter* Hero);
};
