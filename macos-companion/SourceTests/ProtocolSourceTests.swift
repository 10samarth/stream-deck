import Foundation

@main
struct ProtocolSourceTests {
    static func main() throws {
        let frame = DeckFrame(
            type: .question,
            sequence: 0xBEEF,
            payload: Data("payload".utf8)
        )
        let encoded = try DeckProtocolV2.encode(frame)
        var decoder = DeckFrameDecoder()
        try require(decoder.append(Data(encoded.prefix(3))).isEmpty)
        try require(decoder.append(Data(encoded.dropFirst(3))) == [frame])

        var damaged = encoded
        damaged[damaged.count - 1] ^= 0xFF
        var stream = Data([0x00, 0xA5, 0x00, 0x7F])
        stream.append(damaged)
        stream.append(encoded)
        decoder = DeckFrameDecoder()
        try require(decoder.append(stream) == [frame])

        let options = [
            CodexQuestionOption(
                id: "a",
                label: "A",
                description: "First complete option"
            ),
            CodexQuestionOption(
                id: "b",
                label: "B",
                description: "Second complete option"
            )
        ]
        let question = DeckAgentPayload.question(
            taskId: 1,
            requestId: 2,
            questionId: 3,
            prompt: "Choose one",
            options: options
        )
        try require(question?[13] == 2)
        try require(String(data: question![15...], encoding: .utf8) != nil)

        let answer = DeckAgentPayload.questionAnswer(from: Data([
            1, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 1
        ]))
        try require(answer?.taskId == 1)
        try require(answer?.requestId == 2)
        try require(answer?.questionId == 3)
        try require(answer?.optionIndex == 1)

        let begin = DeckAudioPayload.begin(sessionId: 0x12345678)
        try require(DeckAudioPayload.sessionId(fromBegin: begin) == 0x12345678)
        let audioError = DeckAudioPayload.error(from: Data([
            1, 0x78, 0x56, 0x34, 0x12, DeckAudioErrorCode.overrun.rawValue
        ]))
        try require(audioError?.sessionId == 0x12345678)
        try require(audioError?.code == .overrun)
        let voice = DeckVoicePayload.result(
            sessionId: 9,
            kind: .newTask,
            transcript: String(repeating: "é", count: 100)
        )
        try require(voice[6] == 94)
        try require(String(data: voice[7...], encoding: .utf8) != nil)

        let action = DeckVoicePayload.action(from: Data([1, 9, 0, 0, 0, 0]))
        try require(action?.sessionId == 9 && action?.action == .send)
        try require(DeckAgentPayload.acknowledgedTaskId(
            from: Data([1, 7, 0, 0, 0])
        ) == 7)
        print("Protocol source tests passed")
    }

    private static func require(
        _ condition: @autoclosure () -> Bool
    ) throws {
        if !condition() { throw TestFailure.failed }
    }

    enum TestFailure: Error { case failed }
}
