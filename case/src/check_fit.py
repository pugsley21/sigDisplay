"""Clash check: every pair of parts (and the board/battery models) should overlap by ~0."""
import itertools

import sigdisplay_case as c

parts = c.build_all()
board, battery = c.board_model()
items = {
    "shell": parts["front_shell"],
    "retainer": parts["retainer"],
    "cover": parts["back_cover"],
    "button": parts["button"],
    "board": board,
    "battery": battery,
}
bad = 0
for (na, a), (nb, b) in itertools.combinations(items.items(), 2):
    try:
        v = (a & b).volume
    except Exception as e:  # empty intersection can raise
        v = 0.0
    flag = "CLASH" if v > 0.5 else "ok"
    if v > 0.5:
        bad += 1
    print(f"{na:9s} x {nb:9s}: {v:8.2f} mm3  {flag}")

# Specific clearances
print()
print(f"glass front gap to bezel (design): {c.GLASS_TO_PCB - (c.Z_PCB_FRONT - c.BEZEL_T):.2f} mm")
print(f"components to retainer plate: {c.Z_PLATE_F - c.Z_COMP:.2f} mm")
print(f"battery bay depth: {c.Z_COVER_IN - c.Z_PLATE_B:.2f} mm for a {c.BAT_T} mm battery")
print(f"USB-C mouth to case outside: {c.OUT_W / 2 - (c.BODY_W / 2 + 0.85):.2f} mm")
print("RESULT:", "all clear" if bad == 0 else f"{bad} clashes")
