const http = require('http');
const express = require('express');
const cors = require('cors');
const WebSocket = require('ws');
const { WebSocketServer } = WebSocket;

const PORT = process.env.PORT || 3001;
const ORIGEM_PERMITIDA = process.env.CORS_ORIGIN || 'http://localhost:3000';
const ROTA = '/endpoint-de-comando';
const ROTA_WS = '/ws';
const TEMPO_LIMITE_MS = Number(process.env.TEMPO_LIMITE_MS) || 250;
const INTERVALO_ENVIO_ESP_MS = 100;
const ESP_WS_URL = process.env.ESP_WS_URL || '';
const INTERVALO_RECONEXAO_ESP_MS = 2000;
const PARADO = 'parado';
const FORCA_MAX = 100;

const DIRECOES_VALIDAS = new Set([
  'norte',
  'sul',
  'oeste',
  'leste',
  'nordeste',
  'noroeste',
  'sudeste',
  'sudoeste',
  PARADO,
]);

const app = express();

app.use(cors({ origin: ORIGEM_PERMITIDA }));
app.use(express.json({ limit: '1kb' }));

let estado = { comando: PARADO, eixoX: 0, eixoY: 0 };
let watchdog = null;
let espSocket = null;
let espControleConcedido = false;
let temporizadorReconexaoEsp = null;

function enviarParaDispositivo({ comando, eixoX, eixoY }) {
  if (
    !espControleConcedido ||
    !espSocket ||
    espSocket.readyState !== WebSocket.OPEN
  ) {
    return false;
  }

  const mensagem = {
    Comando: comando,
    EixoX: eixoX,
    EixoY: eixoY,
  };

  espSocket.send(JSON.stringify(mensagem), (erro) => {
    if (erro) {
      console.error('[ESP] Falha ao enviar comando:', erro.message);
    }
  });

  return true;
}

function agendarReconexaoEsp() {
  if (!ESP_WS_URL || temporizadorReconexaoEsp) return;

  temporizadorReconexaoEsp = setTimeout(() => {
    temporizadorReconexaoEsp = null;
    conectarEsp();
  }, INTERVALO_RECONEXAO_ESP_MS);
}

function conectarEsp() {
  if (!ESP_WS_URL) {
    console.log('[ESP] Configure ESP_WS_URL para habilitar a conexão.');
    return;
  }

  if (
    espSocket &&
    (espSocket.readyState === WebSocket.CONNECTING ||
      espSocket.readyState === WebSocket.OPEN)
  ) {
    return;
  }

  console.log(`[ESP] Conectando em ${ESP_WS_URL}`);
  const socket = new WebSocket(ESP_WS_URL);
  espSocket = socket;

  socket.on('open', () => {
    console.log('[ESP] WebSocket conectado; aguardando autorização de controle.');
  });

  socket.on('message', (dados) => {
    const mensagem = dados.toString();

    if (mensagem === 'CONTROL:GRANTED') {
      espControleConcedido = true;
      console.log('[ESP] Controle concedido.');

      // Começa parado e libera o bloqueio inicial do joystick no firmware.
      aplicarComando(PARADO);
      return;
    }

    if (mensagem === 'CONTROL:BUSY') {
      espControleConcedido = false;
      console.error('[ESP] Controle ocupado por outro cliente.');
      socket.close();
      return;
    }

        if (mensagem === 'PONG') return;
  });

  socket.on('close', () => {
    if (espSocket !== socket) return;

    espSocket = null;
    espControleConcedido = false;
    console.log('[ESP] WebSocket desconectado; tentando reconectar.');
    agendarReconexaoEsp();
  });

  socket.on('error', (erro) => {
    console.error('[ESP] Erro no WebSocket:', erro.message);
  });
}

// Converte para inteiro em -100..100. Ausente vira 0; valor inválido vira null.
function normalizarEixo(v) {
  if (v === undefined || v === null || v === '') return 0;
  const n = Number(v);
  if (!Number.isFinite(n)) return null;
  return Math.max(-FORCA_MAX, Math.min(FORCA_MAX, Math.round(n)));
}

function aplicarComando(comando, eixoX = 0, eixoY = 0) {
  // Parado nunca carrega força
  estado =
    comando === PARADO
      ? { comando: PARADO, eixoX: 0, eixoY: 0 }
      : { comando, eixoX, eixoY };

  enviarParaDispositivo(estado);

  // Recarrega o watchdog a cada comando recebido
  clearTimeout(watchdog);
  watchdog = null;

  if (comando !== PARADO) {
    watchdog = setTimeout(() => aplicarComando(PARADO), TEMPO_LIMITE_MS);
  }
}

setInterval(() => {
  if (
    !espControleConcedido ||
    !espSocket ||
    espSocket.readyState !== WebSocket.OPEN
  ) {
    return;
  }

  if (estado.comando === PARADO) {
    espSocket.send('PING', (erro) => {
      if (erro) {
        console.error('[ESP] Falha ao enviar PING:', erro.message);
      }
    });
    return;
  }

  enviarParaDispositivo(estado);
}, INTERVALO_ENVIO_ESP_MS);

// Valida e aplica (usado por HTTP e WebSocket). Retorna true se foi aceito.
function processar(body = {}) {
  const comando = body.Comando ?? body.comando;
  const eixoX = normalizarEixo(body.EixoX ?? body.eixoX);
  const eixoY = normalizarEixo(body.EixoY ?? body.eixoY);

  if (comando === undefined || comando === null || comando === '') {
    aplicarComando(PARADO);
    return true;
  }

  if (!DIRECOES_VALIDAS.has(comando) || eixoX === null || eixoY === null) {
    aplicarComando(PARADO);
    return false;
  }

  aplicarComando(comando, eixoX, eixoY);
  console.log(`Comando recebido: ${comando} (X=${eixoX}, Y=${eixoY})`);
  return true;
}

const resposta = () => ({
  Comando: estado.comando,
  EixoX: estado.eixoX,
  EixoY: estado.eixoY,
});

function responder(res, status = 200) {
  return res.status(status).json(resposta());
}

// ---------- HTTP ----------
app.get(ROTA, (req, res) => {
  responder(res);
});

app.post(ROTA, (req, res) => {
  const ok = processar(req.body);
  responder(res, ok ? 200 : 400);
});

app.use((req, res) => {
  res.sendStatus(404);
});

app.use((err, req, res, next) => {
  if (err.type === 'entity.parse.failed') {
    aplicarComando(PARADO);
    return responder(res, 400);
  }
  console.error('Erro:', err);
  res.sendStatus(500);
});

// ---------- WebSocket ----------
const server = http.createServer(app);
const wss = new WebSocketServer({ server, path: ROTA_WS });

wss.on('connection', (ws) => {
  ws.send(JSON.stringify(resposta())); // estado atual ao conectar

  ws.on('message', (raw) => {
    let msg;
    try {
      msg = JSON.parse(raw);
    } catch {
      aplicarComando(PARADO);
      return ws.send(JSON.stringify({ erro: 'json inválido' }));
    }
    const ok = processar(msg);
    // devolve o id para o cliente medir a latência
    ws.send(JSON.stringify({ id: msg.id, ok, ...resposta() }));
  });

  // Sem ninguém conectado, o robô para
  ws.on('close', () => {
    if (wss.clients.size === 0) aplicarComando(PARADO);
  });
});

server.listen(PORT, () => {
  console.log(`API em http://localhost:${PORT}${ROTA} | WS em ws://localhost:${PORT}${ROTA_WS}`);
  conectarEsp();
});