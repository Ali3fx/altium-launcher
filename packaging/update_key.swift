// The arithmetic behind packaging/update_key.sh: Ed25519 keys and signatures for Altium
// Launcher's updates. A signature is made over the SHA-256 of the disk image, written as
// 64 lowercase hex digits; Altium Launcher checks it with the public key built into it
// (Updates.swift). Keys and signatures are Base64 text. The private key is never an
// argument: `public` and `sign` read it from standard input.
//
//   update_key generate                          prints a new private key
//   update_key public            < private key   prints its public key
//   update_key sign <file>       < private key   prints the signature for <file>
//   update_key verify <public key> <file> <signature file>    exit status 0 when it is right

import CryptoKit
import Foundation

func fail(_ text: String) -> Never { FileHandle.standardError.write(Data((text + "\n").utf8)); exit(1) }

func digest(of path: String) -> Data {
    guard let handle = FileHandle(forReadingAtPath: path) else { fail("cannot read \(path)") }
    var hash = SHA256()
    while case let chunk = handle.readData(ofLength: 4 << 20), !chunk.isEmpty { hash.update(data: chunk) }
    return Data(hash.finalize().map { String(format: "%02x", $0) }.joined().utf8)
}

func privateKey() -> Curve25519.Signing.PrivateKey {
    let text = String(decoding: FileHandle.standardInput.readDataToEndOfFile(), as: UTF8.self)
    guard let raw = Data(base64Encoded: text.trimmingCharacters(in: .whitespacesAndNewlines)),
          let key = try? Curve25519.Signing.PrivateKey(rawRepresentation: raw) else { fail("no private key on standard input") }
    return key
}

let arguments = Array(CommandLine.arguments.dropFirst())
switch arguments.first {
case "generate" where arguments.count == 1:
    print(Curve25519.Signing.PrivateKey().rawRepresentation.base64EncodedString())
case "public" where arguments.count == 1:
    print(privateKey().publicKey.rawRepresentation.base64EncodedString())
case "sign" where arguments.count == 2:
    guard let signature = try? privateKey().signature(for: digest(of: arguments[1])) else { fail("signing failed") }
    print(signature.base64EncodedString())
case "verify" where arguments.count == 4:
    guard let raw = Data(base64Encoded: arguments[1]), let key = try? Curve25519.Signing.PublicKey(rawRepresentation: raw) else {
        fail("not a public key")
    }
    let text = (try? String(contentsOfFile: arguments[3], encoding: .utf8)) ?? ""
    guard let signature = Data(base64Encoded: text.trimmingCharacters(in: .whitespacesAndNewlines)),
          key.isValidSignature(signature, for: digest(of: arguments[2])) else { fail("the signature does not match") }
default:
    fail("usage: update_key generate | public | sign <file> | verify <public key> <file> <signature file>")
}
