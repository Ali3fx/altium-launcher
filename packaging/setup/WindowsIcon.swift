// The icon of a Windows program, for the Altium Designer app Altium Launcher makes: the first icon
// group in the .exe's resources, put together as an .ico (which ImageIO reads), drawn on
// the macOS icon grid and written as an .icns. It reads the user's own installed copy of
// Altium; nothing of Altium's is shipped with Altium Launcher.
//
//   AltiumLauncher --windows-icon <program.exe> <out.icns>

import AppKit
import ImageIO
import UniformTypeIdentifiers

enum WindowsIcon {
    /// The first RT_GROUP_ICON of a PE file as .ico data.
    static func icoData(fromExecutable path: String) -> Data? {
        guard let d = FileManager.default.contents(atPath: path), d.count > 0x40 else { return nil }
        let bytes = [UInt8](d)
        func u16(_ o: Int) -> Int { o + 2 <= bytes.count ? Int(bytes[o]) | Int(bytes[o + 1]) << 8 : 0 }
        func u32(_ o: Int) -> Int { o + 4 <= bytes.count ? u16(o) | u16(o + 2) << 16 : 0 }

        let pe = u32(0x3c)
        guard pe > 0, u32(pe) == 0x4550 else { return nil }                   // "PE\0\0"
        let sections = u16(pe + 6), optSize = u16(pe + 20), opt = pe + 24
        let dataDirs = opt + (u16(opt) == 0x20b ? 112 : 96)                     // PE32+ or PE32
        let resourceRVA = u32(dataDirs + 2 * 8)
        guard resourceRVA != 0 else { return nil }
        var table: [(va: Int, size: Int, raw: Int)] = []
        for i in 0..<sections {
            let s = opt + optSize + i * 40
            table.append((u32(s + 12), max(u32(s + 8), u32(s + 16)), u32(s + 20)))
        }
        func offset(_ rva: Int) -> Int? {
            for s in table where rva >= s.va && rva < s.va + s.size { return s.raw + rva - s.va }
            return nil
        }
        guard let root = offset(resourceRVA) else { return nil }

        /// (name or id, offset field) of the entries of a resource directory.
        func entries(_ dir: Int) -> [(Int, Int)] {
            let count = u16(root + dir + 12) + u16(root + dir + 14)
            return (0..<count).map { (u32(root + dir + 16 + 8 * $0), u32(root + dir + 16 + 8 * $0 + 4)) }
        }
        /// Follows the first entry down to a data entry and returns its bytes.
        func leaf(_ field: Int) -> [UInt8]? {
            var o = field
            var depth = 0
            while o & 0x8000_0000 != 0 {
                guard depth < 4, let first = entries(o & 0x7fff_ffff).first else { return nil }
                o = first.1; depth += 1
            }
            let rva = u32(root + o), size = u32(root + o + 4)
            guard let start = offset(rva), start + size <= bytes.count else { return nil }
            return Array(bytes[start..<start + size])
        }
        let types = Dictionary(entries(0), uniquingKeysWith: { a, _ in a })
        guard let iconDir = types[3], let groupDir = types[14],
              let firstGroup = entries(groupDir & 0x7fff_ffff).first,
              let group = leaf(firstGroup.1), group.count >= 6 else { return nil }
        var icons: [Int: [UInt8]] = [:]
        for (id, field) in entries(iconDir & 0x7fff_ffff) { icons[id] = leaf(field) }

        func g16(_ o: Int) -> Int { Int(group[o]) | Int(group[o + 1]) << 8 }
        let count = g16(4)
        var header = Data([0, 0, 1, 0, UInt8(count & 0xff), UInt8(count >> 8)])
        var images = Data()
        for i in 0..<count {
            let e = 6 + 14 * i
            guard e + 14 <= group.count, let image = icons[g16(e + 12)] else { return nil }
            header.append(contentsOf: group[e..<e + 8])                      // size, colours, planes, bit count
            let size = UInt32(image.count), at = UInt32(6 + 16 * count + images.count)
            for v in [size, at] { withUnsafeBytes(of: v.littleEndian) { header.append(contentsOf: $0) } }
            images.append(contentsOf: image)
        }
        return header + images
    }

    /// Writes the program's icon as an .icns: the largest image, scaled onto the macOS
    /// icon grid (artwork about 81 % of the canvas), at the standard sizes.
    static func writeICNS(fromExecutable exe: String, to out: String) -> Bool {
        guard let ico = icoData(fromExecutable: exe), let image = NSImage(data: ico) else { return false }
        let sizes = [16, 32, 64, 128, 256, 512, 1024]
        guard let dest = CGImageDestinationCreateWithURL(URL(fileURLWithPath: out) as CFURL,
                                                         UTType.icns.identifier as CFString, sizes.count, nil) else { return false }
        for side in sizes {
            guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: side, pixelsHigh: side, bitsPerSample: 8,
                                             samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                             colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
                  let context = NSGraphicsContext(bitmapImageRep: rep) else { return false }
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = context
            context.imageInterpolation = .high
            let art = CGFloat(side) * 0.8125, inset = (CGFloat(side) - art) / 2
            image.draw(in: NSRect(x: inset, y: inset, width: art, height: art))
            NSGraphicsContext.restoreGraphicsState()
            guard let cg = rep.cgImage else { return false }
            CGImageDestinationAddImage(dest, cg, nil)
        }
        return CGImageDestinationFinalize(dest)
    }
}
