// Modern mode: the messages for what Link earns with the Master Sword: the secret gem
// (src/secret_gem.c) and the horse (src/horse.c). Each shows once per save slot, in the
// game's own text box. The text is ours: Text_LoadCharacterBuffer takes it from here for a
// message index from kEarnedText_Base on. The slot's file keeps what Link was told
// (earned_told), so a save from before this code gets each message once too.
#include <string.h>
#include "features.h"
#include "modern.h"
#include "modern_slot.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "messaging.h"
#include "sprite.h"
#include "player.h"

enum {
  kEarnedText_Width = 164,  // pixels in a line; the game's own lines go up to 168
  kEarnedText_Lines = 3,    // the box shows this many lines
  kEarned_SoundGem = 0x1b,    // the chime of a solved puzzle
  kEarned_SoundHorse = 0x0f,  // the fanfare of an item
  // Letters of the dialogue font. These are the same in every language of the game.
  kLetter_Dots = 67,
  kLetter_Space = 89,
  kLetter_A = 91,  // the A button
};

// The texts, in pages of three lines, as the box shows them. A line break starts a line, and
// '|' waits for a button and starts a line. A line that is too long wraps at a space. '@' is
// the player's name, '%' the horse's name, '~' the three dots and '^' the A button. Other
// letters: A to Z, a to z, 0 to 9 and ! ? - . , '
static const char *const kEarned_Texts[] = {
  // The secret gem
  "The light of the Master\nSword wakes a gem beside\nyour magic meter~|"
  "You got the Gem of Secrets!\nIt beats like a heart when\na hidden secret is near.|"
  "The closer you are, the\nfaster it beats.\nFollow it, @!",
  // The horse
  "Hoofbeats~ A white horse\ncomes out of the wild to the\nbearer of the Master Sword!|"
  "This is %. From now\non she will carry you across\nthe land, @.|"
  "To call her, hold R and\nchoose her tile. Face her\nand press ^ to ride.",
};

static bool g_earned_messages = true;

void Earned_SetMessages(bool on) {
  g_earned_messages = on;
}

// ---- The text

static int EarnedText_Letter(char c) {
  if (c >= 'A' && c <= 'Z')
    return c - 'A';
  if (c >= 'a' && c <= 'z')
    return c - 'a' + 26;
  if (c >= '0' && c <= '9')
    return c - '0' + 52;
  switch (c) {
  case '!': return 62;
  case '?': return 63;
  case '-': return 64;
  case '.': return 65;
  case ',': return 66;
  case '~': return kLetter_Dots;
  case '\'': return 81;
  case '^': return kLetter_A;
  }
  return kLetter_Space;
}

// The byte of a text command in the language of the game's dialogue (Text_DecodeCmd in
// messaging.c): the next line (|line| counts from 0) and the wait for a button.
static uint8 EarnedText_LineCmd(int line) {
  bool eu = (g_zenv.dialogue_flags & 1) != 0;
  if (line == 1)
    return eu ? 0x83 : 0x75;
  if (line == 2)
    return eu ? 0x84 : 0x76;
  return eu ? 0x80 : 0x73;  // the lines scroll up by one
}

static uint8 EarnedText_WaitCmd(void) {
  return (g_zenv.dialogue_flags & 1) ? 0x81 : 0x7e;
}

typedef struct EarnedWriter {
  uint8 *dst;
  const uint8 *widths;
  int line;   // the line that the text is on, from 0
  int shown;  // lines since the last wait
  int x;      // pixels used in the line
} EarnedWriter;

static void EarnedText_NewLine(EarnedWriter *w, bool wait) {
  if (wait || w->shown == kEarnedText_Lines) {
    *w->dst++ = EarnedText_WaitCmd();
    w->shown = 0;
  }
  *w->dst++ = EarnedText_LineCmd(++w->line);
  w->shown++;
  w->x = 0;
}

static void EarnedText_Word(EarnedWriter *w, const uint8 *word, int n) {
  int width = 0;
  for (int i = 0; i < n; i++)
    width += w->widths[word[i]];
  if (w->x != 0) {
    if (w->x + w->widths[kLetter_Space] + width > kEarnedText_Width) {
      EarnedText_NewLine(w, false);
    } else {
      *w->dst++ = kLetter_Space;
      w->x += w->widths[kLetter_Space];
    }
  }
  memcpy(w->dst, word, n);
  w->dst += n;
  w->x += width;
}

bool EarnedText_Load(uint16 index, uint8 *dst) {
  if (index < kEarnedText_Base)
    return false;
  int which = index - kEarnedText_Base;
  const char *s = which < (int)countof(kEarned_Texts) ? kEarned_Texts[which] : "";
  EarnedWriter w = { dst, FindIndexInMemblk(g_zenv.dialogue_font_blk, 1).ptr, 0, 1, 0 };
  uint8 word[48];
  int n = 0;
  for (;; s++) {
    char c = *s;
    if (c == ' ' || c == '\n' || c == '|' || c == 0) {
      if (n != 0)
        EarnedText_Word(&w, word, n);
      n = 0;
      if (c == 0)
        break;
      if (c != ' ')
        EarnedText_NewLine(&w, c == '|');
    } else if (c == '@') {
      n = (int)(Text_WritePlayerName(word + n) - word);
    } else if (c == '%') {
      for (const char *name = Horse_Name(); *name && n < (int)sizeof(word) - 8; name++)
        word[n++] = EarnedText_Letter(*name);
    } else if (n < (int)sizeof(word) - 8) {
      word[n++] = EarnedText_Letter(c);
    }
  }
  *w.dst = 0x7f;  // the end of a message, in every language
  return true;
}

// ---- When a message shows

// Link stands in play with nothing else going on, so a text box can open. Module 11 is the
// overworld's special areas: the Master Sword's grove is one.
static bool Earned_CanTell(void) {
  return (main_module_index == 7 || main_module_index == 9 || main_module_index == 11) &&
         submodule_index == 0 &&
         link_player_handler_state == kPlayerState_Ground && !Sprite_CheckIfLinkIsBusy() &&
         !flag_is_link_immobilized && !link_incapacitated_timer && !link_receiveitem_index &&
         !flag_unk1 && !ItemBar_IsOpen();
}

bool Earned_Told(int what) {
  return !g_earned_messages || (ModernSlot_Data()->earned_told & what) != 0;
}

bool Earned_Tell(int what) {
  if (Earned_Told(what) || !Earned_CanTell())
    return false;
  ModernSlot_Data()->earned_told |= what;
  Sprite_ShowMessageUnconditional(kEarnedText_Base + (what == kEarned_Horse));
  sound_effect_2 = what == kEarned_Horse ? kEarned_SoundHorse : kEarned_SoundGem;
  return true;
}

// The gem's message. The horse's message is hers to start: she comes first (src/horse.c).
void Earned_AfterFrame(void) {
  if (SecretGem_Earned())
    Earned_Tell(kEarned_Gem);
}
