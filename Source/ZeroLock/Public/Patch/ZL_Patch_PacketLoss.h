// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"
#include "GAS/ZL_BaseSurfaceTargetAbility.h"
#include "HeroKit/ZL_KitCue.h"
#include "ZL_Patch_PacketLoss.generated.h"

class UAnimMontage;

class AZeroLockCharacter;

/**
 * Patch's Packet Loss. Aim at the ground (UZL_BaseSurfaceTargetAbility, Ground mode, disc = ZoneRadius), confirm: a zone
 * there for ZoneDuration (ZoneCue, a loop at the spot). The server pulses every PulseInterval on the hero's timers, so the
 * ability ends at once. Each pulse, enemies within ZoneRadius (no line of sight) are slowed by SlowPercent until the next
 * pulse and disarmed for DisarmPerPulse (their guns drop packets: about DisarmPerPulse / PulseInterval of their shots),
 * take SpiritDamagePerPulse, and every StackEveryNPulses pulses gain a Glitched stack.
 */
UCLASS()
class ZEROLOCK_API UZL_Patch_PacketLoss : public UZL_BaseSurfaceTargetAbility
{
	GENERATED_BODY()

public:
	UZL_Patch_PacketLoss();

protected:
	/** Cast animation. Empty: the hero's DeadlockAnimSet->AbilityMontages[CastMontageKey]. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> CastMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	FName CastMontageKey = TEXT("PacketLoss");

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss")
	FScalableFloat ZoneRadius = 400.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss")
	FScalableFloat ZoneDuration = 5.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss", meta = (ClampMin = "0.1"))
	float PulseInterval = 0.5f;

	/** Seconds each pulse disarms for. 0.15 of a 0.5 s pulse = 30% of shots dropped. */
	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss")
	float DisarmPerPulse = 0.15f;

	/** 30 = 30% slower. */
	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss")
	FScalableFloat SlowPercent = 25.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss")
	FScalableFloat SpiritDamagePerPulse = 6.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Packet Loss", meta = (ClampMin = "1"))
	int32 StackEveryNPulses = 3;

	/** The zone (loop at the spot; its Duration is replaced by ZoneDuration). Radius = ZoneRadius. */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue ZoneCue;

	/** On each enemy hit by a pulse. */
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FZL_KitCue PulseCue;

	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDrawDebug = false;

	virtual float GetPreviewDiscRadius() const override;
	virtual void PlacementConfirmed(const FHitResult& Hit, const FTransform& Placement, const FGameplayAbilityTargetDataHandle& Data) override;

private:
	void Pulse(AZeroLockCharacter* Hero, const FVector& Location, int32 PulseIndex);
};
