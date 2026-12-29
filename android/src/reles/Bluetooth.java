package reles;

import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.location.LocationManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;

import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayDeque;
import java.util.Arrays;
import java.util.List;

/** Bluetooth BLE: busca, conecta y escribe. Todo corre en el hilo principal. */
class Bluetooth {
    interface Aviso { void avisar(String nombre, JSONObject dato); }
    interface Respuesta { void listo(String error); }

    /** Canales de escritura mas comunes en placas con puerto serie BLE, por orden de preferencia. */
    private static final List<String> CONOCIDOS = Arrays.asList("ffe1", "fff2", "ffe9", "6e400002", "fff3", "fff1", "ffe2");
    /** Servicios generales de Bluetooth: no sirven para mandar ordenes. */
    private static final List<String> IGNORADOS = Arrays.asList("1800", "1801", "180a", "180f");

    private static final int NADA = 0, BUSCAR = 1, ULTIMA = 2;

    private static class Orden {
        final byte[] datos;
        final Respuesta r;
        Orden(byte[] d, Respuesta r) { datos = d; this.r = r; }
    }

    private final Activity act;
    private final SharedPreferences pref;
    private final Aviso aviso;
    private final Handler hilo = new Handler(Looper.getMainLooper());
    private final BluetoothAdapter radio;
    private final ArrayDeque<Orden> cola = new ArrayDeque<Orden>();

    private int espera = NADA;            // lo que se hace cuando haya permiso y radio encendida
    private ScanCallback busqueda;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic canal;
    private Orden enCurso;

    Bluetooth(Activity a, SharedPreferences p, Aviso v) {
        act = a;
        pref = p;
        aviso = v;
        BluetoothManager m = (BluetoothManager) a.getSystemService(Context.BLUETOOTH_SERVICE);
        radio = m == null ? null : m.getAdapter();
    }

    // ---- Permisos y radio ----

    private String[] permisos() {
        return Build.VERSION.SDK_INT >= 31
            ? new String[] { "android.permission.BLUETOOTH_SCAN", "android.permission.BLUETOOTH_CONNECT" }
            : new String[] { "android.permission.ACCESS_FINE_LOCATION" };
    }

    private boolean hayPermiso() {
        for (String p : permisos())
            if (act.checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) return false;
        return true;
    }

    private void cuandoSePueda(int accion) {
        espera = accion;
        if (radio == null) { espera = NADA; fallo("Este equipo no tiene Bluetooth."); return; }
        if (!hayPermiso()) { act.requestPermissions(permisos(), 1); return; }
        if (!radio.isEnabled()) { act.startActivityForResult(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE), 2); return; }
        espera = NADA;
        if (accion == BUSCAR) escanear(); else abrirUltima();
    }

    void permisosRespondidos() {
        if (espera == NADA) return;
        if (hayPermiso()) { cuandoSePueda(espera); return; }
        espera = NADA;
        fallo("Falta el permiso de " + (Build.VERSION.SDK_INT >= 31 ? "dispositivos cercanos" : "ubicación") + ". Activalo en los ajustes de la app.");
    }

    void encendidoRespondido(boolean si) {
        if (espera == NADA) return;
        if (si) { cuandoSePueda(espera); return; }
        espera = NADA;
        fallo("El Bluetooth está apagado. Encendelo y probá de nuevo.");
    }

    // ---- Pedidos ----

    void buscar() { cuandoSePueda(BUSCAR); }

    boolean conectarUltima() {
        if (pref.getString("placa", null) == null) return false;
        cuandoSePueda(ULTIMA);
        return true;
    }

    private void escanear() {
        parar();
        if (Build.VERSION.SDK_INT < 31) {
            LocationManager lm = (LocationManager) act.getSystemService(Context.LOCATION_SERVICE);
            if (lm != null && !lm.isProviderEnabled(LocationManager.GPS_PROVIDER) && !lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) {
                fallo("Encendé la ubicación del celular: Android la exige para buscar por Bluetooth.");
                return;
            }
        }
        BluetoothLeScanner s = radio.getBluetoothLeScanner();
        if (s == null) { fallo("El Bluetooth no está listo. Probá de nuevo."); return; }
        busqueda = new ScanCallback() {
            @Override
            public void onScanResult(int tipo, ScanResult r) {
                String n = r.getScanRecord() == null ? null : r.getScanRecord().getDeviceName();
                if (n == null) n = r.getDevice().getName();
                avisar("visto", "id", r.getDevice().getAddress(), "n", n == null ? "" : n, "f", r.getRssi());
            }

            @Override
            public void onScanFailed(int codigo) {
                busqueda = null;
                fallo("No se pudo buscar. Apagá y encendé el Bluetooth, y probá de nuevo.");
            }
        };
        s.startScan(null, new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), busqueda);
    }

    void parar() {
        if (espera == BUSCAR) espera = NADA;
        if (busqueda == null) return;
        BluetoothLeScanner s = radio.getBluetoothLeScanner();
        if (s != null && radio.isEnabled()) s.stopScan(busqueda);
        busqueda = null;
    }

    void conectar(String id) {
        parar();
        if (radio == null || !BluetoothAdapter.checkBluetoothAddress(id)) { fallo("No se encontró esa placa. Buscá de nuevo."); return; }
        abrir(radio.getRemoteDevice(id));
    }

    private void abrirUltima() {
        String id = pref.getString("placa", null);
        if (id != null) conectar(id);
    }

    private final Runnable sinRespuesta = new Runnable() {
        @Override
        public void run() { cortar(); fallo("La placa no respondió. Revisá que tenga corriente y esté cerca."); }
    };

    private void abrir(BluetoothDevice d) {
        cortar();
        gatt = Build.VERSION.SDK_INT >= 23
            ? d.connectGatt(act, false, eventos, BluetoothDevice.TRANSPORT_LE)
            : d.connectGatt(act, false, eventos);
        hilo.postDelayed(sinRespuesta, 12000);
    }

    void desconectar() { cortar(); }

    void cerrar() { parar(); cortar(); }

    private void cortar() {
        hilo.removeCallbacks(sinRespuesta);
        hilo.removeCallbacks(sinConfirmar);
        BluetoothGatt g = gatt;
        gatt = null;
        canal = null;
        if (g != null) { g.disconnect(); g.close(); }
        Orden o = enCurso;
        enCurso = null;
        if (o != null) o.r.listo("Sin conexión");
        while (!cola.isEmpty()) cola.poll().r.listo("Sin conexión");
    }

    // ---- Envio: una orden por vez ----

    void enviar(byte[] datos, Respuesta r) {
        if (gatt == null || canal == null) { r.listo("Sin conexión"); return; }
        cola.add(new Orden(datos, r));
        siguiente();
    }

    private final Runnable sinConfirmar = new Runnable() {
        @Override
        public void run() { terminar("La placa no confirmó la orden"); }
    };

    private void siguiente() {
        if (enCurso != null || cola.isEmpty()) return;
        enCurso = cola.poll();
        canal.setWriteType((canal.getProperties() & BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE) != 0
            ? BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE : BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        canal.setValue(enCurso.datos);
        if (gatt.writeCharacteristic(canal)) hilo.postDelayed(sinConfirmar, 4000);
        else terminar("No se pudo enviar la orden");
    }

    private void terminar(String error) {
        hilo.removeCallbacks(sinConfirmar);
        Orden o = enCurso;
        enCurso = null;
        if (o != null) o.r.listo(error);
        if (canal != null) siguiente();
    }

    // ---- Eventos (llegan en otro hilo) ----

    private final BluetoothGattCallback eventos = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(final BluetoothGatt g, final int estado, final int nuevo) {
            hilo.post(new Runnable() {
                @Override
                public void run() {
                    if (g != gatt) return;
                    if (nuevo == BluetoothGatt.STATE_CONNECTED && estado == BluetoothGatt.GATT_SUCCESS) {
                        g.discoverServices();
                    } else if (nuevo == BluetoothGatt.STATE_DISCONNECTED || estado != BluetoothGatt.GATT_SUCCESS) {
                        boolean lista = canal != null;
                        cortar();
                        if (lista) avisar("perdido");
                        else fallo("No se pudo conectar. Revisá que ninguna otra app esté usando la placa.");
                    }
                }
            });
        }

        @Override
        public void onServicesDiscovered(final BluetoothGatt g, int estado) {
            hilo.post(new Runnable() {
                @Override
                public void run() { if (g == gatt && canal == null) elegirCanal(g); }
            });
        }

        @Override
        public void onCharacteristicWrite(final BluetoothGatt g, BluetoothGattCharacteristic c, final int estado) {
            hilo.post(new Runnable() {
                @Override
                public void run() { if (g == gatt) terminar(estado == BluetoothGatt.GATT_SUCCESS ? null : "La placa rechazó la orden"); }
            });
        }
    };

    private static String corto(java.util.UUID u) {
        String s = u.toString().toLowerCase(java.util.Locale.ROOT);
        return s.endsWith("-0000-1000-8000-00805f9b34fb") ? s.substring(4, 8) : s.substring(0, 8);
    }

    private void elegirCanal(BluetoothGatt g) {
        BluetoothGattCharacteristic mejor = null;
        int puesto = Integer.MAX_VALUE;
        for (BluetoothGattService s : g.getServices()) {
            if (IGNORADOS.contains(corto(s.getUuid()))) continue;
            for (BluetoothGattCharacteristic c : s.getCharacteristics()) {
                if ((c.getProperties() & (BluetoothGattCharacteristic.PROPERTY_WRITE | BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE)) == 0) continue;
                int p = CONOCIDOS.indexOf(corto(c.getUuid()));
                if (p < 0) p = CONOCIDOS.size();
                if (p < puesto) { puesto = p; mejor = c; }
            }
        }
        if (mejor == null) { cortar(); fallo("Ese dispositivo no acepta órdenes."); return; }
        hilo.removeCallbacks(sinRespuesta);
        canal = mejor;
        pref.edit().putString("placa", g.getDevice().getAddress()).apply();
        String n = g.getDevice().getName();
        avisar("listo", "n", n == null ? "" : n);
    }

    // ---- Avisos ----

    private void fallo(String t) { avisar("fallo", "t", t); }

    private void avisar(String nombre, Object... pares) {
        JSONObject o = new JSONObject();
        try {
            for (int i = 0; i < pares.length; i += 2) o.put((String) pares[i], pares[i + 1]);
        } catch (JSONException e) {
            return;
        }
        aviso.avisar(nombre, o);
    }
}
