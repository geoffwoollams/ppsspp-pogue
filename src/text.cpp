// The text in the console's own windows (saving, messages, the keyboard), with the fonts games get
#include "Common/Data/Encoding/Utf8.h"
#include "Common/File/VFS/VFS.h"
#include "Common/Render/Text/draw_text.h"
#include "Common/Swap.h"
#include "Core/Config.h"
#include "Core/Font/PGF.h"

#include <pogue_overlay.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace pogue {

namespace {

// The fonts are 18 dots high for a size of 14.4; what PPSSPP's windows are laid out for is a quarter more than their size
constexpr float SCALE = 1.25f;
constexpr float LINE = 18 * SCALE * 1.2f, BASE = 18 * SCALE * 0.93f;

// Whether a text has letters the console's fonts don't: Arabic, Hindi, Thai, Vietnamese
bool HasOthers(std::string_view text)
{
  for (UTF8 letters(text); !letters.end();)
  {
    const uint32_t letter = letters.next();
    if ((letter >= 0x590 && letter < 0x1100) || (letter >= 0x1E00 && letter < 0x1F00) || letter == 0x1A0 || letter == 0x1A1 || letter == 0x1AF || letter == 0x1B0)
      return true;
  }
  return false;
}

// Those are drawn with the menu's fonts
class Others
{
public:
  // as large as the console's letters
  static constexpr float SIZE = 18 * SCALE;

  ~Others() { pogue_overlay_free(m_overlay); }

  // The text with one letter for each of its lines
  std::string Prepare(std::string_view text)
  {
    const std::string whole(text);
    std::string out;
    for (int tries = 0; tries < 2; ++tries)
    {
      if (!m_overlay)
      {
        PogueOverlaySettings settings;
        pogue_overlay_settings_init(&settings);
        const std::string language = g_Config.sLanguageIni.substr(0, 2);
        settings.language = language.c_str();
        settings.menu = settings.bar = false;
        m_overlay = pogue_overlay_new(&settings);
      }
      out.resize(whole.size() * 3 + 1);
      out.resize(std::min(pogue_overlay_prepare(m_overlay, whole.c_str(), 0, out.data(), out.size()), out.size() - 1));
      if (out != whole) break;
      // it has no more letters to give
      pogue_overlay_free(m_overlay);
      m_overlay = nullptr;
    }
    return out;
  }

  bool Get(uint32_t letter, PogueOverlayLetter* info, std::vector<uint8_t>* pixels)
  {
    if (!pogue_overlay_letter(m_overlay, letter, SIZE, info, nullptr, 0)) return false;
    if (!pixels) return true;
    pixels->resize(size_t(info->width) * size_t(info->height));
    return pogue_overlay_letter(m_overlay, letter, SIZE, info, pixels->data(), pixels->size());
  }

private:
  PogueOverlay* m_overlay = nullptr;
};

class Drawer : public TextDrawer
{
public:
  explicit Drawer(Draw::DrawContext* draw) : TextDrawer(draw)
  {
    // the letters first, then the characters of the language, then the others
    const std::string language = g_Config.sLanguageIni;
    m_names = {"ltn0", "jpn0", "zh_gb", "kr0"};
    if (language == "ko_KR") m_names = {"ltn0", "kr0", "jpn0", "zh_gb"};
    if (language == "zh_CN" || language == "zh_TW") m_names = {"ltn0", "zh_gb", "jpn0", "kr0"};
  }

  bool IsReady() const override { return Font(0); }

protected:
  void EnsureFont(const FontStyle&) override {}
  void ClearFonts() override {}
  bool SupportsColorEmoji() const override { return false; }

  void MeasureStringInternal(const FontStyle&, std::string_view text, float* w, float* h) override
  {
    float widest = 0;
    int lines = 0;
    const std::string others = HasOthers(text) ? m_others.Prepare(text) : std::string();
    if (!others.empty()) text = others;
    Lines(text, [&](std::string_view line) {
      widest = std::max(widest, Width(line));
      ++lines;
    });
    *w = std::ceil(widest);
    *h = std::ceil(LINE * float(lines));
  }

  bool DrawStringBitmap(const FontStyle& style, std::vector<uint8_t>& bitmap, TextStringEntry& entry, Draw::DataFormat format, std::string_view text,
      int align, bool) override
  {
    float w, h;
    MeasureStringInternal(style, text, &w, &h);
    entry.width = std::max(int(w), 1);
    entry.height = std::max(int(h), 1);
    entry.bmWidth = (entry.width + 3) & ~3;
    entry.bmHeight = (entry.height + 3) & ~3;
    if (format != Draw::DataFormat::R8_UNORM || entry.bmWidth > 4096 || entry.bmHeight > 4096)
    {
      bitmap.clear();
      return false;
    }
    bitmap.assign(size_t(entry.bmWidth) * size_t(entry.bmHeight), 0);
    const std::string others = HasOthers(text) ? m_others.Prepare(text) : std::string();
    if (!others.empty()) text = others;
    float y = BASE;
    Lines(text, [&](std::string_view line) {
      float x = 0;
      if (align & ALIGN_HCENTER) x = (w - Width(line)) / 2;
      if (align & ALIGN_RIGHT) x = w - Width(line);
      for (UTF8 letters(line); !letters.end();)
      {
        const uint32_t letter = letters.next();
        PogueOverlayLetter line;
        if (!others.empty() && m_others.Get(letter, &line, &m_pixels))
        {
          PutLine(bitmap, entry.bmWidth, entry.bmHeight, int(std::lround(x)) + line.left, int(std::lround(y)) + line.top, line.width, line.height);
          x += line.advance;
          continue;
        }
        PGFCharInfo info;
        if (!Find(int(letter), &info, &m_pixels)) continue;
        Put(bitmap, entry.bmWidth, entry.bmHeight, x + float(int(info.bitmapLeft)) * SCALE, y - float(int(info.bitmapTop)) * SCALE, int(info.bitmapWidth),
            int(info.bitmapHeight));
        x += float(info.sfp26AdvanceH) / 64 * SCALE;
      }
      y += LINE;
    });
    return true;
  }

private:
  template <typename Each>
  static void Lines(std::string_view text, const Each& each)
  {
    for (;;)
    {
      const size_t end = text.find('\n');
      each(text.substr(0, end));
      if (end == text.npos) return;
      text.remove_prefix(end + 1);
    }
  }

  // The number-th font there is, or null after the last. Each is only read once a letter isn't in those before it: they are megabytes, and
  // the game stands still meanwhile
  const PGF* Font(size_t number) const
  {
    while (m_fonts.size() <= number && m_read < m_names.size())
    {
      std::vector<uint8_t> data;
      auto font = std::make_unique<PGF>();
      if (g_VFS.ReadFileInto((std::string("flash0/font/") + m_names[m_read++] + ".pgf").c_str(), &data) && font->ReadPtr(data.data(), data.size()))
        m_fonts.push_back(std::move(font));
    }
    return number < m_fonts.size() ? m_fonts[number].get() : nullptr;
  }

  bool Find(int letter, PGFCharInfo* info, std::vector<uint8_t>* pixels) const
  {
    if (letter < ' ') return false; // no font has those
    for (int each : {letter, int('?')})
    {
      const PGF* font;
      for (size_t i = 0; (font = Font(i)); ++i)
        if (pixels ? font->GetCharPixels(each, info, pixels) : font->GetCharInfo(each, info, 0)) return true;
    }
    return false;
  }

  float Width(std::string_view line)
  {
    float width = 0;
    PGFCharInfo info;
    for (UTF8 letters(line); !letters.end();)
    {
      const uint32_t letter = letters.next();
      PogueOverlayLetter other;
      if (letter >= 0xE000 && letter < 0xF900 && m_others.Get(letter, &other, nullptr)) width += other.advance;
      else if (Find(int(letter), &info, nullptr)) width += float(info.sfp26AdvanceH) / 64 * SCALE;
    }
    return width;
  }

  // m_pixels as they are
  void PutLine(std::vector<uint8_t>& bitmap, int across, int down, int left, int top, int w, int h) const
  {
    for (int y = std::max(0, -top); y < std::min(h, down - top); ++y)
      for (int x = std::max(0, -left); x < std::min(w, across - left); ++x)
      {
        uint8_t& dot = bitmap[size_t(top + y) * size_t(across) + size_t(left + x)];
        dot = std::max(dot, m_pixels[size_t(y) * size_t(w) + size_t(x)]);
      }
  }

  // m_pixels, made larger, at a place between dots
  void Put(std::vector<uint8_t>& bitmap, int across, int down, float left, float top, int w, int h) const
  {
    if (m_pixels.size() < size_t(w) * size_t(h) || !w || !h) return;
    const auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0.0f : float(m_pixels[size_t(y) * size_t(w) + size_t(x)]) * 17; };
    for (int y = std::max(0, int(std::floor(top - 1))); y < std::min(down, int(std::ceil(top + float(h) * SCALE + 1))); ++y)
      for (int x = std::max(0, int(std::floor(left - 1))); x < std::min(across, int(std::ceil(left + float(w) * SCALE + 1))); ++x)
      {
        const float u = (float(x) + 0.5f - left) / SCALE - 0.5f, v = (float(y) + 0.5f - top) / SCALE - 0.5f;
        const int column = int(std::floor(u)), row = int(std::floor(v));
        const float a = u - float(column), b = v - float(row);
        const float value = (at(column, row) * (1 - a) + at(column + 1, row) * a) * (1 - b) + (at(column, row + 1) * (1 - a) + at(column + 1, row + 1) * a) * b;
        uint8_t& dot = bitmap[size_t(y) * size_t(across) + size_t(x)];
        dot = uint8_t(std::min(255.0f, float(dot) + value + 0.5f));
      }
  }

  std::vector<const char*> m_names; // in the order they are looked at
  mutable size_t m_read = 0;        // of them
  mutable std::vector<std::unique_ptr<PGF>> m_fonts;
  std::vector<uint8_t> m_pixels;
  Others m_others;
};

} // namespace

TextDrawer* NewTextDrawer(Draw::DrawContext* draw)
{
  return new Drawer(draw);
}

} // namespace pogue
