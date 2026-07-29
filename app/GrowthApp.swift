import SwiftUI
import AppKit

enum GrowthMode: String, CaseIterable, Identifiable {
    case organic, ordered, brutalist, volumetric, furniture
    var id: String { rawValue }
    var title: String {
        switch self {
        case .organic: return "Organic"
        case .ordered: return "Ordered"
        case .brutalist: return "Brutalist"
        case .volumetric: return "Volumetric"
        case .furniture: return "Furniture"
        }
    }
}

enum FurnitureForm: String, CaseIterable, Identifiable {
    case tableSeating = "table-seating"
    case chair, bench, table, shelving, structure
    var id: String { rawValue }
    var title: String {
        switch self {
        case .tableSeating: return "Table + Two Chairs"
        case .chair: return "Brutalist Chair"
        case .bench: return "Brutalist Bench"
        case .table: return "Brutalist Table"
        case .shelving: return "Brutalist Shelving"
        case .structure: return "Abstract Structure"
        }
    }
}

enum Quality: String, CaseIterable, Identifiable {
    case preview, high, final, maximum
    var id: String { rawValue }
    var title: String { rawValue.capitalized }
    var detail: String {
        switch self {
        case .preview: return "960 × 640 · 32 samples"
        case .high: return "1920 × 1080 · 256 samples"
        case .final: return "3200 × 2000 · 1024 samples"
        case .maximum: return "12000 × 10000 · 512 samples"
        }
    }
}

enum Lighting: String, CaseIterable, Identifiable {
    case softbox, dramatic, warm
    var id: String { rawValue }
    var title: String {
        switch self {
        case .softbox: return "Softbox"
        case .dramatic: return "Dramatic"
        case .warm: return "Warm"
        }
    }
}

enum MaterialStyle: String, CaseIterable, Identifiable {
    case original, concrete, metal, clay, ivory
    var id: String { rawValue }
    var title: String { rawValue.capitalized }
}

@MainActor
final class RenderModel: ObservableObject {
    @Published var seed = "284731"
    @Published var mode: GrowthMode = .organic
    @Published var quality: Quality = .preview
    @Published var depth = 6.0
    @Published var anchors = 100.0
    @Published var recursiveScale = 0.68
    @Published var globalSize = 1.0
    @Published var featureScale = 1.0
    @Published var furnitureForm: FurnitureForm = .tableSeating
    @Published var frameThickness = 12.0
    @Published var branching = 0.66
    @Published var turning = 0.58
    @Published var voidChance = 0.12
    @Published var yaw = -41.25
    @Published var pitch = 32.1
    @Published var fov = 38.0
    @Published var zoom = 1.0
    @Published var aperture = 0.012
    @Published var exposure = 1.15
    @Published var lighting: Lighting = .softbox
    @Published var material: MaterialStyle = .original
    @Published var lightIntensity = 1.0
    @Published var blackBackground = true
    @Published var monochrome = false
    @Published var ground = true
    @Published var rendering = false
    @Published var progress = 0.0
    @Published var status = "Ready"
    @Published var image: NSImage?

    private var process: Process?
    private var outputURL: URL?
    private var logBuffer = ""

    func randomizeSeed() {
        seed = String(UInt32.random(in: 1...UInt32.max))
    }

    func render() {
        guard !rendering else { return }
        guard let renderer = Bundle.main.url(forResource: "growth_renderer", withExtension: nil) else {
            status = "The renderer is missing from the application bundle."
            return
        }

        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("recursive-growth-\(UUID().uuidString).png")
        outputURL = url
        image = nil
        status = "Generating structure…"
        progress = 0
        rendering = true
        logBuffer = ""

        let task = Process()
        let pipe = Pipe()
        task.executableURL = renderer
        task.standardOutput = pipe
        task.standardError = pipe
        task.arguments = [
            "--preset", quality.rawValue,
            "--seed", seed.isEmpty ? "1" : seed,
            "--mode", mode.rawValue,
            "--depth", String(Int(depth)),
            "--anchors", String(Int(anchors)),
            "--scale", number(recursiveScale),
            "--global-size", number(globalSize),
            "--feature-scale", number(featureScale),
            "--furniture-form", furnitureForm.rawValue,
            "--frame-thickness", number(frameThickness),
            "--branch", number(branching),
            "--turn", number(turning),
            "--void", number(voidChance),
            "--yaw", number(yaw),
            "--pitch", number(pitch),
            "--fov", number(fov),
            "--zoom", number(zoom),
            "--aperture", number(aperture),
            "--exposure", number(exposure),
            "--background", blackBackground ? "black" : "studio",
            "--lighting", lighting.rawValue,
            "--material", material.rawValue,
            "--light-intensity", number(lightIntensity),
            "--output", url.path
        ] + (monochrome ? ["--monochrome"] : [])
          + (ground ? [] : ["--no-ground"])

        pipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            let data = handle.availableData
            guard !data.isEmpty, let text = String(data: data, encoding: .utf8) else { return }
            Task { @MainActor in self?.consume(text) }
        }
        task.terminationHandler = { [weak self] finished in
            pipe.fileHandleForReading.readabilityHandler = nil
            Task { @MainActor in
                guard let self else { return }
                self.rendering = false
                self.process = nil
                if finished.terminationStatus == 0,
                   let image = NSImage(contentsOf: url) {
                    self.image = image
                    self.progress = 1
                    self.status = "Render complete"
                } else {
                    self.status = "Render failed (exit \(finished.terminationStatus))"
                }
            }
        }

        do {
            try task.run()
            process = task
        } catch {
            rendering = false
            status = "Could not start renderer: \(error.localizedDescription)"
        }
    }

    func cancel() {
        process?.terminate()
        status = "Cancelling…"
    }

    func saveAs() {
        guard let outputURL, FileManager.default.fileExists(atPath: outputURL.path) else { return }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.png]
        panel.nameFieldStringValue = "recursive-growth-\(seed).png"
        guard panel.runModal() == .OK, let destination = panel.url else { return }
        do {
            try? FileManager.default.removeItem(at: destination)
            try FileManager.default.copyItem(at: outputURL, to: destination)
            status = "Saved \(destination.lastPathComponent)"
        } catch {
            status = "Save failed: \(error.localizedDescription)"
        }
    }

    private func consume(_ text: String) {
        logBuffer += text
        let pattern = #"Rendering\s+(\d+(?:\.\d+)?)%"#
        if let regex = try? NSRegularExpression(pattern: pattern),
           let match = regex.matches(
               in: logBuffer,
               range: NSRange(logBuffer.startIndex..., in: logBuffer)
           ).last,
           match.numberOfRanges > 1,
           let valueRange = Range(match.range(at: 1), in: logBuffer),
           let value = Double(logBuffer[valueRange]) {
                progress = value / 100
                status = String(format: "Path tracing… %.2f%%", value)
        } else if logBuffer.contains("boxes,") {
            status = "Building acceleration structure…"
        }
        if logBuffer.count > 4096 { logBuffer = String(logBuffer.suffix(2048)) }
    }

    private func number(_ value: Double) -> String {
        String(format: "%.4f", value)
    }
}

struct LabeledSlider: View {
    let title: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    var format = "%.2f"

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack {
                Text(title).font(.caption).foregroundStyle(.secondary)
                Spacer()
                Text(String(format: format, value))
                    .font(.caption.monospacedDigit())
                    .foregroundStyle(.secondary)
            }
            Slider(value: $value, in: range)
        }
    }
}

struct ControlsView: View {
    @ObservedObject var model: RenderModel

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                Text("RECURSIVE GROWTH")
                    .font(.system(size: 12, weight: .bold, design: .rounded))
                    .tracking(2)

                GroupBox("Structure") {
                    VStack(spacing: 10) {
                        HStack {
                            TextField("Seed", text: $model.seed)
                                .textFieldStyle(.roundedBorder)
                            Button("Random", action: model.randomizeSeed)
                        }
                        Picker("Mode", selection: $model.mode) {
                            ForEach(GrowthMode.allCases) { Text($0.title).tag($0) }
                        }
                        if model.mode == .furniture {
                            Picker("Form", selection: $model.furnitureForm) {
                                ForEach(FurnitureForm.allCases) { Text($0.title).tag($0) }
                            }
                        }
                        LabeledSlider(title: model.mode == .volumetric || model.mode == .furniture ? "Subdivision depth" : "Growth depth", value: $model.depth, range: 2...((model.mode == .volumetric || model.mode == .furniture) ? 6 : 8), format: "%.0f")
                        if model.mode == .volumetric || model.mode == .furniture {
                            LabeledSlider(title: "Global size", value: $model.globalSize, range: 0.25...3)
                            LabeledSlider(title: "Feature scale", value: $model.featureScale, range: 0.25...2.5)
                            if model.mode == .furniture {
                                LabeledSlider(title: "Frame thickness", value: $model.frameThickness, range: 2...28, format: "%.0f")
                            }
                        } else {
                            LabeledSlider(title: "Anchor cloud", value: $model.anchors, range: 10...260, format: "%.0f")
                        }
                        LabeledSlider(title: "Recursive scale", value: $model.recursiveScale, range: 0.42...0.88)
                        if model.mode != .volumetric && model.mode != .furniture {
                            LabeledSlider(title: "Branch probability", value: $model.branching, range: 0.15...0.95)
                            LabeledSlider(title: "Turn probability", value: $model.turning, range: 0...1)
                        }
                        LabeledSlider(title: "Void probability", value: $model.voidChance, range: 0...0.6)
                    }.padding(5)
                }

                GroupBox("Camera & Finish") {
                    VStack(spacing: 10) {
                        LabeledSlider(title: "Yaw", value: $model.yaw, range: -180...180, format: "%.0f°")
                        LabeledSlider(title: "Pitch", value: $model.pitch, range: -15...75, format: "%.0f°")
                        LabeledSlider(title: "Field of view", value: $model.fov, range: 18...75, format: "%.0f°")
                        LabeledSlider(title: "Camera zoom", value: $model.zoom, range: 0.2...4, format: "%.2f×")
                        LabeledSlider(title: "Depth of field", value: $model.aperture, range: 0...0.05, format: "%.3f")
                        LabeledSlider(title: "Exposure", value: $model.exposure, range: 0.3...3)
                        Picker("Lighting", selection: $model.lighting) {
                            ForEach(Lighting.allCases) { Text($0.title).tag($0) }
                        }
                        Picker("Material", selection: $model.material) {
                            ForEach(MaterialStyle.allCases) { Text($0.title).tag($0) }
                        }
                        LabeledSlider(title: "Light intensity", value: $model.lightIntensity, range: 0.1...20)
                        Toggle("Black background", isOn: $model.blackBackground)
                        Toggle("Monochrome", isOn: $model.monochrome)
                        Toggle("Studio ground", isOn: $model.ground)
                    }.padding(5)
                }

                GroupBox("Render Quality") {
                    VStack(alignment: .leading, spacing: 7) {
                        Picker("Quality", selection: $model.quality) {
                            ForEach(Quality.allCases) { Text($0.title).tag($0) }
                        }.pickerStyle(.segmented)
                        Text(model.quality.detail)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }.padding(5)
                }

                if model.rendering {
                    ProgressView(value: model.progress)
                    Button("Cancel Render", role: .destructive, action: model.cancel)
                        .frame(maxWidth: .infinity)
                } else {
                    Button(action: model.render) {
                        Label("Render Image", systemImage: "camera.aperture")
                            .frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
                }
            }.padding(16)
        }
        .frame(minWidth: 300, idealWidth: 330, maxWidth: 360)
        .background(Color(nsColor: .controlBackgroundColor))
    }
}

struct ContentView: View {
    @StateObject private var model = RenderModel()

    var body: some View {
        HSplitView {
            ControlsView(model: model)
            VStack(spacing: 0) {
                ZStack {
                    Color(nsColor: .windowBackgroundColor)
                    if let image = model.image {
                        Image(nsImage: image)
                            .resizable()
                            .scaledToFit()
                            .padding(20)
                    } else {
                        VStack(spacing: 12) {
                            Image(systemName: model.rendering ? "sparkles" : "cube.transparent")
                                .font(.system(size: 48, weight: .thin))
                                .foregroundStyle(.secondary)
                            Text(model.rendering ? "Creating your render…" : "Set the controls and render")
                                .foregroundStyle(.secondary)
                        }
                    }
                }
                Divider()
                HStack {
                    Circle()
                        .fill(model.rendering ? Color.orange : (model.image == nil ? Color.secondary : Color.green))
                        .frame(width: 8, height: 8)
                    Text(model.status).font(.caption).foregroundStyle(.secondary)
                    Spacer()
                    Button("Save PNG…", action: model.saveAs)
                        .disabled(model.image == nil || model.rendering)
                }.padding(.horizontal, 14).frame(height: 42)
            }.frame(minWidth: 640, minHeight: 600)
        }
    }
}

@main
struct RecursiveGrowthStudioApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
                .frame(minWidth: 980, minHeight: 640)
        }
        .windowStyle(.titleBar)
        .commands {
            CommandGroup(replacing: .newItem) {}
        }
    }
}
