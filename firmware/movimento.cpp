#include "movimento.h"

bool comandoValido(Movimento recebido) {
    return recebido.vertical >= -100 && recebido.vertical <= 100 &&
           recebido.horizontal >= -100 && recebido.horizontal <= 100;
}

bool joystickCentralizado(Movimento recebido) {
    return recebido.vertical >= -5 && recebido.vertical <= 5 &&
           recebido.horizontal >= -5 && recebido.horizontal <= 5;
}

int normalizarEixo(int valorEixo) {
    const int limiteZonaMorta = 5;
    const int valorMaximoEixo = 100;
    const int alcanceUtil = valorMaximoEixo - limiteZonaMorta;

    if (valorEixo >= -limiteZonaMorta &&
        valorEixo <= limiteZonaMorta) {
        return 0;
    }

    int sinal = 1;
    int valorAbsoluto = valorEixo;

    if (valorEixo < 0) {
        sinal = -1;
        valorAbsoluto = -valorEixo;
    }

    int distanciaAlemDaZonaMorta = valorAbsoluto - limiteZonaMorta;
    int intensidadePositiva =
        distanciaAlemDaZonaMorta * 100 / alcanceUtil;

    return intensidadePositiva * sinal;
}

ComandoMotores calcularComandoMotores(
    int vertical,
    int horizontal,
    int percentualGiroNaCurva
) {
    if (percentualGiroNaCurva < 0) {
        percentualGiroNaCurva = 0;
    } else if (percentualGiroNaCurva > 100) {
        percentualGiroNaCurva = 100;
    }

    int giro;

    if (vertical == 0) {
        giro = horizontal;
    } else {
        giro = horizontal * percentualGiroNaCurva / 100;

        const int limiteGiro = vertical < 0 ? -vertical : vertical;

        if (giro > limiteGiro) {
            giro = limiteGiro;
        } else if (giro < -limiteGiro) {
            giro = -limiteGiro;
        }
    }

    int esquerdo = vertical + giro;
    int direito = vertical - giro;

    const int magnitudeEsquerda =
        esquerdo < 0 ? -esquerdo : esquerdo;
    const int magnitudeDireita =
        direito < 0 ? -direito : direito;

    const int maiorComando =
        magnitudeEsquerda > magnitudeDireita
            ? magnitudeEsquerda
            : magnitudeDireita;

    if (maiorComando > 100) {
        esquerdo = esquerdo * 100 / maiorComando;
        direito = direito * 100 / maiorComando;
    }

    return {esquerdo, direito};
}

Decisao interpretarMovimento(Movimento recebido, bool &bloqueado) {
    Decisao resultado = {COMANDO_VALIDO, 0, 0};

    if (!comandoValido(recebido)) {
        resultado.estado = COMANDO_INVALIDO;
        return resultado;
    }

    if (bloqueado) {
        if (!joystickCentralizado(recebido)) {
            resultado.estado = CONTROLE_BLOQUEADO;
            return resultado;
        }

        bloqueado = false;
    }

    if (joystickCentralizado(recebido)) {
        resultado.estado = PARAR;
        return resultado;
    }

    resultado.intensidadeVertical = normalizarEixo(recebido.vertical);
    resultado.intensidadeHorizontal = normalizarEixo(recebido.horizontal);
    return resultado;
}

SaidaMotor prepararSaidaMotor(int comando) {
    if (comando > 100) {
        comando = 100;
    } else if (comando < -100) {
        comando = -100;
    }

    if (comando > 0) {
        return {FRENTE, comando};
    }

    if (comando < 0) {
        return {RE, -comando};
    }

    return {SEM_ACIONAMENTO, 0};
}