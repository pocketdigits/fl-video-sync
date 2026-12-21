// Instagram-Reel (1080x1920, 30 fps) für FL Video Sync.
// Bauen + rendern:  Promo/render.sh   → Promo/FL-Video-Sync-Reel.mp4
// Vorschaubilder:   promo <out.mp4> <preview-ordner> <t1,t2,...>
import AppKit
import AVFoundation
import CoreText
import VideoToolbox

let W = 1080.0, H = 1920.0, FPS = 30
// Ausschnitte aus der echten Bildschirmaufnahme in FL Studio (Promo/FL-Aufnahme.mov, Sekunden)
struct Seg { let src0: Double, src1: Double, title: String, sub: String }
let segs = [Seg(src0: 0.5, src1: 5.6, title: "▶  Play", sub: "The picture follows the playhead."),
            Seg(src0: 6.9, src1: 10.8, title: "↔  Scrub", sub: "Drag the playhead. Every frame follows."),
            Seg(src0: 11.4, src1: 16.0, title: "⤳  Jump", sub: "Click anywhere. Right frame, instantly."),
            Seg(src0: 19.4, src1: 21.8, title: "■  Stop", sub: "FL jumps back, and so does the picture.")]
let demoStart = 7.8
let demoDur = segs.reduce(0.0) { $0 + $1.src1 - $1.src0 }
let featStart = demoStart + demoDur
let ctaStart = featStart + 4.6
let DUR = ctaStart + 3.6
let CTA = "DM for the download"          // Text des Abschluss-Buttons

// ---------- Farben ----------
func hex(_ v: UInt32, _ a: Double = 1) -> CGColor {
    CGColor(red: Double((v >> 16) & 255) / 255, green: Double((v >> 8) & 255) / 255,
            blue: Double(v & 255) / 255, alpha: a)
}
let bg0 = hex(0x101115), bg1 = hex(0x1c1d21), panel = hex(0x26282e), panel2 = hex(0x30333a)
let accent = hex(0x4fa3ff), purple = hex(0x9b6bff), orange = hex(0xff9f43), green = hex(0x3ddc84), red = hex(0xff5a5f)
let white = hex(0xffffff), grey = hex(0xa4a8b3), dim = hex(0x6b6f7a)

// ---------- Mathe ----------
func clamp(_ x: Double, _ a: Double = 0, _ b: Double = 1) -> Double { min(max(x, a), b) }
func prog(_ t: Double, _ a: Double, _ b: Double) -> Double { clamp((t - a) / (b - a)) }
func easeOut(_ x: Double) -> Double { 1 - pow(1 - x, 3) }
func easeInOut(_ x: Double) -> Double { x < 0.5 ? 4 * x * x * x : 1 - pow(-2 * x + 2, 3) / 2 }
func lerp(_ a: Double, _ b: Double, _ x: Double) -> Double { a + (b - a) * x }
func backOut(_ x: Double) -> Double { let c1 = 1.70158, c3 = c1 + 1; return 1 + c3 * pow(x - 1, 3) + c1 * pow(x - 1, 2) }

// ---------- Zeichnen ----------
var ctx: CGContext!

func fill(_ r: CGRect, _ c: CGColor, radius: Double = 0) {
    ctx.setFillColor(c)
    if radius > 0 { ctx.addPath(CGPath(roundedRect: r, cornerWidth: radius, cornerHeight: radius, transform: nil)); ctx.fillPath() }
    else { ctx.fill(r) }
}
func stroke(_ r: CGRect, _ c: CGColor, radius: Double = 0, width: Double = 2) {
    ctx.setStrokeColor(c); ctx.setLineWidth(width)
    ctx.addPath(CGPath(roundedRect: r, cornerWidth: radius, cornerHeight: radius, transform: nil)); ctx.strokePath()
}
func circle(_ cx: Double, _ cy: Double, _ r: Double, _ c: CGColor) {
    ctx.setFillColor(c); ctx.fillEllipse(in: CGRect(x: cx - r, y: cy - r, width: 2 * r, height: 2 * r))
}
func line(_ x1: Double, _ y1: Double, _ x2: Double, _ y2: Double, _ c: CGColor, _ w: Double) {
    ctx.setStrokeColor(c); ctx.setLineWidth(w); ctx.setLineCap(.round)
    ctx.move(to: CGPoint(x: x1, y: y1)); ctx.addLine(to: CGPoint(x: x2, y: y2)); ctx.strokePath()
}
enum Align { case left, center, right }
@discardableResult
func text(_ s: String, _ x: Double, _ y: Double, _ size: Double, _ weight: NSFont.Weight = .regular,
          _ color: CGColor = white, _ align: Align = .left, mono: Bool = false, kern: Double = 0) -> Double {
    let font = mono ? NSFont.monospacedSystemFont(ofSize: size, weight: weight) : NSFont.systemFont(ofSize: size, weight: weight)
    let attr = NSAttributedString(string: s, attributes: [
        .font: font, NSAttributedString.Key(kCTForegroundColorAttributeName as String): color, .kern: kern])
    let ln = CTLineCreateWithAttributedString(attr)
    let w = CTLineGetTypographicBounds(ln, nil, nil, nil)
    var xx = x
    if align == .center { xx -= w / 2 } else if align == .right { xx -= w }
    ctx.saveGState()
    ctx.textMatrix = CGAffineTransform(scaleX: 1, y: -1)
    ctx.textPosition = CGPoint(x: xx, y: y + font.ascender)
    CTLineDraw(ln, ctx)
    ctx.restoreGState()
    return w
}
/// Ein- und Ausblenden mit leichtem Hochgleiten
func withAppear(_ t: Double, _ start: Double, _ dur: Double = 0.45, dy: Double = 40, _ draw: () -> Void) {
    let p = easeOut(prog(t, start, start + dur))
    if p <= 0 { return }
    ctx.saveGState(); ctx.setAlpha(p); ctx.translateBy(x: 0, y: (1 - p) * dy); draw(); ctx.restoreGState()
}
/// Szene nur im Fenster [a,b] mit Überblendung zeichnen
func scene(_ t: Double, _ a: Double, _ b: Double, fade: Double = 0.3, last: Bool = false, _ draw: (Double) -> Void) {
    if t < a || t > b { return }
    let inA = prog(t, a, a + fade), outA = last ? 1 : 1 - prog(t, b - fade, b)
    ctx.saveGState(); ctx.setAlpha(min(inA, outA)); draw(t - a); ctx.restoreGState()
}
func linearGradient(_ r: CGRect, _ c1: CGColor, _ c2: CGColor, vertical: Bool = true) {
    let g = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: [c1, c2] as CFArray, locations: [0, 1])!
    ctx.saveGState(); ctx.clip(to: r)
    ctx.drawLinearGradient(g, start: CGPoint(x: r.minX, y: r.minY),
                           end: vertical ? CGPoint(x: r.minX, y: r.maxY) : CGPoint(x: r.maxX, y: r.minY), options: [])
    ctx.restoreGState()
}
func glow(_ cx: Double, _ cy: Double, _ r: Double, _ c: CGColor) {
    let g = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: [c, c.copy(alpha: 0)!] as CFArray, locations: [0, 1])!
    ctx.drawRadialGradient(g, startCenter: CGPoint(x: cx, y: cy), startRadius: 0,
                           endCenter: CGPoint(x: cx, y: cy), endRadius: r, options: [])
}

// ---------- Bausteine ----------
func logoIcon(_ cx: Double, _ cy: Double, _ s: Double) {
    let r = CGRect(x: cx - s / 2, y: cy - s / 2, width: s, height: s)
    ctx.saveGState()
    ctx.addPath(CGPath(roundedRect: r, cornerWidth: s * 0.24, cornerHeight: s * 0.24, transform: nil)); ctx.clip()
    linearGradient(r, accent, purple, vertical: false)
    ctx.restoreGState()
    // Play-Dreieck
    ctx.setFillColor(white)
    ctx.move(to: CGPoint(x: cx - s * 0.16, y: cy - s * 0.26))
    ctx.addLine(to: CGPoint(x: cx + s * 0.24, y: cy - s * 0.04))
    ctx.addLine(to: CGPoint(x: cx - s * 0.16, y: cy + s * 0.18)); ctx.closePath(); ctx.fillPath()
    // Wellenform darunter
    let bars = [0.3, 0.7, 1.0, 0.55, 0.85, 0.4, 0.65]
    for (i, b) in bars.enumerated() {
        let x = cx - s * 0.27 + Double(i) * s * 0.09
        line(x, cy + s * 0.31 - b * s * 0.06, x, cy + s * 0.31 + b * s * 0.06, white.copy(alpha: 0.9)!, s * 0.035)
    }
}

/// Synthetisches „Video“: Ball springt, trifft im Sekundentakt auf den Boden
func videoContent(_ r: CGRect, _ pos: Double) {
    ctx.saveGState(); ctx.clip(to: r)
    let hue = 0.58 + 0.06 * sin(pos * 0.7)
    let top = NSColor(hue: hue, saturation: 0.55, brightness: 0.35, alpha: 1).cgColor
    let bot = NSColor(hue: hue + 0.08, saturation: 0.45, brightness: 0.18, alpha: 1).cgColor
    linearGradient(r, top, bot)
    let ground = r.minY + r.height * 0.78
    fill(CGRect(x: r.minX, y: ground, width: r.width, height: r.maxY - ground), hex(0x0d0f14, 0.85))
    line(r.minX, ground, r.maxX, ground, white.copy(alpha: 0.25)!, 2)
    // Sterne / Parallaxe
    for i in 0..<14 {
        let sx = r.minX + (Double(i) * 137.0 + pos * -40).truncatingRemainder(dividingBy: r.width + 40)
        let xx = sx < r.minX ? sx + r.width + 40 : sx
        circle(xx, r.minY + 30 + Double((i * 53) % 180), 2.2, white.copy(alpha: 0.5)!)
    }
    // Ball
    let bx = r.minX + 80 + (pos / 8.0) * (r.width - 160)
    let by = ground - 26 - abs(sin(.pi * pos)) * r.height * 0.5
    let frac = pos - floor(pos)
    let impact = min(frac, 1 - frac)
    if impact < 0.12 && pos > 0.05 {     // Ring beim Aufprall
        let k = impact / 0.12
        ctx.setStrokeColor(orange.copy(alpha: 1 - k)!); ctx.setLineWidth(4)
        let rr = 30 + (1 - k) * 0 + k * 50
        ctx.strokeEllipse(in: CGRect(x: bx - rr, y: ground - rr * 0.35, width: 2 * rr, height: rr * 0.7))
    }
    glow(bx, by, 70, orange.copy(alpha: 0.45)!)
    circle(bx, by, 26, orange)
    // Timecode im Bild
    let f = Int((pos * 30).rounded(.down))
    let tc = String(format: "00:00:%02d:%02d", f / 30, f % 30)
    fill(CGRect(x: r.minX + 20, y: r.maxY - 64, width: 250, height: 44), hex(0x000000, 0.55), radius: 8)
    text(tc, r.minX + 34, r.maxY - 58, 28, .semibold, white, mono: true)
    text("VIDEO", r.maxX - 24, r.minY + 20, 22, .bold, white.copy(alpha: 0.55)!, .right, kern: 3)
    ctx.restoreGState()
}

func pluginWindow(_ x: Double, _ y: Double, _ pos: Double) {
    let w = 960.0
    let win = CGRect(x: x, y: y, width: w, height: 50 + 540 + 84)
    ctx.saveGState(); ctx.setShadow(offset: CGSize(width: 0, height: 20), blur: 50, color: hex(0x000000, 0.6))
    fill(win, panel, radius: 18); ctx.restoreGState()
    // Titelleiste
    for (i, c) in [hex(0xff5f57), hex(0xfebc2e), hex(0x28c840)].enumerated() { circle(x + 28 + Double(i) * 26, y + 25, 8, c) }
    text("FL Video Sync", x + w / 2, y + 12, 24, .semibold, grey, .center)
    videoContent(CGRect(x: x, y: y + 50, width: w, height: 540), pos)
    // Leiste unten
    let by = y + 50 + 540, cy = by + 42
    fill(CGRect(x: x, y: by, width: w, height: 84), bg1)
    fill(CGRect(x: x + 16, y: cy - 24, width: 170, height: 48), accent, radius: 10)
    text("Load video", x + 101, cy - 15, 24, .semibold, white, .center)
    text("Clip start", x + 202, cy - 14, 22, .regular, grey)
    fill(CGRect(x: x + 306, y: cy - 22, width: 124, height: 44), panel2, radius: 8)
    text("0:00.000", x + 368, cy - 14, 22, .medium, white, .center, mono: true)
    for (i, s) in ["‹", "›"].enumerated() {
        fill(CGRect(x: x + 440 + Double(i) * 46, y: cy - 22, width: 40, height: 44), panel2, radius: 8)
        text(s, x + 460 + Double(i) * 46, cy - 19, 28, .semibold, white, .center)
    }
    fill(CGRect(x: x + 546, y: cy - 22, width: 236, height: 44), panel2, radius: 8)
    text("Frame-accurate  ▾", x + 664, cy - 14, 22, .medium, white, .center)
    fill(CGRect(x: x + 798, y: cy - 13, width: 26, height: 26), accent, radius: 6)
    line(x + 804, cy, x + 809, cy + 6, white, 3); line(x + 809, cy + 6, x + 819, cy - 6, white, 3)
    text("Audio", x + 834, cy - 14, 22, .medium, white)
}

let tlRange = 8.0
func timeline(_ x: Double, _ y: Double, _ pos: Double, cursor: Bool) {
    let w = 960.0, h = 400.0
    fill(CGRect(x: x, y: y, width: w, height: h), panel, radius: 18)
    let x0 = x + 170, tw = w - 170 - 24
    func px(_ s: Double) -> Double { x0 + s / tlRange * tw }
    // Lineal
    for s in 0...8 {
        let xx = px(Double(s))
        line(xx, y + 18, xx, y + 44, dim, 2)
        text("\(s)s", s == 8 ? xx - 6 : xx + 6, y + 14, 20, .medium, grey, s == 8 ? .right : .left)
        line(xx, y + 56, xx, y + h - 16, hex(0xffffff, 0.05), 2)
    }
    let rows: [(String, CGColor)] = [("Video audio", accent), ("Impacts", orange), ("Music", purple)]
    for (i, row) in rows.enumerated() {
        let ry = y + 62 + Double(i) * 110
        text(row.0, x + 22, ry + 36, 24, .semibold, grey)
        if i == 0 {
            let clip = CGRect(x: px(0), y: ry + 8, width: tw, height: 88)
            fill(clip, row.1.copy(alpha: 0.28)!, radius: 8)
            var k = 0.0
            while k < tw { let a = (0.35 + 0.65 * abs(sin(k * 0.071) * cos(k * 0.023))) * 32
                line(clip.minX + k, clip.midY - a, clip.minX + k, clip.midY + a, row.1.copy(alpha: 0.8)!, 2); k += 6 }
        } else if i == 1 {
            for s in 1...7 { fill(CGRect(x: px(Double(s)) - 2, y: ry + 8, width: 42, height: 88), row.1.copy(alpha: 0.85)!, radius: 6) }
        } else {
            fill(CGRect(x: px(0.5), y: ry + 8, width: px(7.6) - px(0.5), height: 88), row.1.copy(alpha: 0.45)!, radius: 8)
            for n in 0..<28 { let nx = px(0.7) + Double(n) * (px(7.4) - px(0.7)) / 28
                fill(CGRect(x: nx, y: ry + 24 + Double((n * 37) % 50), width: 18, height: 8), white.copy(alpha: 0.6)!, radius: 3) }
        }
    }
    // Playhead
    let hx = px(pos)
    line(hx, y + 50, hx, y + h - 12, accent, 4)
    ctx.setFillColor(accent)
    ctx.move(to: CGPoint(x: hx - 14, y: y + 40)); ctx.addLine(to: CGPoint(x: hx + 14, y: y + 40))
    ctx.addLine(to: CGPoint(x: hx, y: y + 58)); ctx.closePath(); ctx.fillPath()
    if cursor {   // Mauszeiger beim Scrubben
        let cx = hx + 4, cy = y + 34
        ctx.setFillColor(white); ctx.setStrokeColor(hex(0x000000)); ctx.setLineWidth(2)
        ctx.move(to: CGPoint(x: cx, y: cy)); ctx.addLine(to: CGPoint(x: cx, y: cy + 40))
        ctx.addLine(to: CGPoint(x: cx + 11, y: cy + 30)); ctx.addLine(to: CGPoint(x: cx + 19, y: cy + 46))
        ctx.addLine(to: CGPoint(x: cx + 25, y: cy + 43)); ctx.addLine(to: CGPoint(x: cx + 17, y: cy + 28))
        ctx.addLine(to: CGPoint(x: cx + 30, y: cy + 28)); ctx.closePath(); ctx.drawPath(using: .fillStroke)
    }
}

func fmt(_ s: Double) -> String { let ms = Int((s * 1000).rounded()); return String(format: "%d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000) }

// Position der Timeline im Demo (Sekunden), t = Zeit seit Demo-Beginn
func demoPos(_ t: Double) -> Double {
    if t < 0.4 { return 0 }
    if t < 3.0 { return (t - 0.4) * 3.0 / 2.6 }
    let keys: [(Double, Double)] = [(3.0, 3.0), (3.6, 1.2), (4.3, 2.6), (5.0, 0.9), (5.4, 0.9)]
    if t < 5.4 {
        for i in 0..<(keys.count - 1) where t >= keys[i].0 && t < keys[i + 1].0 {
            return lerp(keys[i].1, keys[i + 1].1, easeInOut(prog(t, keys[i].0, keys[i + 1].0)))
        }
    }
    if t < 6.6 { return 6.5 + (t - 5.6).clamped0 }
    return 2.0 + (t - 6.8).clamped0
}
extension Double { var clamped0: Double { max(0, self) } }

// ---------- Echte Aufnahme lesen ----------
final class SourceVideo {
    let url: URL
    var reader: AVAssetReader!, out: AVAssetReaderTrackOutput!
    var start = 0.0, curBuf: CMSampleBuffer?, curT = -1.0, nextBuf: CMSampleBuffer?
    var cache: CGImage?, cacheT = -2.0
    init?(url: URL) { guard FileManager.default.fileExists(atPath: url.path) else { return nil }; self.url = url; open() }
    func open() {
        let asset = AVURLAsset(url: url)
        let track = asset.tracks(withMediaType: .video)[0]
        reader = try! AVAssetReader(asset: asset)
        out = AVAssetReaderTrackOutput(track: track, outputSettings: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA])
        reader.add(out); reader.startReading()
        nextBuf = out.copyNextSampleBuffer()
        start = nextBuf.map { CMSampleBufferGetPresentationTimeStamp($0).seconds } ?? 0
        curBuf = nil; curT = -1; cache = nil; cacheT = -2
    }
    func image(at t: Double) -> CGImage? {
        if t < curT - 0.001 { open() }
        while let nb = nextBuf, CMSampleBufferGetPresentationTimeStamp(nb).seconds - start <= t + 0.001 {
            curBuf = nb; curT = CMSampleBufferGetPresentationTimeStamp(nb).seconds - start
            nextBuf = out.copyNextSampleBuffer()
        }
        guard let cb = curBuf, let pb = CMSampleBufferGetImageBuffer(cb) else { return nil }
        if cacheT != curT {
            var img: CGImage?
            VTCreateCGImageFromCVPixelBuffer(pb, options: nil, imageOut: &img)
            cache = img; cacheT = curT
        }
        return cache
    }
}
let source = SourceVideo(url: URL(fileURLWithPath: "FL-Aufnahme.mov"))

func drawCrop(_ img: CGImage, src: CGRect, dst: CGRect, radius: Double) {
    guard let c = img.cropping(to: src) else { return }
    ctx.saveGState()
    ctx.setShadow(offset: CGSize(width: 0, height: 18), blur: 40, color: hex(0x000000, 0.6))
    fill(dst, panel, radius: radius)
    ctx.restoreGState()
    ctx.saveGState()
    ctx.addPath(CGPath(roundedRect: dst, cornerWidth: radius, cornerHeight: radius, transform: nil)); ctx.clip()
    ctx.translateBy(x: dst.minX, y: dst.maxY); ctx.scaleBy(x: 1, y: -1)
    ctx.interpolationQuality = .high
    ctx.draw(c, in: CGRect(x: 0, y: 0, width: dst.width, height: dst.height))
    ctx.restoreGState()
    stroke(dst, hex(0xffffff, 0.12), radius: radius, width: 2)
}

// ---------- Bild ----------
func render(_ t: Double) {
    // Hintergrund
    linearGradient(CGRect(x: 0, y: 0, width: W, height: H), bg0, bg1)
    glow(W * (0.3 + 0.2 * sin(t * 0.35)), H * (0.25 + 0.08 * cos(t * 0.3)), 900, accent.copy(alpha: 0.16)!)
    glow(W * (0.8 - 0.15 * sin(t * 0.3)), H * 0.8, 800, purple.copy(alpha: 0.13)!)

    // 1 — Hook
    scene(t, 0, 3.0) { s in
        withAppear(s, 0.1) { text("Making music", W / 2, 700, 96, .heavy, white, .center) }
        withAppear(s, 0.45) { text("for video", W / 2, 815, 96, .heavy, white, .center) }
        withAppear(s, 0.8) { text("in FL Studio?", W / 2, 930, 96, .heavy, accent, .center) }
        withAppear(s, 1.5) { text("Here's the missing piece.", W / 2, 1120, 42, .medium, grey, .center) }
    }
    // 2 — Problem
    scene(t, 3.0, 5.8) { s in
        withAppear(s, 0.1) { text("Still syncing", W / 2, 520, 88, .heavy, white, .center) }
        withAppear(s, 0.35) { text("video by eye?", W / 2, 625, 88, .heavy, white, .center) }
        let base = 110 + prog(s, 0.3, 3.2) * 760
        let drift = sin(s * 3.1) * 55 + prog(s, 0.6, 3.0) * 70
        for (i, item) in [("FL timeline", base, accent), ("Video player", base + drift, red)].enumerated() {
            withAppear(s, 0.6 + Double(i) * 0.15) {
                let ry = 880 + Double(i) * 170
                text(item.0, 110, ry - 50, 32, .semibold, grey)
                fill(CGRect(x: 110, y: ry, width: 860, height: 70), panel, radius: 12)
                line(item.1, ry - 8, item.1, ry + 78, item.2, 6)
            }
        }
        if s > 1.3 {
            withAppear(s, 1.3, 0.3, dy: 10) {
                let on = (Int(s * 4) % 2 == 0) ? 1.0 : 0.6
                fill(CGRect(x: W / 2 - 190, y: 1300, width: 380, height: 76), red.copy(alpha: on)!, radius: 38)
                text("OUT OF SYNC", W / 2, 1316, 38, .heavy, white, .center, kern: 2)
            }
        }
    }
    // 3 — Titel
    scene(t, 5.8, demoStart) { s in
        let p = backOut(prog(s, 0.05, 0.6))
        ctx.saveGState(); ctx.translateBy(x: W / 2, y: 760); ctx.scaleBy(x: p, y: p); ctx.translateBy(x: -W / 2, y: -760)
        glow(W / 2, 760, 260, accent.copy(alpha: 0.35)!); logoIcon(W / 2, 760, 240)
        ctx.restoreGState()
        withAppear(s, 0.4) { text("FL Video Sync", W / 2, 940, 100, .heavy, white, .center) }
        withAppear(s, 0.75) { text("Your video, locked to the", W / 2, 1090, 46, .medium, grey, .center) }
        withAppear(s, 0.9) { text("FL Studio timeline. Frame by frame.", W / 2, 1150, 46, .medium, grey, .center) }
    }
    // 4 — Demo: echte Aufnahme aus FL Studio
    scene(t, demoStart, featStart, fade: 0.25) { s in
        var acc = 0.0, idx = 0, srcT = segs[0].src0
        for (i, sg) in segs.enumerated() {
            let d = sg.src1 - sg.src0
            if s < acc + d || i == segs.count - 1 { idx = i; srcT = sg.src0 + min(max(s - acc, 0), d); break }
            acc += d
        }
        let local = s - acc
        withAppear(local, 0.0, 0.3, dy: 20) {
            text(segs[idx].title, 60, 120, 72, .heavy, white)
            text(segs[idx].sub, 60, 212, 38, .medium, grey)
        }
        if let img = source?.image(at: srcT) {
            drawCrop(img, src: CGRect(x: 745, y: 62, width: 650, height: 92), dst: CGRect(x: 220, y: 320, width: 640, height: 90.6), radius: 14)
            drawCrop(img, src: CGRect(x: 905, y: 300, width: 1060, height: 225), dst: CGRect(x: 40, y: 445, width: 1000, height: 212), radius: 18)
            drawCrop(img, src: CGRect(x: 1022, y: 536, width: 1484, height: 1075), dst: CGRect(x: 40, y: 690, width: 1000, height: 724), radius: 18)
            // Hinweis auf die Positionsanzeige des Plugins
            withAppear(s, 0.8, 0.4, dy: 0) {
                stroke(CGRect(x: 46, y: 727, width: 312, height: 42), accent, radius: 10, width: 4)
                fill(CGRect(x: 372, y: 727, width: 330, height: 42), accent, radius: 21)
                text("FL time = video time", 537, 733, 26, .bold, white, .center)
            }
        }
        text("Screen recording from FL Studio 2025", W / 2, 1450, 26, .medium, dim, .center)
    }
    // 5 — Funktionen
    scene(t, featStart, ctaStart) { s in
        withAppear(s, 0.05) { text("Built for", 80, 330, 84, .heavy, white) }
        withAppear(s, 0.2) { text("scoring to picture", 80, 430, 84, .heavy, accent) }
        let items = [("Frame-accurate sync", "Play, scrub or jump. The picture follows."),
                     ("Video audio, sample-accurate", "Plays through the plugin's mixer insert."),
                     ("Clip start to the frame", "Line up any moment of the video with 0:00."),
                     ("Pop-out window", "Put the video on a second screen."),
                     ("Saved with your project", "Video and settings come back on load.")]
        for (i, it) in items.enumerated() {
            withAppear(s, 0.6 + Double(i) * 0.4, 0.4, dy: 30) {
                let y = 640 + Double(i) * 160
                circle(124, y + 40, 40, accent.copy(alpha: 0.18)!)
                line(108, y + 41, 119, y + 53, accent, 6); line(119, y + 53, 141, y + 27, accent, 6)
                text(it.0, 196, y, 46, .bold, white)
                text(it.1, 196, y + 60, 32, .regular, grey)
            }
        }
    }
    // 6 — Abschluss
    scene(t, ctaStart, DUR, last: true) { s in
        let p = backOut(prog(s, 0.05, 0.6))
        ctx.saveGState(); ctx.translateBy(x: W / 2, y: 640); ctx.scaleBy(x: p, y: p); ctx.translateBy(x: -W / 2, y: -640)
        glow(W / 2, 640, 240, accent.copy(alpha: 0.35)!); logoIcon(W / 2, 640, 220)
        ctx.restoreGState()
        withAppear(s, 0.3) { text("FL Video Sync", W / 2, 800, 96, .heavy, white, .center) }
        withAppear(s, 0.55) { text("Plugin for FL Studio", W / 2, 935, 44, .medium, grey, .center) }
        withAppear(s, 0.7) {
            let font = NSFont.systemFont(ofSize: 34, weight: .semibold)
            let tags = ["VST3", "AU", "macOS", "Windows"]
            let widths = tags.map { ($0 as NSString).size(withAttributes: [.font: font]).width + 48 }
            var x = W / 2 - (widths.reduce(0, +) + 18 * Double(tags.count - 1)) / 2
            for (tag, tw) in zip(tags, widths) {
                fill(CGRect(x: x, y: 1030, width: tw, height: 64), panel, radius: 32)
                text(tag, x + tw / 2, 1043, 34, .semibold, white, .center)
                x += tw + 18
            }
        }
        withAppear(s, 1.0) {
            let pulse = 1 + 0.03 * sin(s * 5)
            ctx.saveGState(); ctx.translateBy(x: W / 2, y: 1218); ctx.scaleBy(x: pulse, y: pulse); ctx.translateBy(x: -W / 2, y: -1218)
            let tw = (CTA as NSString).size(withAttributes: [.font: NSFont.systemFont(ofSize: 44, weight: .bold)]).width + 110
            fill(CGRect(x: W / 2 - tw / 2, y: 1175, width: tw, height: 86), accent, radius: 43)
            text(CTA, W / 2, 1192, 44, .bold, white, .center)
            ctx.restoreGState()
        }
        withAppear(s, 1.2) { text("FL Studio is a trademark of Image-Line. Not affiliated.", W / 2, 1500, 22, .regular, dim, .center) }
    }
}

// ---------- Ausgabe ----------
func makeContext(_ data: UnsafeMutableRawPointer?, _ bpr: Int) -> CGContext {
    let c = CGContext(data: data, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: bpr,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!,
                      bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
    c.translateBy(x: 0, y: H); c.scaleBy(x: 1, y: -1)
    return c
}

let args = CommandLine.arguments

// Ton aus der FL-Aufnahme an die Demo-Stellen legen: promo --mux <video.mp4> <aufnahme.mov> <out.mp4>
if args.count > 4 && args[1] == "--mux" {
    let out = URL(fileURLWithPath: args[4]); try? FileManager.default.removeItem(at: out)
    let audioURL = out.deletingLastPathComponent().appendingPathComponent(".build/reel-ton.m4a")
    try? FileManager.default.removeItem(at: audioURL)
    // Tonspur zusammensetzen (leiser, da die Aufnahme sehr laut ist)
    let src = try! AVAudioFile(forReading: URL(fileURLWithPath: args[3]))
    let fmt = src.processingFormat, sr = fmt.sampleRate
    let total = AVAudioFrameCount(DUR * sr)
    let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: total)!
    buf.frameLength = total
    for ch in 0..<Int(fmt.channelCount) { memset(buf.floatChannelData![ch], 0, Int(total) * 4) }
    var pos = demoStart
    for sg in segs {
        let n = AVAudioFrameCount((sg.src1 - sg.src0) * sr)
        let tmp = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: n)!
        src.framePosition = AVAudioFramePosition(sg.src0 * sr)
        try? src.read(into: tmp, frameCount: n)
        let at = Int(pos * sr)
        for ch in 0..<Int(fmt.channelCount) {
            for i in 0..<Int(tmp.frameLength) where at + i < Int(total) {
                buf.floatChannelData![ch][at + i] = tmp.floatChannelData![ch][i] * 0.45
            }
        }
        pos += sg.src1 - sg.src0
    }
    do {
        let af = try AVAudioFile(forWriting: audioURL, settings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: sr,
                                                                 AVNumberOfChannelsKey: fmt.channelCount, AVEncoderBitRateKey: 192000])
        try af.write(from: buf)
    } catch { print("Ton schreiben fehlgeschlagen: \(error)"); exit(1) }
    // Bild + Ton zusammenführen (ohne neu zu kodieren)
    let v = AVURLAsset(url: URL(fileURLWithPath: args[2])), a = AVURLAsset(url: audioURL)
    let comp = AVMutableComposition()
    let range = CMTimeRange(start: .zero, duration: v.duration)
    try! comp.addMutableTrack(withMediaType: .video, preferredTrackID: kCMPersistentTrackID_Invalid)!
        .insertTimeRange(range, of: v.tracks(withMediaType: .video)[0], at: .zero)
    let aRange = CMTimeRange(start: .zero, duration: CMTimeMinimum(a.duration, v.duration))
    try! comp.addMutableTrack(withMediaType: .audio, preferredTrackID: kCMPersistentTrackID_Invalid)!
        .insertTimeRange(aRange, of: a.tracks(withMediaType: .audio)[0], at: .zero)
    let ex = AVAssetExportSession(asset: comp, presetName: AVAssetExportPresetPassthrough)!
    ex.outputURL = out; ex.outputFileType = .mp4
    let sem = DispatchSemaphore(value: 0); ex.exportAsynchronously { sem.signal() }; sem.wait()
    print(ex.status == .completed ? "Mit Ton: \(out.path)" : "Export fehlgeschlagen")
    exit(ex.status == .completed ? 0 : 1)
}

// Demo-Clip für FL Studio: promo --clip <out.mp4>  (1920x1080, 8 s, Ball + Aufprall-Schläge)
if args.count > 2 && args[1] == "--clip" {
    let cw = 1920, chh = 1080, secs = 8.0
    let out = URL(fileURLWithPath: args[2])
    let tmpV = out.deletingPathExtension().appendingPathExtension("v.mov")
    let tmpA = out.deletingPathExtension().appendingPathExtension("a.m4a")
    for u in [out, tmpV, tmpA] { try? FileManager.default.removeItem(at: u) }
    // Ton: dumpfer Schlag bei jeder vollen Sekunde (Ball trifft den Boden)
    let sr = 48000.0
    let fmt = AVAudioFormat(standardFormatWithSampleRate: sr, channels: 2)!
    let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: AVAudioFrameCount(secs * sr))!
    buf.frameLength = buf.frameCapacity
    for i in 0..<Int(buf.frameLength) {
        let t = Double(i) / sr
        let k = round(t), dt = t - k
        var v = 0.0
        if k >= 1 && k <= 7 && dt >= 0 && dt < 0.4 {
            v = sin(2 * .pi * (55 + 90 * exp(-dt * 30)) * dt) * exp(-dt * 9) * 0.8
            if dt < 0.012 { v += (Double.random(in: -1...1)) * 0.5 * (1 - dt / 0.012) }
        }
        buf.floatChannelData![0][i] = Float(v); buf.floatChannelData![1][i] = Float(v)
    }
    let af = try! AVAudioFile(forWriting: tmpA, settings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: sr, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: 192000])
    try! af.write(from: buf)
    af.close()
    // Bild
    let w = try! AVAssetWriter(outputURL: tmpV, fileType: .mov)
    let inp = AVAssetWriterInput(mediaType: .video, outputSettings: [
        AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: cw, AVVideoHeightKey: chh,
        AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: 10_000_000, AVVideoMaxKeyFrameIntervalKey: 15]])
    let ad = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: inp, sourcePixelBufferAttributes: [
        kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA,
        kCVPixelBufferWidthKey as String: cw, kCVPixelBufferHeightKey as String: chh])
    w.add(inp); w.startWriting(); w.startSession(atSourceTime: .zero)
    for f in 0..<Int(secs * 30) {
        while !inp.isReadyForMoreMediaData { usleep(2000) }
        var pb: CVPixelBuffer?
        CVPixelBufferPoolCreatePixelBuffer(nil, ad.pixelBufferPool!, &pb)
        CVPixelBufferLockBaseAddress(pb!, [])
        ctx = CGContext(data: CVPixelBufferGetBaseAddress(pb!), width: cw, height: chh, bitsPerComponent: 8,
                        bytesPerRow: CVPixelBufferGetBytesPerRow(pb!), space: CGColorSpace(name: CGColorSpace.sRGB)!,
                        bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
        ctx.translateBy(x: 0, y: Double(chh)); ctx.scaleBy(x: 1, y: -1)
        // videoContent ist für 960x540 ausgelegt → 2x skalieren
        ctx.scaleBy(x: 2, y: 2)
        videoContent(CGRect(x: 0, y: 0, width: 960, height: 540), Double(f) / 30)
        CVPixelBufferUnlockBaseAddress(pb!, [])
        ad.append(pb!, withPresentationTime: CMTime(value: CMTimeValue(f), timescale: 30))
    }
    inp.markAsFinished()
    let s1 = DispatchSemaphore(value: 0); w.finishWriting { s1.signal() }; s1.wait()
    // Zusammenführen
    let comp = AVMutableComposition()
    let va = AVURLAsset(url: tmpV), aa = AVURLAsset(url: tmpA)
    let range = CMTimeRange(start: .zero, duration: CMTime(seconds: secs, preferredTimescale: 600))
    try! comp.addMutableTrack(withMediaType: .video, preferredTrackID: kCMPersistentTrackID_Invalid)!
        .insertTimeRange(range, of: va.tracks(withMediaType: .video)[0], at: .zero)
    try! comp.addMutableTrack(withMediaType: .audio, preferredTrackID: kCMPersistentTrackID_Invalid)!
        .insertTimeRange(range, of: aa.tracks(withMediaType: .audio)[0], at: .zero)
    let ex = AVAssetExportSession(asset: comp, presetName: AVAssetExportPresetPassthrough)!
    ex.outputURL = out; ex.outputFileType = .mp4
    let s2 = DispatchSemaphore(value: 0); ex.exportAsynchronously { s2.signal() }; s2.wait()
    if ex.status != .completed {   // Passthrough mit WAV klappt nicht immer → neu kodieren
        let ex2 = AVAssetExportSession(asset: comp, presetName: AVAssetExportPresetHighestQuality)!
        ex2.outputURL = out; ex2.outputFileType = .mp4
        let s3 = DispatchSemaphore(value: 0); ex2.exportAsynchronously { s3.signal() }; s3.wait()
        print("Export:", ex2.status == .completed ? "ok" : "Fehler")
    }
    for u in [tmpV, tmpA] { try? FileManager.default.removeItem(at: u) }
    print("Clip: \(out.path)")
    exit(0)
}
let outURL = URL(fileURLWithPath: args.count > 1 ? args[1] : "FL-Video-Sync-Reel.mp4")

if args.count > 3 {   // Vorschaubilder
    let dir = URL(fileURLWithPath: args[2])
    for ts in args[3].split(separator: ",") {
        let t = Double(ts)!
        ctx = makeContext(nil, 0); render(t)
        let img = ctx.makeImage()!
        let dest = CGImageDestinationCreateWithURL(dir.appendingPathComponent("t\(ts).png") as CFURL, "public.png" as CFString, 1, nil)!
        CGImageDestinationAddImage(dest, img, nil); CGImageDestinationFinalize(dest)
    }
    exit(0)
}

try? FileManager.default.removeItem(at: outURL)
let writer = try! AVAssetWriter(outputURL: outURL, fileType: .mp4)
let input = AVAssetWriterInput(mediaType: .video, outputSettings: [
    AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: Int(W), AVVideoHeightKey: Int(H),
    AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: 12_000_000,
                                      AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
                                      AVVideoMaxKeyFrameIntervalKey: FPS]])
input.expectsMediaDataInRealTime = false
let adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: input, sourcePixelBufferAttributes: [
    kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA,
    kCVPixelBufferWidthKey as String: Int(W), kCVPixelBufferHeightKey as String: Int(H)])
writer.add(input)
writer.startWriting(); writer.startSession(atSourceTime: .zero)

let frames = Int(DUR * Double(FPS))
for f in 0..<frames {
    while !input.isReadyForMoreMediaData { usleep(2000) }
    var pb: CVPixelBuffer?
    CVPixelBufferPoolCreatePixelBuffer(nil, adaptor.pixelBufferPool!, &pb)
    CVPixelBufferLockBaseAddress(pb!, [])
    ctx = makeContext(CVPixelBufferGetBaseAddress(pb!), CVPixelBufferGetBytesPerRow(pb!))
    render(Double(f) / Double(FPS))
    CVPixelBufferUnlockBaseAddress(pb!, [])
    adaptor.append(pb!, withPresentationTime: CMTime(value: CMTimeValue(f), timescale: CMTimeScale(FPS)))
}
input.markAsFinished()
let sem = DispatchSemaphore(value: 0)
writer.finishWriting { sem.signal() }
sem.wait()
print(writer.status == .completed ? "Fertig: \(outURL.path) (\(frames) Bilder)" : "Fehler: \(String(describing: writer.error))")
