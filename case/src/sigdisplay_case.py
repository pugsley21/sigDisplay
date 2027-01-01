"""
sigDisplay case for the Guition JC4827W543C (4.3" ESP32-S3 touch display)

Tool-free assembly, room for a single-cell LiPo behind the board.
Parametric: change the values in the PARAMETERS section and run
    python3 sigdisplay_case.py
to regenerate the STL and STEP files in ../stl and ../step.

Coordinate system (all parts are modelled in place, then laid flat for printing):
  X, Y  as seen from the BACK of the board (same view as the Guition dimension drawing:
        SW1 / BAT / Speak along the top edge, microSD along the bottom edge, USB-C on the right)
  Z     0 at the front face of the case, increasing towards the back

Parts
  front_shell   bezel and walls, board locates on 4 posts with pins through the mounting holes
  retainer      snaps into the shell, presses the board onto the posts, carries the battery
  back_cover    slides in along grooves, clicks shut with a finger-lift latch
  button        plunger for the SW1 battery on/off switch
  stand         desk stand, holds the case at 15 degrees, either way up
  fit_test      just the bezel and posts, a quick print to check the fit before the full shell
"""

import math
import os

from build123d import (
    Cone,
    Align,
    Axis,
    Box,
    Cylinder,
    FontStyle,
    Location,
    Plane,
    Polygon,
    Pos,
    Rectangle,
    RectangleRounded,
    Rot,
    Text,
    export_step,
    export_stl,
    extrude,
)

# =====================================================================================
# PARAMETERS
# =====================================================================================

# ---- Board (Guition JC4827W543, from the manufacturer's dimension drawing) ----------
BODY_W, BODY_H = 105.5, 70.2      # PCB body without the corner ears
HOLE_DX, HOLE_DY = 112.6, 62.1    # mounting hole centres
HOLE_D = 3.2                      # mounting hole diameter
EAR_R = 3.7                       # ear end radius around each hole (120 - 112.6) / 2
GLASS_W, GLASS_H = 106.0, 67.8    # cover glass, measured from the front view
ACTIVE_W, ACTIVE_H = 95.04, 53.86 # visible picture area
ACTIVE_Y = 1.3                    # picture centre sits this far towards the top edge
PCB_T = 1.6

# Distance from the front of the cover glass to the front of the PCB (at the ears).
# MEASURE THIS with calipers if you can and set it to your value + 0.2.
# Too large leaves a small gap between the glass and the bezel; too small and the
# board will not sit down on its posts. Print fit_test.stl first to check.
GLASS_TO_PCB = 6.0

COMP_H = 4.2                      # tallest part on the back of the board (USB-C, connectors)

# Feature positions on the board (back view, mm from board centre)
USB_Y = 5.3                       # USB-C centre, right edge
SW1_X = -22.4                     # battery on/off switch, top edge (pressed from the edge)
BAT_X = 42.4                      # battery connector P6, top edge
TF_X = -17.7                      # microSD slot, bottom edge
ANTENNA_X0 = -52.75               # ESP32 antenna region (keep the battery clear of it)
ANTENNA_X1 = -40.0

# ---- Case ---------------------------------------------------------------------------
WALL = 2.2
BEZEL_T = 1.8                     # front lip thickness
WINDOW_MARGIN = 0.8               # window opening beyond the visible picture, each side
SIDE_CLEAR = 0.6                  # board ears to side walls
TOP_CHANNEL = 8.0                 # space above the top edge for the battery plug and SW1
BOTTOM_CLEAR = 2.2                # space below the bottom edge (microSD card sticks out ~1.2)
CORNER_R = 5.0
POST_D = 5.0
PIN_D = 2.6          # 0.3 mm play each side in the 3.2 mm holes
PIN_CHAMFER = 0.5    # tapered tip: prints cleaner and leads the board onto the pins
PIN_L = 1.2

# ---- Battery ------------------------------------------------------------------------
# Default bay fits pouch cells up to 92 x 62 x 9.5 mm (for example 906090 or 805080 sizes)
BAT_L, BAT_W, BAT_T = 92.0, 62.0, 11.0
BAT_GAP = 0.8                     # extra depth for a foam pad / tolerance

# ---- Retainer and cover ---------------------------------------------------------------
PLATE_GAP = 0.8                   # board components to retainer plate
PLATE_T = 1.6
COVER_T = 2.0
COVER_GROOVE = 1.0                # how far the cover slides into the walls
FIT = 0.25                        # sliding clearance per side

HOOK_Y = 18.0                     # retainer snap hooks at y = +/- this, on both side walls
HOOK_W = 6.0
HOOK_T = 1.6
HOOK_L = 6.5
HOOK_BUMP = 0.9

STAND_TILT = 15.0                 # degrees back from vertical

# =====================================================================================
# DERIVED DIMENSIONS
# =====================================================================================

Z_PCB_FRONT = BEZEL_T + GLASS_TO_PCB
Z_PCB_BACK = Z_PCB_FRONT + PCB_T
Z_COMP = Z_PCB_BACK + COMP_H
Z_PLATE_F = Z_COMP + PLATE_GAP
Z_PLATE_B = Z_PLATE_F + PLATE_T
Z_COVER_IN = Z_PLATE_B + BAT_T + BAT_GAP
Z_COVER_OUT = Z_COVER_IN + COVER_T
Z_TOTAL = Z_COVER_OUT + FIT + 1.2          # wall lip behind the cover

HOLES = [(sx * HOLE_DX / 2, sy * HOLE_DY / 2) for sx in (-1, 1) for sy in (-1, 1)]

IN_X = HOLE_DX / 2 + EAR_R + SIDE_CLEAR    # inner half width
IN_TOP = BODY_H / 2 + TOP_CHANNEL
IN_BOT = -BODY_H / 2 - BOTTOM_CLEAR
IN_W, IN_H = 2 * IN_X, IN_TOP - IN_BOT
IN_YC = (IN_TOP + IN_BOT) / 2

OUT_W, OUT_H = IN_W + 2 * WALL, IN_H + 2 * WALL
OUT_YC = IN_YC
OUT_TOP, OUT_BOT = IN_TOP + WALL, IN_BOT - WALL

USB_Z = Z_PCB_BACK + 1.6                   # USB-C receptacle centre behind the PCB
SW1_Z = Z_PCB_BACK + 1.75                  # side-push switch actuator centre


def rrect_prism(w, h, r, z0, depth, cx=0.0, cy=0.0):
    """Rounded-rectangle prism from z0 to z0 + depth."""
    return Pos(cx, cy, z0) * extrude(RectangleRounded(w, h, r), depth)


def box(x0, x1, y0, y1, z0, z1):
    """Axis-aligned box from corner coordinates."""
    return Pos((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2) * Box(x1 - x0, y1 - y0, z1 - z0)


# =====================================================================================
# FRONT SHELL
# =====================================================================================

def front_shell():
    shell = rrect_prism(OUT_W, OUT_H, CORNER_R, 0, Z_TOTAL, cy=OUT_YC)
    shell -= rrect_prism(IN_W, IN_H, CORNER_R - WALL, BEZEL_T, Z_TOTAL, cy=IN_YC)

    # Window: chamfered 45 degrees towards the viewer, which also prints cleanly face down
    win_w = ACTIVE_W + 2 * WINDOW_MARGIN
    win_h = ACTIVE_H + 2 * WINDOW_MARGIN
    window = extrude(
        Rectangle(win_w + 2 * BEZEL_T, win_h + 2 * BEZEL_T), BEZEL_T + 0.01, taper=45
    )
    shell -= Pos(0, ACTIVE_Y, -0.005) * window

    # Posts at the four ears, with locating pins through the mounting holes
    for x, y in HOLES:
        shell += Pos(x, y, BEZEL_T) * Cylinder(
            POST_D / 2, Z_PCB_FRONT - BEZEL_T, align=(Align.CENTER, Align.CENTER, Align.MIN)
        )
        pin = Pos(x, y, Z_PCB_FRONT) * Cylinder(
            PIN_D / 2, PIN_L - PIN_CHAMFER, align=(Align.CENTER, Align.CENTER, Align.MIN)
        )
        pin += Pos(x, y, Z_PCB_FRONT + PIN_L - PIN_CHAMFER) * Cone(
            PIN_D / 2, PIN_D / 2 - PIN_CHAMFER, PIN_CHAMFER, align=(Align.CENTER, Align.CENTER, Align.MIN)
        )
        shell += pin

    # USB-C opening (right wall, back view): room for the plug's overmould
    shell -= box(IN_X - 1, IN_X + WALL + 1, USB_Y - 6.6, USB_Y + 6.6, USB_Z - 3.8, USB_Z + 3.8)

    # SW1 button hole (top wall), square to match the printed plunger
    shell -= box(SW1_X - 2.2, SW1_X + 2.2, IN_TOP - 1, OUT_TOP + 1, SW1_Z - 2.2, SW1_Z + 2.2)

    # Grooves for the retainer's snap hooks (left and right walls)
    g_z0 = Z_PLATE_F - HOOK_L - 0.2
    g_z1 = Z_PLATE_F - HOOK_L + 1.6
    for sx in (-1, 1):
        for sy in (-1, 1):
            x_in, x_out = sorted((sx * IN_X, sx * (IN_X + 1.0)))
            shell -= box(x_in - 0.01 * sx, x_out, sy * HOOK_Y - HOOK_W / 2 - 0.5,
                         sy * HOOK_Y + HOOK_W / 2 + 0.5, g_z0, g_z1)

    # Back cover grooves: left, right and top walls. The bottom wall is cut down so the
    # cover slides in from the bottom.
    c_z0, c_z1 = Z_COVER_IN - FIT, Z_COVER_OUT + FIT
    shell -= box(-IN_X - COVER_GROOVE, IN_X + COVER_GROOVE, IN_BOT - 0.5,
                 IN_TOP + COVER_GROOVE, c_z0, c_z1)
    shell -= box(-IN_X - COVER_GROOVE, IN_X + COVER_GROOVE, OUT_BOT - 1, IN_BOT + 0.5,
                 c_z0, Z_TOTAL + 1)

    # Vents: top wall (charger chip side) and bottom wall
    for x in (2, 9, 16, 30, 37, 44):
        shell -= box(x - 1.5, x + 1.5, IN_TOP - 1, OUT_TOP + 1, Z_PLATE_B + 1, Z_COVER_IN - 1.5)
    for x in (-40, -33, 10, 17, 24, 31, 38):
        shell -= box(x - 1.5, x + 1.5, OUT_BOT - 1, IN_BOT + 1, Z_PLATE_B + 1, Z_COVER_IN - 2)

    return shell


# =====================================================================================
# RETAINER (board clamp + battery tray)
# =====================================================================================

def hook(sx, sy):
    """Snap hook on the retainer's front face. Leading face ramped, retaining face square."""
    x_wall = sx * (IN_X - 0.4)                  # outer face of the arm
    x_arm_in = x_wall - sx * HOOK_T
    z_tip = Z_PLATE_F - HOOK_L
    arm = box(min(x_wall, x_arm_in), max(x_wall, x_arm_in), sy * HOOK_Y - HOOK_W / 2,
              sy * HOOK_Y + HOOK_W / 2, z_tip, Z_PLATE_F + 0.01)
    # Bump: triangle in the X-Z plane, extruded along Y
    bump_pts = [
        (x_wall, z_tip),                        # leading edge (flush)
        (x_wall + sx * HOOK_BUMP, z_tip + 1.0), # ramps out
        (x_wall + sx * HOOK_BUMP, z_tip + 1.4), # flat
        (x_wall, z_tip + 1.4),                  # square retaining face
    ]
    # The extrude direction depends on the profile's winding (it flips between the left
    # and right sides), so place the bump by its bounding box
    bump = extrude(Plane.XZ * Polygon(*bump_pts, align=None), HOOK_W)
    bump = Pos(0, sy * HOOK_Y - HOOK_W / 2 - bump.bounding_box().min.Y, 0) * bump
    return arm + bump


def retainer():
    y0 = IN_BOT + 0.5
    y1 = BODY_H / 2 + 0.6           # stops at the board's top edge: the top channel stays open
    # Rounded corners to match the shell's inner corners
    plate = rrect_prism(2 * (IN_X - 0.5), y1 - y0, CORNER_R - WALL - 0.4, Z_PLATE_F, PLATE_T,
                        cy=(y0 + y1) / 2)

    # Legs pressing the four ears onto the shell posts
    for x, y in HOLES:
        leg = Pos(x, y, Z_PCB_BACK) * Cylinder(
            POST_D / 2, Z_PLATE_F - Z_PCB_BACK + 0.01, align=(Align.CENTER, Align.CENTER, Align.MIN)
        )
        leg -= Pos(x, y, Z_PCB_BACK - 0.01) * Cylinder(
            1.7, 1.0, align=(Align.CENTER, Align.CENTER, Align.MIN)
        )
        plate += leg

    for sx in (-1, 1):
        for sy in (-1, 1):
            plate += hook(sx, sy)

    # Window over the ESP32 antenna (no plastic or battery right behind it) doubles as a
    # finger hole for lifting the retainer out
    plate -= box(ANTENNA_X0 - 4, ANTENNA_X1, -2, 26, Z_PLATE_F - 1, Z_PLATE_B + 1)
    # Notch over the P6 battery socket, open at the top edge, for the plug and its lead
    plate -= box(BAT_X - 7.0, BAT_X + 7.0, BODY_H / 2 - 10.0, BODY_H / 2 + 5.0, Z_PLATE_F - 1, Z_PLATE_B + 1)

    # Battery locating ribs on the back face, pushed right (away from the antenna)
    bx1 = IN_X - 1.5
    bx0 = bx1 - (BAT_L + 1.0)
    by0, by1 = -(BAT_W + 1.0) / 2, (BAT_W + 1.0) / 2
    rib_h, rib_t = 2.0, 1.2
    zr0, zr1 = Z_PLATE_B - 0.01, Z_PLATE_B + rib_h
    ribs = (
        box(bx0 - rib_t, bx0, by0 + 8, by1 - 8, zr0, zr1)            # left end
        + box(bx1, bx1 + rib_t, by0 + 8, by1 - 8, zr0, zr1)          # right end
        + box(bx0 + 6, bx0 + 30, by0 - rib_t, by0, zr0, zr1)         # bottom, two pieces
        + box(bx1 - 30, bx1 - 6, by0 - rib_t, by0, zr0, zr1)
        + box(bx0 + 6, bx0 + 24, by1, by1 + rib_t, zr0, zr1)         # top, gap for the lead
    )
    # Ribs left off: they stopped the plate printing flat on its back face, and the back
    # cover's own ribs already hold the battery in place
    del ribs

    # Ventilation slots under the battery bay's middle
    for x in range(-24, 45, 9):
        plate -= box(x - 1.5, x + 1.5, -14, 14, Z_PLATE_F - 1, Z_PLATE_B + 1)
    return plate


# =====================================================================================
# BACK COVER (slides in from the bottom, finger-lift latch)
# =====================================================================================

TONGUE_W, TONGUE_L, SLOT = 14.0, 18.0, 1.2


def back_cover():
    x_half = IN_X + COVER_GROOVE - FIT
    y_top = IN_TOP + COVER_GROOVE - FIT
    y_bot = OUT_BOT
    cover = box(-x_half, x_half, y_bot, y_top, Z_COVER_IN, Z_COVER_OUT)

    # Latch tongue at the bottom edge: two slots leave a tongue that is joined to the
    # cover at its top end and free at the bottom edge, so it can flex outwards
    tx = TONGUE_W / 2
    root_y = y_bot + TONGUE_L
    cover -= box(-tx - SLOT, -tx, y_bot - 1, root_y, Z_COVER_IN - 1, Z_COVER_OUT + 1)
    cover -= box(tx, tx + SLOT, y_bot - 1, root_y, Z_COVER_IN - 1, Z_COVER_OUT + 1)

    # Catch: sits just inside the bottom wall when the cover is home. Square face towards
    # the wall (holds it shut), ramp on the leading side so it rides over while sliding in.
    catch_y0 = IN_BOT + 0.15
    pts = [(catch_y0, Z_COVER_IN), (catch_y0, Z_COVER_IN - 1.0),
           (catch_y0 + 1.2, Z_COVER_IN - 1.0), (catch_y0 + 3.2, Z_COVER_IN + 0.01)]
    catch = extrude(Plane.YZ * Polygon(*pts, align=None), TONGUE_W - 1.0)
    bb = catch.bounding_box()
    catch = Pos(-(TONGUE_W - 1.0) / 2 - bb.min.X, 0, 0) * catch   # centre it on the tongue
    cover += catch

    # Thin the tongue from the inside between the catch and its root so it flexes easily.
    # Inside face only: the outside stays flat for printing face down.
    cover -= box(-tx, tx, catch_y0 + 4.0, root_y - 1.0, Z_COVER_IN - 0.01, Z_COVER_IN + 0.8)

    # Grip ridges on the tongue end (outside)
    for i in range(3):
        y = y_bot + 1.0 + i * 1.2
        cover -= box(-tx + 1.5, tx - 1.5, y, y + 0.5, Z_COVER_OUT - 0.4, Z_COVER_OUT + 1)

    # Vents along the top, behind the charger chip
    for x in range(-50, 51, 7):
        cover -= box(x - 1.5, x + 1.5, BODY_H / 2 - 1, IN_TOP - 2, Z_COVER_IN - 1, Z_COVER_OUT + 1)

    # Battery locating ribs on the inside, matching the retainer's
    bx1 = IN_X - 1.5
    bx0 = bx1 - (BAT_L + 1.0)
    by0, by1 = -(BAT_W + 1.0) / 2, (BAT_W + 1.0) / 2
    zr0, zr1 = Z_COVER_IN - 1.5, Z_COVER_IN + 0.01
    cover += box(bx0 - 1.2, bx0, by0 + 8, by1 - 8, zr0, zr1)
    cover += box(bx1, bx1 + 1.2, by0 + 8, by1 - 8, zr0, zr1)
    cover += box(bx0 + 6, bx1 - 6, by1, by1 + 1.2, zr0, zr1)

    # Name, engraved on the outside (reads correctly from behind)
    label = Pos(0, 4, Z_COVER_OUT - 0.6) * extrude(
        Text("sigDisplay", font_size=9, font_style=FontStyle.BOLD), 0.7
    )
    cover -= label
    return cover


# =====================================================================================
# SW1 BUTTON (square plunger, prints on its side)
# =====================================================================================

def button():
    # Cap, flange and stem share one flat face (z min), so it prints flat with no supports.
    # The flange stops it falling out; the switch stops it falling in.
    cap_out = OUT_TOP + 1.0          # protrudes 1 mm
    flange_t = 1.5
    stem_end = BODY_H / 2 + 0.45     # small gap to the switch actuator
    z0 = SW1_Z - 1.9
    # Cap runs down into the flange so the two are one piece
    cap = box(SW1_X - 1.9, SW1_X + 1.9, IN_TOP - flange_t, cap_out, z0, SW1_Z + 1.9)
    flange = box(SW1_X - 4.0, SW1_X + 4.0, IN_TOP - flange_t, IN_TOP - 0.15, z0, SW1_Z + 3.7)
    stem = box(SW1_X - 1.5, SW1_X + 1.5, stem_end, IN_TOP - flange_t + 0.01, z0, SW1_Z + 1.1)
    return cap + flange + stem


# =====================================================================================
# STAND (two cradles joined at the back; works with the case either way up)
# =====================================================================================

def stand(tilt=STAND_TILT, base_d=62.0):
    depth = Z_TOTAL + 0.8            # slot width (case thickness + clearance)
    t = math.radians(tilt)
    lip, back_h, floor_t = 7.0, 30.0, 3.0
    foot_w = 16.0

    def cradle_profile():
        # Profile in the (Y = front-to-back, Z = up) plane, slot tilted back by STAND_TILT
        c, s = math.cos(t), math.sin(t)

        z0 = floor_t + 1.5 + depth * s   # lift the tilted slot so its low corner clears the base

        def tp(u, v):  # u across the slot (front to back), v along the case (up)
            return (12 + u * c + v * s, z0 + (-u * s + v * c))

        pts = [
            (0, 0), (base_d, 0), (base_d, floor_t),
            tp(depth + 3.0, back_h), tp(depth, back_h), tp(depth, 0), tp(0, 0),
            tp(0, lip), tp(-3.0, lip), tp(-3.0, 0),
            (tp(-3.0, 0)[0], floor_t),   # front face parallel to the slot, then straight down
            (0, floor_t),
        ]
        return Polygon(*pts, align=None)

    parts = None
    for x in (-48.0, 48.0):
        foot = extrude(Plane.YZ.offset(x - foot_w / 2) * cradle_profile(), foot_w)
        parts = foot if parts is None else parts + foot
    # Back rail joining the two cradles, plus a front rail (leaves the middle of the slot
    # open so the SW1 button and battery lead are never blocked)
    parts += box(-56, 56, base_d - 14, base_d, 0, floor_t)
    parts += box(-56, 56, 0, 8, 0, floor_t)
    return parts


# =====================================================================================
# BOARD (reference model for the fit check, not printed)
# =====================================================================================

def board_model():
    pcb = box(-BODY_W / 2, BODY_W / 2, -BODY_H / 2, BODY_H / 2, Z_PCB_FRONT, Z_PCB_BACK)
    for x, y in HOLES:
        ear = Pos(x, y, Z_PCB_FRONT) * Cylinder(EAR_R, PCB_T, align=(Align.CENTER, Align.CENTER, Align.MIN))
        bridge = box(min(x, math.copysign(BODY_W / 2 - 1, x)), max(x, math.copysign(BODY_W / 2 - 1, x)),
                     y - EAR_R, y + EAR_R, Z_PCB_FRONT, Z_PCB_BACK)
        pcb += ear + bridge
        pcb -= Pos(x, y, Z_PCB_FRONT - 0.1) * Cylinder(HOLE_D / 2, PCB_T + 0.2,
                                                        align=(Align.CENTER, Align.CENTER, Align.MIN))
    glass_z0 = Z_PCB_FRONT - GLASS_TO_PCB + 0.2     # assumes the real stack is 0.2 thinner
    lcd = box(-GLASS_W / 2, GLASS_W / 2, -GLASS_H / 2, GLASS_H / 2, glass_z0, Z_PCB_FRONT)
    comps = box(-BODY_W / 2 + 3, BODY_W / 2 - 3, -BODY_H / 2 + 3, BODY_H / 2 - 3,
                Z_PCB_BACK, Z_COMP - 0.2)
    usb = box(BODY_W / 2 - 7.3, BODY_W / 2 + 0.85, USB_Y - 4.5, USB_Y + 4.5, Z_PCB_BACK, Z_PCB_BACK + 3.26)
    sw1 = box(SW1_X - 3, SW1_X + 3, BODY_H / 2 - 3.5, BODY_H / 2 + 0.3, Z_PCB_BACK, Z_PCB_BACK + 3.5)
    tf = box(TF_X - 7.8, TF_X + 7.8, -BODY_H / 2 - 1.2, -BODY_H / 2 + 14, Z_PCB_BACK, Z_PCB_BACK + 1.9)
    battery = box(IN_X - 1.5 - 0.5 - BAT_L, IN_X - 2.0, -BAT_W / 2, BAT_W / 2,
                  Z_PLATE_B + 0.3, Z_PLATE_B + 0.3 + BAT_T)
    return pcb + lcd + comps + usb + sw1 + tf, battery


# =====================================================================================
# EXPORT
# =====================================================================================

def print_orientation(part, name):
    """Lay each part flat for printing."""
    if name == "front_shell" or name == "fit_test":
        return part                                         # bezel on the bed
    if name == "retainer":
        return Rot(180, 0, 0) * part                        # flat back face on the bed
    if name == "back_cover":
        return Rot(180, 0, 0) * part                        # outer face on the bed
    return part                                             # button and stand: as modelled


def build_all():
    shell = front_shell()
    fit = shell & box(-OUT_W, OUT_W, -OUT_H, OUT_H, -1, Z_PCB_FRONT + PIN_L + 0.5)
    return {
        "front_shell": shell,
        "retainer": retainer(),
        "back_cover": back_cover(),
        "button": button(),
        "stand_30": stand(30.0, 72.0),
        "stand_35": stand(35.0, 75.0),
        "stand": stand(),
        "fit_test": fit,
    }


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    out_stl = os.path.join(here, "..", "stl")
    out_step = os.path.join(here, "..", "step")
    os.makedirs(out_stl, exist_ok=True)
    os.makedirs(out_step, exist_ok=True)
    parts = build_all()
    for name, part in parts.items():
        laid = print_orientation(part, name)
        bb = laid.bounding_box()
        laid = Pos(-bb.center().X, -bb.center().Y, -bb.min.Z) * laid
        export_stl(laid, os.path.join(out_stl, f"{name}.stl"), tolerance=0.02, angular_tolerance=0.15)
        export_step(part, os.path.join(out_step, f"{name}.step"))
        size = laid.bounding_box().size
        print(f"{name:12s} {size.X:6.1f} x {size.Y:6.1f} x {size.Z:5.1f} mm  volume {part.volume / 1000:6.1f} cm3")
    print(f"Case outside: {OUT_W:.1f} x {OUT_H:.1f} x {Z_TOTAL:.1f} mm")
