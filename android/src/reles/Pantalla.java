package reles;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.webkit.JavascriptInterface;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Muestra la interfaz (assets/interfaz.html) y la une con el Bluetooth. */
public class Pantalla extends Activity implements Bluetooth.Aviso {
    private WebView web;
    private Bluetooth ble;
    private SharedPreferences datos;

    @Override
    protected void onCreate(Bundle guardado) {
        super.onCreate(guardado);
        datos = getSharedPreferences("reles", MODE_PRIVATE);
        ble = new Bluetooth(this, datos, this);
        web = new WebView(this);
        web.setBackgroundColor(0xff1b1d3a);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setTextZoom(100);
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView v, String url) {
                return true; // la app no navega a ningun otro lado
            }
        });
        web.addJavascriptInterface(this, "nativo");
        setContentView(web);
        web.loadUrl("file:///android_asset/interfaz.html");
    }

    @Override
    protected void onDestroy() {
        ble.cerrar();
        web.destroy();
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        moveTaskToBack(true); // no corta la conexion ni los horarios
    }

    @Override
    public void onRequestPermissionsResult(int codigo, String[] permisos, int[] respuestas) {
        ble.permisosRespondidos();
    }

    @Override
    protected void onActivityResult(int codigo, int resultado, Intent datos) {
        ble.encendidoRespondido(resultado == RESULT_OK);
    }

    // ---- Pedidos de la interfaz (llegan en otro hilo) ----

    @JavascriptInterface
    public String leerDatos() {
        return datos.getString("datos", "null");
    }

    @JavascriptInterface
    public void pedir(final int id, final String texto) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    atender(id, new JSONObject(texto));
                } catch (JSONException e) {
                    responder(id, "Pedido no valido", false);
                }
            }
        });
    }

    private void atender(final int id, JSONObject p) throws JSONException {
        String a = p.getString("a");
        boolean valor = true;
        if (a.equals("guardar")) {
            datos.edit().putString("datos", p.getString("d")).apply();
        } else if (a.equals("buscar")) {
            ble.buscar();
        } else if (a.equals("parar")) {
            ble.parar();
        } else if (a.equals("ultima")) {
            valor = ble.conectarUltima();
        } else if (a.equals("conectar")) {
            ble.conectar(p.getString("id"));
        } else if (a.equals("desconectar")) {
            ble.desconectar();
        } else if (a.equals("enviar")) {
            JSONArray d = p.getJSONArray("d");
            byte[] b = new byte[d.length()];
            for (int i = 0; i < b.length; i++) b[i] = (byte) d.getInt(i);
            ble.enviar(b, new Bluetooth.Respuesta() {
                @Override
                public void listo(String error) {
                    responder(id, error, true);
                }
            });
            return;
        }
        responder(id, null, valor);
    }

    private void responder(int id, String error, boolean valor) {
        correr("respuestaNativa(" + id + "," + (error == null ? "null" : JSONObject.quote(error)) + "," + valor + ")");
    }

    // ---- Avisos del Bluetooth ----

    @Override
    public void avisar(String nombre, JSONObject dato) {
        // JSON puede traer estos dos caracteres, que cortan una linea de JavaScript.
        String d = dato.toString().replace("\u2028", "").replace("\u2029", "");
        correr("window.desdeIOS&&desdeIOS('" + nombre + "'," + d + ")");
    }

    private void correr(String js) {
        web.evaluateJavascript(js, null);
    }
}
