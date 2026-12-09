#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <atomic>
#include <cstring>
#include "movimento.h"
#include "protocolo.h"

constexpr uint32_t TEMPO_LIMITE_MS = 300;
constexpr uint32_t ENCERRANDO_CONTROLE = 0xFFFFFFFF;
constexpr int PERCENTUAL_GIRO_NA_CURVA = 50; // provisório; calibrar depois
const char *nomeRede = "Grupo3_Balloone";
const char *senhaRede = "12345678";
constexpr uint8_t PINO_LED_WIFI = 15;
constexpr uint32_t INTERVALO_PISCA_LED_WIFI_MS = 500;
constexpr uint8_t PINO_IN1_MOTOR1 = 13;
constexpr uint8_t PINO_IN2_MOTOR1 = 14;
constexpr uint8_t PINO_IN1_MOTOR2 = 32;
constexpr uint8_t PINO_IN2_MOTOR2 = 33;

constexpr uint8_t CANAL_IN1_MOTOR1 = 0;
constexpr uint8_t CANAL_IN2_MOTOR1 = 1;
constexpr uint8_t CANAL_IN1_MOTOR2 = 2;
constexpr uint8_t CANAL_IN2_MOTOR2 = 3;

constexpr uint32_t FREQUENCIA_PWM_MOTORES_HZ = 1000;
constexpr uint8_t RESOLUCAO_PWM_MOTORES_BITS = 8;
constexpr int PWM_MAXIMO = 255;

AsyncWebServer servidorHttp(80);
AsyncWebSocket websocket("/ws");

constexpr uint32_t SEM_CONTROLADOR = 0;
std::atomic<uint32_t> idControlador{SEM_CONTROLADOR};
std::atomic<uint32_t> ultimaMensagemValidaMs{0};
std::atomic<int> sentidoMotorEsquerdo{SEM_ACIONAMENTO};
std::atomic<int> intensidadeMotorEsquerdo{0};
std::atomic<int> sentidoMotorDireito{SEM_ACIONAMENTO};
std::atomic<int> intensidadeMotorDireito{0};
std::atomic<bool> freioAtivo{true};
std::atomic<bool> joystickBloqueado{true};
bool pontoAcessoAtivo = false;
bool estadoLedWifiAceso = false;
uint32_t ultimaAlternanciaLedWifiMs = 0;

void atualizarLedWifi() {
    if (!pontoAcessoAtivo) {
        digitalWrite(PINO_LED_WIFI, HIGH);
        estadoLedWifiAceso = false;
        return;
    }

    if (WiFi.softAPgetStationNum() > 0) {
        digitalWrite(PINO_LED_WIFI, LOW);
        estadoLedWifiAceso = true;
        return;
    }

    const uint32_t agora = millis();

    if (agora - ultimaAlternanciaLedWifiMs >= INTERVALO_PISCA_LED_WIFI_MS) {
        ultimaAlternanciaLedWifiMs = agora;
        estadoLedWifiAceso = !estadoLedWifiAceso;
        digitalWrite(PINO_LED_WIFI, estadoLedWifiAceso ? LOW : HIGH);
    }
}

void configurarPinoPwmMotor(uint8_t pino, uint8_t canal) {
    ledcSetup(canal, FREQUENCIA_PWM_MOTORES_HZ, RESOLUCAO_PWM_MOTORES_BITS);
    ledcAttachPin(pino, canal);
    ledcWrite(canal, 0);
}

void aplicarSaidaMotor(
    uint8_t canalA,
    uint8_t canalB,
    int sentido,
    int intensidade,
    bool freio
) {
    if (freio || sentido == SEM_ACIONAMENTO || intensidade <= 0) {
        ledcWrite(canalA, 0);
        ledcWrite(canalB, 0);
        return;
    }

    intensidade = constrain(intensidade, 0, 100);
    const int duty = map(intensidade, 0, 100, 0, PWM_MAXIMO);

    if (sentido == FRENTE) {
        ledcWrite(canalA, duty);
        ledcWrite(canalB, 0);
    } else if (sentido == RE) {
        ledcWrite(canalA, 0);
        ledcWrite(canalB, duty);
    } else {
        ledcWrite(canalA, 0);
        ledcWrite(canalB, 0);
    }
}

void atualizarSaidasMotores() {
    const bool freio = freioAtivo.load();

    aplicarSaidaMotor(
        CANAL_IN1_MOTOR1,
        CANAL_IN2_MOTOR1,
        sentidoMotorEsquerdo.load(),
        intensidadeMotorEsquerdo.load(),
        freio
    );

    aplicarSaidaMotor(
        CANAL_IN1_MOTOR2,
        CANAL_IN2_MOTOR2,
        sentidoMotorDireito.load(),
        intensidadeMotorDireito.load(),
        freio
    );
}

void pararComandoDeMovimento() {
    sentidoMotorEsquerdo = SEM_ACIONAMENTO;
    intensidadeMotorEsquerdo = 0;
    sentidoMotorDireito = SEM_ACIONAMENTO;
    intensidadeMotorDireito = 0;
    freioAtivo = true;
}

void analisarMensagemDeControle(
    AsyncWebSocketClient *cliente,
    const uint8_t *dados,
    size_t tamanho
) {
    char mensagem[128];

    if (tamanho == 0 ||
        tamanho >= sizeof(mensagem) ||
        std::memchr(dados, '\0', tamanho) != nullptr) {
        pararComandoDeMovimento();
        return;
    }

    std::memcpy(mensagem, dados, tamanho);
    mensagem[tamanho] = '\0';

    if (std::strcmp(mensagem, "PING") == 0) {
        ultimaMensagemValidaMs = millis();
        cliente->text("PONG");
        return;
    }

    if (std::strcmp(mensagem, "BRAKE") == 0) {
        ultimaMensagemValidaMs = millis();
        pararComandoDeMovimento();
        return;
    }

    Movimento movimento;

    if (!lerEixosDaMensagem(mensagem, movimento)) {
        pararComandoDeMovimento();
        return;
    }

    bool bloqueado = joystickBloqueado.load();
    Decisao decisao = interpretarMovimento(movimento, bloqueado);
    joystickBloqueado = bloqueado;

    if (decisao.estado == COMANDO_INVALIDO) {
        pararComandoDeMovimento();
        return;
    }

    ultimaMensagemValidaMs = millis();

    if (decisao.estado == CONTROLE_BLOQUEADO ||
        decisao.estado == PARAR) {
        pararComandoDeMovimento();
        return;
    }

    ComandoMotores comandos = calcularComandoMotores(
        decisao.intensidadeVertical,
        decisao.intensidadeHorizontal,
        PERCENTUAL_GIRO_NA_CURVA
    );

    SaidaMotor saidaEsquerda = prepararSaidaMotor(comandos.esquerdo);
    SaidaMotor saidaDireita = prepararSaidaMotor(comandos.direito);

    sentidoMotorEsquerdo = saidaEsquerda.sentido;
    intensidadeMotorEsquerdo = saidaEsquerda.intensidade;
    sentidoMotorDireito = saidaDireita.sentido;
    intensidadeMotorDireito = saidaDireita.intensidade;

    freioAtivo = false;
}

void tratarEventoWebSocket(
    AsyncWebSocket *servidor,
    AsyncWebSocketClient *cliente,
    AwsEventType tipo,
    void *arg,
    uint8_t *dados,
    size_t tamanho
) {
    (void)servidor;

    const uint32_t idCliente = cliente->id();

    if (tipo == WS_EVT_CONNECT) {
        uint32_t idEsperado = SEM_CONTROLADOR;

        if (idControlador.compare_exchange_strong(idEsperado, idCliente)) {
            joystickBloqueado = true;
            pararComandoDeMovimento();
            ultimaMensagemValidaMs = millis();

            Serial.printf("Cliente #%u recebeu o controle\n", idCliente);
            cliente->text("CONTROL:GRANTED");
        } else {
            Serial.printf("Cliente #%u: controle ocupado\n", idCliente);
            cliente->text("CONTROL:BUSY");
            cliente->close(1013, "busy");
        }

        return;
    }

    if (tipo == WS_EVT_DISCONNECT) {
        uint32_t idEsperado = idCliente;

        if (idControlador.compare_exchange_strong(
                idEsperado,
                SEM_CONTROLADOR
            )) {
            joystickBloqueado = true;
            pararComandoDeMovimento();

            Serial.printf("Cliente #%u liberou o controle\n", idCliente);
        }

        return;
    }

    if (tipo == WS_EVT_DATA) {
        if (idCliente != idControlador.load()) {
            return;
        }

        AwsFrameInfo *informacao = static_cast<AwsFrameInfo *>(arg);

        if (informacao == nullptr ||
            !informacao->final ||
            informacao->index != 0 ||
            informacao->len != tamanho ||
            informacao->opcode != WS_TEXT) {
            pararComandoDeMovimento();
            return;
        }

        analisarMensagemDeControle(cliente, dados, tamanho);
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(PINO_LED_WIFI, OUTPUT);
    digitalWrite(PINO_LED_WIFI, HIGH);
    configurarPinoPwmMotor(PINO_IN1_MOTOR1, CANAL_IN1_MOTOR1);
    configurarPinoPwmMotor(PINO_IN2_MOTOR1, CANAL_IN2_MOTOR1);
    configurarPinoPwmMotor(PINO_IN1_MOTOR2, CANAL_IN1_MOTOR2);
    configurarPinoPwmMotor(PINO_IN2_MOTOR2, CANAL_IN2_MOTOR2);
    WiFi.mode(WIFI_AP);

    if (!WiFi.softAP(nomeRede, senhaRede)) {
        Serial.println("Falha ao iniciar o ponto de acesso");
        return;
    }

    pontoAcessoAtivo = true;
    ultimaAlternanciaLedWifiMs = millis();
    Serial.print("Ponto de acesso ativo. IP: ");
    Serial.println(WiFi.softAPIP());

    websocket.onEvent(tratarEventoWebSocket);
    servidorHttp.addHandler(&websocket);
    servidorHttp.begin();
}

void loop() {
    atualizarLedWifi();
    websocket.cleanupClients();
    atualizarSaidasMotores();
    const uint32_t idAtual = idControlador.load();

    if (idAtual != SEM_CONTROLADOR &&
        idAtual != ENCERRANDO_CONTROLE &&
        millis() - ultimaMensagemValidaMs.load() >= TEMPO_LIMITE_MS) {

        uint32_t idEsperado = idAtual;

        if (idControlador.compare_exchange_strong(
                idEsperado,
                ENCERRANDO_CONTROLE
            )) {
            pararComandoDeMovimento();
            joystickBloqueado = true;

            AsyncWebSocketClient *cliente = websocket.client(idAtual);

            if (cliente != nullptr) {
                cliente->close(1001, "timeout");
            }

            idControlador = SEM_CONTROLADOR;
            Serial.printf("Timeout do cliente #%u; controle liberado\n", idAtual);
        }
    }

    delay(10);
}