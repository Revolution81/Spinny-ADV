// ============================================================
//  Cardputer Spinner Dock
//  Holds an M5Stack Cardputer ADV (84 x 54 x 19.6 mm) tilted
//  toward you, plus an M5Stack Angle Unit (U005) in a raised
//  "knob pod" beside it, with a cable channel between them.
//
//  Open in OpenSCAD -> Window -> Customizer to tweak anything.
//  Print flat side down, no supports, 0.2 mm layers, 3 walls,
//  15-20 % infill. PLA or PETG.
// ============================================================

/* [Layout] */
// Which side the knob pod sits on
knob_side = "right"; // [right, left]
// Tilt of the Cardputer tray toward you (degrees)
tray_tilt = 14; // [0:1:30]
// Gap between tray and knob pod
pod_gap = 8;

/* [Cardputer ADV] */
cp_w = 84.0;
cp_d = 54.0;
cp_h = 19.6;
// Extra room around the Cardputer (per side)
cp_clear = 0.5;
// Height of the corner grips above the tray floor
grip_h = 9;
// Length of each corner grip leg
grip_len = 13;

/* [Angle Unit] */
au_w = 24.0;  // short side
au_d = 32.0;  // long side (Grove connector on a short end)
// Extra room around the Angle Unit (per side)
au_clear = 0.35;
// Pocket depth for the Angle Unit
au_pocket = 7.5;
// Which end of the unit has the Grove plug
plug_end = "back"; // [back, front]

/* [Base] */
// Text engraved on the front edge ("" = none)
label = "SPINNY";
base_t = 8;
wall = 3;
corner_r = 9;
// Recesses for stick-on rubber feet (0 = off)
foot_d = 10;
foot_depth = 1.2;

/* [Hidden] */
$fn = 64;
eps = 0.01;

tray_w = cp_w + 2*cp_clear + 2*wall;
tray_d = cp_d + 2*cp_clear + 2*wall;
floor_t = 3;

pod_w = au_w + 2*au_clear + 2*wall + 6;
pod_d = au_d + 2*au_clear + 2*wall + 6;
pod_h = 18;

margin = 6;
base_w = tray_w + pod_gap + pod_w + 2*margin;
base_d = max(tray_d * cos(tray_tilt), pod_d) + 2*margin + 10; // +10 rear cable bay

// ---------- helpers ----------
module rrect(w, d, h, r) {
    linear_extrude(h)
        offset(r) offset(-r) square([w, d]);
}

// ---------- tray (built flat, then tilted) ----------
module tray_flat() {
    difference() {
        union() {
            // floor
            rrect(tray_w, tray_d, floor_t, 4);
            // four corner grips
            for (x = [0, tray_w - grip_len], y = [0, tray_d - grip_len])
                translate([x, y, 0]) rrect(grip_len, grip_len, floor_t + grip_h, 3);
        }
        // Cardputer cavity
        translate([wall, wall, floor_t])
            cube([cp_w + 2*cp_clear, cp_d + 2*cp_clear, cp_h + 20]);
    }
}

// Tilted so the FRONT edge (y = 0) stays low, the back rises.
module tray_tilted() {
    rotate([tray_tilt, 0, 0]) tray_flat();
}

// solid wedge filling under the tilted floor
module tray_support() {
    hull() {
        rotate([tray_tilt, 0, 0]) rrect(tray_w, tray_d, floor_t, 4);
        translate([0, 0, -eps]) rrect(tray_w, tray_d * cos(tray_tilt), eps, 4);
    }
}

// push-out hole under the Cardputer (also saves plastic)
module push_hole() {
    rotate([tray_tilt, 0, 0])
        translate([tray_w/2, tray_d/2, -60]) cylinder(d = 24, h = 120);
}

// ---------- knob pod ----------
module pod() {
    pw = au_w + 2*au_clear;
    pd = au_d + 2*au_clear;
    difference() {
        rrect(pod_w, pod_d, pod_h, 6);
        // unit pocket
        translate([(pod_w - pw)/2, (pod_d - pd)/2, pod_h - au_pocket])
            cube([pw, pd, au_pocket + 1]);
        // Grove plug / cable slot
        slot_y = plug_end == "back" ? (pod_d + pd)/2 - 1 : -1;
        slot_len = (pod_d - pd)/2 + 2;
        translate([pod_w/2 - 7, slot_y, pod_h - au_pocket - 4])
            cube([14, slot_len, au_pocket + 6]);
        // finger notches on both long sides to lift the unit out
        for (sx = [-1, 1])
            translate([pod_w/2 + sx*(pw/2), pod_d/2, pod_h + 2])
                rotate([90, 0, 0]) cylinder(d = 14, h = 16, center = true);
    }
}

// ---------- assembly ----------
module dock() {
    tray_x = knob_side == "right" ? margin : margin + pod_w + pod_gap;
    pod_x  = knob_side == "right" ? margin + tray_w + pod_gap : margin;
    tray_y = margin;
    pod_y  = margin;

    difference() {
        union() {
            rrect(base_w, base_d, base_t, corner_r);
            translate([tray_x, tray_y, base_t - eps]) {
                tray_support();
                tray_tilted();
            }
            translate([pod_x, pod_y, base_t - eps]) pod();
        }
        // push-out hole through tray + base
        translate([tray_x, tray_y, base_t]) push_hole();

        // rear cable channel: runs behind the tray and into the pod's slot
        chan_y = base_d - margin - 9;
        translate([margin + 2, chan_y, base_t - 4]) cube([base_w - 2*margin - 4, 7, 10]);
        // connector from channel to pod slot
        translate([pod_x + pod_w/2 - 7, pod_y + pod_d - 6, base_t - 4])
            cube([14, chan_y - (pod_y + pod_d) + 8, 10]);

        // engraved label on the front edge
        if (label != "")
            translate([base_w/2, 0.8, base_t/2]) rotate([90, 0, 0])
                linear_extrude(2) text(label, size = 4.6, halign = "center", valign = "center",
                                       font = "Liberation Sans:style=Bold", spacing = 1.15);

        // rubber-foot recesses
        if (foot_d > 0)
            for (x = [corner_r + 4, base_w - corner_r - 4],
                 y = [corner_r + 4, base_d - corner_r - 4])
                translate([x, y, -eps]) cylinder(d = foot_d + 0.4, h = foot_depth);
    }
}

color("#ff9ec4") dock();
