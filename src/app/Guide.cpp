#include "app/Guide.h"

namespace aw {

const std::vector<GuideEntry>& guideEntries() {
    static const std::vector<GuideEntry> kEntries = {
        // ---- The design ----
        {"Design panel", "Section", "Airframe: whole planes (bodies, wings, tails, engines). Airfoil: wings on their own, tested with a cut through the wing.", ""},
        {"Design panel", "Parts list", "Every part of the design. Click one to select it; its settings show in Properties. The first wing is the main wing: the lift and drag coefficients use its area.", ""},
        {"Design panel", "Whole design size", "Length (nose to tail), Width (tip to tip) and Height (bottom to top) of everything together. Drag one to stretch the whole design that way.",
         "A wider design has longer wings: more lift and a better lift / drag."},
        {"Design panel", "Mass", "The whole plane ready to fly, with fuel and load. Needed for the flight numbers (stall speed, top speed, climb).",
         "Mass doesn't change lift or drag at a given pitch, but a heavier plane needs more lift: a higher stall speed, more pitch to fly level, and a slower climb."},
        {"Design panel", "Add part", "Adds a wing, tail, fin, body or engine.", ""},
        {"Design panel", "Duplicate / Delete", "Copies or removes the selected part (Ctrl+D / Delete). Ctrl+Z brings anything back.", ""},
        {"Design panel", "Save to My wings", "Keeps the selected wing in your library, to use again in any design.", ""},
        {"Design panel", "Test in Airfoil", "Opens the selected wing on its own in the Airfoil section.", ""},
        {"Design panel", "Put on a plane", "Airfoil section: opens a ready-made plane with the selected wing in place of its own. Resize to suit the plane scales it to that plane's span, keeping its shape.", ""},
        {"Design panel", "From My wings", "Add part > From My wings: in the Airframe section, a saved wing takes the place of the plane's wing, and the engines move onto it.", ""},

        // ---- Properties: part ----
        {"Properties: Part", "Name", "What the part is called in the parts list.", ""},
        {"Properties: Part", "Mirror", "Gives the part a twin on the other side of the centre line. Changing one side changes both.",
         "Two sides make twice the lift (and drag) of one."},
        {"Properties: Part", "Position x, y, z", "Where the part sits: x back from the nose, y to the right, z up.",
         "Moves the part; it changes how the parts' air affects each other a little (a tail behind a wing feels its downwash)."},
        {"Properties: Part", "Along the body, Up / down", "On a plane with a body: where a wing, tail or fin sits, from the nose (0%) to the tail (100%), and from the bottom (-100%, a low wing) to the top (100%, a high wing).",
         "Moving the wing back or forward changes the balance, not the lift and drag much. A high wing sits above the body's disturbed air."},
        {"Properties: Part", "Fixed to, Along the wing", "Engines: the wing (or body) an engine moves with, and how far out along the wing. Move the wing and its engines go with it. Drag an engine away to free it, or under a wing to fix it there. Wings, tails and fins move with the body they sit on in the same way.", ""},

        // ---- Properties: wing size ----
        {"Properties: Size", "Length", "Front to back at the wing's root (its chord). The tip keeps the same share of it.",
         "Longer: more wing area, so more lift, and a little more drag."},
        {"Properties: Size", "Width", "Tip to tip for a mirrored wing (its span), root to tip otherwise.",
         "Wider: more lift and, being slimmer, less drag from lift: a better lift / drag."},
        {"Properties: Size", "Height", "How thick the wing is at its thickest point, at the root.", "Thicker: stalls later and more gently, but more drag."},

        // ---- Properties: airfoil ----
        {"Properties: Airfoil", "NACA code", "Four digits that describe the airfoil (the shape of a cut through the wing). 2412 = 2% camber, at 40% of the way back, 12% thick. 0012 is symmetric (no camber).", ""},
        {"Properties: Airfoil", "Max camber", "How curved the airfoil is: the highest point of its middle line, as a % of the chord.",
         "More camber: more lift at the same pitch and a higher top lift, for a little more drag. Slow planes and gliders use 2-6%."},
        {"Properties: Airfoil", "Camber position", "Where the curve is highest, as a % of the way back from the front.",
         "Further back: more lift, but the wing twists the nose down more. Further forward: a gentler stall."},
        {"Properties: Airfoil", "Thickness", "The airfoil's thickest point, as a % of the chord.",
         "Thicker (up to about 15%): stalls later and gentler, more top lift, more drag. Thinner: less drag at high speed."},
        {"Properties: Airfoil", "Sharp trailing edge", "Closes the back edge to a point (the modern way). Off: the 1930s formula with a tiny blunt edge.", "Almost no difference."},
        {"Properties: Airfoil", "Points per side", "How many points draw each outline. More follows the curve more closely.", "Only accuracy: more points, slower to work out."},

        // ---- Properties: shape ----
        {"Properties: Shape", "Span", "Tip to tip, both sides together.",
         "Longer: more lift and less drag from lift (the tips lose less): the biggest single way to a better lift / drag. Gliders have long wings."},
        {"Properties: Shape", "Root chord / Tip chord", "Front-to-back length at the root and at the tip.",
         "More chord: more area, more lift, more drag. A smaller tip (taper) spreads the lift more evenly and saves a little drag; too small and the tips stall first."},
        {"Properties: Shape", "Sweep", "How far the wing angles back.",
         "Needed near the speed of sound (airliners). At low speed it costs a little lift and lift / drag, and the wing stalls sooner."},
        {"Properties: Shape", "Dihedral", "How far the tips rise above the root. 90 degrees stands the part up, as a fin.",
         "Real planes are steadier in roll with it; here it costs a little lift."},
        {"Properties: Shape", "Incidence", "The part's own angle compared with the rest of the plane, nose up positive.",
         "More: that part makes more lift, like more pitch, and stalls sooner. Tails often have a little negative."},
        {"Properties: Shape", "Twist", "The tip's angle compared with the root. Negative is called washout.",
         "Washout makes the tips stall last, so the plane stays controllable at the stall; it costs a little lift."},
        {"Properties: Shape", "Span stations", "How many slices build the wing's surface.", "Only looks."},

        // ---- Properties: body ----
        {"Properties: Body", "Length, Width, Height", "The body's size: nose to tail, side to side and bottom to top.",
         "Bigger bodies hold more but add drag. Long and slim has the least drag for its size."},
        {"Properties: Body", "Nose", "How much of the length is nose. Longer = more pointed.", "A smooth, rounded nose has little drag; very short and blunt adds some."},
        {"Properties: Body", "Tail cone", "How much of the length narrows towards the tail.", "Longer = smoother: the air follows it without breaking away, so less drag."},
        {"Properties: Body", "Tail end", "Size of the back end. 0 = a point.", "A blunt end leaves a wake behind it: more drag."},
        {"Properties: Body", "Tail rise", "How far the tail end lifts up. 100% keeps the top straight, like a cargo plane (room for a back door).", "A steep upsweep adds a little drag."},

        // ---- Properties: engine ----
        {"Properties: Engine", "Type", "Propeller (light planes, turboprops, drones) or jet (airliners, business jets).",
         "Propellers push hardest at low speed; jets keep their push at high speed."},
        {"Properties: Engine", "Power", "A propeller engine's power at sea level. Light plane about 100-150 kW; RC model a few hundred W.", "More power: more thrust, a faster top speed and climb."},
        {"Properties: Engine", "Propeller", "Propeller diameter.", "Bigger pushes more air more gently: more thrust at low speed for the same power."},
        {"Properties: Engine", "Thrust", "A jet's push standing still at sea level. An airliner engine makes about 100-150 kN.", "Jets lose some thrust as speed rises and as the air thins higher up."},
        {"Properties: Engine", "Length, Diameter", "The engine casing (nacelle).", "Bigger casings add drag."},

        // ---- Properties: test conditions ----
        {"Properties: Test conditions", "Airspeed", "How fast the air flows past, the same as flying at that speed through still air.",
         "Lift and drag grow with the speed squared: twice the speed, four times the force. Lift / drag stays about the same."},
        {"Properties: Test conditions", "Pitch", "How far the nose is tilted up into the oncoming wind, in degrees. In a wind tunnel the wind is level, so this is also what engineers call the angle of attack.",
         "More pitch: more lift until the stall (often 12-18 degrees). Drag grows faster than lift, so lift / drag is best at a few degrees."},
        {"Properties: Test conditions", "Altitude", "Height above sea level. Sets the air's temperature, pressure and density (standard atmosphere).",
         "Higher air is thinner: less lift and drag at the same speed, so a plane must fly faster up high."},
        {"Properties: Test conditions", "Temperature offset", "A hot or cold day compared with standard. +15 K is 15 degrees warmer.", "Hot air is thinner: a little less lift, like flying higher."},

        // ---- 3D Editor ----
        {"3D Editor", "Handles (coloured dots)", "Drag them to reshape the selected part: green = span, blue = chords, orange = sweep, pink = dihedral, red = twist, cyan = camber, white square = move.", ""},
        {"3D Editor", "View cube", "Top right. Click a side, edge or corner to look from there, drag it to turn the view, or use the arrows around it for an eighth of a turn. Fit (F) frames the whole design.", ""},
        {"3D Editor", "Camera and render options", "The small cube with the arrow. Ready-made views, zoom, perspective on or off, shaded or wireframe, a section view that cuts the design open, and the grid, axes and wind arrows.", ""},
        {"3D Editor", "Handles switch", "Shows or hides the coloured dots.", ""},

        // ---- Wind tunnel ----
        {"Wind tunnel", "Airspeed, Pitch, Altitude", "The one condition you're looking at right now: the picture and the numbers under it are for exactly this speed, pitch and height. The same values as Test conditions in Properties. Drag a slider, click its box to type a value, or turn the mouse wheel over it.", ""},
        {"Wind tunnel", "Lines", "Shows the air lines. In the Airframe section their colour is the air's speed (scale at the top left): pale at the speed of the wind, orange where it is faster, blue where it is slower.", ""},
        {"Wind tunnel", "Left side ... Back", "Airframe section: which side to see the plane from. Side views show the air over and under it; Nose and Back show the air swirling behind the wing tips.", ""},
        {"Wind tunnel", "3D", "Airframe section: the plane in 3D, with one sheet of air that parts at the wing. Left drag turns it, right drag moves it, the wheel zooms, F fits it.", ""},
        {"Wind tunnel", "Real speed / Live air", "Airfoil section: Real speed is the lift and drag engine at the real speed. Live air is a slow-motion particle simulation that shows swirls and the wake as they form.", ""},
        {"Wind tunnel", "Colours (pressure)", "The pressure on the plane (Airframe) or in the air around the wing (Airfoil), as in a CFD program, in pascals above or below the still air's pressure (scale at the top right). Red: the air presses hard, as where it runs into a nose. Green: normal. Blue: suction. In the Nose and Back views the colour is how fast the air swirls instead.",
         "Lift is the difference between the two sides: suction (blue) on top of the wing and more pressure underneath. More blue on top, more lift. A red nose is drag: a rounder, slimmer nose spreads it out."},
        {"Wind tunnel", "Dots on the lines", "They ride with the air in slow motion: faster wind, faster dots. They bunch up where the air slows and spread out where it speeds up.", ""},
        {"Wind tunnel", "Lift", "The upward force from the air, in newtons.", ""},
        {"Wind tunnel", "Lift it can hold", "The mass this much lift could keep up against gravity (t = tonnes).", ""},
        {"Wind tunnel", "Drag", "The backward force from the air, in newtons: what the engines (or gravity, in a glide) must overcome.", ""},
        {"Wind tunnel", "Lift / drag", "Efficiency: newtons of lift for each newton of drag. A glider with 20 goes 20 m forward for each metre it sinks.",
         "Good whole planes reach 12-18 (gliders 30-50); a wing on its own 15-25."},
        {"Wind tunnel", "Stall", "How much of the wing has stalled: the air has stopped following its top. Lift stops rising and drag climbs fast.", ""},
        {"Wind tunnel", "Thrust", "The engines' forward push at this speed and height.", ""},
        {"Wind tunnel", "Thrust - drag", "Positive: the plane speeds up (or can climb). Negative: it slows down.", ""},
        {"Wind tunnel", "Stall speed", "The slowest it can fly: below this the wings can't hold up the mass.", "Lower it with more wing area, more camber or less mass."},
        {"Wind tunnel", "Top speed", "The fastest level flight: where thrust just equals drag. '>' means still speeding up at Mach 0.85, where the search stops. The extra drag near the speed of sound isn't included, so a fast jet's real top speed is lower.", ""},
        {"Wind tunnel", "Climb", "How fast it can climb at this speed with full power (negative: it sinks).", "Climb comes from spare thrust (thrust - drag)."},
        {"Wind tunnel", "Glide", "With no engine: how far it goes forward for each metre it drops, at its best speed.", ""},
        {"Wind tunnel", "Pitch to fly level", "The pitch that makes lift equal the weight at this speed.", "Slower or heavier needs more pitch."},
        // ---- Tests ----
        {"Tests", "Lift, Drag, Lift / drag", "How the forces change along one setting while the other two stay where the sliders are. They redraw by themselves. The line and dots are the setting you're at now; hover a graph to read any point.", ""},
        {"Tests", "Change, from, to", "What the graphs run along (Pitch, Airspeed or Altitude) and between which values.", ""},
        {"Tests", "Weight (dashed line)", "The plane's weight, once it has a mass. Lift must reach it to fly.", ""},
        {"Tests", "Run test", "Plays the change in the wind tunnel over the seconds beside it, recording 20 points a second. It answers 'what happens as I pitch up / speed up / climb?'", ""},
        {"Tests", "Export CSV / JSON", "Saves the points on the graphs: CSV opens in Excel or Google Sheets, JSON is for scripts.", ""},
        {"Tests", "Lift along span", "In the View menu: how the lift is spread from the middle to the tip. The stall usually starts at the highest point. An even, oval-shaped spread wastes the least.", ""},

        // ---- Balance ----
        {"Balance", "Balance point", "Where the plane's mass centres (the centre of gravity), worked out from every part and the load.", "Heavy parts pull it towards them."},
        {"Balance", "Neutral point", "Where the extra lift from a gust acts. It depends on the shape only.", "A bigger tail, or one further back, moves it back."},
        {"Balance", "Margin", "How far the neutral point is behind the balance point, in mean chords. Above 0 the plane is stable: a gust that lifts the nose is followed by a push back down. Too much and it is slow to turn.",
         "Move the load forward or make the tail bigger."},
        {"Balance", "Load", "Pilot, passengers, freight, fuel or battery: 70% of the body's estimated mass. Moving it doesn't change the total mass.", ""},
        {"Balance", "Hands-off pitch and speed", "The pitch the plane settles at by itself, with the tail as it is, and the speed at which that holds it level.", "Tilt the tail's front edge down (minus) to fly slower."},
        {"Balance", "Tail tilt to fly level", "How far the tail has to be tilted to fly level by itself at the airspeed set. Trim the tail does it.", ""},

        // ---- Envelope ----
        {"Envelope", "Load", "Lift divided by weight, in g. Level flight is 1 g; a turn or a pull-up is more.", ""},
        {"Envelope", "Stall limit", "The most load the wing can make at each speed. It grows with the speed squared.", "A bigger wing or less mass raises it."},
        {"Envelope", "Strength limit", "The load the structure must be certified for: 3.8 g for normal planes, 6 g for aerobatic ones, 2.5 g for airliners. It is the rule for that kind of plane, not worked out from your design.", ""},
        {"Envelope", "Manoeuvring speed", "Where the two limits meet. Below it the wing stalls before the load gets too high.", ""},
        {"Envelope", "Your wing's limit", "The load your own wing is allowed, from the Structure tab. Keep it above the strength limit.", ""},

        // ---- Structure ----
        {"Structure", "Spar", "The beam inside the wing that carries the load: two flat caps, one under the top skin and one above the bottom skin.", "Thicker or wider caps hold more and weigh more."},
        {"Structure", "Stress", "Force per area inside the material. Every material has a stress at which it stays bent and one at which it breaks.", ""},
        {"Structure", "Allowed load", "The most the wing may be asked to carry: nothing stays bent there, and it does not break at 1.5 times it.", "A shorter wing, a thicker airfoil or less mass raises it."},
        {"Structure", "Size the spar", "Sets the thinnest caps that hold the load this kind of plane needs.", ""},
        {"Structure", "What it leaves out", "Twisting, buckling, flutter and fatigue. The bend is drawn, but does not change the lift or drag.", ""},

        // ---- Results panel ----
        {"Results panel", "Temperature, Pressure, Density", "The air at your altitude. Density (kg per m³) is what matters most: lift and drag are proportional to it.", ""},
        {"Results panel", "Viscosity", "How 'sticky' the air is. It sets the skin friction.", ""},
        {"Results panel", "Speed of sound", "About 340 m/s at sea level, less in colder air higher up.", ""},
        {"Results panel", "Dynamic pressure", "The wind's push per square metre: half x density x speed². Lift = lift coefficient x dynamic pressure x wing area.", ""},
        {"Results panel", "Reynolds number", "Speed x size compared with stickiness. Small models have small numbers (more friction per area); big planes have millions.",
         "Higher: a little less drag for the size and a later stall."},
        {"Results panel", "Mach number", "Speed / speed of sound. Above about 0.7 the air starts to squeeze and drag rises. The simulator leaves that out, so its numbers there are too good.", ""},
        {"Results panel", "Wing area", "The main wing seen from above, both sides together.", "More area: more lift at the same speed."},
        {"Results panel", "Aspect ratio", "Span² / area: how long and slim the wing is. Gliders 20-30, airliners about 9, fighters about 3.",
         "Higher: less drag from lift, a better lift / drag."},
        {"Results panel", "Taper ratio", "Tip chord / root chord. About 0.4 spreads the lift most evenly.", ""},
        {"Results panel", "Mean aero. chord", "The wing's average chord, weighted by area. Used for the Reynolds number.", ""},
        {"Results panel", "Drag from lift (induced)", "The drag every wing pays for making lift: the air swirling off its tips.", "Less with a longer span; grows with lift squared."},
        {"Results panel", "Drag from the surface (profile)", "Skin friction plus the pressure drag of the airfoils, bodies and engines.", "Less with smooth, slim shapes."},
        {"Results panel", "Lift / Drag coefficient (CL, CD)", "Lift and drag divided by dynamic pressure and wing area: how good the shape is, whatever its size and speed.", ""},
        {"Results panel", "Pitching moment", "How hard the air twists the nose up (+) or down (-) about a quarter of the way back on the main wing.", ""},
    };
    return kEntries;
}

const std::vector<GuideTip>& guideTips() {
    static const std::vector<GuideTip> kTips = {
        {"More lift",
         "Fly faster: lift grows with the speed squared.\n"
         "More pitch, up to just before the stall.\n"
         "More wing area: a longer span or more chord.\n"
         "More camber (for example NACA 4412 instead of 2412).\n"
         "Fly lower, where the air is thicker."},
        {"Less drag",
         "Smaller, slimmer bodies with a long, smooth tail cone and a pointed tail end.\n"
         "Smaller engine casings.\n"
         "A thinner airfoil (but it stalls sooner).\n"
         "Fly at a small pitch: drag from lift grows with lift squared.\n"
         "A longer, slimmer wing has less drag from lift."},
        {"Better lift / drag",
         "Longer, slimmer wings (a higher aspect ratio): the biggest single change.\n"
         "Fly at the best pitch: the top of the lift / drag graph.\n"
         "Keep bodies and engines small for the wing.\n"
         "A little camber (2-4%) usually beats none.\n"
         "Taper the wing (tip about 40% of the root)."},
        {"Lower stall speed (fly slower)",
         "More wing area.\n"
         "More camber, and a thicker airfoil (12-15%).\n"
         "Less mass."},
        {"Higher top speed",
         "More power or thrust.\n"
         "Less drag: small body, small engines, a thinner airfoil.\n"
         "Less wing area (but the stall speed rises)."},
        {"A gentler stall",
         "Washout: twist the tips a few degrees nose down.\n"
         "Don't make the tips too small.\n"
         "A thicker airfoil with its camber further forward."},
    };
    return kTips;
}

}  // namespace aw
