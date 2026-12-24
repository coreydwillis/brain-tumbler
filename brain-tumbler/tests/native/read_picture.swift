// Prints the text in a picture, one line each. The checks use it to see what the Mac app shows.
//   swift tests/native/read_picture.swift PICTURE
import AppKit
import Vision

guard CommandLine.arguments.count == 2,
      let image = NSImage(contentsOfFile: CommandLine.arguments[1]),
      let picture = image.cgImage(forProposedRect: nil, context: nil, hints: nil),
      // Small text is read more reliably from a larger picture.
      let canvas = CGContext(data: nil, width: picture.width * 3, height: picture.height * 3,
                             bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(),
                             bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else {
    print("Can't open the picture")
    exit(1)
}
canvas.interpolationQuality = .high
canvas.draw(picture, in: CGRect(x: 0, y: 0, width: canvas.width, height: canvas.height))

let request = VNRecognizeTextRequest()
request.recognitionLevel = .accurate
request.recognitionLanguages = ["en-US"]
try VNImageRequestHandler(cgImage: canvas.makeImage()!).perform([request])
for line in request.results ?? [] {
    print(line.topCandidates(1).first?.string ?? "")
}
