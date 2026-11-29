import AppKit
import SwiftUI
import UniformTypeIdentifiers

@MainActor
struct DeckButtonsView: View {
    @EnvironmentObject private var controller: CompanionController
    @State private var selectedSlot = 0
    @State private var showingResetConfirmation = false
    @State private var showingDeleteConfirmation = false

    private let columns = [
        GridItem(.flexible(), spacing: 12),
        GridItem(.flexible(), spacing: 12)
    ]

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            pagePicker
            buttonGrid
            editor
            syncFooter
        }
        .confirmationDialog(
            "Restore the original four-page layout?",
            isPresented: $showingResetConfirmation
        ) {
            Button("Restore Defaults", role: .destructive) {
                selectedSlot = 0
                controller.restoreDefaultDeckButtons()
            }
        } message: {
            Text("Click Save & Send afterward to apply the restored layout to the deck.")
        }
        .alert("Delete Page \(selectedPage + 1)?", isPresented: $showingDeleteConfirmation) {
            Button("Cancel", role: .cancel) {}
            Button("Delete Page", role: .destructive) {
                let page = selectedPage
                if controller.deleteDeckPage(at: page) {
                    selectedSlot = min(page, controller.deckPageCount - 1)
                        * DeckButtonConfiguration.buttonsPerPage
                }
            }
        } message: {
            Text("This removes the page and its four buttons. Click Save & Send to Deck to apply the change.")
        }
    }

    private var pagePicker: some View {
        HStack {
            Label("Deck layout", systemImage: "rectangle.grid.2x2")
                .font(.headline)
            Spacer()
            Picker("Page", selection: pageSelection) {
                ForEach(0..<controller.deckPageCount, id: \.self) { page in
                    Text("Page \(page + 1)").tag(page)
                }
            }
            .labelsHidden()
            .pickerStyle(.menu)
            .fixedSize()
            Button {
                let firstSlot = controller.deckButtons.count
                controller.addDeckPage()
                if controller.deckButtons.indices.contains(firstSlot) {
                    selectedSlot = firstSlot
                }
            } label: {
                Label("Add Page", systemImage: "plus")
            }
            .disabled(controller.deckPageCount >= DeckButtonConfiguration.maximumPageCount)
            .help("Add four empty buttons, up to \(DeckButtonConfiguration.maximumPageCount) pages")
            Button {
                showingDeleteConfirmation = true
            } label: {
                Label("Delete Page", systemImage: "trash")
            }
            .disabled(controller.deckPageCount <= DeckButtonConfiguration.defaultPageCount)
            .help("Delete the selected page. The deck requires at least four pages.")
        }
    }

    private var buttonGrid: some View {
        LazyVGrid(columns: columns, spacing: 12) {
            ForEach(pageSlots, id: \.self) { slot in
                let button = controller.deckButtons[slot]
                Button {
                    selectedSlot = slot
                } label: {
                    HStack(spacing: 13) {
                        Image(systemName: button.icon.systemImage)
                            .font(.system(size: 24, weight: .semibold))
                            .frame(width: 34)
                        VStack(alignment: .leading, spacing: 2) {
                            Text(button.kind == .empty ? "Empty" : button.label)
                                .font(.headline)
                                .lineLimit(1)
                            Text("Button \(button.position + 1)")
                                .font(.caption)
                                .opacity(0.75)
                        }
                        Spacer()
                    }
                    .foregroundStyle(button.color.usesDarkText ? Color.black : Color.white)
                    .padding(.horizontal, 16)
                    .frame(maxWidth: .infinity, minHeight: 72)
                    .background(
                        RoundedRectangle(cornerRadius: 13)
                            .fill(button.kind == .empty ? Color.secondary.opacity(0.16) : button.color.color)
                    )
                    .overlay(
                        RoundedRectangle(cornerRadius: 13)
                            .stroke(
                                selectedSlot == slot ? Color.accentColor : Color.primary.opacity(0.12),
                                lineWidth: selectedSlot == slot ? 3 : 1
                            )
                    )
                }
                .buttonStyle(.plain)
            }
        }
    }

    private var editor: some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 13) {
                HStack {
                    Text("Page \(selectedPage + 1), Button \(selectedButton.wrappedValue.position + 1)")
                        .font(.headline)
                    Spacer()
                    Menu("Apply Preset") {
                        ForEach(DeckButtonPreset.all) { preset in
                            Button(preset.title) {
                                controller.deckButtons[selectedSlot] =
                                    preset.configuration(for: selectedSlot)
                            }
                        }
                    }
                }

                Picker("Action", selection: selectedKind) {
                    ForEach(DeckActionKind.allCases) { kind in
                        Text(kind.displayName).tag(kind)
                    }
                }

                if selectedButton.wrappedValue.kind != .empty {
                    HStack {
                        TextField("Button label", text: selectedButton.label)
                            .textFieldStyle(.roundedBorder)
                        Text("\(selectedButton.wrappedValue.label.utf8.count)/15")
                            .font(.caption.monospacedDigit())
                            .foregroundStyle(.secondary)
                            .frame(width: 38, alignment: .trailing)
                    }

                    if selectedButton.wrappedValue.kind.requiresTarget {
                        HStack {
                            TextField(targetPlaceholder, text: selectedButton.target)
                                .textFieldStyle(.roundedBorder)
                            if selectedButton.wrappedValue.kind == .openApplication {
                                Button("Choose App…") {
                                    chooseApplication()
                                }
                            }
                        }
                    }

                    if selectedButton.wrappedValue.kind == .shellCommand {
                        VStack(alignment: .leading, spacing: 5) {
                            Text("Shell script")
                            TextEditor(text: shellScript)
                                .font(.body.monospaced())
                                .autocorrectionDisabled()
                                .frame(minHeight: 110)
                                .accessibilityLabel("Shell script")
                                .id(selectedSlot)
                            Text("Runs with zsh on this Mac while the companion is open and the deck is connected.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                    }

                    HStack {
                        Picker("Icon", selection: selectedButton.icon) {
                            ForEach(DeckIcon.allCases) { icon in
                                Label(icon.displayName, systemImage: icon.systemImage)
                                    .tag(icon)
                            }
                        }

                        Picker("Color", selection: selectedButton.color) {
                            ForEach(DeckColorChoice.allCases) { choice in
                                HStack {
                                    Circle().fill(choice.color).frame(width: 10, height: 10)
                                    Text(choice.displayName)
                                }
                                .tag(choice)
                            }
                        }
                    }
                }
            }
            .padding(8)
        }
    }

    private var syncFooter: some View {
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text(syncTitle)
                    .font(.callout.weight(.medium))
            }
            Spacer()
            Button("Restore Defaults") {
                showingResetConfirmation = true
            }
            Button("Save & Send to Deck") {
                controller.saveAndSyncDeckButtons()
            }
            .buttonStyle(.borderedProminent)
        }
    }

    private var selectedButton: Binding<DeckButtonConfiguration> {
        let slot = selectedSlot
        return Binding(
            get: {
                controller.deckButtons.indices.contains(slot)
                    ? controller.deckButtons[slot] : .empty(at: slot)
            },
            set: {
                if controller.deckButtons.indices.contains(slot) {
                    controller.deckButtons[slot] = $0
                }
            }
        )
    }

    private var selectedKind: Binding<DeckActionKind> {
        Binding(
            get: { selectedButton.wrappedValue.kind },
            set: { kind in
                var button = selectedButton.wrappedValue
                button.kind = kind
                if kind == .shellCommand && button.icon == .none {
                    button.icon = .terminal
                }
                selectedButton.wrappedValue = button
            }
        )
    }

    private var shellScript: Binding<String> {
        let button = selectedButton
        return Binding(
            get: { button.wrappedValue.shellCommand?.script ?? "" },
            set: { button.wrappedValue.shellCommand = DeckShellCommand(script: $0) }
        )
    }

    private var selectedPage: Int {
        selectedSlot / DeckButtonConfiguration.buttonsPerPage
    }

    private var pageSelection: Binding<Int> {
        Binding(
            get: { selectedPage },
            set: { selectedSlot = $0 * DeckButtonConfiguration.buttonsPerPage }
        )
    }

    private var pageSlots: Range<Int> {
        let start = selectedPage * DeckButtonConfiguration.buttonsPerPage
        return start..<(start + DeckButtonConfiguration.buttonsPerPage)
    }

    private var targetPlaceholder: String {
        selectedButton.wrappedValue.kind == .openApplication
            ? "Application name, for example: Safari"
            : "Complete URL, for example: https://example.com"
    }

    private var syncTitle: String {
        switch controller.deckConfigurationSyncState {
        case .waiting:
            return "Waiting for the deck"
        case .syncing:
            return "Sending layout…"
        case .synced(let date):
            return "Layout sent at \(date.formatted(date: .omitted, time: .shortened))"
        case .firmwareUpdateRequired:
            return "Update the deck firmware to use this layout"
        }
    }

    private func chooseApplication() {
        let panel = NSOpenPanel()
        panel.title = "Choose an Application"
        panel.prompt = "Choose"
        panel.directoryURL = URL(fileURLWithPath: "/Applications")
        panel.allowedContentTypes = [.application]
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        panel.resolvesAliases = true

        guard panel.runModal() == .OK, let url = panel.url else { return }
        let applicationName = url.deletingPathExtension().lastPathComponent
        selectedButton.wrappedValue.target = applicationName
        if selectedButton.wrappedValue.label.isEmpty ||
           selectedButton.wrappedValue.label == "My App" {
            selectedButton.wrappedValue.label = String(applicationName.prefix(15))
        }
        if selectedButton.wrappedValue.icon == .none {
            selectedButton.wrappedValue.icon = .customApplication
        }
    }
}

private extension DeckColorChoice {
    var usesDarkText: Bool {
        switch self {
        case .lightGray, .white, .gold, .offWhite:
            return true
        default:
            return false
        }
    }
}
