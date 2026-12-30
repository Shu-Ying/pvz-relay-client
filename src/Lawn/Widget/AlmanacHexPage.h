#pragma once

#include "../../ConstEnums.h"
#include "../System/RelayPerks.h"
#include "misc/Rect.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class LawnApp;

namespace Sexy
{
class Graphics;
class _Font;
}

class AlmanacHexPage
{
public:
	enum class Tab : uint8_t
	{
		PlayerHex = 0,
		EnemyHex = 1,
		StageVariant = 2,
	};

	enum class QualityFilter : uint8_t
	{
		All = 0,
		Silver = 1,
		Gold = 2,
		Prismatic = 3,
	};

	enum class ScopeFilter : uint8_t
	{
		All = 0,
		General = 1,
		Family = 2,
		Exclusive = 3,
	};

	struct Layout
	{
		Sexy::Rect tabs[3];
		Sexy::Rect leftWellRect;
		Sexy::Rect filterRow1Label;
		Sexy::Rect filterRow1Pills[4];
		Sexy::Rect filterRow2Label;
		Sexy::Rect filterRow2Pills[4];
		Sexy::Rect infoBanner;
		Sexy::Rect clearFilterBtn;
		Sexy::Rect gridRect;
		Sexy::Rect gridScrollTrack;
		Sexy::Rect countBarRect;
		Sexy::Rect detailOuterRect;
		Sexy::Rect detailWoodHeaderRect;
		Sexy::Rect detailParchmentRect;
		Sexy::Rect detailViewportRect;
		Sexy::Rect detailScrollTrack;
		bool showQualityRow = false;
		bool showScopeRow = false;
		bool showInfoBanner = false;
		int gridColumns = 3;
		int cardHeight = 52;
		int cardGapX = 6;
		int cardGapY = 6;
	};

	explicit AlmanacHexPage(LawnApp* theApp);
	~AlmanacHexPage();

	static bool HasPlantRelatedPerks(SeedType theSeed);
	static std::vector<std::string> FormatPerkLiveParameters(LawnApp* theApp, const RelayPerkDefinition& thePerk);
	static std::string FormatEnemyJackParams(LawnApp* theApp);

	void OpenDefault();
	void OpenForPlant(SeedType theSeed);
	void RefreshIfConfigChanged();

	Layout ComputeLayout() const;
	std::optional<SeedType> SelectedExclusivePlant() const;
	std::optional<SeedType> ReturnToPlantSeed() const { return mReturnToPlantSeed; }
	bool HasActivePlantFilter() const { return mPlantFilterSeed.has_value(); }

	void Draw(Sexy::Graphics* g, int theMouseX, int theMouseY);
	bool IsMouseOverInteractive(int x, int y) const;
	bool MouseDown(int x, int y, int theClickCount);
	bool MouseDrag(int x, int y);
	bool MouseUp(int x, int y, int theClickCount);
	bool MouseWheel(int x, int y, int theDelta);
	void LostFocus();

private:
	struct Entry
	{
		Tab tab = Tab::PlayerHex;
		const RelayPerkDefinition* perk = nullptr;
		int enemyHexIndex = -1;
		int variantIndex = -1;
		int sortOrder = 0;
		bool isMultiQuality = false;
		RelayPerkQuality quality = RelayPerkQuality::Gold;
		std::string cardTitle;
		std::string fullTitle;
		std::string subtitle;
	};

	struct DetailLine
	{
		std::string text;
		int xOffset = 0;
		int y = 0;
		int height = 0;
		bool isSectionHeader = false;
		bool isHighlight = false;
		bool inBox = false;
		bool emphasizeValue = false;
	};

	struct DetailBox
	{
		int y = 0;
		int height = 0;
	};

	LawnApp* mApp = nullptr;

	Tab mTab = Tab::PlayerHex;
	QualityFilter mQualityFilter = QualityFilter::All;
	ScopeFilter mScopeFilter = ScopeFilter::All;
	std::optional<SeedType> mPlantFilterSeed;
	std::optional<SeedType> mReturnToPlantSeed;

	std::uint64_t mCachedConfigRevision = 0;
	std::vector<Entry> mEntries;
	int mSelectedIndex = 0;

	// Left grid scroll state
	float mGridScrollY = 0.0f;
	int mGridTotalHeight = 0;
	bool mGridNeedsScrollbar = false;
	bool mDraggingGrid = false;
	bool mDraggingGridThumb = false;
	bool mGridDragMoved = false;
	int mGridDragStartY = 0;
	float mGridDragStartScroll = 0.0f;
	int mPressedEntryIndex = -1;

	// Right detail scroll state
	std::vector<DetailLine> mDetailLines;
	std::vector<DetailBox> mDetailBoxes;
	float mDetailScrollY = 0.0f;
	int mDetailTotalHeight = 0;
	bool mDetailNeedsScrollbar = false;
	bool mDraggingDetail = false;
	bool mDraggingDetailThumb = false;
	int mDetailDragStartY = 0;
	float mDetailDragStartScroll = 0.0f;

	std::string QualityDisplayName(RelayPerkQuality q) const;
	std::string DisplayPlantName(SeedType seed) const;
	void RebuildEntries(bool resetSelection);
	void RebuildDetailLayout();
	float MaxGridScroll() const;
	float MaxDetailScroll() const;
	void ClampGridScroll();
	void ClampDetailScroll();
	Sexy::Rect GridCardRect(const Layout& layout, int index) const;
	Sexy::Rect GridThumbRect(const Layout& layout) const;
	Sexy::Rect DetailThumbRect(const Layout& layout) const;
	int HitTestGridCard(const Layout& layout, int x, int y) const;
	std::string BuildPlantListText(const RelayPerkDefinition& perk) const;
};
