import AVFoundation
import Combine
import Foundation
import Speech

enum LocalSpeechState: Equatable, Sendable {
    case checking
    case unavailable(String)
    case ready
    case transcribing
    case finishing
    case completed
}

@MainActor
final class LocalSpeechTranscriber: NSObject, ObservableObject {
    static let localeIdentifier = "en-US"
    static let sampleRate = 16_000.0

    @Published private(set) var state = LocalSpeechState.checking
    @Published private(set) var transcript = ""
    @Published private(set) var hasRecording = false
    @Published private(set) var isPlaying = false

    private let recognizer: SFSpeechRecognizer?
    private var recognitionRequest: SFSpeechAudioBufferRecognitionRequest?
    private var recognitionTask: SFSpeechRecognitionTask?
    private var finishTimeoutTask: Task<Void, Never>?
    private var receivedFinalResult = false
    private var recognitionGeneration = 0
    private var recordedPCM = Data()
    private var audioPlayer: AVAudioPlayer?

    override init() {
        recognizer = SFSpeechRecognizer(
            locale: Locale(identifier: Self.localeIdentifier)
        )
        super.init()
        refreshAuthorization()
    }

    var isAvailable: Bool {
        state == .ready || state == .completed
    }

    func refreshAuthorization() {
        state = .checking
        switch SFSpeechRecognizer.authorizationStatus() {
        case .authorized:
            validateOnDeviceRecognizer()
        case .notDetermined:
            SFSpeechRecognizer.requestAuthorization { [weak self] _ in
                Task { @MainActor [weak self] in
                    self?.refreshAuthorization()
                }
            }
        case .denied:
            state = .unavailable(
                "Speech recognition permission is denied in System Settings."
            )
        case .restricted:
            state = .unavailable("Speech recognition is restricted on this Mac.")
        @unknown default:
            state = .unavailable("Speech recognition authorization is unavailable.")
        }
    }

    func begin() {
        guard SFSpeechRecognizer.authorizationStatus() == .authorized else {
            refreshAuthorization()
            return
        }
        guard let recognizer,
              recognizer.isAvailable,
              recognizer.supportsOnDeviceRecognition else {
            validateOnDeviceRecognizer()
            return
        }

        stopPlayback()
        cancelRecognition(clearTranscript: true)
        recordedPCM.removeAll(keepingCapacity: true)
        hasRecording = false
        let request = SFSpeechAudioBufferRecognitionRequest()
        request.requiresOnDeviceRecognition = true
        request.shouldReportPartialResults = true
        request.taskHint = .dictation
        recognitionRequest = request
        receivedFinalResult = false
        let generation = recognitionGeneration
        state = .transcribing

        recognitionTask = recognizer.recognitionTask(with: request) {
            [weak self] result, error in
            Task { @MainActor [weak self] in
                guard let self else { return }
                guard self.recognitionGeneration == generation,
                      self.state == .transcribing || self.state == .finishing else {
                    return
                }
                if let result {
                    self.transcript = result.bestTranscription.formattedString
                    if result.isFinal {
                        self.finishTimeoutTask?.cancel()
                        self.finishTimeoutTask = nil
                        self.receivedFinalResult = true
                        self.state = .completed
                        self.clearRecognitionObjects(cancel: false)
                    }
                }
                if let error, !self.receivedFinalResult {
                    self.state = .unavailable(
                        Self.userFacingError(error)
                    )
                    self.clearRecognitionObjects(cancel: true)
                }
            }
        }
    }

    func appendPCM16Mono(_ data: Data) {
        guard state == .transcribing,
              !data.isEmpty,
              data.count.isMultiple(of: MemoryLayout<Int16>.size),
              let request = recognitionRequest,
              let format = AVAudioFormat(
                // Speech accepts PCM buffers in several formats, but using
                // normalized Float32 here makes the USB PCM16 -> AVAudio
                // handoff explicit and avoids relying on typed Data-copy
                // layout or platform integer interpretation.
                commonFormat: .pcmFormatFloat32,
                sampleRate: Self.sampleRate,
                channels: 1,
                interleaved: false
              ) else { return }

        // Keep exactly the bytes received from the deck so the user can
        // verify the capture independently of Speech recognition. The deck
        // sends bounded 16-bit little-endian mono PCM chunks.
        recordedPCM.append(data)
        hasRecording = true

        let frameCount = AVAudioFrameCount(data.count / MemoryLayout<Int16>.size)
        guard let buffer = AVAudioPCMBuffer(
            pcmFormat: format,
            frameCapacity: frameCount
        ), let samples = buffer.floatChannelData?[0] else { return }
        data.withUnsafeBytes { rawBuffer in
            let source = rawBuffer.bindMemory(to: Int16.self)
            guard source.count >= Int(frameCount) else { return }
            for index in 0..<Int(frameCount) {
                samples[index] = Float32(source[index]) / Float32(Int16.max)
            }
        }
        buffer.frameLength = frameCount
        request.append(buffer)
    }

    func finish() {
        guard state == .transcribing else { return }
        state = .finishing
        recognitionRequest?.endAudio()
        finishTimeoutTask?.cancel()
        finishTimeoutTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(8))
            guard !Task.isCancelled, let self, self.state == .finishing else {
                return
            }
            self.state = .unavailable(
                "Local transcription did not return a final result in time."
            )
            self.clearRecognitionObjects(cancel: true)
        }
    }

    func cancel() {
        stopPlayback()
        cancelRecognition(clearTranscript: true)
        validateOnDeviceRecognizer()
    }

    func togglePlayback() {
        if isPlaying {
            stopPlayback()
            return
        }
        guard hasRecording, !recordedPCM.isEmpty else { return }
        guard let player = try? AVAudioPlayer(data: makeWAVData()) else {
            return
        }
        player.delegate = self
        player.prepareToPlay()
        audioPlayer = player
        isPlaying = player.play()
    }

    private func stopPlayback() {
        audioPlayer?.stop()
        audioPlayer = nil
        isPlaying = false
    }

    private func makeWAVData() -> Data {
        // The deck's microphone level is intentionally conservative for
        // recognition. Boost only the temporary replay copy; Speech still
        // receives the untouched PCM captured from the deck.
        let playbackPCM = amplifiedPCMForPlayback()
        var data = Data(capacity: 44 + playbackPCM.count)
        data.append(contentsOf: Array("RIFF".utf8))
        appendUInt32LE(UInt32(36 + playbackPCM.count), to: &data)
        data.append(contentsOf: Array("WAVE".utf8))
        data.append(contentsOf: Array("fmt ".utf8))
        appendUInt32LE(16, to: &data)
        appendUInt16LE(1, to: &data) // PCM
        appendUInt16LE(1, to: &data) // mono
        appendUInt32LE(UInt32(Self.sampleRate), to: &data)
        appendUInt32LE(UInt32(Self.sampleRate * 2), to: &data)
        appendUInt16LE(2, to: &data) // block align
        appendUInt16LE(16, to: &data)
        data.append(contentsOf: Array("data".utf8))
        appendUInt32LE(UInt32(playbackPCM.count), to: &data)
        data.append(playbackPCM)
        return data
    }

    private func amplifiedPCMForPlayback() -> Data {
        guard recordedPCM.count >= 2 else { return recordedPCM }

        var peak: Int32 = 0
        recordedPCM.withUnsafeBytes { rawBuffer in
            let bytes = rawBuffer.bindMemory(to: UInt8.self)
            var offset = 0
            while offset + 1 < bytes.count {
                let bits = UInt16(bytes[offset]) |
                    (UInt16(bytes[offset + 1]) << 8)
                let sample = Int32(Int16(bitPattern: bits))
                let magnitude = sample == Int32(Int16.min)
                    ? 32_768
                    : abs(sample)
                peak = max(peak, magnitude)
                offset += 2
            }
        }

        guard peak > 0 else { return recordedPCM }

        // Bring normal speech close to -1 dBFS, but cap the boost so a very
        // quiet/noisy recording cannot become an unusable wall of hiss.
        let gain = min(12.0, 28_000.0 / Double(peak))
        var amplified = Data(capacity: recordedPCM.count)
        recordedPCM.withUnsafeBytes { rawBuffer in
            let bytes = rawBuffer.bindMemory(to: UInt8.self)
            var offset = 0
            while offset + 1 < bytes.count {
                let bits = UInt16(bytes[offset]) |
                    (UInt16(bytes[offset + 1]) << 8)
                let sample = Int32(Int16(bitPattern: bits))
                let scaled = Int32((Double(sample) * gain).rounded())
                let clamped = max(-32_768, min(32_767, scaled))
                let output = UInt16(bitPattern: Int16(clamped))
                amplified.append(UInt8(truncatingIfNeeded: output))
                amplified.append(UInt8(truncatingIfNeeded: output >> 8))
                offset += 2
            }
        }
        return amplified
    }

    private func appendUInt16LE(_ value: UInt16, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
    }

    private func appendUInt32LE(_ value: UInt32, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
        data.append(UInt8(truncatingIfNeeded: value >> 16))
        data.append(UInt8(truncatingIfNeeded: value >> 24))
    }

    private func validateOnDeviceRecognizer() {
        guard let recognizer else {
            state = .unavailable(
                "The fixed en-US speech recognizer is not installed on this Mac."
            )
            return
        }
        guard recognizer.supportsOnDeviceRecognition else {
            state = .unavailable(
                "On-device en-US recognition is unavailable. Voice stays disabled to keep audio local."
            )
            return
        }
        guard recognizer.isAvailable else {
            state = .unavailable("The on-device en-US recognizer is temporarily unavailable.")
            return
        }
        state = transcript.isEmpty ? .ready : .completed
    }

    private static func userFacingError(_ error: Error) -> String {
        let description = error.localizedDescription
        if description.localizedCaseInsensitiveContains("no speech") {
            return "No speech detected. Hold Mic while speaking for 1–2 seconds, then release."
        }
        return "Local transcription failed: \(description)"
    }

    private func cancelRecognition(clearTranscript: Bool) {
        recognitionGeneration &+= 1
        clearRecognitionObjects(cancel: true)
        if clearTranscript {
            transcript = ""
        }
    }

    private func clearRecognitionObjects(cancel: Bool) {
        finishTimeoutTask?.cancel()
        finishTimeoutTask = nil
        if cancel {
            recognitionTask?.cancel()
        }
        recognitionTask = nil
        recognitionRequest = nil
    }
}

extension LocalSpeechTranscriber: AVAudioPlayerDelegate {
    nonisolated func audioPlayerDidFinishPlaying(
        _ player: AVAudioPlayer,
        successfully flag: Bool
    ) {
        Task { @MainActor [weak self] in
            self?.stopPlayback()
        }
    }
}
