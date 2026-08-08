import AudioToolbox
import CoreAudio
import Foundation

struct SystemVolume {
    let percent: Int
    let muted: Bool
}

enum SystemVolumeReader {
    static func read() -> SystemVolume? {
        guard let device = defaultOutputDevice() else { return nil }

        let volume = readFloatProperty(
            device: device,
            selector: kAudioDevicePropertyVolumeScalar,
            element: kAudioObjectPropertyElementMain
        ) ?? averageChannelVolume(device: device)
        guard let volume else { return nil }

        let mutedValue = readUInt32Property(
            device: device,
            selector: kAudioDevicePropertyMute,
            element: kAudioObjectPropertyElementMain
        ) ?? 0

        return SystemVolume(
            percent: min(max(Int((volume * 100).rounded()), 0), 100),
            muted: mutedValue != 0
        )
    }

    private static func defaultOutputDevice() -> AudioDeviceID? {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDefaultOutputDevice,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var device = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        let status = AudioObjectGetPropertyData(
            AudioObjectID(kAudioObjectSystemObject),
            &address,
            0,
            nil,
            &size,
            &device
        )
        return status == noErr && device != 0 ? device : nil
    }

    private static func averageChannelVolume(device: AudioDeviceID) -> Float32? {
        let channels = [
            readFloatProperty(
                device: device,
                selector: kAudioDevicePropertyVolumeScalar,
                element: 1
            ),
            readFloatProperty(
                device: device,
                selector: kAudioDevicePropertyVolumeScalar,
                element: 2
            )
        ].compactMap { $0 }

        guard !channels.isEmpty else { return nil }
        return channels.reduce(0, +) / Float32(channels.count)
    }

    private static func readFloatProperty(
        device: AudioDeviceID,
        selector: AudioObjectPropertySelector,
        element: AudioObjectPropertyElement
    ) -> Float32? {
        var address = AudioObjectPropertyAddress(
            mSelector: selector,
            mScope: kAudioDevicePropertyScopeOutput,
            mElement: element
        )
        guard AudioObjectHasProperty(device, &address) else { return nil }

        var value = Float32(0)
        var size = UInt32(MemoryLayout<Float32>.size)
        let status = AudioObjectGetPropertyData(
            device,
            &address,
            0,
            nil,
            &size,
            &value
        )
        return status == noErr ? value : nil
    }

    private static func readUInt32Property(
        device: AudioDeviceID,
        selector: AudioObjectPropertySelector,
        element: AudioObjectPropertyElement
    ) -> UInt32? {
        var address = AudioObjectPropertyAddress(
            mSelector: selector,
            mScope: kAudioDevicePropertyScopeOutput,
            mElement: element
        )
        guard AudioObjectHasProperty(device, &address) else { return nil }

        var value = UInt32(0)
        var size = UInt32(MemoryLayout<UInt32>.size)
        let status = AudioObjectGetPropertyData(
            device,
            &address,
            0,
            nil,
            &size,
            &value
        )
        return status == noErr ? value : nil
    }
}
