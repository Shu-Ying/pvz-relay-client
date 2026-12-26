#ifndef PVZ_RELAY_LOBBY_DIALOG_H
#define PVZ_RELAY_LOBBY_DIALOG_H

#include "LawnDialog.h"
#include "RelaySlateUi.h"
#include "../System/RelayClient.h"
#include <array>
#ifdef PVZ_RELAY_ONLINE
#include "../System/RelayOnline.h"
#include "graphics/SysFont.h"
#endif

int RelayPlayerAvatarIndex(LawnApp& theApp);

class RelayLobbyDialog : public LawnDialog
{
public:
	explicit RelayLobbyDialog(LawnApp* theApp);
	~RelayLobbyDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void Update() override;
	void ButtonDepress(int theId) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseWheel(int theDelta) override;
	void KeyDown(KeyCode theKey) override;
	void KeyDown(KeyCode theKey, bool theIsRepeat) override;
	void BeginRoomConnection(bool theHost);
	void CancelRoomConnection();
	int GetSelectedAvatar() const { return mSelectedAvatar; }
#ifdef PVZ_RELAY_ONLINE
	void RefreshOnlineServers();
	std::string_view OnlineConnectionError(std::string_view theAddress) const;
	void SelectOnlineServer(const RelayOnline::Server& theServer);
	void JoinInvitation(const RelayOnline::Server& theServer, const std::string& theRoom);
	bool IsOnlineCloudSaveEnabled() const { return mOnlineCloudSaveEnabled; }
	bool IsOnlineProfileSyncEnabled() const { return mOnlineProfileSyncEnabled; }
	bool IsOnlineQqAvatarEnabled() const { return mOnlineQqAvatarEnabled; }
#endif

private:
	static constexpr int AvatarPresetCount = 5;
	static constexpr int AvatarGridCols = 5;
	static constexpr int AvatarGridRows = 2;
	static constexpr int AvatarsPerPage = AvatarGridCols * AvatarGridRows;
	void SetRoomOpen(bool theOpen);
	void SetAvatarPickerOpen(bool theOpen);
	void SelectAvatar(int theIndex);
	void DrawAvatarPicker(Graphics* g, const Rect& thePanel);
	void DrawPlayerCard(Graphics* g, const Rect& theCard, const std::string& theHeading);
	Rect AvatarConfirmRect(const Rect& thePanel) const;
	Rect AvatarCancelRect(const Rect& thePanel) const;
	Rect AvatarQqCardRect(const Rect& thePanel) const;
	Rect LobbyPlayerCardRect();
	Rect LobbyPublicTabRect();
	Rect LobbyLanTabRect();
	Rect LobbyServerPillRect();
	Rect LobbyRefreshPillRect();
	Rect RoomRowJoinRect(int theRow);
	Rect RoomRowWatchRect(int theRow);

#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	using RoomInfo = RelayClient::RoomInfo;
	using RoomListing = RelayClient::RoomListing;
	static constexpr int RoomRowCount = 4;
	static constexpr int MaxVisibleRoomRows = 5;
	static constexpr int MaxSeats = 4;
	struct LobbyLayout
	{
		int titleBottomY = 0;
		bool showStatusPill = false;
		Rect statusPill;
		std::string statusPillText;
		bool hasBanner = false;
		bool isMaintenance = false;
		bool isWarn = false;
		bool dismissible = false;
		Rect bannerBar;
		Rect bannerCloseBtn;
		std::string bannerText;
		Rect panelRect;
		Rect playerCard;
		Rect changeAvatarPill;
		Rect publicTab;
		Rect lanTab;
		Rect serverPill;
		Rect listBox;
		Rect listHeaderBar;
		int colRoomX = 0;
		int colRoomW = 0;
		int colHostX = 0;
		int colHostW = 0;
		int colInfoX = 0;
		int colInfoW = 0;
		int colActionsX = 0;
		int colActionsW = 0;
		int rowsPerPage = RoomRowCount;
		int rowHeight = 28;
		int rowGap = 3;
		int rowsStartY = 0;
		std::array<Rect, MaxVisibleRoomRows> rowRects{};
		std::array<Rect, MaxVisibleRoomRows> joinRects{};
		std::array<Rect, MaxVisibleRoomRows> watchRects{};
		Rect footerBar;
		Rect footerHint;
		bool hasPages = false;
		int totalPages = 1;
		Rect prevPageBtn;
		Rect pageIndicator;
		Rect nextPageBtn;
		Rect refreshBtn;
		Rect noticeRect;
		std::string noticeText;
		bool noticeIsError = false;
		int actionBtnY = 0;
		int actionBtnH = 0;
		int actionBtnW = 0;
		int leftBtnX = 0;
		int centerBtnX = 0;
		int rightBtnX = 0;
	};
	LobbyLayout ComputeLobbyLayout() const;
	void DrawRooms(Graphics* g, const LobbyLayout& theLayout);
	void DrawWaitingRoom(Graphics* g, const Rect& thePanel, const RoomInfo& theRoom);
	void DrawRoomSeat(Graphics* g, const RoomInfo& theRoom, const LawnStoneButton& theTile, int theSeat);
	void DrawMemberProfile(Graphics* g, const Rect& thePanel, const RelayClient::RoomMember& theMember);
	void UpdateRoomControls();
	void ChangeRoomPage(int theStep);
	void OpenRoomForm(bool theSettings);
	void JoinSelectedRoom(bool theWatch = false);
	void SelectRoomRow(int theRow);
	void SelectSeat(int theSeat);
	void ActivateRoomChoice(bool theSecond);
	const RoomInfo* WaitingRoom() const;
	const RoomListing* SelectedRoom() const;
	bool IsLeaving() const;
	void ClearSeatSelection();

	std::unique_ptr<LawnStoneButton> mJoinButton;
	std::unique_ptr<LawnStoneButton> mWatchButton;
	std::unique_ptr<LawnStoneButton> mPreviousButton;
	std::unique_ptr<LawnStoneButton> mNextButton;
	std::unique_ptr<LawnStoneButton> mProfileButton;
	std::unique_ptr<LawnStoneButton> mSeatActionButton;
	std::unique_ptr<LawnStoneButton> mOtherSeatActionButton;
	std::array<std::unique_ptr<LawnStoneButton>, RoomRowCount> mRoomRows;
	std::array<std::unique_ptr<LawnStoneButton>, MaxSeats> mSeatButtons;
	std::array<std::unique_ptr<LawnStoneButton>, MaxSeats> mCoopAvatarButtons;
	std::array<std::unique_ptr<LawnStoneButton>, 2> mObserverButtons;
	std::vector<RoomListing> mRooms;
	std::string mSelectedRoomId;
	std::string mSelectedRoomAddress;
	std::string mRoomStatus;
	uint64_t mLastDiscovery = 0;
	bool mManualRoomRefresh = false;
	uint64_t mInspectedMember = 0;
	int mRoomPage = 0;
	int mSeatCursor = 1;
	int mInspectedSeat = 0;
	bool mShowingProfile = false;
	bool mConfirmKick = false;
	bool mJoiningHost = false;
	bool mLeavingRoom = false;
	struct WaitingRoomLayout
	{
		RelaySlateUi::Box headerName;
		RelaySlateUi::Box settingsBtn;
		RelaySlateUi::Box copyInviteBtn;
		RelaySlateUi::Box avatarBtn;
		RelaySlateUi::Box infoBar;
		RelaySlateUi::Box cloudInfoBar;
		RelaySlateUi::Box copyCodeBtn;
		RelaySlateUi::Box sunflowerAuraBar;
		std::array<RelaySlateUi::Box, MaxSeats> seatCards;
		std::array<RelaySlateUi::Box, MaxSeats> seatBuildBars;
		std::array<RelaySlateUi::Box, MaxSeats> seatApply2pBtns;
		RelaySlateUi::Box splitCoopBtn;
		std::array<RelaySlateUi::Box, 2> observerCards;
		RelaySlateUi::Box missingBox;
		int seatActionY = 0;
		int promptY = 0;
		int noticeY = 0;
	};
	WaitingRoomLayout ComputeWaitingRoomLayout(const Rect& thePanel, const RoomInfo& theRoom) const;
	void DrawSeatHexTooltip(Graphics* g, const Rect& thePanel, const RoomInfo& theRoom, int theSeat) const;
	int mPinnedHexTooltipSeat = 0;
	bool mPublicUnavailable = false;
#endif

#ifdef PVZ_RELAY_ONLINE
	void OpenOnlineDialog(bool theInvitation);
	void RefreshCloudSaveStatus();
	void SetOnlineBrowsing(bool theOnline);
	void UpdateOnlineDiscovery(std::uint64_t theTime);
	void PrepareOfficialCandidates();
	bool NextOfficialCandidate();
	bool IsOnlineHealthBlocked() const;
	bool IsOnlineProtocolIncompatible() const;
	std::unique_ptr<LawnStoneButton> mServerButton;
	std::unique_ptr<LawnStoneButton> mInviteButton;
	std::unique_ptr<LawnStoneButton> mCopyInviteButton;
	std::unique_ptr<LawnStoneButton> mBrowseModeButton;
	std::unique_ptr<RelayOnline::CloudAuthQuery> mCloudAuthQuery;
	std::string mCloudAuthError;
	bool mOnlineCloudSaveEnabled = false;
	bool mOnlineProfileSyncEnabled = false;
	bool mOnlineQqAvatarEnabled = false;
	void MaybeFetchAnnouncement(std::uint64_t theTime, bool theEnterDebounce);
	std::unique_ptr<RelayOnline::AnnounceQuery> mAnnounceQuery;
	std::optional<RelayOnline::Announcement> mAnnouncement;
	std::string mDismissedAnnounceId;
	std::uint64_t mLastAnnounceFetchMs = 0;
	uint64_t mCopySaveCodeFeedbackUntil = 0;
	RelayClient::ServerStatus mServerStatus;
	std::unique_ptr<RelayOnline::Query> mStatusStream;
	uint64_t mStatusRetry = 0, mMaintenanceRecovered = 0;
	RelayOnline::Server mOnlineServer;
	std::unique_ptr<RelayOnline::Probe> mOnlineHealthProbe;
	std::vector<RelayOnline::Server> mOfficialCandidates;
	std::size_t mNextOfficialCandidate = 0;
	std::uint64_t mDirectoryVersion = 0;
	std::string mPreferredOfficial;
	std::string mOnlineHealthError;
	bool mOfficialHealthy = false;
	unsigned mRoomListFailures = 0;
	uint64_t mNextOnlineHealthCheck = 0;
	int mOnlineProtocol = 0;
	std::string mPublicError;
	bool mVersionConflict = false;
	Sexy::Rect UpdateEntryRect();
	bool mBrowseOnline = true;
#endif

	std::unique_ptr<LawnStoneButton> mRoomButton;
	std::unique_ptr<LawnStoneButton> mDirectButton;
	std::unique_ptr<LawnStoneButton> mAvatarButton;
	std::array<std::unique_ptr<LawnStoneButton>, AvatarPresetCount> mAvatarChoices;
	int mSelectedAvatar = 0;
	int mFocusedAvatar = 0;
	bool mFocusedPreferQq = true;
	int mAvatarPage = 0;
	int mAvatarCategory = 0; // 0=All, 1=Plants, 2=Zombies
	bool mRoomOpen = false;
	bool mAvatarPickerOpen = false;
};

#endif
