import SwiftUI

@main
struct NOTE4App: App {
    var body: some Scene {
        WindowGroup { EditorView().ignoresSafeArea(.container, edges: .bottom) }
    }
}
