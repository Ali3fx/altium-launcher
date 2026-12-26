// Records one Wine test window, and nothing else of the desktop, as raw RGB frames at a
// steady 60 per second (ScreenCaptureKit; needs Screen Recording permission for the
// terminal). A window of another program in front of the test window does not matter.
//   winrec <seconds> <out width> <out height> <out file>
// Takes the largest window of a Wine process on screen; the window is scaled to fit the
// output size. Exit 1: no such window, 2: the recording could not start.
import CoreGraphics
import CoreMedia
import CoreVideo
import Foundation
import ScreenCaptureKit

final class Recorder: NSObject, SCStreamOutput, SCStreamDelegate {
    let w: Int, h: Int
    let out: FileHandle
    var last: [UInt8]
    var have = false
    var first: Double? = nil
    var written = 0

    init(w: Int, h: Int, out: FileHandle) {
        self.w = w; self.h = h; self.out = out
        last = [UInt8](repeating: 0, count: w * h * 3)
    }

    // the picture stays as it was until the next frame arrives: repeat it for every 1/60 s
    func fill(until t: Double) {
        guard have, let first = first else { return }
        let n = Int((t - first) * 60)
        while written < n { out.write(Data(last)); written += 1 }
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sb: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .screen, sb.isValid,
              let info = CMSampleBufferGetSampleAttachmentsArray(sb, createIfNecessary: false) as? [[SCStreamFrameInfo: Any]],
              let raw = info.first?[.status] as? Int, raw == SCFrameStatus.complete.rawValue,
              let pb = sb.imageBuffer else { return }
        let t = CMSampleBufferGetPresentationTimeStamp(sb).seconds
        if first == nil { first = t }
        fill(until: t)
        CVPixelBufferLockBaseAddress(pb, .readOnly)
        if let base = CVPixelBufferGetBaseAddress(pb)?.assumingMemoryBound(to: UInt8.self) {
            let stride = CVPixelBufferGetBytesPerRow(pb)
            let pw = min(w, CVPixelBufferGetWidth(pb)), ph = min(h, CVPixelBufferGetHeight(pb))
            for y in 0..<ph {
                var s = y * stride, d = y * w * 3
                for _ in 0..<pw {
                    last[d] = base[s + 2]; last[d + 1] = base[s + 1]; last[d + 2] = base[s]
                    s += 4; d += 3
                }
            }
            have = true
        }
        CVPixelBufferUnlockBaseAddress(pb, .readOnly)
    }
}

let args = CommandLine.arguments
guard args.count >= 5, let secs = Double(args[1]), let w = Int(args[2]), let h = Int(args[3]) else {
    fputs("usage: winrec <seconds> <out width> <out height> <out file>\n", stderr); exit(2)
}
FileManager.default.createFile(atPath: args[4], contents: nil)
guard let out = FileHandle(forWritingAtPath: args[4]) else { exit(2) }
let queue = DispatchQueue(label: "winrec")
_ = CGMainDisplayID()      // a command-line program has to open its window-server connection first

Task {
    do {
        let content = try await SCShareableContent.excludingDesktopWindows(true, onScreenWindowsOnly: true)
        let wine = content.windows.filter {
            ($0.owningApplication?.applicationName.lowercased().contains("wine") ?? false) && $0.frame.width >= 200 && $0.frame.height >= 150
        }
        guard let window = wine.max(by: { $0.frame.width * $0.frame.height < $1.frame.width * $1.frame.height }) else { exit(1) }
        let config = SCStreamConfiguration()
        config.width = w; config.height = h
        config.scalesToFit = true
        config.pixelFormat = kCVPixelFormatType_32BGRA
        config.minimumFrameInterval = CMTime(value: 1, timescale: 60)
        config.showsCursor = false
        config.queueDepth = 8
        if #available(macOS 14.0, *) { config.ignoreShadowsSingleWindow = true }
        let recorder = Recorder(w: w, h: h, out: out)
        let stream = SCStream(filter: SCContentFilter(desktopIndependentWindow: window), configuration: config, delegate: recorder)
        try stream.addStreamOutput(recorder, type: .screen, sampleHandlerQueue: queue)
        try await stream.startCapture()
        try await Task.sleep(nanoseconds: UInt64(secs * 1_000_000_000))
        try? await stream.stopCapture()
        queue.sync { if let first = recorder.first { recorder.fill(until: first + secs) } }
        try? out.close()
        exit(0)
    } catch {
        fputs("winrec: \(error.localizedDescription)\n", stderr); exit(2)
    }
}
dispatchMain()
