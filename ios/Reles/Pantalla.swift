import SwiftUI
import WebKit

/// Muestra la interfaz (Interfaz.html, incluida en la app) y la une con el Bluetooth.
struct Pantalla: UIViewRepresentable {
    func makeCoordinator() -> Puente { Puente() }

    func makeUIView(context: Context) -> WKWebView {
        let config = WKWebViewConfiguration()
        config.userContentController.addScriptMessageHandler(context.coordinator, contentWorld: .page, name: "reles")

        // Datos guardados: nombres, colores, escenas y horarios.
        let datos = UserDefaults.standard.string(forKey: "datos") ?? "null"
        config.userContentController.addUserScript(
            WKUserScript(source: "window.datosGuardados = \(datos);", injectionTime: .atDocumentStart, forMainFrameOnly: true))

        let web = WKWebView(frame: .zero, configuration: config)
        web.isOpaque = false
        web.backgroundColor = UIColor(red: 27 / 255, green: 29 / 255, blue: 58 / 255, alpha: 1)
        web.scrollView.backgroundColor = web.backgroundColor
        web.scrollView.contentInsetAdjustmentBehavior = .never
        context.coordinator.web = web
        if let url = Bundle.main.url(forResource: "Interfaz", withExtension: "html") {
            web.loadFileURL(url, allowingReadAccessTo: url)
        }
        return web
    }

    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

/// Recibe los pedidos de la interfaz y le avisa lo que pasa con la placa.
final class Puente: NSObject, WKScriptMessageHandlerWithReply {
    weak var web: WKWebView?
    private let ble = Bluetooth()

    override init() {
        super.init()
        ble.aviso = { [weak self] nombre, dato in self?.avisar(nombre, dato) }
    }

    func userContentController(_ controller: WKUserContentController,
                               didReceive message: WKScriptMessage,
                               replyHandler: @escaping (Any?, String?) -> Void) {
        guard let pedido = message.body as? [String: Any], let accion = pedido["a"] as? String else {
            replyHandler(nil, "Pedido no valido")
            return
        }
        switch accion {
        case "guardar":
            if let texto = pedido["d"] as? String { UserDefaults.standard.set(texto, forKey: "datos") }
            replyHandler(true, nil)
        case "buscar":
            ble.buscar()
            replyHandler(true, nil)
        case "parar":
            ble.pararBusqueda()
            replyHandler(true, nil)
        case "ultima":
            replyHandler(ble.conectarUltima(), nil)
        case "conectar":
            ble.conectar(id: pedido["id"] as? String ?? "")
            replyHandler(true, nil)
        case "desconectar":
            ble.desconectar()
            replyHandler(true, nil)
        case "enviar":
            let bytes = (pedido["d"] as? [NSNumber] ?? []).map { $0.uint8Value }
            ble.enviar(Data(bytes)) { error in
                if let error = error { replyHandler(nil, error) } else { replyHandler(true, nil) }
            }
        default:
            replyHandler(nil, "Pedido desconocido")
        }
    }

    private func avisar(_ nombre: String, _ dato: [String: Any]) {
        guard let json = try? JSONSerialization.data(withJSONObject: dato),
              let texto = String(data: json, encoding: .utf8) else { return }
        web?.evaluateJavaScript("window.desdeIOS && window.desdeIOS('\(nombre)', \(texto));", completionHandler: nil)
    }
}
