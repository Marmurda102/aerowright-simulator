// The Aerowright documentation. Build it with: python tools/make-documentation.py
#import "style.typ": *
#show: documentation

// ---------------------------------------------------------------- Title page
#page(paper: "us-letter", margin: (x: 0.9in, top: 1in, bottom: 0.9in), numbering: none, {
  image("../../website/images/logo.svg", width: 4.6in)
  v(2pt)
  text(size: 26pt, weight: "bold", fill: navy)[Documentation]
  v(-10pt)
  text(size: 12pt, fill: grey)[Wind tunnel simulator for airfoils and airframes]
  v(0.45in)
  shot("cover")
  v(1fr)
  set text(size: 10pt)
  line(length: 100%, stroke: 1.2pt + navy)
  grid(columns: (1.4in, 1fr), row-gutter: 8pt,
    [Document], [#doc-number],
    [Revision], [#revision],
    [Date], [#issued],
    [Applies to], [Aerowright #app-version for Windows],
    [Author], [Marsaad Khan],
  )
  v(6pt)
  text(size: 8.5pt, fill: grey)[© 2026 Marsaad Khan. Aerowright is released under the MIT License.]
})

// -------------------------------------------------------------- Front matter
#show: page-setup.with(numbering-style: "i")
#counter(page).update(2)
#{
  set heading(numbering: none, outlined: false)
  [
    = Revision record
    #grid-table((0.8in, 1.3in, 1.3in, 1fr), ([Revision], [Date], [Software], [Description]),
      [A], [22 December 2026], [1.0.0], [First issue.],
      [B], [23 December 2026], [1.0.1], [Wind lines coloured by air speed. New keys, with cut, copy and paste of parts. Jet engines are placed to suit the wing.],
      [#revision], [#issued], [#app-version], [The mass of an airframe follows the size of its parts.])

    == Superseded issues
    This document describes version #app-version. Screens, limits and results may differ in other versions. The version in use is shown at the bottom left of the home screen and in the title bar.

    == Trademarks
    Windows, Excel and the names of graphics products belong to their owners. Aerowright is not affiliated with them.

    = Contents
    #{
      show outline.entry.where(level: 1): it => { v(6pt); strong(it) }
      wide(outline(title: none, depth: 2, indent: 1.4em))
    }

    = Figures and tables
    == Figures
    #wide(outline(title: none, target: figure.where(kind: image)))
    == Tables
    #wide(outline(title: none, target: figure.where(kind: table).and(figure.where(outlined: true))))
  ]
}

// --------------------------------------------------------------------- Body
#show: page-setup.with(numbering-style: "1")
#counter(page).update(1)

= Introduction <sec-intro>

== Purpose
Aerowright is a wind tunnel simulator for airfoils and airframes. It calculates lift and drag at a chosen airspeed, pitch and altitude, and displays the pressure and airflow. With mass and engines set, it also calculates flight performance.

This document describes installation, every control, the files Aerowright writes, the method of calculation, and the accuracy and limits of the results.

== Intended use <sec-use>
Aerowright is intended for education, comparison of designs and preliminary sizing.

#caution[Do not use Aerowright results as the only basis for building or operating an aircraft. The results have not been compared with measurements of complete aircraft. See @sec-limits.]

== Conventions
#grid-table((1.5in, 1fr), ([Convention], [Meaning]), caption: [Conventions used in this document],
  ui[Bold], [A menu, button, box or label as it appears on the screen.],
  [#ui[File > Save]], [Open the #ui[File] menu and select #ui[Save].],
  [#key[Ctrl]+#key[S]], [Hold the first key and press the second.],
  path[saves\\Designs], [A folder, file name or command.],
  [Airfoil], [The cross-section of a wing. The Airfoil section of the program tests a wing on its own.],
  [Pitch], [The angle between the design and the oncoming air, nose up positive. In the wind tunnel the air is level, so pitch equals angle of attack.],
)

== Axes and signs <sec-axes>
#idx("axes", "sign convention")
Positions are measured from the origin of the design.

- *x* points back, from nose to tail.
- *y* points to the right.
- *z* points up.

Pitch, incidence, twist and pitching moment are positive nose up. Dihedral is positive with the tips up. Sweep is positive with the tips back.

= Installation <sec-install>

== Requirements
#idx("requirements", "graphics card", "OpenGL")
#grid-table((1.5in, 1fr), ([Item], [Requirement]), caption: [System requirements],
  [Operating system], [Windows 10 or 11, 64-bit],
  [Graphics], [OpenGL 4.6. Intel HD Graphics 500, NVIDIA GeForce GTX 900 or AMD Radeon RX 400 series, or later],
  [Network], [Not used],
  [Administrator rights], [Not required],
)

== Installing
#idx("installing")
#steps(
  [Extract the downloaded zip file to any folder.],
  [Open the extracted folder. Keep #path[Aerowright.exe] and the #path[shaders] folder together.],
  [Double-click #path[Aerowright.exe].],
)
Windows may display _Windows protected your PC_ the first time, because the program is not signed. If the file came from the official download, select #ui[More info], then #ui[Run anyway].

== Updating
#idx("updating")
#steps(
  [Close Aerowright.],
  [Extract the new version.],
  [Move the #path[saves] folder from the old Aerowright folder into the new one.],
)
Designs, settings and saved wings are all in the #path[saves] folder. Delete the old folder only after moving it.

== Removing
#idx("removing")
Delete the program folder. This also deletes the #path[saves] folder, which contains the designs. Copy any files to be kept first.

= First test <sec-first>
#idx("first test")
This procedure builds a light aircraft from a template and measures its lift and drag.

#steps(
  [On the home screen, select #ui[Start], then #ui[Airframe], then #ui[Light plane, high wing]. The template contains a body, tail, fin and engine, but no wing. It opens in the 3D editor.],
  [In the #ui[Design] panel, select #ui[Add part > Wing]. A wing sized for the body is added.],
  [Select the #ui[Wind Tunnel] tab. Set #ui[Airspeed] to 55 m/s, #ui[Pitch] to 4° and #ui[Altitude] to 0 m. Double-click a box to type in it.],
  [Read the results under the picture and compare them with @tab-first.],
  [Read the #ui[Tests] panel. Lift, drag and their ratio are plotted against pitch, and a line marks the present pitch.],
  [Select #ui[Run test]. The pitch changes from −4 to 22° in 10 s, and the picture and results follow it.],
  [Press #key[Ctrl]+#key[S] to save the design.],
)

#let light = json("presets.json").find(p => p.name == "Light plane, high wing")
#grid-table((1fr, 1fr), ([Quantity], [Value]), reach: false, caption: [Expected results: light plane, high wing, at 55 m/s, 4° and sea level],
  [Lift], [18,025 N],
  [Drag], [1,024 N],
  [Lift / drag], [17.6],
  [Stall speed], [#calc.round(light.stall, digits: 1) m/s],
  [Pitch to fly level], [#calc.round(light.level, digits: 1)°],
) <tab-first>

The built-in tutorial covers the same ground in 25 steps. Select #ui[Tutorial] on the home screen or #ui[Help > Tutorial]. It can use a sample aircraft or the current design. #ui[Skip] closes it.
#idx("tutorial")

= Home screen <sec-home>
#idx("home screen")
Aerowright opens on the home screen. Select #ui[Home] at the right of the menu bar to return to it.

#fig(shot("home"), [Home screen]) <fig-home>

#grid-table((1.5in, 1fr), ([Button], [Function]), caption: [Home screen buttons],
  ui[Start], [Creates a design. See @sec-start.],
  ui[Open a design...], [Opens a saved design file.],
  ui[Tutorial], [Starts the 25-step tutorial.],
  ui[Help], [Displays recovery and troubleshooting actions. See @sec-trouble.],
  ui[Settings], [Displays the settings. See @sec-settings.],
  ui[Exit], [Closes Aerowright.],
)

== Creating a design <sec-start>
#idx("templates", "new design")
#ui[Start] offers two sections.

#grid-table((0.9in, 1.9in, 1fr), ([Section], [Contents], [Wind tunnel view]), caption: [Design sections],
  ui[Airfoil], [Wings only], [A cut through the wing, with the pressure in the air around it],
  ui[Airframe], [Wings, bodies, tails, fins and engines], [The complete aircraft, with the pressure on its surface],
)

#ui[Keep working on] returns to the design that is already open.

Each section offers #ui[Nothing], which is an empty design, and a list of templates. Airframe templates contain a body, tail surfaces and engines but no wing. Add one with #ui[Add part > Wing], or use a wing saved from the Airfoil section. The flying wing is complete as supplied. Template data is given in @sec-templates.

#fig(shot("start", width: 82%), [Airframe templates]) <fig-start>

= Main window <sec-window>
#fig(shot("main", marks: (
  (352, 17, "1"), (330, 90, "2"), (300, 557, "3"), (1100, 400, "4"), (650, 48, "5"), (1690, 163, "6"), (1250, 1155, "7"),
)), [Main window], reach: true) <fig-main>

#grid-table((0.4in, 1.4in, 1fr), ([No.], [Item], [Function]), caption: [Parts of the main window],
  [1], [Menu bar], [File, editing, display, tunnel and help commands. #ui[Home] is at the right.],
  [2], ui[Design], [List of parts, overall size and mass. See @sec-airframe.],
  [3], ui[Properties], [Dimensions of the selected part and the test conditions. See @sec-properties.],
  [4], ui[3D Editor], [The design in three dimensions, with handles to change it. See @sec-viewport.],
  [5], ui[Wind Tunnel], [Test conditions, picture and results. See @sec-tunnel.],
  [6], ui[Tests], [Graphs of lift, drag and lift / drag against pitch, airspeed or altitude, and the timed test. See @sec-graphs.],
  [7], [Status bar], [Wind tunnel state, time per frame, graphics card, OpenGL version and units in use.],
)
Designs open in the 3D editor.

#idx("status bar", "panels")

== Menus
#idx("menus")
#grid-table((0.75in, 1.65in, 1.05in, 1fr), ([Menu], [Command], [Key], [Function]), caption: [Menu commands],
  ui[File], ui[New design...], [#key[Ctrl]+#key[N]], [Opens the #ui[Start] list.],
  [], ui[New from template], [], [Creates a design from a template or an empty one.],
  [], ui[Open...], [#key[Ctrl]+#key[O]], [Opens a design file.],
  [], ui[Open recent], [], [Lists up to 10 recent files. #ui[Clear recent files] empties the list.],
  [], ui[Save], [#key[Ctrl]+#key[S]], [Saves the design.],
  [], ui[Save as...], [#key[Ctrl]+#key[Shift]+#key[S]], [Saves under a new name or in another folder.],
  [], ui[Save screenshot], key[F12], [Saves an image of the window.],
  [], ui[Exit], [#key[Alt]+#key[F4]], [Closes Aerowright.],
  ui[Edit], ui[Undo], [#key[Ctrl]+#key[Z]], [Reverses the last change.],
  [], ui[Redo], [#key[Ctrl]+#key[Y]], [Restores a change that was undone.],
  [], ui[Add part], [], [Adds a part. See @sec-parts.],
  [], ui[Cut], [#key[Ctrl]+#key[X]], [Copies the selected part or design, then deletes it.],
  [], ui[Copy], [#key[Ctrl]+#key[C]], [Copies the selected part or design. See @sec-copy.],
  [], ui[Paste], [#key[Ctrl]+#key[V]], [Adds what was copied.],
  [], ui[Duplicate part], [#key[Ctrl]+#key[D]], [Adds a copy of the selected part.],
  [], ui[Select all], [#key[Ctrl]+#key[A]], [Selects the whole design.],
  [], ui[Delete part], key[Delete], [Deletes the selected part.],
  [], ui[Delete whole aircraft], [], [Deletes every part and the mass. In the Airfoil section: #ui[Delete all parts].],
  ui[View], [Panel names], [], [Displays or hides each panel. #ui[Lift along span], #ui[Results], #ui[Outlines] and #ui[Console] are hidden at first.],
  [], ui[Theme], [], [#ui[Dark] or #ui[Light].],
  [], ui[Units], [], [Units of speed and altitude.],
  [], ui[Reset layout], [], [Returns every panel to its original position.],
  ui[Tunnel], ui[Open wind tunnel], key[W], [Displays the wind tunnel and the #ui[Tests] panel.],
  [], ui[Run test], key[Space], [Starts or stops the timed test set in the #ui[Tests] panel. See @sec-timed.],
  [], ui[Run live air], key[Space], [Airfoil section: starts or pauses the live air simulation. #key[Space] applies while #ui[Live air] is selected. See @sec-live.],
  [], ui[Restart live air], key[R], [Restarts the live air simulation with the current design.],
  ui[Help], ui[Getting started], [], [Displays a short introduction.],
  [], ui[Tutorial], [], [Starts the tutorial.],
  [], ui[Guide to every value], [], [Explains each value. The list can be searched.],
  [], ui[Keyboard shortcuts], key[F1], [Lists every key.],
  [], ui[Lift and drag tips], [], [Lists design changes that affect lift, drag and stall.],
  [], ui[Help and problems], [], [Displays the help page of the home screen.],
  [], ui[About Aerowright], [], [Displays the version and licence.],
)
#idx("undo", "redo", "recent files", "guide")

== Entering values <sec-values>
#idx("entering values")
- Drag a box left or right to change its value.
- Double-click a box, or hold #key[Ctrl] and click it, to type a value. Press #key[Enter] to accept it.
- Values outside the permitted range are set to the nearest limit.
- Hold the pointer over a label to display its explanation.

All values except airspeed and altitude use fixed units. Units of airspeed and altitude are described in @sec-units.

== Arranging panels
#idx("layout")
Drag a panel by its tab or title bar to move it. Drag the border between two panels to resize them. Panels can be docked to any side or stacked as tabs. The arrangement is kept when Aerowright closes. Select #ui[View > Reset layout] to restore the original one.

= Building a design <sec-build>

== Design panel <sec-airframe>
#idx("Design panel", "parts list")
#fig(shot("parts", width: 2.6in), [Design panel]) <fig-parts>

#grid-table((1.5in, 1fr), ([Control], [Function]), caption: [Design panel controls],
  [Parts list], [Lists every part. Select a part to edit it. The first wing in the list is the main wing. Its area is the reference area for all coefficients. Right-click a part to cut, copy, paste, duplicate or delete it.],
  [Design name], [Selects the whole design. #ui[Delete all] or #key[Delete] then deletes every part. #key[Ctrl]+#key[Z] restores them.],
  [#ui[Length], #ui[Width], #ui[Height]], [Overall size of the design in metres, 0.005 to 200 m. Changing one stretches the whole design in that direction.],
  ui[Mass], [Mass of the loaded aircraft, 0 to 1,000,000 kg. Airframe section only. Required for flight performance. At 0 kg, performance is not displayed.],
  ui[Auto], [The mass is calculated from the parts and changes with their size. Entering a mass turns it off. See @sec-mass.],
  ui[Add part], [Adds a part. See @sec-parts.],
  ui[Duplicate], [Copies the selected part.],
  ui[Delete], [Deletes the selected part. #key[Ctrl]+#key[Z] restores it.],
  ui[Save to My wings], [Saves the selected wing, tail or fin for use in other designs.],
  ui[Put on a plane], [Airfoil section only. Opens a template with the selected wing fitted.],
  ui[Test in Airfoil], [Airframe section only. Opens the selected wing on its own in the Airfoil section.],
)
#idx("mass", "reference area", "main wing", "size of the design")

== Parts <sec-parts>
#idx("parts")
#fig(shot("add", width: 4in), [Add part menu, Airframe section]) <fig-add>

#grid-table((1.35in, 0.85in, 1fr), ([Part], [Section], [Added as]), caption: [Parts],
  ui[Wing], [Both], [The main wing if the design has none, sized to suit the body. Otherwise a copy of the main wing, placed above it.],
  ui[Body], [Airframe], [A fuselage or pod.],
  ui[Tail], [Airframe], [A horizontal stabiliser, placed behind the main wing.],
  ui[Fin], [Airframe], [A vertical stabiliser.],
  ui[Engine: propeller], [Airframe], [One engine on the nose of the body, or ahead of the wing.],
  ui[Engines: two jets], [Airframe], [A pair of engines under the wing. See @sec-attached.],
  ui[From My wings], [Both], [A saved wing. See @sec-mywings.],
)
A design can contain up to 64 parts.
#idx("body", "tail", "fin", "engine")

== Mirroring
#idx("mirror")
With #ui[Mirror] selected, a part has a twin on the opposite side of the centre line, and a change to one side changes both. When #ui[Mirror] is cleared, only the right side remains, and #ui[Length] in the wing properties is measured from root to tip. Forces always include both sides of a mirrored part.

== Attached parts <sec-attached>
#idx("attached parts")
Wings, tails and fins on a body are attached to it, and engines are attached to the wing or body that carries them. An attached part follows when the part that carries it is moved or resized.

- To release a part, drag it away from the part that carries it.
- To attach it again, place it on a body, or place an engine under a wing.

When a main wing is added to an aircraft with jet engines under the wing, or replaces the existing one, the engines are placed to suit it:

- *Distance from the body:* a share of the wing length that depends on the taper of the wing and the weight of the engine compared with the aircraft. Heavier engines are closer to the body.
- *Height:* the casing is against the lower surface of the wing.
- *Front to back:* most of the engine is ahead of the leading edge.

The engines can then be moved. Propeller engines, and jets on the body, keep their position.

== My wings <sec-mywings>
#idx("My wings", "saved wings")
Wings can be developed in the Airfoil section and then fitted to an aircraft.

To fit a wing directly:
#steps(
  [Select the wing in the parts list and select #ui[Put on a plane].],
  [Leave #ui[Resize to suit the plane] selected to scale the wing to the span of the aircraft, or clear it to keep the original size.],
  [Select an aircraft. It opens as a new design with the wing fitted.],
)
To keep a wing for later:
#steps(
  [Select the wing and select #ui[Save to My wings].],
  [In another design, select #ui[Add part > From My wings] and select the wing.],
)
In the Airframe section, a saved wing replaces the existing main wing and the engines are transferred to it. In the Airfoil section, it is added to the design. #ui[Open the My wings folder] displays the saved files.

= Properties <sec-properties>
#idx("Properties panel")
The Properties panel displays the values of the selected part, followed by the test conditions.

#fig(grid(columns: (1fr, 1fr, 1fr), gutter: 10pt, align: left,
  shot("properties-body"), shot("properties-wing"), shot("properties-wing-more"),
  text(size: 9pt)[(a) Body], text(size: 9pt)[(b) Wing, upper half], text(size: 9pt)[(c) Wing, lower half],
), [Properties panel], reach: true) <fig-properties>

== Part and position
#idx("position")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Part properties],
  ui[Name], [Text], [Name in the parts list.],
  ui[Mirror], [On or off], [Adds a twin on the opposite side. Not available for bodies.],
  [#ui[Position x], #ui[y], #ui[z]], [±100,000 mm], [Position of the part. See @sec-axes.],
  ui[Along the body], [0 to 100%], [Position of a wing, tail or fin from the nose (0%) to the tail (100%) of its body.],
  ui[Up / down], [−150 to 150%], [Height on the body. −100% is the bottom, 100% is the top.],
  ui[Fixed to], [List], [Engines: the wing or body that carries the engine.],
  ui[Along the wing], [0 to 100%], [Engines: distance out along the wing, from the root (0%) to the tip (100%).],
)

== Wing, tail and fin <sec-wingprops>
#idx("span", "chord", "sweep", "dihedral", "incidence", "twist", "washout")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Size and shape of a wing, tail or fin],
  table.cell(colspan: 3, text(weight: "bold")[Size]),
  ui[Length], [5 to 20,000 mm], [Root chord. The tip chord changes in proportion.],
  ui[Width], [10 to 120,000 mm], [Distance from tip to tip.],
  ui[Height], [0.5 to 2,000 mm], [Greatest thickness of the root.],
  table.cell(colspan: 3, text(weight: "bold")[Shape]),
  ui[Span], [20 to 120,000 mm], [Distance from tip to tip, measured along the wing. Named #ui[Length] when the part is not mirrored, and measured from root to tip.],
  ui[Root chord], [5 to 20,000 mm], [Distance from leading edge to trailing edge at the root.],
  ui[Tip chord], [1 to 20,000 mm], [The same distance at the tip.],
  ui[Sweep], [−45 to 70°], [Angle of the wing towards the tail.],
  ui[Dihedral], [−90 to 90°], [Angle of the wing above horizontal. 90° is a vertical fin.],
  ui[Incidence], [±15°], [Angle of the root relative to the design.],
  ui[Twist], [±15°], [Angle of the tip relative to the root. A negative value is washout, which delays stall at the tip.],
  ui[Span stations], [4 to 200], [Number of sections used to draw the surface. Does not affect the results.],
)

== Airfoil <sec-airfoil>
#idx("airfoil", "NACA code", "camber", "thickness")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Airfoil properties],
  ui[NACA code], [4 digits], [Sets the next three values. Press #key[Enter] to accept.],
  ui[Max camber], [0 to 9.5%], [Greatest height of the mean line, as a share of the chord.],
  ui[Camber position], [5 to 90%], [Position of the greatest camber, measured from the leading edge.],
  ui[Thickness], [1 to 40%], [Greatest thickness, as a share of the chord. See @sec-limits for 18% and above.],
  ui[Sharp trailing edge], [On or off], [On closes the trailing edge to a point. Off uses the original NACA equation, which leaves it slightly blunt.],
  ui[Points per side], [21 to 401], [Number of points on each surface. More points take longer to calculate. The default is 81.],
)
In NACA 2412, the first digit is the camber (2%), the second is its position in tenths of the chord (40%), and the last two are the thickness (12%). NACA 0012 has no camber and is symmetrical.

== Body
#idx("fuselage")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Body properties],
  ui[Length], [50 to 100,000 mm], [Distance from nose to tail.],
  [#ui[Width], #ui[Height]], [5 to 20,000 mm], [Greatest width and height.],
  ui[Nose], [2 to 60%], [Share of the length occupied by the nose.],
  ui[Tail cone], [2 to 80%], [Share of the length that narrows towards the tail.],
  ui[Tail end], [0 to 100%], [Size of the rear face. 0% is a point. A larger face increases drag.],
  ui[Tail rise], [0 to 100%], [Height of the tail end. 100% keeps the top of the body level.],
)

== Engine <sec-engine>
#idx("propeller", "jet engine", "thrust", "power")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Engine properties],
  ui[Type], [Propeller or jet], [Selects which of the next three values apply.],
  ui[Power], [0.001 to 20,000 kW], [Propeller engines: shaft power at sea level, for each engine.],
  ui[Propeller], [50 to 8,000 mm], [Propeller engines: diameter of the propeller.],
  ui[Thrust], [0.0001 to 1,000 kN], [Jet engines: static thrust at sea level, for each engine.],
  ui[Length], [20 to 15,000 mm], [Length of the casing.],
  ui[Diameter], [10 to 5,000 mm], [Diameter of the casing. The casing adds drag.],
)

== Test conditions <sec-conditions>
#idx("test conditions", "airspeed", "pitch", "altitude", "temperature")
#grid-table((1.35in, 1.45in, 1fr), ([Property], [Range], [Description]), caption: [Test conditions],
  ui[Airspeed], [0.5 to 300 m/s], [Speed of the air relative to the design.],
  ui[Pitch], [−20 to 25°], [Angle of the design to the air, nose up positive.],
  ui[Altitude], [−500 to 20,000 m], [Height above sea level. Sets the temperature, pressure and density of the air.],
  ui[Temperature offset], [±60 K], [Difference from the standard temperature at that altitude.],
)
These are the same values as the sliders in the wind tunnel.

= 3D editor <sec-viewport>

#fig(shot("editor", marks: ((860, 82, "1"), (1130, 215, "2"), (1130, 345, "3"))), [3D editor: toolbar (1), view cube (2) and display menu (3)], reach: true) <fig-editor>

== Toolbar and mouse
#idx("toolbar", "mouse")
#grid-table((1.35in, 1fr), ([Control], [Function]), caption: [3D editor controls],
  ui[Handles], [Displays or hides the handles of the selected part.],
  [#ui[Add part], #ui[Duplicate], #ui[Delete]], [The same commands as in the Design panel.],
  ui[Mirror], [Mirrors the selected part. Displayed for parts that can be mirrored.],
  [Click a part], [Selects it.],
  [Left drag], [Turns the view.],
  [Right or middle drag], [Moves the view.],
  [Wheel], [Zooms in or out.],
  key[F], [Fits the design to the view.],
)

== Handles <sec-handles>
#idx("handles", "editing in 3D")
Drag a handle to change the selected part. The new value is displayed beside the pointer, with the mass of the aircraft and its change when #ui[Auto] is on.

#fig(shot("handles", width: 100%, marks: (
  (825, 666, "1", 767, 734), (523, 414, "2", 572, 469), (955, 600, "3", 1017, 559), (575, 397, "3", 637, 439), (472, 433, "4", 412, 479), (492, 357, "5", 432, 319), (609, 384, "6", 672, 344), (796, 571, "7", 837, 519),
)), [Handles of a wing], reach: true) <fig-handles>

#grid-table((0.4in, 1.3in, 1.2in, 1fr), ([No.], [Handle], [Part], [Changes]), caption: [Handles],
  [1], [White square], [All], [Position],
  [2], [Green], [Wing], [Span],
  [3], [Blue], [Wing], [Root chord and tip chord],
  [4], [Orange], [Wing], [Sweep],
  [5], [Pink], [Wing], [Dihedral],
  [6], [Red], [Wing], [Twist],
  [7], [Cyan], [Wing], [Camber],
  [], [Green], [Body], [Length],
  [], [Blue], [Body], [Width and height],
  [], [Orange], [Body], [Nose length],
  [], [Pink], [Body], [Tail rise],
  [], [Red], [Body], [Tail end],
)

Lengths change in steps of 1 mm, angles in steps of 0.1° and camber in steps of 0.1%. Hold #key[Ctrl] for steps of 10 mm, 1° and 1%. Engines have the position handle only. Set their size in the Properties panel.

== Moving a part with the keys <sec-nudge>
#idx("moving a part", "arrow keys")
With the pointer over the 3D editor, the keys below move the selected part. The step depends on the size of the design and is about 1/200 of its longest side. Hold #key[Ctrl] for steps 10 times as large.

#grid-table((1.7in, 1fr), ([Key], [Movement]), caption: [Keys that move a part],
  [#key[Up], #key[Down]], [Towards the nose, towards the tail],
  [#key[Left], #key[Right]], [To the left, to the right of the aircraft],
  [#key[Page Up], #key[Page Down]], [Up, down],
)
A mirrored part stops at the middle of the aircraft. #key[Tab] selects the next part and #key[Shift]+#key[Tab] the previous one.

== Copying parts <sec-copy>
#idx("copying parts", "pasting parts", "cut, copy and paste")
#key[Ctrl]+#key[C] copies the selected part and #key[Ctrl]+#key[V] adds it to the design. #key[Ctrl]+#key[X] copies the part and removes it. #key[Ctrl]+#key[A] selects the whole design, so that all of its parts are copied.

- Copied parts can be pasted into another design. They are kept until Aerowright closes.
- A part is pasted where it was copied from. If a part of the same kind is already there, a wing is placed behind it, and a body or engine beside it.
- The Airfoil section accepts wings only.
- A design can have up to 64 parts.

== View cube <sec-viewcube>
#idx("view cube", "camera", "section view", "wireframe")
#grid(columns: (1fr, 1.6in), gutter: 18pt,
  [
    The view cube is at the top right of the viewport.

    - Click a side, edge or corner to view the design from there.
    - Drag the cube to turn the view.
    - Click an arrow to turn the view by 45°.
    - Click #ui[Fit] to fit the design to the view.

    The button beside #ui[Fit] opens the display menu in @fig-viewmenu.
  ],
  [#fig(shot("view-menu"), [Display menu]) <fig-viewmenu>],
)

#grid-table((1.7in, 1fr), ([Command], [Function]), caption: [Display menu],
  [#ui[Isometric], #ui[Dimetric], #ui[Trimetric]], [Standard oblique views.],
  ui[Straight on], [Front, back, left, right, top or bottom view.],
  ui[Previous view], [Returns to the last view.],
  ui[Zoom to fit], [Fits the whole design to the view.],
  ui[Zoom to selected part], [Fits the selected part to the view.],
  ui[Perspective view], [On: distant parts appear smaller. Off: parallel projection.],
  ui[Shaded with edges], [Solid surfaces with outlines.],
  ui[Shaded], [Solid surfaces.],
  ui[Hidden edges removed], [Visible outlines only.],
  ui[Wireframe], [All outlines.],
  ui[High quality], [Smoother edges and shading. Clear it on a slow computer.],
  ui[Section view], [Cuts the design open. #ui[Cut at] sets the position, −100 to 100%.],
  [#ui[Grid], #ui[Axes], #ui[Wind arrows]], [Displays or hides each item.],
)

= Wind tunnel <sec-tunnel>
#idx("wind tunnel")
The wind tunnel displays the air around the design and the forces on it. The results are recalculated whenever the design or a test condition changes.

#fig(shot("tunnel", marks: (
  (1310, 90, "1"), (1240, 128, "2"), (620, 190, "3"), (545, 260, "4"), (1230, 260, "4"), (1240, 640, "5"), (1360, 690, "6"), (900, 826, "7"), (1360, 860, "8"),
)), [Wind tunnel, Airframe section], reach: true) <fig-tunnel>

#grid-table((0.4in, 1.4in, 1fr), ([No.], [Item], [Description]), caption: [Wind tunnel items],
  [1], [Test conditions], [#ui[Airspeed], #ui[Pitch] and #ui[Altitude].],
  [2], [View buttons], [The 3D view, or the side from which the aircraft is viewed. #ui[Lines] displays or hides the streamlines. Keys: #key[1] to #key[7] and #key[L].],
  [3], [Picture], [Aircraft, surface pressure and streamlines.],
  [4], [Scales], [Left: speed of the air along the streamlines, in the selected unit. Right: pressure on the aircraft in pascals.],
  [5], ui[(?) Colours], [Explains the colours.],
  [6], [Main results], [Lift, drag, lift / drag and stall. With mass set, also stall speed and top speed or glide.],
  [7], [Summary], [Result in words: whether the design can fly level, its efficiency and its speed range.],
  [8], [Table], [Further results. See @sec-numbers.],
)

== Test conditions
#idx("sliders")
#grid-table((0.95in, 1.6in, 1.5in, 1fr), ([Control], [Slider range], [Box range], [Mouse wheel step]), caption: [Wind tunnel sliders],
  ui[Airspeed], [Up to 120 m/s (Airfoil) or 280 m/s (Airframe)], [0.5 to 300 m/s], [1 of the displayed unit],
  ui[Pitch], [−10 to 25°], [−20 to 25°], [0.5°],
  ui[Altitude], [0 to 15,000 m], [−500 to 20,000 m], [100 m or 500 ft],
) <tab-sliders>
The buttons after the airspeed and altitude boxes change the units.

== Airframe views <sec-views>
#idx("streamlines", "wind tunnel, 3D view", "tip vortices")
#grid-table((1.7in, 1fr), ([Button], [View]), caption: [Airframe views],
  ui[3D], [The aircraft in three dimensions. Left drag turns the view, right drag moves it, the wheel zooms and #key[F] fits it.],
  [#ui[Left side], #ui[Right side]], [Streamlines over and under the aircraft.],
  [#ui[Top], #ui[Bottom]], [Streamlines from above or below, with the pressure on that side.],
  [#ui[Nose], #ui[Back]], [Air rotating behind the wing tips. The colour is the speed of rotation.],
)

#fig(grid(columns: (1fr, 1fr), gutter: 10pt, align: left,
  shot("top"), shot("nose"),
  text(size: 9pt)[(a) Top, 4° pitch], text(size: 9pt)[(b) Nose, 8° pitch],
), [Top and nose views], reach: true) <fig-views>

In the 3D view (@fig-tunnel), the streamlines start as a level sheet ahead of the wing. They divide at the leading edge, pass over and under the wing, and roll up behind the tips.

The small dots travel along the streamlines in slow motion. They move faster where the air is faster.

== Airfoil view <sec-foilview>
#idx("stall", "separation")
The Airfoil section displays the wing's airfoil, which is its cross-section. The colour is the pressure in the air. @fig-stall shows the same wing below and above the stall. At 18° the air has separated from the upper surface, and the separated region is dark.

#fig(grid(columns: (1fr, 1fr), gutter: 10pt, align: left,
  shot("attached"), shot("stalled"),
  text(size: 9pt)[(a) 4° pitch, attached flow], text(size: 9pt)[(b) 18° pitch, stalled],
), [Airfoil view of a NACA 2412 wing at 20 m/s], reach: true) <fig-stall>

#ui[Real speed] displays the calculated flow at the selected airspeed. #ui[Live air] displays a separate simulation, described in @sec-live.

== Colours
#idx("colours", "pressure")
Pressure is relative to the undisturbed air. The scale adjusts to the design and the airspeed.

#grid-table((1.3in, 1fr), ([Colour], [Meaning]), reach: false, caption: [Pressure colours],
  [Red], [Pressure above the undisturbed air, as at the nose and leading edges],
  [Green], [Pressure equal to the undisturbed air],
  [Blue], [Suction, as over the top of a wing],
)

#idx("streamlines, colours", "air speed, colours")
In the Airframe section, the colour of the streamlines is the speed of the air. This scale is at the top left of the picture.

#grid-table((1.3in, 1fr), ([Colour], [Meaning]), reach: false, caption: [Streamline colours],
  [Orange], [Air faster than the wind, as over the top of a wing],
  [Pale grey], [Air at the speed of the wind],
  [Blue], [Air slower than the wind, as ahead of the nose],
)
In the Airfoil section the air itself is coloured by its pressure, and the streamlines are dark. In the #ui[Nose] and #ui[Back] views the colour is the speed of rotation.

== Results <sec-numbers>
#idx("lift", "drag", "lift to drag ratio", "stall speed", "top speed", "climb rate", "glide ratio")
#fig(shot("numbers"), [Main results, summary and table], reach: true) <fig-numbers>

#grid-table((1.7in, 1fr), ([Quantity], [Meaning]), caption: [Wind tunnel results],
  ui[Lift], [Force perpendicular to the airflow.],
  ui[Drag], [Force along the airflow.],
  ui[Lift / drag], [Lift divided by drag.],
  ui[Stall], [Share of the wing on which the flow has separated.],
  ui[Lift it can hold], [Mass that the lift can support.],
  ui[Air density], [Density at the altitude, and as a share of its sea level value.],
  ui[Dynamic pressure], [Half the density multiplied by the airspeed squared.],
  ui[Reynolds number], [Based on the mean chord of the main wing.],
  ui[Wing area], [Main wing seen from above, both sides.],
  table.cell(colspan: 2, text(weight: "bold")[Airframe section, with engines or mass set]),
  ui[Thrust], [Thrust of all engines at this airspeed and altitude.],
  ui[Thrust − drag], [Positive: the aircraft can accelerate or climb. Negative: it slows down.],
  ui[Stall speed], [Lowest airspeed for level flight.],
  ui[Top speed], [Highest airspeed for level flight. The sign > means that thrust still exceeds drag at Mach 0.85, where the search ends.],
  ui[Climb], [Rate of climb at this airspeed with full power, and the best rate at any airspeed.],
  [#ui[Glide], #ui[Sink rate]], [Without engines: distance travelled for each unit of height lost, at the best airspeed, and the rate of descent.],
  ui[Pitch to fly level], [Pitch at which lift equals weight at this airspeed.],
)

== Tests <sec-graphs>
#idx("graphs", "Tests panel")
The #ui[Tests] panel plots lift, drag and lift / drag against one condition while the other two stay constant. The graphs are redrawn whenever the design or a condition changes. A rough curve is displayed first and is then refined.

#fig(grid(columns: (1fr, 1fr), gutter: 14pt, align: left,
  shot("pitch-graphs"), shot("altitude-test"),
  text(size: 9pt)[(a) Pitch, −4 to 22° at 55 m/s], text(size: 9pt)[(b) After a timed test: altitude, 0 to 5,000 m at 55 m/s and 2° pitch],
), [Graphs of the light plane], reach: true) <fig-pitch>

#grid-table((1.5in, 1fr), ([Item], [Function]), caption: [Tests panel],
  ui[Change], [Condition along the bottom of the graphs: #ui[Pitch], #ui[Airspeed] or #ui[Altitude].],
  [#ui[from], #ui[to]], [Range of that condition. The limits are the box ranges in @tab-sliders.],
  [Scale], [Forces are in newtons. M stands for million.],
  [Vertical line and dots], [The present test condition and its results.],
  [Dashed line], [Weight of the aircraft, when its mass is set. Level flight is possible where the lift reaches it. It is omitted when the weight is far above the lift.],
  [Pointer over a graph], [Displays the values at the nearest calculated point.],
  [#ui[Export CSV], #ui[Export JSON]], [Saves the points on the graphs. See @sec-export.],
  [Text below the graphs], [Pitch of the stall and the best lift / drag, or the condition at which lift equals weight.],
)

== Timed test <sec-timed>
#idx("timed test")
A timed test moves the condition selected in #ui[Change] from one value to the other at a steady rate. The picture and results follow it. Results are recorded 20 times a second.

#steps(
  [Set #ui[Change], #ui[from] and #ui[to] in the #ui[Tests] panel.],
  [Set the duration in the box beside #ui[Run test], 1 to 600 s.],
  [Select #ui[Run test]. The #ui[Wind Tunnel] tab comes to the front. Select #ui[Stop] to end the test early.],
)
The recorded test stays on the graphs until the design or a condition changes. #key[Space] also starts and stops the test.

== Live air <sec-live>
#idx("live air", "lattice Boltzmann")
#ui[Live air] is available in the Airfoil section. It simulates the air as it moves around the wing and shows how the wake forms. It runs on the graphics card.

#fig(shot("live"), [Live air, NACA 2412 wing at 6° pitch], reach: true) <fig-live>

#grid-table((1.7in, 1fr), ([Control], [Function]), caption: [Live air controls],
  ui[Normal detail], [About 4 million cells.],
  ui[Fine detail], [About 12 million cells. Runs about three times slower.],
  ui[Start], [Starts the simulation.],
  [#ui[Run], #ui[Pause]], [Continues or pauses it. Key: #key[Space].],
  ui[Reset], [Restarts it with the current design and test conditions. Key: #key[R].],
  [#ui[Cut at] _x_ #ui[% of span]], [Position of the cut that is displayed.],
)

The colour is the speed of the air, from dark (slow) to pale yellow (fast). The table below the picture gives the simulated time, lift and drag, and the #ui[Real speed] result for comparison. The numbers settle after the air has travelled about 10 chord lengths. Select #ui[Reset] after changing the design.

#caution[Live air runs at a Reynolds number of about 1,000, far below that of a real wing. Its lift and drag apply to those conditions only. Use the #ui[Real speed] results for design.]

= Other panels
These panels are hidden at first. Select them in the #ui[View] menu. They open as tabs beside #ui[Tests].

== Results panel <sec-results>
#idx("Results panel", "Reynolds number", "Mach number", "dynamic pressure", "coefficients", "pitching moment")
#fig(grid(columns: (1fr, 1fr), gutter: 14pt, align: left,
  shot("results"), shot("plots"),
  text(size: 9pt)[(a) Results], text(size: 9pt)[(b) Outlines, top view],
), [Results and Outlines panels]) <fig-results>

#pagebreak(weak: true)
#grid-table((1.7in, 0.75in, 1fr), ([Quantity], [Unit], [Description]), caption: [Results panel],
  table.cell(colspan: 3, text(weight: "bold")[Air]),
  [Temperature, pressure, density], [°C, kPa, kg/m³], [Standard atmosphere at the altitude, with the temperature offset.],
  [Viscosity], [µPa·s], [Dynamic viscosity of the air.],
  [Speed of sound], [Speed], [Speed of sound at that temperature.],
  table.cell(colspan: 3, text(weight: "bold")[Flow]),
  [Airspeed], [Speed], [Selected airspeed.],
  [Dynamic pressure], [Pa], [Half the density multiplied by the airspeed squared.],
  [Reynolds (MAC, root, tip)], [None], [Reynolds number based on the mean, root and tip chord of the main wing.],
  [Mach number], [None], [Airspeed divided by the speed of sound.],
  table.cell(colspan: 3, text(weight: "bold")[Main wing]),
  [Wing area], [m²], [Area seen from above, both sides.],
  [Aspect ratio], [None], [Span squared divided by area.],
  [Taper ratio], [None], [Tip chord divided by root chord.],
  [Mean aero. chord], [mm], [Mean aerodynamic chord (MAC).],
  [Surface triangles], [None], [Size of the 3D model.],
  table.cell(colspan: 3, text(weight: "bold")[Forces]),
  [Lift, drag], [N], [Forces on the whole design.],
  [from lift (induced)], [N], [Induced drag: the part of the drag caused by lift.],
  [from the surface (profile)], [N], [Profile drag: skin friction and pressure drag, including bodies and engines.],
  [Lift / drag], [None], [Lift divided by drag.],
  [CL, CD], [None], [Lift and drag coefficients, based on the area of the main wing.],
  [Pitching moment], [N·m], [Moment about the quarter chord of the main wing, nose up positive.],
  [Stalling], [%], [Share of the span on which the flow has separated.],
)
When the panel is wide enough, a #ui[Basis] column shows the equation or source of each value. In a narrow panel, hold the pointer over the row to display it.

== Lift along span <sec-span>
#idx("lift along span", "spanwise lift")
#fig(shot("span", width: 2.5in), [Lift along span, light plane at 4° pitch]) <fig-span>
This graph shows which part of the wing works hardest. It plots the lift coefficient of each wing and tail against the distance from the middle of the aircraft. The stall usually starts at the highest point. An even distribution that falls smoothly to zero at the tip has the lowest induced drag. Fins are not plotted.

== Outlines <sec-plots>
#idx("Outlines panel", "console")
#grid-table((1.5in, 1fr), ([Tab], [Contents]), caption: [Outlines panel],
  [#ui[Top], #ui[Side], #ui[Front]], [Outline of the design to scale. The selected part is blue.],
  ui[Airfoil], [Root and tip sections and the camber line. Airfoil section only.],
  ui[Thickness], [Thickness along the chord. Airfoil section only.],
)

== Console
The console lists actions, warnings and errors with the time since the start of the program. #ui[Clear] empties it. #ui[Auto-scroll] keeps the latest line in view.

= Files <sec-files>

== Design files
#idx("design files", "saving", "opening a design")
Designs are saved with the extension #path[.awproj]. #ui[Save] starts in #path[saves\\Designs]. Values are stored exactly, in SI units, whatever units are displayed.

A design can be opened in four ways:
- #ui[Open a design...] on the home screen, or #ui[File > Open...]
- #ui[File > Open recent]
- dragging the file onto the window
- running #path[Aerowright.exe design.awproj]

An asterisk after the name in the title bar means that there are unsaved changes. Aerowright offers to save them before opening another design or closing. A file that is damaged or was saved by a newer version is not opened, and the reason is displayed.

The file is a zip archive that contains #path[project.json], which can be read by other programs.

== Backups and recovery <sec-backup>
#idx("autosave", "backups", "recovery")
Unsaved work is copied to a backup every 2 minutes. The interval can be changed in the settings. The backup is deleted when the design is saved or Aerowright is closed normally.

If Aerowright closes unexpectedly, the next start displays _Restore unsaved work?_

#grid-table((1.3in, 1fr), ([Button], [Result]), reach: false, caption: [Recovery choices],
  ui[Restore], [Opens the backup. Save it with #ui[File > Save] to keep it.],
  ui[Discard...], [Asks for confirmation. #ui[Delete] removes the backup permanently. #ui[Keep it] returns to the question.],
)

== Exported test results <sec-export>
#idx("export", "CSV", "JSON")
CSV files open in Excel and other spreadsheets. JSON files are intended for scripts, and also contain the design name, the settings of the test, the reference area and chord, and the method. Both contain one record for each sample. Exported values are always in SI units.

#grid-table((2in, 0.8in, 1fr), ([Column], [Unit], [Contents]), caption: [Columns of a CSV export],
  path[time_s], [s], [Time since the start of the test],
  path[pitch_deg], [°], [Pitch],
  path[airspeed_m_s], [m/s], [Airspeed],
  path[altitude_m], [m], [Altitude],
  path[air_density_kg_m3], [kg/m³], [Density of the air],
  path[reynolds], [None], [Reynolds number, mean chord of the main wing],
  path[lift_N], [N], [Lift],
  path[drag_N], [N], [Drag],
  path[induced_drag_N], [N], [Drag caused by lift],
  path[profile_drag_N], [N], [Skin friction and pressure drag],
  path[lift_to_drag], [None], [Lift divided by drag. Not included in JSON files],
  path[CL], [None], [Lift coefficient],
  path[CD], [None], [Drag coefficient],
  path[Cm], [None], [Pitching moment coefficient],
  path[pitching_moment_Nm], [N·m], [Pitching moment],
  path[stalled_span_share], [0 to 1], [Share of the span that has stalled],
)

== File locations
#idx("folders", "screenshots")
All files are kept in the #path[saves] folder beside #path[Aerowright.exe]. The folder is created when the program first opens.
#grid-table((1.6in, 1fr), ([Item], [Location]), caption: [File locations],
  [Designs], path[saves\\Designs],
  [Saved wings], path[saves\\Wings],
  [Exported results], path[saves\\Exports],
  [Screenshots], path[saves\\Screenshots],
  [Settings and layout], path[saves\\Settings],
  [Backups], path[saves\\Backups],
)
When the program folder cannot be written to, for example in #path[Program Files], the same folders are created in #path[Documents\\Aerowright].

= Settings <sec-settings>
#idx("settings", "theme")
Select #ui[Settings] on the home screen. Changes apply immediately.

#fig(shot("settings", width: 62%), [Settings]) <fig-settings>

#grid-table((2.45in, 0.8in, 1fr), ([Setting], [Default], [Function]), caption: [Settings],
  ui[Colours], [Light], [Light or dark theme.],
  ui[Speed], [m/s], [Unit of speed. See @sec-units.],
  ui[Altitude], [m], [Unit of altitude. See @sec-units.],
  ui[Save a backup every], [2 min], [Interval between backups, 1 to 15 minutes. 0 turns backups off.],
  ui[Open on this home menu], [On], [Off: Aerowright opens on the main window.],
  [#ui[Grid], #ui[Axes], #ui[Wind arrows]], [On], [Items displayed in the 3D editor.],
  ui[Drag handles on the selected part], [On], [Handles in the 3D editor.],
  ui[Reset all settings], [], [Restores the defaults. The list of recent files is kept.],
)

== Units <sec-units>
#idx("units", "knots", "feet")
Changing units changes the display only. The design and its results stay the same.

#grid-table((1.1in, 1.8in, 1fr), ([Quantity], [Units], [Notes]), caption: [Units],
  [Speed], [m/s, km/h, kt, mph], [1 m/s = 3.6 km/h = 1.944 kt = 2.237 mph],
  [Altitude], [m, ft], [1 m = 3.281 ft],
  [Rate of climb], [m/s, ft/min], [ft/min when altitude is in feet],
  [Part dimensions], [mm], [Fixed],
  [Overall size], [m], [Fixed],
  [Mass], [kg, t], [Fixed],
  [Force], [N, kN, MN], [Fixed],
  [Pressure], [Pa, kPa], [Fixed],
)

= Method of calculation <sec-method>
The forces are calculated in three stages: the properties of the air, the lift and drag of each airfoil section, and the interaction of all surfaces in three dimensions.

== Atmosphere
#idx("atmosphere", "density")
Temperature, pressure and density follow the U.S. Standard Atmosphere, 1976. The temperature offset is applied at constant pressure. Viscosity $mu$ follows Sutherland's law.

The dynamic pressure and Reynolds number are

$ q = 1/2 rho V^2, quad "Re" = (rho V c) / mu $

where $rho$ is the density, $V$ the airspeed and $c$ the chord.

== Airfoil sections <sec-section>
#idx("panel method", "boundary layer")
The outline is generated from the NACA four-digit equations. The section is then solved in these steps.

#grid-table((1.7in, 1fr), ([Step], [Method]), caption: [Airfoil calculation],
  [Outer flow], [Hess-Smith panel method: a source on each panel, one vortex strength for the whole section, and the Kutta condition at the trailing edge.],
  [Laminar layer], [Thwaites' method.],
  [Transition], [Michel's criterion, or laminar separation if it occurs first.],
  [Turbulent layer], [Head's entrainment method with Ludwieg-Tillmann skin friction.],
  [Coupling], [The displacement of the boundary layer is returned to the panel method, and the solution is repeated.],
  [Drag], [Squire-Young formula at the trailing edge, with added pressure drag when the flow has separated.],
  [Stall], [Kirchhoff's model of a separated wake, using the separation point from the boundary layer, with a correction fitted to published wind tunnel data.],
)

== Wings and airframes
#idx("vortex lattice", "induced drag")
A vortex lattice covers every wing, tail and fin. It accounts for downwash, for the effect of each surface on the others, and for induced drag. The angle of the air at each strip along the span is passed to the airfoil calculation at the Reynolds number of that strip. The result gives the profile drag and stall of the strip. Induced drag is calculated in the far wake.

The maximum lift of swept wings is reduced according to the USAF DATCOM.

$ C_L = L / (q S), quad C_D = D / (q S), quad C_D = C_(D i) + C_(D p) $

$S$ is the area of the main wing, $C_(D i)$ the induced drag coefficient and $C_(D p)$ the profile drag coefficient.

== Bodies and engines
The drag of a body or engine casing is turbulent or laminar skin friction on its surface, multiplied by a form factor for its slenderness, plus the drag of a blunt tail end. When the body is at an angle to the air, a crossflow force is added to lift and drag. Bodies do not change the airflow over the wing in the calculation of forces.

== Mass <sec-mass>
#idx("mass, calculation", "Auto (mass)")
With #ui[Auto] on, the mass of an airframe is the sum of its parts, ready to fly with fuel and load. It is an estimate.

#grid-table((1.5in, 1fr), ([Part], [Mass]), caption: [Mass of each part],
  [Body], [$85 f V$, with $V$ the volume in m³],
  [Wing], [$8 f S^1.5 (0.5 + 0.5 t slash 0.12)$, with $S$ the area in m² and $t$ the thickness as a share of the chord],
  [Tail, fin], [Half of a wing of the same size],
  [Jet engine], [Static thrust divided by 5.5 $g$, plus $50 f V$ for the casing],
  [Propeller engine], [1 kg per kW up to 150 kW, and less per kW above that, plus $50 f V$ for the casing],
)

The factor $f$ matches the sum to the known mass of the design. For a template it is set so that the aircraft has its listed mass (@sec-templates) with its own wing fitted. Without a wing, the aircraft is lighter. For a design made from nothing, $f = 1$. When #ui[Auto] is turned on after a mass was entered, $f$ is set from that mass.

Designs saved before version 1.0.2 open with #ui[Auto] off and keep their mass.

== Flight performance <sec-performance>
#idx("performance", "drag polar")
The drag of the design is reduced to a polar,

$ C_D = C_(D 0) + k C_L^2 $

fitted below 75% of the maximum lift coefficient $C_(L "max")$. With weight $W$ and thrust $T$:

$ V_"stall" = sqrt((2 W) / (rho S C_(L "max"))), quad "climb rate" = ((T - D) V) / W $

Best glide is at $C_L = sqrt(C_(D 0) slash k)$.

Top speed and best climb are found by calculating level flight at each speed from the stall speed to Mach 0.85.

For a jet engine, with $sigma$ the density relative to sea level, $M$ the Mach number and $T_0$ the static thrust:

$ T = T_0 sigma^0.75 (1 - 0.75 M + 0.4 M^2) $

For a propeller engine, 80% of the shaft power, multiplied by $sigma$, accelerates the air through the propeller disc. Thrust follows from momentum theory.

== Live air
Live air is a lattice Boltzmann simulation (D3Q19) of the wing in a tunnel, with a regularized collision step. Air speed is raised gradually from rest. Only half of the wing is simulated when it is symmetrical.

= Validation <sec-validation>
#idx("validation", "accuracy")
Results were compared with published wind tunnel measurements. Differences are relative to the measured value.

#grid-table((2.45in, 3in, 1fr), ([Case], [Lift], [Drag]), caption: [Comparison with measurements],
  [NACA 0012, Re 6 million], [Coefficient within 0.02 up to 12°; maximum −8%], [−7%],
  [NACA 2415, Re 200,000 to 300,000], [Coefficient within 0.02 on average], [−1 to +3%],
  [NACA 2415, Re 60,000 to 100,000], [Coefficient within 0.09 on average], [−32 to −18%],
  [Tapered wings, root thickness up to 16%], [Maximum +2%], [−11%],
  [Tapered wings, root thickness 18 to 24%], [Maximum +6 to +21%], [Low],
  [68 airfoils, thickness 9 to 15%], [Maximum −8%; slope +9%], [Not compared],
) <tab-validation>

#fig(block(width: 68%, grid(columns: (1fr, 1fr), gutter: 12pt,
  image("figures/naca-0012-lift.png"), image("figures/naca-0012-drag.png"),
  image("figures/tapered-wing-lift.png"), image("figures/tapered-wing-drag.png"),
)), [Lift and drag of a NACA 0012 airfoil and a tapered wing]) <fig-validation>

#grid-table((3.9in, 1.3in, 1fr), ([Live air case], [Published], [Aerowright]), caption: [Comparison of live air with published results],
  [Cylinder in a channel, steady: drag coefficient], [5.57 to 5.59], [5.60],
  [Cylinder in a channel, shedding: maximum drag coefficient], [3.22 to 3.24], [3.26],
  [Cylinder in a channel, shedding: Strouhal number], [0.295 to 0.305], [0.302],
  [Cylinder in a square duct: drag coefficient], [6.05 to 6.25], [6.22],
  [Sphere, Re 100: drag coefficient], [1.09], [1.14],
  [NACA 0012, Re 1,000: drag coefficient], [0.119], [0.120],
)

The stall model was calibrated with data for the NACA 0012, 2412, 2415 and 4412 at Reynolds numbers of 3 to 9 million, and the effect of sweep follows DATCOM. Agreement in those two areas is not independent. All graphs and sources are on the validation page of the Aerowright website.

= Limitations <sec-limits>
#idx("limitations", "compressibility", "delta wing")
#grid-table((1.8in, 1fr), ([Subject], [Limitation]), caption: [Limitations],
  [Thick airfoils], [Lift is too high for airfoils 18% thick or more.],
  [Thin airfoils], [Maximum lift is too high for airfoils about 6% thick.],
  [Drag], [Typically 5 to 15% low, and lower still below a Reynolds number of 100,000.],
  [High speed], [Compressibility is not included. Drag is too low above about Mach 0.7, so the top speed of a fast jet is too high.],
  [Delta wings], [Vortex lift is not included. Lift at high pitch is too low.],
  [Flaps and slats], [Not included. The landing speed of an aircraft with flaps is lower than the stall speed given.],
  [Controls and stability], [Control surfaces, trim and stability are not calculated. The pitching moment is given for reference.],
  [Propeller wash], [The effect of the propeller on the wing is not included.],
  [Sideslip], [The air always comes from straight ahead.],
  [Structure], [Strength and stiffness are not calculated. The mass is an estimate.],
  [Complete aircraft], [Results have not been compared with measurements.],
)

= Troubleshooting <sec-trouble>
#idx("troubleshooting", "error messages")
#grid-table((2.35in, 1fr), ([Problem], [Action]), caption: [Problems and actions],
  [_Aerowright needs a graphics card that supports OpenGL 4.6._], [Update the graphics driver from the Intel, NVIDIA or AMD website. If the message remains, the graphics card is not supported.],
  [The 3D view or the wind tunnel picture is missing], [Check that the #path[shaders] folder is beside #path[Aerowright.exe]. Extract the zip file again if it is not.],
  [Flight performance is not displayed], [Set #ui[Mass] in the Design panel. The design must have a wing.],
  [_Too slow to fly_], [Increase the airspeed to the value given, enlarge the wing or reduce the mass.],
  [Almost no lift], [An airframe template has no wing until one is added. Select #ui[Add part > Wing].],
  [Live air is slow], [Connect a laptop to its charger, select #ui[Normal detail] and close other programs that use the graphics card.],
  [Live air does not match the design], [Select #ui[Reset].],
  [_The simulation became unstable and stopped_], [Reduce the pitch, then select #ui[Reset].],
  [A panel is missing or misplaced], [Select #ui[View > Reset layout], or #ui[Reset the window layout] on the help page.],
  [Aerowright closed unexpectedly], [Start it again and select #ui[Restore].],
  [_Could not open project_], [The message gives the reason. If the file was saved by a newer version, update Aerowright.],
  [_Could not save project_], [Select #ui[File > Save as...] and select another folder.],
)

When reporting a problem, select #ui[Help] on the home screen, then #ui[Copy system info], and paste the result into the report. The same page has buttons that open the #path[Backups] and #path[saves] folders.

// --------------------------------------------------------------- Appendices
#counter(heading).update(0)
#set heading(numbering: "A.1", supplement: [Appendix])

= Template data <sec-templates>
#idx("template data")
Values are calculated by Aerowright at the airspeed shown, at sea level. Airframes have the standard wing added with #ui[Add part > Wing].

#let presets = json("presets.json")
#let num(x, d: 0) = {
  let s = str(calc.round(x, digits: d))
  let parts = s.split(".")
  let whole = parts.first()
  let out = ""
  for (i, c) in whole.clusters().rev().enumerate() { if i > 0 and calc.rem(i, 3) == 0 { out = "," + out }; out = c + out }
  let frac = if parts.len() > 1 { parts.at(1) } else { "" }
  while frac.len() < d { frac += "0" }
  if d > 0 { out + "." + frac } else { out }
}
#let sized(x) = if x < 10 { num(x, d: 2) } else { num(x, d: 1) }
#let engines(p) = if p.engines == 0 [None] else if p.engine == "jet" [#p.engines × #num(p.each / 1000) kN] else if p.each >= 1000 [#p.engines × #num(p.each / 1000) kW] else [#p.engines × #num(p.each) W]
#let right-after-first = (x, y) => if x == 0 { left } else { right }

#grid-table((1.42in, 0.5in, 0.5in, 0.58in, 0.68in, 1fr, 0.58in, 0.52in, 0.48in), size: 8.2pt, aligns: right-after-first,
  ([Airframe], [Length, m], [Span, m], [Area, m²], [Mass, kg], [Engines], [Speed, m/s], [Stall, m/s], [Best L/D]),
  caption: [Airframe templates],
  ..presets.filter(p => p.airframe).map(p => (
    p.name, sized(p.length), sized(p.width), sized(p.area),
    if p.mass > 0 { if p.mass < 10 { num(p.mass, d: 1) } else { num(p.mass) } } else [–],
    engines(p), num(p.airspeed), if p.flight { num(p.stall, d: 1) } else [–], num(p.bestRatio, d: 1),
  )))

#grid-table((1.5in, 0.7in, 0.7in, 0.8in, 0.8in, 0.7in, 0.65in, 1fr), size: 8.2pt, aligns: right-after-first,
  ([Wing], [NACA], [Span, m], [Root, mm], [Tip, mm], [Sweep, °], [Speed, m/s], [Best L/D]),
  caption: [Airfoil templates],
  ..presets.filter(p => not p.airframe).map(p => (
    p.name, p.naca, sized(p.span), num(p.rootChord * 1000), num(p.tipChord * 1000), num(p.sweep), num(p.airspeed), num(p.bestRatio, d: 1),
  )))

Best L/D is the highest ratio of lift to drag between 0 and 10° pitch, at steps of 1°. Stall speed is without flaps.

= Keys and mouse <sec-keys>
#idx("keyboard shortcuts")
#grid-table((1.7in, 1fr), ([Key], [Function]), caption: [Keyboard shortcuts],
  [#key[Ctrl]+#key[N]], [New design],
  [#key[Ctrl]+#key[O]], [Open],
  [#key[Ctrl]+#key[S]], [Save],
  [#key[Ctrl]+#key[Shift]+#key[S]], [Save as],
  [#key[Ctrl]+#key[Z]], [Undo],
  [#key[Ctrl]+#key[Y] or #key[Ctrl]+#key[Shift]+#key[Z]], [Redo],
  [#key[Ctrl]+#key[X]], [Cut the selected part],
  [#key[Ctrl]+#key[C]], [Copy the selected part],
  [#key[Ctrl]+#key[V]], [Paste, also into another design],
  [#key[Ctrl]+#key[D]], [Duplicate the selected part],
  [#key[Ctrl]+#key[A]], [Select the whole design],
  key[Delete], [Delete the selected part or design],
  key[F1], [List of keys],
  key[F12], [Save a screenshot],
  table.cell(colspan: 2, text(weight: "bold")[3D editor]),
  [#key[Tab], #key[Shift]+#key[Tab]], [Select the next or previous part],
  [Arrow keys], [Move the selected part forward, back, left or right],
  [#key[Page Up], #key[Page Down]], [Move the selected part up or down],
  [#key[Ctrl] with these keys], [Move it 10 times as far],
  key[M], [Mirror the selected part, or remove its mirror],
  key[H], [Display or hide the handles],
  table.cell(colspan: 2, text(weight: "bold")[Views]),
  key[E], [3D editor],
  key[W], [Wind tunnel and Tests panel],
  key[1], [3D view],
  [#key[2], #key[3]], [Left side, right side],
  [#key[4], #key[5]], [Top, bottom],
  [#key[6], #key[7]], [Nose, back],
  key[F], [Fit the design to the view],
  table.cell(colspan: 2, text(weight: "bold")[Wind tunnel]),
  key[Space], [Start or stop the test. With #ui[Live air] selected: start, run or pause it],
  key[L], [Display or hide the streamlines],
  key[R], [Live air: reset],
  [#key[Alt]+#key[F4]], [Exit],
)
#grid-table((1.4in, 2.4in, 1fr), ([Action], [Place], [Function]), caption: [Mouse],
  [Click], [3D editor], [Select a part],
  [Drag a handle], [3D editor], [Change the part. Hold #key[Ctrl] for larger steps],
  [Left drag], [3D editor, wind tunnel 3D view], [Turn the view],
  [Right drag], [3D editor, wind tunnel 3D view], [Move the view],
  [Wheel], [3D editor, wind tunnel 3D view], [Zoom],
  [Wheel], [Wind tunnel sliders], [Change the value by one step],
  [Drag], [Value box], [Change the value],
  [Double-click], [Value box], [Type a value],
)

= Glossary <sec-glossary>
#grid-table((1.7in, 1fr), ([Term], [Definition]), caption: [Terms],
  [Angle of attack], [Angle between the design and the oncoming air. Named pitch in Aerowright.],
  [Aspect ratio], [Span squared divided by wing area.],
  [Camber], [Curvature of the airfoil's mean line.],
  [Chord], [Distance from the leading edge to the trailing edge.],
  [Coefficient], [A force divided by dynamic pressure and wing area. It allows designs of different size and speed to be compared.],
  [Dihedral], [Upward angle of a wing from root to tip.],
  [Downwash], [Downward motion of the air behind a wing that makes lift.],
  [Drag polar], [Relation between drag and lift coefficients.],
  [Induced drag], [Drag caused by the production of lift.],
  [Mach number], [Airspeed divided by the speed of sound.],
  [Mean aerodynamic chord], [Average chord weighted by area.],
  [Profile drag], [Drag from skin friction and pressure on the airfoils, bodies and engines.],
  [Reynolds number], [Ratio of inertia to viscosity in the flow. It increases with speed and size.],
  [Separation], [Departure of the flow from the surface.],
  [Stall], [Loss of lift caused by separation at high pitch.],
  [Washout], [Twist that lowers the angle of the tip relative to the root.],
)

#{
  set heading(numbering: none)
  [= Index]
}
#wide(make-index())
