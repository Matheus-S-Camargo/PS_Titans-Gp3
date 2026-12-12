#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <atomic>
#include <cstring>
#include <cstdio>
#include "movimento.h"
#include "protocolo.h"
#include "esp_camera.h"
#include "esp_http_server.h"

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

constexpr uint8_t CANAL_IN1_MOTOR1 = 4;
constexpr uint8_t CANAL_IN2_MOTOR1 = 5;
constexpr uint8_t CANAL_IN1_MOTOR2 = 6;
constexpr uint8_t CANAL_IN2_MOTOR2 = 7;

constexpr uint32_t FREQUENCIA_PWM_MOTORES_HZ = 1000;
constexpr uint8_t RESOLUCAO_PWM_MOTORES_BITS = 8;
constexpr int PWM_MAXIMO = 255;

constexpr int CAMERA_PIN_PWDN = -1;
constexpr int CAMERA_PIN_RESET = -1;
constexpr int CAMERA_PIN_XCLK = 21;
constexpr int CAMERA_PIN_SIOD = 26;
constexpr int CAMERA_PIN_SIOC = 27;

constexpr int CAMERA_PIN_Y9 = 35;
constexpr int CAMERA_PIN_Y8 = 34;
constexpr int CAMERA_PIN_Y7 = 39;
constexpr int CAMERA_PIN_Y6 = 36;
constexpr int CAMERA_PIN_Y5 = 19;
constexpr int CAMERA_PIN_Y4 = 18;
constexpr int CAMERA_PIN_Y3 = 5;
constexpr int CAMERA_PIN_Y2 = 4;

constexpr int CAMERA_PIN_VSYNC = 25;
constexpr int CAMERA_PIN_HREF = 23;
constexpr int CAMERA_PIN_PCLK = 22;

bool cameraInicializada = false;

httpd_handle_t servidorCamera = nullptr;
AsyncWebServer servidorHttp(80);
AsyncWebSocket websocket("/ws");

constexpr uint32_t SEM_CONTROLADOR = 0;
std::atomic<uint32_t> idControlador{SEM_CONTROLADOR};
std::atomic<uint32_t> ultimaMensagemValidaMs{0};
int sentidoMotorEsquerdo = SEM_ACIONAMENTO;
int intensidadeMotorEsquerdo = 0;
int sentidoMotorDireito = SEM_ACIONAMENTO;
int intensidadeMotorDireito = 0;
bool freioAtivo = true;
portMUX_TYPE travaMotores = portMUX_INITIALIZER_UNLOCKED;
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
    ledcAttachChannel(pino, FREQUENCIA_PWM_MOTORES_HZ, RESOLUCAO_PWM_MOTORES_BITS, canal);
    ledcWriteChannel(canal, 0);
}

void aplicarSaidaMotor(
    uint8_t canalA,
    uint8_t canalB,
    int sentido,
    int intensidade,
    bool freio
) {
    if (freio || sentido == SEM_ACIONAMENTO || intensidade <= 0) {
        ledcWriteChannel(canalA, 0);
        ledcWriteChannel(canalB, 0);
        return;
    }

    intensidade = constrain(intensidade, 0, 100);
    const int duty = map(intensidade, 0, 100, 0, PWM_MAXIMO);

    if (sentido == FRENTE) {
        ledcWriteChannel(canalA, duty);
        ledcWriteChannel(canalB, 0);
    } else if (sentido == RE) {
        ledcWriteChannel(canalA, 0);
        ledcWriteChannel(canalB, duty);
    } else {
        ledcWriteChannel(canalA, 0);
        ledcWriteChannel(canalB, 0);
    }
}

void atualizarSaidasMotores() {
    portENTER_CRITICAL(&travaMotores);
    const bool freio = freioAtivo;
    const int sentidoEsquerdo = sentidoMotorEsquerdo;
    const int intensidadeEsquerda = intensidadeMotorEsquerdo;
    const int sentidoDireito = sentidoMotorDireito;
    const int intensidadeDireita = intensidadeMotorDireito;
    portEXIT_CRITICAL(&travaMotores);

    aplicarSaidaMotor(
        CANAL_IN1_MOTOR1,
        CANAL_IN2_MOTOR1,
        sentidoEsquerdo,
        intensidadeEsquerda,
        freio
    );

    aplicarSaidaMotor(
        CANAL_IN1_MOTOR2,
        CANAL_IN2_MOTOR2,
        sentidoDireito,
        intensidadeDireita,
        freio
    );
}

void pararComandoDeMovimento() {
    portENTER_CRITICAL(&travaMotores);
    sentidoMotorEsquerdo = SEM_ACIONAMENTO;
    intensidadeMotorEsquerdo = 0;
    sentidoMotorDireito = SEM_ACIONAMENTO;
    intensidadeMotorDireito = 0;
    freioAtivo = true;
    portEXIT_CRITICAL(&travaMotores);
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

    portENTER_CRITICAL(&travaMotores);
    sentidoMotorEsquerdo = saidaEsquerda.sentido;
    intensidadeMotorEsquerdo = saidaEsquerda.intensidade;
    sentidoMotorDireito = saidaDireita.sentido;
    intensidadeMotorDireito = saidaDireita.intensidade;
    freioAtivo = false;
    portEXIT_CRITICAL(&travaMotores);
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

        if (idControlador.load() == SEM_CONTROLADOR) {
            joystickBloqueado = true;
            pararComandoDeMovimento();
            ultimaMensagemValidaMs = millis();
            idControlador = idCliente;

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

bool iniciarCamera() {
    camera_config_t config = {};

    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;

    config.pin_d0 = CAMERA_PIN_Y2;
    config.pin_d1 = CAMERA_PIN_Y3;
    config.pin_d2 = CAMERA_PIN_Y4;
    config.pin_d3 = CAMERA_PIN_Y5;
    config.pin_d4 = CAMERA_PIN_Y6;
    config.pin_d5 = CAMERA_PIN_Y7;
    config.pin_d6 = CAMERA_PIN_Y8;
    config.pin_d7 = CAMERA_PIN_Y9;

    config.pin_xclk = CAMERA_PIN_XCLK;
    config.pin_pclk = CAMERA_PIN_PCLK;
    config.pin_vsync = CAMERA_PIN_VSYNC;
    config.pin_href = CAMERA_PIN_HREF;
    config.pin_sccb_sda = CAMERA_PIN_SIOD;
    config.pin_sccb_scl = CAMERA_PIN_SIOC;
    config.pin_pwdn = CAMERA_PIN_PWDN;
    config.pin_reset = CAMERA_PIN_RESET;

    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 15;
    config.fb_count = 2;
    config.grab_mode = CAMERA_GRAB_LATEST;
    config.fb_location = psramFound()
        ? CAMERA_FB_IN_PSRAM
        : CAMERA_FB_IN_DRAM;

    const esp_err_t erro = esp_camera_init(&config);

    if (erro != ESP_OK) {
        Serial.printf("Falha ao iniciar camera: 0x%x\n", erro);
        return false;
    }

    Serial.println("Camera OV2640 inicializada");
    return true;
}

esp_err_t tratarStreamCamera(httpd_req_t *req) {
    if (!cameraInicializada) {
        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Camera nao inicializada"
        );
        return ESP_FAIL;
    }

    esp_err_t erro = httpd_resp_set_type(
        req,
        "multipart/x-mixed-replace;boundary=frame"
    );

    if (erro != ESP_OK) {
        return erro;
    }

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    const TickType_t intervaloQuadro = pdMS_TO_TICKS(66); // ~15 fps
    TickType_t ultimoQuadro = xTaskGetTickCount();

    while (true) {
        vTaskDelayUntil(&ultimoQuadro, intervaloQuadro);
        camera_fb_t *quadro = esp_camera_fb_get();

        if (quadro == nullptr) {
            Serial.println("Falha ao capturar quadro da camera");
            return ESP_FAIL;
        }

        char cabecalho[96];
        snprintf(
            cabecalho,
            sizeof(cabecalho),
            "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
            static_cast<unsigned>(quadro->len)
        );

        erro = httpd_resp_send_chunk(req, "--frame\r\n", 9);

        if (erro == ESP_OK) {
            erro = httpd_resp_send_chunk(req, cabecalho, strlen(cabecalho));
        }

        if (erro == ESP_OK) {
            erro = httpd_resp_send_chunk(
                req,
                reinterpret_cast<const char *>(quadro->buf),
                quadro->len
            );
        }

        if (erro == ESP_OK) {
            erro = httpd_resp_send_chunk(req, "\r\n", 2);
        }

        esp_camera_fb_return(quadro);

        // Ao fechar a página, o navegador encerra a conexão e o loop termina.
        if (erro != ESP_OK) {
            break;
        }
    }

    return erro;
}

void iniciarServidorDeCamera() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 81;

    esp_err_t erro = httpd_start(&servidorCamera, &config);

    if (erro != ESP_OK) {
        Serial.printf("Falha ao iniciar servidor da camera: 0x%x\n", erro);
        return;
    }

    httpd_uri_t rotaStream = {};
    rotaStream.uri = "/stream";
    rotaStream.method = static_cast<httpd_method_t>(::HTTP_GET);
    rotaStream.handler = tratarStreamCamera;

    erro = httpd_register_uri_handler(servidorCamera, &rotaStream);

    if (erro != ESP_OK) {
        Serial.printf("Falha ao registrar /stream: 0x%x\n", erro);
        return;
    }

    Serial.println("Stream da camera disponivel na porta 81: /stream");
}

void setup() {
    Serial.begin(115200);
    pinMode(PINO_LED_WIFI, OUTPUT);
    digitalWrite(PINO_LED_WIFI, HIGH);
    configurarPinoPwmMotor(PINO_IN1_MOTOR1, CANAL_IN1_MOTOR1);
    configurarPinoPwmMotor(PINO_IN2_MOTOR1, CANAL_IN2_MOTOR1);
    configurarPinoPwmMotor(PINO_IN1_MOTOR2, CANAL_IN1_MOTOR2);
    configurarPinoPwmMotor(PINO_IN2_MOTOR2, CANAL_IN2_MOTOR2);
    cameraInicializada = iniciarCamera();
    WiFi.mode(WIFI_AP);

    if (!WiFi.softAP(nomeRede, senhaRede, 6)) {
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
    if (cameraInicializada) {
    iniciarServidorDeCamera();
    }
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