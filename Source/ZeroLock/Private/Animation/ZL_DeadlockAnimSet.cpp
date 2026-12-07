// Copyright Preetham Mukundan (C) 2026

#include "Animation/ZL_DeadlockAnimSet.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "ZeroLock/ZeroLockCharacter.h"

UAnimMontage* UZL_DeadlockAnimSet::FindAbilityMontage(const AActor* Hero, UAnimMontage* Override, FName Key)
{
	if (Override)
	{
		return Override;
	}
	const AZeroLockCharacter* Char = Cast<AZeroLockCharacter>(Hero);
	if (!Char || !Char->DeadlockAnimSet || Key.IsNone())
	{
		return nullptr;
	}
	const TObjectPtr<UAnimMontage>* Found = Char->DeadlockAnimSet->AbilityMontages.Find(Key);
	return Found ? Found->Get() : nullptr;
}

bool UZL_DeadlockAnimSet::PlayAbilityMontage(UGameplayAbility* Ability, UAnimMontage* Override, FName Key, float Rate)
{
	UAbilitySystemComponent* ASC = Ability ? Ability->GetAbilitySystemComponentFromActorInfo() : nullptr;
	UAnimMontage* Montage = ASC ? FindAbilityMontage(Ability->GetAvatarActorFromActorInfo(), Override, Key) : nullptr;
	return Montage && ASC->PlayMontage(Ability, Ability->GetCurrentActivationInfo(), Montage, Rate) > 0.f;
}

UAnimSequence* FZLDirectionalAnims::Get(int32 Index) const
{
	switch (((Index % 8) + 8) % 8)
	{
	case 0: return N;
	case 1: return NE;
	case 2: return E;
	case 3: return SE;
	case 4: return S;
	case 5: return SW;
	case 6: return W;
	default: return NW;
	}
}

bool FZLDirectionalAnims::IsFourWay() const
{
	return N && E && S && W && !NE && !SE && !SW && !NW;
}

UAnimSequence* FZLDirectionalAnims::GetWithFallback(int32 Index) const
{
	for (int32 Offset = 0; Offset <= 4; ++Offset)
	{
		if (UAnimSequence* Seq = Get(Index + Offset))
		{
			return Seq;
		}
		if (UAnimSequence* Seq = Get(Index - Offset))
		{
			return Seq;
		}
	}
	return nullptr;
}

bool FZLDirectionalAnims::HasAny() const
{
	return N || NE || E || SE || S || SW || W || NW;
}
