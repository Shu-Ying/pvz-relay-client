#pragma once

#include "LawnDialog.h"
#include "../System/RelayPerks.h"

class AugmentTestDialog final : public LawnDialog
{
public:
	explicit AugmentTestDialog(LawnApp* theApp);
	void Draw(Graphics* g) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void KeyDown(KeyCode theKey) override;

private:
	enum class Tab { Perks, Plants, Battle, Stage };
	Tab mTab = Tab::Perks;
	RelayPerkQuality mQuality = RelayPerkQuality::Silver;
	int mPage = 0;
	std::string mNotice;

	std::vector<const RelayPerkDefinition*> VisiblePerks() const;
	int ItemCount() const;
	void ChangeStack(const RelayPerkDefinition& thePerk, int theDelta);
	void SpawnZombie();
	void SpawnGravestone();
};
