#include <ArduinoJson.h>
#include "protocolo.h"

bool lerEixosDaMensagem(const char *mensagem, Movimento &movimento) {
    StaticJsonDocument<192> documento;

    const DeserializationError erro = deserializeJson(documento, mensagem);

    if (erro) {
        return false;
    }

    const char *comando = documento["Comando"].as<const char *>();

    if (comando == nullptr || comando[0] == '\0') {
        return false;
    }

    if (!documento["EixoX"].is<int>() ||
        !documento["EixoY"].is<int>()) {
        return false;
    }

    movimento.horizontal = documento["EixoX"].as<int>();
    movimento.vertical = documento["EixoY"].as<int>();

    return true;
}