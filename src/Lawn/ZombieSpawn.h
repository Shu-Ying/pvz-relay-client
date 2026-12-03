#pragma once

#include "../ConstEnums.h"

struct ZombieSpawn
{
	ZombieType kind = ZOMBIE_NORMAL;
	HelmType helm = HELMTYPE_NONE;
	HelmType extraHelm = HELMTYPE_NONE;
	ShieldType shield = SHIELDTYPE_NONE;

	bool HasArmor() const
	{
		return helm != HELMTYPE_NONE || extraHelm != HELMTYPE_NONE || shield != SHIELDTYPE_NONE;
	}
};
