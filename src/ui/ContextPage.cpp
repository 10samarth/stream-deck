#include "ContextPage.h"

#include "../actions/ActionConfig.h"
#include "../assets/icons/context_bookmark_sidebar_icon.h"
#include "../assets/icons/context_breakpoint_icon.h"
#include "../assets/icons/context_close_other_tabs_icon.h"
#include "../assets/icons/context_debug_icon.h"
#include "../assets/icons/context_find_in_page_icon.h"
#include "../assets/icons/context_louder_icon.h"
#include "../assets/icons/context_mute_icon.h"
#include "../assets/icons/context_new_chat_icon.h"
#include "../assets/icons/context_pause_icon.h"
#include "../assets/icons/context_play_icon.h"
#include "../assets/icons/context_quick_open_icon.h"
#include "../assets/icons/context_quieter_icon.h"
#include "../assets/icons/context_reopen_tab_icon.h"
#include "../assets/icons/context_search_chats_icon.h"
#include "../assets/icons/context_sidebar_icon.h"
#include "../assets/icons/context_temporary_icon.h"
#include "../assets/icons/context_terminal_icon.h"
#include "../assets/icons/context_toggle_bookmark_icon.h"

namespace {

constexpr uint16_t rgb565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xF800) |
                               ((rgb >> 5) & 0x07E0) |
                               ((rgb >> 3) & 0x001F));
}

struct Palette {
  uint16_t tile;
  uint16_t border;
  uint16_t text;
};

// Purple and orange from Firefox, blue from VS Code, and graphite from ChatGPT.
constexpr Palette FIREFOX = {
  rgb565(0x2A1537), rgb565(0x773B52), rgb565(0xFFF0E8)
};
constexpr Palette VSCODE = {
  rgb565(0x142B43), rgb565(0x24517B), rgb565(0xEAF6FF)
};
constexpr Palette CHATGPT = {
  rgb565(0x252733), rgb565(0x4B5062), rgb565(0xF7F7FC)
};
constexpr Palette LAUNCHER = {};

struct Icon {
  const uint16_t* bitmap;
  const uint8_t* mask;
  uint16_t width;
  uint16_t height;
};

// The generated assets share the launcher format, including its transparent inset.
#define CONTEXT_ICON(name) \
  {context_##name##_icon, context_##name##_icon_MASK, \
   context_##name##_icon_WIDTH, context_##name##_icon_HEIGHT}

constexpr Icon BOOKMARK_SIDEBAR = CONTEXT_ICON(bookmark_sidebar);
constexpr Icon CLOSE_OTHER_TABS = CONTEXT_ICON(close_other_tabs);
constexpr Icon REOPEN = CONTEXT_ICON(reopen_tab);
constexpr Icon TOGGLE_BOOKMARK = CONTEXT_ICON(toggle_bookmark);
constexpr Icon PLAY = CONTEXT_ICON(play);
constexpr Icon PAUSE = CONTEXT_ICON(pause);
constexpr Icon QUIETER = CONTEXT_ICON(quieter);
constexpr Icon LOUDER = CONTEXT_ICON(louder);
constexpr Icon MUTE = CONTEXT_ICON(mute);
constexpr Icon DEBUG = CONTEXT_ICON(debug);
constexpr Icon BREAKPOINT = CONTEXT_ICON(breakpoint);
constexpr Icon TERMINAL = CONTEXT_ICON(terminal);
constexpr Icon QUICK_OPEN = CONTEXT_ICON(quick_open);
constexpr Icon NEW_CHAT = CONTEXT_ICON(new_chat);
constexpr Icon TEMPORARY = CONTEXT_ICON(temporary);
constexpr Icon SIDEBAR = CONTEXT_ICON(sidebar);
constexpr Icon FIND_IN_PAGE = CONTEXT_ICON(find_in_page);
constexpr Icon SEARCH_CHATS = CONTEXT_ICON(search_chats);

#undef CONTEXT_ICON

struct Action {
  const char* label;
  Icon icon;
};

struct Layout {
  const Palette& palette;
  Action actions[ActionConfig::BUTTONS_PER_PAGE];
};

// In ContextData::Profile order. Slots match the actions in the companion.
constexpr Layout LAYOUTS[] = {
  {LAUNCHER, {}},
  {LAUNCHER, {}}, // Previous Firefox layout, no longer accepted.
  {FIREFOX,
    {{"Pause", PAUSE}, {"Mute", MUTE}, {"Volume -", QUIETER}, {"Volume +", LOUDER}}},
  {FIREFOX,
    {{"Play", PLAY}, {"Mute", MUTE}, {"Volume -", QUIETER}, {"Volume +", LOUDER}}},
  {VSCODE,
    {{"Start Debug", DEBUG}, {"Breakpoint", BREAKPOINT}, {"Terminal", TERMINAL}, {"Quick Open", QUICK_OPEN}}},
  {CHATGPT,
    {{"New Chat", NEW_CHAT}, {"Temporary", TEMPORARY}, {"Search Chats", SEARCH_CHATS}, {"Sidebar", SIDEBAR}}},
  {CHATGPT,
    {{"New Chat", NEW_CHAT}, {"Search Chats", SEARCH_CHATS},
     {"Find in Page", FIND_IN_PAGE}, {"Reopen Tab", REOPEN}}},
  {FIREFOX,
    {{"Bookmarks Sidebar", BOOKMARK_SIDEBAR}, {"Close Other Tabs", CLOSE_OTHER_TABS},
     {"Reopen Tab", REOPEN}, {"Add/Remove Bookmark", TOGGLE_BOOKMARK}}},
};
static_assert(sizeof(LAYOUTS) / sizeof(LAYOUTS[0]) ==
              static_cast<size_t>(ContextData::Profile::FIREFOX) + 1);

}  // namespace

namespace ContextPage {

void drawButton(Adafruit_GFX& surface, ContextData::Profile profile, uint8_t slot,
                const DeckButton::Bounds& bounds, bool showLabel) {
  const auto& layout = LAYOUTS[static_cast<uint8_t>(profile)];
  const auto& action = layout.actions[slot];
  const auto& palette = layout.palette;
  surface.fillRoundRect(bounds.x, bounds.y, bounds.width, bounds.height,
                        DeckButton::CORNER_RADIUS, palette.tile);
  surface.drawRoundRect(bounds.x, bounds.y, bounds.width, bounds.height,
                        DeckButton::CORNER_RADIUS, palette.border);

  const auto& icon = action.icon;
  DeckButton::drawIcon(surface, bounds, icon.bitmap, icon.mask, icon.width, icon.height, showLabel);
  if (showLabel) {
    DeckButton::drawLabel(surface, bounds, action.label, palette.text);
  }
}

}  // namespace ContextPage
