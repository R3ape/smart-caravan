import SwiftUI

private func vanBody(_ path: inout Path) {
    path.move(to: CGPoint(x: 30, y: 140))
    path.addLine(to: CGPoint(x: 30, y: 95))
    path.addCurve(to: CGPoint(x: 100, y: 48), control1: CGPoint(x: 30, y: 60), control2: CGPoint(x: 62, y: 48))
    path.addLine(to: CGPoint(x: 185, y: 48))
    path.addCurve(to: CGPoint(x: 246, y: 115), control1: CGPoint(x: 228, y: 48), control2: CGPoint(x: 246, y: 82))
    path.addLine(to: CGPoint(x: 246, y: 140))
    path.closeSubpath()
}

private extension GraphicsContext {
    func shape(_ path: Path, _ fill: Color) {
        self.fill(path, with: .color(fill))
        stroke(path, with: .color(.primary), style: StrokeStyle(lineWidth: 3, lineJoin: .round))
    }

    func box(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ radius: CGFloat, _ fill: Color) {
        shape(Path(roundedRect: CGRect(x: x, y: y, width: w, height: h), cornerRadius: radius), fill)
    }

    func wheel(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat) {
        shape(Path(ellipseIn: CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r)), Color.card)
    }

    func line(_ from: CGPoint, _ to: CGPoint, _ color: Color) {
        stroke(Path { $0.move(to: from); $0.addLine(to: to) }, with: .color(color),
               style: StrokeStyle(lineWidth: 3, lineCap: .round))
    }

    func label(_ text: String, _ x: CGFloat, _ y: CGFloat, big: Bool, anchor: UnitPoint = .bottom) {
        draw(Text(text).font(.system(size: big ? 17 : 11, weight: big ? .medium : .regular))
            .foregroundStyle(big ? Color.primary : Color.secondary),
             at: CGPoint(x: x, y: y + 4), anchor: anchor)
    }
}

/// Der Wohnwagen mit den wichtigsten Werten; nil blendet eine Angabe aus.
struct VanOverview: View {
    let solar, water, gas, inside, outside, battery: String?
    let waterPercent, gasPercent: Double

    var body: some View {
        Canvas { context, size in
            context.scaleBy(x: size.width / 300, y: size.width / 300)
            context.shape(Path { vanBody(&$0) }, Color.brand.opacity(0.15))
            context.line(CGPoint(x: 246, y: 140), CGPoint(x: 282, y: 140), .primary)
            if solar != nil { context.box(105, 41, 70, 7, 3, Color.brand) }
            context.wheel(112, 142, 17)
            if let water {
                let level = 28 * min(max(waterPercent, 0), 100) / 100
                context.fill(Path(CGRect(x: 150, y: 132 - level, width: 44, height: level)), with: .color(Color.brand))
                context.stroke(Path(roundedRect: CGRect(x: 150, y: 104, width: 44, height: 28), cornerRadius: 3),
                               with: .color(.primary), lineWidth: 2)
                context.label(water, 172, 85, big: true)
                context.label(tr("Wasser"), 172, 99, big: false)
            }
            if let gas {
                context.box(255, 112, 17, 27, 6, Color.card)
                let level = 23 * min(max(gasPercent, 0), 100) / 100
                context.fill(Path(CGRect(x: 257, y: 137 - level, width: 13, height: level)), with: .color(Color.brand))
                context.label(gas, 270, 86, big: true)
                context.label(tr("Gas"), 270, 100, big: false)
            }
            if let solar {
                context.label(tr("Solar"), 140, 14, big: false)
                context.label(solar, 140, 33, big: true)
            }
            if let inside {
                context.label(inside, 80, 86, big: true)
                context.label(tr("Innen"), 80, 100, big: false)
            }
            if let outside { context.label(tr("Außen") + " \(outside)", 22, 180, big: false, anchor: .bottomLeading) }
            if let battery { context.label(tr("Batterie") + " \(battery)", 282, 180, big: false, anchor: .bottomTrailing) }
        }
        .aspectRatio(300 / 190, contentMode: .fit)
        .accessibilityElement()
        .accessibilityLabel([tr("Wohnwagen"), solar.map { tr("Solar") + " \($0)" }, water.map { tr("Wasser") + " \($0)" },
                             gas.map { tr("Gas") + " \($0)" }, inside.map { tr("Innen") + " \($0)" },
                             outside.map { tr("Außen") + " \($0)" }, battery.map { tr("Batterie") + " \($0)" }]
            .compactMap { $0 }.joined(separator: ", "))
    }
}

/// Geneigt als Wasserwaage: von hinten (Raeder) oder von der Seite (Stuetzrad).
struct VanTilt: View {
    let rear: Bool
    let degrees: Double
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        ZStack {
            Canvas { context, size in
                context.scaleBy(x: size.width / 300, y: size.width / 300)
                context.line(CGPoint(x: 25, y: 100), CGPoint(x: 275, y: 100), Color(.separator))
            }
            Canvas { context, size in
                context.scaleBy(x: size.width / 300, y: size.width / 300)
                if rear {
                    context.box(98, 18, 104, 64, 18, Color.brand.opacity(0.15))
                    context.box(102, 78, 16, 18, 4, .primary)
                    context.box(182, 78, 16, 18, 4, .primary)
                } else {
                    var side = context
                    side.translateBy(x: 168, y: 84)
                    side.scaleBy(x: 0.8, y: 0.8)
                    side.translateBy(x: -138, y: -140)
                    side.shape(Path { vanBody(&$0) }, Color.brand.opacity(0.15))
                    side.line(CGPoint(x: 246, y: 140), CGPoint(x: 290, y: 140), .primary)
                    side.wheel(120, 142, 15)
                }
            }
            .rotationEffect(.degrees(min(max(degrees, -10), 10)), anchor: UnitPoint(x: 0.5, y: 84.0 / 110))
            .animation(reduceMotion ? nil : .spring(duration: 0.45, bounce: 0), value: degrees)
        }
        .aspectRatio(300 / 110, contentMode: .fit)
        .accessibilityHidden(true)
    }
}
