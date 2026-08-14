import AppKit

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    private let mainWindowTitle = "Stream Deck Companion"

    func applicationWillUpdate(_ notification: Notification) {
        guard let application = notification.object as? NSApplication else {
            return
        }
        mainWindow(in: application)?.isReleasedWhenClosed = false
    }

    func applicationShouldHandleReopen(
        _ sender: NSApplication,
        hasVisibleWindows flag: Bool
    ) -> Bool {
        guard !flag, let window = mainWindow(in: sender) else {
            return true
        }

        window.makeKeyAndOrderFront(nil)
        sender.activate(ignoringOtherApps: true)
        return false
    }

    private func mainWindow(in application: NSApplication) -> NSWindow? {
        application.windows.first { window in
            window.title == mainWindowTitle && !(window is NSPanel)
        }
    }
}
