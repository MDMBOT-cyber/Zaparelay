import SwiftUI

@main
struct RelesApp: App {
    var body: some Scene {
        WindowGroup {
            Pantalla()
                .ignoresSafeArea()
                .preferredColorScheme(.dark)
        }
    }
}
