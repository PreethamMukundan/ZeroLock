// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GAS/BasePassive_GameplayAbility.h"
#include "HeroKit/ZL_KitCue.h"
#include "Items/Zero_Item_data.h"
#include "ZL_Patch_Corruption.generated.h"

class AZeroLockCharacter;
class UAbilitySystemComponent;

/**
 * Glitched stacks on an enemy (one stack per application). AggregateByTarget + ClearEntireStack, every new stack restarts
 * the duration. Grants Zerolock.DebuffStack.Glitched through the spec so the HUD shows the stacks.
 */
UCLASS()
class ZEROLOCK_API UZL_GE_Patch_Glitched : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UZL_GE_Patch_Glitched();

	static int32 GetStacks(const UAbilitySystemComponent* TargetASC);
	static void Clear(UAbilitySystemComponent* TargetASC);
};

/**
 * Patch's passive, Corruption. Server only, always on (DefaultAbilities). Patch's bullet hits (StackTriggers) add a
 * Glitched stack (at most once per StackCooldownPerTarget per enemy); Patch abilities add stacks through AddGlitch.
 * Every stack added deals StackDamage spirit damage; that is all the passive does (no crash at the cap, 2026-12-06).
 * Stacks cap at MaxStacks and fade GlitchDecayTime after the last one. Stack Overflow pops them and Crashes the enemy
 * (Crash: silenced for CrashDuration, status timer, CrashedCue = a screen glitch on their own screen); no new stacks
 * while silenced.
 */
UCLASS()
class ZEROLOCK_API UZL_Patch_Corruption : public UBasePassive_GameplayAbility
{
	GENERATED_BODY()

public:
	UZL_Patch_Corruption();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/**
	 * Server: Count Glitched stacks from Hero onto Villan (capped at MaxStacks), each
	 * dealing StackDamage. Uses Hero's Corruption passive for tuning, or the class defaults if Hero doesn't have it.
	 * Returns the stacks Villan has afterwards.
	 */
	static int32 AddGlitch(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Count);

	/** Server: Villan crashes (silence for CrashDuration + CrashedCue), with Hero's passive tuning. Stack Overflow's pop. */
	static void Crash(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan);

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Corruption")
	TArray<EZL_ProcTrigger> StackTriggers;

	UPROPERTY(EditDefaultsOnly, Category = "Corruption", meta = (ClampMin = "1"))
	int32 MaxStacks = 5;

	/** Spirit damage for every stack added (0 = none). */
	UPROPERTY(EditDefaultsOnly, Category = "Corruption")
	FScalableFloat StackDamage = 5.0f;

	/** Seconds without a new stack before all of them fade. */
	UPROPERTY(EditDefaultsOnly, Category = "Corruption")
	float GlitchDecayTime = 5.0f;

	/** Seconds before a bullet can stack the same enemy again (abilities ignore it). */
	UPROPERTY(EditDefaultsOnly, Category = "Corruption")
	float StackCooldownPerTarget = 0.5f;

	/** Silence length. */
	UPROPERTY(EditDefaultsOnly, Category = "Corruption")
	FScalableFloat CrashDuration = 1.5f;

	/** On the enemy for each stack added. */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue StackCue;

	/** On the enemy for the crash (loop, Duration should match CrashDuration; a screen effect for the victim). */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue CrashedCue;

private:
	int32 AddGlitchInternal(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Count, int32 Level) const;
	void CrashInternal(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Level) const;

	/** Hero's own Corruption (instance or CDO) and its level, else the class default at level 0. */
	static const UZL_Patch_Corruption* FindPassive(AZeroLockCharacter* Hero, int32& OutLevel);
	void OnDamageDealt(AZeroLockCharacter* Villan, float Damage, EZL_ProcTrigger Trigger, const UObject* DamageSource);

	FDelegateHandle DamageDealtHandle;
	TMap<TWeakObjectPtr<AZeroLockCharacter>, double> LastStackTime;
};
