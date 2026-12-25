#pragma once

#include "LawnDialog.h"
#include "../System/RelayPerks.h"

class AugmentTestDialog final : public LawnDialog
{
public:
	explicit AugmentTestDialog(LawnApp* theApp);
	static std::vector<const RelayPerkDefinition*> VisiblePerksForQuality(RelayPerkQuality theQuality);
	void Draw(Graphics* g) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseUp(int x, int y, int theClickCount) override;
	void MouseDrag(int x, int y) override;
	void MouseWheel(int theDelta) override;
	void LostFocus() override;
	void KeyDown(KeyCode theKey) override;

private:
	enum class Tab { Perks, Plants, Battle, Stage, Draft, Enemy };
	enum class EnemySub { EnemyHex, Corruption, ModesAndFinish };
	enum class StageDrag { None, PendingClick, List, Scrollbar };
	Tab mTab = Tab::Perks;
	EnemySub mEnemySub = EnemySub::EnemyHex;
	RelayPerkQuality mQuality = RelayPerkQuality::Silver;
	int mPage = 0;
	int mStageScroll = 0;
	StageDrag mStageDrag = StageDrag::None;
	Point mStageDragStart;
	int mStageDragStartScroll = 0;
	std::string mNotice;

	void SetStageScroll(int theScroll);
	std::vector<const RelayPerkDefinition*> VisiblePerks() const;
	int ItemCount() const;
	void ChangeStack(const RelayPerkDefinition& thePerk, int theDelta);
	void SpawnZombie();
	void SpawnGravestone();
};
