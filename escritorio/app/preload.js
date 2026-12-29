const { contextBridge, ipcRenderer } = require('electron');
contextBridge.exposeInMainWorld('escritorio', {
  plataforma: process.platform,
  alListar: f => { ipcRenderer.on('puertos', (_e, l) => f('serie', l)); ipcRenderer.on('ble', (_e, l) => f('ble', l)); },
  elegir: (tipo, id) => ipcRenderer.send(tipo === 'ble' ? 'elegir-ble' : 'elegir', id),
  reconectar: nombre => ipcRenderer.send('reconectar', nombre)
});
