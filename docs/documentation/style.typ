// Page design and helpers for the Aerowright documentation (tools/make-documentation.py).

#let navy = rgb("#14243c")
#let sky = rgb("#2a62ad")
#let ink = rgb("#1d2530")
#let grey = rgb("#5b6573")
#let rule = rgb("#c9d0d9")
#let shade = rgb("#eef1f5")

#let hang = 0.95in // how far headings, wide figures and tables reach left of the text

#let doc-number = "AW-DOC-001"
#let revision = "D"
#let issued = "29 December 2026"
#let app-version = "1.0.3"

#let crops = json("figures/figures.json")

// Index entries: #idx("stall", "stall speed")
#let idx(..terms) = for t in terms.pos() { [#metadata(t)<idx>] }

// A control, as it is written on the screen.
#let ui(body) = text(weight: "bold", body)
#let key(body) = box(stroke: 0.5pt + grey, radius: 2pt, inset: (x: 3pt), outset: (y: 2pt), text(size: 0.88em, body))
#let path(body) = text(font: "Consolas", size: 0.95em, body)

#let wide(body) = pad(left: -hang, body)
// Put first in a figure, says whether it reaches into the margin, and whether
// it may run over to the next page (see documentation()).
#let layout-mark(reach: false, long: false) = metadata((reach: reach, long: long))

#let badge(n) = box(width: 13pt, height: 13pt, radius: 50%, fill: navy, stroke: 1pt + white,
  align(center + horizon, text(fill: white, weight: "bold", size: 7.5pt, n)))

// A picture from the app. marks: (x, y, label) in the window's own pixels;
// (x, y, label, lx, ly) puts the label away from the point, joined by a line.
#let shot(name, width: 100%, marks: (), frame: true) = {
  let c = crops.at(name)
  layout(size => {
    let w = if type(width) == ratio { size.width * width } else { width }
    let k = w / c.w
    box(width: w, height: c.h * k, stroke: if frame { 0.5pt + rule } else { none }, {
      place(image("figures/" + c.file, width: w))
      for m in marks {
        let (x, y) = ((m.at(0) - c.x) * k, (m.at(1) - c.y) * k)
        let (lx, ly) = if m.len() > 3 { ((m.at(3) - c.x) * k, (m.at(4) - c.y) * k) } else { (x, y) }
        if m.len() > 3 { place(line(start: (x, y), end: (lx, ly), stroke: 1pt + navy)) }
        place(dx: lx - 6.5pt, dy: ly - 6.5pt, badge(m.at(2)))
      }
    })
  })
}

#let fig(body, caption, reach: false, place-at: none) = {
  figure(layout-mark(reach: reach) + body, caption: caption, kind: image, placement: place-at)
}

// A table with a header row, ruled like the rest of the document.
// Only a long table may run over to the next page.
#let grid-table(columns, header, reach: true, size: 9pt, aligns: left, caption: none, ..rows) = {
  let cells = rows.pos().flatten()
  let long = cells.len() / header.len() > 17
  let t = {
    set text(size: size)
    set par(justify: false, leading: 0.55em)
    table(
      columns: columns,
      align: aligns,
      inset: (x: 6pt, y: 4.5pt),
      stroke: (x, y) => (bottom: if y == 0 { 0.8pt + navy } else { 0.4pt + rule }, top: if y == 0 { 0.8pt + navy }),
      fill: (x, y) => if y == 0 { shade },
      table.header(..header.map(h => text(weight: "bold", fill: navy, h))),
      ..cells,
    )
  }
  if caption == none { return if reach { wide(t) } else { t } }
  figure(layout-mark(reach: reach, long: long) + t, caption: caption, kind: table)
}

// Numbered steps.
#let steps(..items) = enum(..items, numbering: n => text(weight: "bold", fill: navy, [#n.]), spacing: 0.75em, tight: false)

#let caution(body) = block(width: 100%, stroke: 1pt + navy, inset: 10pt, breakable: false, spacing: 1.2em, {
  align(center, text(weight: "bold", fill: navy, [CAUTION]))
  v(-4pt)
  body
})

#let documentation(body) = {
  set document(title: "Aerowright Documentation", author: "Marsaad Khan")
  set text(font: "Arial", size: 10pt, fill: ink, lang: "en", region: "gb", hyphenate: false)
  set par(leading: 0.68em, spacing: 0.95em, justify: false)
  show math.equation: set text(font: "New Computer Modern Math", size: 10.5pt)
  set math.equation(numbering: "(1)")

  set heading(numbering: "1.1")
  show heading: it => {
    let (size, above, below) = if it.level == 1 { (18pt, 0pt, 16pt) } else if it.level == 2 { (12.5pt, 20pt, 9pt) } else { (10pt, 14pt, 7pt) }
    let number = if it.numbering != none { counter(heading).display(it.numbering) }
    block(above: above, below: below, sticky: true, pad(left: -hang, {
      set text(size: size, weight: "bold", fill: navy)
      grid(columns: (hang, 1fr), if number != none { number }, it.body)
      if it.level == 1 { v(-6pt); line(length: 100%, stroke: 1.2pt + navy) }
    }))
  }
  show heading.where(level: 1): it => { pagebreak(weak: true); it }

  set figure(gap: 7pt)
  show figure: it => {
    set align(left)
    let mark = it.body.children.first().value
    set block(breakable: mark.long)
    if mark.reach { wide(it) } else { it }
  }
  show figure: set block(spacing: 1.5em)
  show figure.where(kind: table): set figure.caption(position: top)
  show figure.caption: it => block(sticky: true, width: 100%, align(left, {
    set text(size: 9pt)
    text(weight: "bold", fill: navy, [#it.supplement #context it.counter.display(it.numbering)])
    h(8pt)
    it.body
  }))

  show ref: set text(fill: sky)
  show link: set text(fill: sky)
  set list(marker: text(fill: navy, [•]), spacing: 0.6em, indent: 0pt)
  body
}

#let page-setup(body, numbering-style: "1") = {
  set page(
    paper: "us-letter",
    margin: (left: 0.9in + hang, right: 0.9in, top: 1.05in, bottom: 0.95in),
    numbering: numbering-style,
    header: wide({
      set text(size: 8.5pt, fill: grey)
      grid(columns: (1fr, auto), [Aerowright Documentation], context {
        let here-page = here().page()
        let all = query(heading.where(level: 1))
        let on = all.filter(h => h.location().page() == here-page)
        let before = all.filter(h => h.location().page() < here-page)
        let h = if on.len() > 0 { on.first() } else if before.len() > 0 { before.last() }
        if h != none { h.body }
      })
      v(-5pt)
      line(length: 100%, stroke: 0.5pt + rule)
    }),
    footer: wide({
      set text(size: 8.5pt, fill: grey)
      line(length: 100%, stroke: 0.5pt + rule)
      v(-5pt)
      grid(columns: (1fr, 1fr, 1fr), align: (left, center, right),
        [#doc-number, Revision #revision], [Aerowright #app-version], context counter(page).display(numbering-style))
    }),
  )
  body
}

#let make-index() = context {
  let pages = (:)
  for m in query(<idx>) {
    let p = counter(page).at(m.location()).first()
    let list = pages.at(m.value, default: ())
    if list.all(e => e.p != p) { list.push((p: p, loc: m.location())) }
    pages.insert(m.value, list)
  }
  let terms = pages.keys().sorted(key: k => lower(k))
  set text(size: 8.5pt)
  set par(leading: 0.5em, spacing: 0.55em)
  columns(4, gutter: 14pt, {
    let letter = ""
    for t in terms {
      let first = upper(t.first())
      if first != letter {
        letter = first
        block(above: 1.1em, below: 0.6em, sticky: true, text(weight: "bold", fill: navy, letter))
      }
      block(par(hanging-indent: 10pt, {
        t
        [, ]
        pages.at(t).map(e => link(e.loc, str(e.p))).join(", ")
      }))
    }
  })
}
