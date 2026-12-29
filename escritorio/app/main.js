const { app, BrowserWindow, Menu, ipcMain, shell } = require('electron');
const path = require('path');

let win = null;
let responder = null;      // respuesta pendiente al pedido de puerto
let puertos = [];
let recordado = null;      // placa a la que hay que reconectar sin preguntar
let responderBle = null;

// Puertos internos del sistema que nunca son la placa.
const INTERNOS = /incoming-port|debug-console|wlan-debug|^cu\.SOC$/i;
const datos = p => ({ id: p.portId, n: p.displayName || p.portName || '', d: p.displayName ? p.portName || '' : '' });
const util = p => !INTERNOS.test(`${p.portName || ''} ${p.displayName || ''}`);
const avisar = (canal, dato) => { if (win && !win.isDestroyed()) win.webContents.send(canal, dato); };
const elegir = id => { if (responder) { const r = responder; responder = null; r(id); } };
const elegirBle = id => { if (responderBle) { const r = responderBle; responderBle = null; r(id); } };

function crear() {
  win = new BrowserWindow({
    width: 440, height: 860, minWidth: 340, minHeight: 520,
    backgroundColor: '#1b1d3a', title: 'Relés', autoHideMenuBar: true, show: false,
    icon: process.platform === 'linux' ? path.join(__dirname, 'icono.png') : undefined,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false, backgroundThrottling: false, spellcheck: false }
  });
  win.once('ready-to-show', () => win.show());
  win.on('closed', () => { win = null; });

  const ses = win.webContents.session;
  const local = url => String(url || '').startsWith('file://');
  ses.setPermissionCheckHandler((_w, permiso, origen, d) => permiso === 'serial' && (local(origen) || local(d && d.requestingUrl)));
  ses.setPermissionRequestHandler((_w, _permiso, cb) => cb(false));
  ses.setDevicePermissionHandler(d => d.deviceType === 'serial' && local(d.origin));

  ses.on('select-serial-port', (e, lista, _wc, cb) => {
    e.preventDefault();
    elegir('');
    responder = cb;
    puertos = lista.filter(util);
    if (recordado !== null) {
      const p = puertos.find(x => datos(x).n === recordado);
      recordado = null;
      return elegir(p ? p.portId : '');
    }
    avisar('puertos', puertos.map(datos));
  });
  ses.on('serial-port-added', (_e, p) => {
    if (responder && util(p) && !puertos.some(x => x.portId === p.portId)) { puertos.push(p); avisar('puertos', puertos.map(datos)); }
  });
  ses.on('serial-port-removed', (_e, p) => {
    if (responder) { puertos = puertos.filter(x => x.portId !== p.portId); avisar('puertos', puertos.map(datos)); }
  });

  // Placas BLE: Electron repite este aviso mientras busca.
  win.webContents.on('select-bluetooth-device', (e, lista, cb) => {
    e.preventDefault();
    responderBle = cb;
    avisar('ble', lista.map(d => ({ id: d.deviceId, n: d.deviceName || '', d: '' })));
  });

  win.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  win.webContents.on('will-navigate', e => e.preventDefault());
  win.loadFile(path.join(__dirname, 'interfaz.html'));
}

ipcMain.on('elegir', (_e, id) => elegir(String(id || '')));
ipcMain.on('elegir-ble', (_e, id) => elegirBle(String(id || '')));
// Pide el puerto en nombre de la persona, para reconectar la ultima placa al abrir.
ipcMain.on('reconectar', (e, nombre) => {
  recordado = String(nombre);
  e.sender.executeJavaScript('conectar(true)', true).catch(() => {}).finally(() => { recordado = null; });
});

if (!app.requestSingleInstanceLock()) app.quit();
else {
  app.on('second-instance', () => { if (win) { if (win.isMinimized()) win.restore(); win.focus(); } });
  app.whenReady().then(() => {
    Menu.setApplicationMenu(process.platform !== 'darwin' ? null : Menu.buildFromTemplate([
      { label: 'Relés', submenu: [{ role: 'about', label: 'Acerca de Relés' }, { type: 'separator' }, { role: 'hide', label: 'Ocultar Relés' }, { type: 'separator' }, { role: 'quit', label: 'Salir de Relés' }] },
      { label: 'Edición', submenu: [{ role: 'undo', label: 'Deshacer' }, { role: 'redo', label: 'Rehacer' }, { type: 'separator' }, { role: 'cut', label: 'Cortar' }, { role: 'copy', label: 'Copiar' }, { role: 'paste', label: 'Pegar' }, { role: 'selectAll', label: 'Seleccionar todo' }] },
      { label: 'Ventana', submenu: [{ role: 'minimize', label: 'Minimizar' }, { role: 'close', label: 'Cerrar' }] }
    ]));
    crear();
    app.on('activate', () => { if (!win) crear(); });
  });
  app.on('window-all-closed', () => app.quit());
}
