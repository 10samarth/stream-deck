import Foundation
import Testing
@testable import StreamDeckCompanion

@Test func contextWirePayloadUsesTheFirmwareLayout() {
    let generation: UInt32 = 0x12345678
    #expect(DeckContextPayload.snapshot(.vsCode, generation: generation) ==
        Data([1, 4, 0x78, 0x56, 0x34, 0x12]))
    #expect(DeckContextPayload.snapshot(.firefox, generation: generation) ==
        Data([1, 7, 0x78, 0x56, 0x34, 0x12]))

    let tap = DeckContextPayload.tap(Data([1, 3, 0x78, 0x56, 0x34, 0x12]))
    #expect(tap?.generation == generation)
    #expect(tap?.slot == 3)
    #expect(DeckContextPayload.tap(Data([1, 4, 0, 0, 0, 0])) == nil)
    #expect(DeckContextPayload.tap(Data([2, 0, 0, 0, 0, 0])) == nil)
    #expect(DeckContextPayload.tap(Data([1, 0, 0])) == nil)
}

@Test func firefoxBrowsingCommandsRequireTheSameTabTarget() throws {
    let bridge = FirefoxContextBridge()
    let target = UUID()
    let firstTab = Data(#"{"kind":"browsing","target":"\#(target)"}"#.utf8)
    let otherTab = Data(#"{"kind":"browsing","target":"\#(UUID())"}"#.utf8)
    let noTarget = Data(#"{"kind":"browsing"}"#.utf8)

    #expect(bridge.exchange(firstTab) == Data())
    let report = try #require(bridge.current())
    bridge.enqueue(.closeOtherTabs, for: report)
    #expect(bridge.exchange(otherTab) == Data())
    #expect(bridge.exchange(firstTab) == Data())

    bridge.enqueue(.toggleBookmark, for: report)
    let command = try #require(bridge.exchange(firstTab))
    let response = try #require(JSONSerialization.jsonObject(with: command) as? [String: String])
    #expect(response == ["action": "toggleBookmark", "target": target.uuidString])

    #expect(bridge.exchange(noTarget) == Data())
    bridge.enqueue(.closeOtherTabs, for: try #require(bridge.current()))
    #expect(bridge.exchange(noTarget) == Data())
}

@Test func firefoxCommandsStayWithTheReportedTabAndPlaybackState() throws {
    let bridge = FirefoxContextBridge()
    let first = UUID()
    let second = UUID()
    func body(_ target: UUID, kind: String) -> Data {
        Data(#"{"kind":"\#(kind)","target":"\#(target)"}"#.utf8)
    }
    let playing = body(first, kind: "playing")
    let paused = body(first, kind: "paused")
    let otherTab = body(second, kind: "playing")

    #expect(bridge.exchange(playing) == Data())
    let current = try #require(bridge.current())
    bridge.enqueue(.pause, for: current)
    let command = try #require(bridge.exchange(playing))
    let response = try #require(JSONSerialization.jsonObject(with: command) as? [String: String])
    #expect(response["action"] == "pause")
    #expect(response["target"] == first.uuidString)
    #expect(bridge.exchange(playing) == Data())

    bridge.enqueue(.pause, for: current)
    #expect(bridge.exchange(otherTab) == Data())
    #expect(bridge.exchange(playing) == Data())
    bridge.enqueue(.pause, for: current)
    #expect(bridge.exchange(paused) == Data())
    #expect(bridge.exchange(playing) == Data())
    #expect(bridge.exchange(Data(#"{"kind":"playing"}"#.utf8)) == nil)
}
