import CoreBluetooth
import Foundation

/// Bluetooth BLE: busca, conecta y escribe, igual que las apps de tiras LED.
final class Bluetooth: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var aviso: ((String, [String: Any]) -> Void)?

    // Canales de escritura mas comunes en placas con puerto serie BLE, por orden de preferencia.
    private let conocidos = ["FFE1", "FFF2", "FFE9", "6E400002-B5A3-F393-E0A9-E50E24DCCA9E", "FFF3", "FFF1", "FFE2"]
    // Servicios generales de Bluetooth: no sirven para mandar ordenes.
    private let ignorados = ["1800", "1801", "180A", "180F"]

    private var central: CBCentralManager!
    private var vistos: [UUID: CBPeripheral] = [:]
    private var placa: CBPeripheral?
    private var canal: CBCharacteristic?
    private var pendientes = 0
    private var quiereBuscar = false
    private var quiereUltima = false
    private var espera: DispatchWorkItem?
    private var respuesta: ((String?) -> Void)?

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    // MARK: Pedidos de la interfaz

    func buscar() {
        quiereBuscar = true
        vistos.removeAll()
        if central.state == .poweredOn {
            central.scanForPeripherals(withServices: nil, options: nil)
        } else {
            informarEstado()
        }
    }

    func pararBusqueda() {
        quiereBuscar = false
        if central.state == .poweredOn { central.stopScan() }
    }

    /// Vuelve a conectar la ultima placa usada. Devuelve false si todavia no hay ninguna.
    func conectarUltima() -> Bool {
        guard UserDefaults.standard.string(forKey: "placa") != nil else { return false }
        quiereUltima = true
        if central.state == .poweredOn { abrirUltima() }
        return true
    }

    func conectar(id: String) {
        guard let uuid = UUID(uuidString: id), let p = vistos[uuid] else {
            aviso?("fallo", ["t": "No se encontró esa placa. Buscá de nuevo."])
            return
        }
        pararBusqueda()
        abrir(p)
    }

    func desconectar() {
        let p = placa
        limpiar()
        if let p = p, central.state == .poweredOn { central.cancelPeripheralConnection(p) }
    }

    func enviar(_ datos: Data, listo: @escaping (String?) -> Void) {
        guard let p = placa, let c = canal, p.state == .connected else {
            listo("Sin conexión")
            return
        }
        if c.properties.contains(.writeWithoutResponse) {
            p.writeValue(datos, for: c, type: .withoutResponse)
            listo(nil)
        } else {
            respuesta?("Reemplazado por otra orden")
            respuesta = listo
            p.writeValue(datos, for: c, type: .withResponse)
        }
    }

    // MARK: Conexion

    private func abrirUltima() {
        quiereUltima = false
        guard let texto = UserDefaults.standard.string(forKey: "placa"), let uuid = UUID(uuidString: texto),
              let p = central.retrievePeripherals(withIdentifiers: [uuid]).first else {
            aviso?("fallo", ["t": "No se encontró la última placa."])
            return
        }
        abrir(p)
    }

    private func abrir(_ p: CBPeripheral) {
        if let anterior = placa, anterior !== p { central.cancelPeripheralConnection(anterior) }
        limpiar()
        placa = p
        p.delegate = self
        central.connect(p, options: nil)
        let corte = DispatchWorkItem { [weak self] in
            self?.fallar("La placa no respondió. Revisá que tenga corriente y esté cerca.")
        }
        espera = corte
        DispatchQueue.main.asyncAfter(deadline: .now() + 10, execute: corte)
    }

    private func limpiar() {
        espera?.cancel()
        espera = nil
        placa = nil
        canal = nil
        pendientes = 0
        let r = respuesta
        respuesta = nil
        r?("Sin conexión")
    }

    private func fallar(_ texto: String) {
        let p = placa
        limpiar()
        if let p = p, central.state == .poweredOn { central.cancelPeripheralConnection(p) }
        aviso?("fallo", ["t": texto])
    }

    private func informarEstado() {
        switch central.state {
        case .poweredOff:
            aviso?("fallo", ["t": "El Bluetooth está apagado. Encendelo y probá de nuevo."])
        case .unauthorized:
            aviso?("fallo", ["t": "Falta el permiso. Activalo en Ajustes del iPhone, Privacidad, Bluetooth."])
        case .unsupported:
            aviso?("fallo", ["t": "Este equipo no tiene Bluetooth BLE. El simulador tampoco."])
        default:
            break
        }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        if central.state == .poweredOn {
            if quiereBuscar { buscar() }
            if quiereUltima { abrirUltima() }
            return
        }
        if placa != nil {
            limpiar()
            aviso?("perdido", [:])
        }
        if quiereBuscar || quiereUltima { informarEstado() }
    }

    func centralManager(_ central: CBCentralManager, didDiscover p: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        vistos[p.identifier] = p
        let nombre = (advertisementData[CBAdvertisementDataLocalNameKey] as? String) ?? p.name ?? ""
        aviso?("visto", ["id": p.identifier.uuidString, "n": nombre, "f": RSSI.intValue])
    }

    func centralManager(_ central: CBCentralManager, didConnect p: CBPeripheral) {
        guard p === placa else { return }
        p.discoverServices(nil)
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect p: CBPeripheral, error: Error?) {
        guard p === placa else { return }
        fallar("No se pudo conectar. Revisá que ninguna otra app esté usando la placa.")
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral p: CBPeripheral, error: Error?) {
        guard p === placa else { return }
        let estabaLista = canal != nil
        limpiar()
        if estabaLista {
            aviso?("perdido", [:])
        } else {
            aviso?("fallo", ["t": "La placa cortó la conexión."])
        }
    }

    // MARK: Buscar el canal donde se escriben las ordenes

    func peripheral(_ p: CBPeripheral, didDiscoverServices error: Error?) {
        guard p === placa else { return }
        let servicios = (p.services ?? []).filter { !ignorados.contains($0.uuid.uuidString) }
        if servicios.isEmpty {
            fallar("Ese dispositivo no acepta órdenes.")
            return
        }
        pendientes = servicios.count
        servicios.forEach { p.discoverCharacteristics(nil, for: $0) }
    }

    func peripheral(_ p: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard p === placa, canal == nil else { return }
        pendientes -= 1
        guard pendientes <= 0 else { return }

        let escribibles = (p.services ?? [])
            .filter { !ignorados.contains($0.uuid.uuidString) }
            .flatMap { $0.characteristics ?? [] }
            .filter { $0.properties.contains(.write) || $0.properties.contains(.writeWithoutResponse) }
        let preferido = conocidos.lazy.compactMap { uuid in
            escribibles.first { $0.uuid.uuidString == uuid }
        }.first

        guard let elegido = preferido ?? escribibles.first else {
            fallar("Ese dispositivo no acepta órdenes.")
            return
        }
        espera?.cancel()
        espera = nil
        canal = elegido
        UserDefaults.standard.set(p.identifier.uuidString, forKey: "placa")
        aviso?("listo", ["n": p.name ?? "", "c": elegido.uuid.uuidString])
    }

    func peripheral(_ p: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        let r = respuesta
        respuesta = nil
        r?(error?.localizedDescription)
    }
}
