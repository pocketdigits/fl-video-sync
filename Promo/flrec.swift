// Nimmt nur die Fenster von FL Studio auf (Bild + Ton), ohne andere Apps.
// Aufruf: flrec <out.mov> <sekunden>
import AVFoundation
import ScreenCaptureKit

final class Rec: NSObject, SCStreamOutput {
    let writer: AVAssetWriter
    let vIn: AVAssetWriterInput
    let aIn: AVAssetWriterInput
    var started = false
    let q = DispatchQueue(label: "rec")

    init(url: URL, w: Int, h: Int) throws {
        try? FileManager.default.removeItem(at: url)
        writer = try AVAssetWriter(outputURL: url, fileType: .mov)
        vIn = AVAssetWriterInput(mediaType: .video, outputSettings: [
            AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: w, AVVideoHeightKey: h,
            AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: 40_000_000]])
        vIn.expectsMediaDataInRealTime = true
        aIn = AVAssetWriterInput(mediaType: .audio, outputSettings: [
            AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: 48000, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: 256000])
        aIn.expectsMediaDataInRealTime = true
        writer.add(vIn); writer.add(aIn)
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sb: CMSampleBuffer, of type: SCStreamOutputType) {
        guard sb.isValid else { return }
        if type == .screen {
            guard let att = CMSampleBufferGetSampleAttachmentsArray(sb, createIfNecessary: false) as? [[SCStreamFrameInfo: Any]],
                  let raw = att.first?[.status] as? Int, SCFrameStatus(rawValue: raw) == .complete else { return }
            if !started {
                writer.startWriting(); writer.startSession(atSourceTime: sb.presentationTimeStamp); started = true
            }
            if vIn.isReadyForMoreMediaData { vIn.append(sb) }
        } else if type == .audio, started, aIn.isReadyForMoreMediaData {
            aIn.append(sb)
        }
    }
}

let args = CommandLine.arguments
let out = URL(fileURLWithPath: args[1])
let secs = Double(args.count > 2 ? args[2] : "20")!

let sem = DispatchSemaphore(value: 0)
Task {
    do {
        let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
        guard let app = content.applications.first(where: { $0.bundleIdentifier == "com.image-line.flstudio" }) else {
            print("FL Studio läuft nicht"); exit(1)
        }
        let display = content.displays.first!
        let filter = SCContentFilter(display: display, including: [app], exceptingWindows: [])
        let cfg = SCStreamConfiguration()
        let scale = Int(filter.pointPixelScale)
        cfg.width = display.width * scale; cfg.height = display.height * scale
        cfg.minimumFrameInterval = CMTime(value: 1, timescale: 60)
        cfg.pixelFormat = kCVPixelFormatType_32BGRA
        cfg.showsCursor = true
        cfg.capturesAudio = true
        cfg.sampleRate = 48000; cfg.channelCount = 2
        cfg.queueDepth = 8
        let rec = try Rec(url: out, w: cfg.width, h: cfg.height)
        let stream = SCStream(filter: filter, configuration: cfg, delegate: nil)
        try stream.addStreamOutput(rec, type: .screen, sampleHandlerQueue: rec.q)
        try stream.addStreamOutput(rec, type: .audio, sampleHandlerQueue: rec.q)
        try await stream.startCapture()
        print("Aufnahme läuft (\(cfg.width)x\(cfg.height), \(secs) s)")
        try await Task.sleep(nanoseconds: UInt64(secs * 1e9))
        try await stream.stopCapture()
        rec.q.sync {
            rec.vIn.markAsFinished(); rec.aIn.markAsFinished()
        }
        await rec.writer.finishWriting()
        print("Fertig: \(out.path) status=\(rec.writer.status.rawValue)")
    } catch { print("Fehler: \(error)") }
    sem.signal()
}
sem.wait()
