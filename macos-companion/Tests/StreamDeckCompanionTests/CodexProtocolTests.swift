import Foundation
import Testing
@testable import StreamDeckCompanion

@Test func jsonValuePreservesAppServerPayload() throws {
    let source = Data(
        #"{"id":7,"method":"turn/start","params":{"enabled":true,"input":["hello",null]}}"#.utf8
    )
    let value = try JSONDecoder().decode(JSONValue.self, from: source)
    let encoded = try JSONEncoder().encode(value)
    let decoded = try JSONDecoder().decode(JSONValue.self, from: encoded)

    #expect(decoded == value)
    #expect(value.objectValue?["id"]?.integerValue == 7)
    #expect(value.objectValue?["method"]?.stringValue == "turn/start")
}
