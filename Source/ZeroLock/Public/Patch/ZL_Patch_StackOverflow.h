// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GAS/BaseGameplayAbility.h"
#include "HeroKit/ZL_KitCue.h"
#include "ZL_Patch_StackOverflow.generated.h"

class UAnimMontage;

class AZeroLockCharacter;

/**
 * Patch's Stack Overflow. Instant: every enemy within Radius of Patch (line of sight from his chest, WorldStatic) that
 * has Glitched stacks pops them: BaseDamage + DamagePerStack × stacks spirit damage, the stacks clear, PopCue on them,
 * and they Crash (UZL_Patch_Corruption::Crash: silence + the screen glitch, tuned on the passive).
 * Enemies without stacks are untouched. Server; CastCue on Patch (owner predicted + server).
 */
UCLASS()
class ZEROLOCK_API UZL_Patch_StackOverflow : public UBaseGameplayAbility
{
	GENERATED_BODY()

public:
	UZL_Patch_StackOverflow();

	/** Only with at least one valid target (FindTargets), so pressing it with none in range costs no cooldown. */
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	/** Cast animation. Empty: the hero's DeadlockAnimSet->AbilityMontages[CastMontageKey]. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> CastMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	FName CastMontageKey = TEXT("StackOverflow");

protected:
	/**
	 * Enemies Stack Overflow would pop: within Radius × range scale of Hero, alive, not Untouchable, with Glitched stacks
	 * (the Zerolock.DebuffStack.Glitched tag, replicated to every machine, so the owner's prediction agrees with the
	 * server) and WorldStatic line of sight from Hero. Any machine.
	 */
	void FindTargets(AZeroLockCharacter* Hero, int32 Level, float& OutRadius, TArray<AZeroLockCharacter*>& OutTargets) const;

	UPROPERTY(EditDefaultsOnly, Category = "Stack Overflow")
	FScalableFloat Radius = 1000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Stack Overflow")
	FScalableFloat BaseDamage = 20.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Stack Overflow")
	FScalableFloat DamagePerStack = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue CastCue;

	/** On each enemy popped. Radius = its stack count × 50 (notifies can scale with it). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue PopCue;

	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDrawDebug = false;
};
