// The colours of the menu. Everything it draws is a shade between the background and the text, or sits on the highlight.
#pragma once
#include "menu.h"
#include <cstdint>

namespace theme {
struct Colours {
    uint32_t back = 0x090909, text = 0xFFFFFF, mark = 0xFFFFFF; int opacity = 95, corners = 0;   // corners: 0 round, 1 slight, 2 square
    uint32_t ink = 0;                                            // on the highlight; worked out by now()
    bool outline = false;                                        // the highlight is too close to the background to be seen on its own; worked out by now()
    bool operator==(const Colours&) const = default;
};
void init();                                                     // before the menu opens
Colours now();                                                   // ready to draw with. Menu thread, like everything here
void frame();                                                    // once before the rows' hover: ends a preview nobody asks for any more
std::wstring name();                                             // of the one in use
Items page();
double contrast(uint32_t a, uint32_t b);                         // 1 (the same) to 21
}
