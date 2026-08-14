import Foundation
import Testing
@testable import StreamDeckCompanion

@Test func frameRoundTripAcrossPartialReads() throws {
    let source = DeckFrame(
        type: .taskSnapshot,
        sequence: 0xBEEF,
        payload: Data("running".utf8)
    )
    let encoded = try DeckProtocolV2.encode(source)
    var decoder = DeckFrameDecoder()
    #expect(decoder.append(Data(encoded.prefix(5))).isEmpty)
    #expect(decoder.append(Data(encoded.dropFirst(5))) == [source])
}

@Test func decoderResynchronizesAfterGarbageAndBadChecksum() throws {
    var damaged = try DeckProtocolV2.encode(
        DeckFrame(type: .ping, sequence: 1, payload: Data())
    )
    damaged[damaged.count - 1] ^= 0xFF
    let expected = DeckFrame(
        type: .notification,
        sequence: 2,
        payload: Data("done".utf8)
    )
    let valid = try DeckProtocolV2.encode(expected)
    var input = Data([0x00, 0xFF, DeckProtocolV2.magic0, 0x00])
    input.append(damaged)
    input.append(valid)
    var decoder = DeckFrameDecoder()
    #expect(decoder.append(input) == [expected])
}

@Test func multipleFramesDecodeFromOneRead() throws {
    let first = DeckFrame(type: .hello, sequence: 10, payload: Data([2]))
    let second = DeckFrame(
        type: .audioChunk,
        sequence: 11,
        payload: Data(repeating: 7, count: 640)
    )
    var input = try DeckProtocolV2.encode(first)
    input.append(try DeckProtocolV2.encode(second))
    var decoder = DeckFrameDecoder()
    #expect(decoder.append(input) == [first, second])
}

@Test func oversizedPayloadIsRejected() {
    let size = DeckProtocolV2.maximumPayloadSize + 1
    let frame = DeckFrame(
        type: .audioChunk,
        sequence: 0,
        payload: Data(repeating: 0, count: size)
    )
    do {
        _ = try DeckProtocolV2.encode(frame)
        Issue.record("Expected an oversized payload error.")
    } catch {
        #expect(error as? DeckProtocolError == .payloadTooLarge(size))
    }
}

@Test func knownCrcVector() {
    #expect(DeckProtocolV2.crc16("123456789".utf8) == 0x29B1)
}

@Test func taskSnapshotPayloadUsesBoundedValidUtf8() {
    let payload = DeckAgentPayload.taskSnapshot(
        id: 0x78563412,
        state: .running,
        elapsedSeconds: 90,
        title: String(repeating: "é", count: 20),
        activity: "Working",
        recap: nil
    )
    #expect(Array(payload[1...4]) == [0x12, 0x34, 0x56, 0x78])
    #expect(payload[5] == DeckTaskState.running.rawValue)
    #expect(payload[10] == 30)
    let titleEnd = 13 + Int(payload[10])
    #expect(String(data: payload[13..<titleEnd], encoding: .utf8) != nil)
}

@Test func taskIdPayloadDecodesLittleEndian() {
    #expect(DeckAgentPayload.taskId(
        from: Data([0x78, 0x56, 0x34, 0x12])
    ) == 0x12345678)
    #expect(DeckAgentPayload.taskId(from: Data([0])) == nil)
}

@Test func audioBeginPayloadRequiresFixedLocalFormat() {
    let begin = DeckAudioPayload.begin(sessionId: 0x12345678)
    #expect(DeckAudioPayload.sessionId(fromBegin: begin) == 0x12345678)
    var unsupported = begin
    unsupported[8] = 2
    #expect(DeckAudioPayload.sessionId(fromBegin: unsupported) == nil)
}

@Test func audioErrorRequiresSessionAndKnownCode() {
    let decoded = DeckAudioPayload.error(from: Data([
        1, 0x78, 0x56, 0x34, 0x12, DeckAudioErrorCode.overrun.rawValue
    ]))
    #expect(decoded?.sessionId == 0x12345678)
    #expect(decoded?.code == .overrun)
    #expect(DeckAudioPayload.error(from: Data([1, 0, 0, 0, 0, 9])) == nil)
}

@Test func voiceActionRequiresMatchingSchemaAndAction() {
    let decoded = DeckVoicePayload.action(from: Data([
        1, 0x78, 0x56, 0x34, 0x12, DeckVoiceAction.send.rawValue
    ]))
    #expect(decoded?.sessionId == 0x12345678)
    #expect(decoded?.action == .send)
    #expect(DeckVoicePayload.action(from: Data([1, 0, 0, 0, 0, 7])) == nil)
}

@Test func voiceResultIsCorrelatedAndUtf8Bounded() {
    let payload = DeckVoicePayload.result(
        sessionId: 0x12345678,
        kind: .questionAnswer,
        transcript: String(repeating: "é", count: 100)
    )
    #expect(Array(payload[1...4]) == [0x78, 0x56, 0x34, 0x12])
    #expect(payload[5] == DeckVoiceResultKind.questionAnswer.rawValue)
    #expect(payload[6] == 94)
    #expect(String(data: payload[7...], encoding: .utf8) != nil)
}

@Test func notificationAcknowledgementRequiresSchema() {
    #expect(DeckAgentPayload.acknowledgedTaskId(
        from: Data([1, 0x78, 0x56, 0x34, 0x12])
    ) == 0x12345678)
    #expect(DeckAgentPayload.acknowledgedTaskId(
        from: Data([2, 0x78, 0x56, 0x34, 0x12])
    ) == nil)
}

@Test func approvalDecisionRequiresVersionAndCorrelationFields() {
    let payload = Data([
        1,
        0x78, 0x56, 0x34, 0x12,
        0xEF, 0xCD, 0xAB, 0x90,
        0
    ])
    let decoded = DeckAgentPayload.approvalDecision(from: payload)
    #expect(decoded?.taskId == 0x12345678)
    #expect(decoded?.requestId == 0x90ABCDEF)
    #expect(decoded?.decision == .accept)
    #expect(DeckAgentPayload.approvalDecision(from: Data(payload.dropLast())) == nil)
}

@Test func questionPayloadAndAnswerAreBoundedAndCorrelated() {
    let options = [
        CodexQuestionOption(id: "one", label: "First", description: nil),
        CodexQuestionOption(id: "two", label: "Second", description: nil)
    ]
    let encoded = DeckAgentPayload.question(
        taskId: 7,
        requestId: 8,
        questionId: 9,
        prompt: "Choose one",
        options: options
    )
    #expect(encoded != nil)
    #expect(encoded?[13] == 2)
    #expect(encoded?[14] == 10)
    let answer = Data([
        1,
        7, 0, 0, 0,
        8, 0, 0, 0,
        9, 0, 0, 0,
        1
    ])
    let decoded = DeckAgentPayload.questionAnswer(from: answer)
    #expect(decoded?.taskId == 7)
    #expect(decoded?.requestId == 8)
    #expect(decoded?.questionId == 9)
    #expect(decoded?.optionIndex == 1)
}

@Test func unsafeDeckQuestionsAreNotEncoded() {
    let noOptions: [CodexQuestionOption] = []
    #expect(DeckAgentPayload.question(
        taskId: 1,
        requestId: 2,
        questionId: 3,
        prompt: "Free text",
        options: noOptions
    ) == nil)
    #expect(DeckAgentPayload.question(
        taskId: 1,
        requestId: 2,
        questionId: 3,
        prompt: String(repeating: "x", count: 80),
        options: [CodexQuestionOption(id: "1", label: "One", description: nil)]
    ) == nil)
    let tooMany = (0..<4).map {
        CodexQuestionOption(id: "\($0)", label: "\($0)", description: nil)
    }
    #expect(DeckAgentPayload.question(
        taskId: 1,
        requestId: 2,
        questionId: 3,
        prompt: "Choose",
        options: tooMany
    ) == nil)
}
