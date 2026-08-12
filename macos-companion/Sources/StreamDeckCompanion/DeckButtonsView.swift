import AppKit
import SwiftUI
import UniformTypeIdentifiers

@MainActor
struct DeckButtonsView: View {
    @EnvironmentObject private var controller: CompanionController
    @State private var selectedPage = 0
    @State private var selectedSlot = 0
    @State private var showingResetConfirmation = false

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
            "Restore the original 16-button layout?",
            isPresented: $showingResetConfirmation
        ) {
            Button("Restore Defaults", role: .destructive) {
                controller.restoreDefaultDeckButtons()
                selectedPage = 0
                selectedSlot = 0
            }
        } message: {
            Text("Click Save & Send afterward to apply the restored layout to the deck.")
        }
    }

    private var pagePicker: some View {
        HStack {
            Label("Deck layout", systemImage: "rectangle.grid.2x2")
                .font(.headline)
            Spacer()
            Picker("Page", selection: $selectedPage) {
                ForEach(0..<4, id: \.self) { page in
                    Text("Page \(page + 1)").tag(page)
                }
            }
            .labelsHidden()
            .pickerStyle(.segmented)
            .frame(width: 310)
            .onChange(of: selectedPage) { page in
                selectedSlot = page * 4
            }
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
                    Text("Page \(selectedPage + 1), Button \(selectedSlot % 4 + 1)")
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

                Picker("Action", selection: selectedButton.kind) {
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
                Text("The deck stores the layout and can use it without the companion running.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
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
        Binding(
            get: { controller.deckButtons[selectedSlot] },
            set: { controller.deckButtons[selectedSlot] = $0 }
        )
    }

    private var pageSlots: Range<Int> {
        let start = selectedPage * 4
        return start..<(start + 4)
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
