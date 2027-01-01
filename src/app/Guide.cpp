#include "app/Guide.h"

namespace aw {

const std::vector<GuideEntry>& guideEntries() {
    static const std::vector<GuideEntry> kEntries = {
        // ---- The design ----
        {"Design panel", "Section", "Airframe: whole planes. Airfoil: one wing on its own.", ""},
        {"Design panel", "Parts list", "Every part of the design. Click one to select it. The first wing is the main wing.", ""},
        {"Design panel", "Whole design size", "Length, width and height of everything together. Drag one to stretch the design.", ""},
        {"Design panel", "Mass", "The whole plane with fuel and load.", "Heavier: a higher stall speed and a slower climb."},
        {"Design panel", "Add part", "Adds a wing, tail, fin, body or engine.", ""},
        {"Design panel", "Duplicate / Delete", "Copies or removes the selected part (Ctrl+D / Delete).", ""},
        {"Design panel", "Save to My wings", "Keeps the selected wing to use in any design.", ""},
        {"Design panel", "Test in Airfoil", "Opens the selected wing on its own.", ""},
        {"Design panel", "Put on a plane", "Opens a ready-made plane with the selected wing. Resize to suit the plane scales it to that plane's span.", ""},
        {"Design panel", "From My wings", "Puts a saved wing in place of the plane's wing. The engines move onto it.", ""},

        // ---- Properties: part ----
        {"Properties: Part", "Name", "The name in the parts list.", ""},
        {"Properties: Part", "Mirror", "Adds a twin on the other side. Changing one changes both.", ""},
        {"Properties: Part", "Position x, y, z", "x back from the nose, y to the right, z up.", ""},
        {"Properties: Part", "Along the body, Up / down", "Where the part sits: nose (0%) to tail (100%), and bottom (-100%) to top (100%).", "Moving the wing changes the balance more than the lift."},
        {"Properties: Part", "Fixed to, Along the wing", "The wing or body an engine moves with, and how far out it sits. Drag the engine away to free it.", ""},

        // ---- Properties: wing size ----
        {"Properties: Size", "Length", "Front to back at the root (the chord).", "Longer: more lift and a little more drag."},
        {"Properties: Size", "Width", "Tip to tip (the span).", "Wider: more lift and a better lift / drag."},
        {"Properties: Size", "Height", "The thickest point, at the root.", "Thicker: stalls later, more drag."},

        // ---- Properties: airfoil ----
        {"Properties: Airfoil", "NACA code", "Four digits for the airfoil's shape. 2412 = 2% camber, 40% of the way back, 12% thick.", ""},
        {"Properties: Airfoil", "Max camber", "How curved the airfoil is, as a % of the chord.", "More: more lift and a little more drag."},
        {"Properties: Airfoil", "Camber position", "Where the curve is highest, from front to back.", "Further back: more lift, but the nose is pushed down more."},
        {"Properties: Airfoil", "Thickness", "The thickest point, as a % of the chord.", "Thicker (up to about 15%): stalls later, more drag."},
        {"Properties: Airfoil", "Sharp trailing edge", "Closes the back edge to a point.", "Almost no difference."},
        {"Properties: Airfoil", "Points per side", "How many points draw the outline.", "More: more accurate, slower."},

        // ---- Properties: shape ----
        {"Properties: Shape", "Span", "Tip to tip, both sides together.", "Longer: more lift and a better lift / drag."},
        {"Properties: Shape", "Root chord / Tip chord", "Front to back at the root and at the tip.", "A smaller tip saves a little drag. Too small and the tips stall first."},
        {"Properties: Shape", "Sweep", "How far the wing angles back.", "More: a little less lift, and an earlier stall."},
        {"Properties: Shape", "Dihedral", "How far the tips rise above the root. 90 degrees makes a fin.", "More: a little less lift."},
        {"Properties: Shape", "Incidence", "The part's own angle, nose up positive.", "More: more lift from that part, and an earlier stall."},
        {"Properties: Shape", "Twist", "The tip's angle compared with the root.", "Negative (washout): the tips stall last, for a little less lift."},
        {"Properties: Shape", "Span stations", "How many slices draw the wing.", "Only looks."},

        // ---- Properties: body ----
        {"Properties: Body", "Length, Width, Height", "The body's size.", "Bigger: more drag. Long and slim has the least for its size."},
        {"Properties: Body", "Nose", "How much of the length is nose.", "Very short and blunt adds drag."},
        {"Properties: Body", "Tail cone", "How much of the length narrows towards the tail.", "Longer: less drag."},
        {"Properties: Body", "Tail end", "The size of the back end. 0 = a point.", "Blunt: more drag."},
        {"Properties: Body", "Tail rise", "How far the tail end lifts up. 100% keeps the top straight.", "A steep rise adds a little drag."},

        // ---- Properties: engine ----
        {"Properties: Engine", "Type", "Propeller or jet.", "Propellers push hardest at low speed. Jets keep their push at high speed."},
        {"Properties: Engine", "Power", "A propeller engine's power at sea level.", "More: a faster top speed and climb."},
        {"Properties: Engine", "Propeller", "Propeller diameter.", "Bigger: more thrust at low speed."},
        {"Properties: Engine", "Thrust", "A jet's push standing still at sea level.", "More: a faster top speed and climb."},
        {"Properties: Engine", "Length, Diameter", "The engine casing.", "Bigger: more drag."},

        // ---- Properties: test conditions ----
        {"Properties: Test conditions", "Airspeed", "How fast the air flows past.", "Twice the speed: four times the lift and drag."},
        {"Properties: Test conditions", "Pitch", "How far the nose is tilted up (the angle of attack).", "More: more lift until the stall, and more drag."},
        {"Properties: Test conditions", "Altitude", "Height above sea level.", "Higher: thinner air, less lift and drag."},
        {"Properties: Test conditions", "Temperature offset", "A hotter or colder day than standard.", "Hotter: a little less lift."},

        // ---- 3D Editor ----
        {"3D Editor", "Handles (coloured dots)", "Drag to shape the selected part: green = span, blue = chords, orange = sweep, pink = dihedral, red = twist, cyan = camber, white square = move.", ""},
        {"3D Editor", "View cube", "Click a side, edge or corner to look from there. Fit (F) frames the design.", ""},
        {"3D Editor", "Camera and render options", "Views, zoom, perspective, wireframe, section view, grid and axes.", ""},
        {"3D Editor", "Handles switch", "Shows or hides the coloured dots.", ""},

        // ---- Wind tunnel ----
        {"Wind tunnel", "Airspeed, Pitch, Altitude", "The conditions of the picture and the numbers under it.", ""},
        {"Wind tunnel", "Lines", "Shows the air lines. Orange: faster than the wind. Blue: slower.", ""},
        {"Wind tunnel", "Left side ... Back", "Which side to see the plane from.", ""},
        {"Wind tunnel", "3D", "The plane in 3D. Left drag turns it, right drag moves it, the wheel zooms, F fits it.", ""},
        {"Wind tunnel", "Real speed / Live air", "Real speed: lift and drag at the real speed. Live air: the air moving past the wing, and its wake.", ""},
        {"Wind tunnel", "Colours (pressure)", "Red: high pressure. Green: normal. Blue: suction. In Nose and Back: how fast the air swirls.", ""},
        {"Wind tunnel", "Dots on the lines", "They move with the air, in slow motion.", ""},
        {"Wind tunnel", "Lift", "The upward force.", ""},
        {"Wind tunnel", "Lift it can hold", "The mass this much lift could hold up.", ""},
        {"Wind tunnel", "Drag", "The backward force.", ""},
        {"Wind tunnel", "Lift / drag", "Lift for each newton of drag. At 20, a glider goes 20 m forward for each metre it sinks.", ""},
        {"Wind tunnel", "Stall", "How much of the wing has stalled.", ""},
        {"Wind tunnel", "Thrust", "The engines' push at this speed and altitude.", ""},
        {"Wind tunnel", "Thrust - drag", "Positive: it can speed up or climb. Negative: it slows down.", ""},
        {"Wind tunnel", "Stall speed", "The slowest it can fly.", "More wing area, more camber or less mass lowers it."},
        {"Wind tunnel", "Top speed", "The fastest level flight. The search stops at Mach 0.85. Fast jets read too high.", ""},
        {"Wind tunnel", "Climb", "How fast it climbs at this speed with full power.", ""},
        {"Wind tunnel", "Glide", "Distance for each metre it drops, with no engine.", ""},
        {"Wind tunnel", "Pitch to fly level", "The pitch where lift equals the weight.", "Slower or heavier needs more."},
        // ---- Tests ----
        {"Tests", "Lift, Drag, Lift / drag", "How the forces change along one setting. Hover a graph to read a point.", ""},
        {"Tests", "Change, from, to", "What changes, and between which values.", ""},
        {"Tests", "Weight (dashed line)", "Lift must reach it to fly.", ""},
        {"Tests", "Run test", "Plays the change in the wind tunnel.", ""},
        {"Tests", "Export CSV / JSON", "Saves the points on the graphs.", ""},
        {"Tests", "Lift along span", "In the View menu: how the lift is spread from the middle to the tip.", ""},

        // ---- Balance ----
        {"Balance", "Balance point", "Where the plane's mass is centred (the centre of gravity).", "Heavy parts pull it towards them."},
        {"Balance", "Neutral point", "Where the extra lift from a gust acts.", "A bigger tail, or one further back, moves it back."},
        {"Balance", "Margin", "How far the neutral point is behind the balance point, in mean chords. Above 0 is stable.", "Move the load forward or make the tail bigger."},
        {"Balance", "Load", "Pilot, passengers, freight, fuel or battery.", ""},
        {"Balance", "Hands-off pitch and speed", "The pitch the plane settles at by itself, and the speed that holds it level there.", ""},
        {"Balance", "Tail tilt to fly level", "The tail tilt that flies level at this airspeed. Trim the tail sets it.", ""},

        // ---- Envelope ----
        {"Envelope", "Load", "Lift divided by weight, in g. Level flight is 1 g.", ""},
        {"Envelope", "Stall limit", "The most load the wing can make at each speed.", "A bigger wing or less mass raises it."},
        {"Envelope", "Strength limit", "The load this kind of plane must be certified for: 3.8 g normal, 6 g aerobatic, 2.5 g airliner.", ""},
        {"Envelope", "Manoeuvring speed", "Where the two limits meet. Below it, the wing stalls before it is overloaded.", ""},
        {"Envelope", "Your wing's limit", "The load your own wing is allowed, from the Structure tab.", ""},

        // ---- Structure ----
        {"Structure", "Spar", "The beam inside the wing that carries the load.", "Thicker or wider: stronger and heavier."},
        {"Structure", "Stress", "Force per area inside the material.", ""},
        {"Structure", "Allowed load", "The most the wing may carry. It breaks at 1.5 times this or more.", "A shorter wing, a thicker airfoil or less mass raises it."},
        {"Structure", "Size the spar", "Sets the thinnest spar that holds the load this kind of plane needs.", ""},
        {"Structure", "What it leaves out", "Twisting, buckling, flutter and fatigue. The bend does not change the lift or drag.", ""},

        // ---- Results panel ----
        {"Results panel", "Temperature, Pressure, Density", "The air at your altitude.", ""},
        {"Results panel", "Viscosity", "How sticky the air is.", ""},
        {"Results panel", "Speed of sound", "About 340 m/s at sea level, and less higher up.", ""},
        {"Results panel", "Dynamic pressure", "The push of the moving air: half x density x speed squared.", ""},
        {"Results panel", "Reynolds number", "Speed x size, compared with how sticky the air is.", "Higher: a little less drag for the size, and a later stall."},
        {"Results panel", "Mach number", "Speed / speed of sound. Above about 0.7 the drag shown is too low.", ""},
        {"Results panel", "Wing area", "The main wing seen from above.", "More: more lift."},
        {"Results panel", "Aspect ratio", "Span squared / area: how long and slim the wing is.", "Higher: a better lift / drag."},
        {"Results panel", "Taper ratio", "Tip chord / root chord.", ""},
        {"Results panel", "Mean aero. chord", "The wing's average chord.", ""},
        {"Results panel", "Drag from lift (induced)", "The drag that comes with making lift.", "Less with a longer span."},
        {"Results panel", "Drag from the surface (profile)", "Friction and pressure drag of the wings, bodies and engines.", "Less with smooth, slim shapes."},
        {"Results panel", "Lift / Drag coefficient (CL, CD)", "Lift and drag with the size, speed and air divided out.", ""},
        {"Results panel", "Pitching moment", "How hard the air turns the nose up (+) or down (-).", ""},
    };
    return kEntries;
}

const std::vector<GuideTip>& guideTips() {
    static const std::vector<GuideTip> kTips = {
        {"More lift",
         "More speed.\n"
         "More pitch, up to just before the stall.\n"
         "More wing area or camber.\n"
         "Fly lower."},
        {"Less drag",
         "Smaller, slimmer bodies and engines.\n"
         "A thinner airfoil.\n"
         "Less pitch."},
        {"Better lift / drag",
         "Longer, slimmer wings.\n"
         "Fly at the top of the lift / drag graph."},
        {"Lower stall speed",
         "More wing area.\n"
         "More camber or a thicker airfoil.\n"
         "Less mass."},
        {"Higher top speed",
         "More power or thrust.\n"
         "Less drag."},
        {"A gentler stall",
         "Negative twist.\n"
         "Tips that are not too small.\n"
         "A thicker airfoil."},
    };
    return kTips;
}

}  // namespace aw
