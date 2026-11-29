import Testing
@testable import StreamDeckCompanion

@Test func deletingMiddlePagePreservesAndRenumbersRemainingButtons() throws {
    var buttons = DeckButtonConfiguration.defaults
    buttons.append(contentsOf: (16..<24).map(DeckButtonConfiguration.empty(at:)))
    let command = DeckShellCommand(script: "pwd")
    buttons[9].kind = .shellCommand
    buttons[9].shellCommand = command

    let remaining = try #require(DeckButtonConfiguration.removingPage(1, from: buttons))

    #expect(remaining.count == 20)
    #expect(remaining.map(\.slot) == Array(0..<20))
    #expect(Array(remaining.prefix(4)) == Array(buttons.prefix(4)))
    #expect(remaining.dropFirst(4).map(\.label) == buttons.dropFirst(8).map(\.label))
    #expect(remaining[5].shellCommand == command)
    let lines = try DeckButtonConfiguration.protocolLines(for: remaining)
    #expect(lines.first == "CONFIG BEGIN 2 5")
}

@Test func deletingLastPageStopsAtFourPages() throws {
    let defaults = DeckButtonConfiguration.defaults
    let buttons = defaults + (16..<20).map(DeckButtonConfiguration.empty(at:))
    #expect(DeckButtonConfiguration.removingPage(-1, from: buttons) == nil)
    #expect(DeckButtonConfiguration.removingPage(5, from: buttons) == nil)

    let remaining = try #require(DeckButtonConfiguration.removingPage(4, from: buttons))
    #expect(remaining == defaults)
    #expect(DeckButtonConfiguration.removingPage(0, from: remaining) == nil)
    let lines = try DeckButtonConfiguration.protocolLines(for: remaining)
    #expect(lines.first == "CONFIG BEGIN 1")
}
