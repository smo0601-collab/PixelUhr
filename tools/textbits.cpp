// Build: g++ -std=c++17 -O2 tools/textbits.cpp -o tools/textbits
// Renders UTF-8 lines from stdin with the firmware's text_layout.h.
// Output per line: "<font> <width>" then 8 rows of 0/1.
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include "../src/text_layout.h"
int main() {
  std::string line;
  while (std::getline(std::cin, line)) {
    const uint8_t font = line[0] == 'S' ? textlayout::FONT_SMALL : textlayout::FONT_LARGE;
    const std::string text = line.substr(2);
    const int w = textlayout::textWidth(text.c_str(), font);
    std::vector<std::string> rows(8, std::string(w > 0 ? w : 1, '0'));
    const int y0 = font == textlayout::FONT_SMALL ? 1 : 0;
    textlayout::drawText(text.c_str(), 0, y0, font, [&](int x, int y) {
      if (x >= 0 && x < w && y >= 0 && y < 8) rows[y][x] = '1';
    });
    printf("%d %d\n", font, w);
    for (auto &r : rows) printf("%s\n", r.c_str());
  }
}
