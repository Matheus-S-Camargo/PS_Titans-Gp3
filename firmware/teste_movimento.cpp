#include <cstdio>
#include <cassert>
#include "movimento.h"
#include "protocolo.h"

void testarMovimento(Movimento recebido, bool &bloqueado) {
    Decisao resultado = interpretarMovimento(recebido, bloqueado);

    std::printf(
        "Entrada: V=%d H=%d | Tipo=%d | Intensidade V=%d%% H=%d%% | Bloqueado=%d\n",
        recebido.vertical,
        recebido.horizontal,
        resultado.estado,
        resultado.intensidadeVertical,
        resultado.intensidadeHorizontal,
        bloqueado
    );
}

int main() {
    bool bloqueado = true;
    Movimento eixos;

    assert(lerEixosDaMensagem(
    "{\"Comando\":\"sul\",\"EixoX\":0,\"EixoY\":-100}", eixos
    ));
    assert(eixos.vertical == -100);
    assert(eixos.horizontal == 0);

    assert(lerEixosDaMensagem(
        "{\"Comando\":\"sul\",\"EixoX\":101,\"EixoY\":0}", eixos
    ));
    Decisao decisao = interpretarMovimento(eixos, bloqueado);
    assert(decisao.estado == COMANDO_INVALIDO);

    assert(!lerEixosDaMensagem("PING", eixos));
    assert(!lerEixosDaMensagem("{json invalido", eixos));

    // testarMovimento({50, 0}, bloqueado);
    // testarMovimento({0, 0}, bloqueado);

    // testarMovimento({50, 0}, bloqueado);
    // testarMovimento({-50, 0}, bloqueado);
    // testarMovimento({0, 70}, bloqueado);
    // testarMovimento({50, -30}, bloqueado);
    // testarMovimento({-50, 30}, bloqueado);

    // testarMovimento({101, 0}, bloqueado);

    Decisao bloqueadoDecision = interpretarMovimento({0, -100}, bloqueado);
    assert(bloqueadoDecision.estado == CONTROLE_BLOQUEADO);
    assert(bloqueado);

    Decisao centro = interpretarMovimento({0, 0}, bloqueado);
    assert(centro.estado == PARAR);
    assert(!bloqueado);

    assert(lerEixosDaMensagem(
        "{\"Comando\":\"sul\",\"EixoX\":0,\"EixoY\":-100}", eixos
    ));
    Decisao sul = interpretarMovimento(eixos, bloqueado);
    assert(sul.estado == COMANDO_VALIDO);
    assert(sul.intensidadeVertical == -100);
    assert(sul.intensidadeHorizontal == 0);

    ComandoMotores motores = calcularComandoMotores(
        sul.intensidadeVertical,
        sul.intensidadeHorizontal,
        50
    );
    assert(motores.esquerdo == -100);
    assert(motores.direito == -100);

    SaidaMotor saidaRe = prepararSaidaMotor(motores.esquerdo);
    assert(saidaRe.sentido == RE);
    assert(saidaRe.intensidade == 100);
    return 0;
}
