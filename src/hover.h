// Decides when the closed island opens. It lets the mouse through, so whatever is behind it stays clickable.
#pragma once
#include <cstdlib>
struct Hover {
  static const long long REST = 300, DRAG = 200; static const int SLOP = 3; // ms, ms, pixels
  bool grab = false; // the island takes the mouse: it is open, or something is being dragged onto it
  // down: button held now, clicked: pressed since the last step. Returns true when the island should open.
  bool step(long long now, bool inside, bool open, bool down, bool clicked, int x, int y) {
    bool enter = inside && !was; was = inside; if (!inside) { grab = blocked = drag = false; return false; }
    if (open) { grab = blocked = true; drag = false; return false; } // once closed, the mouse has to leave before resting opens it again
    if (enter) { drag = down; at = now; px = x; py = y; grab = false; return false; }
    if (drag) { if (down) { grab = now - at >= DRAG; return false; } drag = false; blocked = true; }
    grab = false; if (down || clicked) blocked = true; if (abs(x - px) > SLOP || abs(y - py) > SLOP) { px = x; py = y; at = now; }
    return !blocked && now - at >= REST;
  }
  bool faded(bool open) const { return was && !open && !drag; }
private:
  bool was = false, blocked = false, drag = false; long long at = 0; int px = 0, py = 0;
};
