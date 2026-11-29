#ifndef PVZ_RELAY_LOBBY_DIALOG_H
#define PVZ_RELAY_LOBBY_DIALOG_H

#include "LawnDialog.h"
#include <array>

namespace Sexy
{
	class MemoryImage;
}

class RelayLobbyDialog : public LawnDialog
{
public:
	explicit RelayLobbyDialog(LawnApp* theApp);
	~RelayLobbyDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;
	void KeyDown(KeyCode theKey, bool theIsRepeat) override;

private:
	static constexpr int AvatarPresetCount = 5;
	void SetRoomOpen(bool theOpen);
	void SetAvatarPickerOpen(bool theOpen);
	void SelectAvatar(int theIndex);
	void DrawAvatar(Graphics* g, const Rect& theFrame, int theIndex);
	void DrawAvatarPicker(Graphics* g, const Rect& thePanel);
	void DrawPlayerCard(Graphics* g, const Rect& theCard, const std::string& theHeading);

	std::unique_ptr<LawnStoneButton> mRoomButton;
	std::unique_ptr<LawnStoneButton> mDirectButton;
	std::unique_ptr<LawnStoneButton> mAvatarButton;
	std::array<std::unique_ptr<LawnStoneButton>, AvatarPresetCount> mAvatarChoices;
	std::array<std::unique_ptr<MemoryImage>, AvatarPresetCount> mAvatarImages;
	std::array<Rect, AvatarPresetCount> mAvatarSources;
	std::string mAvatarSetting;
	int mSelectedAvatar = 0;
	int mFocusedAvatar = 0;
	bool mRoomOpen = false;
	bool mAvatarPickerOpen = false;
};

#endif
