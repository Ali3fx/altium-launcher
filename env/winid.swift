// Prints the CoreGraphics window number of a Wine test window, so that a test script can
// take a picture of that window alone (screencapture -l): nothing else on the desktop gets
// into the picture, and a window of another program in front of it does not matter.
//   winid <width> [min height [owner]]   the frontmost window of a Wine process about that wide;
//                                   owner: part of the owning program's name (default "wine")
//                                   (a title bar and borders may add a little)
import CoreGraphics
import Foundation

let args = CommandLine.arguments
let width = args.count > 1 ? Double(args[1]) ?? 1000 : 1000
let minHeight = args.count > 2 ? Double(args[2]) ?? 0 : 0
let ownerPart = args.count > 3 ? args[3].lowercased() : "wine"
let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] ?? []
for w in list {
    guard let owner = w[kCGWindowOwnerName as String] as? String, owner.lowercased().contains(ownerPart),
          let b = w[kCGWindowBounds as String] as? [String: Any],
          let ww = b["Width"] as? Double, let hh = b["Height"] as? Double,
          let id = w[kCGWindowNumber as String] as? Int else { continue }
    if width == 0 { print(id, Int(ww), Int(hh)); continue }      // winid 0: list them all
    if abs(ww - width) <= 40 && hh >= minHeight { print(id); exit(0) }
}
exit(width == 0 ? 0 : 1)
