#pragma once


struct Movimento {
    int vertical;
    int horizontal;
};

enum EstadoComando {
    COMANDO_VALIDO,
    PARAR,
    COMANDO_INVALIDO,
    CONTROLE_BLOQUEADO
};

struct Decisao {
    EstadoComando estado;
    int intensidadeVertical;
    int intensidadeHorizontal;
};

struct ComandoMotores {
    int esquerdo;
    int direito;
};

ComandoMotores calcularComandoMotores(
    int vertical,
    int horizontal,
    int percentualGiroNaCurva
);

enum SentidoMotor {
    SEM_ACIONAMENTO,
    FRENTE,
    RE
};

struct SaidaMotor {
    SentidoMotor sentido;
    int intensidade;
};

SaidaMotor prepararSaidaMotor(int comando);

bool comandoValido(Movimento recebido);
bool joystickCentralizado(Movimento recebido);
int normalizarEixo(int valorEixo);
Decisao interpretarMovimento(Movimento recebido, bool &bloqueado);